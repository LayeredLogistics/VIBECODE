#include "AiDirector.h"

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

constexpr const char* kDirectorCacheDir  = "/game_data";
constexpr const char* kDirectorCachePath = "/game_data/daily_director.json";
constexpr size_t      kReqBufBytes       = 2048;
constexpr size_t      kRespBufBytes      = 12288;
constexpr size_t      kCacheBufBytes     = 2048;
constexpr uint32_t    kAiHttpTimeoutMs   = 15000;
constexpr uint32_t    kWorkerStackBytes  = 8192;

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

// Writes HTTPClient::writeToStream() output (including de-chunked bodies) directly into PSRAM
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

}  // namespace

AiDirector::AiDirector()
    : storage_(nullptr),
      onReady_(nullptr),
      userData_(nullptr) {}

AiDirector::~AiDirector() = default;

bool AiDirector::begin(StorageManager* storage, AiReadyCallback onReady, void* userData) {
    storage_  = storage;
    onReady_  = onReady;
    userData_ = userData;

    if (loadCachedPack()) {
        state_ = AiState::kReady;
        std::snprintf(lastStatus_, sizeof(lastStatus_), "Loaded cached daily pack.");
        return true;
    }

    state_ = AiState::kIdle;
    std::snprintf(lastStatus_, sizeof(lastStatus_), "Ready (using default cellar pack).");
    return true;
}

