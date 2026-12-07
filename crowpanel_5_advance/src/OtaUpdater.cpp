#include "OtaUpdater.h"

#include "StorageManager.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <Update.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <esp_heap_caps.h>

namespace sunkpint {

namespace {

constexpr size_t   kManifestMaxBytes   = 8192;
constexpr size_t   kContentFileMaxSize = 65536;
constexpr size_t   kStreamChunkBytes   = 2048;
constexpr uint32_t kHttpTimeoutMs      = 12000;

struct PsramJsonAllocator : ArduinoJson::Allocator {
    void* allocate(size_t size) override {
        void* p = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        return (p != nullptr) ? p : std::malloc(size);
    }
    void deallocate(void* ptr) override { std::free(ptr); }
    void* reallocate(void* ptr, size_t newSize) override {
        void* p = heap_caps_realloc(ptr, newSize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        return (p != nullptr) ? p : std::realloc(ptr, newSize);
    }
};

// Self-contained FIPS 180-4 SHA-256 (zero external mbedtls header dependency)
struct Sha256Ctx {
    uint32_t state[8];
    uint64_t bitCount;
    uint8_t  buffer[64];
    size_t   bufLen;

    static inline uint32_t rotr(uint32_t x, uint32_t n) {
        return (x >> n) | (x << (32U - n));
    }

    void init() {
        state[0] = 0x6a09e667UL; state[1] = 0xbb67ae85UL;
        state[2] = 0x3c6ef372UL; state[3] = 0xa54ff53aUL;
        state[4] = 0x510e527fUL; state[5] = 0x9b05688cUL;
        state[6] = 0x1f83d9abUL; state[7] = 0x5be0cd19UL;
        bitCount = 0ULL;
        bufLen   = 0U;
    }

    void transform(const uint8_t block[64]) {
        static constexpr uint32_t kK[64] = {
            0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
            0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
            0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
            0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
            0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
            0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
            0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
            0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
        };

        uint32_t w[64];
        for (size_t i = 0; i < 16U; ++i) {
            w[i] = (static_cast<uint32_t>(block[i * 4U]) << 24) |
                   (static_cast<uint32_t>(block[i * 4U + 1U]) << 16) |
                   (static_cast<uint32_t>(block[i * 4U + 2U]) << 8) |
                   static_cast<uint32_t>(block[i * 4U + 3U]);
        }
        for (size_t i = 16U; i < 64U; ++i) {
            const uint32_t s0 = rotr(w[i - 15U], 7U) ^ rotr(w[i - 15U], 18U) ^ (w[i - 15U] >> 3);
            const uint32_t s1 = rotr(w[i - 2U], 17U) ^ rotr(w[i - 2U], 19U) ^ (w[i - 2U] >> 10);
            w[i] = w[i - 16U] + s0 + w[i - 7U] + s1;
        }

        uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
        uint32_t e = state[4], f = state[5], g = state[6], h = state[7];

        for (size_t i = 0; i < 64U; ++i) {
            const uint32_t S1  = rotr(e, 6U) ^ rotr(e, 11U) ^ rotr(e, 25U);
            const uint32_t ch  = (e & f) ^ ((~e) & g);
            const uint32_t t1  = h + S1 + ch + kK[i] + w[i];
            const uint32_t S0  = rotr(a, 2U) ^ rotr(a, 13U) ^ rotr(a, 22U);
            const uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            const uint32_t t2  = S0 + maj;
            h = g; g = f; f = e; e = d + t1;
            d = c; c = b; b = a; a = t1 + t2;
        }

        state[0] += a; state[1] += b; state[2] += c; state[3] += d;
        state[4] += e; state[5] += f; state[6] += g; state[7] += h;
    }

    void update(const uint8_t* data, size_t len) {
        if (data == nullptr || len == 0U) return;
        for (size_t i = 0; i < len; ++i) {
            buffer[bufLen++] = data[i];
            if (bufLen == 64U) {
                transform(buffer);
                bitCount += 512ULL;
                bufLen = 0U;
            }
        }
    }

