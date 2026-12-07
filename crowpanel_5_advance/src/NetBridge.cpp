#include "NetBridge.h"

#include "AppConfig.h"
#include "StorageManager.h"

#include <Arduino.h>
#include <DNSServer.h>
#include <PubSubClient.h>
#include <WebServer.h>
#include <WiFi.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace sunkpint {

namespace {

constexpr uint16_t kDnsPort           = 53;
constexpr uint16_t kHttpPort          = 80;
constexpr uint16_t kMqttBufBytes      = 320;
constexpr uint32_t kWifiRetryMs       = 15000;
constexpr uint32_t kMqttRetryMs       = 5000;
constexpr uint32_t kStatusPollMs      = 1000;
constexpr uint32_t kPortalSaveDelayMs = 350;

WiFiClient   g_wifiClient;
PubSubClient g_mqttClient(g_wifiClient);
DNSServer*   g_dnsServer  = nullptr;
WebServer*   g_webServer  = nullptr;
NetBridge*   g_activeInst = nullptr;
uint32_t     g_portalSaveMs = 0;

void copyField(char* dst, size_t dstSize, const String& src) {
    if (dst == nullptr || dstSize == 0U) return;
    std::snprintf(dst, dstSize, "%s", src.c_str());
}

void buildPortalHtml(const AppConfigData& d, char* out, size_t outSize) {
    std::snprintf(
        out, outSize,
        "<!DOCTYPE html><html><head><meta name='viewport' content='width=device-width,initial-scale=1'>"
        "<title>The Sunken Pint Setup</title>"
        "<style>body{background:#0c0a0e;color:#ede2cc;font-family:sans-serif;padding:16px;max-width:420px;margin:auto}"
        "h2{color:#e6b84c;margin-bottom:8px}label{display:block;margin-top:10px;font-size:13px;color:#9a8f80}"
        "input,select{width:100%%;padding:9px;margin-top:4px;background:#17141c;color:#ede2cc;"
        "border:1px solid #c89b3c;border-radius:6px;box-sizing:border-box}"
        "button{margin-top:18px;width:100%%;padding:12px;background:#5c4315;color:#f2cc60;"
        "border:2px solid #c89b3c;border-radius:8px;font-size:16px;font-weight:bold}</style></head><body>"
        "<h2>The Sunken Pint — Wi-Fi & MQTT</h2>"
        "<form method='POST' action='/save'>"
        "<label>Wi-Fi SSID</label><input name='ssid' value='%s' required>"
        "<label>Wi-Fi Password</label><input name='pass' type='password' value='%s'>"
        "<label>MQTT Broker Host / IP</label><input name='mhost' value='%s' placeholder='192.168.1.50'>"
        "<label>MQTT Port</label><input name='mport' type='number' value='%u'>"
        "<label>MQTT User (optional)</label><input name='muser' value='%s'>"
        "<label>MQTT Pass (optional)</label><input name='mpass' type='password' value='%s'>"
        "<label>MQTT Topic Prefix</label><input name='mpfx' value='%s'>"
        "<label>Device Role</label><select name='role'>"
        "<option value='player'%s>Player Handheld</option>"
        "<option value='master'%s>Desk Master Server</option></select>"
        "<label>Seat ID (0=Master, 1-8=Player)</label><input name='seat' type='number' min='0' max='8' value='%u'>"
        "<button type='submit'>Save & Connect</button></form></body></html>",
        d.wifiSsid, d.wifiPass, d.mqttHost, static_cast<unsigned>(d.mqttPort),
        d.mqttUser, d.mqttPass, d.mqttPrefix,
        (d.role == DeviceRole::kPlayer) ? " selected" : "",
        (d.role == DeviceRole::kMaster) ? " selected" : "",
        static_cast<unsigned>(d.seatId)
    );
}

}  // namespace

NetBridge::NetBridge()
    : config_(nullptr),
      storage_(nullptr),
      nodeId_(0),
      onRxFrame_(nullptr),
      onPortalSaved_(nullptr),
      userData_(nullptr),
      initialized_(false),
      wifiStartMs_(0),
      lastWifiRetryMs_(0),
      lastMqttRetryMs_(0),
      lastStatusPollMs_(0),
      portalConfigDirty_(false) {}

NetBridge::~NetBridge() {
    end();
}