void AiDirector::setApiKey(const char* apiKey) {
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

void AiDirector::setModel(const char* modelName) {
    if (modelName == nullptr || modelName[0] == '\0') return;
    std::snprintf(model_, sizeof(model_), "%s", modelName);
}

void AiDirector::setQuotaGate(AiQuotaGateCallback gate, void* userData) {
    quotaGate_     = gate;
    quotaUserData_ = userData;
}

bool AiDirector::hasApiKey() const {
    return apiKey_[0] != '\0';
}

bool AiDirector::requestDailyPack(uint8_t floorNum, const char* partyContext) {
    if (state_ == AiState::kBusy) {
        std::snprintf(lastStatus_, sizeof(lastStatus_), "AI request already in progress.");
        return false;
    }
    if (!hasApiKey()) {
        state_ = AiState::kError;
        std::snprintf(lastStatus_, sizeof(lastStatus_), "Gemini API key not set (use AIKEY).");
        return false;
    }
    if (WiFi.status() != WL_CONNECTED) {
        state_ = AiState::kError;
        std::snprintf(lastStatus_, sizeof(lastStatus_), "Wi-Fi not connected.");
        return false;
    }
    if (quotaGate_ != nullptr && !quotaGate_(quotaUserData_)) {
        state_ = pack_.valid ? AiState::kReady : AiState::kError;
        std::snprintf(lastStatus_, sizeof(lastStatus_), "Daily AI cap reached; using cached pack.");
        return false;
    }

    reqFloorNum_ = (floorNum >= 1U) ? floorNum : 1U;
    std::snprintf(reqContext_, sizeof(reqContext_), "%s",
                  (partyContext != nullptr && partyContext[0] != '\0') ? partyContext : "rowdy tavern regulars");
    resultReady_ = false;
    resultOk_    = false;
    state_       = AiState::kBusy;
    std::snprintf(lastStatus_, sizeof(lastStatus_), "Summoning Gemini AI Director...");

    const BaseType_t created = xTaskCreatePinnedToCore(
        workerTaskEntry,
        "AiDirectorTask",
        kWorkerStackBytes,
        this,
        1,
        nullptr,
        0  // Core 0: keeps LVGL / I2C / RGB565 on Core 1 smooth
    );
    if (created != pdPASS) {
        state_ = AiState::kError;
        std::snprintf(lastStatus_, sizeof(lastStatus_), "Failed to spawn AI worker task.");
        return false;
    }
    return true;
}

void AiDirector::tick(bool safeForFlash) {
    if (resultReady_) {
        resultReady_ = false;
        const bool ok = resultOk_;
        if (ok) {
            pack_       = pendingPack_;
            cacheDirty_ = true;
            state_      = AiState::kReady;
        } else {
            state_ = AiState::kError;
        }
        if (onReady_ != nullptr) {
            onReady_(pack_, ok, lastStatus_, userData_);
        }
    }

    if (cacheDirty_ && safeForFlash && storage_ != nullptr) {
        cacheDirty_ = false;
        saveCachedPack(pack_);
    }
}

AiState AiDirector::state() const { return state_; }
const DailyDirectorPack& AiDirector::currentPack() const { return pack_; }
const char* AiDirector::lastStatus() const { return lastStatus_; }

const char* AiDirector::stateName(AiState state) {
    switch (state) {
        case AiState::kBusy:  return "BUSY";
        case AiState::kReady: return "READY";
        case AiState::kError: return "ERROR";
        case AiState::kIdle:
        default:              return "IDLE";
    }
}

void AiDirector::workerTaskEntry(void* arg) {
    auto* self = static_cast<AiDirector*>(arg);
    if (self != nullptr) {
        self->runWorkerRequest();
    }
    vTaskDelete(nullptr);
}

void AiDirector::runWorkerRequest() {
    char* reqBody  = static_cast<char*>(allocPsram(kReqBufBytes));
    char* respBody = static_cast<char*>(allocPsram(kRespBufBytes));
    if (reqBody == nullptr || respBody == nullptr) {
        if (reqBody != nullptr) std::free(reqBody);
        if (respBody != nullptr) std::free(respBody);
        std::snprintf(lastStatus_, sizeof(lastStatus_), "PSRAM alloc failed for AI request.");
        resultOk_    = false;
        resultReady_ = true;
        return;
    }

    {
        PsramJsonAllocator alloc;
        JsonDocument reqDoc(&alloc);

        char prompt[512];
        std::snprintf(
            prompt, sizeof(prompt),
            "You are the chaotic adult-humor AI Director for 'Dungeons & Dumbasses: The Sunken Pint'. "
            "Generate a daily cellar delve pack for Floor %u (party: %s). "
            "Return ONLY a JSON object with exact keys: "
            "floor_theme (<=28 chars), floor_intro (<=88 chars), boss_name (<=28 chars), "
            "boss_taunt (<=72 chars), boss_hp (int 22-45), boss_atk (int 4-8), "
            "bounty_title (<=28 chars), bounty_desc (<=72 chars), bounty_reward (int 35-85), "
            "tavern_rumor (<=88 chars). Keep it punchy, funny, and dark-fantasy pub themed.",
            static_cast<unsigned>(reqFloorNum_), reqContext_
        );

        JsonArray contents = reqDoc["contents"].to<JsonArray>();
        JsonObject msg     = contents.add<JsonObject>();
        JsonArray parts    = msg["parts"].to<JsonArray>();
        parts.add<JsonObject>()["text"] = prompt;

        JsonObject genCfg = reqDoc["generationConfig"].to<JsonObject>();
        genCfg["responseMimeType"] = "application/json";
        genCfg["temperature"]      = 0.9;
        genCfg["maxOutputTokens"]  = 512;

        serializeJson(reqDoc, reqBody, kReqBufBytes);
    }

    char url[220];
    std::snprintf(url, sizeof(url),
                  "https://generativelanguage.googleapis.com/v1beta/models/%s:generateContent?key=%s",
                  model_, apiKey_);

    WiFiClientSecure tlsClient;
    tlsClient.setInsecure();

    HTTPClient http;
    http.setTimeout(kAiHttpTimeoutMs);
    if (!http.begin(tlsClient, url)) {
        std::free(reqBody);
        std::free(respBody);
        std::snprintf(lastStatus_, sizeof(lastStatus_), "HTTPS client begin() failed.");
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
        Serial.printf("[AI] Gemini HTTP POST failed (code=%d)\n", httpCode);
        if (sink.length() > 0U) {
            Serial.printf("[AI] Error body: %.400s\n", respBody);
        }
        std::free(respBody);
        std::snprintf(lastStatus_, sizeof(lastStatus_), "Gemini HTTP error %d.", httpCode);
        resultOk_    = false;
        resultReady_ = true;
        return;
    }

    DailyDirectorPack parsed{};
    const bool ok = parseGeminiResponse(respBody, sink.length(), parsed);
    if (!ok) {
        Serial.printf("[AI] JSON parse failed. Raw: %.300s\n", respBody);
    }
    std::free(respBody);

    if (ok) {
        parsed.generatedAtSec = millis() / 1000UL;
        pendingPack_          = parsed;
        std::snprintf(lastStatus_, sizeof(lastStatus_), "Generated: %s", parsed.floorTheme);
        Serial.printf("[AI] Daily pack ready: Theme='%s' Boss='%s' (%u HP)\n",
                      parsed.floorTheme, parsed.bossName, static_cast<unsigned>(parsed.bossHp));
    } else {
        std::snprintf(lastStatus_, sizeof(lastStatus_), "Failed to parse Gemini JSON.");
    }

    resultOk_    = ok;
    resultReady_ = true;
}

bool AiDirector::parseGeminiResponse(const char* rawJson, size_t rawLen, DailyDirectorPack& outPack) {
    if (rawJson == nullptr || rawLen == 0U) return false;

    PsramJsonAllocator alloc;
    JsonDocument outer(&alloc);
    if (deserializeJson(outer, rawJson, rawLen)) return false;

    const char* innerText = outer["candidates"][0]["content"]["parts"][0]["text"] | "";
    if (innerText[0] == '\0') return false;

    JsonDocument inner(&alloc);
    if (deserializeJson(inner, innerText)) return false;

    outPack = DailyDirectorPack{};
    outPack.valid = true;
    std::snprintf(outPack.floorTheme, sizeof(outPack.floorTheme), "%s", inner["floor_theme"] | outPack.floorTheme);
    std::snprintf(outPack.floorIntro, sizeof(outPack.floorIntro), "%s", inner["floor_intro"] | outPack.floorIntro);
    std::snprintf(outPack.bossName, sizeof(outPack.bossName), "%s", inner["boss_name"] | outPack.bossName);
    std::snprintf(outPack.bossTaunt, sizeof(outPack.bossTaunt), "%s", inner["boss_taunt"] | outPack.bossTaunt);

    const uint16_t hp  = inner["boss_hp"] | 28;
    const uint8_t  atk = inner["boss_atk"] | 5;
    outPack.bossHp     = (hp < 18U) ? 18U : ((hp > 60U) ? 60U : hp);
    outPack.bossAtk    = (atk < 3U) ? 3U : ((atk > 10U) ? 10U : atk);

    std::snprintf(outPack.bountyTitle, sizeof(outPack.bountyTitle), "%s", inner["bounty_title"] | outPack.bountyTitle);
    std::snprintf(outPack.bountyDesc, sizeof(outPack.bountyDesc), "%s", inner["bounty_desc"] | outPack.bountyDesc);
    const uint16_t rew    = inner["bounty_reward"] | 45;
    outPack.bountyRewardG = (rew < 20U) ? 20U : ((rew > 120U) ? 120U : rew);

    std::snprintf(outPack.tavernRumor, sizeof(outPack.tavernRumor), "%s", inner["tavern_rumor"] | outPack.tavernRumor);
    return true;
}

bool AiDirector::loadCachedPack() {
    if (storage_ == nullptr || !storage_->exists(kDirectorCachePath)) return false;

    char* buf = static_cast<char*>(allocPsram(kCacheBufBytes));
    if (buf == nullptr) return false;

    const size_t len = storage_->readTextFile(kDirectorCachePath, buf, kCacheBufBytes);
    if (len == 0U) {
        std::free(buf);
        return false;
    }

    PsramJsonAllocator alloc;
    JsonDocument doc(&alloc);
    const DeserializationError err = deserializeJson(doc, buf, len);
    std::free(buf);
    if (err) return false;

    pack_ = DailyDirectorPack{};
    pack_.valid          = true;
    pack_.generatedAtSec = doc["ts"] | 0UL;
    std::snprintf(pack_.floorTheme, sizeof(pack_.floorTheme), "%s", doc["floor_theme"] | pack_.floorTheme);
    std::snprintf(pack_.floorIntro, sizeof(pack_.floorIntro), "%s", doc["floor_intro"] | pack_.floorIntro);
    std::snprintf(pack_.bossName, sizeof(pack_.bossName), "%s", doc["boss_name"] | pack_.bossName);
    std::snprintf(pack_.bossTaunt, sizeof(pack_.bossTaunt), "%s", doc["boss_taunt"] | pack_.bossTaunt);
    pack_.bossHp        = doc["boss_hp"] | 28;
    pack_.bossAtk       = doc["boss_atk"] | 5;
    std::snprintf(pack_.bountyTitle, sizeof(pack_.bountyTitle), "%s", doc["bounty_title"] | pack_.bountyTitle);
    std::snprintf(pack_.bountyDesc, sizeof(pack_.bountyDesc), "%s", doc["bounty_desc"] | pack_.bountyDesc);
    pack_.bountyRewardG = doc["bounty_reward"] | 45;
    std::snprintf(pack_.tavernRumor, sizeof(pack_.tavernRumor), "%s", doc["tavern_rumor"] | pack_.tavernRumor);

    Serial.printf("[AI] Loaded cached daily_director.json: '%s'\n", pack_.floorTheme);
    return true;
}

bool AiDirector::saveCachedPack(const DailyDirectorPack& pack) {
    if (storage_ == nullptr) return false;
    storage_->ensureDir(kDirectorCacheDir);

    PsramJsonAllocator alloc;
    JsonDocument doc(&alloc);
    doc["ts"]            = pack.generatedAtSec;
    doc["floor_theme"]   = pack.floorTheme;
    doc["floor_intro"]   = pack.floorIntro;
    doc["boss_name"]     = pack.bossName;
    doc["boss_taunt"]    = pack.bossTaunt;
    doc["boss_hp"]       = pack.bossHp;
    doc["boss_atk"]      = pack.bossAtk;
    doc["bounty_title"]  = pack.bountyTitle;
    doc["bounty_desc"]   = pack.bountyDesc;
    doc["bounty_reward"] = pack.bountyRewardG;
    doc["tavern_rumor"]  = pack.tavernRumor;

    char* buf = static_cast<char*>(allocPsram(kCacheBufBytes));
    if (buf == nullptr) return false;

    const size_t written = serializeJson(doc, buf, kCacheBufBytes);
    bool ok = false;
    if (written > 0U && written < kCacheBufBytes) {
        ok = storage_->writeTextFileAtomic(kDirectorCachePath, buf, written);
    }
    std::free(buf);
    if (ok) {
        Serial.printf("[AI] Cached daily_director.json (%u bytes)\n", static_cast<unsigned>(written));
    }
    return ok;
}

}  // namespace sunkpint