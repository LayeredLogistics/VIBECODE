#include <Arduino.h>
#include <esp_mac.h>
#include <lvgl.h>
#include "Protocol.h"
#include "DisplayDriver.h"

namespace {
uint32_t g_nodeId = 0;
uint16_t g_seqNum = 0;
uint32_t g_touchCount = 0;
uint32_t g_lastHeartbeatMs = 0;
constexpr uint32_t HEARTBEAT_INTERVAL_MS = 2000;

lv_obj_t* g_lblHeader = nullptr;
lv_obj_t* g_lblStats  = nullptr;
lv_obj_t* g_lblTouch  = nullptr;

uint32_t readEfuseNodeId() {
    uint8_t mac[6] = {0};
    esp_efuse_mac_get_default(mac);
    return (static_cast<uint32_t>(mac[2]) << 24) |
           (static_cast<uint32_t>(mac[3]) << 16) |
           (static_cast<uint32_t>(mac[4]) << 8)  |
           static_cast<uint32_t>(mac[5]);
}

void onTestBtnClicked(lv_event_t* e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        ++g_touchCount;
        if (g_lblTouch) {
            lv_label_set_text_fmt(g_lblTouch, "Touch Taps: %lu (GT911 OK)", static_cast<unsigned long>(g_touchCount));
        }
        Serial.printf("[CrowPanel 5.0] Touch button clicked! Count=%lu\n", static_cast<unsigned long>(g_touchCount));
    }
}

void buildBootHud() {
    lv_obj_t* scr = lv_scr_act();
    lv_obj_set_style_bg_color(scr, lv_color_hex(0x0D1117), LV_PART_MAIN);

    g_lblHeader = lv_label_create(scr);
    lv_obj_set_style_text_font(g_lblHeader, &lv_font_montserrat_24, LV_PART_MAIN);
    lv_obj_set_style_text_color(g_lblHeader, lv_color_hex(0x58A6FF), LV_PART_MAIN);
    lv_label_set_text_fmt(g_lblHeader, "CROWPANEL ADVANCE 5.0  |  NODE 0x%08lX", static_cast<unsigned long>(g_nodeId));
    lv_obj_align(g_lblHeader, LV_ALIGN_TOP_MID, 0, 32);

    g_lblStats = lv_label_create(scr);
    lv_obj_set_style_text_font(g_lblStats, &lv_font_montserrat_20, LV_PART_MAIN);
    lv_obj_set_style_text_color(g_lblStats, lv_color_hex(0xC9D1D9), LV_PART_MAIN);
    lv_label_set_text(g_lblStats, "Initializing telemetry & protocol heartbeat...");
    lv_obj_align(g_lblStats, LV_ALIGN_CENTER, 0, -40);

    lv_obj_t* btn = lv_btn_create(scr);
    lv_obj_set_size(btn, 280, 64);
    lv_obj_align(btn, LV_ALIGN_CENTER, 0, 50);
    lv_obj_set_style_bg_color(btn, lv_color_hex(0x238636), LV_PART_MAIN);
    lv_obj_add_event_cb(btn, onTestBtnClicked, LV_EVENT_CLICKED, nullptr);

    lv_obj_t* btnLbl = lv_label_create(btn);
    lv_obj_set_style_text_font(btnLbl, &lv_font_montserrat_20, LV_PART_MAIN);
    lv_label_set_text(btnLbl, "TEST TOUCH & PING");
    lv_obj_center(btnLbl);

    g_lblTouch = lv_label_create(scr);
    lv_obj_set_style_text_font(g_lblTouch, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_set_style_text_color(g_lblTouch, lv_color_hex(0x8B949E), LV_PART_MAIN);
    lv_label_set_text(g_lblTouch, "Touch Taps: 0 (Tap button above to verify GT911)");
    lv_obj_align(g_lblTouch, LV_ALIGN_CENTER, 0, 115);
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
} // namespace

void setup() {
    Serial.begin(115200);
    delay(1000);
    g_nodeId = readEfuseNodeId();

    Serial.println("=== CrowPanel Advance 5.0 Booting Display & LVGL ===");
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