bool NetBridge::begin(AppConfig* config,
                      StorageManager* storage,
                      uint32_t nodeId,
                      NetFrameRxCallback onRxFrame,
                      NetPortalSavedCb onPortalSaved,
                      void* userData) {
    end();
    if (config == nullptr) return false;

    config_        = config;
    storage_       = storage;
    nodeId_        = nodeId;
    onRxFrame_     = onRxFrame;
    onPortalSaved_ = onPortalSaved;
    userData_      = userData;
    g_activeInst   = this;

    std::snprintf(status_.apSsid, sizeof(status_.apSsid), "SunkenPint-Setup-%04X",
                  static_cast<unsigned>(nodeId_ & 0xFFFFU));

    g_mqttClient.setBufferSize(kMqttBufBytes);
    g_mqttClient.setKeepAlive(20);
    g_mqttClient.setCallback(mqttCallbackTrampoline);

    initialized_ = true;

    if (config_->data().wifiSsid[0] != '\0') {
        startWifiSta();
    } else {
        Serial.println("[NET] No Wi-Fi SSID in /config.ini; launching SoftAP captive portal.");
        startPortal();
    }

    refreshStatusSnapshot();
    return true;
}

void NetBridge::end() {
    stopPortal();
    if (g_mqttClient.connected()) {
        g_mqttClient.disconnect();
    }
    WiFi.disconnect(true, false);
    WiFi.mode(WIFI_OFF);
    if (g_activeInst == this) g_activeInst = nullptr;
    initialized_       = false;
    portalConfigDirty_ = false;
    status_            = NetStatus{};
}

void NetBridge::tick() {
    if (!initialized_) return;
    const uint32_t now = millis();

    if (status_.portalActive) {
        servicePortal();
        if (portalConfigDirty_ && (now - g_portalSaveMs >= kPortalSaveDelayMs)) {
            portalConfigDirty_ = false;
            if (storage_ != nullptr && config_ != nullptr) {
                config_->save(*storage_);
            }
            stopPortal();
            startWifiSta();
            if (onPortalSaved_ != nullptr) onPortalSaved_(userData_);
        }
    } else {
        serviceWifi(now);
        serviceMqtt(now);
    }

    if (now - lastStatusPollMs_ >= kStatusPollMs) {
        lastStatusPollMs_ = now;
        refreshStatusSnapshot();
    }
}

void NetBridge::startPortal() {
    if (!initialized_) return;
    if (g_mqttClient.connected()) g_mqttClient.disconnect();

    WiFi.disconnect(false, false);
    WiFi.mode(WIFI_AP);
    WiFi.softAP(status_.apSsid);

    if (g_dnsServer == nullptr) g_dnsServer = new DNSServer();
    g_dnsServer->start(kDnsPort, "*", WiFi.softAPIP());

    if (g_webServer == nullptr) g_webServer = new WebServer(kHttpPort);

    auto handleRoot = [this]() {
        char* html = static_cast<char*>(ps_malloc(2400));
        if (html == nullptr) html = static_cast<char*>(std::malloc(2400));
        if (html == nullptr) {
            g_webServer->send(500, "text/plain", "OOM");
            return;
        }
        buildPortalHtml(config_->data(), html, 2400);
        g_webServer->send(200, "text/html", html);
        std::free(html);
    };

    g_webServer->on("/", HTTP_GET, handleRoot);
    g_webServer->on("/save", HTTP_POST, [this]() {
        AppConfigData& d = config_->mutableData();
        if (g_webServer->hasArg("ssid"))  copyField(d.wifiSsid, sizeof(d.wifiSsid), g_webServer->arg("ssid"));
        if (g_webServer->hasArg("pass"))  copyField(d.wifiPass, sizeof(d.wifiPass), g_webServer->arg("pass"));
        if (g_webServer->hasArg("mhost")) copyField(d.mqttHost, sizeof(d.mqttHost), g_webServer->arg("mhost"));
        if (g_webServer->hasArg("mport")) {
            const unsigned long p = std::strtoul(g_webServer->arg("mport").c_str(), nullptr, 10);
            if (p >= 1UL && p <= 65535UL) d.mqttPort = static_cast<uint16_t>(p);
        }
        if (g_webServer->hasArg("muser")) copyField(d.mqttUser, sizeof(d.mqttUser), g_webServer->arg("muser"));
        if (g_webServer->hasArg("mpass")) copyField(d.mqttPass, sizeof(d.mqttPass), g_webServer->arg("mpass"));
        if (g_webServer->hasArg("mpfx"))  copyField(d.mqttPrefix, sizeof(d.mqttPrefix), g_webServer->arg("mpfx"));
        if (g_webServer->hasArg("role")) {
            d.role = (g_webServer->arg("role") == "master") ? DeviceRole::kMaster : DeviceRole::kPlayer;
        }
        if (g_webServer->hasArg("seat")) {
            const unsigned long s = std::strtoul(g_webServer->arg("seat").c_str(), nullptr, 10);
            if (s <= 8UL) d.seatId = static_cast<uint8_t>(s);
        }

        g_webServer->send(200, "text/html",
                          "<html><body style='background:#0c0a0e;color:#e6b84c;font-family:sans-serif;padding:24px'>"
                          "<h2>Saved!</h2><p>Connecting to Wi-Fi & MQTT now. You may close this page.</p></body></html>");
        portalConfigDirty_ = true;
        g_portalSaveMs     = millis();
        Serial.printf("[NET] Portal saved: SSID='%s' MQTT='%s:%u'\n",
                      d.wifiSsid, d.mqttHost, static_cast<unsigned>(d.mqttPort));
    });
    g_webServer->onNotFound(handleRoot);
    g_webServer->begin();

    status_.portalActive  = true;
    status_.wifiConnected = false;
    status_.mqttConnected = false;
    status_.state         = NetState::kPortalActive;
    std::snprintf(status_.ipStr, sizeof(status_.ipStr), "%s", WiFi.softAPIP().toString().c_str());
    Serial.printf("[NET] Captive Portal active: SSID='%s' IP=%s\n", status_.apSsid, status_.ipStr);
}

