#include "RtcClock.h"

#include <Arduino.h>
#include <Wire.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <sys/time.h>

namespace sunkpint {

namespace {

constexpr uint8_t kRegCtrlStatus1 = 0x00;
constexpr uint8_t kRegVlSeconds   = 0x02;
constexpr uint16_t kMinPlausibleYear = 2025;

constexpr const char* kWeekdayNames[7] = {
    "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"
};

constexpr const char* kMonthNames[12] = {
    "Jan", "Feb", "Mar", "Apr", "May", "Jun",
    "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
};

uint8_t bcdToDec(uint8_t bcd) {
    return static_cast<uint8_t>(((bcd >> 4) * 10U) + (bcd & 0x0FU));
}

uint8_t decToBcd(uint8_t dec) {
    return static_cast<uint8_t>(((dec / 10U) << 4) | (dec % 10U));
}

bool isLeapYear(uint16_t year) {
    return ((year % 4U) == 0U && (year % 100U) != 0U) || ((year % 400U) == 0U);
}

uint8_t daysInMonth(uint16_t year, uint8_t month) {
    static constexpr uint8_t kDays[12] = {
        31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31
    };
    if (month < 1 || month > 12) {
        return 0;
    }
    if (month == 2 && isLeapYear(year)) {
        return 29;
    }
    return kDays[month - 1];
}

bool parseFixedDigits(const char* src, size_t count, uint16_t& outVal) {
    uint16_t acc = 0;
    for (size_t i = 0; i < count; ++i) {
        const char c = src[i];
        if (c < '0' || c > '9') {
            return false;
        }
        acc = static_cast<uint16_t>(acc * 10U + static_cast<uint16_t>(c - '0'));
    }
    outVal = acc;
    return true;
}

}  // namespace

RtcClock::RtcClock() : present_(false), autoSeeded_(false) {}

bool RtcClock::begin(bool autoSeedFromBuildTime) {
    autoSeeded_ = false;
    present_ = probeDevice();
    if (!present_) {
        Serial.println("[RTC] WARNING: PCF8563/BM8563 (0x51) not detected on GPIO15/16.");
        return false;
    }

    if (!clearControlRegisters()) {
        Serial.println("[RTC] WARNING: Failed to clear PCF8563 control registers.");
    }

    RtcDateTime now{};
    const bool readOk = read(now);
    const bool needsSeed = !readOk || now.voltageLow || !isValidDateTime(now) ||
                           (now.year < kMinPlausibleYear);

    if (needsSeed && autoSeedFromBuildTime) {
        RtcDateTime buildDt{};
        if (buildCompileDateTime(buildDt) && write(buildDt)) {
            autoSeeded_ = true;
            char iso[24];
            formatIso(buildDt, iso, sizeof(iso));
            Serial.printf("[RTC] Clock uninitialized (VL=%d); seeded from build time: %s\n",
                          now.voltageLow ? 1 : 0, iso);
            return true;
        }
    }

    if (readOk && isValidDateTime(now)) {
        syncSystemClock(now);
        char iso[24];
        formatIso(now, iso, sizeof(iso));
        Serial.printf("[RTC] PCF8563/BM8563 (0x51) OK: %s (VL=%d)\n",
                      iso, now.voltageLow ? 1 : 0);
        return true;
    }

    Serial.println("[RTC] WARNING: RTC detected but returned invalid date/time.");
    return false;
}

bool RtcClock::isPresent() const {
    return present_;
}

bool RtcClock::wasAutoSeeded() const {
    return autoSeeded_;
}

bool RtcClock::read(RtcDateTime& out) const {
    if (!present_) {
        return false;
    }

    Wire.beginTransmission(kRtcI2cAddr);
    Wire.write(kRegVlSeconds);
    if (Wire.endTransmission(false) != 0) {
        return false;
    }

    const uint8_t received = Wire.requestFrom(static_cast<uint16_t>(kRtcI2cAddr),
                                              static_cast<uint8_t>(7));
    if (received != 7) {
        return false;
    }

    uint8_t raw[7] = {0};
    for (uint8_t i = 0; i < 7; ++i) {
        raw[i] = static_cast<uint8_t>(Wire.read());
    }

    out.voltageLow = (raw[0] & 0x80U) != 0U;
    out.second     = bcdToDec(raw[0] & 0x7FU);
    out.minute     = bcdToDec(raw[1] & 0x7FU);
    out.hour       = bcdToDec(raw[2] & 0x3FU);
    out.day        = bcdToDec(raw[3] & 0x3FU);
    out.weekday    = static_cast<uint8_t>(raw[4] & 0x07U);
    const bool century = (raw[5] & 0x80U) != 0U;
    out.month      = bcdToDec(raw[5] & 0x1FU);
    out.year       = static_cast<uint16_t>((century ? 2100U : 2000U) + bcdToDec(raw[6]));

    return isValidDateTime(out);
}

bool RtcClock::write(const RtcDateTime& dt) {
    if (!present_ || !isValidDateTime(dt)) {
        return false;
    }

    const uint8_t weekday = computeWeekday(dt.year, dt.month, dt.day);
    const uint8_t centuryBit = (dt.year >= 2100U) ? 0x80U : 0x00U;
    const uint8_t yearTwoDigit = static_cast<uint8_t>(dt.year % 100U);

    Wire.beginTransmission(kRtcI2cAddr);
    Wire.write(kRegVlSeconds);
    Wire.write(static_cast<uint8_t>(decToBcd(dt.second) & 0x7FU));  // Clears VL bit
    Wire.write(decToBcd(dt.minute));
    Wire.write(decToBcd(dt.hour));
    Wire.write(decToBcd(dt.day));
    Wire.write(static_cast<uint8_t>(weekday & 0x07U));
    Wire.write(static_cast<uint8_t>(decToBcd(dt.month) | centuryBit));
    Wire.write(decToBcd(yearTwoDigit));

    if (Wire.endTransmission() != 0) {
        return false;
    }

    clearControlRegisters();

    RtcDateTime synced = dt;
    synced.weekday = weekday;
    synced.voltageLow = false;
    syncSystemClock(synced);
    return true;
}

bool RtcClock::parseIsoDateTime(const char* text, RtcDateTime& out) {
    if (text == nullptr || std::strlen(text) < 19) {
        return false;
    }
    if (text[4] != '-' || text[7] != '-' ||
        (text[10] != ' ' && text[10] != 'T') ||
        text[13] != ':' || text[16] != ':') {
        return false;
    }

    uint16_t yr = 0, mo = 0, dy = 0, hr = 0, mn = 0, sc = 0;
    if (!parseFixedDigits(text + 0, 4, yr) ||
        !parseFixedDigits(text + 5, 2, mo) ||
        !parseFixedDigits(text + 8, 2, dy) ||
        !parseFixedDigits(text + 11, 2, hr) ||
        !parseFixedDigits(text + 14, 2, mn) ||
        !parseFixedDigits(text + 17, 2, sc)) {
        return false;
    }

    RtcDateTime parsed{};
    parsed.year       = yr;
    parsed.month      = static_cast<uint8_t>(mo);
    parsed.day        = static_cast<uint8_t>(dy);
    parsed.hour       = static_cast<uint8_t>(hr);
    parsed.minute     = static_cast<uint8_t>(mn);
    parsed.second     = static_cast<uint8_t>(sc);
    parsed.weekday    = computeWeekday(parsed.year, parsed.month, parsed.day);
    parsed.voltageLow = false;

    if (!isValidDateTime(parsed)) {
        return false;
    }
    out = parsed;
    return true;
}

void RtcClock::formatIso(const RtcDateTime& dt, char* outBuf, size_t outSize) {
    if (outBuf == nullptr || outSize == 0) {
        return;
    }
    std::snprintf(
        outBuf,
        outSize,
        "%04u-%02u-%02u %02u:%02u:%02u",
        static_cast<unsigned>(dt.year),
        static_cast<unsigned>(dt.month),
        static_cast<unsigned>(dt.day),
        static_cast<unsigned>(dt.hour),
        static_cast<unsigned>(dt.minute),
        static_cast<unsigned>(dt.second)
    );
}

void RtcClock::formatHud(const RtcDateTime& dt, char* outBuf, size_t outSize) {
    if (outBuf == nullptr || outSize == 0) {
        return;
    }
    const char* wd = (dt.weekday < 7) ? kWeekdayNames[dt.weekday] : "---";
    const char* mo = (dt.month >= 1 && dt.month <= 12) ? kMonthNames[dt.month - 1] : "---";
    std::snprintf(
        outBuf,
        outSize,
        "%s %s %02u  %02u:%02u:%02u",
        wd,
        mo,
        static_cast<unsigned>(dt.day),
        static_cast<unsigned>(dt.hour),
        static_cast<unsigned>(dt.minute),
        static_cast<unsigned>(dt.second)
    );
}

bool RtcClock::isValidDateTime(const RtcDateTime& dt) {
    if (dt.year < 2000U || dt.year > 2199U) {
        return false;
    }
    if (dt.month < 1U || dt.month > 12U) {
        return false;
    }
    const uint8_t maxDay = daysInMonth(dt.year, dt.month);
    if (dt.day < 1U || dt.day > maxDay) {
        return false;
    }
    return (dt.hour <= 23U) && (dt.minute <= 59U) && (dt.second <= 59U);
}

uint8_t RtcClock::computeWeekday(uint16_t year, uint8_t month, uint8_t day) {
    static constexpr uint8_t kOffsets[12] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    if (month < 3U) {
        --year;
    }
    return static_cast<uint8_t>(
        (year + (year / 4U) - (year / 100U) + (year / 400U) + kOffsets[month - 1U] + day) % 7U
    );
}

void RtcClock::logI2cBusScan() {
    Serial.print("[I2C] Active devices on GPIO15/16:");
    uint8_t found = 0;
    for (uint8_t addr = 0x08; addr <= 0x77; ++addr) {
        Wire.beginTransmission(addr);
        if (Wire.endTransmission() == 0) {
            Serial.printf(" 0x%02X", addr);
            ++found;
        }
    }
    if (found == 0) {
        Serial.print(" <none>");
    }
    Serial.println();
}

bool RtcClock::probeDevice() {
    Wire.beginTransmission(kRtcI2cAddr);
    return Wire.endTransmission() == 0;
}

bool RtcClock::clearControlRegisters() {
    Wire.beginTransmission(kRtcI2cAddr);
    Wire.write(kRegCtrlStatus1);
    Wire.write(static_cast<uint8_t>(0x00));  // Control_status_1: STOP=0, clock running
    Wire.write(static_cast<uint8_t>(0x00));  // Control_status_2: alarms/timers off
    return Wire.endTransmission() == 0;
}

bool RtcClock::buildCompileDateTime(RtcDateTime& out) {
    const char* dateStr = __DATE__;  // "Mmm dd yyyy"
    const char* timeStr = __TIME__;  // "hh:mm:ss"

    uint8_t month = 0;
    for (uint8_t i = 0; i < 12; ++i) {
        if (std::strncmp(dateStr, kMonthNames[i], 3) == 0) {
            month = static_cast<uint8_t>(i + 1U);
            break;
        }
    }
    if (month == 0) {
        return false;
    }

    RtcDateTime dt{};
    dt.month   = month;
    dt.day     = static_cast<uint8_t>(std::atoi(dateStr + 4));
    dt.year    = static_cast<uint16_t>(std::atoi(dateStr + 7));
    dt.hour    = static_cast<uint8_t>(std::atoi(timeStr + 0));
    dt.minute  = static_cast<uint8_t>(std::atoi(timeStr + 3));
    dt.second  = static_cast<uint8_t>(std::atoi(timeStr + 6));
    dt.weekday = computeWeekday(dt.year, dt.month, dt.day);
    dt.voltageLow = false;

    if (!isValidDateTime(dt)) {
        return false;
    }
    out = dt;
    return true;
}

void RtcClock::syncSystemClock(const RtcDateTime& dt) {
    std::tm tmVal{};
    tmVal.tm_year = static_cast<int>(dt.year) - 1900;
    tmVal.tm_mon  = static_cast<int>(dt.month) - 1;
    tmVal.tm_mday = static_cast<int>(dt.day);
    tmVal.tm_hour = static_cast<int>(dt.hour);
    tmVal.tm_min  = static_cast<int>(dt.minute);
    tmVal.tm_sec  = static_cast<int>(dt.second);

    const std::time_t epoch = std::mktime(&tmVal);
    if (epoch > 0) {
        timeval tv{};
        tv.tv_sec  = epoch;
        tv.tv_usec = 0;
        settimeofday(&tv, nullptr);
    }
}

}  // namespace sunkpint