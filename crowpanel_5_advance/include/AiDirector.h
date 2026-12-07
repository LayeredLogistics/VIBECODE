#pragma once

#include <cstddef>
#include <cstdint>

namespace sunkpint {

class StorageManager;

constexpr size_t kAiApiKeyMaxLen = 96;
constexpr size_t kAiModelMaxLen  = 40;

enum class AiState : uint8_t {
    kIdle     = 0,
    kBusy     = 1,
    kReady    = 2,
    kError    = 3
};

struct DailyDirectorPack {
    bool     valid            = false;
    uint32_t generatedAtSec   = 0;
    char     floorTheme[32]   = "The Stale Keg Vault";
    char     floorIntro[96]   = "Warm, flat ale drips from the rafters tonight.";
    char     bossName[32]     = "Sir Sloshalot";
    char     bossTaunt[80]    = "Last call, you lightweight!";
    uint16_t bossHp           = 28;
    uint8_t  bossAtk          = 5;
    char     bountyTitle[32]  = "Tap the Keg Fiend";
    char     bountyDesc[80]   = "Clear 2 cellar rooms before the foam settles.";
    uint16_t bountyRewardG    = 45;
    char     tavernRumor[96]  = "Barkeep swears the cellar rats learned to pour IPAs.";
};

using AiReadyCallback     = void (*)(const DailyDirectorPack& pack, bool ok, const char* statusMsg, void* userData);
using AiQuotaGateCallback = bool (*)(void* userData);

class AiDirector {
public:
    AiDirector();
    ~AiDirector();

    AiDirector(const AiDirector&) = delete;
    AiDirector& operator=(const AiDirector&) = delete;

    // Loads any cached /game_data/daily_director.json from LittleFS into RAM.
    bool begin(StorageManager* storage, AiReadyCallback onReady = nullptr, void* userData = nullptr);

    void setApiKey(const char* apiKey);
    void setModel(const char* modelName);
    void setQuotaGate(AiQuotaGateCallback gate, void* userData = nullptr);
    bool hasApiKey() const;

    // Launches a non-blocking Core 0 FreeRTOS task to query Gemini for a fresh DailyDirectorPack.
    bool requestDailyPack(uint8_t floorNum, const char* partyContext = nullptr);

    // Core 1 service hook: flushes completed pack to LittleFS (when safeForFlash) and invokes callback.
    void tick(bool safeForFlash);

    AiState state() const;
    const DailyDirectorPack& currentPack() const;
    const char* lastStatus() const;
    static const char* stateName(AiState state);

private:
    static void workerTaskEntry(void* arg);
    void runWorkerRequest();
    bool parseGeminiResponse(const char* rawJson, size_t rawLen, DailyDirectorPack& outPack);
    bool loadCachedPack();
    bool saveCachedPack(const DailyDirectorPack& pack);

    StorageManager*     storage_;
    AiReadyCallback     onReady_;
    void*               userData_;
    AiQuotaGateCallback quotaGate_     = nullptr;
    void*               quotaUserData_ = nullptr;

    char apiKey_[kAiApiKeyMaxLen] = "";
    char model_[kAiModelMaxLen]   = "gemini-3.5-flash-lite";

    volatile AiState state_       = AiState::kIdle;
    volatile bool    resultReady_ = false;
    volatile bool    resultOk_    = false;
    bool             cacheDirty_  = false;

    uint8_t reqFloorNum_          = 1;
    char    reqContext_[96]       = "";
    char    lastStatus_[96]       = "Idle";

    DailyDirectorPack pack_{};
    DailyDirectorPack pendingPack_{};
};

}  // namespace sunkpint