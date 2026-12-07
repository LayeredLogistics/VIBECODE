#pragma once

#include "Protocol.h"

#include <cstddef>
#include <cstdint>

namespace sunkpint {

class AppConfig;
class StorageManager;

enum class NetState : uint8_t {
    kOffline      = 0,
    kPortalActive = 1,
    kWifiConnect  = 2,
    kWifiReady    = 3,
    kMqttReady    = 4
};

struct NetStatus {
    NetState state         = NetState::kOffline;
    bool     wifiConnected = false;
    bool     mqttConnected = false;
    bool     portalActive  = false;
    int8_t   rssiDbm       = 0;
    uint32_t txFrames      = 0;
    uint32_t rxFrames      = 0;
    uint32_t rxBadCrc      = 0;
    char     ipStr[20]     = "0.0.0.0";
    char     apSsid[32]    = "";
};

using NetFrameRxCallback   = void (*)(const MeshProto::Frame& frame, void* userData);
using NetPortalSavedCb     = void (*)(void* userData);

class NetBridge {
public:
    NetBridge();
    ~NetBridge();

    NetBridge(const NetBridge&) = delete;
    NetBridge& operator=(const NetBridge&) = delete;

    // Starts non-blocking Wi-Fi STA (if SSID configured) or SoftAP captive portal fallback.
    bool begin(AppConfig* config,
               StorageManager* storage,
               uint32_t nodeId,
               NetFrameRxCallback onRxFrame = nullptr,
               NetPortalSavedCb onPortalSaved = nullptr,
               void* userData = nullptr);

    void end();

    // Non-blocking service call for main loop(): handles Wi-Fi reconnect, portal HTTP/DNS, and MQTT.
    void tick();

    // Manually start or stop the SoftAP captive portal (e.g., via Serial CLI or SYS button).
    void startPortal();
    void stopPortal();

    // Reconnect Wi-Fi & MQTT using current AppConfig values.
    void reconnect();

    // Publishes a raw serialized MeshProto::Frame (header + payload + CRC16) over MQTT.
    bool publishRawFrame(const uint8_t* wireBytes,
                         size_t wireLen,
                         const char* subtopic = "frames",
                         bool retained = false);

    // Convenience helper: packs a typed MeshProto payload and publishes over MQTT.
    template <typename T>
    bool publishPayload(MeshProto::MsgType type,
                        uint32_t dstNodeId,
                        uint16_t seqNum,
                        const T& payload,
                        const char* subtopic = "frames",
                        bool retained = false) {
        MeshProto::Frame frame{};
        const size_t wireLen = MeshProto::packFrame(
            frame, type, nodeId_, dstNodeId, seqNum, payload
        );
        if (wireLen == 0U) return false;
        return publishRawFrame(reinterpret_cast<const uint8_t*>(&frame.header), wireLen, subtopic, retained);
    }

    const NetStatus& status() const;
    static const char* stateName(NetState state);
    void logStatus() const;

private:
    void startWifiSta();
    void servicePortal();
    void serviceWifi(uint32_t now);
    void serviceMqtt(uint32_t now);
    bool connectMqtt();
    void buildTopic(const char* subtopic, char* outBuf, size_t outSize) const;
    void refreshStatusSnapshot();

    static void mqttCallbackTrampoline(char* topic, uint8_t* payload, unsigned int length);
    void handleMqttMessage(const char* topic, const uint8_t* payload, size_t length);

    AppConfig*         config_;
    StorageManager*    storage_;
    uint32_t           nodeId_;
    NetFrameRxCallback onRxFrame_;
    NetPortalSavedCb   onPortalSaved_;
    void*              userData_;

    bool     initialized_;
    uint32_t wifiStartMs_;
    uint32_t lastWifiRetryMs_;
    uint32_t lastMqttRetryMs_;
    uint32_t lastStatusPollMs_;
    bool     portalConfigDirty_;

    NetStatus status_{};
};

}  // namespace sunkpint