    void finish(uint8_t digest[32]) {
        bitCount += static_cast<uint64_t>(bufLen) * 8ULL;
        buffer[bufLen++] = 0x80U;
        if (bufLen > 56U) {
            while (bufLen < 64U) buffer[bufLen++] = 0U;
            transform(buffer);
            bufLen = 0U;
        }
        while (bufLen < 56U) buffer[bufLen++] = 0U;
        for (int i = 7; i >= 0; --i) {
            buffer[bufLen++] = static_cast<uint8_t>((bitCount >> (i * 8)) & 0xFFU);
        }
        transform(buffer);
        for (size_t i = 0; i < 8U; ++i) {
            digest[i * 4U]      = static_cast<uint8_t>((state[i] >> 24) & 0xFFU);
            digest[i * 4U + 1U] = static_cast<uint8_t>((state[i] >> 16) & 0xFFU);
            digest[i * 4U + 2U] = static_cast<uint8_t>((state[i] >> 8) & 0xFFU);
            digest[i * 4U + 3U] = static_cast<uint8_t>(state[i] & 0xFFU);
        }
    }
};

void* allocPsram(size_t bytes) {
    void* p = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return (p != nullptr) ? p : std::malloc(bytes);
}

bool startsWithNoCase(const char* str, const char* prefix) {
    if (str == nullptr || prefix == nullptr) return false;
    while (*prefix != '\0') {
        if (*str == '\0' || std::tolower(static_cast<unsigned char>(*str)) !=
                            std::tolower(static_cast<unsigned char>(*prefix))) {
            return false;
        }
        ++str;
        ++prefix;
    }
    return true;
}

bool equalsIgnoreCase(const char* a, const char* b) {
    if (a == nullptr || b == nullptr) return false;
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

void resolveUrl(const char* baseUrl, const char* pathOrUrl, char* out, size_t outSize) {
    if (pathOrUrl == nullptr || pathOrUrl[0] == '\0') {
        out[0] = '\0';
        return;
    }
    if (startsWithNoCase(pathOrUrl, "http://") || startsWithNoCase(pathOrUrl, "https://")) {
        std::snprintf(out, outSize, "%s", pathOrUrl);
        return;
    }
    const size_t baseLen = (baseUrl != nullptr) ? std::strlen(baseUrl) : 0U;
    const bool baseSlash = (baseLen > 0U && baseUrl[baseLen - 1U] == '/');
    const bool pathSlash = (pathOrUrl[0] == '/');
    if (baseSlash && pathSlash) {
        std::snprintf(out, outSize, "%s%s", baseUrl, pathOrUrl + 1U);
    } else if (!baseSlash && !pathSlash) {
        std::snprintf(out, outSize, "%s/%s", baseUrl, pathOrUrl);
    } else {
        std::snprintf(out, outSize, "%s%s", baseUrl, pathOrUrl);
    }
}

void digestToHex(const uint8_t digest[32], char outHex[kOtaShaHexLen]) {
    static constexpr char kHex[] = "0123456789abcdef";
    for (size_t i = 0; i < 32U; ++i) {
        outHex[i * 2U]      = kHex[(digest[i] >> 4) & 0x0F];
        outHex[i * 2U + 1U] = kHex[digest[i] & 0x0F];
    }
    outHex[64] = '\0';
}

void sha256Buffer(const uint8_t* data, size_t len, char outHex[kOtaShaHexLen]) {
    Sha256Ctx ctx{};
    uint8_t digest[32] = {0};
    ctx.init();
    ctx.update(data, len);
    ctx.finish(digest);
    digestToHex(digest, outHex);
}

bool httpGetToBuffer(const char* url, char* outBuf, size_t maxBytes, size_t& outLen) {
    outLen = 0U;
    if (url == nullptr || url[0] == '\0' || outBuf == nullptr || maxBytes < 2U) return false;
    if (WiFi.status() != WL_CONNECTED) return false;

    const bool isHttps = startsWithNoCase(url, "https://");
    HTTPClient http;
    http.setTimeout(kHttpTimeoutMs);
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);

    WiFiClient plainClient;
    WiFiClientSecure tlsClient;
    if (isHttps) {
        tlsClient.setInsecure();
        if (!http.begin(tlsClient, url)) return false;
    } else {
        if (!http.begin(plainClient, url)) return false;
    }

    const int code = http.GET();
    if (code != HTTP_CODE_OK) {
        Serial.printf("[OTA] HTTP GET %s failed (code=%d)\n", url, code);
        http.end();
        return false;
    }

    WiFiClient* stream = http.getStreamPtr();
    const int contentLen = http.getSize();
    if (contentLen > 0 && static_cast<size_t>(contentLen) >= maxBytes) {
        Serial.printf("[OTA] Payload too large (%d >= %u)\n", contentLen, static_cast<unsigned>(maxBytes));
        http.end();
        return false;
    }

    size_t total = 0U;
    uint32_t lastDataMs = millis();
    while (http.connected() && (contentLen < 0 || total < static_cast<size_t>(contentLen))) {
        const size_t avail = static_cast<size_t>(stream->available());
        if (avail > 0U) {
            const size_t space = (maxBytes - 1U) - total;
            if (space == 0U) break;
            const size_t toRead = (avail < space) ? avail : space;
            const int got = stream->readBytes(reinterpret_cast<uint8_t*>(outBuf + total), toRead);
            if (got > 0) {
                total += static_cast<size_t>(got);
                lastDataMs = millis();
            }
        } else {
            if (millis() - lastDataMs > kHttpTimeoutMs) break;
            delay(2);
        }
    }

    http.end();
    outBuf[total] = '\0';
    outLen = total;
    return total > 0U;
}

}  // namespace

bool OtaUpdater::computeLocalFileSha256(StorageManager& storage,
                                        const char* path,
                                        char outHex[kOtaShaHexLen]) {
    if (path == nullptr || outHex == nullptr || !storage.exists(path)) return false;
    char* buf = static_cast<char*>(allocPsram(kContentFileMaxSize));
    if (buf == nullptr) return false;

    const size_t len = storage.readTextFile(path, buf, kContentFileMaxSize);
    if (len == 0U) {
        std::free(buf);
        return false;
    }
    sha256Buffer(reinterpret_cast<const uint8_t*>(buf), len, outHex);
    std::free(buf);
    return true;
}

bool OtaUpdater::fetchManifest(const char* baseUrl, OtaManifestSummary& outSummary) {
    outSummary = OtaManifestSummary{};
    if (baseUrl == nullptr || baseUrl[0] == '\0') return false;

    char manifestUrl[kOtaUrlMaxLen + 24];
    resolveUrl(baseUrl, "manifest.json", manifestUrl, sizeof(manifestUrl));

    char* raw = static_cast<char*>(allocPsram(kManifestMaxBytes));
    if (raw == nullptr) return false;

    size_t rawLen = 0U;
    const bool fetched = httpGetToBuffer(manifestUrl, raw, kManifestMaxBytes, rawLen);
    if (!fetched) {
        std::free(raw);
        return false;
    }

    PsramJsonAllocator alloc;
    JsonDocument doc(&alloc);
    const DeserializationError err = deserializeJson(doc, raw, rawLen);
    std::free(raw);
    if (err) {
        Serial.printf("[OTA] manifest.json parse error: %s\n", err.c_str());
        return false;
    }

    outSummary.valid = true;
    std::snprintf(outSummary.contentVersion, sizeof(outSummary.contentVersion), "%s",
                  doc["content_version"] | "0.0.0");
    std::snprintf(outSummary.firmwareVersion, sizeof(outSummary.firmwareVersion), "%s",
                  doc["firmware"]["version"] | "0.0.0");
    std::snprintf(outSummary.firmwareUrl, sizeof(outSummary.firmwareUrl), "%s",
                  doc["firmware"]["url"] | "");
    std::snprintf(outSummary.firmwareSha256, sizeof(outSummary.firmwareSha256), "%s",
                  doc["firmware"]["sha256"] | "");
    outSummary.firmwareSize = doc["firmware"]["size"] | 0UL;

    JsonArrayConst files = doc["content_files"].as<JsonArrayConst>();
    outSummary.contentFileCount = static_cast<uint8_t>(files.size());
    return true;
}

OtaResult OtaUpdater::syncContentPacks(const char* baseUrl,
                                       StorageManager& storage,
                                       OtaProgressCb onProgress,
                                       void* userData) {
    OtaResult res{};
    if (WiFi.status() != WL_CONNECTED) {
        std::snprintf(res.message, sizeof(res.message), "Wi-Fi not connected.");
        return res;
    }
    if (baseUrl == nullptr || baseUrl[0] == '\0') {
        std::snprintf(res.message, sizeof(res.message), "OTA base URL not set.");
        return res;
    }

    char manifestUrl[kOtaUrlMaxLen + 24];
    resolveUrl(baseUrl, "manifest.json", manifestUrl, sizeof(manifestUrl));

    char* raw = static_cast<char*>(allocPsram(kManifestMaxBytes));
    if (raw == nullptr) {
        std::snprintf(res.message, sizeof(res.message), "PSRAM alloc failed.");
        return res;
    }

    if (onProgress != nullptr) onProgress("Fetching manifest...", 5, userData);
    size_t rawLen = 0U;
    if (!httpGetToBuffer(manifestUrl, raw, kManifestMaxBytes, rawLen)) {
        std::free(raw);
        std::snprintf(res.message, sizeof(res.message), "Failed to fetch manifest.json.");
        return res;
    }

    PsramJsonAllocator alloc;
    JsonDocument doc(&alloc);
    const DeserializationError err = deserializeJson(doc, raw, rawLen);
    std::free(raw);
    if (err) {
        std::snprintf(res.message, sizeof(res.message), "Invalid manifest.json.");
        return res;
    }

    JsonArrayConst files = doc["content_files"].as<JsonArrayConst>();
    const size_t totalFiles = files.size();
    if (totalFiles == 0U) {
        res.ok = true;
        std::snprintf(res.message, sizeof(res.message), "Manifest has 0 content files.");
        return res;
    }

    char* fileBuf = static_cast<char*>(allocPsram(kContentFileMaxSize));
    if (fileBuf == nullptr) {
        std::snprintf(res.message, sizeof(res.message), "PSRAM file buffer failed.");
        return res;
    }

    storage.ensureDir("/game_data");
    size_t idx = 0U;
    for (JsonObjectConst f : files) {
        ++idx;
        const char* localPath   = f["path"] | "";
        const char* remoteUrl   = f["url"] | "";
        const char* expectedSha = f["sha256"] | "";
        if (localPath[0] == '\0' || remoteUrl[0] == '\0') continue;

        const uint8_t pct = static_cast<uint8_t>(10U + ((idx * 85U) / totalFiles));
        if (onProgress != nullptr) onProgress(localPath, pct, userData);

        char localSha[kOtaShaHexLen] = "";
        if (expectedSha[0] != '\0' && computeLocalFileSha256(storage, localPath, localSha) &&
            equalsIgnoreCase(localSha, expectedSha)) {
            ++res.filesSkipped;
            continue;
        }

        char fullUrl[kOtaUrlMaxLen + 64];
        resolveUrl(baseUrl, remoteUrl, fullUrl, sizeof(fullUrl));

        size_t dlLen = 0U;
        if (!httpGetToBuffer(fullUrl, fileBuf, kContentFileMaxSize, dlLen)) {
            Serial.printf("[OTA] Failed download: %s\n", fullUrl);
            continue;
        }

        if (expectedSha[0] != '\0') {
            char actualSha[kOtaShaHexLen] = "";
            sha256Buffer(reinterpret_cast<const uint8_t*>(fileBuf), dlLen, actualSha);
            if (!equalsIgnoreCase(actualSha, expectedSha)) {
                Serial.printf("[OTA] SHA256 mismatch on %s (got %s)\n", localPath, actualSha);
                continue;
            }
        }

        if (storage.writeTextFileAtomic(localPath, fileBuf, dlLen)) {
            ++res.filesUpdated;
            Serial.printf("[OTA] Updated %s (%u bytes)\n", localPath, static_cast<unsigned>(dlLen));
        }
    }

    std::free(fileBuf);
    res.ok = true;
    std::snprintf(res.message, sizeof(res.message), "Content OTA: %u updated, %u up-to-date.",
                  static_cast<unsigned>(res.filesUpdated), static_cast<unsigned>(res.filesSkipped));
    if (onProgress != nullptr) onProgress("Content sync complete", 100, userData);
    return res;
}

OtaResult OtaUpdater::applyFirmwareUpdate(const char* baseUrl,
                                          OtaProgressCb onProgress,
                                          void* userData) {
    OtaResult res{};
    if (WiFi.status() != WL_CONNECTED) {
        std::snprintf(res.message, sizeof(res.message), "Wi-Fi not connected.");
        return res;
    }

    OtaManifestSummary m{};
    if (onProgress != nullptr) onProgress("Checking firmware...", 5, userData);
    if (!fetchManifest(baseUrl, m) || m.firmwareUrl[0] == '\0') {
        std::snprintf(res.message, sizeof(res.message), "No firmware entry in manifest.");
        return res;
    }

    char fullUrl[kOtaUrlMaxLen + 64];
    resolveUrl(baseUrl, m.firmwareUrl, fullUrl, sizeof(fullUrl));
    Serial.printf("[OTA] Starting Tier-2 Firmware OTA: %s (v%s)\n", fullUrl, m.firmwareVersion);

    const bool isHttps = startsWithNoCase(fullUrl, "https://");
    HTTPClient http;
    http.setTimeout(kHttpTimeoutMs);
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);

