#include "AppConfig.h"

#include "StorageManager.h"

#include <Arduino.h>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace sunkpint {

namespace {

constexpr size_t kConfigIoBufferBytes = 2048;

char* allocConfigBuffer() {
    void* ptr = ps_malloc(kConfigIoBufferBytes);
    if (ptr == nullptr) {
        ptr = std::malloc(kConfigIoBufferBytes);
    }
    return static_cast<char*>(ptr);
}

}  // namespace

AppConfig::AppConfig() {
    resetDefaults();
}

void AppConfig::resetDefaults() {
    data_ = AppConfigData{};
}

bool AppConfig::load(StorageManager& storage) {
    resetDefaults();

    if (!storage.isMounted()) {
        Serial.println("[CFG] LittleFS not mounted; using built-in defaults (role=player).");
        return false;
    }

    if (!storage.exists(kConfigFilePath)) {
        Serial.println("[CFG] /config.ini missing; creating starter template on LittleFS...");
        return save(storage);
    }

    char* buf = allocConfigBuffer();
    if (buf == nullptr) {
        Serial.println("[CFG] ERROR: Failed to allocate INI read buffer.");
        return false;
    }

    const size_t bytesRead = storage.readTextFile(kConfigFilePath, buf, kConfigIoBufferBytes);
    if (bytesRead == 0) {
        Serial.println("[CFG] WARNING: /config.ini is empty; keeping defaults.");
        std::free(buf);
        return false;
    }

    char* cursor = buf;
    while (*cursor != '\0') {
        char* lineEnd = std::strchr(cursor, '\n');
        if (lineEnd != nullptr) {
            *lineEnd = '\0';
        }

        char* line = trimInPlace(cursor);
        if (line[0] != '\0' && line[0] != '#' && line[0] != ';' && line[0] != '[') {
            char* eq = std::strchr(line, '=');
            if (eq != nullptr) {
                *eq = '\0';
                const char* key = trimInPlace(line);
                const char* value = trimInPlace(eq + 1);
                applyKeyValue(key, value);
            }
        }

        if (lineEnd == nullptr) {
            break;
        }
        cursor = lineEnd + 1;
    }

    std::free(buf);

    if (data_.geminiModel[0] == '\0' || equalsIgnoreCase(data_.geminiModel, "gemini-2.5-flash")) {
        copySafe(data_.geminiModel, sizeof(data_.geminiModel), "gemini-3.5-flash-lite");
        save(storage);
    }

    Serial.println("[CFG] Loaded /config.ini successfully.");
    return true;
}

