#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <SPI.h>
#include <cstddef>
#include <cstdint>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

namespace sunkpint {

// CrowPanel Advance 5.0 verified microSD SPI pins (DIP switch set to 1 0 TF mode)
constexpr int8_t kSdMosiPin = 6;
constexpr int8_t kSdMisoPin = 4;
constexpr int8_t kSdSckPin = 5;
constexpr int8_t kSdCsPin = 0;

constexpr uint32_t kSdSpiFreqFastHz = 20000000;
constexpr uint32_t kSdSpiFreqSafeHz = 4000000;
constexpr size_t kMaxSdPathLen = 120;

class StorageManager {
public:
    StorageManager();
    ~StorageManager();

    StorageManager(const StorageManager&) = delete;
    StorageManager& operator=(const StorageManager&) = delete;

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

    // Exposed so AudioEngine / OTA tasks can safely serialize SD SPI access.
    SemaphoreHandle_t getBusMutex() const;

private:
    bool lockBus(uint32_t timeoutMs = 2000) const;
    void unlockBus() const;
    static bool buildTempPath(const char* path, char* outTmp, size_t outSize);

    SPIClass sdSpi_;
    mutable SemaphoreHandle_t mutex_;
    bool mounted_;
};

}  // namespace sunkpint