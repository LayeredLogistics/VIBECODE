#include <Arduino.h>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <esp_mac.h>

#include "AiDirector.h"
#include "AppConfig.h"
#include "AudioEngine.h"
#include "CombatEngine.h"
#include "CoopEngine.h"
#include "DisplayDriver.h"
#include "ExplorationEngine.h"
#include "GameData.h"
#include "GearVault.h"
#include "IsoRenderer.h"
#include "MasterEngine.h"
#include "NetBridge.h"
#include "OtaUpdater.h"
#include "Protocol.h"
#include "RtcClock.h"
#include "SaveManager.h"
#include "StorageManager.h"
#include "TavernHub.h"
#include "TitleSplash.h"
#include "UiShell.h"
#include "UiTheme.h"
#include "VoiceEngine.h"
#include "WalkOfShame.h"

namespace {

constexpr uint32_t kHeartbeatIntervalMs   = 2000;
constexpr uint32_t kClockIntervalMs       = 1000;
constexpr uint32_t kConfigSaveDebounceMs  = 2500;
constexpr uint32_t kHeroSaveDebounceMs    = 3000;
constexpr uint32_t kWorldSaveDebounceMs   = 4000;
constexpr uint32_t kWalkStepIntervalMs    = 160;
constexpr uint32_t kLowHpPulseIntervalMs = 4500;
constexpr uint32_t kMsPerDay              = 86400000UL;
constexpr uint8_t  kBaseMaxTorchFuel      = 8;
constexpr uint8_t  kGreedVaultLossPct     = 25;
constexpr uint32_t kFenceBagCostG         = 25;
constexpr uint32_t kStrayCatCostG         = 5;
constexpr size_t   kSerialCmdBufSize      = 160;

uint32_t g_nodeId              = 0;
uint16_t g_seqNum              = 0;
uint32_t g_tapCount            = 0;
uint32_t g_lastHeartbeatMs     = 0;
uint32_t g_lastClockMs         = 0;
uint32_t g_lastWalkStepMs      = 0;
uint32_t g_lastLowHpPulseMs    = 0;
uint8_t  g_activeClassIdx      = 0;
uint8_t  g_currentAp           = 6;
uint8_t  g_torchFuel           = 6;
uint8_t  g_torchRadius         = 2;
uint8_t  g_floorNum            = 1;
uint8_t  g_roomNum             = 1;
uint16_t g_heroWakeHp          = 0;
uint32_t g_rngCounter          = 1;
int8_t   g_armedCardSlot       = -1;
int8_t   g_activeTavernModal   = -1;
uint8_t  g_bagCursor           = 0;
uint8_t  g_equipCursor         = 0;
bool     g_roomClearedRewarded = false;
bool     g_heroSaveExists      = false;
bool     g_configSavePending   = false;
uint32_t g_configSaveRequestMs = 0;
bool     g_heroSavePending     = false;
uint32_t g_heroSaveRequestMs   = 0;
bool     g_worldSavePending    = false;
uint32_t g_worldSaveRequestMs  = 0;
bool     g_dailySeedPublished  = false;
bool     g_partyDelveMode      = false;
bool     g_floorCatAdopted     = false;

uint16_t g_trophies             = 0;
uint32_t g_reDiveDayStamp       = 0;
bool     g_reDiveUsedToday      = false;
bool     g_inContinuedDive      = false;
uint8_t  g_reDiveDepth          = 0;
bool     g_trophyEarnedThisDive = false;

const sunkpint::CardDef* g_runDeck[sunkpint::kMaxRunDeckSize]{};
uint8_t                  g_runDeckCount    = 0;
const sunkpint::CardDef* g_drawPile[sunkpint::kMaxRunDeckSize]{};
uint8_t                  g_drawCount       = 0;
const sunkpint::CardDef* g_discardPile[sunkpint::kMaxRunDeckSize]{};
uint8_t                  g_discardCount    = 0;
const sunkpint::CardDef* g_draftChoices[3] = {nullptr, nullptr, nullptr};

MeshProto::DailySeedPayload g_dailySeed{
    0UL, 0x5A17BEEFUL, sunkpint::kMinDailyFloors, sunkpint::kRoomsPerFloor, 2U,
    sunkpint::kDefaultRolloverHour, sunkpint::kDefaultRolloverMinute, 0U
};

sunkpint::StorageManager  g_storage;
sunkpint::AppConfig       g_config;
sunkpint::RtcClock        g_rtc;
sunkpint::AudioEngine     g_audio;
sunkpint::GameData        g_gameData;
sunkpint::GearVault       g_vault;
sunkpint::NetBridge       g_net;
sunkpint::MasterEngine    g_master;
sunkpint::CoopEngine      g_coop;
sunkpint::AiDirector      g_ai;
sunkpint::VoiceEngine     g_voice;
sunkpint::TitleSplash     g_splash;
sunkpint::UiShell         g_ui;
sunkpint::IsoRenderer     g_iso;
sunkpint::IsoRoomState    g_room{};
sunkpint::IsoStepPath     g_walkPath{};
sunkpint::CombatHeroState g_combatState{};
sunkpint::WalkOfShame     g_shame;
sunkpint::TavernHub       g_tavern;
sunkpint::DiagTelemetry   g_diag{};

const sunkpint::EncounterDef* g_activeEncounter = nullptr;
uint8_t g_encChoiceOrder[sunkpint::kEncounterChoiceCount] = {0, 1, 2};
const sunkpint::CardDef* g_activeHand[sunkpint::kStarterDeckSize] = {nullptr, nullptr, nullptr, nullptr};

bool g_displayReady = false, g_fsMounted = false, g_cfgLoaded = false;
bool g_dataLoaded = false, g_rtcReady = false, g_audioReady = false;
bool g_isoReady = false, g_netReady = false;

char   g_serialCmdBuf[kSerialCmdBufSize] = {0};
size_t g_serialCmdLen                    = 0;

void refreshTopBar();
void refreshTavernDockUi();
void refreshDungeonHud();
void refreshIsoHighlights();
void refreshDiagnosticsPanel();
void refreshMasterWarRoomUi();
void refreshSplashFooterStatus();
void rebuildDungeonHand();
void scheduleConfigSave();
void scheduleHeroSave();
void scheduleWorldSave();
void triggerHeroKnockout();
void triggerDreamWakeUpReset();
void applyShellModeHooks(sunkpint::ShellMode mode);
void breachToNextRoom(bool allowEncounter);
void applyIncomingMischief(const MeshProto::MischiefCastPayload& cast);

void disarmCardSelection(bool clearUiSelection) {
    g_armedCardSlot = -1;
    if (clearUiSelection && g_displayReady) g_ui.clearDockSelection();
}

uint32_t readEfuseNodeId() {
    uint8_t mac[6] = {0};
    esp_efuse_mac_get_default(mac);
    return (static_cast<uint32_t>(mac[2]) << 24) | (static_cast<uint32_t>(mac[3]) << 16) |
           (static_cast<uint32_t>(mac[4]) << 8)  | static_cast<uint32_t>(mac[5]);
}

uint32_t makeSeed() { return (micros() ^ (g_nodeId * 2654435761UL) ^ (++g_rngCounter * 2246822519UL)) | 1UL; }

uint8_t currentRtcHour24() {
    if (g_rtc.isPresent()) {
        sunkpint::RtcDateTime dt{};
        if (g_rtc.read(dt) && !dt.voltageLow) return dt.hour;
    }
    return 12U;
}

bool isHappyHourNow() { return sunkpint::TavernHub::isHappyHour(currentRtcHour24()); }
bool isLastCallNow()  { return sunkpint::TavernHub::isLastCall(currentRtcHour24()); }

uint32_t currentQuotaDayStamp() {
    if (g_rtc.isPresent()) {
        sunkpint::RtcDateTime dt{};
        if (g_rtc.read(dt) && !dt.voltageLow && dt.year >= 2024U)
            return (static_cast<uint32_t>(dt.year) * 10000UL) + (static_cast<uint32_t>(dt.month) * 100UL) + dt.day;
    }
    return 1UL + (millis() / kMsPerDay);
}

void syncDailyReDiveState() {
    const uint32_t stamp = currentQuotaDayStamp();
    if (g_reDiveDayStamp != stamp) {
        g_reDiveDayStamp = stamp; g_reDiveUsedToday = false; g_inContinuedDive = false;
        g_reDiveDepth = 0; g_trophyEarnedThisDive = false;
        scheduleHeroSave();
    }
}

void publishMasterDailySeed() {
    if (!g_config.isMaster()) return;
    g_dailySeed = g_master.buildDailySeedPayload();
    if (g_netReady && g_net.status().mqttConnected &&
        g_net.publishPayload(MeshProto::MsgType::DAILY_SEED, 0xFFFFFFFF, g_seqNum++, g_dailySeed, "daily", true)) {
        g_dailySeedPublished = true;
    }
}

void serviceMasterDailyRollover() {
    if (!g_config.isMaster()) return;
    uint8_t hour = sunkpint::kDefaultRolloverHour, minute = sunkpint::kDefaultRolloverMinute;
    if (g_rtc.isPresent()) {
        sunkpint::RtcDateTime dt{};
        if (g_rtc.read(dt) && !dt.voltageLow) { hour = dt.hour; minute = dt.minute; }
    }
    if (g_master.checkDailyRollover(currentQuotaDayStamp(), hour, minute, makeSeed())) {
        g_dailySeedPublished = false; publishMasterDailySeed(); refreshMasterWarRoomUi(); scheduleWorldSave();
    } else if (!g_dailySeedPublished && g_netReady && g_net.status().mqttConnected) {
        publishMasterDailySeed();
    }
}

void syncDailyApiQuota() { if (g_config.syncApiQuotaDay(currentQuotaDayStamp())) scheduleConfigSave(); }

bool consumeApiQuotaGate(void*) {
    syncDailyApiQuota();
    if (!g_config.consumeApiQuota()) return false;
    scheduleConfigSave();
    return true;
}

void applyConfigGemini() {
    const char* key = g_config.effectiveGeminiApiKey();
    g_ai.setApiKey(key); g_voice.setApiKey(key);
    if (g_config.data().geminiModel[0] != '\0') g_ai.setModel(g_config.data().geminiModel);
    if (g_config.data().geminiTtsModel[0] != '\0') g_voice.setModel(g_config.data().geminiTtsModel);
}

bool isSafeForFlashWrite() {
    if (g_splash.isActive() || (g_audioReady && g_audio.isPlaying())) return false;
    if (g_displayReady && (g_ui.mode() != sunkpint::ShellMode::kTavern ||
        g_ui.isTavernModalOpen() || g_ui.isShameModalOpen() || g_ui.isEncounterModalOpen() ||
        g_ui.isCardModalOpen() || g_ui.isDiagnosticsOpen())) return false;
    return true;
}

void playVoiceErrorWomp() { if (g_audioReady) { g_audio.stop(); g_audio.playTromboneFail(); } }
void onSplashCycled()     { ++g_tapCount; if (g_audioReady) g_audio.playWoodKnock(); }
void onSplashEasterEgg()  { ++g_tapCount; if (g_audioReady) { g_audio.stop(); g_audio.playTromboneFail(); } }

void onSplashEnterGame() {
    ++g_tapCount;
    if (g_audioReady) { g_audio.stop(); g_audio.playTestChime(); }
    refreshTopBar(); refreshTavernDockUi();
    if (g_config.isMaster()) refreshMasterWarRoomUi();
    refreshDiagnosticsPanel();
}

void showTitleSplash() {
    if (!g_displayReady) return;
    const sunkpint::DailyDirectorPack& pack = g_ai.currentPack();
    sunkpint::TitleSplashContext ctx{g_config.isMaster(), g_config.data().seatId, g_gameData.classCount(),
                                     g_heroSaveExists, pack.bossName, pack.floorTheme, pack.tavernRumor};
    sunkpint::TitleSplashCallbacks cb{onSplashEnterGame, onSplashCycled, nullptr, onSplashEasterEgg};
    g_splash.show(lv_scr_act(), ctx, cb);
    refreshSplashFooterStatus();
    if (g_audioReady) { g_audio.tick(); g_audio.stop(); g_audio.playSplashFanfare(); }
}

void refreshSplashFooterStatus() {
    if (!g_splash.isActive()) return;
    char line[96];
    std::snprintf(line, sizeof(line), "%s  •  %s  •  NET: %s",
                  g_config.isMaster() ? "DESK MASTER" : "PLAYER SEAT",
                  isHappyHourNow() ? "HAPPY HOUR!" : (isLastCallNow() ? "2-AM LAST CALL" : "THE SUNKEN PINT"),
                  sunkpint::NetBridge::stateName(g_net.status().state));
    g_splash.updateStatus(line);
}

void onVoiceDone(bool ok, const char* statusMsg, void*) {
    if (g_displayReady) g_ui.setInspectorText(ok ? "VOICE PLAYING" : "VOICE ERROR", statusMsg ? statusMsg : "");
    if (!ok) playVoiceErrorWomp();
}

void onAiPackReady(const sunkpint::DailyDirectorPack& pack, bool ok, const char* statusMsg, void*) {
    if (!ok) { if (g_displayReady) g_ui.setInspectorText("AI DIRECTOR", statusMsg); return; }
    g_tavern.addGossip("AI Floor: %s (Boss: %s)", pack.floorTheme, pack.bossName);
    refreshTavernDockUi();
    if (g_config.isMaster()) { g_master.addChronicle("AI: %s | Boss: %s", pack.floorTheme, pack.bossName); refreshMasterWarRoomUi(); }
    if (pack.tavernRumor[0] != '\0' && (g_voice.hasApiKey() || g_voice.hasCachedSlot("rumor"))) {
        if (!g_voice.speak(pack.tavernRumor, "Gruff fantasy tavern barkeep", "rumor")) playVoiceErrorWomp();
    } else if (g_audioReady) g_audio.playTestChime();
}

sunkpint::HeroSaveSnapshot* allocSaveSnapshot() {
    void* mem = ps_calloc(1, sizeof(sunkpint::HeroSaveSnapshot));
    if (mem == nullptr) mem = std::calloc(1, sizeof(sunkpint::HeroSaveSnapshot));
    if (mem == nullptr) return nullptr;
    auto* snap = static_cast<sunkpint::HeroSaveSnapshot*>(mem);
    snap->version = sunkpint::kSaveSchemaVersion; snap->activeBounty = -1;
    return snap;
}

void shuffleCardArray(const sunkpint::CardDef** arr, uint8_t count) {
    uint32_t rng = makeSeed();
    for (uint8_t i = count; i > 1U; --i) {
        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
        const uint8_t j = static_cast<uint8_t>(rng % i);
        const sunkpint::CardDef* tmp = arr[i - 1U]; arr[i - 1U] = arr[j]; arr[j] = tmp;
    }
}

void initRunDeckForClass() {
    g_runDeckCount = 0; g_drawCount = 0; g_discardCount = 0;
    const sunkpint::CardDef* starters[sunkpint::kStarterDeckSize]{};
    const uint8_t n = g_gameData.getStarterDeck(g_activeClassIdx, starters);
    for (uint8_t copy = 0; copy < 3U && g_runDeckCount < 12U; ++copy)
        for (uint8_t i = 0; i < n && g_runDeckCount < sunkpint::kMaxRunDeckSize; ++i)
            if (starters[i] != nullptr) g_runDeck[g_runDeckCount++] = starters[i];
}

void resetDrawPileFromRunDeck() {
    g_drawCount = 0; g_discardCount = 0;
    for (uint8_t i = 0; i < g_runDeckCount && i < sunkpint::kMaxRunDeckSize; ++i)
        if (g_runDeck[i] != nullptr) g_drawPile[g_drawCount++] = g_runDeck[i];
    shuffleCardArray(g_drawPile, g_drawCount);
}

void shortRestShuffle() {
    for (uint8_t i = 0; i < g_discardCount && g_drawCount < sunkpint::kMaxRunDeckSize; ++i)
        if (g_discardPile[i] != nullptr) g_drawPile[g_drawCount++] = g_discardPile[i];
    g_discardCount = 0;
    shuffleCardArray(g_drawPile, g_drawCount);
}

const sunkpint::CardDef* drawNextCard() {
    if (g_drawCount == 0U && g_discardCount > 0U) shortRestShuffle();
    return (g_drawCount > 0U) ? g_drawPile[--g_drawCount] : nullptr;
}

void cycleHandSlot(uint8_t slotIdx) {
    if (slotIdx >= sunkpint::kStarterDeckSize) return;
    if (g_activeHand[slotIdx] != nullptr && g_activeHand[slotIdx]->kind != sunkpint::CardKind::kCurse &&
        g_discardCount < sunkpint::kMaxRunDeckSize) {
        g_discardPile[g_discardCount++] = g_activeHand[slotIdx];
    }
    if (const sunkpint::CardDef* next = drawNextCard()) g_activeHand[slotIdx] = next;
    if (g_displayReady) g_ui.setDungeonHand(g_activeHand, g_currentAp);
}

void rebuildDungeonHand() {
    if (g_runDeckCount == 0U) initRunDeckForClass();
    resetDrawPileFromRunDeck();
    for (uint8_t i = 0; i < sunkpint::kStarterDeckSize; ++i) g_activeHand[i] = drawNextCard();
    if (const sunkpint::CardDef* curse = g_shame.activeCurseCard(g_gameData))
        g_activeHand[sunkpint::kStarterDeckSize - 1U] = curse;
    if (g_displayReady) g_ui.setDungeonHand(g_activeHand, g_currentAp);
}

void openCardDraftModal() {
    const uint8_t total = g_gameData.cardCount();
    if (total < 3U || g_runDeckCount >= sunkpint::kMaxRunDeckSize) return;
    g_activeTavernModal = 17;
    for (uint8_t i = 0; i < 3U; ++i) {
        const sunkpint::CardDef* pick = nullptr;
        for (uint8_t tries = 0; tries < 24U; ++tries) {
            const sunkpint::CardDef* cand = g_gameData.cardAt(static_cast<uint8_t>(makeSeed() % total));
            if (cand != nullptr && cand->kind != sunkpint::CardKind::kCurse && cand->kind != sunkpint::CardKind::kMischief) {
                pick = cand; break;
            }
        }
        g_draftChoices[i] = pick;
    }
    char body[420];
    std::snprintf(body, sizeof(body),
                  "CARD DRAFT (Deck %u/%u) - PICK 1:\n\n1) %s (%u AP): %s\n2) %s (%u AP): %s\n3) %s (%u AP): %s",
                  static_cast<unsigned>(g_runDeckCount), static_cast<unsigned>(sunkpint::kMaxRunDeckSize),
                  g_draftChoices[0] ? g_draftChoices[0]->name : "-", g_draftChoices[0] ? g_draftChoices[0]->apCost : 0U,
                  g_draftChoices[0] ? g_draftChoices[0]->shortEffect : "",
                  g_draftChoices[1] ? g_draftChoices[1]->name : "-", g_draftChoices[1] ? g_draftChoices[1]->apCost : 0U,
                  g_draftChoices[1] ? g_draftChoices[1]->shortEffect : "",
                  g_draftChoices[2] ? g_draftChoices[2]->name : "-", g_draftChoices[2] ? g_draftChoices[2]->apCost : 0U,
                  g_draftChoices[2] ? g_draftChoices[2]->shortEffect : "");
    const char* labels[3] = {"PICK #1", "PICK #2", "PICK #3"};
    const bool enabled[3] = {g_draftChoices[0] != nullptr, g_draftChoices[1] != nullptr, g_draftChoices[2] != nullptr};
    g_ui.openTavernModal("DRAFT A CARD!", body, sunkpint::UiColors::kGold, labels, enabled, 3U);
}

void openRenovationsAndCemeteryModal() {
    g_activeTavernModal = 18;
    const auto& st = g_tavern.stats();
    const sunkpint::TombstoneEntry* topRip = g_shame.cemeteryAt(0);
    char fullBody[440];
    std::snprintf(fullBody, sizeof(fullBody),
                  "Trophies: %u | Runs:%u Kills:%u Bosses:%u Gold:%luG\n"
                  "1) %s (%uT): %s\n"
                  "2) %s (%uT): %s\n"
                  "3) %s (%uT): %s\n"
                  "RIP (%u): %s",
                  static_cast<unsigned>(g_trophies),
                  static_cast<unsigned>(st.totalRuns), static_cast<unsigned>(st.totalKills),
                  static_cast<unsigned>(st.totalBosses), static_cast<unsigned long>(st.totalGoldEarned),
                  sunkpint::TavernHub::renoDef(0).title, static_cast<unsigned>(sunkpint::TavernHub::renoDef(0).trophyCost),
                  g_tavern.hasRenovation(sunkpint::TavernRenoKind::kGildedTap) ? "BUILT" : "OPEN",
                  sunkpint::TavernHub::renoDef(1).title, static_cast<unsigned>(sunkpint::TavernHub::renoDef(1).trophyCost),
                  g_tavern.hasRenovation(sunkpint::TavernRenoKind::kReinforcedOak) ? "BUILT" : "OPEN",
                  sunkpint::TavernHub::renoDef(2).title, static_cast<unsigned>(sunkpint::TavernHub::renoDef(2).trophyCost),
                  g_tavern.hasRenovation(sunkpint::TavernRenoKind::kMemorialLanterns) ? "BUILT" : "OPEN",
                  static_cast<unsigned>(g_shame.cemeteryCount()),
                  topRip ? topRip->epitaph : "No fallen heroes yet.");

    const bool ok0 = !g_tavern.hasRenovation(sunkpint::TavernRenoKind::kGildedTap) && g_trophies >= sunkpint::TavernHub::renoDef(0).trophyCost;
    const bool ok1 = !g_tavern.hasRenovation(sunkpint::TavernRenoKind::kReinforcedOak) && g_trophies >= sunkpint::TavernHub::renoDef(1).trophyCost;
    const bool ok2 = !g_tavern.hasRenovation(sunkpint::TavernRenoKind::kMemorialLanterns) && g_trophies >= sunkpint::TavernHub::renoDef(2).trophyCost;
    const char* labels[3] = {"BUILD TAP 1T", "BUILD OAK 2T", "LANTERN 3T"};
    const bool enabled[3] = {ok0, ok1, ok2};
    g_ui.openTavernModal("RENOS & CEMETERY", fullBody, sunkpint::UiColors::kGold, labels, enabled, 3U);
}

void servicePendingMischiefHazard() {
    if (g_ui.mode() != sunkpint::ShellMode::kDungeon) return;
    MeshProto::MischiefCastPayload pending{};
    if (g_coop.popPendingMischief(pending)) applyIncomingMischief(pending);
}

void applyIncomingMischief(const MeshProto::MischiefCastPayload& cast) {
    if (cast.dstSeatId != 0U && cast.dstSeatId != g_config.data().seatId) return;
    if (g_ui.mode() != sunkpint::ShellMode::kDungeon) {
        if (g_coop.queuePendingMischief(cast)) {
            g_tavern.addGossip("Cellar trap armed: %s!", sunkpint::CoopEngine::mischiefName(static_cast<MeshProto::MischiefKind>(cast.mischiefKind)));
            refreshTavernDockUi();
        }
        return;
    }
    const sunkpint::MischiefOutcome out = sunkpint::CoopEngine::applyMischief(g_room, cast, makeSeed());
    if (!out.applied) return;
    g_ui.setInspectorText(out.title, out.summary);
    if (g_isoReady) { g_iso.showPopup(out.focusCol, out.focusRow, out.popupText, out.popupColorHex); if (out.heroHpDelta < 0) g_iso.triggerShake(); }
    if (out.heroKnockedOut) { triggerHeroKnockout(); return; }
    refreshTopBar(); refreshIsoHighlights(); refreshDungeonHud();
    if (g_isoReady) g_iso.render(g_room);
}

void onNetFrameRx(const MeshProto::Frame& frame, void*) {
    const auto msgType = static_cast<MeshProto::MsgType>(frame.header.msgType);
    const uint32_t now = millis();
    if (g_config.isMaster()) {
        if (g_master.handleIncomingFrame(frame, now)) { refreshMasterWarRoomUi(); scheduleWorldSave(); }
    } else if (msgType == MeshProto::MsgType::DAILY_SEED && frame.header.payloadLen >= sizeof(MeshProto::DailySeedPayload)) {
        MeshProto::DailySeedPayload ds{}; std::memcpy(&ds, frame.payload, sizeof(ds));
        if (ds.totalFloors < sunkpint::kMinDailyFloors) ds.totalFloors = sunkpint::kMinDailyFloors;
        if (ds.roomsPerFloor < sunkpint::kRoomsPerFloor) ds.roomsPerFloor = sunkpint::kRoomsPerFloor;
        g_dailySeed = ds;
    } else if (msgType == MeshProto::MsgType::PLAYER_STATUS && frame.header.payloadLen >= sizeof(MeshProto::PlayerStatusPayload)) {
        MeshProto::PlayerStatusPayload ps{}; std::memcpy(&ps, frame.payload, sizeof(ps));
        if (g_coop.updatePeer(ps, g_config.data().seatId, now) && g_ui.mode() == sunkpint::ShellMode::kDungeon) {
            g_coop.syncAlliesToRoom(g_room, g_floorNum, g_roomNum, g_partyDelveMode);
            if (g_isoReady) g_iso.render(g_room);
        }
    } else if (msgType == MeshProto::MsgType::PARTY_ROOM_SYNC && frame.header.payloadLen >= sizeof(MeshProto::PartyRoomSyncPayload)) {
        MeshProto::PartyRoomSyncPayload rs{}; std::memcpy(&rs, frame.payload, sizeof(rs));
        if (g_partyDelveMode && rs.srcSeatId != g_config.data().seatId && g_ui.mode() == sunkpint::ShellMode::kDungeon &&
            sunkpint::CoopEngine::applyRoomSync(g_room, rs)) {
            refreshIsoHighlights(); if (g_isoReady) g_iso.render(g_room);
        }
    } else if (msgType == MeshProto::MsgType::MISCHIEF_CAST && frame.header.payloadLen >= sizeof(MeshProto::MischiefCastPayload)) {
        MeshProto::MischiefCastPayload mc{}; std::memcpy(&mc, frame.payload, sizeof(mc));
        applyIncomingMischief(mc);
    }
    if (g_ui.isDiagnosticsOpen()) refreshDiagnosticsPanel();
}

void onNetPortalSaved(void*) {
    g_ui.setMasterMode(g_config.isMaster());
    if (g_config.isMaster()) { g_master.loadWorldState(g_storage); g_dailySeedPublished = false; refreshMasterWarRoomUi(); }
    refreshTopBar(); refreshDiagnosticsPanel(); refreshSplashFooterStatus();
    if (g_audioReady) g_audio.playTestChime();
}

uint8_t maxApForActiveClass() {
    const sunkpint::ClassDef* cls = g_gameData.classAt(g_activeClassIdx);
    const uint8_t base = g_shame.effectiveMaxAp((cls != nullptr) ? cls->baseAp : 6U);
    const uint8_t flt  = (g_tavern.activeFlight() == sunkpint::DrinkFlight::kEspressoStout) ? 1U : 0U;
    return static_cast<uint8_t>(base + flt + g_tavern.renoBonusAp());
}

uint16_t maxHpForActiveClass() {
    const sunkpint::ClassDef* cls = g_gameData.classAt(g_activeClassIdx);
    const int32_t flightHp = (g_tavern.activeFlight() == sunkpint::DrinkFlight::kHairOfTheDog) ? 4 : 0;
    const int32_t total = ((cls != nullptr) ? cls->baseHp : 24) + g_vault.equippedTotals().bonusHp + flightHp + g_tavern.renoBonusHp();
    return (total < 10) ? 10U : static_cast<uint16_t>(total);
}

int8_t d20BonusForActiveClass() {
    const sunkpint::ClassDef* cls = g_gameData.classAt(g_activeClassIdx);
    const int16_t flightD20 = (g_tavern.activeFlight() == sunkpint::DrinkFlight::kWellWhiskey) ? -1 : 0;
    const int16_t total = ((cls != nullptr) ? cls->d20Bonus : 0) + g_vault.equippedTotals().bonusD20 + flightD20;
    return (total > 12) ? 12 : ((total < -10) ? -10 : static_cast<int8_t>(total));
}

uint8_t maxTorchFuel() {
    const int16_t flightTrc = (g_tavern.activeFlight() == sunkpint::DrinkFlight::kEspressoStout) ? 2 : 0;
    const int16_t cap = static_cast<int16_t>(kBaseMaxTorchFuel) + (g_vault.equippedTotals().bonusTorch > 0 ? g_vault.equippedTotals().bonusTorch : 0) + flightTrc + g_tavern.renoBonusTorch();
    return (cap > 12) ? 12U : static_cast<uint8_t>(cap);
}

uint8_t permanentBonusDmg() {
    const int16_t flightDmg = (g_tavern.activeFlight() == sunkpint::DrinkFlight::kWellWhiskey) ? 2 : 0;
    const int16_t betDmg    = (g_tavern.activeBarBet() == sunkpint::BarBetKind::kGlassCannon) ? 3 : 0;
    const int16_t dmg       = static_cast<int16_t>(g_tavern.forgeBonusDmg()) + g_vault.equippedTotals().bonusDmg + flightDmg + betDmg;
    return (dmg > 0) ? static_cast<uint8_t>(dmg > 25 ? 25 : dmg) : 0U;
}

uint8_t radiusFromTorchFuel(uint8_t fuel) {
    if (g_tavern.activeBarBet() == sunkpint::BarBetKind::kBlindDrunk) return 1U;
    return (fuel >= 6U) ? 3U : ((fuel >= 2U) ? 2U : 1U);
}

void syncClassPerk() {
    const sunkpint::ClassDef* cls = g_gameData.classAt(g_activeClassIdx);
    g_combatState.classPerk      = sunkpint::CombatEngine::classPerkFromId(cls ? cls->id : nullptr);
    g_combatState.carriedGoldRef = g_vault.carriedGold();
}

void syncHeroGearStats() {
    syncClassPerk();
    if (g_room.entityCount > 0U) {
        const uint16_t newMax = maxHpForActiveClass();
        g_room.entities[0].maxHp = newMax;
        if (g_room.entities[0].hp > newMax) g_room.entities[0].hp = newMax;
    }
    g_combatState.bonusDamage = permanentBonusDmg();
    const uint8_t tCap = maxTorchFuel();
    if (g_torchFuel > tCap) g_torchFuel = tCap;
    g_torchRadius = radiusFromTorchFuel(g_torchFuel);
    g_room.torchRadius = g_torchRadius;
    refreshTopBar(); refreshDungeonHud();
}

bool isHeroNearTile(sunkpint::IsoTileType target) {
    if (g_room.entityCount == 0U || !g_room.entities[0].alive) return false;
    const uint8_t hCol = g_room.entities[0].col, hRow = g_room.entities[0].row;
    for (uint8_t r = 0; r < sunkpint::kIsoRows; ++r)
        for (uint8_t c = 0; c < sunkpint::kIsoCols; ++c)
            if (g_room.tiles[r][c] == target && sunkpint::CombatEngine::manhattan(c, r, hCol, hRow) <= 1U) return true;
    return false;
}

void applyConfigBrightness() { if (g_displayReady) DisplayDriver::setBrightness(static_cast<uint8_t>((static_cast<uint16_t>(g_config.data().brightness) * 255U) / 100U)); }
void applyConfigAudio()      { if (g_audioReady) { g_audio.setVolume(g_config.data().volume); g_audio.setVoiceVolume(g_config.data().voiceVolume); g_audio.setMuted(g_config.data().muted); } }

void restoreClassFromId(const char* classId) {
    g_activeClassIdx = 0U;
    const uint8_t total = g_gameData.classCount();
    if (total == 0U || classId == nullptr || classId[0] == '\0') return;
    const sunkpint::ClassDef* saved = g_gameData.findClassById(classId);
    if (saved == nullptr) return;
    for (uint8_t i = 0; i < total; ++i) if (g_gameData.classAt(i) == saved) { g_activeClassIdx = i; return; }
}

void restoreClassFromConfig() { restoreClassFromId(g_config.data().starterClass); }
void scheduleConfigSave()     { g_configSavePending = true; g_configSaveRequestMs = millis(); }
void scheduleHeroSave()       { g_heroSavePending   = true; g_heroSaveRequestMs   = millis(); }
void scheduleWorldSave()      { g_worldSavePending  = true; g_worldSaveRequestMs  = millis(); }

void refreshMasterWarRoomUi() {
    if (!g_displayReady || !g_config.isMaster()) return;
    char spire[448], chron[320];
    g_master.formatSpireOverview(spire, sizeof(spire));
    g_master.formatChronicleBody(chron, sizeof(chron));
    g_ui.updateMasterWarRoom(spire, chron, g_master.onlineCount(), g_master.worldTick());
}

bool saveHeroNow() {
    if (!g_fsMounted) return false;
    sunkpint::HeroSaveSnapshot* snap = allocSaveSnapshot();
    if (snap == nullptr) return false;

    const sunkpint::ClassDef* cls = g_gameData.classAt(g_activeClassIdx);
    std::snprintf(snap->classId, sizeof(snap->classId), "%s", (cls != nullptr) ? cls->id : "keg_knight");
    snap->floorNum = g_floorNum; snap->roomNum = g_roomNum; snap->torchFuel = g_torchFuel;
    snap->heroHp = (g_room.entityCount > 0U) ? g_room.entities[0].hp : maxHpForActiveClass();
    snap->heroWakeHp = g_heroWakeHp;
    snap->carriedGold = g_vault.carriedGold(); snap->vaultedGold = g_vault.vaultedGold();
    snap->activeBounty = g_tavern.activeBountyIdx(); snap->bountyProgress = g_tavern.bountyProgress();
    snap->forgeBonusDmg = g_tavern.forgeBonusDmg();
    snap->trophies = g_trophies; snap->reDiveDayStamp = g_reDiveDayStamp;
    snap->reDiveUsedToday = g_reDiveUsedToday; snap->inContinuedDive = g_inContinuedDive;
    snap->reDiveDepth = g_reDiveDepth; snap->trophyEarnedThisDive = g_trophyEarnedThisDive;
    snap->scrap = g_vault.scrap(); snap->satchelTier = g_vault.satchelTier(); snap->trunkTier = g_vault.trunkTier();
    for (uint8_t i = 0; i < sunkpint::kQuickBeltSlots; ++i) snap->quickBelt[i] = g_vault.quickBeltAt(i);
    snap->barTabDebt = g_tavern.barTabDebt(); snap->activeFlight = g_tavern.activeFlight();
    snap->activeBarBet = g_tavern.activeBarBet(); snap->wheelSpinDay = g_tavern.wheelSpinDay();

    snap->deadClassMask  = g_shame.deadClassMask();
    snap->renovationMask = g_tavern.renovationMask();
    snap->stats          = g_tavern.stats();
    snap->cemeteryCount  = g_shame.cemeteryCount();
    for (uint8_t i = 0; i < snap->cemeteryCount && i < sunkpint::kCemeteryMaxEntries; ++i) {
        if (const sunkpint::TombstoneEntry* e = g_shame.cemeteryAt(i)) snap->cemetery[i] = *e;
    }

    snap->runDeckCount = g_runDeckCount;
    for (uint8_t i = 0; i < g_runDeckCount && i < sunkpint::kMaxRunDeckSize; ++i)
        if (g_runDeck[i] != nullptr) std::snprintf(snap->runDeckIds[i], 24, "%s", g_runDeck[i]->id);
    snap->shame = g_shame.state();
    for (uint8_t i = 0; i < sunkpint::kEquipSlotCount; ++i)
        if (const sunkpint::GearItem* eq = g_vault.equippedAt(static_cast<sunkpint::EquipSlot>(i))) snap->equipped[i] = *eq;
    snap->backpackCount = g_vault.backpackCount();
    for (uint8_t i = 0; i < snap->backpackCount && i < sunkpint::kBackpackCapacity; ++i)
        if (const sunkpint::GearItem* it = g_vault.backpackAt(i)) snap->backpack[i] = *it;
    snap->footlockerCount = g_vault.footlockerCount();
    for (uint8_t i = 0; i < snap->footlockerCount && i < sunkpint::kFootlockerCap; ++i)
        if (const sunkpint::GearItem* it = g_vault.footlockerAt(i)) snap->footlocker[i] = *it;

    const bool ok = sunkpint::SaveManager::save(g_storage, *snap);
    if (ok) g_heroSaveExists = true;
    std::free(snap);
    return ok;
}

void serviceDeferredConfigSave(uint32_t now) {
    if (!g_configSavePending || (now - g_configSaveRequestMs < kConfigSaveDebounceMs) || !isSafeForFlashWrite()) return;
    g_configSavePending = false;
    if (const sunkpint::ClassDef* cls = g_gameData.classAt(g_activeClassIdx)) g_config.setStarterClass(cls->id);
    if (g_audioReady) { g_config.mutableData().muted = g_audio.isMuted(); g_config.mutableData().volume = g_audio.volume(); g_config.mutableData().voiceVolume = g_audio.voiceVolume(); }
    g_config.save(g_storage);
}

void serviceDeferredHeroSave(uint32_t now) {
    if (!g_heroSavePending || (now - g_heroSaveRequestMs < kHeroSaveDebounceMs) || !isSafeForFlashWrite()) return;
    g_heroSavePending = false; saveHeroNow();
}

void serviceDeferredWorldSave(uint32_t now) {
    if (!g_worldSavePending || !g_config.isMaster() || (now - g_worldSaveRequestMs < kWorldSaveDebounceMs) || !isSafeForFlashWrite()) return;
    g_worldSavePending = false; if (g_fsMounted) g_master.saveWorldState(g_storage);
}

void refreshTavernDockUi() {
    if (!g_displayReady) return;
    char bSub[28], sSub[28], sInsp[160];
    g_tavern.formatBountyDockSub(bSub, sizeof(bSub));
    g_ui.setBountyStatus(bSub, g_tavern.bountyDockBadge());
    g_ui.setGossipCount(g_tavern.gossipCount());
    g_shame.formatDockSubtitle(sSub, sizeof(sSub));
    g_shame.formatInspectorSummary(sInsp, sizeof(sInsp));
    g_ui.setWalkOfShameStatus(g_shame.state().strikes, sSub, g_shame.dockBadge(), sInsp);
}

void refreshDungeonHud() {
    if (!g_displayReady) return;
    const bool isBoss    = sunkpint::ExplorationEngine::isBossRoom(g_room.roomNum);
    const bool ultReady  = (g_combatState.liquidCourage >= 100U);
    const char* modeTag  = g_partyDelveMode ? "PTY" : "SOLO";
    char badge[76];
    if (ultReady) {
        std::snprintf(badge, sizeof(badge), "F%u-R%u%s [%s] | ULT READY! | BLK %u",
                      static_cast<unsigned>(g_room.floorNum), static_cast<unsigned>(g_room.roomNum),
                      isBoss ? " BOSS" : "", modeTag, static_cast<unsigned>(g_combatState.block));
    } else {
        std::snprintf(badge, sizeof(badge), "F%u-R%u%s [%s] | LC:%u%% | D:%u/%u",
                      static_cast<unsigned>(g_room.floorNum), static_cast<unsigned>(g_room.roomNum),
                      isBoss ? " BOSS" : "", modeTag, static_cast<unsigned>(g_combatState.liquidCourage),
                      static_cast<unsigned>(g_drawCount), static_cast<unsigned>(g_discardCount));
    }
    g_ui.setDungeonRoomBadge(badge);
    g_ui.notifyRoomOrFloorChange(g_room.floorNum, g_room.roomNum);
    const bool nearAle = isHeroNearTile(sunkpint::IsoTileType::kAleStop);
    g_ui.setDungeonAction(nearAle ? "ALE STOP" : "END TURN", nearAle);
}

void refreshIsoHighlights() {
    if (g_armedCardSlot >= 0 && g_armedCardSlot < static_cast<int8_t>(sunkpint::kStarterDeckSize)) {
        const sunkpint::CardDef* card = g_activeHand[g_armedCardSlot];
        if (card != nullptr && card->kind != sunkpint::CardKind::kCurse && g_currentAp >= card->apCost) {
            sunkpint::CombatEngine::highlightCardTargets(g_room, *card);
            return;
        }
    }
    sunkpint::IsoRenderer::clearHighlights(g_room);
    if (g_room.entityCount == 0U || !g_room.entities[0].alive) return;
    const uint8_t hCol = g_room.entities[0].col, hRow = g_room.entities[0].row;
    if (g_combatState.liquidCourage >= 100U) g_room.highlights[hRow][hCol] = sunkpint::IsoHighlight::kSelected;

    for (uint8_t r = 0; r < sunkpint::kIsoRows; ++r) {
        for (uint8_t c = 0; c < sunkpint::kIsoCols; ++c) {
            if (g_room.vis[r][c] == sunkpint::IsoVisibility::kUnseen) continue;
            const uint8_t dist  = sunkpint::CombatEngine::manhattan(c, r, hCol, hRow);
            const int8_t entIdx = sunkpint::IsoRenderer::findEntityAt(g_room, c, r);
            if (entIdx > 0 && g_room.entities[entIdx].kind != sunkpint::IsoEntityKind::kAlly &&
                g_room.entities[entIdx].kind != sunkpint::IsoEntityKind::kCat &&
                g_room.vis[r][c] == sunkpint::IsoVisibility::kLit && dist <= 2U) {
                g_room.highlights[r][c] = sunkpint::IsoHighlight::kAttack;
            } else if (dist == 1U && entIdx < 0) {
                const sunkpint::IsoTileType t = g_room.tiles[r][c];
                if (t == sunkpint::IsoTileType::kTrap || t == sunkpint::IsoTileType::kWetFloor || t == sunkpint::IsoTileType::kExplosiveKeg)
                    g_room.highlights[r][c] = sunkpint::IsoHighlight::kHazard;
                else if (sunkpint::ExplorationEngine::isWalkable(t) || t == sunkpint::IsoTileType::kDoorClosed ||
                         t == sunkpint::IsoTileType::kChestClosed || t == sunkpint::IsoTileType::kAleStop ||
                         t == sunkpint::IsoTileType::kShadyFence || t == sunkpint::IsoTileType::kScenery)
                    g_room.highlights[r][c] = sunkpint::IsoHighlight::kMove;
            }
        }
    }
}

void refreshTopBar() {
    if (!g_displayReady) return;
    const sunkpint::ClassDef* cls = g_gameData.classAt(g_activeClassIdx);
    const uint16_t maxHp = maxHpForActiveClass();
    sunkpint::TopBarState bar{};
    bar.isMaster = g_config.isMaster(); bar.seatId = g_config.data().seatId;
    std::snprintf(bar.heroName, sizeof(bar.heroName), "%.23s", cls ? cls->name : "Keg-Knight");
    bar.maxHp = maxHp;
    bar.hp    = (g_room.entityCount > 0U) ? (g_room.entities[0].hp > maxHp ? maxHp : g_room.entities[0].hp) : maxHp;
    bar.ap    = g_currentAp; bar.maxAp = maxApForActiveClass();
    bar.gold  = g_vault.totalGold(); bar.muted = g_audioReady ? g_audio.isMuted() : g_config.data().muted;
    g_ui.updateTopBar(bar);
}

void setDungeonAp(uint8_t newAp) {
    const uint8_t cap = maxApForActiveClass();
    g_currentAp = (newAp > cap) ? cap : newAp;
    if (g_displayReady) { g_ui.setAvailableAp(g_currentAp); refreshTopBar(); }
}

void buildProceduralRoom(bool resetDelve, uint16_t overrideHp = 0U) {
    g_walkPath.clear(); disarmCardSelection(true); g_roomClearedRewarded = false;
    g_combatState.resetForRoom();
    syncClassPerk();

    const sunkpint::GearStatTotals t = g_vault.equippedTotals();
    const uint8_t flightBlk = (g_tavern.activeFlight() == sunkpint::DrinkFlight::kHairOfTheDog) ? 3U : 0U;
    const uint8_t knightBlk = (g_combatState.classPerk == sunkpint::HeroClassPerk::kKegKnight) ? 3U : 0U;
    g_combatState.bonusDamage = permanentBonusDmg();
    g_combatState.block       = static_cast<uint8_t>((t.bonusBlock > 0 ? t.bonusBlock : 0) + flightBlk + knightBlk);

    const sunkpint::ClassDef* cls = g_gameData.classAt(g_activeClassIdx);
    const uint16_t maxHp = maxHpForActiveClass();
    uint16_t curHp = (overrideHp > 0U) ? overrideHp
                   : ((g_room.entityCount > 0U && !resetDelve && g_room.entities[0].alive) ? g_room.entities[0].hp
                   : ((g_heroWakeHp > 0U) ? g_heroWakeHp : maxHp));
    if (resetDelve && g_tavern.activeBarBet() == sunkpint::BarBetKind::kGlassCannon) curHp = maxHp / 2U;
    if (curHp > maxHp) curHp = maxHp;
    if (resetDelve) {
        g_floorNum = 1U; g_roomNum = 1U;
        g_torchFuel = static_cast<uint8_t>(6U + g_tavern.renoBonusTorch());
        g_heroWakeHp = 0U; g_floorCatAdopted = false; g_combatState.liquidCourage = 0U;
        g_tavern.recordRunStarted();
    }
    g_torchRadius = radiusFromTorchFuel(g_torchFuel);

    const uint32_t roomSeed = sunkpint::ExplorationEngine::computeRoomSeed(g_dailySeed.dailyWorldSeed, g_floorNum, g_roomNum);
    sunkpint::ExplorationEngine::generateRoom(g_room, g_floorNum, g_roomNum, g_torchRadius,
                                              cls ? cls->name : "Keg-Knight", curHp, maxHp, g_gameData, roomSeed);
    if (g_room.entityCount > 0U) {
        g_room.entities[0].heroStyle = sunkpint::IsoRenderer::spriteStyleFromClassId(cls ? cls->id : nullptr);
    }
    g_room.catAdopted = g_floorCatAdopted;

    if (isLastCallNow()) {
        for (uint8_t i = 1; i < g_room.entityCount; ++i) {
            if (g_room.entities[i].kind == sunkpint::IsoEntityKind::kMonster || g_room.entities[i].kind == sunkpint::IsoEntityKind::kBoss) {
                g_room.entities[i].maxHp = static_cast<uint16_t>((g_room.entities[i].maxHp * 120U) / 100U);
                g_room.entities[i].hp    = g_room.entities[i].maxHp;
            }
        }
    }
    if (g_tavern.isBouncerDue() && g_room.entityCount < sunkpint::kIsoMaxEntities) {
        sunkpint::IsoEntity& b = g_room.entities[g_room.entityCount++];
        b.kind = sunkpint::IsoEntityKind::kBoss; b.col = 2; b.row = 1;
        b.maxHp = static_cast<uint16_t>(22U + g_floorNum * 4U); b.hp = b.maxHp;
        b.accentHex = sunkpint::UiColors::kGold; b.alive = true;
        std::snprintf(b.name, sizeof(b.name), "Debt Bouncer");
        sunkpint::CombatEngine::rollEnemyIntents(g_room, makeSeed());
    }
    if (g_room.entityCount > 0U) g_room.entities[0].dunceCap = g_shame.state().dunceCap;
    g_coop.syncAlliesToRoom(g_room, g_floorNum, g_roomNum, g_partyDelveMode);
    refreshIsoHighlights(); refreshDungeonHud(); refreshTopBar();
    if (g_isoReady && g_ui.mode() == sunkpint::ShellMode::kDungeon) g_iso.render(g_room);
}

void grantProceduralDrop(bool isBossDrop) {
    const sunkpint::GearItem item = g_vault.rollLoot(g_floorNum, isBossDrop, makeSeed(), isLastCallNow());
    if (!item.valid) return;
    if (g_vault.addToBackpack(item)) g_tavern.addGossip("Looted: %s!", item.name);
    else { g_vault.addCarriedGold(item.goldValue); g_tavern.recordGoldEarned(item.goldValue); g_tavern.addGossip("Bag full! Auto-sold %s (+%uG).", item.name, static_cast<unsigned>(item.goldValue)); }
    refreshTavernDockUi(); scheduleHeroSave();
}

void openGamblingModal() {
    g_activeTavernModal = 16;
    const uint32_t day = currentQuotaDayStamp();
    const bool canSpin = g_tavern.canSpinWheelToday(day) && g_vault.totalGold() >= sunkpint::kWheelSpinCostG;
    const bool canBet  = g_vault.totalGold() >= sunkpint::kHighLowWagerG;
    char body[420];
    std::snprintf(body, sizeof(body),
                  "TAVERN GAMBLING & TAB | Debt: %uG/%uG\nFlight: %s | Bet: %s\n\n"
                  "1) WHEEL OF BAD DECISIONS (10G, 1/day)\n2) HIGH-LOW d20 WAGER (15G)\n3) BAR TAB: Borrow +50G (or Pay Debt)",
                  static_cast<unsigned>(g_tavern.barTabDebt()), static_cast<unsigned>(sunkpint::kMaxBarTabCredit),
                  sunkpint::TavernHub::flightName(g_tavern.activeFlight()),
                  sunkpint::TavernHub::barBetName(g_tavern.activeBarBet()));
    const char* labels[3] = {canSpin ? "WHEEL 10G" : "SPUN TODAY", "HI-LO 15G",
                             g_tavern.barTabDebt() > 0U ? "PAY TAB" : "BORROW 50G"};
    const bool enabled[3] = {canSpin, canBet, true};
    g_ui.openTavernModal("GAMBLING & BAR TAB", body, sunkpint::UiColors::kGold, labels, enabled, 3U);
}

void openShadyFenceModal() {
    g_activeTavernModal = 15;
    const bool canBuy = !g_room.fenceUsed && (g_vault.totalGold() >= kFenceBagCostG);
    char body[300];
    std::snprintf(body, sizeof(body), "\"Fell off a goblin cart.\"\nMYSTERY BROWN BAG (%luG)\nYour Gold: %luG",
                  static_cast<unsigned long>(kFenceBagCostG), static_cast<unsigned long>(g_vault.totalGold()));
    const char* labels[3] = {g_room.fenceUsed ? "SOLD OUT" : "BUY BAG 25G", "LEAVE", nullptr};
    const bool enabled[3] = {canBuy, true, false};
    g_ui.openTavernModal("THE SHADY FENCE", body, sunkpint::UiColors::kViolet, labels, enabled, 2U);
}

void openDelveModeModal() {
    g_activeTavernModal = 14;
    char body[340];
    std::snprintf(body, sizeof(body), "DELVE MODE (F%u-R%u) | PARTY: %u | TRAPS: %u\n%s",
                  static_cast<unsigned>(g_floorNum), static_cast<unsigned>(g_roomNum),
                  static_cast<unsigned>(g_coop.partyDelvingPeerCount()),
                  static_cast<unsigned>(g_coop.pendingMischiefCount()),
                  isLastCallNow() ? "2-AM LAST CALL: Tougher foes, Rare+ loot!" : "Choose Solo or Party Co-Op.");
    const char* labels[3] = {"DELVE ALONE", "JOIN PARTY", nullptr};
    const bool enabled[3] = {true, true, false};
    g_ui.openTavernModal("DELVE MODE", body, sunkpint::UiColors::kArcane, labels, enabled, 2U);
}

void openFinalBossTrophyModal() {
    syncDailyReDiveState();
    g_activeTavernModal = 12;
    const bool canReDive = !g_reDiveUsedToday;
    char body[340];
    std::snprintf(body, sizeof(body), "FINAL BOSS SLAIN! TROPHIES: %u\nReturn safely OR Keep Diving (1/day, Greed KO risk)!",
                  static_cast<unsigned>(g_trophies));
    const char* labels[3] = {"SURFACE", canReDive ? "KEEP DIVING" : "USED TODAY", nullptr};
    const bool enabled[3] = {true, canReDive, false};
    g_ui.openTavernModal("LEADERBOARD TROPHY!", body, sunkpint::UiColors::kGold, labels, enabled, 2U);
}

void handleFinalBossCleared() {
    syncDailyReDiveState();
    g_trophies = static_cast<uint16_t>(g_trophies + 1U + g_tavern.renoBonusBossTrophies());
    g_tavern.recordBossKill(1U);
    if (g_tavern.activeBarBet() != sunkpint::BarBetKind::kNone) {
        ++g_trophies; g_vault.addCarriedGold(50U); g_tavern.recordGoldEarned(50U); g_tavern.setActiveBarBet(sunkpint::BarBetKind::kNone);
    }
    g_trophyEarnedThisDive = true;
    refreshTavernDockUi(); scheduleHeroSave();
    if (g_audioReady) g_audio.playSplashFanfare();
    openFinalBossTrophyModal();
}

void handleRoomClearedAfterAttack() {
    if (g_roomClearedRewarded || !sunkpint::CombatEngine::isRoomCleared(g_room)) return;
    g_roomClearedRewarded = true;
    const bool isBoss      = sunkpint::ExplorationEngine::isBossRoom(g_roomNum);
    const bool isFinalBoss = isBoss && !g_inContinuedDive && (g_floorNum >= g_dailySeed.totalFloors);
    const uint32_t gReward = isFinalBoss ? 50U : 20U;
    g_vault.addCarriedGold(gReward); g_tavern.recordGoldEarned(gReward);
    if (isBoss) g_tavern.recordBossKill(1U);
    grantProceduralDrop(isBoss);
    if (isFinalBoss) handleFinalBossCleared();
    else if (isBoss && g_runDeckCount < sunkpint::kMaxRunDeckSize) openCardDraftModal();
    else { g_ui.setInspectorText("ROOM CLEARED!", "All foes slain! +20G & gear drop!"); if (g_audioReady) g_audio.playTestChime(); }
}

void openMischiefModal() {
    if (g_ui.mode() != sunkpint::ShellMode::kTavern) return;
    g_activeTavernModal = 11;
    const bool canAfford = (g_vault.totalGold() >= sunkpint::kMischiefCostG);
    char body[320];
    std::snprintf(body, sizeof(body), "TAVERN-ONLY MISCHIEF (%luG) | DELVERS: %u\n1) BEES  2) BUTTERED FLOOR  3) MYSTERY MEAT",
                  static_cast<unsigned long>(sunkpint::kMischiefCostG), static_cast<unsigned>(g_coop.delvingPeerCount()));
    const char* labels[3] = {"BEES 15G", "BUTTER 15G", "MEAT 15G"};
    const bool enabled[3] = {canAfford, canAfford, canAfford};
    g_ui.openTavernModal("TAVERN MISCHIEF", body, sunkpint::UiColors::kViolet, labels, enabled, 3U);
}

void openEquippedModal() {
    g_activeTavernModal = 13;
    const auto slot = static_cast<sunkpint::EquipSlot>(g_equipCursor % sunkpint::kEquipSlotCount);
    const sunkpint::GearItem* cur = g_vault.equippedAt(slot);
    char doll[220], stats[96], body[520];
    g_vault.formatPaperDollSummary(doll, sizeof(doll), slot);
    if (cur != nullptr) sunkpint::GearVault::formatItemStats(*cur, stats, sizeof(stats));
    else std::snprintf(stats, sizeof(stats), "(Empty Slot)");
    std::snprintf(body, sizeof(body),
                  "%s\nSCRAP: %u | SLOT [%u/8 %s]: %s\n%s",
                  doll, static_cast<unsigned>(g_vault.scrap()),
                  static_cast<unsigned>(g_equipCursor + 1U), sunkpint::GearVault::slotName(slot),
                  cur ? cur->name : "(Empty)", stats);
    const bool canReforge = (cur != nullptr && cur->reforgeLevel < 3U && g_vault.scrap() >= static_cast<uint16_t>((cur->reforgeLevel + 1U) * 3U));
    const char* labels[3] = {"REFORGE", "NEXT SLOT", "BACKPACK >"};
    const bool enabled[3] = {canReforge, true, true};
    g_ui.openTavernModal("PAPER-DOLL & FORGE", body, sunkpint::UiColors::kEmerald, labels, enabled, 3U);
}

void openBackpackModal() {
    g_activeTavernModal = 10;
    const uint8_t count = g_vault.backpackCount();
    if (count > 0U && g_bagCursor >= count) g_bagCursor = 0U;
    char body[420];
    if (count == 0U) {
        std::snprintf(body, sizeof(body),
                      "GOLD: %luG Carried | %luG Vaulted | SCRAP: %u\nSATCHEL: 0/%u | TRUNK: %u/%u | SETS: %u\n\nBackpack is empty.",
                      static_cast<unsigned long>(g_vault.carriedGold()), static_cast<unsigned long>(g_vault.vaultedGold()),
                      static_cast<unsigned>(g_vault.scrap()), static_cast<unsigned>(g_vault.satchelCapacity()),
                      static_cast<unsigned>(g_vault.footlockerCount()), static_cast<unsigned>(g_vault.trunkCapacity()),
                      static_cast<unsigned>(g_vault.equippedTotals().activeSets));
        const char* labels[3] = {"UPGRADE BAG", "EQUIPPED >", nullptr};
        const bool enabled[3] = {g_vault.satchelTier() < 2U, true, false};
        g_ui.openTavernModal("BACKPACK & VAULT", body, sunkpint::UiColors::kGold, labels, enabled, 2U);
        return;
    }
    const sunkpint::GearItem* item = g_vault.backpackAt(g_bagCursor);
    char stats[96]; sunkpint::GearVault::formatItemStats(*item, stats, sizeof(stats));
    std::snprintf(body, sizeof(body),
                  "SATCHEL %u/%u | TRUNK %u/%u | SCRAP: %u\n\nITEM %u/%u: %s\n%s",
                  static_cast<unsigned>(count), static_cast<unsigned>(g_vault.satchelCapacity()),
                  static_cast<unsigned>(g_vault.footlockerCount()), static_cast<unsigned>(g_vault.trunkCapacity()),
                  static_cast<unsigned>(g_vault.scrap()), static_cast<unsigned>(g_bagCursor + 1U),
                  static_cast<unsigned>(count), item->name, stats);
    const char* labels[3] = {"EQUIP", "SALVAGE", (count > 1U) ? "NEXT >" : "EQUIPPED >"};
    const bool enabled[3] = {true, true, true};
    g_ui.openTavernModal("BACKPACK & VAULT", body, sunkpint::UiColors::kGold, labels, enabled, 3U);
}

void openTavernScreen(uint8_t slotIdx) {
    g_activeTavernModal = static_cast<int8_t>(slotIdx);
    char body[420];
    if (slotIdx == 0U) {
        g_tavern.formatBountyBody(body, sizeof(body));
        const char* labels[3] = {g_tavern.isBountyComplete() ? "CLAIM GOLD" : "PESTS", "DELVER", "CHESTS"};
        const bool enabled[3] = {true, true, true};
        g_ui.openTavernModal("BOUNTY BOARD", body, sunkpint::UiColors::kGold, labels, enabled, 3U);
    } else if (slotIdx == 1U) {
        const uint8_t sur = g_shame.state().shopSurchargePct;
        const bool hh     = isHappyHourNow();
        const uint32_t g  = g_vault.totalGold();
        g_tavern.formatShopBody(body, sizeof(body), sur, hh);
        char l0[24], l1[24], l2[24];
        const uint32_t p0 = sunkpint::TavernHub::shopItemPrice(0, sur, hh);
        const uint32_t p1 = sunkpint::TavernHub::shopItemPrice(1, sur, hh);
        const uint32_t p2 = sunkpint::TavernHub::shopItemPrice(2, sur, hh);
        std::snprintf(l0, sizeof(l0), "STEW %luG", static_cast<unsigned long>(p0));
        std::snprintf(l1, sizeof(l1), "TORCH %luG", static_cast<unsigned long>(p1));
        std::snprintf(l2, sizeof(l2), "FORGE %luG", static_cast<unsigned long>(p2));
        const char* labels[3] = {l0, l1, l2};
        const bool enabled[3] = {(g_room.entityCount > 0U && g_room.entities[0].hp < maxHpForActiveClass()) && g >= p0,
                                 (g_torchFuel < maxTorchFuel()) && g >= p1, (g_tavern.forgeBonusDmg() < 3U) && g >= p2};
        g_ui.openTavernModal("FORGE & BREW", body, sunkpint::UiColors::kEmerald, labels, enabled, 3U);
    } else {
        g_tavern.formatGossipBody(body, sizeof(body));
        const char* labels[3] = {"VAULT / GAMBLE", "MISCHIEF", "RENOS & RIP"};
        const bool enabled[3] = {true, true, true};
        g_ui.openTavernModal("TAVERN GOSSIP", body, sunkpint::UiColors::kArcane, labels, enabled, 3U);
    }
}

void triggerRandomEncounter() {
    disarmCardSelection(true);
    g_activeEncounter = &sunkpint::ExplorationEngine::pickEncounter(makeSeed());
    sunkpint::ExplorationEngine::shuffleChoiceOrder(g_encChoiceOrder, makeSeed());
    g_ui.openEncounterModal(*g_activeEncounter, g_encChoiceOrder, d20BonusForActiveClass());
    if (g_audioReady) g_audio.playTone(520, 45);
}

void breachToNextRoom(bool allowEncounter) {
    bool hitBreakTavern = false;
    const uint8_t maxRooms = (g_dailySeed.roomsPerFloor >= sunkpint::kRoomsPerFloor) ? g_dailySeed.roomsPerFloor : sunkpint::kRoomsPerFloor;
    if (g_roomNum >= maxRooms) {
        const uint8_t clearedFloor = g_floorNum;
        ++g_floorNum; g_roomNum = 1U; g_floorCatAdopted = false;
        g_tavern.accrueBarTabInterest();
        if (g_inContinuedDive) ++g_reDiveDepth;
        g_shame.pardonOnFloorClear();
        hitBreakTavern = !g_inContinuedDive && sunkpint::ExplorationEngine::isBreakTavernAfterFloor(clearedFloor, g_dailySeed.tavernInterval);
    } else {
        ++g_roomNum;
    }

    if (g_torchFuel > 1U) --g_torchFuel;
    g_tavern.recordBountyProgress(sunkpint::BountyKind::kBreachRoom, 1U);
    refreshTavernDockUi();
    setDungeonAp(maxApForActiveClass());
    buildProceduralRoom(false);
    scheduleHeroSave();

    if (hitBreakTavern) {
        g_ui.setMode(sunkpint::ShellMode::kTavern); applyShellModeHooks(sunkpint::ShellMode::kTavern);
        g_ui.setInspectorText("WAYSTATION TAVERN", "Rest, shop & bank before descending!");
        if (g_audioReady) g_audio.playTestChime();
        return;
    }
    servicePendingMischiefHazard();
    if (allowEncounter && g_ui.mode() == sunkpint::ShellMode::kDungeon && ((makeSeed() % 100U) < 65U)) triggerRandomEncounter();
}

void syncActiveClassToUi() {
    const uint8_t total = g_gameData.classCount();
    if (total == 0U || g_activeClassIdx >= total) g_activeClassIdx = 0U;
    const sunkpint::ClassDef* cls = g_gameData.classAt(g_activeClassIdx);
    g_vault.resetCharacter(cls ? cls->startGold : 50U);
    g_shame.resetRunStrikesOnly();
    g_tavern.resetRunStateKeepCampaign();
    g_inContinuedDive = false; g_reDiveDepth = 0; g_trophyEarnedThisDive = false;
    initRunDeckForClass();
    g_currentAp = maxApForActiveClass();
    buildProceduralRoom(true);
    rebuildDungeonHand();
    if (g_displayReady) { g_ui.setActiveClass(cls, g_activeClassIdx, total); refreshTavernDockUi(); refreshTopBar(); }
}

void triggerDreamWakeUpReset() {
    g_tavern.recordDreamReset();
    g_shame.reset();
    g_tavern.reset();
    g_vault.resetCharacter(50U);
    g_trophies = 0U;
    g_inContinuedDive = false; g_reDiveDepth = 0; g_reDiveUsedToday = false; g_trophyEarnedThisDive = false;
    g_activeClassIdx = 0U;
    syncActiveClassToUi();
    saveHeroNow();
    g_ui.setInspectorText("IT WAS ALL A DREAM", "You wake up at the bar. Clean slate & fresh run!");
    if (g_audioReady) g_audio.playTestChime();
}

bool restoreHeroFromSave() {
    if (!g_fsMounted) return false;
    sunkpint::HeroSaveSnapshot* snap = allocSaveSnapshot();
    if (snap == nullptr) return false;
    if (!sunkpint::SaveManager::load(g_storage, *snap)) { std::free(snap); g_heroSaveExists = false; return false; }

    g_heroSaveExists = true;
    restoreClassFromId(snap->classId);
    g_vault.restoreState(snap->carriedGold, snap->vaultedGold, snap->equipped, snap->backpack, snap->backpackCount, snap->footlocker, snap->footlockerCount);
    g_vault.setScrap(snap->scrap); g_vault.setStorageTiers(snap->satchelTier, snap->trunkTier); g_vault.setQuickBelt(snap->quickBelt);
    g_shame.restoreState(snap->shame);
    g_shame.setDeadClassMask(snap->deadClassMask);
    g_shame.restoreCemetery(snap->cemetery, snap->cemeteryCount);
    g_tavern.reset();
    g_tavern.restoreState(snap->activeBounty, snap->bountyProgress, snap->forgeBonusDmg);
    g_tavern.setRenovationMask(snap->renovationMask);
    g_tavern.setStats(snap->stats);
    g_tavern.setBarTabDebt(snap->barTabDebt); g_tavern.setActiveFlight(snap->activeFlight);
    g_tavern.setActiveBarBet(snap->activeBarBet); g_tavern.setWheelSpinDay(snap->wheelSpinDay);

    g_runDeckCount = 0;
    for (uint8_t i = 0; i < snap->runDeckCount && i < sunkpint::kMaxRunDeckSize; ++i)
        if (const sunkpint::CardDef* c = g_gameData.findCardById(snap->runDeckIds[i])) g_runDeck[g_runDeckCount++] = c;
    if (g_runDeckCount == 0U) initRunDeckForClass();

    g_floorNum = (snap->floorNum >= 1U) ? snap->floorNum : 1U;
    g_roomNum  = (snap->roomNum >= 1U && snap->roomNum <= sunkpint::kRoomsPerFloor) ? snap->roomNum : 1U;
    g_torchFuel = (snap->torchFuel >= 1U) ? snap->torchFuel : 6U;
    g_heroWakeHp = snap->heroWakeHp; g_trophies = snap->trophies;
    g_reDiveDayStamp = snap->reDiveDayStamp; g_reDiveUsedToday = snap->reDiveUsedToday;
    g_inContinuedDive = snap->inContinuedDive; g_reDiveDepth = snap->reDiveDepth;
    g_trophyEarnedThisDive = snap->trophyEarnedThisDive;
    const uint16_t savedHp = snap->heroHp;
    std::free(snap);

    syncDailyReDiveState();
    g_currentAp = maxApForActiveClass();
    buildProceduralRoom(false, savedHp);
    rebuildDungeonHand();
    if (g_displayReady) {
        g_ui.setActiveClass(g_gameData.classAt(g_activeClassIdx), g_activeClassIdx, g_gameData.classCount());
        refreshTavernDockUi(); refreshTopBar();
    }
    return true;
}

void refreshDiagnosticsPanel() {
    if (!g_displayReady) return;
    g_diag.nodeId = g_nodeId; g_diag.fsMounted = g_fsMounted;
    g_diag.fsUsedKb  = g_fsMounted ? static_cast<uint32_t>(g_storage.usedBytes() / 1024ULL) : 0U;
    g_diag.fsTotalKb = g_fsMounted ? static_cast<uint32_t>(g_storage.totalBytes() / 1024ULL) : 0U;
    g_diag.cfgLoaded = g_cfgLoaded;
    g_diag.classCount = g_gameData.classCount(); g_diag.cardCount = g_gameData.cardCount();
    g_diag.monsterCount = g_gameData.monsterCount(); g_diag.curseCount = g_gameData.curseCount();
    g_diag.rtcPresent = g_rtc.isPresent(); g_diag.audioReady = g_audioReady;
    g_diag.volumePct      = g_audioReady ? g_audio.volume() : g_config.data().volume;
    g_diag.voiceVolumePct = g_audioReady ? g_audio.voiceVolume() : g_config.data().voiceVolume;
    g_diag.muted          = g_audioReady ? g_audio.isMuted() : g_config.data().muted;
    g_diag.tapCount       = g_tapCount;
    const sunkpint::NetStatus& ns = g_net.status();
    std::snprintf(g_diag.netState, sizeof(g_diag.netState), "%s", sunkpint::NetBridge::stateName(ns.state));
    std::snprintf(g_diag.netIp, sizeof(g_diag.netIp), "%s", ns.ipStr);
    g_diag.netRssiDbm = ns.rssiDbm; g_diag.netTxFrames = ns.txFrames; g_diag.netRxFrames = ns.rxFrames;
    g_ui.updateDiagnostics(g_diag);
}

void refreshClockHud() {
    if (!g_displayReady) return;
    if (!g_rtc.isPresent()) { g_ui.updateClockText("NO RTC", true); return; }
    sunkpint::RtcDateTime now{};
    if (!g_rtc.read(now)) { g_ui.updateClockText("RTC ERR", true); return; }
    g_diag.rtcLowBatt = now.voltageLow;
    char clockBuf[16];
    std::snprintf(clockBuf, sizeof(clockBuf), "%02u:%02u:%02u%s",
                  static_cast<unsigned>(now.hour), static_cast<unsigned>(now.minute),
                  static_cast<unsigned>(now.second), now.voltageLow ? "!" : "");
    g_ui.updateClockText(clockBuf, now.voltageLow);
}

void reloadAllFromFs(bool forceReseed) {
    g_configSavePending = false; g_heroSavePending = false; g_worldSavePending = false;
    g_walkPath.clear(); if (g_audioReady) g_audio.stop();
    g_storage.end(); g_fsMounted = g_storage.begin();
    g_cfgLoaded = g_config.load(g_storage); g_dataLoaded = g_gameData.load(g_storage, forceReseed);
    g_vault.loadTables(g_storage, forceReseed);
    restoreClassFromConfig(); applyConfigBrightness(); applyConfigAudio(); applyConfigGemini(); syncDailyApiQuota();
    if (!restoreHeroFromSave()) syncActiveClassToUi();
    g_ui.setMasterMode(g_config.isMaster());
    if (g_config.isMaster()) { g_master.loadWorldState(g_storage); g_dailySeed = g_master.buildDailySeedPayload(); g_dailySeedPublished = false; refreshMasterWarRoomUi(); }
    if (g_netReady) g_net.reconnect();
    refreshDiagnosticsPanel();
}

void applyShellModeHooks(sunkpint::ShellMode mode) {
    g_walkPath.clear(); disarmCardSelection(true);
    const bool inDungeon = (mode == sunkpint::ShellMode::kDungeon);
    setDungeonAp(maxApForActiveClass());
    if (inDungeon) g_coop.syncAlliesToRoom(g_room, g_floorNum, g_roomNum, g_partyDelveMode);
    refreshIsoHighlights(); refreshDungeonHud();
    if (g_isoReady) { g_iso.setVisible(inDungeon); if (inDungeon) g_iso.render(g_room); }
    if (!inDungeon && g_config.isMaster()) refreshMasterWarRoomUi();
}

void triggerHeroKnockout() {
    disarmCardSelection(true);
    const bool greedyKo = g_inContinuedDive;
    if (greedyKo) {
        if (g_trophyEarnedThisDive && g_trophies > 0U) --g_trophies;
        g_vault.applyGreedPenalty(kGreedVaultLossPct);
        g_inContinuedDive = false; g_reDiveDepth = 0; g_trophyEarnedThisDive = false;
    }
    const sunkpint::ClassDef* cls = g_gameData.classAt(g_activeClassIdx);
    const sunkpint::KnockoutReport rep = g_shame.applyKnockout(
        maxHpForActiveClass(), g_vault, g_gameData, makeSeed(),
        g_activeClassIdx, cls ? cls->name : "Hero", g_floorNum, greedyKo, g_gameData.classCount()
    );
    g_tavern.setActiveFlight(sunkpint::DrinkFlight::kNone);
    g_tavern.setActiveBarBet(sunkpint::BarBetKind::kNone);
    g_heroWakeHp = rep.wakeHp;

    if (rep.classStruckOut && !rep.allClassesFallen) {
        const uint8_t total = g_gameData.classCount();
        for (uint8_t step = 1U; step < total; ++step) {
            const uint8_t cand = static_cast<uint8_t>((g_activeClassIdx + step) % total);
            if (!g_shame.isClassDead(cand)) { g_activeClassIdx = cand; break; }
        }
    }

    buildProceduralRoom(true); rebuildDungeonHand();
    if (g_displayReady) g_ui.setActiveClass(g_gameData.classAt(g_activeClassIdx), g_activeClassIdx, g_gameData.classCount());
    g_ui.setMode(sunkpint::ShellMode::kTavern); applyShellModeHooks(sunkpint::ShellMode::kTavern);
    refreshTavernDockUi(); refreshTopBar(); scheduleHeroSave();
    const uint32_t cost = g_shame.penanceCost();
    const bool showWake = rep.classStruckOut || rep.allClassesFallen;
    g_ui.openShameModal(greedyKo && !rep.classStruckOut ? "GREED PENALTY KO!" : rep.headline,
                        rep.summary, cost, g_vault.totalGold() >= cost, showWake);
    if (g_audioReady) g_audio.playTromboneFail();
}

void triggerClassUltimate() {
    if (g_combatState.liquidCourage < 100U) return;
    const sunkpint::CardCastResult res = sunkpint::CombatEngine::resolveClassUltimate(g_room, g_combatState);
    if (!res.success) return;

    g_vault.addCarriedGold(res.goldEarned); g_tavern.recordGoldEarned(res.goldEarned);
    if (res.apGained > 0U) setDungeonAp(static_cast<uint8_t>(g_currentAp + res.apGained));
    if (res.kills > 0U) { g_tavern.recordKill(res.kills); g_tavern.recordBountyProgress(sunkpint::BountyKind::kSlayFoes, res.kills); refreshTavernDockUi(); scheduleHeroSave(); }

    g_iso.showPopup(res.focusCol, res.focusRow, "ULTIMATE!", sunkpint::UiColors::kGold);
    g_iso.triggerShake();
    g_ui.setInspectorText(sunkpint::CombatEngine::ultimateName(g_combatState.classPerk), res.summary);
    if (g_audioReady) g_audio.playNat20Fanfare();

    handleRoomClearedAfterAttack();
    refreshTopBar(); refreshIsoHighlights(); refreshDungeonHud();
    if (g_isoReady) g_iso.render(g_room);
}

bool castCardAt(uint8_t slotIdx, uint8_t targetCol, uint8_t targetRow) {
    if (slotIdx >= sunkpint::kStarterDeckSize) return false;
    const sunkpint::CardDef* card = g_activeHand[slotIdx];
    if (card == nullptr || card->kind == sunkpint::CardKind::kCurse || g_currentAp < card->apCost) return false;

    g_combatState.carriedGoldRef = g_vault.carriedGold();
    const sunkpint::CardCastResult res = sunkpint::CombatEngine::resolveCard(g_room, g_combatState, *card, targetCol, targetRow);
    if (!res.success) { g_ui.setInspectorText("OUT OF RANGE", res.summary); if (g_audioReady) g_audio.playTone(230, 45); return false; }

    const uint8_t permDmg = permanentBonusDmg();
    if (g_combatState.bonusDamage < permDmg) g_combatState.bonusDamage = permDmg;

    disarmCardSelection(true);
    uint32_t goldGain = res.goldEarned;
    if (isHappyHourNow()) {
        goldGain = (goldGain * 110U) / 100U;
        if (g_tavern.hasRenovation(sunkpint::TavernRenoKind::kGildedTap)) goldGain += 15U;
    }
    if (g_tavern.activeBarBet() != sunkpint::BarBetKind::kNone) goldGain *= 2U;
    g_vault.addCarriedGold(goldGain); g_tavern.recordGoldEarned(goldGain);

    setDungeonAp(static_cast<uint8_t>(g_currentAp - card->apCost + res.apGained));
    g_ui.animateCardPlay(slotIdx, true);
    cycleHandSlot(slotIdx);

    if (res.kills > 0U) { g_tavern.recordKill(res.kills); g_tavern.recordBountyProgress(sunkpint::BountyKind::kSlayFoes, res.kills); refreshTavernDockUi(); scheduleHeroSave(); }

    if (g_isoReady) {
        if (res.boozeBlast || res.kegExploded || card->aoe) g_iso.showPopup(res.focusCol, res.focusRow, "SPLASH!", 0xFF8C24);
        else if (card->knockback)                          g_iso.showPopup(res.focusCol, res.focusRow, "PUSH!", sunkpint::UiColors::kArcane);
        else if (res.kills > 0U || card->power >= 5U)      g_iso.showPopup(res.focusCol, res.focusRow, "CRIT!", sunkpint::UiColors::kCrimson);
    }

    if (!g_roomClearedRewarded && sunkpint::CombatEngine::isRoomCleared(g_room)) {
        handleRoomClearedAfterAttack();
    } else {
        g_ui.setInspectorText(card->name, res.summary);
        if (g_audioReady) {
            if (res.boozeBlast || res.kegExploded) g_audio.playBoozeBlast();
            else if (res.pitKill)                  g_audio.playPitKillStinger();
            else                                   g_audio.playTone(res.kills > 0U ? 880 : 720, 65);
        }
    }

    refreshTopBar(); refreshIsoHighlights(); refreshDungeonHud();
    if (g_isoReady) g_iso.render(g_room);
    return true;
}

void executeHeroStep(uint8_t col, uint8_t row) {
    if (g_room.entityCount == 0U) return;
    sunkpint::IsoEntity& hero = g_room.entities[0];
    hero.col = col; hero.row = row;
    sunkpint::IsoRenderer::updateFogOfWar(g_room, hero.col, hero.row);
    const sunkpint::IsoTileType tile = g_room.tiles[row][col];
    if (tile == sunkpint::IsoTileType::kTrap) {
        g_walkPath.clear();
        if (hero.hp <= 2U) { triggerHeroKnockout(); return; }
        hero.hp = static_cast<uint16_t>(hero.hp - 2U);
        refreshTopBar(); g_iso.showPopup(col, row, "-2 HP!", sunkpint::UiColors::kCrimson); g_iso.triggerShake();
    } else if (tile == sunkpint::IsoTileType::kWetFloor && g_combatState.classPerk == sunkpint::HeroClassPerk::kFeralJanitor) {
        g_iso.showPopup(col, row, "MOP GRIP!", sunkpint::UiColors::kEmerald);
    } else if (g_audioReady) g_audio.playTone(540, 25);
    refreshIsoHighlights(); refreshDungeonHud();
    if (g_isoReady) g_iso.render(g_room);
}

void serviceHeroWalk(uint32_t now) {
    if (!g_walkPath.hasNext() || g_ui.mode() != sunkpint::ShellMode::kDungeon) return;
    if (g_ui.isEncounterModalOpen() || g_ui.isCardModalOpen() || g_ui.isShameModalOpen()) { g_walkPath.clear(); return; }
    if (now - g_lastWalkStepMs < kWalkStepIntervalMs) return;
    g_lastWalkStepMs = now;
    const sunkpint::GridCoord step = g_walkPath.steps[g_walkPath.cursor++];
    executeHeroStep(step.col, step.row);
}

void serviceLowHpHeartbeat(uint32_t now) {
    if (!g_audioReady || g_ui.mode() != sunkpint::ShellMode::kDungeon || !sunkpint::CombatEngine::isHoldMyBeerActive(g_room)) return;
    if (now - g_lastLowHpPulseMs < kLowHpPulseIntervalMs) return;
    g_lastLowHpPulseMs = now;
    g_audio.playHeartbeatPulse();
}

void onIsoTileTapped(uint8_t col, uint8_t row, void*) {
    ++g_tapCount;
    g_walkPath.clear();
    g_room.selectedCol = static_cast<int8_t>(col);
    g_room.selectedRow = static_cast<int8_t>(row);

    if (g_armedCardSlot >= 0 && g_armedCardSlot < static_cast<int8_t>(sunkpint::kStarterDeckSize)) {
        const sunkpint::CardDef* card = g_activeHand[g_armedCardSlot];
        if (card != nullptr && g_currentAp >= card->apCost &&
            sunkpint::CombatEngine::isValidTarget(g_room, *card, col, row) &&
            castCardAt(static_cast<uint8_t>(g_armedCardSlot), col, row)) {
            refreshDiagnosticsPanel(); return;
        }
        disarmCardSelection(true);
    }

    const sunkpint::IsoVisibility vis = g_room.vis[row][col];
    if (vis == sunkpint::IsoVisibility::kUnseen) { g_ui.setInspectorText("DARKNESS", "Walk closer with your torch."); return; }

    sunkpint::IsoEntity& hero = g_room.entities[0];
    const uint8_t dist  = sunkpint::CombatEngine::manhattan(col, row, hero.col, hero.row);
    const int8_t entIdx = sunkpint::IsoRenderer::findEntityAt(g_room, col, row);

    if (entIdx == 0) {
        if (g_combatState.liquidCourage >= 100U) { triggerClassUltimate(); return; }
        for (uint8_t i = 0; i < sunkpint::kQuickBeltSlots; ++i) {
            const sunkpint::QuickItemKind k = g_vault.consumeQuickItem(i);
            if (k == sunkpint::QuickItemKind::kAlePotion) {
                hero.hp = (hero.hp + 6U > hero.maxHp) ? hero.maxHp : static_cast<uint16_t>(hero.hp + 6U);
                g_iso.showPopup(col, row, "+6 HP!", sunkpint::UiColors::kEmerald);
                if (g_audioReady) g_audio.playTestChime();
                refreshTopBar(); return;
            } else if (k == sunkpint::QuickItemKind::kTorchOil) {
                g_torchFuel = (g_torchFuel + 3U > maxTorchFuel()) ? maxTorchFuel() : static_cast<uint8_t>(g_torchFuel + 3U);
                syncHeroGearStats(); g_iso.showPopup(col, row, "+3 TRC!", sunkpint::UiColors::kGold); return;
            } else if (k == sunkpint::QuickItemKind::kSmokeBomb) {
                g_combatState.block = static_cast<uint8_t>(g_combatState.block + 6U);
                refreshDungeonHud(); g_iso.showPopup(col, row, "+6 BLK!", sunkpint::UiColors::kArcane); return;
            }
        }
        char body[96];
        std::snprintf(body, sizeof(body), "Liquid Courage: %u%%/100%%\n%s",
                      static_cast<unsigned>(g_combatState.liquidCourage),
                      sunkpint::CombatEngine::ultimateName(g_combatState.classPerk));
        g_ui.setInspectorText(hero.name, body);
    } else if (entIdx > 0 && g_room.entities[entIdx].kind == sunkpint::IsoEntityKind::kCat) {
        if (!g_room.catAdopted && g_vault.spendGold(kStrayCatCostG)) {
            g_room.catAdopted = true; g_floorCatAdopted = true;
            g_iso.showPopup(col, row, "MEOW!", sunkpint::UiColors::kGold);
            if (g_audioReady) g_audio.playCatMeow();
            refreshTopBar();
        }
    } else if (entIdx > 0 && vis == sunkpint::IsoVisibility::kLit && g_room.entities[entIdx].kind != sunkpint::IsoEntityKind::kAlly) {
        const sunkpint::IsoEntity& foe = g_room.entities[entIdx];
        char body[128];
        std::snprintf(body, sizeof(body), "HP %u/%u | NEXT: %s (%u)",
                      static_cast<unsigned>(foe.hp), static_cast<unsigned>(foe.maxHp),
                      sunkpint::IsoRenderer::intentName(foe.intent), static_cast<unsigned>(foe.intentVal));
        g_ui.setInspectorText(foe.name, body);
    } else if (dist == 1U && g_room.tiles[row][col] == sunkpint::IsoTileType::kShadyFence) {
        openShadyFenceModal();
    } else if (dist == 1U && g_room.tiles[row][col] == sunkpint::IsoTileType::kChestClosed) {
        if (((makeSeed() % 100U) < 10U) && g_room.entityCount < sunkpint::kIsoMaxEntities) {
            g_room.tiles[row][col] = sunkpint::IsoTileType::kDebris;
            sunkpint::IsoEntity& mim = g_room.entities[g_room.entityCount++];
            mim.kind = sunkpint::IsoEntityKind::kBoss; mim.col = col; mim.row = row;
            mim.maxHp = static_cast<uint16_t>(16U + g_floorNum * 4U); mim.hp = mim.maxHp;
            mim.accentHex = sunkpint::UiColors::kCrimson; mim.alive = true;
            std::snprintf(mim.name, sizeof(mim.name), "Mimic Chest");
            sunkpint::CombatEngine::rollEnemyIntents(g_room, makeSeed());
            g_iso.showPopup(col, row, "MIMIC!", sunkpint::UiColors::kCrimson); g_iso.triggerShake();
            if (g_audioReady) g_audio.playMimicAmbush();
        } else {
            g_room.tiles[row][col] = sunkpint::IsoTileType::kChestOpen;
            g_vault.addCarriedGold(15U); g_tavern.recordGoldEarned(15U);
            g_tavern.recordBountyProgress(sunkpint::BountyKind::kOpenChests, 1U);
            if ((makeSeed() % 100U) < 60U) grantProceduralDrop(false);
            if ((makeSeed() % 100U) < 35U && g_runDeckCount < sunkpint::kMaxRunDeckSize) openCardDraftModal();
            refreshTavernDockUi(); refreshTopBar(); scheduleHeroSave();
            g_iso.showPopup(col, row, "+15G!", sunkpint::UiColors::kGold);
            if (g_audioReady) g_audio.playTone(880, 60);
        }
    } else if (dist == 1U && g_room.tiles[row][col] == sunkpint::IsoTileType::kDoorClosed) {
        g_room.tiles[row][col] = sunkpint::IsoTileType::kDoorOpen;
        g_iso.showPopup(col, row, "OPEN!", sunkpint::UiColors::kGold);
    } else if (dist == 1U && g_room.tiles[row][col] == sunkpint::IsoTileType::kDoorOpen) {
        breachToNextRoom(true); return;
    } else if (sunkpint::ExplorationEngine::findPath(g_room, hero.col, hero.row, col, row, g_walkPath)) {
        g_lastWalkStepMs = millis() - kWalkStepIntervalMs;
    }
    refreshIsoHighlights(); refreshDungeonHud();
    if (g_isoReady) g_iso.render(g_room);
}

void onShellEncounterChoice(uint8_t buttonIdx) {
    ++g_tapCount;
    if (g_activeEncounter == nullptr || g_room.entityCount == 0U || buttonIdx >= sunkpint::kEncounterChoiceCount) return;
    const sunkpint::EncounterOutcome out = sunkpint::ExplorationEngine::resolveChoice(
        *g_activeEncounter, g_encChoiceOrder[buttonIdx], d20BonusForActiveClass(), makeSeed()
    );
    sunkpint::IsoEntity& hero = g_room.entities[0];
    int32_t nextHp = static_cast<int32_t>(hero.hp) + out.hpDelta;
    hero.hp = static_cast<uint16_t>((nextHp < 1) ? 1 : (nextHp > hero.maxHp ? hero.maxHp : nextHp));
    if (out.goldDelta > 0) { g_vault.addCarriedGold(static_cast<uint32_t>(out.goldDelta)); g_tavern.recordGoldEarned(static_cast<uint32_t>(out.goldDelta)); }
    else if (out.goldDelta < 0) g_vault.deductCarriedFlat(static_cast<uint32_t>(-out.goldDelta));
    refreshTopBar(); refreshDungeonHud(); scheduleHeroSave();
    if (g_audioReady) {
        if (out.rawRoll == 20U) g_audio.playNat20Fanfare();
        else if (out.rawRoll == 1U) g_audio.playTromboneFail();
        else g_audio.playTone(out.success ? 780 : 210, 75);
    }
    g_ui.showEncounterOutcome(out);
}

void onShellTavernSlotOpened(uint8_t slotIdx) { ++g_tapCount; openTavernScreen(slotIdx); }

void onShellTavernModalAction(uint8_t actionIdx) {
    ++g_tapCount;
    if (g_activeTavernModal == 0) {
        if (actionIdx == 0U && g_tavern.isBountyComplete()) {
            const uint16_t rew = g_tavern.claimBountyReward();
            g_vault.addCarriedGold(rew); g_tavern.recordGoldEarned(rew);
            if (g_shame.reduceShameByBounty()) rebuildDungeonHand();
            if (g_audioReady) g_audio.playTestChime();
        } else g_tavern.acceptBounty(actionIdx);
        refreshTavernDockUi(); refreshTopBar(); scheduleHeroSave(); openTavernScreen(0U);
    } else if (g_activeTavernModal == 1) {
        const uint32_t price = sunkpint::TavernHub::shopItemPrice(actionIdx, g_shame.state().shopSurchargePct, isHappyHourNow());
        if (!g_vault.spendGold(price)) return;
        if (actionIdx == 0U && g_room.entityCount > 0U) { g_room.entities[0].maxHp = maxHpForActiveClass(); g_room.entities[0].hp = g_room.entities[0].maxHp; g_heroWakeHp = 0U; }
        else if (actionIdx == 1U) { g_torchFuel = maxTorchFuel(); syncHeroGearStats(); }
        else if (actionIdx == 2U && g_tavern.forgeBonusDmg() < 3U) { g_tavern.addForgeBonusDmg(1U); g_combatState.bonusDamage = permanentBonusDmg(); }
        if (g_audioReady) g_audio.playTone(760, 55);
        refreshTavernDockUi(); refreshTopBar(); scheduleHeroSave(); openTavernScreen(1U);
    } else if (g_activeTavernModal == 2) {
        if (actionIdx == 0U) openBackpackModal();
        else if (actionIdx == 1U) openMischiefModal();
        else if (actionIdx == 2U) openRenovationsAndCemeteryModal();
    } else if (g_activeTavernModal == 10) {
        const uint8_t count = g_vault.backpackCount();
        if (count == 0U) {
            if (actionIdx == 0U) { g_vault.upgradeSatchel(); refreshTopBar(); scheduleHeroSave(); openBackpackModal(); }
            else if (actionIdx == 1U) openEquippedModal();
        } else if (actionIdx == 0U) {
            if (g_vault.equipFromBackpack(g_bagCursor)) { syncHeroGearStats(); scheduleHeroSave(); }
            openBackpackModal();
        } else if (actionIdx == 1U) {
            g_vault.salvageFromBackpack(g_bagCursor); scheduleHeroSave(); openBackpackModal();
        } else if (actionIdx == 2U) {
            if (count > 1U) { g_bagCursor = static_cast<uint8_t>((g_bagCursor + 1U) % count); openBackpackModal(); }
            else openEquippedModal();
        }
    } else if (g_activeTavernModal == 13) {
        const auto slot = static_cast<sunkpint::EquipSlot>(g_equipCursor % sunkpint::kEquipSlotCount);
        if (actionIdx == 0U) { if (g_vault.reforgeEquipped(slot)) { syncHeroGearStats(); scheduleHeroSave(); if (g_audioReady) g_audio.playTestChime(); } openEquippedModal(); }
        else if (actionIdx == 1U) { g_equipCursor = static_cast<uint8_t>((g_equipCursor + 1U) % sunkpint::kEquipSlotCount); openEquippedModal(); }
        else if (actionIdx == 2U) openBackpackModal();
    } else if (g_activeTavernModal == 11) {
        if (g_ui.mode() != sunkpint::ShellMode::kTavern || actionIdx > 2U || !g_vault.spendGold(sunkpint::kMischiefCostG)) return;
        MeshProto::MischiefCastPayload mc{}; mc.srcSeatId = g_config.data().seatId; mc.mischiefKind = actionIdx;
        std::snprintf(mc.senderName, sizeof(mc.senderName), "%.15s", g_config.data().deviceName);
        if (g_netReady && g_net.status().mqttConnected) g_net.publishPayload(MeshProto::MsgType::MISCHIEF_CAST, 0xFFFFFFFF, g_seqNum++, mc, "frames");
        refreshTopBar(); scheduleHeroSave(); openMischiefModal();
    } else if (g_activeTavernModal == 12) {
        if (actionIdx == 0U) {
            g_inContinuedDive = false; g_reDiveDepth = 0; g_trophyEarnedThisDive = false;
            g_ui.closeTavernModal(); g_ui.setMode(sunkpint::ShellMode::kTavern); applyShellModeHooks(sunkpint::ShellMode::kTavern);
            buildProceduralRoom(true); scheduleHeroSave();
        } else if (actionIdx == 1U && !g_reDiveUsedToday) {
            g_reDiveUsedToday = true; g_inContinuedDive = true; g_reDiveDepth = 1U;
            g_ui.closeTavernModal(); breachToNextRoom(false);
        }
    } else if (g_activeTavernModal == 14) {
        g_partyDelveMode = (actionIdx == 1U); g_ui.closeTavernModal();
        g_coop.syncAlliesToRoom(g_room, g_floorNum, g_roomNum, g_partyDelveMode);
        refreshDungeonHud(); if (g_isoReady) g_iso.render(g_room);
        if (g_audioReady) g_audio.playDungeonDitty();
        servicePendingMischiefHazard();
    } else if (g_activeTavernModal == 15) {
        g_ui.closeTavernModal();
        if (actionIdx == 0U && !g_room.fenceUsed && g_vault.spendGold(kFenceBagCostG)) {
            g_room.fenceUsed = true;
            if ((makeSeed() % 100U) < 75U) { grantProceduralDrop(true); if (g_audioReady) g_audio.playNat20Fanfare(); }
            else if (g_audioReady) g_audio.playTromboneFail();
            refreshTopBar(); scheduleHeroSave();
        }
    } else if (g_activeTavernModal == 16) {
        const uint32_t day = currentQuotaDayStamp();
        if (actionIdx == 0U && g_tavern.canSpinWheelToday(day) && g_vault.spendGold(sunkpint::kWheelSpinCostG)) {
            g_tavern.setWheelSpinDay(day);
            const sunkpint::WheelOutcome w = sunkpint::TavernHub::spinWheelOfBadDecisions(makeSeed());
            if (w.goldDelta > 0) { g_vault.addCarriedGold(static_cast<uint32_t>(w.goldDelta)); g_tavern.recordGoldEarned(static_cast<uint32_t>(w.goldDelta)); }
            else if (w.goldDelta < 0) g_vault.deductCarriedFlat(static_cast<uint32_t>(-w.goldDelta));
            if (w.scrapDelta > 0U) g_vault.setScrap(static_cast<uint16_t>(g_vault.scrap() + w.scrapDelta));
            if (w.grantLoot) grantProceduralDrop(false);
            g_ui.setInspectorText("WHEEL SPIN!", w.text);
            if (g_audioReady) g_audio.playTestChime();
        } else if (actionIdx == 1U && g_vault.totalGold() >= sunkpint::kHighLowWagerG) {
            const sunkpint::HighLowResult hl = sunkpint::TavernHub::playHighLowD20(true, makeSeed());
            if (hl.won) { g_vault.addCarriedGold(sunkpint::kHighLowWagerG); g_tavern.recordGoldEarned(sunkpint::kHighLowWagerG); }
            else g_vault.spendGold(sunkpint::kHighLowWagerG);
            g_ui.setInspectorText(hl.won ? "HIGH-LOW WIN!" : "HIGH-LOW LOSS", hl.text);
            if (g_audioReady) g_audio.playTone(hl.won ? 820 : 210, 80);
        } else if (actionIdx == 2U) {
            if (g_tavern.barTabDebt() > 0U) {
                const uint32_t pay = (g_vault.totalGold() >= g_tavern.barTabDebt()) ? g_tavern.barTabDebt() : g_vault.totalGold();
                if (pay > 0U && g_vault.spendGold(pay)) g_tavern.payBarTab(static_cast<uint16_t>(pay));
            } else if (g_tavern.borrowBarTab(50U)) {
                g_vault.addCarriedGold(50U);
            }
        }
        refreshTopBar(); refreshTavernDockUi(); scheduleHeroSave(); openGamblingModal();
    } else if (g_activeTavernModal == 17) {
        if (actionIdx < 3U && g_draftChoices[actionIdx] != nullptr && g_runDeckCount < sunkpint::kMaxRunDeckSize) {
            g_runDeck[g_runDeckCount++] = g_draftChoices[actionIdx];
            g_discardPile[g_discardCount < sunkpint::kMaxRunDeckSize ? g_discardCount++ : 0] = g_draftChoices[actionIdx];
            g_tavern.addGossip("Drafted card: %s!", g_draftChoices[actionIdx]->name);
            scheduleHeroSave();
            if (g_audioReady) g_audio.playNat20Fanfare();
        }
        g_ui.closeTavernModal();
        refreshDungeonHud();
    } else if (g_activeTavernModal == 18) {
        if (actionIdx < sunkpint::kRenoOptionCount && g_tavern.purchaseRenovation(actionIdx, g_trophies)) {
            syncHeroGearStats();
            setDungeonAp(maxApForActiveClass());
            refreshTavernDockUi(); refreshTopBar(); scheduleHeroSave();
            if (g_audioReady) g_audio.playNat20Fanfare();
        }
        openRenovationsAndCemeteryModal();
    }
    refreshDiagnosticsPanel();
}

void onShellShameOpened() {
    ++g_tapCount; char body[260], cem[120];
    g_shame.formatInspectorSummary(body, sizeof(body));
    if (g_shame.cemeteryCount() > 0U) {
        g_shame.formatCemeterySummary(cem, sizeof(cem));
        std::snprintf(body + std::strlen(body), sizeof(body) - std::strlen(body), "\nRIP: %s", cem);
    }
    const uint32_t cost = g_shame.penanceCost();
    const bool allDead  = g_shame.areAllClassesDead(g_gameData.classCount());
    g_ui.openShameModal(allDead ? "ALL FALLEN - WAKE UP" : (g_shame.state().strikes > 0U ? "WALK OF SHAME" : "CLEAN RECORD"),
                        body, cost, g_vault.totalGold() >= cost, allDead);
}

void onShellPayPenance() {
    ++g_tapCount;
    const uint32_t cost = g_shame.penanceCost();
    if (cost == 0U || !g_vault.spendGold(cost)) return;
    g_shame.resetRunStrikesOnly(); g_heroWakeHp = 0U;
    setDungeonAp(maxApForActiveClass()); rebuildDungeonHand(); refreshTavernDockUi(); refreshTopBar(); scheduleHeroSave();
    if (g_audioReady) g_audio.playTestChime();
}

void onShellWakeUpReset() {
    ++g_tapCount;
    triggerDreamWakeUpReset();
}

void onShellDungeonAction() {
    ++g_tapCount; g_walkPath.clear(); disarmCardSelection(true);
    if (isHeroNearTile(sunkpint::IsoTileType::kAleStop)) {
        g_inContinuedDive = false; g_reDiveDepth = 0; g_trophyEarnedThisDive = false;
        g_ui.setMode(sunkpint::ShellMode::kTavern); applyShellModeHooks(sunkpint::ShellMode::kTavern);
        scheduleHeroSave(); if (g_audioReady) g_audio.playTestChime(); return;
    }
    const sunkpint::EnemyTurnResult turn = sunkpint::CombatEngine::resolveEnemyTurn(g_room, g_combatState, makeSeed());
    if (turn.heroKnockedOut) { triggerHeroKnockout(); return; }
    setDungeonAp(maxApForActiveClass()); refreshIsoHighlights(); refreshDungeonHud();
    if (g_isoReady) g_iso.render(g_room);
    g_ui.setInspectorText("ENEMY TURN", turn.summary);
}

void onShellModeChanged(sunkpint::ShellMode newMode) {
    ++g_tapCount; applyShellModeHooks(newMode);
    if (newMode == sunkpint::ShellMode::kDungeon && !g_config.isMaster()) openDelveModeModal();
    else if (g_audioReady) g_audio.playTone(587, 55);
}

void onShellCycleClass() {
    ++g_tapCount; const uint8_t total = g_gameData.classCount(); if (total == 0U) return;
    if (g_shame.areAllClassesDead(total)) {
        onShellShameOpened();
        return;
    }
    for (uint8_t step = 1U; step <= total; ++step) {
        const uint8_t cand = static_cast<uint8_t>((g_activeClassIdx + step) % total);
        if (!g_shame.isClassDead(cand)) {
            g_activeClassIdx = cand;
            syncActiveClassToUi();
            scheduleConfigSave();
            scheduleHeroSave();
            return;
        }
    }
}

void onShellAiGenRequested() {
    ++g_tapCount;
    if (!g_ai.requestDailyPack(g_floorNum, "Tavern")) g_ui.setInspectorText("AI UNAVAILABLE", g_ai.lastStatus());
}

void onShellHearRumorRequested() {
    ++g_tapCount;
    if (!g_voice.speak(g_ai.currentPack().tavernRumor, "Gruff fantasy tavern barkeep", "rumor")) playVoiceErrorWomp();
}

void onShellDockTapped(sunkpint::ShellMode mode, uint8_t slotIdx) {
    ++g_tapCount;
    if (mode == sunkpint::ShellMode::kDungeon) {
        g_armedCardSlot = static_cast<int8_t>(slotIdx);
        refreshIsoHighlights();
        if (g_isoReady) g_iso.render(g_room);
    }
    if (g_audioReady) g_audio.playTone(static_cast<uint16_t>(520U + slotIdx * 70U), 35);
}

void onShellCardPlayed(uint8_t slotIdx) {
    ++g_tapCount;
    if (slotIdx >= sunkpint::kStarterDeckSize || g_activeHand[slotIdx] == nullptr) return;
    uint8_t tCol = g_room.entities[0].col, tRow = g_room.entities[0].row;
    if (g_activeHand[slotIdx]->kind == sunkpint::CardKind::kAttack) {
        const int8_t foeIdx = sunkpint::CombatEngine::findNearestTargetInRange(g_room, *g_activeHand[slotIdx]);
        if (foeIdx > 0) { tCol = g_room.entities[foeIdx].col; tRow = g_room.entities[foeIdx].row; }
    }
    castCardAt(slotIdx, tCol, tRow);
}

void onShellCardDiscarded(uint8_t slotIdx) {
    ++g_tapCount;
    if (slotIdx >= sunkpint::kStarterDeckSize) return;
    disarmCardSelection(true); g_ui.animateCardDiscard(slotIdx, true);
    cycleHandSlot(slotIdx); refreshIsoHighlights(); refreshDungeonHud();
    if (g_isoReady && g_ui.mode() == sunkpint::ShellMode::kDungeon) g_iso.render(g_room);
}

void onShellRoomOrFloorCue(bool isNewFloor) {
    if (!g_audioReady) return;
    if (isNewFloor) g_audio.playDungeonDitty();
    else g_audio.playTone(660, 40);
}

void onShellMuteToggled() {
    if (!g_audioReady) return;
    const bool m = !g_audio.isMuted(); g_audio.setMuted(m); g_config.mutableData().muted = m;
    scheduleConfigSave(); refreshTopBar(); refreshDiagnosticsPanel();
}

void onShellAdjustSfxVol(int8_t d) {
    if (!g_audioReady) return;
    int32_t n = static_cast<int32_t>(g_audio.volume()) + d; n = (n < 0) ? 0 : (n > 100 ? 100 : n);
    g_audio.setVolume(static_cast<uint8_t>(n)); g_config.mutableData().volume = static_cast<uint8_t>(n);
    scheduleConfigSave(); refreshDiagnosticsPanel();
}

void onShellAdjustVoiceVol(int8_t d) {
    if (!g_audioReady) return;
    int32_t n = static_cast<int32_t>(g_audio.voiceVolume()) + d; n = (n < 0) ? 0 : (n > 100 ? 100 : n);
    g_audio.setVoiceVolume(static_cast<uint8_t>(n)); g_config.mutableData().voiceVolume = static_cast<uint8_t>(n);
    scheduleConfigSave(); refreshDiagnosticsPanel();
}

void onShellTestAudio() { if (g_audioReady) g_audio.playTestChime(); }
void onShellReloadFs()  { reloadAllFromFs(false); }

void updateHeartbeatAndTelemetry() {
    MeshProto::HeartbeatPayload hb{};
    hb.role = static_cast<uint8_t>(MeshProto::NodeRole::CROWPANEL_HMI);
    std::snprintf(hb.shortName, MeshProto::SHORT_NAME_LEN, "%s", g_config.isMaster() ? "MSTR" : "PLYR");
    hb.uptimeSec   = millis() / 1000;
    hb.radioTempC  = static_cast<int8_t>(temperatureRead());
    hb.freeHeapKb  = static_cast<uint16_t>(ESP.getFreeHeap() / 1024);
    hb.freePsramKb = static_cast<uint16_t>(ESP.getFreePsram() / 1024);

    MeshProto::Frame frame{}, verified{};
    const size_t wireLen = MeshProto::packFrame(frame, MeshProto::MsgType::HEARTBEAT, g_nodeId, 0xFFFFFFFF, g_seqNum++, hb);
    const bool ok = (wireLen > 0) && MeshProto::validateRawFrame(reinterpret_cast<const uint8_t*>(&frame.header), wireLen, verified);

    if (g_coop.pruneStalePeers(millis()) && g_ui.mode() == sunkpint::ShellMode::kDungeon) {
        g_coop.syncAlliesToRoom(g_room, g_floorNum, g_roomNum, g_partyDelveMode);
        if (g_isoReady) g_iso.render(g_room);
    }

    if (g_config.isMaster()) {
        serviceMasterDailyRollover();
        if (g_master.pruneStaleSeats(millis())) scheduleWorldSave();
        const MeshProto::WorldStatePayload ws = g_master.buildWorldStatePayload();
        if (g_netReady && g_net.status().mqttConnected)
            g_net.publishPayload(MeshProto::MsgType::WORLD_STATE, 0xFFFFFFFF, g_seqNum++, ws, "frames");
        refreshMasterWarRoomUi();
    } else if (ok && g_netReady && g_net.status().mqttConnected) {
        g_net.publishRawFrame(reinterpret_cast<const uint8_t*>(&frame.header), wireLen, "frames");
        MeshProto::PlayerStatusPayload ps{};
        const sunkpint::ClassDef* cls = g_gameData.classAt(g_activeClassIdx);
        const bool inDungeon = (g_ui.mode() == sunkpint::ShellMode::kDungeon);
        ps.seatId = (g_config.data().seatId >= 1U && g_config.data().seatId <= 8U) ? g_config.data().seatId : 1U;
        ps.floorNum = inDungeon ? g_floorNum : 0U; ps.roomNum = g_roomNum; ps.strikes = g_shame.state().strikes;
        ps.maxHp = maxHpForActiveClass(); ps.hp = (g_room.entityCount > 0U) ? g_room.entities[0].hp : ps.maxHp;
        ps.totalGold = g_vault.totalGold();
        ps.flags = (inDungeon ? sunkpint::kPlayerFlagInDungeon : 0U) |
                   (g_shame.state().dunceCap ? sunkpint::kPlayerFlagDunceCap : 0U) |
                   (g_partyDelveMode ? sunkpint::kPlayerFlagPartyDelve : 0U);
        ps.heroCol = (g_room.entityCount > 0U) ? g_room.entities[0].col : 0U;
        ps.heroRow = (g_room.entityCount > 0U) ? g_room.entities[0].row : 1U;
        std::snprintf(ps.heroName, sizeof(ps.heroName), "%.15s", (cls != nullptr) ? cls->name : "Hero");
        g_net.publishPayload(MeshProto::MsgType::PLAYER_STATUS, 0xFFFFFFFF, g_seqNum++, ps, "frames");
    }

    g_diag.uptimeSec = hb.uptimeSec; g_diag.seqNum = verified.header.seqNum;
    g_diag.crcOk = ok; g_diag.freeHeapKb = hb.freeHeapKb; g_diag.freePsramKb = hb.freePsramKb;
    if (g_ui.isDiagnosticsOpen()) refreshDiagnosticsPanel();
    refreshSplashFooterStatus();
    Serial.printf("[CrowPanel 5.0] Node=0x%08lX | Role=%s | Seq=%u | NET=%s | PSRAM=%uKB\n",
                  static_cast<unsigned long>(g_nodeId), g_config.roleName(),
                  verified.header.seqNum, sunkpint::NetBridge::stateName(g_net.status().state), hb.freePsramKb);
}

bool startsWithIgnoreCase(const char* s, const char* p) {
    while (*p != '\0') { if (*s == '\0' || std::tolower(static_cast<unsigned char>(*s)) != std::tolower(static_cast<unsigned char>(*p))) return false; ++s; ++p; }
    return true;
}

const char* skipSpaces(const char* p) { while (*p != '\0' && std::isspace(static_cast<unsigned char>(*p))) ++p; return p; }

void handleSerialCommand(char* line) {
    while (*line != '\0' && std::isspace(static_cast<unsigned char>(*line))) ++line;
    size_t len = std::strlen(line);
    while (len > 0 && std::isspace(static_cast<unsigned char>(line[len - 1]))) line[--len] = '\0';
    if (len == 0) return;

    if (startsWithIgnoreCase(line, "PORTAL") && line[6] == '\0') {
        if (g_net.status().portalActive) g_net.stopPortal();
        else g_net.startPortal();
        refreshDiagnosticsPanel();
        return;
    }
    if (startsWithIgnoreCase(line, "WIFI") && (line[4] == '\0' || std::isspace(static_cast<unsigned char>(*line)))) {
        const char* arg = skipSpaces(line + 4);
        if (*arg == '\0') { g_net.logStatus(); return; }
        const char* sp = std::strchr(arg, ' ');
        sunkpint::AppConfigData& d = g_config.mutableData();
        if (sp != nullptr) {
            const size_t sLen = static_cast<size_t>(sp - arg);
            std::snprintf(d.wifiSsid, sizeof(d.wifiSsid), "%.*s", static_cast<int>(sLen), arg);
            std::snprintf(d.wifiPass, sizeof(d.wifiPass), "%s", skipSpaces(sp + 1));
        } else {
            std::snprintf(d.wifiSsid, sizeof(d.wifiSsid), "%s", arg);
            d.wifiPass[0] = '\0';
        }
        const bool saved = g_fsMounted && g_config.save(g_storage);
        Serial.printf("[WIFI] Set SSID='%s' -> /config.ini %s\n", d.wifiSsid, saved ? "SAVED" : "RAM ONLY");
        g_net.reconnect();
        refreshDiagnosticsPanel();
        return;
    }
    if (startsWithIgnoreCase(line, "MQTT") && (line[4] == '\0' || std::isspace(static_cast<unsigned char>(*line)))) {
        const char* arg = skipSpaces(line + 4);
        if (*arg == '\0') { g_net.logStatus(); return; }
        const char* sp = std::strchr(arg, ' ');
        sunkpint::AppConfigData& d = g_config.mutableData();
        if (sp != nullptr) {
            const size_t hLen = static_cast<size_t>(sp - arg);
            std::snprintf(d.mqttHost, sizeof(d.mqttHost), "%.*s", static_cast<int>(hLen), arg);
            const unsigned long p = std::strtoul(skipSpaces(sp + 1), nullptr, 10);
            if (p >= 1UL && p <= 65535UL) d.mqttPort = static_cast<uint16_t>(p);
        } else {
            std::snprintf(d.mqttHost, sizeof(d.mqttHost), "%s", arg);
        }
        const bool saved = g_fsMounted && g_config.save(g_storage);
        Serial.printf("[MQTT] Set Host='%s:%u' -> /config.ini %s\n", d.mqttHost, static_cast<unsigned>(d.mqttPort), saved ? "SAVED" : "RAM ONLY");
        g_net.reconnect();
        refreshDiagnosticsPanel();
        return;
    }

    if (startsWithIgnoreCase(line, "WAKEUP") && line[6] == '\0') { triggerDreamWakeUpReset(); return; }
    if (startsWithIgnoreCase(line, "ULT") && line[3] == '\0')    { g_combatState.liquidCourage = 100U; triggerClassUltimate(); return; }
    if (startsWithIgnoreCase(line, "RESEED") && line[6] == '\0') { reloadAllFromFs(true); return; }
    if (startsWithIgnoreCase(line, "DRAFT") && line[5] == '\0')  { openCardDraftModal(); return; }
    if (startsWithIgnoreCase(line, "GAMBLE") && line[6] == '\0') { openGamblingModal(); return; }
    if (startsWithIgnoreCase(line, "BELT") && line[4] == '\0')   { g_vault.addQuickItem(sunkpint::QuickItemKind::kAlePotion); return; }
    if (startsWithIgnoreCase(line, "REST") && line[4] == '\0')   { shortRestShuffle(); refreshDungeonHud(); return; }
    if (startsWithIgnoreCase(line, "LOOT") && line[4] == '\0')   { grantProceduralDrop(false); refreshTopBar(); return; }
    if (startsWithIgnoreCase(line, "SAVE") && line[4] == '\0')   { saveHeroNow(); return; }
    if (startsWithIgnoreCase(line, "WIPE") && line[4] == '\0')   { sunkpint::SaveManager::wipe(g_storage); syncActiveClassToUi(); return; }
    Serial.println("[CLI] PORTAL | WIFI <ssid> <pass> | MQTT <host> <port> | WAKEUP | ULT | RESEED | DRAFT | GAMBLE | BELT | REST | LOOT | SAVE | WIPE");
}

void pollSerialCli() {
    while (Serial.available() > 0) {
        const char ch = static_cast<char>(Serial.read());
        if (ch == '\r' || ch == '\n') { if (g_serialCmdLen > 0) { g_serialCmdBuf[g_serialCmdLen] = '\0'; handleSerialCommand(g_serialCmdBuf); g_serialCmdLen = 0; } }
        else if (g_serialCmdLen + 1 < kSerialCmdBufSize) g_serialCmdBuf[g_serialCmdLen++] = ch;
    }
}

}  // namespace