bool AppConfig::save(StorageManager& storage) const {
    if (!storage.isMounted()) {
        Serial.println("[CFG] ERROR: Cannot save /config.ini; LittleFS not mounted.");
        return false;
    }

    char* buf = allocConfigBuffer();
    if (buf == nullptr) {
        Serial.println("[CFG] ERROR: Failed to allocate INI write buffer.");
        return false;
    }

    const int written = std::snprintf(
        buf,
        kConfigIoBufferBytes,
        "# Dungeons & Dumbasses: The Sunken Pint - Device Config\n"
        "[device]\n"
        "role=%s\n"
        "seat_id=%u\n"
        "device_name=%s\n"
        "\n"
        "[player]\n"
        "starter_class=%s\n"
        "\n"
        "[wifi]\n"
        "wifi_ssid=%s\n"
        "wifi_pass=%s\n"
        "\n"
        "[mqtt]\n"
        "mqtt_host=%s\n"
        "mqtt_port=%u\n"
        "mqtt_user=%s\n"
        "mqtt_pass=%s\n"
        "mqtt_prefix=%s\n"
        "\n"
        "[ota]\n"
        "ota_manifest_url=%s\n"
        "ota_firmware_url=%s\n"
        "ota_auto_check=%s\n"
        "\n"
        "[gemini]\n"
        "gemini_api_key=%s\n"
        "gemini_model=%s\n"
        "gemini_tts_model=%s\n"
        "ai_daily_cap=%u\n"
        "ai_used_today=%u\n"
        "ai_quota_day=%lu\n"
        "\n"
        "[hardware]\n"
        "volume=%u\n"
        "voice_volume=%u\n"
        "muted=%s\n"
        "brightness=%u\n",
        roleName(),
        static_cast<unsigned>(data_.seatId),
        data_.deviceName,
        data_.starterClass,
        data_.wifiSsid,
        data_.wifiPass,
        data_.mqttHost,
        static_cast<unsigned>(data_.mqttPort),
        data_.mqttUser,
        data_.mqttPass,
        data_.mqttPrefix,
        data_.otaManifestUrl,
        data_.otaFirmwareUrl,
        data_.otaAutoCheck ? "true" : "false",
        data_.geminiApiKey,
        data_.geminiModel,
        data_.geminiTtsModel,
        static_cast<unsigned>(data_.aiDailyCap),
        static_cast<unsigned>(data_.aiUsedToday),
        static_cast<unsigned long>(data_.aiQuotaDay),
        static_cast<unsigned>(data_.volume),
        static_cast<unsigned>(data_.voiceVolume),
        data_.muted ? "true" : "false",
        static_cast<unsigned>(data_.brightness));

    bool ok = false;
    if (written > 0 && static_cast<size_t>(written) < kConfigIoBufferBytes) {
        ok = storage.writeTextFileAtomic(kConfigFilePath, buf, static_cast<size_t>(written));
    } else {
        Serial.println("[CFG] ERROR: Config exceeded 2KB buffer.");
    }

    std::free(buf);
    if (ok) {
        Serial.println("[CFG] Saved /config.ini atomically.");
    }
    return ok;
}

const AppConfigData& AppConfig::data() const {
    return data_;
}

AppConfigData& AppConfig::mutableData() {
    return data_;
}

bool AppConfig::setStarterClass(const char* classId) {
    if (classId == nullptr || classId[0] == '\0') {
        return false;
    }
    if (equalsIgnoreCase(data_.starterClass, classId)) {
        return false;
    }
    copySafe(data_.starterClass, sizeof(data_.starterClass), classId);
    return true;
}

const char* AppConfig::effectiveGeminiApiKey() const {
    if (data_.geminiApiKey[0] != '\0') {
        return data_.geminiApiKey;
    }
    return kDefaultGeminiApiKey;
}

bool AppConfig::hasEffectiveGeminiApiKey() const {
    const char* key = effectiveGeminiApiKey();
    return (key != nullptr && key[0] != '\0');
}

bool AppConfig::syncApiQuotaDay(uint32_t dayStamp) {
    if (dayStamp == 0U || dayStamp == data_.aiQuotaDay) {
        return false;
    }
    data_.aiQuotaDay  = dayStamp;
    data_.aiUsedToday = 0;
    return true;
}

bool AppConfig::canConsumeApiQuota() const {
    return data_.aiUsedToday < data_.aiDailyCap;
}

bool AppConfig::consumeApiQuota() {
    if (!canConsumeApiQuota()) {
        return false;
    }
    ++data_.aiUsedToday;
    return true;
}

uint16_t AppConfig::remainingApiQuota() const {
    return (data_.aiUsedToday < data_.aiDailyCap)
               ? static_cast<uint16_t>(data_.aiDailyCap - data_.aiUsedToday)
               : 0U;
}

bool AppConfig::isMaster() const {
    return data_.role == DeviceRole::kMaster;
}

const char* AppConfig::roleName() const {
    return isMaster() ? "master" : "player";
}

