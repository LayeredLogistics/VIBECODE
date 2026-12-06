#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <cstddef>
#include <cstdint>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

namespace sunkpint {

constexpr size_t kMaxStoragePathLen = 120;

class StorageManager {
public:
    StorageManager();
    ~StorageManager();

    StorageManager(const StorageManager&) = delete;
    StorageManager& operator=(const StorageManager&) = delete;

    // Mounts internal 16MB LittleFS partition (auto-formats on first flash).
    bool begin();
    void end();

    bool isMounted() const;
    uint64_t totalBytes() const;
    uint64_t usedBytes() const;

    bool exists(const char* path) const;
    bool ensureDir(const char* path);
    bool ensureGameDirectories();
    bool removeFile(const char* path);

    // Reads text file into caller buffer (always null-terminated). Returns bytes read.
    size_t readTextFile(const char* path, char* outBuf, size_t maxLen) const;

    // Writes via <path>.tmp and atomically replaces destination to prevent corruption.
    bool writeTextFileAtomic(const char* path, const char* data, size_t len);

    bool readJsonFile(const char* path, JsonDocument& outDoc) const;
    bool writeJsonFileAtomic(const char* path, const JsonDocument& doc);

    // Exposed so AudioEngine / OTA tasks can safely serialize LittleFS access.
    SemaphoreHandle_t getBusMutex() const;

private:
    bool lockBus(uint32_t timeoutMs = 2000) const;
    void unlockBus() const;
    static bool buildTempPath(const char* path, char* outTmp, size_t outSize);

    mutable SemaphoreHandle_t mutex_;
    bool mounted_;
};

}  // namespace sunkpint