void NetBridge::stopPortal() {
    if (g_webServer != nullptr) {
        g_webServer->stop();
        delete g_webServer;
        g_webServer = nullptr;
    }
    if (g_dnsServer != nullptr) {
        g_dnsServer->stop();
        delete g_dnsServer;
        g_dnsServer = nullptr;
    }
    if (status_.portalActive) {
        WiFi.softAPdisconnect(true);
        status_.portalActive = false;
        Serial.println("[NET] Captive Portal stopped.");
    }
}

void NetBridge::reconnect() {
    if (!initialized_) return;
    stopPortal();
    if (g_mqttClient.connected()) g_mqttClient.disconnect();
    if (config_->data().wifiSsid[0] != '\0') {
        startWifiSta();
    } else {
        startPortal();
    }
}

bool NetBridge::publishRawFrame(const uint8_t* wireBytes,
                                size_t wireLen,
                                const char* subtopic,
                                bool retained) {
    if (!initialized_ || !g_mqttClient.connected() || wireBytes == nullptr || wireLen == 0U) {
        return false;
    }
    char topic[64];
    buildTopic((subtopic != nullptr) ? subtopic : "frames", topic, sizeof(topic));
    const bool ok = g_mqttClient.publish(topic, wireBytes, static_cast<unsigned int>(wireLen), retained);
    if (ok) ++status_.txFrames;
    return ok;
}

const NetStatus& NetBridge::status() const {
    return status_;
}

const char* NetBridge::stateName(NetState state) {
    switch (state) {
        case NetState::kPortalActive: return "PORTAL";
        case NetState::kWifiConnect:  return "WIFI...";
        case NetState::kWifiReady:    return "WIFI OK";
        case NetState::kMqttReady:    return "MQTT OK";
        case NetState::kOffline:
        default:                      return "OFFLINE";
    }
}

void NetBridge::logStatus() const {
    Serial.printf("[NET] State=%s | IP=%s | RSSI=%d dBm | MQTT=%s | TX=%lu RX=%lu BAD=%lu\n",
                  stateName(status_.state), status_.ipStr, static_cast<int>(status_.rssiDbm),
                  status_.mqttConnected ? "CONNECTED" : "DISCONNECTED",
                  static_cast<unsigned long>(status_.txFrames),
                  static_cast<unsigned long>(status_.rxFrames),
                  static_cast<unsigned long>(status_.rxBadCrc));
}

void NetBridge::startWifiSta() {
    const AppConfigData& d = config_->data();
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(d.wifiSsid, d.wifiPass);
    wifiStartMs_     = millis();
    lastWifiRetryMs_ = wifiStartMs_;
    status_.state    = NetState::kWifiConnect;
    Serial.printf("[NET] Connecting to Wi-Fi SSID '%s'...\n", d.wifiSsid);
}

void NetBridge::servicePortal() {
    if (g_dnsServer != nullptr) g_dnsServer->processNextRequest();
    if (g_webServer != nullptr) g_webServer->handleClient();
}

