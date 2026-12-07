#include "VoiceEngine.h"

#include "AudioEngine.h"
#include "StorageManager.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <Stream.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

namespace sunkpint {

namespace {

constexpr const char* kTtsCacheDir   = "/audio/tts";
constexpr size_t   kReqBufBytes      = 1024;
constexpr size_t   kRespBufBytes     = 1024U * 1024U;  // 1 MB PSRAM (~15s of 24 kHz Base64 PCM)
constexpr uint32_t kTtsHttpTimeoutMs = 20000;
constexpr uint32_t kWorkerStackBytes = 8192;
constexpr uint32_t kDefaultTtsRate   = 24000;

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

class PsramBufferSink : public Stream {
public:
    PsramBufferSink(char* buf, size_t cap) : buf_(buf), cap_(cap), len_(0) {}

    size_t write(uint8_t b) override {
        if (len_ + 1U >= cap_) return 0;
        buf_[len_++] = static_cast<char>(b);
        buf_[len_]   = '\0';
        return 1;
    }

    size_t write(const uint8_t* data, size_t size) override {
        if (data == nullptr || size == 0U || len_ + 1U >= cap_) return 0;
        const size_t space  = (cap_ - 1U) - len_;
        const size_t toCopy = (size < space) ? size : space;
        std::memcpy(buf_ + len_, data, toCopy);
        len_ += toCopy;
        buf_[len_] = '\0';
        return toCopy;
    }

    int available() override { return 0; }
    int read() override { return -1; }
    int peek() override { return -1; }

