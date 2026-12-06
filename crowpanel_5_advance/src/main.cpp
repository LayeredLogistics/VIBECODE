#include <Arduino.h>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <esp_mac.h>
#include <lvgl.h>

#include "AppConfig.h"
#include "DisplayDriver.h"
#include "Protocol.h"
#include "RtcClock.h"
#include "StorageManager.h"

namespace {

constexpr uint32_t kHeartbeatIntervalMs = 2000;
constexpr uint32_t kClockIntervalMs     = 1000;
constexpr size_t   kSerialCmdBufSize    = 64;

uint32_t g_nodeId          = 0;
uint16_t g_seqNum          = 0;
uint32_t g_touchCount      = 0;
uint32_t g_lastHeartbeatMs = 0;
uint32_t g_lastClockMs     = 0;

sunkpint::StorageManager g_storage;
sunkpint::AppConfig      g_config;
sunkpint::RtcClock       g_rtc;

bool g_displayReady = false;
bool g_fsMounted    = false;
bool g_cfgLoaded    = false;
bool g_rtcReady     = false;

char   g_serialCmdBuf[kSerialCmdBufSize] = {0};
size_t g_serialCmdLen                    = 0;

lv_obj_t* g_lblHeader  = nullptr;
lv_obj_t* g_lblStorage = nullptr;
lv_obj_t* g_lblClock   = nullptr;
lv_obj_t* g_lblStats   = nullptr;
lv_obj_t* g_lblTouch   = nullptr;

uint32_t readEfuseNodeId() {
    uint8_t mac[6] = {0};
    esp_efuse_mac_get_default(mac);
    return (static_cast<uint32_t>(mac[2]) << 24) |
           (static_cast<uint32_t>(mac[3]) << 16) |
           (static_cast<uint32_t>(mac[4]) << 8)  |
           static_cast<uint32_t>(mac[5]);
}

void applyConfigBrightness() {
    if (!g_displayReady) {
        return;
    }
    const uint8_t pct = g_config.data().brightness;
    const uint8_t raw = static_cast<uint8_t>((static_cast<uint16_t>(pct) * 255U) / 100U);
    DisplayDriver::setBrightness(raw);
}

void refreshStorageHud() {
    if (!g_lblStorage) {
        return;
    }

    const sunkpint::AppConfigData& cfg = g_config.data();
    if (g_fsMounted) {
        const unsigned long usedKb  = static_cast<unsigned long>(g_storage.usedBytes() / 1024ULL);
        const unsigned long totalKb = static_cast<unsigned long>(g_storage.totalBytes() / 1024ULL);

        lv_obj_set_style_text_color(
            g_lblStorage,
            g_config.isMaster() ? lv_color_hex(0xF2CC60) : lv_color_hex(0x3FB950),
            LV_PART_MAIN
        );
        lv_label_set_text_fmt(
            g_lblStorage,
            "FS: OK (%lu/%lu KB)  |  ROLE: %s  |  SEAT %u (%s)%s",
            usedKb,
            totalKb,
            g_config.isMaster() ? "MASTER" : "PLAYER",
            static_cast<unsigned>(cfg.seatId),
            cfg.deviceName,
            g_cfgLoaded ? "" : " [DEFAULTS]"
        );
    } else {
        lv_obj_set_style_text_color(g_lblStorage, lv_color_hex(0xF85149), LV_PART_MAIN);
        lv_label_set_text_fmt(
            g_lblStorage,
            "FS: MOUNT FAILED  |  ROLE: %s [DEFAULTS]",
            g_config.isMaster() ? "MASTER" : "PLAYER"
        );
    }
}

void refreshClockHud() {
    if (!g_lblClock) {
        return;
    }

    if (!g_rtc.isPresent()) {
        lv_obj_set_style_text_color(g_lblClock, lv_color_hex(0xF85149), LV_PART_MAIN);
        lv_label_set_text(g_lblClock, "RTC: NOT DETECTED ON I2C 0x51 (Run I2CSCAN)");
        return;
    }

    sunkpint::RtcDateTime now{};
    if (!g_rtc.read(now)) {
        lv_obj_set_style_text_color(g_lblClock, lv_color_hex(0xD29922), LV_PART_MAIN);
        lv_label_set_text(g_lblClock, "RTC: READ ERROR (0x51)");
        return;
    }

    char hudBuf[32];
    sunkpint::RtcClock::formatHud(now, hudBuf, sizeof(hudBuf));
    lv_obj_set_style_text_color(
        g_lblClock,
        now.voltageLow ? lv_color_hex(0xD29922) : lv_color_hex(0x79C0FF),
        LV_PART_MAIN
    );
    lv_label_set_text_fmt(
        g_lblClock,
        "WORLD CLOCK: %s%s",
        hudBuf,
        now.voltageLow ? "  [LOW BATT]" : ""
    );
}

void initStorageAndConfig() {
    g_fsMounted = g_storage.begin();
    g_cfgLoaded = g_config.load(g_storage);
    g_config.logSummary();
    applyConfigBrightness();
    refreshStorageHud();
}

void onTestBtnClicked(lv_event_t* e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        ++g_touchCount;
        if (g_lblTouch) {
            lv_label_set_text_fmt(
                g_lblTouch,
                "Touch Taps: %lu (GT911 OK)",
                static_cast<unsigned long>(g_touchCount)
            );
        }
        Serial.printf("[CrowPanel 5.0] Touch button clicked! Count=%lu\n",
                      static_cast<unsigned long>(g_touchCount));
    }
}

