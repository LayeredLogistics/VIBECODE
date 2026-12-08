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

constexpr uint32_t kHeartbeatIntervalMs  = 2000;
constexpr uint32_t kClockIntervalMs      = 1000;
constexpr uint32_t kConfigSaveDebounceMs = 2500;
constexpr uint32_t kHeroSaveDebounceMs   = 3000;
constexpr uint32_t kWorldSaveDebounceMs  = 4000;
constexpr uint32_t kWalkStepIntervalMs   = 160;
constexpr uint32_t kLowHpPulseIntervalMs = 4500;
constexpr uint32_t kMsPerDay             = 86400000UL;
constexpr uint8_t  kBaseMaxTorchFuel     = 8;
constexpr uint8_t  kGreedVaultLossPct    = 25;
constexpr uint32_t kFenceBagCostG        = 25;
constexpr uint32_t kStrayCatCostG        = 5;
constexpr size_t   kSerialCmdBufSize     = 160;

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
uint8_t  g_sortModeIdx         = 0;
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

// Goal 7.2c: Leaderboard Trophies & 1-per-day Continued Re-Dive state
uint16_t g_trophies             = 0;
uint32_t g_reDiveDayStamp       = 0;
bool     g_reDiveUsedToday      = false;
bool     g_inContinuedDive      = false;
uint8_t  g_reDiveDepth          = 0;
bool     g_trophyEarnedThisDive = false;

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
const sunkpint::CardDef* g_activeHand[sunkpint::kStarterDeckSize] = {
    nullptr, nullptr, nullptr, nullptr
};

bool g_displayReady = false, g_fsMounted = false, g_cfgLoaded = false;
bool g_dataLoaded = false, g_rtcReady = false, g_audioReady = false;
bool g_isoReady = false, g_netReady = false;

char   g_otaBaseUrl[sunkpint::kOtaUrlMaxLen] = "";
char   g_serialCmdBuf[kSerialCmdBufSize]     = {0};
size_t g_serialCmdLen                        = 0;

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
void applyShellModeHooks(sunkpint::ShellMode mode);
void breachToNextRoom(bool allowEncounter);
void applyIncomingMischief(const MeshProto::MischiefCastPayload& cast);

uint32_t readEfuseNodeId() {
    uint8_t mac[6] = {0};
    esp_efuse_mac_get_default(mac);
    return (static_cast<uint32_t>(mac[2]) << 24) | (static_cast<uint32_t>(mac[3]) << 16) |
           (static_cast<uint32_t>(mac[4]) << 8)  | static_cast<uint32_t>(mac[5]);
}

uint32_t makeSeed() {
    return (micros() ^ (g_nodeId * 2654435761UL) ^ (++g_rngCounter * 2246822519UL)) | 1UL;
}

uint32_t currentQuotaDayStamp() {
    if (g_rtc.isPresent()) {
        sunkpint::RtcDateTime dt{};
        if (g_rtc.read(dt) && !dt.voltageLow && dt.year >= 2024U) {
            return (static_cast<uint32_t>(dt.year) * 10000UL) +
                   (static_cast<uint32_t>(dt.month) * 100UL) +
                   static_cast<uint32_t>(dt.day);
        }
    }
    return 1UL + (millis() / kMsPerDay);
}

void syncDailyReDiveState() {
    const uint32_t stamp = currentQuotaDayStamp();
    if (g_reDiveDayStamp != stamp) {
        g_reDiveDayStamp       = stamp;
        g_reDiveUsedToday      = false;
        g_inContinuedDive      = false;
        g_reDiveDepth          = 0;
        g_trophyEarnedThisDive = false;
        scheduleHeroSave();
    }
}

void publishMasterDailySeed() {
    if (!g_config.isMaster()) return;
    g_dailySeed = g_master.buildDailySeedPayload();
    if (g_netReady && g_net.status().mqttConnected) {
        if (g_net.publishPayload(MeshProto::MsgType::DAILY_SEED, 0xFFFFFFFF, g_seqNum++,
                                 g_dailySeed, "daily", /*retained=*/true)) {
            g_dailySeedPublished = true;
            Serial.printf("[MASTER] Published retained DAILY_SEED (day=%lu, seed=0x%08lX)\n",
                          static_cast<unsigned long>(g_dailySeed.dayStamp),
                          static_cast<unsigned long>(g_dailySeed.dailyWorldSeed));
        }
    }
}

void serviceMasterDailyRollover() {
    if (!g_config.isMaster()) return;
    uint32_t dayStamp = currentQuotaDayStamp();
    uint8_t  hour     = sunkpint::kDefaultRolloverHour;
    uint8_t  minute   = sunkpint::kDefaultRolloverMinute;
    if (g_rtc.isPresent()) {
        sunkpint::RtcDateTime dt{};
        if (g_rtc.read(dt) && !dt.voltageLow) { hour = dt.hour; minute = dt.minute; }
    }
    if (g_master.checkDailyRollover(dayStamp, hour, minute, makeSeed())) {
        g_dailySeedPublished = false;
        publishMasterDailySeed();
        refreshMasterWarRoomUi();
        scheduleWorldSave();
    } else if (!g_dailySeedPublished && g_netReady && g_net.status().mqttConnected) {
        publishMasterDailySeed();
    }
}

void syncDailyApiQuota() {
    const uint32_t stamp = currentQuotaDayStamp();
    if (g_config.syncApiQuotaDay(stamp)) {
        Serial.printf("[AI] Daily API quota reset for day=%lu (0/%u)\n",
                      static_cast<unsigned long>(stamp),
                      static_cast<unsigned>(g_config.data().aiDailyCap));
        scheduleConfigSave();
    }
}

bool consumeApiQuotaGate(void*) {
    syncDailyApiQuota();
    if (!g_config.consumeApiQuota()) {
        Serial.printf("[AI] Daily API cap reached (%u/%u).\n",
                      static_cast<unsigned>(g_config.data().aiUsedToday),
                      static_cast<unsigned>(g_config.data().aiDailyCap));
        return false;
    }
    scheduleConfigSave();
    return true;
}

void applyConfigGemini() {
    const char* key = g_config.effectiveGeminiApiKey();
    g_ai.setApiKey(key);
    g_voice.setApiKey(key);
    if (g_config.data().geminiModel[0] != '\0') g_ai.setModel(g_config.data().geminiModel);
    if (g_config.data().geminiTtsModel[0] != '\0') g_voice.setModel(g_config.data().geminiTtsModel);
}

bool isSafeForFlashWrite() {
    if (g_splash.isActive()) return false;
    if (g_audioReady && g_audio.isPlaying()) return false;
    if (g_displayReady) {
        if (g_ui.mode() != sunkpint::ShellMode::kTavern) return false;
        if (g_ui.isTavernModalOpen() || g_ui.isShameModalOpen() ||
            g_ui.isEncounterModalOpen() || g_ui.isCardModalOpen() ||
            g_ui.isDiagnosticsOpen()) return false;
    }
    return true;
}

void playVoiceErrorWomp() { if (g_audioReady) { g_audio.stop(); g_audio.playTromboneFail(); } }
void onSplashCycled()     { ++g_tapCount; if (g_audioReady) g_audio.playWoodKnock(); }
void onSplashEasterEgg()  { ++g_tapCount; if (g_audioReady) { g_audio.stop(); g_audio.playTromboneFail(); } }

void onSplashEnterGame() {
    ++g_tapCount;
    if (g_audioReady) { g_audio.stop(); g_audio.playTestChime(); }
    refreshTopBar();
    refreshTavernDockUi();
    if (g_config.isMaster()) refreshMasterWarRoomUi();
    refreshDiagnosticsPanel();
}

void showTitleSplash() {
    if (!g_displayReady) return;
    const sunkpint::DailyDirectorPack& pack = g_ai.currentPack();
    sunkpint::TitleSplashContext ctx{};
    ctx.isMaster     = g_config.isMaster();
    ctx.seatId       = g_config.data().seatId;
    ctx.classCount   = g_gameData.classCount();
    ctx.hasSave      = g_heroSaveExists;
    ctx.aiBossName   = pack.bossName;
    ctx.aiFloorTheme = pack.floorTheme;
    ctx.aiRumor      = pack.tavernRumor;

    sunkpint::TitleSplashCallbacks cb{};
    cb.onEnterGame    = onSplashEnterGame;
    cb.onSplashCycled = onSplashCycled;
    cb.onEasterEgg    = onSplashEasterEgg;

    g_splash.show(lv_scr_act(), ctx, cb);
    refreshSplashFooterStatus();
    if (g_audioReady) { g_audio.tick(); g_audio.stop(); g_audio.playSplashFanfare(); }
}

void refreshSplashFooterStatus() {
    if (!g_splash.isActive()) return;
    const sunkpint::NetStatus& ns = g_net.status();
    char line[96];
    if (g_config.isMaster()) {
        std::snprintf(line, sizeof(line), "DESK MASTER SERVER  •  %u CLASSES  •  NET: %s",
                      static_cast<unsigned>(g_gameData.classCount()),
                      sunkpint::NetBridge::stateName(ns.state));
    } else {
        std::snprintf(line, sizeof(line), "PLAYER SEAT %u  •  %s  •  NET: %s",
                      static_cast<unsigned>(g_config.data().seatId),
                      g_heroSaveExists ? "HERO SAVE READY" : "NEW ADVENTURER",
                      sunkpint::NetBridge::stateName(ns.state));
    }
    g_splash.updateStatus(line);
}

void onOtaProgress(const char* stage, uint8_t pct, void*) {
    Serial.printf("[OTA] %3u%% - %s\n", static_cast<unsigned>(pct), stage ? stage : "");
    if (g_displayReady) {
        char body[96];
        std::snprintf(body, sizeof(body), "%u%% | %s", static_cast<unsigned>(pct), stage ? stage : "Working...");
        g_ui.setInspectorText("OTA UPDATE", body);
        DisplayDriver::tick();
    }
}

void onVoiceDone(bool ok, const char* statusMsg, void*) {
    Serial.printf("[VOICE] %s: %s\n", ok ? "OK" : "ERR", statusMsg ? statusMsg : "");
    if (g_displayReady) g_ui.setInspectorText(ok ? "VOICE PLAYING" : "VOICE ERROR", statusMsg ? statusMsg : "");
    if (!ok) playVoiceErrorWomp();
}

void onAiPackReady(const sunkpint::DailyDirectorPack& pack, bool ok, const char* statusMsg, void*) {
    if (!ok) {
        if (g_displayReady) g_ui.setInspectorText("AI DIRECTOR", statusMsg);
        if (g_audioReady) g_audio.playTone(220, 70);
        return;
    }
    g_tavern.addGossip("AI Floor: %s (Boss: %s)", pack.floorTheme, pack.bossName);
    g_tavern.addGossip("Rumor: %s", pack.tavernRumor);
    refreshTavernDockUi();
    if (g_config.isMaster()) {
        g_master.addChronicle("AI: %s | Boss: %s (%u HP)", pack.floorTheme, pack.bossName, static_cast<unsigned>(pack.bossHp));
        refreshMasterWarRoomUi();
    }
    if (g_displayReady) {
        char body[140];
        std::snprintf(body, sizeof(body), "%s\nBoss: %s (%u HP)\n%s",
                      pack.floorTheme, pack.bossName, static_cast<unsigned>(pack.bossHp), pack.tavernRumor);
        g_ui.setInspectorText("AI DIRECTOR READY", body);
    }
    if (pack.tavernRumor[0] != '\0' && (g_voice.hasApiKey() || g_voice.hasCachedSlot("rumor"))) {
        if (!g_voice.speak(pack.tavernRumor, "Gruff fantasy tavern barkeep", "rumor")) playVoiceErrorWomp();
    } else if (g_audioReady) g_audio.playTestChime();
}

sunkpint::HeroSaveSnapshot* allocSaveSnapshot() {
    void* mem = ps_calloc(1, sizeof(sunkpint::HeroSaveSnapshot));
    if (mem == nullptr) mem = std::calloc(1, sizeof(sunkpint::HeroSaveSnapshot));
    if (mem == nullptr) return nullptr;
    auto* snap         = static_cast<sunkpint::HeroSaveSnapshot*>(mem);
    snap->version      = sunkpint::kSaveSchemaVersion;
    snap->activeBounty = -1;
    return snap;
}

