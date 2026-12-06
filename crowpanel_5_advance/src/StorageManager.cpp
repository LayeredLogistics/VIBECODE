#include "StorageManager.h"

#include <SD.h>
#include <cstdio>
#include <cstring>

namespace sunkpint {

namespace {

constexpr const char* kGameDirectories[] = {
    "/game_data",
    "/saves",
    "/audio",
    "/audio/sfx",
    "/audio/tts",
    "/sprites",
    "/ota"
};

}  // namespace

StorageManager::StorageManager()
    : sdSpi_(HSPI), mutex_(nullptr), mounted_(false) {}

StorageManager::~StorageManager() {
    end();
    if (mutex_ != nullptr) {
        vSemaphoreDelete(mutex_);
        mutex_ = nullptr;
    }
}

bool StorageManager::begin() {
    if (mounted_) {
        return true;
    }

    if (mutex_ == nullptr) {
        mutex_ = xSemaphoreCreateMutex();
        if (mutex_ == nullptr) {
            Serial.println("[SD] ERROR: Failed to create SPI bus mutex.");
            return false;
        }
    }

    if (!lockBus()) {
        return false;
    }

    pinMode(kSdCsPin, OUTPUT);
    digitalWrite(kSdCsPin, HIGH);
    sdSpi_.begin(kSdSckPin, kSdMisoPin, kSdMosiPin, kSdCsPin);

    bool ok = SD.begin(kSdCsPin, sdSpi_, kSdSpiFreqFastHz, "/sd", 8);
    if (!ok) {
        Serial.println("[SD] 20MHz mount failed; retrying at 4MHz...");
        SD.end();
        ok = SD.begin(kSdCsPin, sdSpi_, kSdSpiFreqSafeHz, "/sd", 8);
    }

    if (!ok) {
        Serial.println("[SD] ERROR: Mount failed. Verify card inserted & DIP switch = 1 0.");
        mounted_ = false;
        unlockBus();
        return false;
    }

    const uint8_t cardType = SD.cardType();
    if (cardType == CARD_NONE) {
        Serial.println("[SD] ERROR: No microSD card detected.");
        SD.end();
        mounted_ = false;
        unlockBus();
        return false;
    }

    mounted_ = true;
    const uint64_t mbTotal = SD.totalBytes() / (1024ULL * 1024ULL);
    const uint64_t mbUsed = SD.usedBytes() / (1024ULL * 1024ULL);
    Serial.printf("[SD] Mounted OK (type=%u, %llu/%llu MB used)\n",
                  static_cast<unsigned>(cardType), mbUsed, mbTotal);

    unlockBus();
    return ensureGameDirectories();
}

void StorageManager::end() {
    if (!mounted_) {
        return;
    }
    if (lockBus()) {
        SD.end();
        sdSpi_.end();
        mounted_ = false;
        unlockBus();
    }
}

bool StorageManager::isMounted() const {
    return mounted_;
}

uint64_t StorageManager::totalBytes() const {
    if (!mounted_ || !lockBus()) {
        return 0;
    }
    const uint64_t bytes = SD.totalBytes();
    unlockBus();
    return bytes;
}

uint64_t StorageManager::usedBytes() const {
    if (!mounted_ || !lockBus()) {
        return 0;
    }
    const uint64_t bytes = SD.usedBytes();
    unlockBus();
    return bytes;
}

bool StorageManager::exists(const char* path) const {
    if (!mounted_ || path == nullptr || path[0] != '/') {
        return false;
    }
    if (!lockBus()) {
        return false;
    }
    const bool found = SD.exists(path);
    unlockBus();
    return found;
}

bool StorageManager::ensureDir(const char* path) {
    if (!mounted_ || path == nullptr || path[0] != '/') {
        return false;
    }
    if (!lockBus()) {
        return false;
    }

    bool ok = true;
    if (!SD.exists(path)) {
        ok = SD.mkdir(path);
        if (!ok) {
            Serial.printf("[SD] ERROR: Failed to create directory %s\n", path);
        }
    }
    unlockBus();
    return ok;
}

bool StorageManager::ensureGameDirectories() {
    bool allOk = true;
    for (const char* dir : kGameDirectories) {
        if (!ensureDir(dir)) {
            allOk = false;
        }
    }
    return allOk;
}

bool StorageManager::removeFile(const char* path) {
    if (!mounted_ || path == nullptr || path[0] != '/') {
        return false;
    }
    if (!lockBus()) {
        return false;
    }
    const bool ok = !SD.exists(path) || SD.remove(path);
    unlockBus();
    return ok;
}

size_t StorageManager::readTextFile(const char* path, char* outBuf, size_t maxLen) const {
    if (outBuf == nullptr || maxLen == 0) {
        return 0;
    }
    outBuf[0] = '\0';

    if (!mounted_ || path == nullptr || path[0] != '/' || maxLen == 1) {
        return 0;
    }
    if (!lockBus()) {
        return 0;
    }

    File file = SD.open(path, FILE_READ);
    if (!file || file.isDirectory()) {
        if (file) {
            file.close();
        }
        unlockBus();
        return 0;
    }

    const size_t bytesRead = file.readBytes(outBuf, maxLen - 1);
    outBuf[bytesRead] = '\0';
    file.close();
    unlockBus();
    return bytesRead;
}

bool StorageManager::writeTextFileAtomic(const char* path, const char* data, size_t len) {
    if (!mounted_ || path == nullptr || data == nullptr || path[0] != '/') {
        return false;
    }

    char tmpPath[kMaxSdPathLen + 5];
    if (!buildTempPath(path, tmpPath, sizeof(tmpPath))) {
        return false;
    }
    if (!lockBus()) {
        return false;
    }

    if (SD.exists(tmpPath)) {
        SD.remove(tmpPath);
    }

    File file = SD.open(tmpPath, FILE_WRITE);
    if (!file) {
        Serial.printf("[SD] ERROR: Cannot open temp file %s\n", tmpPath);
        unlockBus();
        return false;
    }

    const size_t written = file.write(reinterpret_cast<const uint8_t*>(data), len);
    file.flush();
    file.close();

    if (written != len) {
        Serial.printf("[SD] ERROR: Short write to %s (%u/%u)\n",
                      tmpPath, static_cast<unsigned>(written), static_cast<unsigned>(len));
        SD.remove(tmpPath);
        unlockBus();
        return false;
    }

    if (SD.exists(path) && !SD.remove(path)) {
        Serial.printf("[SD] ERROR: Failed removing old file %s\n", path);
        SD.remove(tmpPath);
        unlockBus();
        return false;
    }

    const bool renamed = SD.rename(tmpPath, path);
    if (!renamed) {
        Serial.printf("[SD] ERROR: Failed renaming %s -> %s\n", tmpPath, path);
        SD.remove(tmpPath);
    }

    unlockBus();
    return renamed;
}

bool StorageManager::readJsonFile(const char* path, JsonDocument& outDoc) const {
    outDoc.clear();
    if (!mounted_ || path == nullptr || path[0] != '/') {
        return false;
    }
    if (!lockBus()) {
        return false;
    }

    File file = SD.open(path, FILE_READ);
    if (!file || file.isDirectory()) {
        if (file) {
            file.close();
        }
        unlockBus();
        return false;
    }

    const DeserializationError err = deserializeJson(outDoc, file);
    file.close();
    unlockBus();

    if (err) {
        Serial.printf("[SD] JSON parse error in %s: %s\n", path, err.c_str());
        return false;
    }
    return true;
}

bool StorageManager::writeJsonFileAtomic(const char* path, const JsonDocument& doc) {
    if (!mounted_ || path == nullptr || path[0] != '/') {
        return false;
    }

    char tmpPath[kMaxSdPathLen + 5];
    if (!buildTempPath(path, tmpPath, sizeof(tmpPath))) {
        return false;
    }
    if (!lockBus()) {
        return false;
    }

    if (SD.exists(tmpPath)) {
        SD.remove(tmpPath);
    }

    File file = SD.open(tmpPath, FILE_WRITE);
    if (!file) {
        Serial.printf("[SD] ERROR: Cannot open JSON temp file %s\n", tmpPath);
        unlockBus();
        return false;
    }

    const size_t written = serializeJsonPretty(doc, file);
    file.flush();
    file.close();

    if (written == 0) {
        SD.remove(tmpPath);
        unlockBus();
        return false;
    }

    if (SD.exists(path) && !SD.remove(path)) {
        SD.remove(tmpPath);
        unlockBus();
        return false;
    }

    const bool renamed = SD.rename(tmpPath, path);
    if (!renamed) {
        SD.remove(tmpPath);
    }

    unlockBus();
    return renamed;
}

SemaphoreHandle_t StorageManager::getBusMutex() const {
    return mutex_;
}

bool StorageManager::lockBus(uint32_t timeoutMs) const {
    if (mutex_ == nullptr) {
        return false;
    }
    return xSemaphoreTake(mutex_, pdMS_TO_TICKS(timeoutMs)) == pdTRUE;
}

void StorageManager::unlockBus() const {
    if (mutex_ != nullptr) {
        xSemaphoreGive(mutex_);
    }
}

bool StorageManager::buildTempPath(const char* path, char* outTmp, size_t outSize) {
    if (path == nullptr || outTmp == nullptr || std::strlen(path) > kMaxSdPathLen) {
        return false;
    }
    const int n = std::snprintf(outTmp, outSize, "%s.tmp", path);
    return (n > 0) && (static_cast<size_t>(n) < outSize);
}

}  // namespace sunkpint