    WiFiClient plainClient;
    WiFiClientSecure tlsClient;
    bool began = false;
    if (isHttps) {
        tlsClient.setInsecure();
        began = http.begin(tlsClient, fullUrl);
    } else {
        began = http.begin(plainClient, fullUrl);
    }
    if (!began) {
        std::snprintf(res.message, sizeof(res.message), "HTTP client init failed.");
        return res;
    }

    const int code = http.GET();
    if (code != HTTP_CODE_OK) {
        http.end();
        std::snprintf(res.message, sizeof(res.message), "Firmware HTTP error %d.", code);
        return res;
    }

    const int contentLen = http.getSize();
    const size_t updateSize = (contentLen > 0) ? static_cast<size_t>(contentLen) : UPDATE_SIZE_UNKNOWN;
    if (!Update.begin(updateSize, U_FLASH)) {
        http.end();
        std::snprintf(res.message, sizeof(res.message), "Update.begin failed (err=%u).",
                      static_cast<unsigned>(Update.getError()));
        return res;
    }

    uint8_t* chunk = static_cast<uint8_t*>(allocPsram(kStreamChunkBytes));
    if (chunk == nullptr) {
        Update.abort();
        http.end();
        std::snprintf(res.message, sizeof(res.message), "Chunk buffer alloc failed.");
        return res;
    }