void servicePendingMischiefHazard() {
    if (g_ui.mode() != sunkpint::ShellMode::kDungeon) return;
    MeshProto::MischiefCastPayload pending{};
    if (g_coop.popPendingMischief(pending)) applyIncomingMischief(pending);
}

void applyIncomingMischief(const MeshProto::MischiefCastPayload& cast) {
    const uint8_t localSeat = g_config.data().seatId;
    if (cast.dstSeatId != 0U && cast.dstSeatId != localSeat) return;

    if (g_ui.mode() != sunkpint::ShellMode::kDungeon) {
        if (g_coop.queuePendingMischief(cast)) {
            g_tavern.addGossip("Cellar trap armed: %s (%u pending)!",
                               sunkpint::CoopEngine::mischiefName(static_cast<MeshProto::MischiefKind>(cast.mischiefKind)),
                               static_cast<unsigned>(g_coop.pendingMischiefCount()));
            refreshTavernDockUi();
        }
        return;
    }

    const sunkpint::MischiefOutcome out = sunkpint::CoopEngine::applyMischief(g_room, cast, makeSeed());
    if (!out.applied) return;

    g_tavern.addGossip("Mischief: %s (%s)", out.title, cast.senderName[0] ? cast.senderName : "Tavern");
    refreshTavernDockUi();
    g_ui.setInspectorText(out.title, out.summary);
    if (g_isoReady) {
        g_iso.showPopup(out.focusCol, out.focusRow, out.popupText, out.popupColorHex);
        if (out.heroHpDelta < 0) g_iso.triggerShake();
    }
    if (g_audioReady) g_audio.playTone((out.heroHpDelta < 0) ? 200 : 760, 85);
    if (out.heroKnockedOut) { triggerHeroKnockout(); return; }
    refreshTopBar(); refreshIsoHighlights(); refreshDungeonHud();
    if (g_isoReady) g_iso.render(g_room);
    scheduleHeroSave();
}

void onNetFrameRx(const MeshProto::Frame& frame, void*) {
    const auto msgType = static_cast<MeshProto::MsgType>(frame.header.msgType);
    const uint32_t now = millis();

    if (g_config.isMaster()) {
        if (g_master.handleIncomingFrame(frame, now)) { refreshMasterWarRoomUi(); scheduleWorldSave(); }
        if (msgType == MeshProto::MsgType::MISCHIEF_CAST && frame.header.payloadLen >= sizeof(MeshProto::MischiefCastPayload)) {
            MeshProto::MischiefCastPayload mc{}; std::memcpy(&mc, frame.payload, sizeof(mc));
            g_master.addChronicle("%s cast %s!", mc.senderName[0] ? mc.senderName : "Tavern",
                                  sunkpint::CoopEngine::mischiefName(static_cast<MeshProto::MischiefKind>(mc.mischiefKind)));
            refreshMasterWarRoomUi();
        }
    } else {
        if (msgType == MeshProto::MsgType::DAILY_SEED && frame.header.payloadLen >= sizeof(MeshProto::DailySeedPayload)) {
            MeshProto::DailySeedPayload ds{}; std::memcpy(&ds, frame.payload, sizeof(ds));
            if (ds.totalFloors < sunkpint::kMinDailyFloors) ds.totalFloors = sunkpint::kMinDailyFloors;
            if (ds.roomsPerFloor < sunkpint::kRoomsPerFloor) ds.roomsPerFloor = sunkpint::kRoomsPerFloor;
            if (ds.tavernInterval < 1U || ds.tavernInterval > 5U) ds.tavernInterval = 2U;
            const bool changed = (ds.dailyWorldSeed != g_dailySeed.dailyWorldSeed) || (ds.dayStamp != g_dailySeed.dayStamp);
            g_dailySeed = ds;
            if (changed) {
                g_reDiveUsedToday = false; g_inContinuedDive = false; g_reDiveDepth = 0; g_trophyEarnedThisDive = false;
                g_tavern.addGossip("Daily Cellar synced: %u Flrs, Tav/%u!",
                                   static_cast<unsigned>(ds.totalFloors), static_cast<unsigned>(ds.tavernInterval));
                refreshTavernDockUi(); refreshDungeonHud(); scheduleHeroSave();
            }
        } else if (msgType == MeshProto::MsgType::PLAYER_STATUS && frame.header.payloadLen >= sizeof(MeshProto::PlayerStatusPayload)) {
            MeshProto::PlayerStatusPayload ps{}; std::memcpy(&ps, frame.payload, sizeof(ps));
            if (g_coop.updatePeer(ps, g_config.data().seatId, now) && g_ui.mode() == sunkpint::ShellMode::kDungeon) {
                g_coop.syncAlliesToRoom(g_room, g_floorNum, g_roomNum, g_partyDelveMode);
                if (g_isoReady) g_iso.render(g_room);
            }
        } else if (msgType == MeshProto::MsgType::PARTY_ROOM_SYNC && frame.header.payloadLen >= sizeof(MeshProto::PartyRoomSyncPayload)) {
            MeshProto::PartyRoomSyncPayload rs{}; std::memcpy(&rs, frame.payload, sizeof(rs));
            if (g_partyDelveMode && rs.srcSeatId != g_config.data().seatId &&
                g_ui.mode() == sunkpint::ShellMode::kDungeon && sunkpint::CoopEngine::applyRoomSync(g_room, rs)) {
                refreshIsoHighlights(); if (g_isoReady) g_iso.render(g_room);
            }
        } else if (msgType == MeshProto::MsgType::MISCHIEF_CAST && frame.header.payloadLen >= sizeof(MeshProto::MischiefCastPayload)) {
            MeshProto::MischiefCastPayload mc{}; std::memcpy(&mc, frame.payload, sizeof(mc));
            applyIncomingMischief(mc);
        }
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
    return g_shame.effectiveMaxAp((cls != nullptr) ? cls->baseAp : 6U);
}

uint16_t maxHpForActiveClass() {
    const sunkpint::ClassDef* cls = g_gameData.classAt(g_activeClassIdx);
    const int32_t total = ((cls != nullptr) ? cls->baseHp : 24) + g_vault.equippedTotals().bonusHp;
    return (total < 10) ? 10U : static_cast<uint16_t>(total);
}

int8_t d20BonusForActiveClass() {
    const sunkpint::ClassDef* cls = g_gameData.classAt(g_activeClassIdx);
    const int16_t total = ((cls != nullptr) ? cls->d20Bonus : 0) + g_vault.equippedTotals().bonusD20;
    return (total > 12) ? 12 : ((total < -10) ? -10 : static_cast<int8_t>(total));
}

uint8_t maxTorchFuel() {
    const int16_t cap = static_cast<int16_t>(kBaseMaxTorchFuel) + (g_vault.equippedTotals().bonusTorch > 0 ? g_vault.equippedTotals().bonusTorch : 0);
    return (cap > 12) ? 12U : static_cast<uint8_t>(cap);
}

uint8_t permanentBonusDmg() {
    const int16_t dmg = static_cast<int16_t>(g_tavern.forgeBonusDmg()) + g_vault.equippedTotals().bonusDmg;
    return (dmg > 0) ? static_cast<uint8_t>(dmg > 20 ? 20 : dmg) : 0U;
}

uint8_t radiusFromTorchFuel(uint8_t fuel) { return (fuel >= 6U) ? 3U : ((fuel >= 2U) ? 2U : 1U); }

void syncHeroGearStats() {
    const sunkpint::GearStatTotals t = g_vault.equippedTotals();
    if (g_room.entityCount > 0U) {
        const uint16_t newMax = maxHpForActiveClass();
        g_room.entities[0].maxHp = newMax;
        if (g_room.entities[0].hp > newMax) g_room.entities[0].hp = newMax;
    }
    g_combatState.bonusDamage = permanentBonusDmg();
    if (g_ui.mode() == sunkpint::ShellMode::kTavern) g_combatState.block = (t.bonusBlock > 0) ? static_cast<uint8_t>(t.bonusBlock) : 0U;
    const uint8_t tCap = maxTorchFuel();
    if (g_torchFuel > tCap) g_torchFuel = tCap;
    g_torchRadius = radiusFromTorchFuel(g_torchFuel);
    g_room.torchRadius = g_torchRadius;
    refreshTopBar(); refreshDungeonHud();
}

uint8_t equippedSlotCount() {
    uint8_t n = 0;
    for (uint8_t i = 0; i < sunkpint::kEquipSlotCount; ++i)
        if (g_vault.equippedAt(static_cast<sunkpint::EquipSlot>(i)) != nullptr) ++n;
    return n;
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
    snap->shame = g_shame.state();

    for (uint8_t i = 0; i < sunkpint::kEquipSlotCount; ++i) {
        const sunkpint::GearItem* eq = g_vault.equippedAt(static_cast<sunkpint::EquipSlot>(i));
        if (eq != nullptr) snap->equipped[i] = *eq;
    }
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
    if (g_audioReady) {
        g_config.mutableData().muted       = g_audio.isMuted();
        g_config.mutableData().volume      = g_audio.volume();
        g_config.mutableData().voiceVolume = g_audio.voiceVolume();
    }
    g_config.save(g_storage);
}

void serviceDeferredHeroSave(uint32_t now) {
    if (!g_heroSavePending || (now - g_heroSaveRequestMs < kHeroSaveDebounceMs) || !isSafeForFlashWrite()) return;
    g_heroSavePending = false;
    saveHeroNow();
}

void serviceDeferredWorldSave(uint32_t now) {
    if (!g_worldSavePending || !g_config.isMaster() || (now - g_worldSaveRequestMs < kWorldSaveDebounceMs) || !isSafeForFlashWrite()) return;
    g_worldSavePending = false;
    if (g_fsMounted) g_master.saveWorldState(g_storage);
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

void rebuildDungeonHand() {
    g_gameData.getStarterDeck(g_activeClassIdx, g_activeHand);
    if (const sunkpint::CardDef* curse = g_shame.activeCurseCard(g_gameData))
        g_activeHand[sunkpint::kStarterDeckSize - 1U] = curse;
    if (g_displayReady) g_ui.setDungeonHand(g_activeHand, g_currentAp);
}

void refreshDungeonHud() {
    if (!g_displayReady) return;
    const bool isBoss    = sunkpint::ExplorationEngine::isBossRoom(g_room.roomNum);
    const bool hmb       = sunkpint::CombatEngine::isHoldMyBeerActive(g_room);
    const char* modeTag  = g_partyDelveMode ? "PTY" : "SOLO";
    char badge[72];
    if (g_inContinuedDive) {
        std::snprintf(badge, sizeof(badge), "F%u-R%u [%s RDx%u]%s | TRC %u | BLK %u",
                      static_cast<unsigned>(g_room.floorNum), static_cast<unsigned>(g_room.roomNum),
                      modeTag, static_cast<unsigned>(g_reDiveDepth), hmb ? " HMB!" : "",
                      static_cast<unsigned>(g_torchFuel), static_cast<unsigned>(g_combatState.block));
    } else if (g_combatState.block > 0U) {
        std::snprintf(badge, sizeof(badge), "F%u/%u-R%u%s [%s]%s | TRC %u | BLK %u",
                      static_cast<unsigned>(g_room.floorNum), static_cast<unsigned>(g_dailySeed.totalFloors),
                      static_cast<unsigned>(g_room.roomNum), isBoss ? " BOSS" : "", modeTag, hmb ? " HMB!" : "",
                      static_cast<unsigned>(g_torchFuel), static_cast<unsigned>(g_combatState.block));
    } else {
        std::snprintf(badge, sizeof(badge), "F%u/%u-R%u%s [%s]%s | TRC %u/%u",
                      static_cast<unsigned>(g_room.floorNum), static_cast<unsigned>(g_dailySeed.totalFloors),
                      static_cast<unsigned>(g_room.roomNum), isBoss ? " BOSS" : "", modeTag, hmb ? " HMB!" : "",
                      static_cast<unsigned>(g_torchFuel), static_cast<unsigned>(maxTorchFuel()));
    }
    g_ui.setDungeonRoomBadge(badge);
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
                else if (sunkpint::ExplorationEngine::isWalkable(t) ||
                         t == sunkpint::IsoTileType::kDoorClosed || t == sunkpint::IsoTileType::kChestClosed ||
                         t == sunkpint::IsoTileType::kAleStop || t == sunkpint::IsoTileType::kShadyFence ||
                         t == sunkpint::IsoTileType::kScenery)
                    g_room.highlights[r][c] = sunkpint::IsoHighlight::kMove;
            }
        }
    }
}

