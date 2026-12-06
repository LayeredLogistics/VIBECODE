#include "StorageManager.h"

#include <LittleFS.h>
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

StorageManager::StorageManager() : mutex_(nullptr), mounted_(false) {}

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
            Serial.println("[FS] ERROR: Failed to create LittleFS mutex.");
            return false;
        }
    }

    if (!lockBus()) {
        return false;
    }

    // formatOnFail = true formats the 6.87MB spiffs partition on first flash
    if (!LittleFS.begin(true)) {
        Serial.println("[FS] ERROR: LittleFS mount/format failed.");
        mounted_ = false;
        unlockBus();
        return false;
    }

    mounted_ = true;
    const uint64_t kbTotal = LittleFS.totalBytes() / 1024ULL;
    const uint64_t kbUsed  = LittleFS.usedBytes() / 1024ULL;
    Serial.printf("[FS] LittleFS mounted OK (%llu/%llu KB used)\n", kbUsed, kbTotal);

    unlockBus();
    return ensureGameDirectories();
}

void StorageManager::end() {
    if (!mounted_) {
        return;
    }
    if (lockBus()) {
        LittleFS.end();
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
    const uint64_t bytes = LittleFS.totalBytes();
    unlockBus();
    return bytes;
}

uint64_t StorageManager::usedBytes() const {
    if (!mounted_ || !lockBus()) {
        return 0;
    }
    const uint64_t bytes = LittleFS.usedBytes();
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
    const bool found = LittleFS.exists(path);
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
    if (!LittleFS.exists(path)) {
        ok = LittleFS.mkdir(path);
        if (!ok) {
            Serial.printf("[FS] ERROR: Failed to create directory %s\n", path);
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
    const bool ok = !LittleFS.exists(path) || LittleFS.remove(path);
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

    File file = LittleFS.open(path, FILE_READ);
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

    char tmpPath[kMaxStoragePathLen + 5];
    if (!buildTempPath(path, tmpPath, sizeof(tmpPath))) {
        return false;
    }
    if (!lockBus()) {
        return false;
    }

    if (LittleFS.exists(tmpPath)) {
        LittleFS.remove(tmpPath);
    }

    File file = LittleFS.open(tmpPath, FILE_WRITE);
    if (!file) {
        Serial.printf("[FS] ERROR: Cannot open temp file %s\n", tmpPath);
        unlockBus();
        return false;
    }

    const size_t written = file.write(reinterpret_cast<const uint8_t*>(data), len);
    file.flush();
    file.close();

    if (written != len) {
        Serial.printf("[FS] ERROR: Short write to %s (%u/%u)\n",
                      tmpPath, static_cast<unsigned>(written), static_cast<unsigned>(len));
        LittleFS.remove(tmpPath);
        unlockBus();
        return false;
    }

    if (LittleFS.exists(path) && !LittleFS.remove(path)) {
        LittleFS.remove(tmpPath);
        unlockBus();
        return false;
    }

    const bool renamed = LittleFS.rename(tmpPath, path);
    if (!renamed) {
        LittleFS.remove(tmpPath);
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

    File file = LittleFS.open(path, FILE_READ);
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
        Serial.printf("[FS] JSON parse error in %s: %s\n", path, err.c_str());
        return false;
    }
    return true;
}

bool StorageManager::writeJsonFileAtomic(const char* path, const JsonDocument& doc) {
    if (!mounted_ || path == nullptr || path[0] != '/') {
        return false;
    }

    char tmpPath[kMaxStoragePathLen + 5];
    if (!buildTempPath(path, tmpPath, sizeof(tmpPath))) {
        return false;
    }
    if (!lockBus()) {
        return false;
    }

    if (LittleFS.exists(tmpPath)) {
        LittleFS.remove(tmpPath);
    }

    File file = LittleFS.open(tmpPath, FILE_WRITE);
    if (!file) {
        unlockBus();
        return false;
    }

    const size_t written = serializeJsonPretty(doc, file);
    file.flush();
    file.close();

    if (written == 0) {
        LittleFS.remove(tmpPath);
        unlockBus();
        return false;
    }

    if (LittleFS.exists(path) && !LittleFS.remove(path)) {
        LittleFS.remove(tmpPath);
        unlockBus();
        return false;
    }

    const bool renamed = LittleFS.rename(tmpPath, path);
    if (!renamed) {
        LittleFS.remove(tmpPath);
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
    if (path == nullptr || outTmp == nullptr || std::strlen(path) > kMaxStoragePathLen) {
        return false;
    }
    const int n = std::snprintf(outTmp, outSize, "%s.tmp", path);
    return (n > 0) && (static_cast<size_t>(n) < outSize);
}

}  // namespace sunkpint