void NetBridge::serviceWifi(uint32_t now) {
    if (config_->data().wifiSsid[0] == '\0') return;

    const wl_status_t st = WiFi.status();
    if (st == WL_CONNECTED) {
        if (!status_.wifiConnected) {
            status_.wifiConnected = true;
            std::snprintf(status_.ipStr, sizeof(status_.ipStr), "%s", WiFi.localIP().toString().c_str());
            Serial.printf("[NET] Wi-Fi connected! IP=%s RSSI=%d dBm\n",
                          status_.ipStr, static_cast<int>(WiFi.RSSI()));
        }
        return;
    }

    if (status_.wifiConnected) {
        status_.wifiConnected = false;
        status_.mqttConnected = false;
        Serial.println("[NET] Wi-Fi link lost; retrying...");
    }

    if (now - lastWifiRetryMs_ >= kWifiRetryMs) {
        lastWifiRetryMs_ = now;
        WiFi.disconnect(false, false);
        WiFi.begin(config_->data().wifiSsid, config_->data().wifiPass);
    }
}

void NetBridge::serviceMqtt(uint32_t now) {
    if (!status_.wifiConnected || config_->data().mqttHost[0] == '\0') {
        status_.mqttConnected = false;
        return;
    }

    if (g_mqttClient.connected()) {
        g_mqttClient.loop();
        status_.mqttConnected = true;
        return;
    }

    status_.mqttConnected = false;
    if (now - lastMqttRetryMs_ >= kMqttRetryMs) {
        lastMqttRetryMs_ = now;
        connectMqtt();
    }
}

bool NetBridge::connectMqtt() {
    const AppConfigData& d = config_->data();
    g_mqttClient.setServer(d.mqttHost, d.mqttPort);

    char clientId[32];
    std::snprintf(clientId, sizeof(clientId), "sunkpint-%08lX", static_cast<unsigned long>(nodeId_));

    bool connected = false;
    if (d.mqttUser[0] != '\0') {
        connected = g_mqttClient.connect(clientId, d.mqttUser, d.mqttPass);
    } else {
        connected = g_mqttClient.connect(clientId);
    }

    if (!connected) {
        Serial.printf("[NET] MQTT connect to %s:%u failed (rc=%d)\n",
                      d.mqttHost, static_cast<unsigned>(d.mqttPort), g_mqttClient.state());
        return false;
    }

    char subFrames[64];
    char subDaily[64];
    buildTopic("frames", subFrames, sizeof(subFrames));
    buildTopic("daily", subDaily, sizeof(subDaily));
    g_mqttClient.subscribe(subFrames);
    g_mqttClient.subscribe(subDaily);
    status_.mqttConnected = true;
    Serial.printf("[NET] MQTT connected (%s:%u), subscribed '%s' & '%s'\n",
                  d.mqttHost, static_cast<unsigned>(d.mqttPort), subFrames, subDaily);
    return true;
}

void NetBridge::buildTopic(const char* subtopic, char* outBuf, size_t outSize) const {
    const char* pfx = (config_ != nullptr && config_->data().mqttPrefix[0] != '\0')
                          ? config_->data().mqttPrefix
                          : "sunkpint";
    std::snprintf(outBuf, outSize, "%s/%s", pfx, subtopic);
}

void NetBridge::refreshStatusSnapshot() {
    if (status_.portalActive) {
        status_.state   = NetState::kPortalActive;
        status_.rssiDbm = 0;
        return;
    }
    if (WiFi.status() == WL_CONNECTED) {
        status_.wifiConnected = true;
        status_.rssiDbm       = static_cast<int8_t>(WiFi.RSSI());
        std::snprintf(status_.ipStr, sizeof(status_.ipStr), "%s", WiFi.localIP().toString().c_str());
        status_.mqttConnected = g_mqttClient.connected();
        status_.state         = status_.mqttConnected ? NetState::kMqttReady : NetState::kWifiReady;
    } else {
        status_.wifiConnected = false;
        status_.mqttConnected = false;
        status_.rssiDbm       = 0;
        std::snprintf(status_.ipStr, sizeof(status_.ipStr), "0.0.0.0");
        status_.state         = (config_->data().wifiSsid[0] != '\0') ? NetState::kWifiConnect : NetState::kOffline;
    }
}

void NetBridge::mqttCallbackTrampoline(char* topic, uint8_t* payload, unsigned int length) {
    if (g_activeInst != nullptr) {
        g_activeInst->handleMqttMessage(topic, payload, static_cast<size_t>(length));
    }
}

void NetBridge::handleMqttMessage(const char* /*topic*/, const uint8_t* payload, size_t length) {
    MeshProto::Frame frame{};
    if (!MeshProto::validateRawFrame(payload, length, frame)) {
        ++status_.rxBadCrc;
        return;
    }
    // Ignore our own broadcast frames echoed back by the MQTT broker
    if (frame.header.srcNodeId == nodeId_) {
        return;
    }
    ++status_.rxFrames;
    if (onRxFrame_ != nullptr) {
        onRxFrame_(frame, userData_);
    }
}

}  // namespace sunkpint