void AppConfig::logSummary() const {
    const char* keySrc = data_.geminiApiKey[0] ? "<override>"
                                               : (hasEffectiveGeminiApiKey() ? "<baked>" : "<unset>");
    Serial.printf("[CFG] Role=%s | Seat=%u | Name=%s | Class=%s\n",
                  roleName(),
                  static_cast<unsigned>(data_.seatId),
                  data_.deviceName,
                  data_.starterClass[0] ? data_.starterClass : "<unset>");
    Serial.printf("[CFG] WiFi=%s (%s) | MQTT=%s:%u (prefix=%s)\n",
                  data_.wifiSsid[0] ? data_.wifiSsid : "<unset>",
                  data_.wifiPass[0] ? "pass set" : "no pass",
                  data_.mqttHost[0] ? data_.mqttHost : "<unset>",
                  static_cast<unsigned>(data_.mqttPort),
                  data_.mqttPrefix);
    Serial.printf("[CFG] OTA auto=%s | Gemini=%s (%u/%u) | SFX=%u%% | Voice=%u%% (mute=%s) | Bright=%u%%\n",
                  data_.otaAutoCheck ? "on" : "off",
                  keySrc,
                  static_cast<unsigned>(data_.aiUsedToday),
                  static_cast<unsigned>(data_.aiDailyCap),
                  static_cast<unsigned>(data_.volume),
                  static_cast<unsigned>(data_.voiceVolume),
                  data_.muted ? "yes" : "no",
                  static_cast<unsigned>(data_.brightness));
}

bool AppConfig::applyKeyValue(const char* key, const char* value) {
    if (equalsIgnoreCase(key, "role")) {
        data_.role = equalsIgnoreCase(value, "master") ? DeviceRole::kMaster : DeviceRole::kPlayer;
        return true;
    }
    if (equalsIgnoreCase(key, "seat_id")) {
        data_.seatId = static_cast<uint8_t>(parseUint(value, 0, 8, data_.seatId));
        return true;
    }
    if (equalsIgnoreCase(key, "device_name")) {
        copySafe(data_.deviceName, sizeof(data_.deviceName), value);
        return true;
    }
    if (equalsIgnoreCase(key, "starter_class")) {
        if (value != nullptr && value[0] != '\0') {
            copySafe(data_.starterClass, sizeof(data_.starterClass), value);
        }
        return true;
    }
    if (equalsIgnoreCase(key, "wifi_ssid")) {
        copySafe(data_.wifiSsid, sizeof(data_.wifiSsid), value);
        return true;
    }
    if (equalsIgnoreCase(key, "wifi_pass")) {
        copySafe(data_.wifiPass, sizeof(data_.wifiPass), value);
        return true;
    }
    if (equalsIgnoreCase(key, "mqtt_host")) {
        copySafe(data_.mqttHost, sizeof(data_.mqttHost), value);
        return true;
    }
    if (equalsIgnoreCase(key, "mqtt_port")) {
        data_.mqttPort = static_cast<uint16_t>(parseUint(value, 1, 65535, data_.mqttPort));
        return true;
    }
    if (equalsIgnoreCase(key, "mqtt_user")) {
        copySafe(data_.mqttUser, sizeof(data_.mqttUser), value);
        return true;
    }
    if (equalsIgnoreCase(key, "mqtt_pass")) {
        copySafe(data_.mqttPass, sizeof(data_.mqttPass), value);
        return true;
    }
    if (equalsIgnoreCase(key, "mqtt_prefix")) {
        copySafe(data_.mqttPrefix, sizeof(data_.mqttPrefix), value);
        return true;
    }
    if (equalsIgnoreCase(key, "ota_manifest_url")) {
        copySafe(data_.otaManifestUrl, sizeof(data_.otaManifestUrl), value);
        return true;
    }
    if (equalsIgnoreCase(key, "ota_firmware_url")) {
        copySafe(data_.otaFirmwareUrl, sizeof(data_.otaFirmwareUrl), value);
        return true;
    }
    if (equalsIgnoreCase(key, "ota_auto_check")) {
        data_.otaAutoCheck = parseBool(value, data_.otaAutoCheck);
        return true;
    }
    if (equalsIgnoreCase(key, "gemini_api_key")) {
        copySafe(data_.geminiApiKey, sizeof(data_.geminiApiKey), value);
        return true;
    }
    if (equalsIgnoreCase(key, "gemini_model")) {
        if (value != nullptr && value[0] != '\0' && !equalsIgnoreCase(value, "gemini-2.5-flash")) {
            copySafe(data_.geminiModel, sizeof(data_.geminiModel), value);
        }
        return true;
    }
    if (equalsIgnoreCase(key, "gemini_tts_model")) {
        if (value != nullptr && value[0] != '\0') {
            copySafe(data_.geminiTtsModel, sizeof(data_.geminiTtsModel), value);
        }
        return true;
    }
    if (equalsIgnoreCase(key, "ai_daily_cap")) {
        data_.aiDailyCap = static_cast<uint16_t>(parseUint(value, 1, 500, data_.aiDailyCap));
        return true;
    }
    if (equalsIgnoreCase(key, "ai_used_today")) {
        data_.aiUsedToday = static_cast<uint16_t>(parseUint(value, 0, 500, data_.aiUsedToday));
        return true;
    }
    if (equalsIgnoreCase(key, "ai_quota_day")) {
        data_.aiQuotaDay = parseUint(value, 0, 99999999U, data_.aiQuotaDay);
        return true;
    }
    if (equalsIgnoreCase(key, "volume")) {
        data_.volume = static_cast<uint8_t>(parseUint(value, 0, 100, data_.volume));
        return true;
    }
    if (equalsIgnoreCase(key, "voice_volume")) {
        data_.voiceVolume = static_cast<uint8_t>(parseUint(value, 0, 100, data_.voiceVolume));
        return true;
    }
    if (equalsIgnoreCase(key, "muted")) {
        data_.muted = parseBool(value, data_.muted);
        return true;
    }
    if (equalsIgnoreCase(key, "brightness")) {
        data_.brightness = static_cast<uint8_t>(parseUint(value, 10, 100, data_.brightness));
        return true;
    }
    return false;
}

