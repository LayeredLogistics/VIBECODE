#include "AudioEngine.h"

#include "StorageManager.h"

#include <Arduino.h>
#include <LittleFS.h>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <driver/i2s_std.h>

namespace sunkpint {

namespace {

constexpr auto        kI2sPort        = I2S_NUM_0;
constexpr UBaseType_t kAudioQueueLen  = 4;
constexpr uint32_t    kAudioTaskStack = 4096;
constexpr UBaseType_t kAudioTaskPrio  = 3;
constexpr BaseType_t  kAudioTaskCore  = 0;
constexpr size_t      kChunkFrames    = 256;
constexpr uint8_t     kDmaDescCount   = 6;
constexpr uint32_t    kFsMutexWaitMs  = 1500;
constexpr float       kTwoPi          = 6.283185307f;

i2s_chan_handle_t g_txChan = nullptr;

struct WavFormatInfo {
    uint16_t audioFormat   = 0;
    uint16_t numChannels   = 0;
    uint32_t sampleRate    = 0;
    uint16_t bitsPerSample = 0;
    uint32_t dataSize      = 0;
};

uint16_t readLe16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

uint32_t readLe32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

int16_t applyGainSample(int16_t sample, uint32_t gainQ15) {
    int32_t scaled = (static_cast<int32_t>(sample) * static_cast<int32_t>(gainQ15)) >> 15;
    if (scaled > 32767) {
        return 32767;
    }
    if (scaled < -32768) {
        return -32768;
    }
    return static_cast<int16_t>(scaled);
}

bool parseWavHeader(File& file, WavFormatInfo& outInfo) {
    uint8_t riff[12] = {0};
    if (file.read(riff, sizeof(riff)) != sizeof(riff)) {
        return false;
    }
    if (std::memcmp(riff, "RIFF", 4) != 0 || std::memcmp(riff + 8, "WAVE", 4) != 0) {
        return false;
    }

    bool foundFmt = false;
    while (file.available() >= 8) {
        uint8_t hdr[8] = {0};
        if (file.read(hdr, sizeof(hdr)) != sizeof(hdr)) {
            return false;
        }
        const uint32_t chunkSize = readLe32(hdr + 4);

        if (std::memcmp(hdr, "fmt ", 4) == 0 && chunkSize >= 16) {
            uint8_t fmtBuf[16] = {0};
            if (file.read(fmtBuf, sizeof(fmtBuf)) != sizeof(fmtBuf)) {
                return false;
            }
            outInfo.audioFormat   = readLe16(fmtBuf + 0);
            outInfo.numChannels   = readLe16(fmtBuf + 2);
            outInfo.sampleRate    = readLe32(fmtBuf + 4);
            outInfo.bitsPerSample = readLe16(fmtBuf + 14);
            foundFmt = true;

            const uint32_t rem = chunkSize - 16U;
            if (rem > 0) {
                file.seek(file.position() + rem + (chunkSize & 1U));
            }
        } else if (std::memcmp(hdr, "data", 4) == 0) {
            outInfo.dataSize = chunkSize;
            return foundFmt &&
                   outInfo.audioFormat == 1U &&
                   outInfo.bitsPerSample == 16U &&
                   (outInfo.numChannels == 1U || outInfo.numChannels == 2U) &&
                   outInfo.sampleRate >= 8000U &&
                   outInfo.sampleRate <= 48000U;
        } else {
            file.seek(file.position() + chunkSize + (chunkSize & 1U));
        }
    }
    return false;
}

bool initI2sHardware(uint32_t sampleRate) {
    i2s_chan_config_t chanCfg = I2S_CHANNEL_DEFAULT_CONFIG(kI2sPort, I2S_ROLE_MASTER);
    chanCfg.dma_desc_num      = kDmaDescCount;
    chanCfg.dma_frame_num     = static_cast<uint32_t>(kChunkFrames);
    chanCfg.auto_clear        = true;

    if (i2s_new_channel(&chanCfg, &g_txChan, nullptr) != ESP_OK) {
        Serial.println("[AUDIO] ERROR: i2s_new_channel failed.");
        g_txChan = nullptr;
        return false;
    }

    i2s_std_config_t stdCfg = {};
    stdCfg.clk_cfg          = I2S_STD_CLK_DEFAULT_CONFIG(sampleRate);
    stdCfg.slot_cfg         = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(
        I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO
    );
    stdCfg.gpio_cfg.mclk                  = I2S_GPIO_UNUSED;
    stdCfg.gpio_cfg.bclk                  = static_cast<gpio_num_t>(kPinI2sBclk);
    stdCfg.gpio_cfg.ws                    = static_cast<gpio_num_t>(kPinI2sLrc);
    stdCfg.gpio_cfg.dout                  = static_cast<gpio_num_t>(kPinI2sDout);
    stdCfg.gpio_cfg.din                   = I2S_GPIO_UNUSED;
    stdCfg.gpio_cfg.invert_flags.mclk_inv = false;
    stdCfg.gpio_cfg.invert_flags.bclk_inv = false;
    stdCfg.gpio_cfg.invert_flags.ws_inv   = false;

    if (i2s_channel_init_std_mode(g_txChan, &stdCfg) != ESP_OK) {
        Serial.println("[AUDIO] ERROR: i2s_channel_init_std_mode failed.");
        i2s_del_channel(g_txChan);
        g_txChan = nullptr;
        return false;
    }

    if (i2s_channel_enable(g_txChan) != ESP_OK) {
        Serial.println("[AUDIO] ERROR: i2s_channel_enable failed.");
        i2s_del_channel(g_txChan);
        g_txChan = nullptr;
        return false;
    }
    return true;
}

void deinitI2sHardware() {
    if (g_txChan != nullptr) {
        i2s_channel_disable(g_txChan);
        i2s_del_channel(g_txChan);
        g_txChan = nullptr;
    }
}

bool setI2sSampleRate(uint32_t sampleRate) {
    if (g_txChan == nullptr) {
        return false;
    }
    if (i2s_channel_disable(g_txChan) != ESP_OK) {
        return false;
    }
    i2s_std_clk_config_t clkCfg = I2S_STD_CLK_DEFAULT_CONFIG(sampleRate);
    const esp_err_t clkErr      = i2s_channel_reconfig_std_clock(g_txChan, &clkCfg);
    const esp_err_t enErr       = i2s_channel_enable(g_txChan);
    return (clkErr == ESP_OK) && (enErr == ESP_OK);
}

void flushI2sSilence() {
    if (g_txChan == nullptr) {
        return;
    }
    static constexpr int16_t kSilentFrames[kChunkFrames * 2] = {0};
    size_t bytesWritten = 0;
    for (uint8_t i = 0; i < kDmaDescCount; ++i) {
        i2s_channel_write(g_txChan, kSilentFrames, sizeof(kSilentFrames), &bytesWritten, 100);
    }
}

}  // namespace

AudioEngine::AudioEngine()
    : storage_(nullptr),
      ampGateCb_(nullptr),
      cmdQueue_(nullptr),
      taskHandle_(nullptr),
      initialized_(false),
      currentSampleRate_(kDefaultSampleRate),
      playing_(false),
      stopRequested_(false),
      muted_(false),
      volumePct_(75),
      ampWanted_(false),
      ampApplied_(false),
      lastAudioEndMs_(0) {}

AudioEngine::~AudioEngine() {
    end();
}

bool AudioEngine::begin(StorageManager* storage, AmpGateCallback ampCb) {
    if (initialized_) {
        return true;
    }

    storage_   = storage;
    ampGateCb_ = ampCb;

    if (!initI2sHardware(kDefaultSampleRate)) {
        return false;
    }
    currentSampleRate_ = kDefaultSampleRate;

    cmdQueue_ = xQueueCreate(kAudioQueueLen, sizeof(AudioCmd));
    if (cmdQueue_ == nullptr) {
        Serial.println("[AUDIO] ERROR: Failed to create audio command queue.");
        deinitI2sHardware();
        return false;
    }

    const BaseType_t created = xTaskCreatePinnedToCore(
        audioTaskTrampoline,
        "AudioEngineTask",
        kAudioTaskStack,
        this,
        kAudioTaskPrio,
        &taskHandle_,
        kAudioTaskCore
    );

    if (created != pdPASS) {
        Serial.println("[AUDIO] ERROR: Failed to spawn Core 0 audio task.");
        vQueueDelete(cmdQueue_);
        cmdQueue_ = nullptr;
        deinitI2sHardware();
        return false;
    }

    initialized_ = true;
    Serial.printf("[AUDIO] I2S ready (DOUT=%d BCLK=%d LRC=%d, %lu Hz, Core %d)\n",
                  kPinI2sDout, kPinI2sBclk, kPinI2sLrc,
                  static_cast<unsigned long>(kDefaultSampleRate),
                  static_cast<int>(kAudioTaskCore));
    return true;
}

void AudioEngine::end() {
    if (!initialized_) {
        return;
    }
    stop();
    if (taskHandle_ != nullptr) {
        vTaskDelete(taskHandle_);
        taskHandle_ = nullptr;
    }
    if (cmdQueue_ != nullptr) {
        drainQueue();
        vQueueDelete(cmdQueue_);
        cmdQueue_ = nullptr;
    }
    if (ampGateCb_ != nullptr && ampApplied_) {
        ampGateCb_(false);
        ampApplied_ = false;
    }
    deinitI2sHardware();
    initialized_ = false;
}

void AudioEngine::tick() {
    if (!initialized_ || ampGateCb_ == nullptr) {
        return;
    }

    // Keep the NS4168 amp stably enabled while unmuted to avoid STC8H1K28 turn-off pops.
    const bool wantOn = !muted_ && (ampWanted_ || ampApplied_);
    if (wantOn && !ampApplied_) {
        ampGateCb_(true);
        ampApplied_ = true;
    } else if (!wantOn && ampApplied_) {
        ampGateCb_(false);
        ampApplied_ = false;
    }
}

bool AudioEngine::isReady() const {
    return initialized_;
}

bool AudioEngine::isPlaying() const {
    return playing_;
}

bool AudioEngine::playWav(const char* littlefsPath) {
    if (!initialized_ || littlefsPath == nullptr || littlefsPath[0] != '/') {
        return false;
    }
    const size_t len = std::strlen(littlefsPath);
    if (len == 0 || len >= kMaxAudioPathLen) {
        return false;
    }

    AudioCmd cmd{};
    cmd.type = CmdType::kWavFile;
    std::memcpy(cmd.path, littlefsPath, len + 1U);
    return xQueueSend(cmdQueue_, &cmd, 0) == pdTRUE;
}

bool AudioEngine::playTone(uint16_t freqHz, uint16_t durationMs) {
    if (!initialized_ || freqHz < 50U || durationMs == 0U) {
        return false;
    }
    AudioCmd cmd{};
    cmd.type           = CmdType::kTone;
    cmd.toneFreqHz     = freqHz;
    cmd.toneDurationMs = durationMs;
    return xQueueSend(cmdQueue_, &cmd, 0) == pdTRUE;
}

bool AudioEngine::playTestChime() {
    if (!initialized_) {
        return false;
    }
    AudioCmd cmd{};
    cmd.type = CmdType::kTestChime;
    return xQueueSend(cmdQueue_, &cmd, 0) == pdTRUE;
}

bool AudioEngine::playPcmMono(const int16_t* samples,
                              size_t sampleCount,
                              uint32_t sampleRate,
                              bool takeOwnership) {
    if (!initialized_ || samples == nullptr || sampleCount == 0U) {
        return false;
    }
    AudioCmd cmd{};
    cmd.type           = CmdType::kPcmMono;
    cmd.pcmSamples     = samples;
    cmd.pcmSampleCount = sampleCount;
    cmd.sampleRate     = (sampleRate >= 8000U && sampleRate <= 48000U) ? sampleRate : kDefaultSampleRate;
    cmd.takeOwnership  = takeOwnership;
    return xQueueSend(cmdQueue_, &cmd, 0) == pdTRUE;
}

void AudioEngine::stop() {
    if (!initialized_) {
        return;
    }
    stopRequested_ = true;
    drainQueue();
}

void AudioEngine::setVolume(uint8_t percent) {
    volumePct_ = (percent > 100U) ? 100U : percent;
}

uint8_t AudioEngine::volume() const {
    return volumePct_;
}

void AudioEngine::setMuted(bool muted) {
    muted_ = muted;
}

bool AudioEngine::isMuted() const {
    return muted_;
}

void AudioEngine::audioTaskTrampoline(void* arg) {
    static_cast<AudioEngine*>(arg)->audioTaskLoop();
}

void AudioEngine::audioTaskLoop() {
    AudioCmd cmd{};
    for (;;) {
        if (xQueueReceive(cmdQueue_, &cmd, portMAX_DELAY) == pdTRUE) {
            stopRequested_ = false;
            playing_       = true;
            requestAmpOnAndWait();
            processCommand(cmd);
            flushI2sSilence();
            playing_        = false;
            lastAudioEndMs_ = millis();
        }
    }
}

void AudioEngine::processCommand(const AudioCmd& cmd) {
    switch (cmd.type) {
        case CmdType::kWavFile:
            handleWavFile(cmd.path);
            break;
        case CmdType::kPcmMono:
            handlePcmMono(cmd.pcmSamples, cmd.pcmSampleCount, cmd.sampleRate);
            if (cmd.takeOwnership && cmd.pcmSamples != nullptr) {
                std::free(const_cast<int16_t*>(cmd.pcmSamples));
            }
            break;
        case CmdType::kTone:
            handleTone(cmd.toneFreqHz, cmd.toneDurationMs);
            break;
        case CmdType::kTestChime:
            handleTestChime();
            break;
    }
}

void AudioEngine::handleWavFile(const char* path) {
    if (storage_ == nullptr || !storage_->isMounted()) {
        Serial.println("[AUDIO] Cannot play WAV: LittleFS not mounted.");
        return;
    }

    SemaphoreHandle_t fsMutex = storage_->getBusMutex();
    if (fsMutex == nullptr || xSemaphoreTake(fsMutex, pdMS_TO_TICKS(kFsMutexWaitMs)) != pdTRUE) {
        Serial.println("[AUDIO] Timed out waiting for LittleFS mutex.");
        return;
    }

    File file = LittleFS.open(path, FILE_READ);
    WavFormatInfo info{};
    const bool valid = file && !file.isDirectory() && parseWavHeader(file, info);
    if (!valid) {
        if (file) {
            file.close();
        }
        xSemaphoreGive(fsMutex);
        Serial.printf("[AUDIO] Invalid or missing 16-bit PCM WAV: %s\n", path);
        return;
    }
    xSemaphoreGive(fsMutex);

    if (!configureSampleRate(info.sampleRate)) {
        if (xSemaphoreTake(fsMutex, pdMS_TO_TICKS(kFsMutexWaitMs)) == pdTRUE) {
            file.close();
            xSemaphoreGive(fsMutex);
        }
        return;
    }

    int16_t rawBuf[kChunkFrames * 2];
    int16_t stereoBuf[kChunkFrames * 2];
    const size_t bytesPerFrame = static_cast<size_t>(info.numChannels) * sizeof(int16_t);
    uint32_t remaining = info.dataSize;

    while (remaining >= bytesPerFrame && !stopRequested_) {
        size_t reqBytes = kChunkFrames * bytesPerFrame;
        if (reqBytes > remaining) {
            reqBytes = remaining - (remaining % bytesPerFrame);
        }

        size_t got = 0;
        if (xSemaphoreTake(fsMutex, pdMS_TO_TICKS(kFsMutexWaitMs)) == pdTRUE) {
            got = file.read(reinterpret_cast<uint8_t*>(rawBuf), reqBytes);
            xSemaphoreGive(fsMutex);
        }
        if (got < bytesPerFrame) {
            break;
        }

        const size_t frames = got / bytesPerFrame;
        const uint32_t gain = computeGainQ15();
        if (info.numChannels == 1U) {
            for (size_t i = 0; i < frames; ++i) {
                const int16_t s = applyGainSample(rawBuf[i], gain);
                stereoBuf[2U * i]      = s;
                stereoBuf[2U * i + 1U] = s;
            }
        } else {
            for (size_t i = 0; i < frames * 2U; ++i) {
                stereoBuf[i] = applyGainSample(rawBuf[i], gain);
            }
        }

        writeStereoFrames(stereoBuf, frames);
        remaining -= static_cast<uint32_t>(frames * bytesPerFrame);
    }

    if (xSemaphoreTake(fsMutex, pdMS_TO_TICKS(kFsMutexWaitMs)) == pdTRUE) {
        file.close();
        xSemaphoreGive(fsMutex);
    }
}

void AudioEngine::handlePcmMono(const int16_t* samples, size_t count, uint32_t sampleRate) {
    if (!configureSampleRate(sampleRate)) {
        return;
    }

    const size_t rampFrames = (sampleRate * 10U) / 1000U;  // 10 ms anti-click fade-in/out
    int16_t stereoBuf[kChunkFrames * 2];
    size_t offset = 0;
    while (offset < count && !stopRequested_) {
        const size_t frames = ((count - offset) < kChunkFrames) ? (count - offset) : kChunkFrames;
        const uint32_t baseGain = computeGainQ15();
        for (size_t i = 0; i < frames; ++i) {
            const size_t idx = offset + i;
            uint32_t gain = baseGain;
            if (rampFrames > 0U) {
                if (idx < rampFrames) {
                    gain = (baseGain * static_cast<uint32_t>(idx)) / static_cast<uint32_t>(rampFrames);
                } else if (count - idx < rampFrames) {
                    gain = (baseGain * static_cast<uint32_t>(count - idx)) / static_cast<uint32_t>(rampFrames);
                }
            }
            const int16_t s = applyGainSample(samples[idx], gain);
            stereoBuf[2U * i]      = s;
            stereoBuf[2U * i + 1U] = s;
        }
        writeStereoFrames(stereoBuf, frames);
        offset += frames;
    }
}

void AudioEngine::handleTone(uint16_t freqHz, uint16_t durationMs) {
    if (!configureSampleRate(kDefaultSampleRate)) {
        return;
    }

    const size_t totalFrames = (static_cast<size_t>(kDefaultSampleRate) * durationMs) / 1000U;
    const size_t rampFrames  = (kDefaultSampleRate * 8U) / 1000U;
    const float  phaseInc    = (kTwoPi * static_cast<float>(freqHz)) / static_cast<float>(kDefaultSampleRate);

    int16_t stereoBuf[kChunkFrames * 2];
    float   phase  = 0.0f;
    size_t  played = 0;

    while (played < totalFrames && !stopRequested_) {
        const size_t frames = ((totalFrames - played) < kChunkFrames) ? (totalFrames - played) : kChunkFrames;
        const uint32_t gain = computeGainQ15();

        for (size_t i = 0; i < frames; ++i) {
            const size_t idx = played + i;
            float env = 1.0f;
            if (idx < rampFrames) {
                env = static_cast<float>(idx) / static_cast<float>(rampFrames);
            } else if (totalFrames - idx < rampFrames) {
                env = static_cast<float>(totalFrames - idx) / static_cast<float>(rampFrames);
            }
            const int16_t raw = static_cast<int16_t>(std::sin(phase) * 18000.0f * env);
            const int16_t s   = applyGainSample(raw, gain);
            stereoBuf[2U * i]      = s;
            stereoBuf[2U * i + 1U] = s;

            phase += phaseInc;
            if (phase >= kTwoPi) {
                phase -= kTwoPi;
            }
        }
        writeStereoFrames(stereoBuf, frames);
        played += frames;
    }
}

void AudioEngine::handleTestChime() {
    // 3-note tavern boot triad: C5 -> E5 -> G5
    constexpr uint16_t kNotes[3] = {523, 659, 784};
    for (uint16_t note : kNotes) {
        if (stopRequested_) {
            break;
        }
        handleTone(note, 95);
    }
}

bool AudioEngine::configureSampleRate(uint32_t sampleRate) {
    if (sampleRate == currentSampleRate_) {
        return true;
    }
    if (!setI2sSampleRate(sampleRate)) {
        Serial.printf("[AUDIO] ERROR: Failed to set I2S sample rate to %lu Hz.\n",
                      static_cast<unsigned long>(sampleRate));
        return false;
    }
    currentSampleRate_ = sampleRate;
    return true;
}

void AudioEngine::requestAmpOnAndWait() {
    ampWanted_ = true;
    if (ampGateCb_ == nullptr) {
        return;
    }
    // Wait up to 30 ms for main loop() AudioEngine::tick() to assert 0x30 amp ON
    for (uint8_t i = 0; i < 6 && !ampApplied_; ++i) {
        vTaskDelay(pdMS_TO_TICKS(5));
    }
}

void AudioEngine::drainQueue() {
    if (cmdQueue_ == nullptr) {
        return;
    }
    AudioCmd dropped{};
    while (xQueueReceive(cmdQueue_, &dropped, 0) == pdTRUE) {
        if (dropped.type == CmdType::kPcmMono &&
            dropped.takeOwnership &&
            dropped.pcmSamples != nullptr) {
            std::free(const_cast<int16_t*>(dropped.pcmSamples));
        }
    }
}

uint32_t AudioEngine::computeGainQ15() const {
    if (muted_ || volumePct_ == 0U) {
        return 0U;
    }
    const uint32_t v = volumePct_;
    return (v * v * 32768U) / 10000U;
}

void AudioEngine::writeStereoFrames(const int16_t* stereoData, size_t frameCount) {
    if (g_txChan == nullptr) {
        return;
    }
    size_t bytesWritten = 0;
    const size_t totalBytes = frameCount * 2U * sizeof(int16_t);
    i2s_channel_write(g_txChan, stereoData, totalBytes, &bytesWritten, 250);
}

}  // namespace sunkpint