    Sha256Ctx shaCtx{};
    shaCtx.init();

    WiFiClient* stream = http.getStreamPtr();
    size_t written     = 0U;
    uint32_t lastMs    = millis();
    uint8_t lastPct    = 0U;

    while (http.connected() && (contentLen < 0 || written < static_cast<size_t>(contentLen))) {
        const size_t avail = static_cast<size_t>(stream->available());
        if (avail > 0U) {
            const size_t toRead = (avail < kStreamChunkBytes) ? avail : kStreamChunkBytes;
            const int got = stream->readBytes(chunk, toRead);
            if (got > 0) {
                shaCtx.update(chunk, static_cast<size_t>(got));
                if (Update.write(chunk, static_cast<size_t>(got)) != static_cast<size_t>(got)) {
                    Serial.printf("[OTA] Update.write failed (err=%u)\n",
                                  static_cast<unsigned>(Update.getError()));
                    break;
                }
                written += static_cast<size_t>(got);
                lastMs = millis();

                if (contentLen > 0 && onProgress != nullptr) {
                    const uint8_t pct = static_cast<uint8_t>(10U + ((written * 85U) / static_cast<size_t>(contentLen)));
                    if (pct >= lastPct + 5U) {
                        lastPct = pct;
                        onProgress("Flashing firmware...", pct, userData);
                    }
                }
            }
        } else {
            if (millis() - lastMs > kHttpTimeoutMs) break;
            delay(2);
        }
    }

    uint8_t digest[32] = {0};
    shaCtx.finish(digest);
    std::free(chunk);
    http.end();

    char actualSha[kOtaShaHexLen] = "";
    digestToHex(digest, actualSha);

    if (m.firmwareSha256[0] != '\0' && !equalsIgnoreCase(actualSha, m.firmwareSha256)) {
        Update.abort();
        std::snprintf(res.message, sizeof(res.message), "Firmware SHA256 mismatch!");
        Serial.printf("[OTA] SHA256 mismatch! Expected=%s Got=%s\n", m.firmwareSha256, actualSha);
        return res;
    }

    if (!Update.end(true)) {
        std::snprintf(res.message, sizeof(res.message), "Update.end failed (err=%u).",
                      static_cast<unsigned>(Update.getError()));
        return res;
    }

    res.ok             = true;
    res.rebootRequired = true;
    std::snprintf(res.message, sizeof(res.message), "Firmware v%s flashed! Rebooting...", m.firmwareVersion);
    if (onProgress != nullptr) onProgress("Rebooting...", 100, userData);
    Serial.printf("[OTA] Tier-2 Firmware OK (%u bytes, sha256=%s)\n",
                  static_cast<unsigned>(written), actualSha);
    return res;
}

}  // namespace sunkpint