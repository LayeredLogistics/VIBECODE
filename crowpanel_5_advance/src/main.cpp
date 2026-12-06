#include <Arduino.h>
#include <cstring>
#include <esp_mac.h>
#include <lvgl.h>

#include "AppConfig.h"
#include "DisplayDriver.h"
#include "Protocol.h"
#include "StorageManager.h"

namespace {

uint32_t g_nodeId = 0;
uint16_t g_seqNum = 0;
uint32_t g_touchCount = 0;
uint32_t g_lastHeartbeatMs = 0;
constexpr uint32_t HEARTBEAT_INTERVAL_MS = 2000;

sunkpint::StorageManager g_storage;
sunkpint::AppConfig g_config;
bool g_sdMounted = false;
bool g_cfgLoaded = false;

lv_obj_t* g_lblHeader  = nullptr;
lv_obj_t* g_lblStorage = nullptr;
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

void refreshStorageHud() {
    if (!g_lblStorage) {
        return;
    }

    const sunkpint::AppConfigData& cfg = g_config.data();
    if (g_sdMounted) {
        const unsigned long usedMb =
            static_cast<unsigned long>(g_storage.usedBytes() / (1024ULL * 1024ULL));
        const unsigned long totalMb =
            static_cast<unsigned long>(g_storage.totalBytes() / (1024ULL * 1024ULL));

        lv_obj_set_style_text_color(
            g_lblStorage,
            g_config.isMaster() ? lv_color_hex(0xF2CC60) : lv_color_hex(0x3FB950),
            LV_PART_MAIN
        );
        lv_label_set_text_fmt(
            g_lblStorage,
            "SD: OK (%lu/%lu MB)  |  ROLE: %s  |  SEAT %u (%s)%s",
            usedMb,
            totalMb,
            g_config.isMaster() ? "MASTER" : "PLAYER",
            static_cast<unsigned>(cfg.seatId),
            cfg.deviceName,
            g_cfgLoaded ? "" : " [DEFAULTS]"
        );
    } else {
        lv_obj_set_style_text_color(g_lblStorage, lv_color_hex(0xF85149), LV_PART_MAIN);
        lv_label_set_text_fmt(
            g_lblStorage,
            "SD: NOT MOUNTED (Set DIP 1 0 & insert card)  |  ROLE: %s [DEFAULTS]",
            g_config.isMaster() ? "MASTER" : "PLAYER"
        );
    }
}

void initStorageAndConfig() {
    g_sdMounted = g_storage.begin();
    g_cfgLoaded = g_config.load(g_storage);
    g_config.logSummary();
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

void onReloadSdClicked(lv_event_t* e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        Serial.println("[CrowPanel 5.0] Reloading microSD & /config.ini...");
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
    lv_obj_align(g_lblHeader, LV_ALIGN_TOP_MID, 0, 24);

    g_lblStorage = lv_label_create(scr);
    lv_obj_set_style_text_font(g_lblStorage, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_set_style_text_color(g_lblStorage, lv_color_hex(0x8B949E), LV_PART_MAIN);
    lv_label_set_text(g_lblStorage, "SD: Initializing...");
    lv_obj_align(g_lblStorage, LV_ALIGN_TOP_MID, 0, 68);

    g_lblStats = lv_label_create(scr);
    lv_obj_set_style_text_font(g_lblStats, &lv_font_montserrat_20, LV_PART_MAIN);
    lv_obj_set_style_text_color(g_lblStats, lv_color_hex(0xC9D1D9), LV_PART_MAIN);
    lv_label_set_text(g_lblStats, "Initializing telemetry & protocol heartbeat...");
    lv_obj_align(g_lblStats, LV_ALIGN_CENTER, 0, -40);

    lv_obj_t* btnTouch = lv_btn_create(scr);
    lv_obj_set_size(btnTouch, 270, 64);
    lv_obj_align(btnTouch, LV_ALIGN_CENTER, -150, 50);
    lv_obj_set_style_bg_color(btnTouch, lv_color_hex(0x238636), LV_PART_MAIN);
    lv_obj_add_event_cb(btnTouch, onTestBtnClicked, LV_EVENT_CLICKED, nullptr);

    lv_obj_t* btnTouchLbl = lv_label_create(btnTouch);
    lv_obj_set_style_text_font(btnTouchLbl, &lv_font_montserrat_20, LV_PART_MAIN);
    lv_label_set_text(btnTouchLbl, "TEST TOUCH & PING");
    lv_obj_center(btnTouchLbl);

    lv_obj_t* btnReload = lv_btn_create(scr);
    lv_obj_set_size(btnReload, 270, 64);
    lv_obj_align(btnReload, LV_ALIGN_CENTER, 150, 50);
    lv_obj_set_style_bg_color(btnReload, lv_color_hex(0x1F6FEB), LV_PART_MAIN);
    lv_obj_add_event_cb(btnReload, onReloadSdClicked, LV_EVENT_CLICKED, nullptr);

    lv_obj_t* btnReloadLbl = lv_label_create(btnReload);
    lv_obj_set_style_text_font(btnReloadLbl, &lv_font_montserrat_20, LV_PART_MAIN);
    lv_label_set_text(btnReloadLbl, "RELOAD SD CONFIG");
    lv_obj_center(btnReloadLbl);

    g_lblTouch = lv_label_create(scr);
    lv_obj_set_style_text_font(g_lblTouch, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_set_style_text_color(g_lblTouch, lv_color_hex(0x8B949E), LV_PART_MAIN);
    lv_label_set_text(g_lblTouch, "Touch Taps: 0 (Tap button above to verify GT911)");
    lv_obj_align(g_lblTouch, LV_ALIGN_CENTER, 0, 120);

    refreshStorageHud();
}

void updateHeartbeatAndHud() {
    MeshProto::HeartbeatPayload hb{};
    hb.role        = static_cast<uint8_t>(MeshProto::NodeRole::CROWPANEL_HMI);
    std::strncpy(hb.shortName, "CTRL", MeshProto::SHORT_NAME_LEN - 1);
    hb.shortName[MeshProto::SHORT_NAME_LEN - 1] = '\0';
    hb.uptimeSec   = millis() / 1000;
    hb.batteryMv   = 0;
    hb.radioTempC  = static_cast<int8_t>(temperatureRead());
    hb.freeHeapKb  = static_cast<uint16_t>(ESP.getFreeHeap() / 1024);
    hb.freePsramKb = static_cast<uint16_t>(ESP.getFreePsram() / 1024);

    MeshProto::Frame frame{};
    const size_t wireLen = MeshProto::packFrame(
        frame,
        MeshProto::MsgType::HEARTBEAT,
        g_nodeId,
        0xFFFFFFFF,
        g_seqNum++,
        hb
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

}  // namespace

void setup() {
    Serial.begin(115200);
    delay(1000);
    g_nodeId = readEfuseNodeId();

    Serial.println("=== CrowPanel Advance 5.0: Mounting microSD & Config ===");
    initStorageAndConfig();

    Serial.println("=== CrowPanel Advance 5.0: Booting Display & LVGL ===");
    if (DisplayDriver::init()) {
        buildBootHud();
    } else {
        Serial.println("[CrowPanel 5.0] FATAL: DisplayDriver::init() failed.");
    }

    updateHeartbeatAndHud();
}

void loop() {
    DisplayDriver::tick();

    const uint32_t now = millis();
    if (now - g_lastHeartbeatMs >= HEARTBEAT_INTERVAL_MS) {
        g_lastHeartbeatMs = now;
        updateHeartbeatAndHud();
    }
}