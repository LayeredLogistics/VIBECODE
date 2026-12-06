#pragma once

#include <cstddef>
#include <cstdint>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

namespace sunkpint {

class StorageManager;

// Verified CrowPanel Advance 5.0 (DIS02050A) I2S speaker pins (DIP 0 0: mic&spk)
constexpr int      kPinI2sDout         = 4;
constexpr int      kPinI2sBclk         = 5;
constexpr int      kPinI2sLrc          = 6;
constexpr uint32_t kDefaultSampleRate  = 24000;
constexpr size_t   kMaxAudioPathLen    = 128;

// Invoked exclusively on the main loop() thread via AudioEngine::tick()
using AmpGateCallback = void (*)(bool enable);

class AudioEngine {
public:
    AudioEngine();
    ~AudioEngine();

    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    // Initializes I2S_NUM_0 and spawns the dedicated Core 0 audio task.
    bool begin(StorageManager* storage, AmpGateCallback ampCb = nullptr);
    void end();

    // Must be called in main loop() to safely toggle the 0x30 I2C amp gate.
    void tick();

    bool isReady() const;
    bool isPlaying() const;

    // Non-blocking playback requests (safe to call from UI or network tasks).
    bool playWav(const char* littlefsPath);
    bool playTone(uint16_t freqHz, uint16_t durationMs);
    bool playTestChime();

    // Plays 16-bit mono PCM from PSRAM/RAM (e.g., Gemini 24 kHz TTS buffer).
    // If takeOwnership is true and call returns true, AudioEngine frees samples when done.
    bool playPcmMono(const int16_t* samples,
                     size_t sampleCount,
                     uint32_t sampleRate = kDefaultSampleRate,
                     bool takeOwnership = false);

    // Stops active playback and clears any queued audio commands.
    void stop();

    void setVolume(uint8_t percent);
    uint8_t volume() const;

    void setMuted(bool muted);
    bool isMuted() const;

private:
    enum class CmdType : uint8_t {
        kWavFile = 0,
        kPcmMono,
        kTone,
        kTestChime
    };

    struct AudioCmd {
        CmdType        type;
        char           path[kMaxAudioPathLen];
        const int16_t* pcmSamples;
        size_t         pcmSampleCount;
        uint32_t       sampleRate;
        bool           takeOwnership;
        uint16_t       toneFreqHz;
        uint16_t       toneDurationMs;
    };

    static void audioTaskTrampoline(void* arg);
    void audioTaskLoop();
    void processCommand(const AudioCmd& cmd);
    void handleWavFile(const char* path);
    void handlePcmMono(const int16_t* samples, size_t count, uint32_t sampleRate);
    void handleTone(uint16_t freqHz, uint16_t durationMs);
    void handleTestChime();

    bool configureSampleRate(uint32_t sampleRate);
    void requestAmpOnAndWait();
    void drainQueue();
    uint32_t computeGainQ15() const;
    void writeStereoFrames(const int16_t* stereoData, size_t frameCount);

    StorageManager* storage_;
    AmpGateCallback ampGateCb_;
    QueueHandle_t   cmdQueue_;
    TaskHandle_t    taskHandle_;

    bool          initialized_;
    uint32_t      currentSampleRate_;
    volatile bool playing_;
    volatile bool stopRequested_;
    volatile bool muted_;
    volatile uint8_t volumePct_;

    // Main-thread I2C amp gate coordination
    volatile bool     ampWanted_;
    volatile bool     ampApplied_;
    volatile uint32_t lastAudioEndMs_;
};

}  // namespace sunkpint