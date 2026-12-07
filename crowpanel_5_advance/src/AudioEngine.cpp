#include "AudioEngine.h"

#include "StorageManager.h"

#include <Arduino.h>
#include <LittleFS.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <esp_heap_caps.h>
#include <freertos/semphr.h>

namespace sunkpint {

namespace {

constexpr gpio_num_t kPinI2sDout     = GPIO_NUM_4;
constexpr gpio_num_t kPinI2sBclk     = GPIO_NUM_5;
constexpr gpio_num_t kPinI2sLrc      = GPIO_NUM_6;
constexpr auto       kI2sPort        = I2S_NUM_0;
constexpr uint32_t   kDefaultRateHz  = 24000;
constexpr size_t     kChunkFrames    = 256;
constexpr size_t     kCmdQueueDepth  = 6;
constexpr size_t     kMaxWavFileSize = 1536U * 1024U;
constexpr uint32_t   kTaskStackBytes = 6144;
constexpr float      kTwoPi          = 6.283185307f;

uint16_t readLe16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

uint32_t readLe32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

int16_t* allocPcmPsram(size_t samples) {
    const size_t bytes = samples * sizeof(int16_t);
    void* p = heap_caps_calloc(1, bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (p == nullptr) p = std::calloc(1, bytes);
    return static_cast<int16_t*>(p);
}

uint8_t* allocBytesPsram(size_t bytes) {
    void* p = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (p == nullptr) p = std::malloc(bytes);
    return static_cast<uint8_t*>(p);
}

void addDampedSweep(int16_t* buf, size_t totalSamples, uint32_t rate,
                    float startSec, float durSec, float f0, float f1,
                    float amp, float harmonic2) {
    const size_t s0  = static_cast<size_t>(startSec * static_cast<float>(rate));
    const size_t len = static_cast<size_t>(durSec * static_cast<float>(rate));
    if (s0 >= totalSamples || len == 0U) return;
    const size_t end = (s0 + len < totalSamples) ? (s0 + len) : totalSamples;

    float phase = 0.0f;
    for (size_t i = s0; i < end; ++i) {
        const float u   = static_cast<float>(i - s0) / static_cast<float>(len);
        const float env = (u < 0.06f ? (u / 0.06f) : 1.0f) * std::exp(-3.4f * u);
        const float f   = f0 + (f1 - f0) * u;
        phase += (kTwoPi * f) / static_cast<float>(rate);
        if (phase >= kTwoPi) phase -= kTwoPi;

        float sig = std::sin(phase) + harmonic2 * std::sin(2.0f * phase);
        const int32_t mixed = static_cast<int32_t>(buf[i]) + static_cast<int32_t>(sig * env * amp);
        if (mixed > 31000) buf[i] = 31000;
        else if (mixed < -31000) buf[i] = -31000;
        else buf[i] = static_cast<int16_t>(mixed);
    }
}

void addSustainedNote(int16_t* buf, size_t totalSamples, uint32_t rate,
                      float startSec, float durSec, float freq,
                      float amp, float vibratoDepth) {
    const size_t s0  = static_cast<size_t>(startSec * static_cast<float>(rate));
    const size_t len = static_cast<size_t>(durSec * static_cast<float>(rate));
    if (s0 >= totalSamples || len == 0U) return;
    const size_t end = (s0 + len < totalSamples) ? (s0 + len) : totalSamples;

    float phase = 0.0f;
    for (size_t i = s0; i < end; ++i) {
        const float t   = static_cast<float>(i - s0) / static_cast<float>(rate);
        const float u   = static_cast<float>(i - s0) / static_cast<float>(len);
        const float atk = (u < 0.08f) ? (u / 0.08f) : 1.0f;
        const float rel = (u > 0.72f) ? ((1.0f - u) / 0.28f) : 1.0f;
        const float env = atk * rel;
        const float vib = (vibratoDepth > 0.0f) ? (1.0f + vibratoDepth * std::sin(kTwoPi * 6.2f * t)) : 1.0f;

        phase += (kTwoPi * freq * vib) / static_cast<float>(rate);
        if (phase >= kTwoPi) phase -= kTwoPi;

        const float sig = 0.72f * std::sin(phase) + 0.22f * std::sin(2.0f * phase) + 0.06f * std::sin(3.0f * phase);
        const int32_t mixed = static_cast<int32_t>(buf[i]) + static_cast<int32_t>(sig * env * amp);
        if (mixed > 31000) buf[i] = 31000;
        else if (mixed < -31000) buf[i] = -31000;
        else buf[i] = static_cast<int16_t>(mixed);
    }
}

}  // namespace

AudioEngine::~AudioEngine() {
    if (taskHandle_ != nullptr) {
        vTaskDelete(taskHandle_);
        taskHandle_ = nullptr;
    }
    drainAndFreeQueue();
    if (cmdQueue_ != nullptr) {
        vQueueDelete(cmdQueue_);
        cmdQueue_ = nullptr;
    }
    if (txChan_ != nullptr) {
        i2s_channel_disable(txChan_);
        i2s_del_channel(txChan_);
        txChan_ = nullptr;
    }
    if (ampCb_ != nullptr && ampEnabled_) {
        ampCb_(false);
        ampEnabled_ = false;
    }
}

bool AudioEngine::begin(StorageManager* storage, AmpGateCallback ampCb) {
    storage_ = storage;
    ampCb_   = ampCb;

    i2s_chan_config_t chanCfg = I2S_CHANNEL_DEFAULT_CONFIG(kI2sPort, I2S_ROLE_MASTER);
    chanCfg.auto_clear = true;
    chanCfg.dma_desc_num = 6;
    chanCfg.dma_frame_num = kChunkFrames;

    if (i2s_new_channel(&chanCfg, &txChan_, nullptr) != ESP_OK) {
        Serial.println("[AUDIO] ERROR: i2s_new_channel failed.");
        return false;
    }

    i2s_std_config_t stdCfg = {
        .clk_cfg  = I2S_STD_CLK_DEFAULT_CONFIG(kDefaultRateHz),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = kPinI2sBclk,
            .ws   = kPinI2sLrc,
            .dout = kPinI2sDout,
            .din  = I2S_GPIO_UNUSED,
            .invert_flags = {
                .mclk_inv = false,
                .bclk_inv = false,
                .ws_inv   = false,
            },
        },
    };

