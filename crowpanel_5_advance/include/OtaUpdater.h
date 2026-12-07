#pragma once

#include <cstddef>
#include <cstdint>

namespace sunkpint {

class StorageManager;

constexpr size_t kOtaUrlMaxLen     = 128;
constexpr size_t kOtaVersionMaxLen = 24;
constexpr size_t kOtaShaHexLen     = 65;  // 64 hex chars + null terminator

struct OtaManifestSummary {
    bool     valid                             = false;
    char     contentVersion[kOtaVersionMaxLen] = "";
    char     firmwareVersion[kOtaVersionMaxLen]= "";
    char     firmwareUrl[kOtaUrlMaxLen]        = "";
    char     firmwareSha256[kOtaShaHexLen]     = "";
    uint32_t firmwareSize                      = 0;
    uint8_t  contentFileCount                  = 0;
};

struct OtaResult {
    bool    ok              = false;
    bool    rebootRequired  = false;
    uint8_t filesUpdated    = 0;
    uint8_t filesSkipped    = 0;
    char    message[96]     = "";
};

using OtaProgressCb = void (*)(const char* stage, uint8_t pct, void* userData);

class OtaUpdater {
public:
    // Fetches and parses <baseUrl>/manifest.json over HTTP/HTTPS into PSRAM.
    static bool fetchManifest(const char* baseUrl, OtaManifestSummary& outSummary);

    // Tier-1 Content OTA: syncs changed /game_data/*.json files listed in manifest.json
    // using SHA256 comparison and atomic LittleFS writes (zero reboot required).
    static OtaResult syncContentPacks(const char* baseUrl,
                                      StorageManager& storage,
                                      OtaProgressCb onProgress = nullptr,
                                      void* userData = nullptr);

    // Tier-2 Firmware OTA: downloads firmware.bin into the inactive 4.5 MB OTA slot,
    // verifies SHA256 before committing, and sets rebootRequired=true on success.
    static OtaResult applyFirmwareUpdate(const char* baseUrl,
                                         OtaProgressCb onProgress = nullptr,
                                         void* userData = nullptr);

    // Computes lowercase hex SHA256 of a local LittleFS file (returns false if missing).
    static bool computeLocalFileSha256(StorageManager& storage,
                                       const char* path,
                                       char outHex[kOtaShaHexLen]);
};

}  // namespace sunkpint