void onReloadFsClicked(lv_event_t* e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        Serial.println("[CrowPanel 5.0] Reloading LittleFS & /config.ini...");
        g_storage.end();
        initStorageAndConfig();
    }
}

void buildBootHud() {
    lv_obj_t* scr = lv_scr_act();
    lv_obj_set_style_bg_color(scr, lv_color_hex(0x0D1117), LV_PART_MAIN);

    g_lblHeader = lv_label_create(scr);
    lv_obj_set_style_text_font(g_lblHeader, &lv_font_montserrat_24, LV_PART_MAIN);
    lv_obj_set_style_text_color(g_lblHeader, lv_color_hex(0x58A6FF), LV_PART_MAIN);
    lv_label_set_text_fmt(
        g_lblHeader,
        "THE SUNKEN PINT  |  NODE 0x%08lX",
        static_cast<unsigned long>(g_nodeId)
    );
    lv_obj_align(g_lblHeader, LV_ALIGN_TOP_MID, 0, 20);

    g_lblStorage = lv_label_create(scr);
    lv_obj_set_style_text_font(g_lblStorage, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_set_style_text_color(g_lblStorage, lv_color_hex(0x8B949E), LV_PART_MAIN);
    lv_label_set_text(g_lblStorage, "FS: Initializing...");
    lv_obj_align(g_lblStorage, LV_ALIGN_TOP_MID, 0, 56);

    g_lblClock = lv_label_create(scr);
    lv_obj_set_style_text_font(g_lblClock, &lv_font_montserrat_20, LV_PART_MAIN);
    lv_obj_set_style_text_color(g_lblClock, lv_color_hex(0x79C0FF), LV_PART_MAIN);
    lv_label_set_text(g_lblClock, "WORLD CLOCK: Probing RTC...");
    lv_obj_align(g_lblClock, LV_ALIGN_TOP_MID, 0, 84);

    g_lblStats = lv_label_create(scr);
    lv_obj_set_style_text_font(g_lblStats, &lv_font_montserrat_20, LV_PART_MAIN);
    lv_obj_set_style_text_color(g_lblStats, lv_color_hex(0xC9D1D9), LV_PART_MAIN);
    lv_label_set_text(g_lblStats, "Initializing telemetry & protocol heartbeat...");
    lv_obj_align(g_lblStats, LV_ALIGN_CENTER, 0, -32);

    lv_obj_t* btnTouch = lv_btn_create(scr);
    lv_obj_set_size(btnTouch, 270, 64);
    lv_obj_align(btnTouch, LV_ALIGN_CENTER, -150, 56);
    lv_obj_set_style_bg_color(btnTouch, lv_color_hex(0x238636), LV_PART_MAIN);
    lv_obj_add_event_cb(btnTouch, onTestBtnClicked, LV_EVENT_CLICKED, nullptr);

    lv_obj_t* btnTouchLbl = lv_label_create(btnTouch);
    lv_obj_set_style_text_font(btnTouchLbl, &lv_font_montserrat_20, LV_PART_MAIN);
    lv_label_set_text(btnTouchLbl, "TEST TOUCH & PING");
    lv_obj_center(btnTouchLbl);

    lv_obj_t* btnReload = lv_btn_create(scr);
    lv_obj_set_size(btnReload, 270, 64);
    lv_obj_align(btnReload, LV_ALIGN_CENTER, 150, 56);
    lv_obj_set_style_bg_color(btnReload, lv_color_hex(0x1F6FEB), LV_PART_MAIN);
    lv_obj_add_event_cb(btnReload, onReloadFsClicked, LV_EVENT_CLICKED, nullptr);

    lv_obj_t* btnReloadLbl = lv_label_create(btnReload);
    lv_obj_set_style_text_font(btnReloadLbl, &lv_font_montserrat_20, LV_PART_MAIN);
    lv_label_set_text(btnReloadLbl, "RELOAD FS CONFIG");
    lv_obj_center(btnReloadLbl);

    g_lblTouch = lv_label_create(scr);
    lv_obj_set_style_text_font(g_lblTouch, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_set_style_text_color(g_lblTouch, lv_color_hex(0x8B949E), LV_PART_MAIN);
    lv_label_set_text(g_lblTouch, "Touch Taps: 0 (Tap button above to verify GT911)");
    lv_obj_align(g_lblTouch, LV_ALIGN_CENTER, 0, 126);

    lv_obj_t* lblHint = lv_label_create(scr);
    lv_obj_set_style_text_font(lblHint, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_set_style_text_color(lblHint, lv_color_hex(0x6E7681), LV_PART_MAIN);
    lv_label_set_text(lblHint, "Serial CLI: TIME | TIME YYYY-MM-DD HH:MM:SS | I2CSCAN");
    lv_obj_align(lblHint, LV_ALIGN_BOTTOM_MID, 0, -16);

    refreshStorageHud();
    refreshClockHud();
}

void updateHeartbeatAndHud() {
    MeshProto::HeartbeatPayload hb{};
    hb.role = static_cast<uint8_t>(MeshProto::NodeRole::CROWPANEL_HMI);
    std::snprintf(hb.shortName, MeshProto::SHORT_NAME_LEN, "%s", "CTRL");
    hb.uptimeSec   = millis() / 1000;
    hb.batteryMv   = 0;
    hb.radioTempC  = static_cast<int8_t>(temperatureRead());
    hb.freeHeapKb  = static_cast<uint16_t>(ESP.getFreeHeap() / 1024);
    hb.freePsramKb = static_cast<uint16_t>(ESP.getFreePsram() / 1024);

    MeshProto::Frame frame{};
    const size_t wireLen = MeshProto::packFrame(
        frame, MeshProto::MsgType::HEARTBEAT, g_nodeId, 0xFFFFFFFF, g_seqNum++, hb
    );

    MeshProto::Frame verified{};
    const uint8_t* rawWire = reinterpret_cast<const uint8_t*>(&frame.header);
    const bool ok = (wireLen > 0) && MeshProto::validateRawFrame(rawWire, wireLen, verified);

    if (g_lblStats) {
        lv_label_set_text_fmt(
            g_lblStats,
            "Uptime: %lus  |  Seq: %u  |  CRC16: %s\nFree SRAM: %u KB  |  Free PSRAM: %u KB",
            static_cast<unsigned long>(hb.uptimeSec),
            verified.header.seqNum,
            ok ? "OK" : "ERR",
            hb.freeHeapKb,
            hb.freePsramKb
        );
    }

    Serial.printf("[CrowPanel 5.0] Node=0x%08lX | Seq=%u | WireLen=%u | CRC_OK=%d | PSRAM=%uKB\n",
                  static_cast<unsigned long>(g_nodeId),
                  verified.header.seqNum,
                  static_cast<unsigned int>(wireLen),
                  ok ? 1 : 0,
                  hb.freePsramKb);
}

bool startsWithIgnoreCase(const char* str, const char* prefix) {
    while (*prefix != '\0') {
        if (*str == '\0') {
            return false;
        }
        if (std::tolower(static_cast<unsigned char>(*str)) !=
            std::tolower(static_cast<unsigned char>(*prefix))) {
            return false;
        }
        ++str;
        ++prefix;
    }
    return true;
}

void handleSerialCommand(char* line) {
    while (*line != '\0' && std::isspace(static_cast<unsigned char>(*line))) {
        ++line;
    }
    size_t len = std::strlen(line);
    while (len > 0 && std::isspace(static_cast<unsigned char>(line[len - 1]))) {
        line[--len] = '\0';
    }
    if (len == 0) {
        return;
    }

    if (startsWithIgnoreCase(line, "I2CSCAN") && line[7] == '\0') {
        sunkpint::RtcClock::logI2cBusScan();
        return;
    }

    if (startsWithIgnoreCase(line, "TIME")) {
        const char* arg = line + 4;
        while (*arg != '\0' && std::isspace(static_cast<unsigned char>(*arg))) {
            ++arg;
        }

        if (*arg == '\0') {
            sunkpint::RtcDateTime now{};
            if (g_rtc.read(now)) {
                char iso[24];
                sunkpint::RtcClock::formatIso(now, iso, sizeof(iso));
                Serial.printf("[RTC] Current time: %s (VL=%d)\n", iso, now.voltageLow ? 1 : 0);
            } else {
                Serial.println("[RTC] Unable to read RTC.");
            }
            return;
        }

        sunkpint::RtcDateTime target{};
        if (!sunkpint::RtcClock::parseIsoDateTime(arg, target)) {
            Serial.println("[RTC] Usage: TIME YYYY-MM-DD HH:MM:SS");
            return;
        }

        if (g_rtc.write(target)) {
            char iso[24];
            sunkpint::RtcClock::formatIso(target, iso, sizeof(iso));
            Serial.printf("[RTC] Updated RTC to %s\n", iso);
            refreshClockHud();
        } else {
            Serial.println("[RTC] ERROR: Failed writing time to PCF8563 (0x51).");
        }
        return;
    }

    Serial.println("[CLI] Commands: TIME | TIME YYYY-MM-DD HH:MM:SS | I2CSCAN");
}

void pollSerialCli() {
    while (Serial.available() > 0) {
        const char ch = static_cast<char>(Serial.read());
        if (ch == '\r' || ch == '\n') {
            if (g_serialCmdLen > 0) {
                g_serialCmdBuf[g_serialCmdLen] = '\0';
                handleSerialCommand(g_serialCmdBuf);
                g_serialCmdLen = 0;
            }
        } else if (g_serialCmdLen + 1 < kSerialCmdBufSize) {
            g_serialCmdBuf[g_serialCmdLen++] = ch;
        }
    }
}

}  // namespace

void setup() {
    Serial.begin(115200);
    delay(1000);
    g_nodeId = readEfuseNodeId();

    Serial.println("=== CrowPanel Advance 5.0: Booting Display, I2C & LVGL ===");
    g_displayReady = DisplayDriver::init();

    Serial.println("=== CrowPanel Advance 5.0: Probing Onboard RTC ===");
    sunkpint::RtcClock::logI2cBusScan();
    g_rtcReady = g_rtc.begin(true);

    Serial.println("=== CrowPanel Advance 5.0: Mounting LittleFS & Config ===");
    initStorageAndConfig();

    if (g_displayReady) {
        buildBootHud();
    } else {
        Serial.println("[CrowPanel 5.0] FATAL: DisplayDriver::init() failed.");
    }

    updateHeartbeatAndHud();
    Serial.printf("[CrowPanel 5.0] Boot complete (Display=%d, RTC=%d, FS=%d)\n",
                  g_displayReady ? 1 : 0, g_rtcReady ? 1 : 0, g_fsMounted ? 1 : 0);
}

void loop() {
    DisplayDriver::tick();
    pollSerialCli();

    const uint32_t now = millis();
    if (now - g_lastClockMs >= kClockIntervalMs) {
        g_lastClockMs = now;
        refreshClockHud();
    }

    if (now - g_lastHeartbeatMs >= kHeartbeatIntervalMs) {
        g_lastHeartbeatMs = now;
        updateHeartbeatAndHud();
    }
}