    if (i2s_channel_init_std_mode(txChan_, &stdCfg) != ESP_OK) {
        Serial.println("[AUDIO] ERROR: i2s_channel_init_std_mode failed.");
        i2s_del_channel(txChan_);
        txChan_ = nullptr;
        return false;
    }

    if (i2s_channel_enable(txChan_) != ESP_OK) {
        Serial.println("[AUDIO] ERROR: i2s_channel_enable failed.");
        i2s_del_channel(txChan_);
        txChan_ = nullptr;
        return false;
    }

    currentRate_ = kDefaultRateHz;
    cmdQueue_    = xQueueCreate(kCmdQueueDepth, sizeof(AudioCmd));
    if (cmdQueue_ == nullptr) {
        Serial.println("[AUDIO] ERROR: Failed to create audio command queue.");
        return false;
    }

    const BaseType_t created = xTaskCreatePinnedToCore(
        taskEntry, "AudioEngineTask", kTaskStackBytes, this, 2, &taskHandle_, 0
    );
    if (created != pdPASS) {
        Serial.println("[AUDIO] ERROR: Failed to create Core 0 audio task.");
        return false;
    }

    ready_ = true;
    Serial.println("[AUDIO] I2S ready (DOUT=4 BCLK=5 LRC=6, 24000 Hz, Core 0)");
    return true;
}

void AudioEngine::tick() {
    if (!ready_ || ampCb_ == nullptr) return;
    const bool wantAmp = !muted_;
    if (wantAmp != ampEnabled_) {
        ampCb_(wantAmp);
        ampEnabled_ = wantAmp;
    }
}

void AudioEngine::drainAndFreeQueue() {
    if (cmdQueue_ == nullptr) return;
    AudioCmd queued{};
    while (xQueueReceive(cmdQueue_, &queued, 0) == pdTRUE) {
        if (queued.kind == CmdKind::kPcmMono &&
            queued.takeOwnership &&
            queued.pcmSamples != nullptr) {
            std::free(queued.pcmSamples);
        }
    }
}

void AudioEngine::stop() {
    if (!ready_) return;
    stopFlag_ = true;
    drainAndFreeQueue();
    AudioCmd cmd{};
    cmd.kind = CmdKind::kStop;
    xQueueSend(cmdQueue_, &cmd, 0);
}

bool AudioEngine::isReady() const { return ready_; }
bool AudioEngine::isPlaying() const { return playing_; }

void AudioEngine::setVolume(uint8_t volumePct) {
    volumePct_ = (volumePct > 100U) ? 100U : volumePct;
}

uint8_t AudioEngine::volume() const { return volumePct_; }

void AudioEngine::setVoiceVolume(uint8_t volumePct) {
    voiceVolPct_ = (volumePct > 100U) ? 100U : volumePct;
}

uint8_t AudioEngine::voiceVolume() const { return voiceVolPct_; }

void AudioEngine::setMuted(bool muted) {
    muted_ = muted;
    if (muted_) {
        stop();
        if (ampCb_ != nullptr && ampEnabled_) {
            ampCb_(false);
            ampEnabled_ = false;
        }
    }
}

bool AudioEngine::isMuted() const { return muted_; }

bool AudioEngine::playTone(uint16_t freqHz, uint32_t durationMs) {
    if (!ready_ || muted_ || volumePct_ == 0U) return false;
    AudioCmd cmd{};
    cmd.kind       = CmdKind::kTone;
    cmd.freqHz     = freqHz;
    cmd.durationMs = (durationMs > 2000U) ? 2000U : durationMs;
    return xQueueSend(cmdQueue_, &cmd, 0) == pdTRUE;
}

bool AudioEngine::playTestChime() {
    if (!ready_ || muted_ || volumePct_ == 0U) return false;
    AudioCmd cmd{};
    cmd.kind = CmdKind::kChime;
    return xQueueSend(cmdQueue_, &cmd, 0) == pdTRUE;
}

bool AudioEngine::playSplashFanfare() {
    if (!ready_ || muted_ || volumePct_ == 0U) return false;
    constexpr uint32_t kRate    = 24000;
    constexpr size_t   kSamples = (kRate * 145U) / 100U;
    int16_t* buf = allocPcmPsram(kSamples);
    if (buf == nullptr) return playTestChime();

    static constexpr float kRow1Notes[8] = {293.66f, 329.63f, 349.23f, 392.00f, 440.00f, 493.88f, 523.25f, 587.33f};
    for (size_t i = 0; i < 8U; ++i) {
        addDampedSweep(buf, kSamples, kRate, 0.11f + static_cast<float>(i) * 0.038f,
                       0.026f, kRow1Notes[i] * 1.15f, kRow1Notes[i] * 0.72f, 4200.0f, 0.25f);
    }
    addDampedSweep(buf, kSamples, kRate, 0.43f, 0.14f, 118.0f, 54.0f, 11500.0f, 0.35f);

    static constexpr float kRow2Notes[10] = {329.63f, 369.99f, 392.00f, 440.00f, 493.88f, 523.25f, 587.33f, 659.25f, 698.46f, 783.99f};
    for (size_t i = 0; i < 10U; ++i) {
        addDampedSweep(buf, kSamples, kRate, 0.47f + static_cast<float>(i) * 0.038f,
                       0.026f, kRow2Notes[i] * 1.15f, kRow2Notes[i] * 0.75f, 4600.0f, 0.28f);
    }
    addDampedSweep(buf, kSamples, kRate, 0.87f, 0.17f, 102.0f, 46.0f, 13000.0f, 0.40f);
    addDampedSweep(buf, kSamples, kRate, 0.93f, 0.11f, 145.0f, 74.0f, 7500.0f, 0.30f);

    addSustainedNote(buf, kSamples, kRate, 0.96f, 0.46f, 146.83f, 5200.0f, 0.0f);
    addSustainedNote(buf, kSamples, kRate, 0.98f, 0.44f, 220.00f, 4800.0f, 0.0f);
    addSustainedNote(buf, kSamples, kRate, 1.00f, 0.42f, 369.99f, 5200.0f, 0.0f);
    addSustainedNote(buf, kSamples, kRate, 1.03f, 0.39f, 587.33f, 5600.0f, 0.004f);

    if (!playPcmMono(buf, kSamples, kRate, /*takeOwnership=*/true)) {
        std::free(buf);
        return false;
    }
    return true;
}

bool AudioEngine::playDungeonDitty() {
    if (!ready_ || muted_ || volumePct_ == 0U) return false;
    constexpr uint32_t kRate    = 24000;
    constexpr size_t   kSamples = (kRate * 56U) / 100U;  // 0.56s jaunty cellar ditty
    int16_t* buf = allocPcmPsram(kSamples);
    if (buf == nullptr) return playTone(440, 80);

    // Quick tavern-to-cellar cadence: A3 -> C4 -> E4 -> D4 -> A2 low thud
    addSustainedNote(buf, kSamples, kRate, 0.00f, 0.11f, 220.00f, 5800.0f, 0.0f);
    addSustainedNote(buf, kSamples, kRate, 0.11f, 0.11f, 261.63f, 6200.0f, 0.0f);
    addSustainedNote(buf, kSamples, kRate, 0.22f, 0.11f, 329.63f, 6600.0f, 0.0f);
    addSustainedNote(buf, kSamples, kRate, 0.33f, 0.12f, 293.66f, 6400.0f, 0.0f);
    addDampedSweep(buf, kSamples, kRate, 0.42f, 0.13f, 110.00f, 55.00f, 8800.0f, 0.25f);

    if (!playPcmMono(buf, kSamples, kRate, /*takeOwnership=*/true)) {
        std::free(buf);
        return false;
    }
    return true;
}

bool AudioEngine::playWoodKnock() {
    if (!ready_ || muted_ || volumePct_ == 0U) return false;
    constexpr uint32_t kRate    = 24000;
    constexpr size_t   kSamples = (kRate * 45U) / 1000U;
    int16_t* buf = allocPcmPsram(kSamples);
    if (buf == nullptr) return playTone(190, 25);

    addDampedSweep(buf, kSamples, kRate, 0.000f, 0.032f, 195.0f, 132.0f, 5400.0f, 0.22f);
    addDampedSweep(buf, kSamples, kRate, 0.012f, 0.024f, 310.0f, 240.0f, 2400.0f, 0.10f);

    if (!playPcmMono(buf, kSamples, kRate, /*takeOwnership=*/true)) {
        std::free(buf);
        return false;
    }
    return true;
}

bool AudioEngine::playTromboneFail() {
    if (!ready_ || muted_ || volumePct_ == 0U) return false;
    constexpr uint32_t kRate    = 24000;
    constexpr size_t   kSamples = (kRate * 115U) / 100U;
    int16_t* buf = allocPcmPsram(kSamples);
    if (buf == nullptr) return playTone(196, 220);

    addSustainedNote(buf, kSamples, kRate, 0.02f, 0.20f, 233.08f, 9500.0f, 0.0f);
    addSustainedNote(buf, kSamples, kRate, 0.24f, 0.20f, 220.00f, 9500.0f, 0.0f);
    addSustainedNote(buf, kSamples, kRate, 0.46f, 0.20f, 207.65f, 9500.0f, 0.0f);
    addSustainedNote(buf, kSamples, kRate, 0.68f, 0.44f, 196.00f, 10200.0f, 0.018f);

    if (!playPcmMono(buf, kSamples, kRate, /*takeOwnership=*/true)) {
        std::free(buf);
        return false;
    }
    return true;
}

bool AudioEngine::playWav(const char* path) {
    if (!ready_ || muted_ || volumePct_ == 0U || path == nullptr || path[0] == '\0') return false;
    AudioCmd cmd{};
    cmd.kind = CmdKind::kWav;
    std::snprintf(cmd.path, sizeof(cmd.path), "%s", path);
    return xQueueSend(cmdQueue_, &cmd, 0) == pdTRUE;
}

bool AudioEngine::playPcmMono(int16_t* samples, size_t sampleCount, uint32_t sampleRate, bool takeOwnership) {
    if (!ready_ || samples == nullptr || sampleCount == 0U) return false;
    if (muted_ || voiceVolPct_ == 0U) return false;
    AudioCmd cmd{};
    cmd.kind          = CmdKind::kPcmMono;
    cmd.pcmSamples    = samples;
    cmd.pcmCount      = sampleCount;
    cmd.sampleRate    = (sampleRate >= 8000U && sampleRate <= 48000U) ? sampleRate : kDefaultRateHz;
    cmd.takeOwnership = takeOwnership;
    return xQueueSend(cmdQueue_, &cmd, 0) == pdTRUE;
}

void AudioEngine::taskEntry(void* arg) {
    auto* self = static_cast<AudioEngine*>(arg);
    if (self != nullptr) self->runTaskLoop();
    vTaskDelete(nullptr);
}

void AudioEngine::runTaskLoop() {
    AudioCmd cmd{};
    while (true) {
        if (xQueueReceive(cmdQueue_, &cmd, portMAX_DELAY) != pdTRUE) continue;

        if (cmd.kind == CmdKind::kStop) {
            playing_ = false;
            flushSilence(40);
            continue;
        }
        const uint8_t activeGain = (cmd.kind == CmdKind::kPcmMono) ? voiceVolPct_ : volumePct_;
        if (muted_ || activeGain == 0U) {
            if (cmd.kind == CmdKind::kPcmMono && cmd.takeOwnership && cmd.pcmSamples != nullptr) {
                std::free(cmd.pcmSamples);
            }
            continue;
        }

        stopFlag_ = false;
        playing_  = true;

        switch (cmd.kind) {
            case CmdKind::kTone:
                renderTone(cmd.freqHz, cmd.durationMs);
                break;
            case CmdKind::kChime:
                renderChime();
                break;
            case CmdKind::kWav:
                renderWavFile(cmd.path);
                break;
            case CmdKind::kPcmMono:
                renderPcmBuffer(cmd.pcmSamples, cmd.pcmCount, cmd.sampleRate, cmd.takeOwnership);
                break;
            case CmdKind::kStop:
            default:
                break;
        }

        flushSilence(70);
        playing_ = false;
    }
}

void AudioEngine::updateSampleRate(uint32_t rateHz) {
    if (txChan_ == nullptr || rateHz == 0U || rateHz == currentRate_) return;
    i2s_std_clk_config_t clkCfg = I2S_STD_CLK_DEFAULT_CONFIG(rateHz);
    i2s_channel_disable(txChan_);
    if (i2s_channel_reconfig_std_clock(txChan_, &clkCfg) == ESP_OK) {
        currentRate_ = rateHz;
    }
    i2s_channel_enable(txChan_);
}

void AudioEngine::writeScaledStereo(const int16_t* monoSamples, size_t count, uint8_t gainPct) {
    if (txChan_ == nullptr || monoSamples == nullptr || count == 0U) return;

    int16_t stereoBuf[kChunkFrames * 2];
    const int32_t gain = static_cast<int32_t>(muted_ ? 0U : gainPct);

    size_t offset = 0;
    while (offset < count && !stopFlag_) {
        const size_t batch = (count - offset > kChunkFrames) ? kChunkFrames : (count - offset);
        for (size_t i = 0; i < batch; ++i) {
            const int32_t scaled = (static_cast<int32_t>(monoSamples[offset + i]) * gain) / 100;
            const int16_t sample = static_cast<int16_t>(scaled);
            stereoBuf[i * 2]     = sample;
            stereoBuf[i * 2 + 1] = sample;
        }
        size_t bytesWritten = 0;
        i2s_channel_write(txChan_, stereoBuf, batch * 2U * sizeof(int16_t), &bytesWritten, pdMS_TO_TICKS(200));
        offset += batch;
    }
}

void AudioEngine::flushSilence(uint32_t durationMs) {
    if (txChan_ == nullptr) return;
    int16_t zeros[kChunkFrames * 2] = {0};
    const size_t minFrames = (currentRate_ * durationMs) / 1000U;
    const size_t dmaFrames = kChunkFrames * 6U;
    const size_t totalFrames = (minFrames > dmaFrames) ? minFrames : dmaFrames;
    size_t sent = 0;
    while (sent < totalFrames) {
        const size_t batch = (totalFrames - sent > kChunkFrames) ? kChunkFrames : (totalFrames - sent);
        size_t bytesWritten = 0;
        i2s_channel_write(txChan_, zeros, batch * 2U * sizeof(int16_t), &bytesWritten, pdMS_TO_TICKS(100));
        sent += batch;
    }
}

void AudioEngine::renderTone(uint16_t freqHz, uint32_t durationMs) {
    updateSampleRate(kDefaultRateHz);
    const size_t totalFrames = (kDefaultRateHz * durationMs) / 1000U;
    if (totalFrames == 0U) return;

    int16_t chunk[kChunkFrames];
    const float phaseStep = (kTwoPi * static_cast<float>(freqHz)) / static_cast<float>(kDefaultRateHz);
    float phase = 0.0f;
    size_t produced = 0;

    while (produced < totalFrames && !stopFlag_) {
        const size_t batch = (totalFrames - produced > kChunkFrames) ? kChunkFrames : (totalFrames - produced);
        for (size_t i = 0; i < batch; ++i) {
            const size_t idx = produced + i;
            float env = 1.0f;
            if (idx < 120U) env = static_cast<float>(idx) / 120.0f;
            else if (totalFrames - idx < 180U) env = static_cast<float>(totalFrames - idx) / 180.0f;

            chunk[i] = static_cast<int16_t>(std::sin(phase) * env * 11000.0f);
            phase += phaseStep;
            if (phase >= kTwoPi) phase -= kTwoPi;
        }
        writeScaledStereo(chunk, batch, volumePct_);
        produced += batch;
    }
}

void AudioEngine::renderChime() {
    renderTone(523, 75);
    if (!stopFlag_) renderTone(659, 75);
    if (!stopFlag_) renderTone(784, 120);
}

void AudioEngine::renderWavFile(const char* path) {
    if (storage_ == nullptr || !storage_->isMounted() || path == nullptr || path[0] != '/') return;
    SemaphoreHandle_t fsMutex = storage_->getBusMutex();
    if (fsMutex == nullptr || xSemaphoreTake(fsMutex, pdMS_TO_TICKS(2000)) != pdTRUE) return;

    File f = LittleFS.open(path, FILE_READ);
    if (!f || f.isDirectory()) {
        if (f) f.close();
        xSemaphoreGive(fsMutex);
        Serial.printf("[AUDIO] WAV not found: %s\n", path);
        return;
    }

    const size_t fileSize = f.size();
    if (fileSize <= 44U || fileSize > kMaxWavFileSize) {
        f.close();
        xSemaphoreGive(fsMutex);
        Serial.printf("[AUDIO] Invalid WAV size (%u B): %s\n", static_cast<unsigned>(fileSize), path);
        return;
    }

    uint8_t* wavBuf = allocBytesPsram(fileSize);
    if (wavBuf == nullptr) {
        f.close();
        xSemaphoreGive(fsMutex);
        Serial.println("[AUDIO] ERROR: PSRAM alloc failed for WAV buffer.");
        return;
    }

    const size_t bytesRead = f.read(wavBuf, fileSize);
    f.close();
    xSemaphoreGive(fsMutex);

    if (bytesRead != fileSize ||
        std::memcmp(wavBuf, "RIFF", 4) != 0 ||
        std::memcmp(wavBuf + 8, "WAVE", 4) != 0) {
        std::free(wavBuf);
        return;
    }

    uint16_t channels      = 1;
    uint32_t sampleRate    = kDefaultRateHz;
    uint16_t bitsPerSample = 16;
    uint32_t dataBytes     = 0;
    size_t   dataOffset    = 0;

    size_t pos = 12U;
    while (pos + 8U <= fileSize) {
        const uint8_t* chunkHdr  = wavBuf + pos;
        const uint32_t chunkSize = readLe32(chunkHdr + 4);
        pos += 8U;
        if (pos + chunkSize > fileSize) break;

        if (std::memcmp(chunkHdr, "fmt ", 4) == 0 && chunkSize >= 16U) {
            channels      = readLe16(wavBuf + pos + 2);
            sampleRate    = readLe32(wavBuf + pos + 4);
            bitsPerSample = readLe16(wavBuf + pos + 14);
        } else if (std::memcmp(chunkHdr, "data", 4) == 0) {
            dataBytes  = chunkSize;
            dataOffset = pos;
            break;
        }
        pos += chunkSize;
    }

    if (dataBytes == 0U || dataOffset == 0U || bitsPerSample != 16U || (channels != 1U && channels != 2U)) {
        std::free(wavBuf);
        return;
    }

    updateSampleRate(sampleRate);

    const auto* pcmPtr        = reinterpret_cast<const int16_t*>(wavBuf + dataOffset);
    const size_t totalFrames  = dataBytes / (channels * sizeof(int16_t));
    int16_t monoBuf[kChunkFrames];

    size_t frameIdx = 0;
    while (frameIdx < totalFrames && !stopFlag_) {
        const size_t batch = (totalFrames - frameIdx > kChunkFrames) ? kChunkFrames : (totalFrames - frameIdx);
        if (channels == 1U) {
            writeScaledStereo(pcmPtr + frameIdx, batch, volumePct_);
        } else {
            for (size_t i = 0; i < batch; ++i) {
                const size_t sIdx = (frameIdx + i) * 2U;
                monoBuf[i] = static_cast<int16_t>((static_cast<int32_t>(pcmPtr[sIdx]) + pcmPtr[sIdx + 1U]) / 2);
            }
            writeScaledStereo(monoBuf, batch, volumePct_);
        }
        frameIdx += batch;
    }

    std::free(wavBuf);
}

void AudioEngine::renderPcmBuffer(int16_t* samples, size_t count, uint32_t sampleRate, bool takeOwnership) {
    if (samples == nullptr || count == 0U) return;
    updateSampleRate(sampleRate);

    const size_t fadeSamples = (sampleRate * 10U) / 1000U;
    if (fadeSamples > 0U && count > fadeSamples * 2U) {
        for (size_t i = 0; i < fadeSamples; ++i) {
            const int32_t sIn = static_cast<int32_t>(i);
            samples[i] = static_cast<int16_t>((static_cast<int32_t>(samples[i]) * sIn) / static_cast<int32_t>(fadeSamples));

            const size_t tailIdx = count - 1U - i;
            samples[tailIdx] = static_cast<int16_t>((static_cast<int32_t>(samples[tailIdx]) * sIn) / static_cast<int32_t>(fadeSamples));
        }
    }

    writeScaledStereo(samples, count, voiceVolPct_);
    if (takeOwnership) {
        std::free(samples);
    }
}

}  // namespace sunkpint