    size_t length() const { return len_; }

private:
    char*  buf_;
    size_t cap_;
    size_t len_;
};

void* allocPsram(size_t bytes) {
    void* p = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return (p != nullptr) ? p : std::malloc(bytes);
}

void putLe16(uint8_t* p, uint16_t v) {
    p[0] = static_cast<uint8_t>(v & 0xFFU);
    p[1] = static_cast<uint8_t>((v >> 8) & 0xFFU);
}

void putLe32(uint8_t* p, uint32_t v) {
    p[0] = static_cast<uint8_t>(v & 0xFFU);
    p[1] = static_cast<uint8_t>((v >> 8) & 0xFFU);
    p[2] = static_cast<uint8_t>((v >> 16) & 0xFFU);
    p[3] = static_cast<uint8_t>((v >> 24) & 0xFFU);
}

int8_t b64Val(char c) {
    if (c >= 'A' && c <= 'Z') return static_cast<int8_t>(c - 'A');
    if (c >= 'a' && c <= 'z') return static_cast<int8_t>(c - 'a' + 26);
    if (c >= '0' && c <= '9') return static_cast<int8_t>(c - '0' + 52);
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

size_t decodeBase64(const char* src, size_t srcLen, uint8_t* dst, size_t dstCap) {
    size_t outLen = 0;
    uint32_t acc  = 0;
    int bits      = 0;

    for (size_t i = 0; i < srcLen; ++i) {
        const char c = src[i];
        if (c == '=') break;
        const int8_t v = b64Val(c);
        if (v < 0) continue;

        acc = (acc << 6) | static_cast<uint32_t>(v);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            if (outLen >= dstCap) break;
            dst[outLen++] = static_cast<uint8_t>((acc >> bits) & 0xFFU);
        }
    }
    return outLen;
}

uint32_t parseRateFromMime(const char* rawJson) {
    const char* p = std::strstr(rawJson, "rate=");
    if (p == nullptr) return kDefaultTtsRate;
    const unsigned long rate = std::strtoul(p + 5, nullptr, 10);
    if (rate >= 8000UL && rate <= 48000UL) return static_cast<uint32_t>(rate);
    return kDefaultTtsRate;
}

// Removes trailing Gemini TTS clipping bursts preceded by a quiet gap in the final 600 ms.
size_t trimTrailingArtifact(int16_t* pcm, size_t samples, uint32_t sampleRate) {
    if (pcm == nullptr || samples < sampleRate / 2U) return samples;

    const size_t winSamples = (sampleRate * 20U) / 1000U;
    if (winSamples == 0U) return samples;

    constexpr int32_t kQuietPeak  = 600;
    constexpr int32_t kSpikePeak  = 2000;
    constexpr size_t  kScanWins   = 30U;
    constexpr size_t  kMinGapWins = 5U;

    const size_t totalWins = samples / winSamples;
    const size_t scanStart = (totalWins > kScanWins) ? (totalWins - kScanWins) : 0U;

    auto windowPeak = [&](size_t wIdx) -> int32_t {
        const size_t start = wIdx * winSamples;
        int32_t peak = 0;
        for (size_t i = 0; i < winSamples; ++i) {
            const int32_t v = std::abs(static_cast<int32_t>(pcm[start + i]));
            if (v > peak) peak = v;
        }
        return peak;
    };

    bool   sawTailSpike = false;
    size_t quietRun     = 0;
    size_t cutWin       = totalWins;

    for (size_t w = totalWins; w > scanStart; --w) {
        const int32_t p = windowPeak(w - 1U);
        if (!sawTailSpike) {
            if (p >= kSpikePeak) sawTailSpike = true;
            continue;
        }
        if (p < kQuietPeak) {
            ++quietRun;
            if (quietRun >= kMinGapWins) cutWin = w - 1U;
        } else if (quietRun >= kMinGapWins) {
            break;
        } else {
            quietRun = 0;
        }
    }

    if (cutWin < totalWins) {
        const size_t trimmedWins = (cutWin + 2U < totalWins) ? (cutWin + 2U) : cutWin;
        const size_t newSamples  = trimmedWins * winSamples;
        Serial.printf("[VOICE] Trimmed trailing crunch (%u -> %u samples)\n",
                      static_cast<unsigned>(samples), static_cast<unsigned>(newSamples));
        samples = newSamples;
    }

    const size_t fadeSamples = (sampleRate * 25U) / 1000U;
    if (fadeSamples > 0U && samples > fadeSamples) {
        const size_t fadeStart = samples - fadeSamples;
        for (size_t i = 0; i < fadeSamples; ++i) {
            const int32_t scale = static_cast<int32_t>(fadeSamples - i);
            pcm[fadeStart + i] = static_cast<int16_t>(
                (static_cast<int32_t>(pcm[fadeStart + i]) * scale) / static_cast<int32_t>(fadeSamples)
            );
        }
    }
    return samples;
}

}  // namespace

VoiceEngine::VoiceEngine()
    : audio_(nullptr),
      storage_(nullptr),
      onDone_(nullptr),
      userData_(nullptr) {}

VoiceEngine::~VoiceEngine() {
    if (pendingPcm_ != nullptr) {
        std::free(pendingPcm_);
        pendingPcm_ = nullptr;
    }
    freePendingCache();
}

bool VoiceEngine::begin(AudioEngine* audio,
                        StorageManager* storage,
                        VoiceDoneCallback onDone,
                        void* userData) {
    audio_    = audio;
    storage_  = storage;
    onDone_   = onDone;
    userData_ = userData;
    state_    = VoiceState::kIdle;
    std::snprintf(lastStatus_, sizeof(lastStatus_), "Ready");
    return true;
}

void VoiceEngine::setApiKey(const char* apiKey) {
    if (apiKey == nullptr) {
        apiKey_[0] = '\0';
        return;
    }
    while (*apiKey != '\0' && (std::isspace(static_cast<unsigned char>(*apiKey)) || *apiKey == '"' || *apiKey == '\'')) {
        ++apiKey;
    }
    size_t len = std::strlen(apiKey);
    while (len > 0U && (std::isspace(static_cast<unsigned char>(apiKey[len - 1U])) ||
                        apiKey[len - 1U] == '"' || apiKey[len - 1U] == '\'')) {
        --len;
    }
    if (len >= sizeof(apiKey_)) len = sizeof(apiKey_) - 1U;
    std::memcpy(apiKey_, apiKey, len);
    apiKey_[len] = '\0';
}

void VoiceEngine::setModel(const char* modelName) {
    if (modelName == nullptr || modelName[0] == '\0') return;
    std::snprintf(model_, sizeof(model_), "%s", modelName);
}

void VoiceEngine::setVoice(const char* voiceName) {
    if (voiceName == nullptr || voiceName[0] == '\0') return;
    std::snprintf(voice_, sizeof(voice_), "%s", voiceName);
}

void VoiceEngine::setQuotaGate(VoiceQuotaGateCallback gate, void* userData) {
    quotaGate_     = gate;
    quotaUserData_ = userData;
}

bool VoiceEngine::hasApiKey() const {
    return apiKey_[0] != '\0';
}

bool VoiceEngine::speak(const char* text, const char* /*styleHint*/, const char* cacheSlot) {
    if (state_ == VoiceState::kBusy) {
        std::snprintf(lastStatus_, sizeof(lastStatus_), "TTS request already in progress.");
        return false;
    }
    if (text == nullptr || text[0] == '\0') {
        std::snprintf(lastStatus_, sizeof(lastStatus_), "Empty TTS text.");
        return false;
    }

    char hashHex[12];
    formatHashHex(computeTextHash(voice_, text), hashHex);

    // Local LittleFS WAV cache hits bypass API quota & Wi-Fi requirements.
    if (cacheSlot != nullptr && cacheSlot[0] != '\0' && tryPlayCached(cacheSlot, hashHex)) {
        return true;
    }

    if (!hasApiKey()) {
        state_ = VoiceState::kError;
        std::snprintf(lastStatus_, sizeof(lastStatus_), "No cached clip & API key unset.");
        return false;
    }
    if (WiFi.status() != WL_CONNECTED) {
        state_ = VoiceState::kError;
        std::snprintf(lastStatus_, sizeof(lastStatus_), "Offline & no cached clip.");
        return false;
    }
    if (quotaGate_ != nullptr && !quotaGate_(quotaUserData_)) {
        state_ = VoiceState::kError;
        std::snprintf(lastStatus_, sizeof(lastStatus_), "Daily AI cap reached; no cached clip.");
        return false;
    }

    std::snprintf(reqText_, sizeof(reqText_), "%s", text);
    std::snprintf(reqSlot_, sizeof(reqSlot_), "%s", (cacheSlot != nullptr) ? cacheSlot : "");
    std::snprintf(reqHash_, sizeof(reqHash_), "%s", hashHex);

    resultReady_ = false;
    resultOk_    = false;
    state_       = VoiceState::kBusy;
    std::snprintf(lastStatus_, sizeof(lastStatus_), "Synthesizing voice...");

    const BaseType_t created = xTaskCreatePinnedToCore(
        workerTaskEntry,
        "VoiceEngineTask",
        kWorkerStackBytes,
        this,
        1,
        nullptr,
        0  // Core 0: keeps LVGL / I2C / RGB565 on Core 1 smooth
    );
    if (created != pdPASS) {
        state_ = VoiceState::kError;
        std::snprintf(lastStatus_, sizeof(lastStatus_), "Failed to spawn Voice worker.");
        return false;
    }
    return true;
}

void VoiceEngine::tick(bool safeForFlash) {
    if (resultReady_) {
        resultReady_ = false;

        const bool ok      = resultOk_;
        int16_t*   pcm     = pendingPcm_;
        const size_t count = pendingSamples_;
        const uint32_t hz  = pendingRate_;

        pendingPcm_     = nullptr;
        pendingSamples_ = 0;

        bool played = false;
        if (ok && pcm != nullptr && count > 0U) {
            if (audio_ != nullptr && audio_->isReady()) {
                played = audio_->playPcmMono(pcm, count, hz, /*takeOwnership=*/true);
                if (!played) {
                    std::free(pcm);
                    std::snprintf(lastStatus_, sizeof(lastStatus_), "Audio queue full; dropped TTS.");
                }
            } else {
                std::free(pcm);
                std::snprintf(lastStatus_, sizeof(lastStatus_), "AudioEngine not ready.");
            }
        } else if (pcm != nullptr) {
            std::free(pcm);
        }

        state_ = (ok && played) ? VoiceState::kReady : VoiceState::kError;
        if (onDone_ != nullptr) {
            onDone_(ok && played, lastStatus_, userData_);
        }
    }

    if (cacheWriteDirty_ && safeForFlash) {
        flushPendingCache();
    }
}

bool VoiceEngine::hasCachedSlot(const char* cacheSlot) const {
    if (storage_ == nullptr || !storage_->isMounted() || cacheSlot == nullptr || cacheSlot[0] == '\0') {
        return false;
    }
    char wavPath[64];
    char hashPath[64];
    std::snprintf(wavPath, sizeof(wavPath), "%s/%s.wav", kTtsCacheDir, cacheSlot);
    std::snprintf(hashPath, sizeof(hashPath), "%s/%s.hash", kTtsCacheDir, cacheSlot);
    return storage_->exists(wavPath) && storage_->exists(hashPath);
}

bool VoiceEngine::clearCache() {
    freePendingCache();
    if (storage_ == nullptr || !storage_->isMounted()) return false;
    static constexpr const char* kSlots[] = {"rumor", "taunt", "say"};
    bool ok = true;
    for (const char* s : kSlots) {
        char p[64];
        std::snprintf(p, sizeof(p), "%s/%s.wav", kTtsCacheDir, s);
        ok = storage_->removeFile(p) && ok;
        std::snprintf(p, sizeof(p), "%s/%s.hash", kTtsCacheDir, s);
        ok = storage_->removeFile(p) && ok;
    }
    Serial.println("[VOICE] Cleared /audio/tts cache.");
    return ok;
}

VoiceState VoiceEngine::state() const { return state_; }
const char* VoiceEngine::lastStatus() const { return lastStatus_; }

const char* VoiceEngine::stateName(VoiceState state) {
    switch (state) {
        case VoiceState::kBusy:  return "BUSY";
        case VoiceState::kReady: return "READY";
        case VoiceState::kError: return "ERROR";
        case VoiceState::kIdle:
        default:                 return "IDLE";
    }
}

bool VoiceEngine::tryPlayCached(const char* cacheSlot, const char* expectedHash) {
    if (storage_ == nullptr || !storage_->isMounted() || audio_ == nullptr || !audio_->isReady()) {
        return false;
    }
    char wavPath[64];
    char hashPath[64];
    std::snprintf(wavPath, sizeof(wavPath), "%s/%s.wav", kTtsCacheDir, cacheSlot);
    std::snprintf(hashPath, sizeof(hashPath), "%s/%s.hash", kTtsCacheDir, cacheSlot);

    if (!storage_->exists(wavPath) || !storage_->exists(hashPath)) {
        return false;
    }

    char storedHash[16] = "";
    if (storage_->readTextFile(hashPath, storedHash, sizeof(storedHash)) == 0U) {
        return false;
    }
    if (std::strcmp(storedHash, expectedHash) != 0) {
        return false;
    }

    if (!audio_->playWav(wavPath)) {
        return false;
    }

    state_ = VoiceState::kReady;
    std::snprintf(lastStatus_, sizeof(lastStatus_), "Playing cached (%s)", cacheSlot);
    Serial.printf("[VOICE] Cache HIT: %s (hash=%s)\n", wavPath, expectedHash);
    if (onDone_ != nullptr) {
        onDone_(true, lastStatus_, userData_);
    }
    return true;
}

void VoiceEngine::flushPendingCache() {
    if (storage_ == nullptr || !storage_->isMounted() ||
        pendingCacheWav_ == nullptr || pendingCacheBytes_ <= 44U) {
        freePendingCache();
        return;
    }

    storage_->ensureDir(kTtsCacheDir);
    char wavPath[64];
    char hashPath[64];
    std::snprintf(wavPath, sizeof(wavPath), "%s/%s.wav", kTtsCacheDir, pendingCacheSlot_);
    std::snprintf(hashPath, sizeof(hashPath), "%s/%s.hash", kTtsCacheDir, pendingCacheSlot_);

    const bool wavOk = storage_->writeTextFileAtomic(
        wavPath, reinterpret_cast<const char*>(pendingCacheWav_), pendingCacheBytes_
    );
    const bool hashOk = wavOk && storage_->writeTextFileAtomic(
        hashPath, pendingCacheHash_, std::strlen(pendingCacheHash_)
    );

    Serial.printf("[VOICE] Cached %s (%u KB, hash=%s): %s\n",
                  wavPath, static_cast<unsigned>(pendingCacheBytes_ / 1024U),
                  pendingCacheHash_, (wavOk && hashOk) ? "OK" : "FAIL");
    freePendingCache();
}

void VoiceEngine::freePendingCache() {
    cacheWriteDirty_   = false;
    pendingCacheBytes_ = 0;
    if (pendingCacheWav_ != nullptr) {
        std::free(pendingCacheWav_);
        pendingCacheWav_ = nullptr;
    }
}

uint32_t VoiceEngine::computeTextHash(const char* voiceName, const char* text) {
    uint32_t h = 2166136261UL;
    if (voiceName != nullptr) {
        for (const char* p = voiceName; *p != '\0'; ++p) {
            h ^= static_cast<uint8_t>(*p);
            h *= 16777619UL;
        }
    }
    h ^= static_cast<uint8_t>(':');
    h *= 16777619UL;
    if (text != nullptr) {
        for (const char* p = text; *p != '\0'; ++p) {
            h ^= static_cast<uint8_t>(*p);
            h *= 16777619UL;
        }
    }
    return h;
}

void VoiceEngine::formatHashHex(uint32_t hash, char outHex[12]) {
    std::snprintf(outHex, 12, "%08lx", static_cast<unsigned long>(hash));
}

void VoiceEngine::writeWavHeader(uint8_t* dst44, uint32_t pcmBytes, uint32_t sampleRate) {
    std::memcpy(dst44 + 0, "RIFF", 4);
    putLe32(dst44 + 4, 36U + pcmBytes);
    std::memcpy(dst44 + 8, "WAVE", 4);
    std::memcpy(dst44 + 12, "fmt ", 4);
    putLe32(dst44 + 16, 16U);
    putLe16(dst44 + 20, 1U);   // PCM
    putLe16(dst44 + 22, 1U);   // Mono
    putLe32(dst44 + 24, sampleRate);
    putLe32(dst44 + 28, sampleRate * 2U);
    putLe16(dst44 + 32, 2U);
    putLe16(dst44 + 34, 16U);
    std::memcpy(dst44 + 36, "data", 4);
    putLe32(dst44 + 40, pcmBytes);
}

void VoiceEngine::workerTaskEntry(void* arg) {
    auto* self = static_cast<VoiceEngine*>(arg);
    if (self != nullptr) {
        self->runWorkerRequest();
    }
    vTaskDelete(nullptr);
}

void VoiceEngine::runWorkerRequest() {
    char* reqBody  = static_cast<char*>(allocPsram(kReqBufBytes));
    char* respBody = static_cast<char*>(allocPsram(kRespBufBytes));
    if (reqBody == nullptr || respBody == nullptr) {
        if (reqBody != nullptr) std::free(reqBody);
        if (respBody != nullptr) std::free(respBody);
        std::snprintf(lastStatus_, sizeof(lastStatus_), "PSRAM alloc failed for TTS.");
        resultOk_    = false;
        resultReady_ = true;
        return;
    }

    {
        PsramJsonAllocator alloc;
        JsonDocument reqDoc(&alloc);

        JsonArray contents = reqDoc["contents"].to<JsonArray>();
        JsonObject msg     = contents.add<JsonObject>();
        JsonArray parts    = msg["parts"].to<JsonArray>();
        parts.add<JsonObject>()["text"] = reqText_;

        JsonObject genCfg = reqDoc["generationConfig"].to<JsonObject>();
        JsonArray mods    = genCfg["responseModalities"].to<JsonArray>();
        mods.add("AUDIO");

        JsonObject voiceCfg = genCfg["speechConfig"]["voiceConfig"]["prebuiltVoiceConfig"].to<JsonObject>();
        voiceCfg["voiceName"] = voice_;

        serializeJson(reqDoc, reqBody, kReqBufBytes);
    }

    char url[240];
    std::snprintf(url, sizeof(url),
                  "https://generativelanguage.googleapis.com/v1beta/models/%s:generateContent?key=%s",
                  model_, apiKey_);

    WiFiClientSecure tlsClient;
    tlsClient.setInsecure();

    HTTPClient http;
    http.setTimeout(kTtsHttpTimeoutMs);
    if (!http.begin(tlsClient, url)) {
        std::free(reqBody);
        std::free(respBody);
        std::snprintf(lastStatus_, sizeof(lastStatus_), "TTS HTTPS begin() failed.");
        resultOk_    = false;
        resultReady_ = true;
        return;
    }

    http.addHeader("Content-Type", "application/json");
    const int httpCode = http.POST(reinterpret_cast<uint8_t*>(reqBody), std::strlen(reqBody));
    std::free(reqBody);

    respBody[0] = '\0';
    PsramBufferSink sink(respBody, kRespBufBytes);
    if (httpCode > 0) {
        http.writeToStream(&sink);
    }
    http.end();

    if (httpCode != HTTP_CODE_OK) {
        Serial.printf("[VOICE] Gemini TTS HTTP failed (code=%d)\n", httpCode);
        if (sink.length() > 0U) {
            Serial.printf("[VOICE] Error body: %.400s\n", respBody);
        }
        std::free(respBody);
        std::snprintf(lastStatus_, sizeof(lastStatus_), "TTS HTTP error %d.", httpCode);
        resultOk_    = false;
        resultReady_ = true;
        return;
    }

    int16_t* pcm     = nullptr;
    size_t   samples = 0;
    uint32_t rate    = kDefaultTtsRate;
    const bool ok    = extractAndDecodePcm(respBody, sink.length(), pcm, samples, rate);
    std::free(respBody);

    if (ok) {
        samples         = trimTrailingArtifact(pcm, samples, rate);
        pendingPcm_     = pcm;
        pendingSamples_ = samples;
        pendingRate_    = rate;

        // Stage a PSRAM WAV copy for Tavern-Idle LittleFS caching
        if (storage_ != nullptr && reqSlot_[0] != '\0') {
            freePendingCache();
            const uint32_t pcmBytes = static_cast<uint32_t>(samples * sizeof(int16_t));
            const size_t   wavTotal = 44U + pcmBytes;
            auto* wavBuf = static_cast<uint8_t*>(allocPsram(wavTotal));
            if (wavBuf != nullptr) {
                writeWavHeader(wavBuf, pcmBytes, rate);
                std::memcpy(wavBuf + 44, pcm, pcmBytes);
                pendingCacheWav_   = wavBuf;
                pendingCacheBytes_ = wavTotal;
                std::snprintf(pendingCacheSlot_, sizeof(pendingCacheSlot_), "%s", reqSlot_);
                std::snprintf(pendingCacheHash_, sizeof(pendingCacheHash_), "%s", reqHash_);
                cacheWriteDirty_   = true;
            }
        }

        const uint32_t ms = static_cast<uint32_t>((samples * 1000ULL) / rate);
        std::snprintf(lastStatus_, sizeof(lastStatus_), "Playing %.1fs (%lu Hz)",
                      static_cast<double>(ms) / 1000.0, static_cast<unsigned long>(rate));
        Serial.printf("[VOICE] Decoded %u PCM samples (%lu ms @ %lu Hz)\n",
                      static_cast<unsigned>(samples), static_cast<unsigned long>(ms),
                      static_cast<unsigned long>(rate));
    } else {
        std::snprintf(lastStatus_, sizeof(lastStatus_), "Failed to decode TTS audio.");
        Serial.println("[VOICE] ERROR: Could not locate or decode inlineData PCM.");
    }

    resultOk_    = ok;
    resultReady_ = true;
}

bool VoiceEngine::extractAndDecodePcm(const char* rawJson,
                                      size_t rawLen,
                                      int16_t*& outPcm,
                                      size_t& outSamples,
                                      uint32_t& outSampleRate) {
    outPcm        = nullptr;
    outSamples    = 0;
    outSampleRate = kDefaultTtsRate;
    if (rawJson == nullptr || rawLen == 0U) return false;

    outSampleRate = parseRateFromMime(rawJson);

    const char* dataKey = std::strstr(rawJson, "\"data\"");
    if (dataKey == nullptr) return false;

    const char* colon = std::strchr(dataKey + 6, ':');
    if (colon == nullptr) return false;

    const char* qStart = std::strchr(colon + 1, '"');
    if (qStart == nullptr) return false;
    ++qStart;

    const char* qEnd = std::strchr(qStart, '"');
    if (qEnd == nullptr || qEnd <= qStart) return false;

    const size_t b64Len  = static_cast<size_t>(qEnd - qStart);
    const size_t maxBytes = ((b64Len * 3U) / 4U) + 4U;

    uint8_t* rawPcm = static_cast<uint8_t*>(allocPsram(maxBytes));
    if (rawPcm == nullptr) return false;

    const size_t decodedBytes = decodeBase64(qStart, b64Len, rawPcm, maxBytes);
    if (decodedBytes < 4U) {
        std::free(rawPcm);
        return false;
    }

    size_t offset = 0;
    if (decodedBytes > 44U && std::memcmp(rawPcm, "RIFF", 4) == 0 && std::memcmp(rawPcm + 8, "WAVE", 4) == 0) {
        offset = 44U;
        std::memmove(rawPcm, rawPcm + offset, decodedBytes - offset);
    }

    const size_t pcmBytes = decodedBytes - offset;
    outPcm     = reinterpret_cast<int16_t*>(rawPcm);
    outSamples = pcmBytes / sizeof(int16_t);
    return outSamples > 0U;
}

}  // namespace sunkpint