void refreshTopBar() {
    if (!g_displayReady) return;
    const sunkpint::AppConfigData& cfg = g_config.data();
    const sunkpint::ClassDef* cls      = g_gameData.classAt(g_activeClassIdx);
    const bool hasHero                 = (g_room.entityCount > 0U);
    const uint16_t maxHp               = maxHpForActiveClass();

    sunkpint::TopBarState bar{};
    bar.isMaster = g_config.isMaster();
    bar.seatId   = cfg.seatId;
    std::snprintf(bar.heroName, sizeof(bar.heroName), "%.23s",
                  (cls != nullptr) ? cls->name : (cfg.deviceName[0] ? cfg.deviceName : "Keg-Knight"));
    bar.maxHp = maxHp;
    bar.hp    = hasHero ? (g_room.entities[0].hp > maxHp ? maxHp : g_room.entities[0].hp) : maxHp;
    bar.ap    = g_currentAp;
    bar.maxAp = maxApForActiveClass();
    bar.gold  = g_vault.totalGold();
    bar.muted = g_audioReady ? g_audio.isMuted() : cfg.muted;
    g_ui.updateTopBar(bar);
}

void setDungeonAp(uint8_t newAp) {
    const uint8_t cap = maxApForActiveClass();
    g_currentAp = (newAp > cap) ? cap : newAp;
    if (g_displayReady) { g_ui.setAvailableAp(g_currentAp); refreshTopBar(); }
}

void buildProceduralRoom(bool resetDelve, uint16_t overrideHp = 0U) {
    g_walkPath.clear();
    g_armedCardSlot       = -1;
    g_roomClearedRewarded = false;
    g_combatState.resetForRoom();

    const sunkpint::GearStatTotals t = g_vault.equippedTotals();
    g_combatState.bonusDamage = permanentBonusDmg();
    g_combatState.block       = (t.bonusBlock > 0) ? static_cast<uint8_t>(t.bonusBlock) : 0U;

    const sunkpint::ClassDef* cls = g_gameData.classAt(g_activeClassIdx);
    const uint16_t maxHp = maxHpForActiveClass();
    uint16_t curHp       = (overrideHp > 0U) ? overrideHp
                         : ((g_room.entityCount > 0U && !resetDelve && g_room.entities[0].alive) ? g_room.entities[0].hp
                         : ((g_heroWakeHp > 0U) ? g_heroWakeHp : maxHp));
    if (curHp > maxHp) curHp = maxHp;
    if (resetDelve) { g_floorNum = 1U; g_roomNum = 1U; g_torchFuel = 6U; g_heroWakeHp = 0U; g_floorCatAdopted = false; }
    g_torchRadius = radiusFromTorchFuel(g_torchFuel);

    const uint32_t roomSeed = sunkpint::ExplorationEngine::computeRoomSeed(g_dailySeed.dailyWorldSeed, g_floorNum, g_roomNum);
    sunkpint::ExplorationEngine::generateRoom(
        g_room, g_floorNum, g_roomNum, g_torchRadius,
        (cls != nullptr) ? cls->name : "Keg-Knight", curHp, maxHp, g_gameData, roomSeed
    );
    g_room.catAdopted = g_floorCatAdopted;

    if (g_inContinuedDive && g_reDiveDepth > 0U) {
        uint32_t multPct = 100U;
        const uint8_t steps = (g_reDiveDepth > 6U) ? 6U : g_reDiveDepth;
        for (uint8_t d = 0; d < steps; ++d) multPct = (multPct * 160U) / 100U;
        for (uint8_t i = 1; i < g_room.entityCount; ++i) {
            sunkpint::IsoEntity& e = g_room.entities[i];
            if (!e.alive || e.kind == sunkpint::IsoEntityKind::kAlly || e.kind == sunkpint::IsoEntityKind::kCat) continue;
            const uint32_t scaledMax = (static_cast<uint32_t>(e.maxHp) * multPct) / 100U;
            e.maxHp = (scaledMax > 999U) ? 999U : static_cast<uint16_t>(scaledMax);
            e.hp    = e.maxHp;
        }
    }

    if (g_room.entityCount > 0U) g_room.entities[0].dunceCap = g_shame.state().dunceCap;
    g_coop.syncAlliesToRoom(g_room, g_floorNum, g_roomNum, g_partyDelveMode);
    refreshIsoHighlights(); refreshDungeonHud(); refreshTopBar();
    if (g_isoReady && g_ui.mode() == sunkpint::ShellMode::kDungeon) g_iso.render(g_room);
}

void grantProceduralDrop(bool isBossDrop) {
    const sunkpint::GearItem item = g_vault.rollLoot(g_floorNum, isBossDrop, makeSeed());
    if (!item.valid) return;
    if (g_vault.addToBackpack(item)) g_tavern.addGossip("Looted: %s!", item.name);
    else { g_vault.addCarriedGold(item.goldValue); g_tavern.addGossip("Bag full! Auto-sold %s (+%uG).", item.name, static_cast<unsigned>(item.goldValue)); }
    refreshTavernDockUi(); scheduleHeroSave();
}

void openShadyFenceModal() {
    g_activeTavernModal = 15;
    const bool canBuy = !g_room.fenceUsed && (g_vault.totalGold() >= kFenceBagCostG);
    char body[340];
    std::snprintf(body, sizeof(body),
                  "\"Psst... fell off a goblin cart, pal.\"\n"
                  "MYSTERY BROWN BAG (%luG):\n"
                  "High chance of Rare+ gear or a stash of gold...\n"
                  "or a brick with a mean note inside.\n\n"
                  "Your Gold: %luG",
                  static_cast<unsigned long>(kFenceBagCostG),
                  static_cast<unsigned long>(g_vault.totalGold()));
    const char* labels[3] = {g_room.fenceUsed ? "SOLD OUT" : "BUY BAG 25G", "LEAVE", nullptr};
    const bool enabled[3] = {canBuy, true, false};
    g_ui.openTavernModal("THE SHADY FENCE", body, sunkpint::UiColors::kViolet, labels, enabled, 2U);
}

void openDelveModeModal() {
    g_activeTavernModal = 14;
    char body[420];
    std::snprintf(body, sizeof(body),
                  "CHOOSE YOUR DELVE MODE (F%u-R%u)\n"
                  "ACTIVE PARTY DELVERS: %u  |  ARMED TRAPS: %u\n\n"
                  "DELVE ALONE: Private solo instance of today's cellar.\n"
                  "JOIN PARTY: Sync allies & shared monster HP over MQTT!",
                  static_cast<unsigned>(g_floorNum), static_cast<unsigned>(g_roomNum),
                  static_cast<unsigned>(g_coop.partyDelvingPeerCount()),
                  static_cast<unsigned>(g_coop.pendingMischiefCount()));
    const char* labels[3] = {"DELVE ALONE", "JOIN PARTY", nullptr};
    const bool enabled[3] = {true, true, false};
    g_ui.openTavernModal("DELVE MODE", body, sunkpint::UiColors::kArcane, labels, enabled, 2U);
}

void openFinalBossTrophyModal() {
    syncDailyReDiveState();
    g_activeTavernModal = 12;
    const bool canReDive = !g_reDiveUsedToday;
    char body[420];
    std::snprintf(body, sizeof(body),
                  "FINAL BOSS SLAIN!  |  TROPHIES: %u\n"
                  "You claimed today's Leaderboard Trophy!\n\n"
                  "RETURN TO SURFACE: Bank your glory safely at the Tavern.\n"
                  "KEEP DIVING (1/day): Exponentially harder floors!\n"
                  "WARNING: KO during Re-Dive triggers BRUTAL GREED PENALTY\n"
                  "(Lose Trophy, ALL equipped/bag gear, ALL carried gold, -%u%% Vault!)",
                  static_cast<unsigned>(g_trophies), static_cast<unsigned>(kGreedVaultLossPct));
    const char* labels[3] = {"SURFACE", canReDive ? "KEEP DIVING" : "USED TODAY", nullptr};
    const bool enabled[3] = {true, canReDive, false};
    g_ui.openTavernModal("LEADERBOARD TROPHY!", body, sunkpint::UiColors::kGold, labels, enabled, 2U);
}

void handleFinalBossCleared() {
    syncDailyReDiveState();
    ++g_trophies; g_trophyEarnedThisDive = true;
    g_tavern.addGossip("FINAL BOSS SLAIN! Earned Trophy #%u!", static_cast<unsigned>(g_trophies));
    refreshTavernDockUi(); scheduleHeroSave();
    if (g_audioReady) g_audio.playSplashFanfare();
    openFinalBossTrophyModal();
}

void openMischiefModal() {
    if (g_ui.mode() != sunkpint::ShellMode::kTavern) return;
    g_activeTavernModal = 11;
    const bool canAfford = (g_vault.totalGold() >= sunkpint::kMischiefCostG);
    char body[420];
    std::snprintf(body, sizeof(body),
                  "TAVERN-ONLY MISCHIEF (%luG) | DELVERS: %u | ARMED: %u\n"
                  "Hits active delvers OR persists as a Cellar trap!\n\n"
                  "1) SUDDENLY, BEES!: 4 DMG panic to hero + nearby foes.\n"
                  "2) BUTTERED FLOOR: Greases tiles + 2 DMG slip.\n"
                  "3) MYSTERY MEAT: 50/50 Heal +5 HP or Poison -3 HP.",
                  static_cast<unsigned long>(sunkpint::kMischiefCostG),
                  static_cast<unsigned>(g_coop.delvingPeerCount()),
                  static_cast<unsigned>(g_coop.pendingMischiefCount()));
    const char* labels[3] = {"BEES 15G", "BUTTER 15G", "MEAT 15G"};
    const bool enabled[3] = {canAfford, canAfford, canAfford};
    g_ui.openTavernModal("TAVERN MISCHIEF", body, sunkpint::UiColors::kViolet, labels, enabled, 3U);
}

void openEquippedModal() {
    g_activeTavernModal = 13;
    const auto slot = static_cast<sunkpint::EquipSlot>(g_equipCursor % sunkpint::kEquipSlotCount);
    const sunkpint::GearItem* cur = g_vault.equippedAt(slot);
    const sunkpint::GearStatTotals t = g_vault.equippedTotals();
    char stats[96];
    if (cur != nullptr) sunkpint::GearVault::formatItemStats(*cur, stats, sizeof(stats));
    else std::snprintf(stats, sizeof(stats), "(Empty Slot)");
    char body[420];
    std::snprintf(body, sizeof(body),
                  "LIVE STATS: MaxHP %u | DMG +%u | BLK +%d | d20 %+d | TRC %u\n"
                  "EQUIPPED SLOTS (%u/8)  |  SELECTED: [%u/8 %s]\n\n%s\n%s",
                  static_cast<unsigned>(maxHpForActiveClass()), static_cast<unsigned>(permanentBonusDmg()),
                  static_cast<int>(t.bonusBlock > 0 ? t.bonusBlock : 0), static_cast<int>(d20BonusForActiveClass()),
                  static_cast<unsigned>(maxTorchFuel()), static_cast<unsigned>(equippedSlotCount()),
                  static_cast<unsigned>(g_equipCursor + 1U), sunkpint::GearVault::slotName(slot),
                  (cur != nullptr) ? cur->name : "(Nothing Equipped)", stats);
    const bool canUnequip = (cur != nullptr) && (g_vault.backpackCount() < sunkpint::kBackpackCapacity);
    const char* labels[3] = {"UNEQUIP", "NEXT SLOT", "BACKPACK >"};
    const bool enabled[3] = {canUnequip, true, true};
    g_ui.openTavernModal("EQUIPPED (8 SLOTS)", body, sunkpint::UiColors::kEmerald, labels, enabled, 3U);
}

