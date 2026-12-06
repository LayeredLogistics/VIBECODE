#pragma once

#include <cstddef>
#include <cstdint>

namespace sunkpint {

// CrowPanel Advance 5.0 onboard PCF8563 / BM8563 RTC on shared Wire bus (GPIO15/16)
constexpr uint8_t kRtcI2cAddr = 0x51;

struct RtcDateTime {
    uint16_t year    = 2026;
    uint8_t  month   = 1;
    uint8_t  day     = 1;
    uint8_t  weekday = 0;  // 0 = Sun .. 6 = Sat
    uint8_t  hour    = 0;
    uint8_t  minute  = 0;
    uint8_t  second  = 0;
    bool     voltageLow = false;
};

class RtcClock {
public:
    RtcClock();

    // Must be called after DisplayDriver::init() has started Wire on GPIO15/16.
    bool begin(bool autoSeedFromBuildTime = true);

    bool isPresent() const;
    bool wasAutoSeeded() const;

    bool read(RtcDateTime& out) const;
    bool write(const RtcDateTime& dt);

    // Parses "YYYY-MM-DD HH:MM:SS" into out (weekday computed automatically).
    static bool parseIsoDateTime(const char* text, RtcDateTime& out);

    // Formats "YYYY-MM-DD HH:MM:SS" into a fixed caller buffer.
    static void formatIso(const RtcDateTime& dt, char* outBuf, size_t outSize);

    // Formats "Sat Dec 05  22:09:00" into a fixed caller buffer for the HUD.
    static void formatHud(const RtcDateTime& dt, char* outBuf, size_t outSize);

    static bool isValidDateTime(const RtcDateTime& dt);
    static uint8_t computeWeekday(uint16_t year, uint8_t month, uint8_t day);

    // Scans GPIO15/16 Wire bus and logs detected 7-bit I2C addresses to Serial.
    static void logI2cBusScan();

private:
    static bool probeDevice();
    static bool clearControlRegisters();
    static bool buildCompileDateTime(RtcDateTime& out);
    static void syncSystemClock(const RtcDateTime& dt);

    bool present_;
    bool autoSeeded_;
};

}  // namespace sunkpint