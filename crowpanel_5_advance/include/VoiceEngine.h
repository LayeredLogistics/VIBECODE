#pragma once

#include <cstddef>
#include <cstdint>

namespace sunkpint {

class AudioEngine;
class StorageManager;

constexpr size_t kVoiceApiKeyMaxLen = 96;
constexpr size_t kVoiceModelMaxLen  = 48;
constexpr size_t kVoiceNameMaxLen   = 24;
constexpr size_t kVoiceTextMaxLen   = 256;
constexpr size_t kVoiceSlotMaxLen   = 16;

enum class VoiceState : uint8_t {
    kIdle  = 0,
    kBusy  = 1,
    kReady = 2,
    kError = 3
};

using VoiceDoneCallback      = void (*)(bool ok, const char* statusMsg, void* userData);
using VoiceQuotaGateCallback = bool (*)(void* userData);

class VoiceEngine {
public:
    VoiceEngine();
    ~VoiceEngine();

    VoiceEngine(const VoiceEngine&) = delete;
    VoiceEngine& operator=(const VoiceEngine&) = delete;

    bool begin(AudioEngine* audio,
               StorageManager* storage = nullptr,
               VoiceDoneCallback onDone = nullptr,
               void* userData = nullptr);

    void setApiKey(const char* apiKey);
    void setModel(const char* modelName);
    void setVoice(const char* voiceName);
    void setQuotaGate(VoiceQuotaGateCallback gate, void* userData = nullptr);
    bool hasApiKey() const;

    // Plays from /audio/tts/<cacheSlot>.wav if hash matches; otherwise synthesizes via Gemini TTS.
    bool speak(const char* text,
               const char* styleHint = nullptr,
               const char* cacheSlot = "say");

    // Core 1 service hook: plays freshly decoded PCM, flushes pending WAV cache when safeForFlash.
    void tick(bool safeForFlash);

    bool hasCachedSlot(const char* cacheSlot) const;
    bool clearCache();

    VoiceState state() const;
    const char* lastStatus() const;
    static const char* stateName(VoiceState state);

private:
    static void workerTaskEntry(void* arg);
    void runWorkerRequest();
    bool tryPlayCached(const char* cacheSlot, const char* expectedHash);
    void flushPendingCache();
    void freePendingCache();

    static uint32_t computeTextHash(const char* voiceName, const char* text);
    static void formatHashHex(uint32_t hash, char outHex[12]);
    static void writeWavHeader(uint8_t* dst44, uint32_t pcmBytes, uint32_t sampleRate);
    static bool extractAndDecodePcm(const char* rawJson,
                                    size_t rawLen,
                                    int16_t*& outPcm,
                                    size_t& outSamples,
                                    uint32_t& outSampleRate);

    AudioEngine*           audio_;
    StorageManager*        storage_;
    VoiceDoneCallback      onDone_;
    void*                  userData_;
    VoiceQuotaGateCallback quotaGate_     = nullptr;
    void*                  quotaUserData_ = nullptr;

    char apiKey_[kVoiceApiKeyMaxLen] = "";
    char model_[kVoiceModelMaxLen]   = "gemini-3.8-flash-tts";
    char voice_[kVoiceNameMaxLen]    = "Charon";

    volatile VoiceState state_       = VoiceState::kIdle;
    volatile bool       resultReady_ = false;
    volatile bool       resultOk_    = false;

    int16_t* pendingPcm_             = nullptr;
    size_t   pendingSamples_         = 0;
    uint32_t pendingRate_            = 24000;

    bool     cacheWriteDirty_        = false;
    uint8_t* pendingCacheWav_        = nullptr;
    size_t   pendingCacheBytes_      = 0;
    char     pendingCacheSlot_[kVoiceSlotMaxLen] = "";
    char     pendingCacheHash_[12]   = "";

    char reqText_[kVoiceTextMaxLen]  = "";
    char reqSlot_[kVoiceSlotMaxLen]  = "say";
    char reqHash_[12]                = "";
    char lastStatus_[96]             = "Idle";
};

}  // namespace sunkpint