void setup() {
    Serial.begin(115200); delay(1000);
    g_nodeId = readEfuseNodeId();
    g_displayReady = DisplayDriver::init();
    g_rtcReady     = g_rtc.begin(true);
    g_fsMounted    = g_storage.begin();
    g_cfgLoaded    = g_config.load(g_storage);
    g_dataLoaded   = g_gameData.load(g_storage, false);
    g_vault.loadTables(g_storage, false);
    g_ai.begin(&g_storage, onAiPackReady, nullptr);
    g_ai.setQuotaGate(consumeApiQuotaGate, nullptr);
    restoreClassFromConfig(); applyConfigBrightness();
    g_audioReady = g_audio.begin(&g_storage, DisplayDriver::setAmpEnabled);
    applyConfigAudio(); g_audio.tick();
    g_voice.begin(&g_audio, &g_storage, onVoiceDone, nullptr);
    g_voice.setQuotaGate(consumeApiQuotaGate, nullptr);
    applyConfigGemini(); syncDailyApiQuota();
    g_netReady = g_net.begin(&g_config, &g_storage, g_nodeId, onNetFrameRx, onNetPortalSaved, nullptr);

    if (g_displayReady) {
        sunkpint::ShellCallbacks cb{};
        cb.onModeChanged = onShellModeChanged; cb.onDockSlotTapped = onShellDockTapped;
        cb.onCardPlayed = onShellCardPlayed; cb.onCardDiscarded = onShellCardDiscarded;
        cb.onDungeonAction = onShellDungeonAction; cb.onEncounterChoice = onShellEncounterChoice;
        cb.onTavernSlotOpened = onShellTavernSlotOpened; cb.onTavernModalAction = onShellTavernModalAction;
        cb.onShameOpened = onShellShameOpened; cb.onPayPenance = onShellPayPenance; cb.onWakeUpReset = onShellWakeUpReset;
        cb.onCycleClass = onShellCycleClass; cb.onAiGenRequested = onShellAiGenRequested;
        cb.onHearRumorRequested = onShellHearRumorRequested; cb.onMuteToggled = onShellMuteToggled;
        cb.onAdjustSfxVol = onShellAdjustSfxVol; cb.onAdjustVoiceVol = onShellAdjustVoiceVol;
        cb.onTestAudio = onShellTestAudio; cb.onReloadFs = onShellReloadFs; cb.onRoomOrFloorCue = onShellRoomOrFloorCue;
        g_ui.init(cb); g_ui.setMasterMode(g_config.isMaster());
        g_isoReady = g_iso.init(g_ui.stageContainer(), onIsoTileTapped, nullptr);
        if (!restoreHeroFromSave()) syncActiveClassToUi();
        if (g_config.isMaster()) { g_master.loadWorldState(g_storage); g_dailySeed = g_master.buildDailySeedPayload(); refreshMasterWarRoomUi(); }
        refreshClockHud(); refreshDiagnosticsPanel(); showTitleSplash();
    }
    updateHeartbeatAndTelemetry();
    Serial.printf("[CrowPanel 5.0] Boot OK (FS=%d, Cfg=%d, Net=%d, Cards=%u, Deck=%u)\n",
                  g_fsMounted ? 1 : 0, g_cfgLoaded ? 1 : 0, g_netReady ? 1 : 0,
                  static_cast<unsigned>(g_gameData.cardCount()), static_cast<unsigned>(g_runDeckCount));
}

void loop() {
    DisplayDriver::tick(); g_audio.tick(); g_net.tick();
    g_ai.tick(isSafeForFlashWrite()); g_voice.tick(isSafeForFlashWrite());
    pollSerialCli();
    const uint32_t now = millis();
    serviceHeroWalk(now); serviceLowHpHeartbeat(now);
    serviceDeferredConfigSave(now); serviceDeferredHeroSave(now); serviceDeferredWorldSave(now);
    if (now - g_lastClockMs >= kClockIntervalMs) { g_lastClockMs = now; refreshClockHud(); }
    if (now - g_lastHeartbeatMs >= kHeartbeatIntervalMs) { g_lastHeartbeatMs = now; updateHeartbeatAndTelemetry(); }
}