void openBackpackModal() {
    g_activeTavernModal = 10;
    const uint8_t count = g_vault.backpackCount();
    if (count > 0U && g_bagCursor >= count) g_bagCursor = 0U;
    const sunkpint::GearStatTotals t = g_vault.equippedTotals();
    char body[420];
    if (count == 0U) {
        std::snprintf(body, sizeof(body),
                      "GOLD: %luG Carried | %luG Vaulted | TROPHIES: %u\n"
                      "EQUIPPED (%u/8): DMG %+d | HP %+d | BLK %+d | d20 %+d | TRC %+d\n"
                      "BACKPACK: 0/%u  |  FOOTLOCKER: %u/%u (Safe)\n\n"
                      "Backpack is empty. Pry chests or slay bosses for gear!",
                      static_cast<unsigned long>(g_vault.carriedGold()), static_cast<unsigned long>(g_vault.vaultedGold()),
                      static_cast<unsigned>(g_trophies), static_cast<unsigned>(equippedSlotCount()),
                      static_cast<int>(t.bonusDmg), static_cast<int>(t.bonusHp), static_cast<int>(t.bonusBlock),
                      static_cast<int>(t.bonusD20), static_cast<int>(t.bonusTorch),
                      static_cast<unsigned>(sunkpint::kBackpackCapacity),
                      static_cast<unsigned>(g_vault.footlockerCount()), static_cast<unsigned>(sunkpint::kFootlockerCap));
        const char* labels[3] = {"BANK ALL", "EQUIPPED >", nullptr};
        const bool enabled[3] = {g_vault.carriedGold() > 0U, true, false};
        g_ui.openTavernModal("BACKPACK & VAULT", body, sunkpint::UiColors::kGold, labels, enabled, 2U);
        return;
    }
    const sunkpint::GearItem* item = g_vault.backpackAt(g_bagCursor);
    char stats[96]; sunkpint::GearVault::formatItemStats(*item, stats, sizeof(stats));
    std::snprintf(body, sizeof(body),
                  "GOLD: %luG Carried | %luG Vaulted | TROPHIES: %u\n"
                  "EQUIPPED (%u/8): DMG %+d | HP %+d | BLK %+d | d20 %+d | TRC %+d\n\nITEM %u/%u: %s\n%s",
                  static_cast<unsigned long>(g_vault.carriedGold()), static_cast<unsigned long>(g_vault.vaultedGold()),
                  static_cast<unsigned>(g_trophies), static_cast<unsigned>(equippedSlotCount()),
                  static_cast<int>(t.bonusDmg), static_cast<int>(t.bonusHp), static_cast<int>(t.bonusBlock),
                  static_cast<int>(t.bonusD20), static_cast<int>(t.bonusTorch),
                  static_cast<unsigned>(g_bagCursor + 1U), static_cast<unsigned>(count), item->name, stats);
    const char* labels[3] = {"EQUIP", "STASH", (count > 1U) ? "NEXT >" : "EQUIPPED >"};
    const bool enabled[3] = {true, g_vault.footlockerCount() < sunkpint::kFootlockerCap, true};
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
        const uint32_t g  = g_vault.totalGold();
        g_tavern.formatShopBody(body, sizeof(body), sur);
        char l0[24], l1[24], l2[24];
        const uint32_t p0 = sunkpint::TavernHub::shopItemPrice(0, sur);
        const uint32_t p1 = sunkpint::TavernHub::shopItemPrice(1, sur);
        const uint32_t p2 = sunkpint::TavernHub::shopItemPrice(2, sur);
        std::snprintf(l0, sizeof(l0), "STEW %luG", static_cast<unsigned long>(p0));
        std::snprintf(l1, sizeof(l1), "TORCH %luG", static_cast<unsigned long>(p1));
        std::snprintf(l2, sizeof(l2), "FORGE %luG", static_cast<unsigned long>(p2));
        const char* labels[3] = {l0, l1, l2};
        const bool enabled[3] = {(g_room.entityCount > 0U && g_room.entities[0].hp < maxHpForActiveClass()) && g >= p0,
                                 (g_torchFuel < maxTorchFuel()) && g >= p1, (g_tavern.forgeBonusDmg() < 3U) && g >= p2};
        g_ui.openTavernModal("FORGE & BREW", body, sunkpint::UiColors::kEmerald, labels, enabled, 3U);
    } else {
        g_tavern.formatGossipBody(body, sizeof(body));
        const char* labels[3] = {"BANK ALL", "BACKPACK >", "MISCHIEF >"};
        const bool enabled[3] = {g_vault.carriedGold() > 0U, true, true};
        g_ui.openTavernModal("TAVERN GOSSIP", body, sunkpint::UiColors::kArcane, labels, enabled, 3U);
    }
}

void triggerRandomEncounter() {
    g_activeEncounter = &sunkpint::ExplorationEngine::pickEncounter(makeSeed());
    sunkpint::ExplorationEngine::shuffleChoiceOrder(g_encChoiceOrder, makeSeed());
    g_ui.openEncounterModal(*g_activeEncounter, g_encChoiceOrder, d20BonusForActiveClass());
    if (g_audioReady) g_audio.playTone(520, 45);
}

void breachToNextRoom(bool allowEncounter) {
    bool pardoned = false, hitBreakTavern = false;
    const uint8_t maxRooms = (g_dailySeed.roomsPerFloor >= sunkpint::kRoomsPerFloor) ? g_dailySeed.roomsPerFloor : sunkpint::kRoomsPerFloor;
    if (g_roomNum >= maxRooms) {
        const uint8_t clearedFloor = g_floorNum;
        ++g_floorNum; g_roomNum = 1U; g_floorCatAdopted = false;
        if (g_inContinuedDive) ++g_reDiveDepth;
        pardoned = g_shame.pardonOnFloorClear();
        if (pardoned) g_tavern.addGossip("Cleared Floor %u! Dunce Cap pardoned.", static_cast<unsigned>(clearedFloor));
        hitBreakTavern = !g_inContinuedDive && sunkpint::ExplorationEngine::isBreakTavernAfterFloor(clearedFloor, g_dailySeed.tavernInterval);
    } else {
        ++g_roomNum;
    }

    if (g_torchFuel > 1U) --g_torchFuel;
    g_tavern.recordBountyProgress(sunkpint::BountyKind::kBreachRoom, 1U);
    g_tavern.addGossip("Breached into Cellar F%u-R%u.", static_cast<unsigned>(g_floorNum), static_cast<unsigned>(g_roomNum));
    refreshTavernDockUi();
    setDungeonAp(maxApForActiveClass());
    buildProceduralRoom(false);
    scheduleHeroSave();

    if (hitBreakTavern) {
        g_tavern.addGossip("Waystation Tavern reached before Floor %u!", static_cast<unsigned>(g_floorNum));
        g_ui.setMode(sunkpint::ShellMode::kTavern);
        applyShellModeHooks(sunkpint::ShellMode::kTavern);
        refreshTavernDockUi();
        char msg[112];
        std::snprintf(msg, sizeof(msg), "Dungeon Waystation Tavern!\nRest, shop & bank before Floor %u.", static_cast<unsigned>(g_floorNum));
        g_ui.setInspectorText("WAYSTATION TAVERN", msg);
        if (g_audioReady) g_audio.playTestChime();
        return;
    }

    char msg[96];
    std::snprintf(msg, sizeof(msg), "Entered Floor %u, Room %u.%s",
                  static_cast<unsigned>(g_floorNum), static_cast<unsigned>(g_roomNum),
                  pardoned ? "\nDunce Cap pardoned!" : "");
    g_ui.setInspectorText("ROOM BREACHED", msg);
    if (g_isoReady) g_iso.showPopup(g_room.entities[0].col, g_room.entities[0].row,
                                    pardoned ? "PARDONED!" : "BREACHED!", sunkpint::UiColors::kGold);
    if (g_audioReady) g_audio.playTone(600, 60);
    servicePendingMischiefHazard();
    if (allowEncounter && g_ui.mode() == sunkpint::ShellMode::kDungeon && ((makeSeed() % 100U) < 65U)) triggerRandomEncounter();
}

void syncActiveClassToUi() {
    const uint8_t total = g_gameData.classCount();
    if (total == 0U || g_activeClassIdx >= total) g_activeClassIdx = 0U;
    const sunkpint::ClassDef* cls = g_gameData.classAt(g_activeClassIdx);
    g_vault.resetCharacter((cls != nullptr) ? cls->startGold : 50U);
    g_shame.reset(); g_tavern.reset();
    g_inContinuedDive = false; g_reDiveDepth = 0; g_trophyEarnedThisDive = false;
    g_currentAp = maxApForActiveClass();
    buildProceduralRoom(true);
    rebuildDungeonHand();
    if (g_displayReady) { g_ui.setActiveClass(cls, g_activeClassIdx, total); refreshTavernDockUi(); refreshTopBar(); }
}

bool restoreHeroFromSave() {
    if (!g_fsMounted) return false;
    sunkpint::HeroSaveSnapshot* snap = allocSaveSnapshot();
    if (snap == nullptr) return false;
    if (!sunkpint::SaveManager::load(g_storage, *snap)) { std::free(snap); g_heroSaveExists = false; return false; }

    g_heroSaveExists = true;
    restoreClassFromId(snap->classId);
    g_vault.restoreState(snap->carriedGold, snap->vaultedGold, snap->equipped, snap->backpack, snap->backpackCount, snap->footlocker, snap->footlockerCount);
    g_shame.restoreState(snap->shame);
    g_tavern.reset(); g_tavern.restoreState(snap->activeBounty, snap->bountyProgress, snap->forgeBonusDmg);
    g_tavern.addGossip("Restored saved hero (F%u-R%u, %u Trophies).",
                       static_cast<unsigned>(snap->floorNum), static_cast<unsigned>(snap->roomNum), static_cast<unsigned>(snap->trophies));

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
    if (!g_rtc.isPresent()) { g_diag.rtcLowBatt = false; g_ui.updateClockText("NO RTC", true); return; }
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
    g_walkPath.clear(); g_armedCardSlot = -1;
    const bool inDungeon = (mode == sunkpint::ShellMode::kDungeon);
    setDungeonAp(maxApForActiveClass());
    if (inDungeon) g_coop.syncAlliesToRoom(g_room, g_floorNum, g_roomNum, g_partyDelveMode);
    refreshIsoHighlights(); refreshDungeonHud();
    if (g_isoReady) { g_iso.setVisible(inDungeon); if (inDungeon) g_iso.render(g_room); }
    if (!inDungeon && g_config.isMaster()) refreshMasterWarRoomUi();
}

void triggerHeroKnockout() {
    const bool greedyKo  = g_inContinuedDive;
    const uint16_t maxHp = maxHpForActiveClass();
    sunkpint::GreedPenaltyReport greed{};
    bool lostTrophy = false;
    if (greedyKo) {
        if (g_trophyEarnedThisDive && g_trophies > 0U) { --g_trophies; lostTrophy = true; }
        greed = g_vault.applyGreedPenalty(kGreedVaultLossPct);
        g_inContinuedDive = false; g_reDiveDepth = 0; g_trophyEarnedThisDive = false;
    }
    const sunkpint::KnockoutReport rep = g_shame.applyKnockout(maxHp, g_vault, g_gameData, makeSeed());
    if (greedyKo) {
        g_tavern.addGossip("GREED KO! Lost%s %u eq, %u bag, %luG+%luG vault!",
                           lostTrophy ? " TROPHY," : "", static_cast<unsigned>(greed.equippedLost),
                           static_cast<unsigned>(greed.backpackLost),
                           static_cast<unsigned long>(greed.carriedGoldLost), static_cast<unsigned long>(greed.vaultedGoldLost));
    } else {
        g_tavern.addGossip("Walk of Shame S%u (-%luG, -%u item).",
                           static_cast<unsigned>(rep.strikeNum), static_cast<unsigned long>(rep.goldLost),
                           static_cast<unsigned>(rep.itemsConfiscated));
    }
    g_heroWakeHp = rep.wakeHp;
    buildProceduralRoom(true); rebuildDungeonHand();
    g_ui.setMode(sunkpint::ShellMode::kTavern); applyShellModeHooks(sunkpint::ShellMode::kTavern);
    refreshTavernDockUi(); refreshTopBar(); scheduleHeroSave();
    const uint32_t cost = g_shame.penanceCost();
    if (greedyKo) {
        char brutal[256];
        std::snprintf(brutal, sizeof(brutal),
                      "BRUTAL GREED PENALTY (Strike %u)!\n%sEquipped wiped: %u | Bag wiped: %u\n"
                      "Carried Gold lost: %luG | Vault raided: -%luG (-%u%%)",
                      static_cast<unsigned>(rep.strikeNum), lostTrophy ? "EARNED TROPHY LOST!\n" : "",
                      static_cast<unsigned>(greed.equippedLost), static_cast<unsigned>(greed.backpackLost),
                      static_cast<unsigned long>(greed.carriedGoldLost), static_cast<unsigned long>(greed.vaultedGoldLost),
                      static_cast<unsigned>(kGreedVaultLossPct));
        g_ui.openShameModal("GREED PENALTY KO!", brutal, cost, g_vault.totalGold() >= cost);
        if (g_audioReady) g_audio.playTromboneFail();
    } else {
        g_ui.openShameModal(rep.headline, rep.summary, cost, g_vault.totalGold() >= cost);
        if (g_audioReady) g_audio.playTone(175, 160);
    }
}