void AppConfig::copySafe(char* dst, size_t dstSize, const char* src) {
    if (dst == nullptr || dstSize == 0) {
        return;
    }
    if (src == nullptr) {
        dst[0] = '\0';
        return;
    }
    size_t len = std::strlen(src);
    if (len >= dstSize) {
        len = dstSize - 1;
    }
    std::memcpy(dst, src, len);
    dst[len] = '\0';
}

char* AppConfig::trimInPlace(char* str) {
    if (str == nullptr) {
        return nullptr;
    }
    while (*str != '\0' && std::isspace(static_cast<unsigned char>(*str))) {
        ++str;
    }
    size_t len = std::strlen(str);
    while (len > 0 && std::isspace(static_cast<unsigned char>(str[len - 1]))) {
        str[--len] = '\0';
    }
    return str;
}

bool AppConfig::equalsIgnoreCase(const char* a, const char* b) {
    if (a == nullptr || b == nullptr) {
        return false;
    }
    while (*a != '\0' && *b != '\0') {
        if (std::tolower(static_cast<unsigned char>(*a)) !=
            std::tolower(static_cast<unsigned char>(*b))) {
            return false;
        }
        ++a;
        ++b;
    }
    return (*a == '\0' && *b == '\0');
}

bool AppConfig::parseBool(const char* value, bool fallback) {
    if (equalsIgnoreCase(value, "true") || equalsIgnoreCase(value, "1") ||
        equalsIgnoreCase(value, "yes") || equalsIgnoreCase(value, "on")) {
        return true;
    }
    if (equalsIgnoreCase(value, "false") || equalsIgnoreCase(value, "0") ||
        equalsIgnoreCase(value, "no") || equalsIgnoreCase(value, "off")) {
        return false;
    }
    return fallback;
}

uint32_t AppConfig::parseUint(const char* value, uint32_t minVal, uint32_t maxVal, uint32_t fallback) {
    if (value == nullptr || value[0] == '\0') {
        return fallback;
    }
    char* endPtr = nullptr;
    const unsigned long parsed = std::strtoul(value, &endPtr, 10);
    if (endPtr == value || *endPtr != '\0') {
        return fallback;
    }
    if (parsed < minVal) {
        return minVal;
    }
    if (parsed > maxVal) {
        return maxVal;
    }
    return static_cast<uint32_t>(parsed);
}

}  // namespace sunkpint