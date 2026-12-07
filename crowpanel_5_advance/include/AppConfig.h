#pragma once

#include <cstddef>
#include <cstdint>

namespace sunkpint {

class StorageManager;

constexpr const char* kConfigFilePath = "/config.ini";

enum class DeviceRole : uint8_t {
    kPlayer = 0,
    kMaster = 1
};

struct AppConfigData {
    DeviceRole role = DeviceRole::kPlayer;
    uint8_t seatId = 1;  // 0 = Desk Master, 1..8 = Player seats
    char deviceName[32] = "Dungeoneer-1";

    // Persistent player selection (matches GameData ClassDef::id)
    char starterClass[24] = "keg_knight";

    // Home Wi-Fi credentials (populated via config.ini or future captive portal)
    char wifiSsid[64] = "";
    char wifiPass[64] = "";

    // Central MQTT relay for 8-player home-Wi-Fi sync
    char mqttHost[96] = "";
    uint16_t mqttPort = 1883;
    char mqttUser[48] = "";
    char mqttPass[48] = "";
    char mqttPrefix[32] = "sunkpint";

    // Two-Tier Remote Wi-Fi OTA endpoints
    char otaManifestUrl[128] = "";
    char otaFirmwareUrl[128] = "";
    bool otaAutoCheck = true;

    // Gemini AI Director & TTS (active only when role=master)
    char geminiApiKey[96] = "";
    char geminiModel[48] = "gemini-2.5-flash";
    char geminiTtsModel[48] = "gemini-3.8-flash-tts";

    // Local hardware preferences
    uint8_t volume = 75;       // 0..100 (SFX / tones / WAVs)
    uint8_t voiceVolume = 85;  // 0..100 (TTS / voice PCM)
    bool muted = false;
    uint8_t brightness = 85;   // 10..100
};

class AppConfig {
public:
    AppConfig();

    void resetDefaults();
    bool load(StorageManager& storage);
    bool save(StorageManager& storage) const;

    const AppConfigData& data() const;
    AppConfigData& mutableData();

    // Updates starterClass if non-empty and changed. Returns true when modified.
    bool setStarterClass(const char* classId);

    bool isMaster() const;
    const char* roleName() const;
    void logSummary() const;

private:
    bool applyKeyValue(const char* key, const char* value);
    static void copySafe(char* dst, size_t dstSize, const char* src);
    static char* trimInPlace(char* str);
    static bool equalsIgnoreCase(const char* a, const char* b);
    static bool parseBool(const char* value, bool fallback);
    static uint32_t parseUint(const char* value, uint32_t minVal, uint32_t maxVal, uint32_t fallback);

    AppConfigData data_;
};

}  // namespace sunkpint