bool castCardAt(uint8_t slotIdx, uint8_t targetCol, uint8_t targetRow) {
    if (slotIdx >= sunkpint::kStarterDeckSize) return false;
    const sunkpint::CardDef* card = g_activeHand[slotIdx];
    if (card == nullptr || card->kind == sunkpint::CardKind::kCurse || g_currentAp < card->apCost) return false;

    const sunkpint::CardCastResult res = sunkpint::CombatEngine::resolveCard(g_room, g_combatState, *card, targetCol, targetRow);
    if (!res.success) {
        g_ui.setInspectorText("OUT OF RANGE", res.summary);
        if (g_audioReady) g_audio.playTone(230, 45);
        return false;
    }

    const uint8_t permDmg = permanentBonusDmg();
    if (g_combatState.bonusDamage < permDmg) g_combatState.bonusDamage = permDmg;

    g_armedCardSlot = -1;
    g_vault.addCarriedGold(res.goldEarned);
    setDungeonAp(static_cast<uint8_t>(g_currentAp - card->apCost));
    g_ui.animateCardPlay(slotIdx, true);

    if (g_partyDelveMode && g_netReady && g_net.status().mqttConnected) {
        const MeshProto::PartyRoomSyncPayload rs = sunkpint::CoopEngine::buildRoomSync(g_room, g_config.data().seatId);
        g_net.publishPayload(MeshProto::MsgType::PARTY_ROOM_SYNC, 0xFFFFFFFF, g_seqNum++, rs, "frames");
    }

    if (res.kills > 0U) {
        g_tavern.recordBountyProgress(sunkpint::BountyKind::kSlayFoes, res.kills);
        g_tavern.addGossip("Slain %u foe(s) with %s (+%uG).", static_cast<unsigned>(res.kills), card->name, static_cast<unsigned>(res.goldEarned));
        refreshTavernDockUi(); scheduleHeroSave();
    }

    char pop[24];
    if (res.boozeBlast || res.kegExploded) {
        g_iso.showPopup(res.focusCol, res.focusRow, "KABOOM!", sunkpint::UiColors::kGold);
        g_iso.triggerShake();
    } else if (res.secretWallBroken) {
        g_iso.showPopup(res.focusCol, res.focusRow, "SECRET!", sunkpint::UiColors::kGold);
        g_iso.triggerShake();
    } else if (res.pitKill) {
        g_iso.showPopup(res.focusCol, res.focusRow, "PIT KILL!", sunkpint::UiColors::kGold);
        g_iso.triggerShake();
    } else if (res.friendlyFire) {
        g_iso.showPopup(res.focusCol, res.focusRow, "OOPS!", sunkpint::UiColors::kViolet);
        g_iso.triggerShake();
    } else if (res.totalDamage > 0U) {
        std::snprintf(pop, sizeof(pop), "-%u%s", static_cast<unsigned>(res.totalDamage), res.kills > 0U ? " KO!" : "!");
        g_iso.showPopup(res.focusCol, res.focusRow, pop, sunkpint::UiColors::kCrimson);
        g_iso.triggerShake();
    } else if (res.blockGained > 0U) {
        std::snprintf(pop, sizeof(pop), "+%u BLK", static_cast<unsigned>(res.blockGained));
        g_iso.showPopup(res.focusCol, res.focusRow, pop, sunkpint::UiColors::kArcane);
    } else if (res.healGained > 0U) {
        std::snprintf(pop, sizeof(pop), "+%u HP", static_cast<unsigned>(res.healGained));
        g_iso.showPopup(res.focusCol, res.focusRow, pop, sunkpint::UiColors::kEmerald);
    } else {
        g_iso.showPopup(res.focusCol, res.focusRow, "+2 DMG!", sunkpint::UiColors::kGold);
    }

    if (!g_roomClearedRewarded && sunkpint::CombatEngine::isRoomCleared(g_room)) {
        g_roomClearedRewarded = true;
        const bool isBoss      = sunkpint::ExplorationEngine::isBossRoom(g_roomNum);
        const bool isFinalBoss = isBoss && !g_inContinuedDive && (g_floorNum >= g_dailySeed.totalFloors);
        g_vault.addCarriedGold(isFinalBoss ? 50U : 20U);
        grantProceduralDrop(isBoss);
        g_tavern.addGossip("Cleared F%u-R%u (+%uG + loot)!", static_cast<unsigned>(g_floorNum),
                           static_cast<unsigned>(g_roomNum), isFinalBoss ? 50U : 20U);
        refreshTavernDockUi();
        if (isFinalBoss) handleFinalBossCleared();
        else {
            g_ui.setInspectorText("ROOM CLEARED!", "All foes slain! +20G & gear drop!\nCheck Backpack at Tavern.");
            if (g_audioReady) g_audio.playTestChime();
        }
    } else {
        g_ui.setInspectorText(card->name, res.summary);
        if (g_audioReady) {
            if (res.boozeBlast || res.kegExploded) g_audio.playBoozeBlast();
            else if (res.pitKill)                  g_audio.playPitKillStinger();
            else if (res.secretWallBroken)         g_audio.playTestChime();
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
        refreshTopBar();
        g_ui.setInspectorText("SPIKE TRAP!", "Stepped on spikes (-2 HP)!\nMovement halted.");
        g_iso.showPopup(col, row, "-2 HP!", sunkpint::UiColors::kCrimson);
        g_iso.triggerShake();
        if (g_audioReady) g_audio.playTone(220, 70);
    } else if (tile == sunkpint::IsoTileType::kWetFloor) {
        g_ui.setInspectorText("ALE SPILL", "Splashed through stale IPA!");
        g_iso.showPopup(col, row, "SLICK!", sunkpint::UiColors::kArcane);
        if (g_audioReady) g_audio.playTone(380, 35);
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
    if (!g_audioReady || g_ui.mode() != sunkpint::ShellMode::kDungeon) return;
    if (!sunkpint::CombatEngine::isHoldMyBeerActive(g_room)) return;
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
            refreshDiagnosticsPanel();
            return;
        }
        g_armedCardSlot = -1;
    }

    const sunkpint::IsoVisibility vis = g_room.vis[row][col];
    char body[144];
    if (vis == sunkpint::IsoVisibility::kUnseen) {
        g_ui.setInspectorText("DARKNESS", "Unexplored cellar gloom.\nWalk closer with your torch.");
        if (g_audioReady) g_audio.playTone(260, 30);
    } else {
        sunkpint::IsoEntity& hero = g_room.entities[0];
        const uint8_t dist  = sunkpint::CombatEngine::manhattan(col, row, hero.col, hero.row);
        const int8_t entIdx = sunkpint::IsoRenderer::findEntityAt(g_room, col, row);

        if (entIdx == 0) {
            std::snprintf(body, sizeof(body), "Tile (%u,%u) | BLK %u | Bag %u/%u%s",
                          static_cast<unsigned>(col), static_cast<unsigned>(row),
                          static_cast<unsigned>(g_combatState.block),
                          static_cast<unsigned>(g_vault.backpackCount()),
                          static_cast<unsigned>(sunkpint::kBackpackCapacity),
                          sunkpint::CombatEngine::isHoldMyBeerActive(g_room) ? "\n[HOLD MY BEER: +2 DMG!]" : (hero.dunceCap ? "\n[DUNCE CAP]" : ""));
            g_ui.setInspectorText(hero.name, body);
            if (g_audioReady) g_audio.playTone(560, 30);
        } else if (entIdx > 0 && g_room.entities[entIdx].kind == sunkpint::IsoEntityKind::kCat) {
            if (!g_room.catAdopted) {
                if (g_vault.spendGold(kStrayCatCostG)) {
                    g_room.catAdopted = true; g_floorCatAdopted = true;
                    g_tavern.addGossip("Fed Stray Cat (-5G)! Follows you this floor.");
                    g_ui.setInspectorText("STRAY CAT ADOPTED!", "Fed 5G scraps! Bats foes for\n2 DMG every End Turn.");
                    g_iso.showPopup(col, row, "MEOW!", sunkpint::UiColors::kGold);
                    if (g_audioReady) g_audio.playCatMeow();
                    refreshTopBar(); refreshTavernDockUi(); scheduleHeroSave();
                } else {
                    g_ui.setInspectorText("STRAY CAT", "Needs 5G of tavern scraps\nto adopt for this floor!");
                    if (g_audioReady) g_audio.playTone(300, 40);
                }
            } else {
                g_ui.setInspectorText("TAVERN CAT", "Purring! Bats nearest foe\nfor 2 DMG every End Turn.");
                if (g_audioReady) g_audio.playCatMeow();
            }
        } else if (entIdx > 0 && g_room.entities[entIdx].kind == sunkpint::IsoEntityKind::kAlly) {
            const sunkpint::IsoEntity& ally = g_room.entities[entIdx];
            std::snprintf(body, sizeof(body), "CO-OP ALLY | HP %u/%u%s",
                          static_cast<unsigned>(ally.hp), static_cast<unsigned>(ally.maxHp),
                          ally.dunceCap ? "\n[DUNCE CAP]" : "");
            g_ui.setInspectorText(ally.name, body);
            if (g_audioReady) g_audio.playTone(640, 35);
        } else if (entIdx > 0 && vis == sunkpint::IsoVisibility::kLit) {
            const sunkpint::IsoEntity& foe = g_room.entities[entIdx];
            std::snprintf(body, sizeof(body), "%s | HP %u/%u | NEXT: %s (%u)\n%s%s%s%s",
                          (foe.kind == sunkpint::IsoEntityKind::kBoss) ? "BOSS" : "MONSTER",
                          static_cast<unsigned>(foe.hp), static_cast<unsigned>(foe.maxHp),
                          sunkpint::IsoRenderer::intentName(foe.intent), static_cast<unsigned>(foe.intentVal),
                          (foe.statusMask & sunkpint::kStatusBurning)  ? "[BURN] " : "",
                          (foe.statusMask & sunkpint::kStatusPoisoned) ? "[PSN] "  : "",
                          (foe.statusMask & sunkpint::kStatusStunned)  ? "[STUN] " : "",
                          (foe.statusMask & sunkpint::kStatusMarked)   ? "[MARK]"  : "Tap Attack card -> tap foe!");
            g_ui.setInspectorText(foe.name, body);
            if (g_audioReady) g_audio.playTone(480, 35);
        } else if (dist == 1U && g_room.tiles[row][col] == sunkpint::IsoTileType::kShadyFence) {
            openShadyFenceModal();
            if (g_audioReady) g_audio.playWoodKnock();
        } else if (dist == 1U && g_room.tiles[row][col] == sunkpint::IsoTileType::kScenery) {
            if (!g_room.sceneryTapped) {
                g_room.sceneryTapped = true;
                const uint32_t r = makeSeed() % 3U;
                if (r == 0U) {
                    g_vault.addCarriedGold(5U); refreshTopBar();
                    g_ui.setInspectorText("LOOSE COINS!", "Found +5G wedged behind\nthe cellar chalkboard!");
                    g_iso.showPopup(col, row, "+5G!", sunkpint::UiColors::kGold);
                } else if (r == 1U) {
                    g_ui.setInspectorText("CHALKBOARD", "'Days since last keg\nexplosion: 0'");
                } else {
                    g_ui.setInspectorText("BOSS CLUE", "'Smash foes into cracked\nwalls for hidden loot!'");
                }
                if (g_audioReady) g_audio.playWoodKnock();
            } else {
                g_ui.setInspectorText("CHALKBOARD", "Already checked.");
            }
        } else if (dist == 1U && g_room.tiles[row][col] == sunkpint::IsoTileType::kAleStop) {
            g_ui.setInspectorText("ALE STOP SHRINE", "Warm tavern keg found!\nTap ALE STOP to cash out.");
            g_iso.showPopup(col, row, "ALE STOP!", sunkpint::UiColors::kGold);
            if (g_audioReady) g_audio.playTone(740, 55);
        } else if (dist == 1U && g_room.tiles[row][col] == sunkpint::IsoTileType::kChestClosed) {
            if (((makeSeed() % 100U) < 10U) && g_room.entityCount < sunkpint::kIsoMaxEntities) {
                g_room.tiles[row][col] = sunkpint::IsoTileType::kDebris;
                sunkpint::IsoEntity& mim = g_room.entities[g_room.entityCount++];
                mim.kind = sunkpint::IsoEntityKind::kBoss; mim.col = col; mim.row = row;
                mim.maxHp = static_cast<uint16_t>(16U + g_floorNum * 4U); mim.hp = mim.maxHp;
                mim.accentHex = sunkpint::UiColors::kCrimson; mim.alive = true;
                std::snprintf(mim.name, sizeof(mim.name), "Mimic Chest");
                sunkpint::CombatEngine::rollEnemyIntents(g_room, makeSeed());
                g_ui.setInspectorText("MIMIC AMBUSH!", "IT HAS TEETH!\nSlay it for Rare+ loot!");
                g_iso.showPopup(col, row, "MIMIC!", sunkpint::UiColors::kCrimson);
                g_iso.triggerShake();
                if (g_audioReady) g_audio.playMimicAmbush();
            } else {
                g_room.tiles[row][col] = sunkpint::IsoTileType::kChestOpen;
                g_vault.addCarriedGold(15U);
                g_tavern.recordBountyProgress(sunkpint::BountyKind::kOpenChests, 1U);
                if ((makeSeed() % 100U) < 60U) grantProceduralDrop(false);
                g_tavern.addGossip("Looted brass chest in F%u-R%u (+15G).", static_cast<unsigned>(g_floorNum), static_cast<unsigned>(g_roomNum));
                refreshTavernDockUi(); refreshTopBar(); scheduleHeroSave();
                g_ui.setInspectorText("LOOT CHEST", "Pried open the brass chest!\nPocketed +15G & checked for gear.");
                g_iso.showPopup(col, row, "+15G!", sunkpint::UiColors::kGold);
                if (g_audioReady) g_audio.playTone(880, 60);
            }
        } else if (dist == 1U && g_room.tiles[row][col] == sunkpint::IsoTileType::kDoorClosed) {
            g_room.tiles[row][col] = sunkpint::IsoTileType::kDoorOpen;
            g_ui.setInspectorText("DOOR UNLATCHED", "Tap the open door again\nto breach into the next room!");
            g_iso.showPopup(col, row, "OPEN!", sunkpint::UiColors::kGold);
            if (g_audioReady) g_audio.playTone(420, 55);
        } else if (dist == 1U && g_room.tiles[row][col] == sunkpint::IsoTileType::kDoorOpen) {
            breachToNextRoom(true); refreshDiagnosticsPanel(); return;
        } else if (sunkpint::ExplorationEngine::findPath(g_room, hero.col, hero.row, col, row, g_walkPath)) {
            g_lastWalkStepMs = millis() - kWalkStepIntervalMs;
            g_ui.setInspectorText("PATHFINDING", "Walking to tile...");
        } else {
            g_ui.setInspectorText("BLOCKED", sunkpint::IsoRenderer::tileTypeName(g_room.tiles[row][col]));
            if (g_audioReady) g_audio.playTone(240, 35);
        }
    }
    refreshIsoHighlights(); refreshDungeonHud();
    if (g_isoReady) g_iso.render(g_room);
    refreshDiagnosticsPanel();
}

