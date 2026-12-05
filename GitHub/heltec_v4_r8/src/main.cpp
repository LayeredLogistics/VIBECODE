#include <Arduino.h>
#include <esp_mac.h>
#include "Protocol.h"

namespace {
uint32_t g_nodeId = 0;
uint16_t g_seqNum = 0;
uint32_t g_lastHeartbeatMs = 0;
constexpr uint32_t HEARTBEAT_INTERVAL_MS = 5000;

uint32_t readEfuseNodeId() {
    uint8_t mac[6] = {0};
    esp_efuse_mac_get_default(mac);
    return (static_cast<uint32_t>(mac[2]) << 24) |
           (static_cast<uint32_t>(mac[3]) << 16) |
           (static_cast<uint32_t>(mac[4]) << 8)  |
           static_cast<uint32_t>(mac[5]);
}

void sendTestHeartbeat() {
    MeshProto::HeartbeatPayload hb{};
    hb.role        = static_cast<uint8_t>(MeshProto::NodeRole::HELTEC_V4_RF);
    std::strncpy(hb.shortName, "6SN7", MeshProto::SHORT_NAME_LEN - 1);
    hb.shortName[MeshProto::SHORT_NAME_LEN - 1] = '\0';
    hb.uptimeSec   = millis() / 1000;
    hb.batteryMv   = 4150;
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

    Serial.printf("[Heltec V4 R8] Node=0x%08lX | Seq=%u | WireLen=%u | CRC_OK=%d | Heap=%uKB\n",
                  static_cast<unsigned long>(g_nodeId),
                  verified.header.seqNum,
                  static_cast<unsigned int>(wireLen),
                  ok ? 1 : 0,
                  hb.freeHeapKb);
}
} // namespace

void setup() {
    Serial.begin(115200);
    delay(1500);
    g_nodeId = readEfuseNodeId();
    Serial.println("=== Heltec V4 R8 Base Firmware Booted ===");
    sendTestHeartbeat();
}

void loop() {
    const uint32_t now = millis();
    if (now - g_lastHeartbeatMs >= HEARTBEAT_INTERVAL_MS) {
        g_lastHeartbeatMs = now;
        sendTestHeartbeat();
    }
}