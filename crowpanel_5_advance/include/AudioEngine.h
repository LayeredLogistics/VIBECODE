#pragma once

#include <cstddef>
#include <cstdint>
#include <driver/i2s_std.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

namespace sunkpint {

class StorageManager;

using AmpGateCallback = void (*)(bool enabled);

class AudioEngine {
public:
    AudioEngine() = default;
    ~AudioEngine();

    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    bool begin(StorageManager* storage, AmpGateCallback ampCb);
    void tick();
    void stop();

    bool isReady() const;
    bool isPlaying() const;

    void setVolume(uint8_t volumePct);
    uint8_t volume() const;

    void setVoiceVolume(uint8_t volumePct);
    uint8_t voiceVolume() const;

    void setMuted(bool muted);
    bool isMuted() const;

    bool playTone(uint16_t freqHz, uint32_t durationMs);
    bool playTestChime();
    bool playSplashFanfare();
    bool playDungeonDitty();
    bool playWoodKnock();
    bool playTromboneFail();
    bool playNat20Fanfare();
    bool playPitKillStinger();
    bool playMimicAmbush();
    bool playBoozeBlast();
    bool playHeartbeatPulse();
    bool playCatMeow();
    bool playWav(const char* path);
    bool playPcmMono(int16_t* samples, size_t sampleCount, uint32_t sampleRate, bool takeOwnership);

private:
    enum class CmdKind : uint8_t {
        kStop    = 0,
        kTone    = 1,
        kChime   = 2,
        kWav     = 3,
        kPcmMono = 4
    };

    struct AudioCmd {
        CmdKind  kind          = CmdKind::kStop;
        uint16_t freqHz        = 440;
        uint32_t durationMs    = 60;
        char     path[64]      = {0};
        int16_t* pcmSamples    = nullptr;
        size_t   pcmCount      = 0;
        uint32_t sampleRate    = 24000;
        bool     takeOwnership = false;
    };

    static void taskEntry(void* arg);
    void runTaskLoop();
    void drainAndFreeQueue();
    void updateSampleRate(uint32_t rateHz);
    void writeScaledStereo(const int16_t* monoSamples, size_t count, uint8_t gainPct);
    void flushSilence(uint32_t durationMs);
    void renderTone(uint16_t freqHz, uint32_t durationMs);
    void renderChime();
    void renderWavFile(const char* path);
    void renderPcmBuffer(int16_t* samples, size_t count, uint32_t sampleRate, bool takeOwnership);

    StorageManager*   storage_      = nullptr;
    AmpGateCallback   ampCb_        = nullptr;
    i2s_chan_handle_t txChan_       = nullptr;
    QueueHandle_t     cmdQueue_     = nullptr;
    TaskHandle_t      taskHandle_   = nullptr;

    uint32_t          currentRate_  = 24000;
    volatile uint8_t  volumePct_    = 75;
    volatile uint8_t  voiceVolPct_  = 85;
    volatile bool     muted_        = false;
    volatile bool     playing_      = false;
    volatile bool     stopFlag_     = false;
    bool              ready_        = false;
    bool              ampEnabled_   = false;
};

}  // namespace sunkpint