void onShellEncounterChoice(uint8_t buttonIdx) {
    ++g_tapCount;
    if (g_activeEncounter == nullptr || g_room.entityCount == 0U || buttonIdx >= sunkpint::kEncounterChoiceCount) return;

    const uint8_t trueChoiceIdx = g_encChoiceOrder[buttonIdx];
    const sunkpint::EncounterOutcome out = sunkpint::ExplorationEngine::resolveChoice(
        *g_activeEncounter, trueChoiceIdx, d20BonusForActiveClass(), makeSeed()
    );

    sunkpint::IsoEntity& hero = g_room.entities[0];
    int32_t nextHp = static_cast<int32_t>(hero.hp) + out.hpDelta;
    if (nextHp < 1) nextHp = 1;
    if (nextHp > hero.maxHp) nextHp = hero.maxHp;
    hero.hp = static_cast<uint16_t>(nextHp);

    if (out.goldDelta > 0)      g_vault.addCarriedGold(static_cast<uint32_t>(out.goldDelta));
    else if (out.goldDelta < 0) g_vault.deductCarriedFlat(static_cast<uint32_t>(-out.goldDelta));

    if (out.blockDelta > 0) {
        const uint16_t nextBlk = static_cast<uint16_t>(g_combatState.block) + static_cast<uint16_t>(out.blockDelta);
        g_combatState.block = (nextBlk > 30U) ? 30U : static_cast<uint8_t>(nextBlk);
    }

    int32_t nextTorch = static_cast<int32_t>(g_torchFuel) + out.torchDelta;
    const uint8_t tCap = maxTorchFuel();
    if (nextTorch < 1) nextTorch = 1;
    if (nextTorch > tCap) nextTorch = tCap;
    g_torchFuel = static_cast<uint8_t>(nextTorch);
    g_torchRadius = radiusFromTorchFuel(g_torchFuel);
    g_room.torchRadius = g_torchRadius;
    sunkpint::IsoRenderer::updateFogOfWar(g_room, hero.col, hero.row);

    g_tavern.addGossip("d20 %s: %s", g_activeEncounter->title, out.success ? "SUCCESS" : "FAIL");
    refreshTavernDockUi(); refreshTopBar(); refreshDungeonHud(); scheduleHeroSave();
    if (g_isoReady) g_iso.render(g_room);
    if (!out.success && g_isoReady) g_iso.triggerShake();
    if (g_audioReady) {
        if (out.rawRoll == 20U)     g_audio.playNat20Fanfare();
        else if (out.rawRoll == 1U) g_audio.playTromboneFail();
        else                        g_audio.playTone(out.success ? 780 : 210, 75);
    }
    g_ui.showEncounterOutcome(out);
    refreshDiagnosticsPanel();
}

void onShellTavernSlotOpened(uint8_t slotIdx) {
    ++g_tapCount;
    if (g_audioReady) g_audio.playTone(620, 40);
    openTavernScreen(slotIdx);
}

void onShellTavernModalAction(uint8_t actionIdx) {
    ++g_tapCount;
    if (g_activeTavernModal == 0) {
        if (actionIdx == 0U && g_tavern.isBountyComplete()) {
            const uint16_t reward = g_tavern.claimBountyReward();
            g_vault.addCarriedGold(reward);
            const bool relieved = g_shame.reduceShameByBounty();
            if (relieved) { g_tavern.addGossip("Penance Bounty shaved off 1 Strike!"); rebuildDungeonHand(); }
            g_ui.setInspectorText("BOUNTY CLAIMED!", relieved ? "Gold added & 1 Strike cleared!" : "Gold added to your pouch.");
            if (g_audioReady) g_audio.playTestChime();
        } else {
            g_tavern.acceptBounty(actionIdx);
            g_ui.setInspectorText("CONTRACT SIGNED", sunkpint::TavernHub::bountyDef(actionIdx).desc);
            if (g_audioReady) g_audio.playTone(700, 50);
        }
        refreshTavernDockUi(); refreshTopBar(); scheduleHeroSave(); openTavernScreen(0U);
    } else if (g_activeTavernModal == 1) {
        const uint32_t price = sunkpint::TavernHub::shopItemPrice(actionIdx, g_shame.state().shopSurchargePct);
        if (!g_vault.spendGold(price)) return;
        if (actionIdx == 0U && g_room.entityCount > 0U) {
            g_room.entities[0].maxHp = maxHpForActiveClass(); g_room.entities[0].hp = g_room.entities[0].maxHp; g_heroWakeHp = 0U;
            g_tavern.addGossip("Bought Tavern Stew (-%luG). Full HP!", static_cast<unsigned long>(price));
        } else if (actionIdx == 1U) {
            g_torchFuel = maxTorchFuel(); g_torchRadius = radiusFromTorchFuel(g_torchFuel); g_room.torchRadius = g_torchRadius;
            g_tavern.addGossip("Refilled Torch (-%luG).", static_cast<unsigned long>(price));
        } else if (actionIdx == 2U && g_tavern.forgeBonusDmg() < 3U) {
            g_tavern.addForgeBonusDmg(1U); g_combatState.bonusDamage = permanentBonusDmg();
            g_tavern.addGossip("Honed blade at Forge (+%u DMG).", static_cast<unsigned>(g_tavern.forgeBonusDmg()));
        }
        if (g_audioReady) g_audio.playTone(760, 55);
        refreshTavernDockUi(); refreshTopBar(); scheduleHeroSave(); openTavernScreen(1U);
    } else if (g_activeTavernModal == 2) {
        if (actionIdx == 0U) {
            const uint32_t moved = g_vault.bankAllGold();
            if (moved > 0U) { g_tavern.addGossip("Banked %luG into Tavern Vault.", static_cast<unsigned long>(moved)); scheduleHeroSave(); if (g_audioReady) g_audio.playTestChime(); }
            refreshTavernDockUi(); refreshTopBar(); openTavernScreen(2U);
        } else if (actionIdx == 1U) { if (g_audioReady) g_audio.playTone(620, 40); openBackpackModal(); }
        else if (actionIdx == 2U)   { if (g_audioReady) g_audio.playTone(680, 40); openMischiefModal(); }
    } else if (g_activeTavernModal == 10) {
        const uint8_t count = g_vault.backpackCount();
        if (count == 0U) {
            if (actionIdx == 0U) { if (g_vault.bankAllGold() > 0U) scheduleHeroSave(); if (g_audioReady) g_audio.playTestChime(); refreshTavernDockUi(); refreshTopBar(); openBackpackModal(); }
            else if (actionIdx == 1U) { if (g_audioReady) g_audio.playTone(620, 40); openEquippedModal(); }
        } else if (actionIdx == 0U) {
            if (g_vault.equipFromBackpack(g_bagCursor)) { syncHeroGearStats(); scheduleHeroSave(); if (g_audioReady) g_audio.playTone(780, 50); }
            refreshTavernDockUi(); openBackpackModal();
        } else if (actionIdx == 1U) {
            if (g_vault.moveToFootlocker(g_bagCursor)) { g_tavern.addGossip("Stashed item in Tavern Footlocker."); scheduleHeroSave(); if (g_audioReady) g_audio.playTone(660, 45); }
            refreshTavernDockUi(); refreshTopBar(); openBackpackModal();
        } else if (actionIdx == 2U) {
            if (count > 1U) { g_bagCursor = static_cast<uint8_t>((g_bagCursor + 1U) % count); if (g_audioReady) g_audio.playTone(540, 30); openBackpackModal(); }
            else { if (g_audioReady) g_audio.playTone(620, 40); openEquippedModal(); }
        }
    } else if (g_activeTavernModal == 13) {
        const auto slot = static_cast<sunkpint::EquipSlot>(g_equipCursor % sunkpint::kEquipSlotCount);
        if (actionIdx == 0U) { if (g_vault.unequipToBackpack(slot)) { syncHeroGearStats(); scheduleHeroSave(); if (g_audioReady) g_audio.playTone(500, 45); } openEquippedModal(); }
        else if (actionIdx == 1U) { g_equipCursor = static_cast<uint8_t>((g_equipCursor + 1U) % sunkpint::kEquipSlotCount); if (g_audioReady) g_audio.playTone(540, 30); openEquippedModal(); }
        else if (actionIdx == 2U) { if (g_audioReady) g_audio.playTone(620, 40); openBackpackModal(); }
    } else if (g_activeTavernModal == 11) {
        if (g_ui.mode() != sunkpint::ShellMode::kTavern || actionIdx > 2U || !g_vault.spendGold(sunkpint::kMischiefCostG)) return;
        const auto kind = static_cast<MeshProto::MischiefKind>(actionIdx);
        MeshProto::MischiefCastPayload mc{}; mc.srcSeatId = g_config.data().seatId; mc.mischiefKind = static_cast<uint8_t>(kind);
        std::snprintf(mc.senderName, sizeof(mc.senderName), "%.15s", g_config.data().deviceName);
        if (g_netReady && g_net.status().mqttConnected) g_net.publishPayload(MeshProto::MsgType::MISCHIEF_CAST, 0xFFFFFFFF, g_seqNum++, mc, "frames");
        g_tavern.addGossip("Cast %s into the Cellar (-%luG)!", sunkpint::CoopEngine::mischiefName(kind), static_cast<unsigned long>(sunkpint::kMischiefCostG));
        g_ui.setInspectorText("MISCHIEF SENT!", sunkpint::CoopEngine::mischiefName(kind));
        if (g_audioReady) g_audio.playTestChime();
        refreshTavernDockUi(); refreshTopBar(); scheduleHeroSave(); openMischiefModal();
    } else if (g_activeTavernModal == 12) {
        if (actionIdx == 0U) {
            g_inContinuedDive = false; g_reDiveDepth = 0; g_trophyEarnedThisDive = false;
            g_ui.closeTavernModal(); g_ui.setMode(sunkpint::ShellMode::kTavern); applyShellModeHooks(sunkpint::ShellMode::kTavern);
            buildProceduralRoom(true); refreshTavernDockUi(); scheduleHeroSave();
            g_ui.setInspectorText("GLORIOUS RETURN!", "Returned to The Rusty Tankard\nwith your Leaderboard Trophy!");
            if (g_audioReady) g_audio.playTestChime();
        } else if (actionIdx == 1U && !g_reDiveUsedToday) {
            g_reDiveUsedToday = true; g_inContinuedDive = true; g_reDiveDepth = 1U;
            g_ui.closeTavernModal(); g_tavern.addGossip("GREEDY RE-DIVE! Exponential foes awake!");
            if (g_audioReady) g_audio.playDungeonDitty();
            breachToNextRoom(false);
        }
    } else if (g_activeTavernModal == 14) {
        g_partyDelveMode = (actionIdx == 1U);
        g_ui.closeTavernModal();
        g_coop.syncAlliesToRoom(g_room, g_floorNum, g_roomNum, g_partyDelveMode);
        refreshDungeonHud(); if (g_isoReady) g_iso.render(g_room);
        g_ui.setInspectorText(g_partyDelveMode ? "PARTY DELVE" : "SOLO DELVE",
                              g_partyDelveMode ? "Synced with party delvers over MQTT!" : "Delving solo into today's Cellar.");
        if (g_audioReady) g_audio.playDungeonDitty();
        servicePendingMischiefHazard();
    } else if (g_activeTavernModal == 15) {
        g_ui.closeTavernModal();
        if (actionIdx == 0U && !g_room.fenceUsed && g_vault.spendGold(kFenceBagCostG)) {
            g_room.fenceUsed = true;
            if ((makeSeed() % 100U) < 75U) {
                grantProceduralDrop(true);
                g_ui.setInspectorText("SHADY FENCE", "Mystery Bag held Rare+ gear!\nCheck your Backpack!");
                if (g_audioReady) g_audio.playNat20Fanfare();
            } else {
                g_ui.setInspectorText("SHADY FENCE", "Just a brick and a note:\n'No refunds, dumbass.'");
                if (g_audioReady) g_audio.playTromboneFail();
            }
            refreshTopBar(); scheduleHeroSave();
        }
    }
    refreshDiagnosticsPanel();
}

void onShellShameOpened() {
    ++g_tapCount;
    char body[160]; g_shame.formatInspectorSummary(body, sizeof(body));
    const uint32_t cost = g_shame.penanceCost();
    g_ui.openShameModal(g_shame.state().strikes > 0U ? "WALK OF SHAME" : "CLEAN RECORD", body, cost, g_vault.totalGold() >= cost);
}

void onShellPayPenance() {
    ++g_tapCount;
    const uint32_t cost = g_shame.penanceCost();
    if (cost == 0U || !g_vault.spendGold(cost)) return;
    g_shame.reset(); g_heroWakeHp = 0U;
    if (g_room.entityCount > 0U) { g_room.entities[0].maxHp = maxHpForActiveClass(); g_room.entities[0].hp = g_room.entities[0].maxHp; g_room.entities[0].dunceCap = false; }
    g_tavern.addGossip("Paid %luG Tavern bail. Clean record!", static_cast<unsigned long>(cost));
    setDungeonAp(maxApForActiveClass()); rebuildDungeonHand(); refreshTavernDockUi(); refreshTopBar(); scheduleHeroSave();
    g_ui.setInspectorText("PENANCE PAID!", "Strikes, Curse Card, Dunce Cap,\nand Soul-Debt cleared!");
    if (g_audioReady) g_audio.playTestChime();
}

void onShellDungeonAction() {
    ++g_tapCount;
    g_walkPath.clear(); g_armedCardSlot = -1;

    if (isHeroNearTile(sunkpint::IsoTileType::kAleStop)) {
        g_inContinuedDive = false; g_reDiveDepth = 0; g_trophyEarnedThisDive = false;
        g_tavern.addGossip("Used Ale Stop in F%u-R%u to haul loot home.", static_cast<unsigned>(g_floorNum), static_cast<unsigned>(g_roomNum));
        g_ui.setMode(sunkpint::ShellMode::kTavern); applyShellModeHooks(sunkpint::ShellMode::kTavern);
        refreshTavernDockUi(); scheduleHeroSave();
        g_ui.setInspectorText("ALE STOP", "Returned to The Rusty Tankard\nwith your unbanked loot!");
        if (g_audioReady) g_audio.playTestChime();
        refreshDiagnosticsPanel();
        return;
    }

    const sunkpint::EnemyTurnResult turn = sunkpint::CombatEngine::resolveEnemyTurn(g_room, g_combatState, makeSeed());
    if (turn.heroKnockedOut) { triggerHeroKnockout(); refreshDiagnosticsPanel(); return; }

    setDungeonAp(maxApForActiveClass()); refreshIsoHighlights(); refreshDungeonHud();
    if (g_isoReady) {
        g_iso.render(g_room);
        if (turn.damageToHero > 0U) {
            char pop[20]; std::snprintf(pop, sizeof(pop), "-%u HP!", static_cast<unsigned>(turn.damageToHero));
            g_iso.showPopup(g_room.entities[0].col, g_room.entities[0].row, pop, sunkpint::UiColors::kCrimson);
            g_iso.triggerShake();
            if (g_audioReady) g_audio.playTone(220, 70);
        } else if (turn.catBatted) {
            g_iso.showPopup(g_room.entities[0].col, g_room.entities[0].row, "CAT HIT!", sunkpint::UiColors::kGold);
            if (g_audioReady) g_audio.playCatMeow();
        } else if (turn.damageBlocked > 0U) {
            g_iso.showPopup(g_room.entities[0].col, g_room.entities[0].row, "BLOCKED!", sunkpint::UiColors::kArcane);
            if (g_audioReady) g_audio.playTone(520, 50);
        } else {
            g_iso.showPopup(g_room.entities[0].col, g_room.entities[0].row, "NEW TURN", sunkpint::UiColors::kEmerald);
            if (g_audioReady) g_audio.playTone(640, 45);
        }
    }
    g_ui.setInspectorText("ENEMY TURN", turn.summary);
    refreshDiagnosticsPanel();
}

void onShellModeChanged(sunkpint::ShellMode newMode) {
    ++g_tapCount;
    applyShellModeHooks(newMode);
    if (newMode == sunkpint::ShellMode::kDungeon && !g_config.isMaster()) openDelveModeModal();
    else if (g_audioReady) { if (newMode == sunkpint::ShellMode::kDungeon) g_audio.playDungeonDitty(); else g_audio.playTone(587, 55); }
    refreshDiagnosticsPanel();
}

void onShellCycleClass() {
    ++g_tapCount;
    const uint8_t total = g_gameData.classCount();
    if (total == 0U) return;
    g_activeClassIdx = static_cast<uint8_t>((g_activeClassIdx + 1U) % total);
    if (g_audioReady) g_audio.playTone(620, 40);
    syncActiveClassToUi(); scheduleConfigSave(); scheduleHeroSave(); refreshDiagnosticsPanel();
}

void onShellAiGenRequested() {
    ++g_tapCount;
    const sunkpint::ClassDef* cls = g_gameData.classAt(g_activeClassIdx);
    char ctx[64];
    std::snprintf(ctx, sizeof(ctx), "%s (Floor %u, %u online)",
                  (cls != nullptr) ? cls->name : "Adventurer", static_cast<unsigned>(g_floorNum), static_cast<unsigned>(g_master.onlineCount()));
    if (g_ai.requestDailyPack(g_floorNum, ctx)) {
        g_ui.setInspectorText("AI DIRECTOR", "Summoning Gemini for tonight's\nfloor theme, boss & rumor...");
        if (g_audioReady) g_audio.playTone(680, 45);
    } else {
        g_ui.setInspectorText("AI UNAVAILABLE", g_ai.lastStatus());
        if (g_audioReady) g_audio.playTone(220, 60);
    }
    refreshDiagnosticsPanel();
}

void onShellHearRumorRequested() {
    ++g_tapCount;
    const sunkpint::DailyDirectorPack& p = g_ai.currentPack();
    const bool cached = g_voice.hasCachedSlot("rumor");
    if (g_voice.speak(p.tavernRumor, "Gruff fantasy tavern barkeep", "rumor")) {
        g_ui.setInspectorText(cached ? "CACHED RUMOR" : "BARKEEP RUMOR", p.tavernRumor);
        if (g_audioReady && !cached) g_audio.playTone(600, 40);
    } else {
        g_ui.setInspectorText("VOICE OFFLINE", g_voice.lastStatus());
        playVoiceErrorWomp();
    }
    refreshDiagnosticsPanel();
}

void onShellDockTapped(sunkpint::ShellMode mode, uint8_t slotIdx) {
    ++g_tapCount;
    if (mode == sunkpint::ShellMode::kDungeon) { g_armedCardSlot = static_cast<int8_t>(slotIdx); refreshIsoHighlights(); if (g_isoReady) g_iso.render(g_room); }
    if (g_audioReady) g_audio.playTone(static_cast<uint16_t>(520U + slotIdx * 70U), 35);
    refreshDiagnosticsPanel();
}

void onShellCardPlayed(uint8_t slotIdx) {
    ++g_tapCount;
    if (slotIdx >= sunkpint::kStarterDeckSize) return;
    const sunkpint::CardDef* card = g_activeHand[slotIdx];
    if (card == nullptr) return;
    uint8_t tCol = g_room.entities[0].col, tRow = g_room.entities[0].row;
    if (card->kind == sunkpint::CardKind::kAttack) {
        const int8_t foeIdx = sunkpint::CombatEngine::findNearestTargetInRange(g_room, *card);
        if (foeIdx > 0) { tCol = g_room.entities[foeIdx].col; tRow = g_room.entities[foeIdx].row; }
    }
    castCardAt(slotIdx, tCol, tRow);
    refreshDiagnosticsPanel();
}

void onShellCardDiscarded(uint8_t slotIdx) {
    ++g_tapCount;
    if (slotIdx >= sunkpint::kStarterDeckSize) return;
    g_armedCardSlot = -1; g_ui.animateCardDiscard(slotIdx, true);
    refreshIsoHighlights(); if (g_isoReady && g_ui.mode() == sunkpint::ShellMode::kDungeon) g_iso.render(g_room);
    g_ui.setInspectorText("DISCARDED", "Redrawing card slot...");
    if (g_audioReady) g_audio.playTone(300, 60);
    refreshDiagnosticsPanel();
}

void onShellMuteToggled() {
    ++g_tapCount;
    if (!g_audioReady) return;
    const bool nextMuted = !g_audio.isMuted();
    g_audio.setMuted(nextMuted); g_config.mutableData().muted = nextMuted;
    if (!nextMuted) g_audio.playTone(660, 45);
    scheduleConfigSave(); refreshTopBar(); refreshDiagnosticsPanel();
}

uint8_t clampVolDelta(uint8_t current, int8_t deltaPct) {
    const int32_t next = static_cast<int32_t>(current) + static_cast<int32_t>(deltaPct);
    return (next < 0) ? 0U : ((next > 100) ? 100U : static_cast<uint8_t>(next));
}

void onShellAdjustSfxVol(int8_t deltaPct) {
    ++g_tapCount;
    if (!g_audioReady) return;
    const uint8_t next = clampVolDelta(g_audio.volume(), deltaPct);
    g_audio.setVolume(next); g_config.mutableData().volume = next;
    scheduleConfigSave(); g_audio.playTone(660, 40); refreshDiagnosticsPanel();
}

void onShellAdjustVoiceVol(int8_t deltaPct) {
    ++g_tapCount;
    if (!g_audioReady) return;
    const uint8_t next = clampVolDelta(g_audio.voiceVolume(), deltaPct);
    g_audio.setVoiceVolume(next); g_config.mutableData().voiceVolume = next;
    scheduleConfigSave(); g_audio.playTone(440, 40); refreshDiagnosticsPanel();
}

void onShellTestAudio() { ++g_tapCount; if (g_audioReady) g_audio.playTestChime(); }
void onShellReloadFs()  { ++g_tapCount; reloadAllFromFs(false); }

void updateHeartbeatAndTelemetry() {
    MeshProto::HeartbeatPayload hb{};
    hb.role = static_cast<uint8_t>(MeshProto::NodeRole::CROWPANEL_HMI);
    std::snprintf(hb.shortName, MeshProto::SHORT_NAME_LEN, "%s", g_config.isMaster() ? "MSTR" : "PLYR");
    hb.uptimeSec = millis() / 1000; hb.radioTempC = static_cast<int8_t>(temperatureRead());
    hb.freeHeapKb = static_cast<uint16_t>(ESP.getFreeHeap() / 1024);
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
        if (g_netReady && g_net.status().mqttConnected) g_net.publishPayload(MeshProto::MsgType::WORLD_STATE, 0xFFFFFFFF, g_seqNum++, ws, "frames");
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
}

bool startsWithIgnoreCase(const char* str, const char* prefix) {
    while (*prefix != '\0') {
        if (*str == '\0' || std::tolower(static_cast<unsigned char>(*str)) != std::tolower(static_cast<unsigned char>(*prefix))) return false;
        ++str; ++prefix;
    }
    return true;
}

const char* skipSpaces(const char* p) { while (*p != '\0' && std::isspace(static_cast<unsigned char>(*p))) ++p; return p; }

void handleSerialCommand(char* line) {
    while (*line != '\0' && std::isspace(static_cast<unsigned char>(*line))) ++line;
    size_t len = std::strlen(line);
    while (len > 0 && std::isspace(static_cast<unsigned char>(line[len - 1]))) line[--len] = '\0';
    if (len == 0) return;

    if (startsWithIgnoreCase(line, "SPLASH") && line[6] == '\0')  { showTitleSplash(); return; }
    if (startsWithIgnoreCase(line, "DIAG") && line[4] == '\0')    { g_ui.openDiagnostics(!g_ui.isDiagnosticsOpen()); refreshDiagnosticsPanel(); return; }
    if (startsWithIgnoreCase(line, "PARTY") && line[5] == '\0')   { g_partyDelveMode = true; g_coop.syncAlliesToRoom(g_room, g_floorNum, g_roomNum, true); refreshDungeonHud(); return; }
    if (startsWithIgnoreCase(line, "SOLO") && line[4] == '\0')    { g_partyDelveMode = false; g_coop.syncAlliesToRoom(g_room, g_floorNum, g_roomNum, false); refreshDungeonHud(); return; }
    if (startsWithIgnoreCase(line, "ROOM") && line[4] == '\0')    { buildProceduralRoom(true); return; }
    if (startsWithIgnoreCase(line, "BREACH") && line[6] == '\0')  { breachToNextRoom(true); return; }
    if (startsWithIgnoreCase(line, "ROLL") && line[4] == '\0')    { triggerRandomEncounter(); return; }
    if (startsWithIgnoreCase(line, "KO") && line[2] == '\0')      { triggerHeroKnockout(); return; }
    if (startsWithIgnoreCase(line, "BOSSWIN") && line[7] == '\0') { handleFinalBossCleared(); return; }
    if (startsWithIgnoreCase(line, "LOOT") && line[4] == '\0')    { grantProceduralDrop(false); refreshTopBar(); return; }
    if (startsWithIgnoreCase(line, "SAVE") && line[4] == '\0')    { if (g_audioReady) g_audio.stop(); g_heroSavePending = false; saveHeroNow(); return; }
    if (startsWithIgnoreCase(line, "WIPE") && line[4] == '\0')    { if (g_audioReady) g_audio.stop(); g_heroSavePending = false; sunkpint::SaveManager::wipe(g_storage); g_heroSaveExists = false; g_trophies = 0; g_reDiveUsedToday = false; syncActiveClassToUi(); return; }
    if (startsWithIgnoreCase(line, "MUTE") && line[4] == '\0')    { onShellMuteToggled(); return; }
    if (startsWithIgnoreCase(line, "STOP") && line[4] == '\0')    { g_audio.stop(); return; }
    if (startsWithIgnoreCase(line, "HMB") && line[3] == '\0')     {
        if (g_room.entityCount > 0U) { g_room.entities[0].hp = 4U; refreshTopBar(); refreshDungeonHud(); if (g_isoReady) g_iso.render(g_room); }
        return;
    }
    if (startsWithIgnoreCase(line, "MODE") && std::isspace(static_cast<unsigned char>(line[4]))) {
        const char* arg = skipSpaces(line + 4);
        if (startsWithIgnoreCase(arg, "dungeon") && arg[7] == '\0') { g_ui.setMode(sunkpint::ShellMode::kDungeon); applyShellModeHooks(sunkpint::ShellMode::kDungeon); }
        else if (startsWithIgnoreCase(arg, "tavern") && arg[6] == '\0') { g_ui.setMode(sunkpint::ShellMode::kTavern); applyShellModeHooks(sunkpint::ShellMode::kTavern); }
        return;
    }
    Serial.println("[CLI] SPLASH | HMB | PARTY | SOLO | ROOM | BREACH | ROLL | KO | BOSSWIN | LOOT | SAVE | WIPE | MODE <tavern|dungeon> | MUTE | STOP | DIAG");
}

void pollSerialCli() {
    while (Serial.available() > 0) {
        const char ch = static_cast<char>(Serial.read());
        if (ch == '\r' || ch == '\n') {
            if (g_serialCmdLen > 0) { g_serialCmdBuf[g_serialCmdLen] = '\0'; handleSerialCommand(g_serialCmdBuf); g_serialCmdLen = 0; }
        } else if (g_serialCmdLen + 1 < kSerialCmdBufSize) g_serialCmdBuf[g_serialCmdLen++] = ch;
    }
}

}  // namespace

void setup() {
    Serial.begin(115200);
    delay(1000);
    g_nodeId = readEfuseNodeId();

    g_displayReady = DisplayDriver::init();
    sunkpint::RtcClock::logI2cBusScan();
    g_rtcReady   = g_rtc.begin(true);
    g_fsMounted  = g_storage.begin();
    g_cfgLoaded  = g_config.load(g_storage);
    g_dataLoaded = g_gameData.load(g_storage, false);
    g_vault.loadTables(g_storage, false);
    g_ai.begin(&g_storage, onAiPackReady, nullptr);
    g_ai.setQuotaGate(consumeApiQuotaGate, nullptr);
    restoreClassFromConfig();
    applyConfigBrightness();

    g_audioReady = g_audio.begin(&g_storage, DisplayDriver::setAmpEnabled);
    applyConfigAudio();
    g_audio.tick();

    g_voice.begin(&g_audio, &g_storage, onVoiceDone, nullptr);
    g_voice.setQuotaGate(consumeApiQuotaGate, nullptr);
    applyConfigGemini();
    syncDailyApiQuota();

    g_netReady = g_net.begin(&g_config, &g_storage, g_nodeId, onNetFrameRx, onNetPortalSaved, nullptr);

    if (g_displayReady) {
        sunkpint::ShellCallbacks cb{};
        cb.onModeChanged        = onShellModeChanged;
        cb.onDockSlotTapped     = onShellDockTapped;
        cb.onCardPlayed         = onShellCardPlayed;
        cb.onCardDiscarded      = onShellCardDiscarded;
        cb.onDungeonAction      = onShellDungeonAction;
        cb.onEncounterChoice    = onShellEncounterChoice;
        cb.onTavernSlotOpened   = onShellTavernSlotOpened;
        cb.onTavernModalAction  = onShellTavernModalAction;
        cb.onShameOpened        = onShellShameOpened;
        cb.onPayPenance         = onShellPayPenance;
        cb.onCycleClass         = onShellCycleClass;
        cb.onAiGenRequested     = onShellAiGenRequested;
        cb.onHearRumorRequested = onShellHearRumorRequested;
        cb.onMuteToggled        = onShellMuteToggled;
        cb.onAdjustSfxVol       = onShellAdjustSfxVol;
        cb.onAdjustVoiceVol     = onShellAdjustVoiceVol;
        cb.onTestAudio          = onShellTestAudio;
        cb.onReloadFs           = onShellReloadFs;
        g_ui.init(cb);
        g_ui.setMasterMode(g_config.isMaster());
        g_isoReady = g_iso.init(g_ui.stageContainer(), onIsoTileTapped, nullptr);
        if (!restoreHeroFromSave()) syncActiveClassToUi();
        if (g_config.isMaster()) {
            g_master.loadWorldState(g_storage);
            g_dailySeed = g_master.buildDailySeedPayload();
            refreshMasterWarRoomUi();
        }
        refreshClockHud();
        refreshDiagnosticsPanel();
        showTitleSplash();
    }

    updateHeartbeatAndTelemetry();
    Serial.printf("[CrowPanel 5.0] Boot complete (Role=%s, Display=%d, RTC=%d, FS=%d, Data=%d, Audio=%d, Net=%d, Iso=%d)\n",
                  g_config.roleName(), g_displayReady ? 1 : 0, g_rtcReady ? 1 : 0, g_fsMounted ? 1 : 0,
                  g_dataLoaded ? 1 : 0, g_audioReady ? 1 : 0, g_netReady ? 1 : 0, g_isoReady ? 1 : 0);
}

void loop() {
    DisplayDriver::tick();
    g_audio.tick();
    g_net.tick();
    g_ai.tick(isSafeForFlashWrite());
    g_voice.tick(isSafeForFlashWrite());
    pollSerialCli();

    const uint32_t now = millis();
    serviceHeroWalk(now);
    serviceLowHpHeartbeat(now);
    serviceDeferredConfigSave(now);
    serviceDeferredHeroSave(now);
    serviceDeferredWorldSave(now);

    if (now - g_lastClockMs >= kClockIntervalMs) { g_lastClockMs = now; refreshClockHud(); }
    if (now - g_lastHeartbeatMs >= kHeartbeatIntervalMs) { g_lastHeartbeatMs = now; updateHeartbeatAndTelemetry(); }
}