#include <Arduino.h>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <esp_mac.h>

#include "AppConfig.h"
#include "AudioEngine.h"
#include "DisplayDriver.h"
#include "GameData.h"
#include "IsoRenderer.h"
#include "Protocol.h"
#include "RtcClock.h"
#include "StorageManager.h"
#include "UiShell.h"

namespace {

constexpr uint32_t kHeartbeatIntervalMs  = 2000;
constexpr uint32_t kClockIntervalMs      = 1000;
constexpr uint32_t kConfigSaveDebounceMs = 2500;
constexpr size_t   kSerialCmdBufSize     = 128;

uint32_t g_nodeId              = 0;
uint16_t g_seqNum              = 0;
uint32_t g_tapCount            = 0;
uint32_t g_lastHeartbeatMs     = 0;
uint32_t g_lastClockMs         = 0;
uint8_t  g_activeClassIdx      = 0;
uint8_t  g_currentAp           = 6;
uint8_t  g_torchRadius         = 2;
uint32_t g_bonusGold           = 0;
bool     g_configSavePending   = false;
uint32_t g_configSaveRequestMs = 0;

sunkpint::StorageManager g_storage;
sunkpint::AppConfig      g_config;
sunkpint::RtcClock       g_rtc;
sunkpint::AudioEngine    g_audio;
sunkpint::GameData       g_gameData;
sunkpint::UiShell        g_ui;
sunkpint::IsoRenderer    g_iso;
sunkpint::IsoRoomState   g_room{};
sunkpint::DiagTelemetry  g_diag{};

const sunkpint::CardDef* g_activeHand[sunkpint::kStarterDeckSize] = {
    nullptr, nullptr, nullptr, nullptr
};

bool g_displayReady = false;
bool g_fsMounted    = false;
bool g_cfgLoaded    = false;
bool g_dataLoaded   = false;
bool g_rtcReady     = false;
bool g_audioReady   = false;
bool g_isoReady     = false;

char   g_serialCmdBuf[kSerialCmdBufSize] = {0};
size_t g_serialCmdLen                    = 0;

uint32_t readEfuseNodeId() {
    uint8_t mac[6] = {0};
    esp_efuse_mac_get_default(mac);
    return (static_cast<uint32_t>(mac[2]) << 24) |
           (static_cast<uint32_t>(mac[3]) << 16) |
           (static_cast<uint32_t>(mac[4]) << 8)  |
           static_cast<uint32_t>(mac[5]);
}

uint8_t maxApForActiveClass() {
    const sunkpint::ClassDef* cls = g_gameData.classAt(g_activeClassIdx);
    return (cls != nullptr) ? cls->baseAp : 6U;
}

bool isTileWalkable(sunkpint::IsoTileType type) {
    return type == sunkpint::IsoTileType::kFloor ||
           type == sunkpint::IsoTileType::kDoorOpen ||
           type == sunkpint::IsoTileType::kChestOpen ||
           type == sunkpint::IsoTileType::kTrap ||
           type == sunkpint::IsoTileType::kWetFloor;
}

void applyConfigBrightness() {
    if (!g_displayReady) {
        return;
    }
    const uint8_t pct = g_config.data().brightness;
    const uint8_t raw = static_cast<uint8_t>((static_cast<uint16_t>(pct) * 255U) / 100U);
    DisplayDriver::setBrightness(raw);
}

void applyConfigAudio() {
    if (!g_audioReady) {
        return;
    }
    g_audio.setVolume(g_config.data().volume);
    g_audio.setMuted(g_config.data().muted);
}

void restoreClassFromConfig() {
    g_activeClassIdx = 0U;
    const uint8_t total = g_gameData.classCount();
    if (total == 0U) {
        return;
    }

    const sunkpint::ClassDef* saved = g_gameData.findClassById(g_config.data().starterClass);
    if (saved == nullptr) {
        Serial.printf("[CFG] Saved starter_class '%s' not found; defaulting to %s.\n",
                      g_config.data().starterClass, g_gameData.classAt(0U)->id);
        return;
    }

    for (uint8_t i = 0; i < total; ++i) {
        if (g_gameData.classAt(i) == saved) {
            g_activeClassIdx = i;
            Serial.printf("[CFG] Restored active class [%u/%u]: %s (%s)\n",
                          static_cast<unsigned>(i + 1U), static_cast<unsigned>(total),
                          saved->name, saved->id);
            return;
        }
    }
}

void scheduleClassSave() {
    g_configSavePending   = true;
    g_configSaveRequestMs = millis();
}

void serviceDeferredConfigSave(uint32_t now) {
    if (!g_configSavePending || (now - g_configSaveRequestMs < kConfigSaveDebounceMs)) {
        return;
    }
    if (g_audioReady && g_audio.isPlaying()) {
        return;
    }

    g_configSavePending = false;
    const sunkpint::ClassDef* cls = g_gameData.classAt(g_activeClassIdx);
    if (cls == nullptr) {
        return;
    }
    if (g_config.setStarterClass(cls->id) && g_config.save(g_storage)) {
        Serial.printf("[CFG] Persisted starter_class=%s to /config.ini\n", cls->id);
    }
}

void refreshIsoHighlights() {
    sunkpint::IsoRenderer::clearHighlights(g_room);
    if (g_room.entityCount == 0U || !g_room.entities[0].alive) {
        return;
    }

    const uint8_t hCol = g_room.entities[0].col;
    const uint8_t hRow = g_room.entities[0].row;

    for (uint8_t r = 0; r < sunkpint::kIsoRows; ++r) {
        for (uint8_t c = 0; c < sunkpint::kIsoCols; ++c) {
            if (g_room.vis[r][c] == sunkpint::IsoVisibility::kUnseen) {
                continue;
            }
            const int32_t dist = std::abs(static_cast<int32_t>(c) - static_cast<int32_t>(hCol)) +
                                 std::abs(static_cast<int32_t>(r) - static_cast<int32_t>(hRow));
            const int8_t entIdx = sunkpint::IsoRenderer::findEntityAt(g_room, c, r);
            if (entIdx > 0 && g_room.vis[r][c] == sunkpint::IsoVisibility::kLit && dist <= 2) {
                g_room.highlights[r][c] = sunkpint::IsoHighlight::kAttack;
                continue;
            }
            if (dist == 1 && entIdx < 0) {
                const sunkpint::IsoTileType t = g_room.tiles[r][c];
                if (t == sunkpint::IsoTileType::kTrap || t == sunkpint::IsoTileType::kWetFloor) {
                    g_room.highlights[r][c] = sunkpint::IsoHighlight::kHazard;
                } else if (isTileWalkable(t) ||
                           t == sunkpint::IsoTileType::kDoorClosed ||
                           t == sunkpint::IsoTileType::kChestClosed) {
                    g_room.highlights[r][c] = sunkpint::IsoHighlight::kMove;
                }
            }
        }
    }
}

void initDungeonRoom() {
    const sunkpint::ClassDef*   cls  = g_gameData.classAt(g_activeClassIdx);
    const sunkpint::MonsterDef* mobA = g_gameData.findMonsterById("goblin_bouncer");
    const sunkpint::MonsterDef* mobB = g_gameData.findMonsterById("mimic_keg");
    if (mobA == nullptr) mobA = g_gameData.monsterAt(1);
    if (mobB == nullptr) mobB = g_gameData.monsterAt(2);

    sunkpint::IsoRenderer::buildCellarDemoRoom(
        g_room,
        (cls != nullptr) ? cls->name : "Keg-Knight",
        (cls != nullptr) ? cls->baseHp : 24U,
        mobA,
        mobB
    );
    g_room.torchRadius = g_torchRadius;
    sunkpint::IsoRenderer::updateFogOfWar(g_room, g_room.entities[0].col, g_room.entities[0].row);
    refreshIsoHighlights();

    if (g_isoReady && g_ui.mode() == sunkpint::ShellMode::kDungeon) {
        g_iso.render(g_room);
    }
}

void refreshTopBar() {
    if (!g_displayReady) {
        return;
    }
    const sunkpint::AppConfigData& cfg = g_config.data();
    const sunkpint::ClassDef* cls      = g_gameData.classAt(g_activeClassIdx);
    const bool hasHero                 = (g_room.entityCount > 0U);

    sunkpint::TopBarState bar{};
    bar.isMaster = g_config.isMaster();
    bar.seatId   = cfg.seatId;
    if (cls != nullptr) {
        std::snprintf(bar.heroName, sizeof(bar.heroName), "%s", cls->name);
        bar.hp    = hasHero ? g_room.entities[0].hp : cls->baseHp;
        bar.maxHp = hasHero ? g_room.entities[0].maxHp : cls->baseHp;
        bar.ap    = g_currentAp;
        bar.maxAp = cls->baseAp;
        bar.gold  = static_cast<uint32_t>(cls->startGold) + g_bonusGold;
    } else {
        std::snprintf(bar.heroName, sizeof(bar.heroName), "%s",
                      cfg.deviceName[0] ? cfg.deviceName : "Keg-Knight");
        bar.hp    = hasHero ? g_room.entities[0].hp : 24;
        bar.maxHp = hasHero ? g_room.entities[0].maxHp : 24;
        bar.ap    = g_currentAp;
        bar.maxAp = 6;
        bar.gold  = 50U + g_bonusGold;
    }
    bar.muted = g_audioReady ? g_audio.isMuted() : cfg.muted;
    g_ui.updateTopBar(bar);
}

void setDungeonAp(uint8_t newAp) {
    const uint8_t cap = maxApForActiveClass();
    g_currentAp = (newAp > cap) ? cap : newAp;
    if (g_displayReady) {
        g_ui.setAvailableAp(g_currentAp);
        refreshTopBar();
    }
}

void syncActiveClassToUi() {
    const uint8_t total = g_gameData.classCount();
    if (total == 0U || g_activeClassIdx >= total) {
        g_activeClassIdx = 0U;
    }

    const sunkpint::ClassDef* cls = g_gameData.classAt(g_activeClassIdx);
    g_gameData.getStarterDeck(g_activeClassIdx, g_activeHand);
    g_currentAp = maxApForActiveClass();
    g_bonusGold = 0U;
    initDungeonRoom();

    if (g_displayReady) {
        g_ui.setActiveClass(cls, g_activeClassIdx, total);
        g_ui.setDungeonHand(g_activeHand, g_currentAp);
        refreshTopBar();
    }
}

void refreshDiagnosticsPanel() {
    if (!g_displayReady) {
        return;
    }
    g_diag.nodeId       = g_nodeId;
    g_diag.fsMounted    = g_fsMounted;
    g_diag.fsUsedKb     = g_fsMounted ? static_cast<uint32_t>(g_storage.usedBytes() / 1024ULL) : 0U;
    g_diag.fsTotalKb    = g_fsMounted ? static_cast<uint32_t>(g_storage.totalBytes() / 1024ULL) : 0U;
    g_diag.cfgLoaded    = g_cfgLoaded;
    g_diag.classCount   = g_gameData.classCount();
    g_diag.cardCount    = g_gameData.cardCount();
    g_diag.monsterCount = g_gameData.monsterCount();
    g_diag.curseCount   = g_gameData.curseCount();
    g_diag.rtcPresent   = g_rtc.isPresent();
    g_diag.audioReady   = g_audioReady;
    g_diag.volumePct    = g_audioReady ? g_audio.volume() : g_config.data().volume;
    g_diag.muted        = g_audioReady ? g_audio.isMuted() : g_config.data().muted;
    g_diag.tapCount     = g_tapCount;
    g_ui.updateDiagnostics(g_diag);
}

void refreshClockHud() {
    if (!g_displayReady) {
        return;
    }
    if (!g_rtc.isPresent()) {
        g_diag.rtcLowBatt = false;
        g_ui.updateClockText("NO RTC", true);
        return;
    }

    sunkpint::RtcDateTime now{};
    if (!g_rtc.read(now)) {
        g_ui.updateClockText("RTC ERR", true);
        return;
    }

    g_diag.rtcLowBatt = now.voltageLow;
    char clockBuf[16];
    std::snprintf(clockBuf, sizeof(clockBuf), "%02u:%02u:%02u%s",
                  static_cast<unsigned>(now.hour),
                  static_cast<unsigned>(now.minute),
                  static_cast<unsigned>(now.second),
                  now.voltageLow ? "!" : "");
    g_ui.updateClockText(clockBuf, now.voltageLow);
}

void reloadAllFromFs(bool forceReseed) {
    g_configSavePending = false;
    if (g_audioReady) {
        g_audio.stop();
    }
    g_storage.end();
    g_fsMounted  = g_storage.begin();
    g_cfgLoaded  = g_config.load(g_storage);
    g_dataLoaded = g_gameData.load(g_storage, forceReseed);
    g_config.logSummary();
    restoreClassFromConfig();
    applyConfigBrightness();
    applyConfigAudio();
    syncActiveClassToUi();
    refreshDiagnosticsPanel();
}

void logActiveDeck() {
    const sunkpint::ClassDef* cls = g_gameData.classAt(g_activeClassIdx);
    if (cls == nullptr) {
        Serial.println("[DATA] No active class loaded.");
        return;
    }
    Serial.printf("[DECK] %s (%s) — HP %u | AP %u/%u | %uG | d20 %+d\n",
                  cls->name, cls->title,
                  static_cast<unsigned>(cls->baseHp),
                  static_cast<unsigned>(g_currentAp),
                  static_cast<unsigned>(cls->baseAp),
                  static_cast<unsigned>(cls->startGold),
                  static_cast<int>(cls->d20Bonus));

    for (uint8_t i = 0; i < sunkpint::kStarterDeckSize; ++i) {
        const sunkpint::CardDef* c = g_activeHand[i];
        if (c != nullptr) {
            Serial.printf("  [%u] %s (%u AP | Pow %u | Rng %u): %s\n",
                          static_cast<unsigned>(i + 1U), c->name,
                          static_cast<unsigned>(c->apCost),
                          static_cast<unsigned>(c->power),
                          static_cast<unsigned>(c->range),
                          c->shortEffect);
        }
    }
}

void onIsoTileTapped(uint8_t col, uint8_t row, void*) {
    ++g_tapCount;
    g_room.selectedCol = static_cast<int8_t>(col);
    g_room.selectedRow = static_cast<int8_t>(row);

    const sunkpint::IsoVisibility vis = g_room.vis[row][col];
    char body[144];

    if (vis == sunkpint::IsoVisibility::kUnseen) {
        g_ui.setInspectorText("DARKNESS", "Unexplored cellar gloom.\nMove closer with your torch.");
        if (g_audioReady) g_audio.playTone(260, 30);
    } else {
        sunkpint::IsoEntity& hero = g_room.entities[0];
        const int32_t dist = std::abs(static_cast<int32_t>(col) - static_cast<int32_t>(hero.col)) +
                             std::abs(static_cast<int32_t>(row) - static_cast<int32_t>(hero.row));
        const int8_t entIdx = sunkpint::IsoRenderer::findEntityAt(g_room, col, row);

        if (entIdx == 0) {
            std::snprintf(body, sizeof(body), "Tile (%u,%u) | Torch R=%u\nTap an adjacent green tile to step.",
                          static_cast<unsigned>(col), static_cast<unsigned>(row),
                          static_cast<unsigned>(g_room.torchRadius));
            g_ui.setInspectorText(hero.name, body);
            if (g_audioReady) g_audio.playTone(560, 30);
        } else if (entIdx > 0 && vis == sunkpint::IsoVisibility::kLit) {
            const sunkpint::IsoEntity& foe = g_room.entities[entIdx];
            std::snprintf(body, sizeof(body), "%s | HP %u/%u\nRange: %ld tile(s).\nArm a card below to prepare attack.",
                          (foe.kind == sunkpint::IsoEntityKind::kBoss) ? "BOSS" : "MONSTER",
                          static_cast<unsigned>(foe.hp), static_cast<unsigned>(foe.maxHp),
                          static_cast<long>(dist));
            g_ui.setInspectorText(foe.name, body);
            if (g_audioReady) g_audio.playTone(480, 35);
        } else if (dist == 1) {
            sunkpint::IsoTileType& tile = g_room.tiles[row][col];
            if (tile == sunkpint::IsoTileType::kChestClosed) {
                tile = sunkpint::IsoTileType::kChestOpen;
                g_bonusGold += 15U;
                refreshTopBar();
                g_ui.setInspectorText("LOOT CHEST", "Pried open the brass chest!\nPocketed +15 unbanked gold.");
                if (g_audioReady) g_audio.playTone(880, 60);
            } else if (tile == sunkpint::IsoTileType::kDoorClosed) {
                tile = sunkpint::IsoTileType::kDoorOpen;
                g_ui.setInspectorText("DOOR BREACHED", "Heavy cellar door swings open!\nReady for Goal 3.2 room breach.");
                if (g_audioReady) g_audio.playTone(420, 55);
            } else if (isTileWalkable(tile)) {
                hero.col = col;
                hero.row = row;
                sunkpint::IsoRenderer::updateFogOfWar(g_room, hero.col, hero.row);
                if (tile == sunkpint::IsoTileType::kTrap) {
                    if (hero.hp > 2U) hero.hp -= 2U;
                    else hero.hp = 1U;
                    refreshTopBar();
                    g_ui.setInspectorText("SPIKE TRAP!", "Stepped on cellar spikes (-2 HP).\nWatch for violet hazard tiles!");
                    if (g_audioReady) g_audio.playTone(220, 70);
                } else if (tile == sunkpint::IsoTileType::kWetFloor) {
                    g_ui.setInspectorText("ALE SPILL", "Boots splash through stale IPA.\nSlick ground ahead!");
                    if (g_audioReady) g_audio.playTone(380, 40);
                } else {
                    std::snprintf(body, sizeof(body), "Moved to (%u,%u).\n%s.",
                                  static_cast<unsigned>(col), static_cast<unsigned>(row),
                                  sunkpint::IsoRenderer::tileTypeName(tile));
                    g_ui.setInspectorText("STEPPED", body);
                    if (g_audioReady) g_audio.playTone(540, 30);
                }
            } else {
                std::snprintf(body, sizeof(body), "%s blocks movement.",
                              sunkpint::IsoRenderer::tileTypeName(tile));
                g_ui.setInspectorText("BLOCKED", body);
                if (g_audioReady) g_audio.playTone(240, 35);
            }
        } else {
            std::snprintf(body, sizeof(body), "Tile (%u,%u) | Dist %ld\n%s.\nTap an adjacent tile to move.",
                          static_cast<unsigned>(col), static_cast<unsigned>(row),
                          static_cast<long>(dist),
                          sunkpint::IsoRenderer::tileTypeName(g_room.tiles[row][col]));
            g_ui.setInspectorText("TILE INSPECT", body);
            if (g_audioReady) g_audio.playTone(460, 25);
        }
    }

    refreshIsoHighlights();
    if (g_isoReady) {
        g_iso.render(g_room);
    }
    refreshDiagnosticsPanel();
    Serial.printf("[ISO] Tap tile (%u,%u) vis=%u\n",
                  static_cast<unsigned>(col), static_cast<unsigned>(row),
                  static_cast<unsigned>(vis));
}

void applyShellModeHooks(sunkpint::ShellMode mode) {
    const bool inDungeon = (mode == sunkpint::ShellMode::kDungeon);
    setDungeonAp(maxApForActiveClass());
    if (g_isoReady) {
        g_iso.setVisible(inDungeon);
        if (inDungeon) {
            g_iso.render(g_room);
        }
    }
}

void onShellModeChanged(sunkpint::ShellMode newMode) {
    ++g_tapCount;
    applyShellModeHooks(newMode);
    if (g_audioReady) {
        g_audio.playTone(newMode == sunkpint::ShellMode::kDungeon ? 440 : 587, 55);
    }
    Serial.printf("[UI] Mode switched to %s (AP %u/%u)\n",
                  newMode == sunkpint::ShellMode::kDungeon ? "DUNGEON" : "TAVERN",
                  static_cast<unsigned>(g_currentAp),
                  static_cast<unsigned>(maxApForActiveClass()));
    refreshDiagnosticsPanel();
}

void onShellCycleClass() {
    ++g_tapCount;
    const uint8_t total = g_gameData.classCount();
    if (total == 0U) {
        return;
    }
    g_activeClassIdx = static_cast<uint8_t>((g_activeClassIdx + 1U) % total);
    if (g_audioReady) {
        g_audio.playTone(620, 40);
    }
    syncActiveClassToUi();
    scheduleClassSave();
    logActiveDeck();
    refreshDiagnosticsPanel();
}

void onShellDockTapped(sunkpint::ShellMode mode, uint8_t slotIdx) {
    ++g_tapCount;
    if (g_audioReady) {
        g_audio.playTone(static_cast<uint16_t>(520U + slotIdx * 70U), 35);
    }
    Serial.printf("[UI] %s dock slot %u tapped (total taps=%lu)\n",
                  mode == sunkpint::ShellMode::kDungeon ? "DUNGEON" : "TAVERN",
                  static_cast<unsigned>(slotIdx + 1U),
                  static_cast<unsigned long>(g_tapCount));
    refreshDiagnosticsPanel();
}

void onShellCardPlayed(uint8_t slotIdx) {
    ++g_tapCount;
    if (slotIdx >= sunkpint::kStarterDeckSize) {
        return;
    }
    const sunkpint::CardDef* card = g_activeHand[slotIdx];
    if (card == nullptr || card->kind == sunkpint::CardKind::kCurse || g_currentAp < card->apCost) {
        return;
    }

    setDungeonAp(static_cast<uint8_t>(g_currentAp - card->apCost));
    g_ui.animateCardPlay(slotIdx, true);

    char msg[128];
    std::snprintf(msg, sizeof(msg), "Played %s (-%u AP).\nRemaining AP: %u/%u.\n%s",
                  card->name, static_cast<unsigned>(card->apCost),
                  static_cast<unsigned>(g_currentAp), static_cast<unsigned>(maxApForActiveClass()),
                  (g_currentAp == 0U) ? "Out of AP! Return to Tavern or run AP CLI." : card->shortEffect);
    g_ui.setInspectorText("CARD CAST", msg);

    if (g_audioReady) {
        g_audio.playTone(760, 65);
    }
    Serial.printf("[CARD] PLAY slot %u: %s (-%u AP -> %u/%u)\n",
                  static_cast<unsigned>(slotIdx + 1U), card->name,
                  static_cast<unsigned>(card->apCost),
                  static_cast<unsigned>(g_currentAp),
                  static_cast<unsigned>(maxApForActiveClass()));
    refreshDiagnosticsPanel();
}

void onShellCardDiscarded(uint8_t slotIdx) {
    ++g_tapCount;
    if (slotIdx >= sunkpint::kStarterDeckSize) {
        return;
    }
    const sunkpint::CardDef* card = g_activeHand[slotIdx];
    g_ui.animateCardDiscard(slotIdx, true);

    char msg[96];
    std::snprintf(msg, sizeof(msg), "Discarded %s.\nRedrawing slot %u...",
                  (card != nullptr) ? card->name : "card",
                  static_cast<unsigned>(slotIdx + 1U));
    g_ui.setInspectorText("DISCARDED", msg);

    if (g_audioReady) {
        g_audio.playTone(300, 60);
    }
    Serial.printf("[CARD] DISCARD slot %u: %s\n",
                  static_cast<unsigned>(slotIdx + 1U),
                  (card != nullptr) ? card->name : "<empty>");
    refreshDiagnosticsPanel();
}

void onShellMuteToggled() {
    ++g_tapCount;
    if (!g_audioReady) {
        return;
    }
    const bool nextMuted = !g_audio.isMuted();
    g_audio.setMuted(nextMuted);
    if (!nextMuted) {
        g_audio.playTone(660, 45);
    }
    refreshTopBar();
    refreshDiagnosticsPanel();
    Serial.printf("[AUDIO] Mute=%s\n", nextMuted ? "ON" : "OFF");
}

void onShellTestAudio() {
    ++g_tapCount;
    if (g_audioReady) {
        g_audio.playTestChime();
        Serial.println("[AUDIO] Queued test chime from Diagnostics.");
    }
    refreshDiagnosticsPanel();
}

void onShellReloadFs() {
    ++g_tapCount;
    Serial.println("[FS] Reloading LittleFS, /config.ini & /game_data from Diagnostics...");
    reloadAllFromFs(false);
}

void updateHeartbeatAndTelemetry() {
    MeshProto::HeartbeatPayload hb{};
    hb.role = static_cast<uint8_t>(MeshProto::NodeRole::CROWPANEL_HMI);
    std::snprintf(hb.shortName, MeshProto::SHORT_NAME_LEN, "%s", "CTRL");
    hb.uptimeSec   = millis() / 1000;
    hb.batteryMv   = 0;
    hb.radioTempC  = static_cast<int8_t>(temperatureRead());
    hb.freeHeapKb  = static_cast<uint16_t>(ESP.getFreeHeap() / 1024);
    hb.freePsramKb = static_cast<uint16_t>(ESP.getFreePsram() / 1024);

    MeshProto::Frame frame{};
    const size_t wireLen = MeshProto::packFrame(
        frame, MeshProto::MsgType::HEARTBEAT, g_nodeId, 0xFFFFFFFF, g_seqNum++, hb
    );

    MeshProto::Frame verified{};
    const uint8_t* rawWire = reinterpret_cast<const uint8_t*>(&frame.header);
    const bool ok = (wireLen > 0) && MeshProto::validateRawFrame(rawWire, wireLen, verified);

    g_diag.uptimeSec   = hb.uptimeSec;
    g_diag.seqNum      = verified.header.seqNum;
    g_diag.crcOk       = ok;
    g_diag.freeHeapKb  = hb.freeHeapKb;
    g_diag.freePsramKb = hb.freePsramKb;

    if (g_ui.isDiagnosticsOpen()) {
        refreshDiagnosticsPanel();
    }

    Serial.printf("[CrowPanel 5.0] Node=0x%08lX | Seq=%u | WireLen=%u | CRC_OK=%d | PSRAM=%uKB\n",
                  static_cast<unsigned long>(g_nodeId),
                  verified.header.seqNum,
                  static_cast<unsigned int>(wireLen),
                  ok ? 1 : 0,
                  hb.freePsramKb);
}

bool startsWithIgnoreCase(const char* str, const char* prefix) {
    while (*prefix != '\0') {
        if (*str == '\0' ||
            std::tolower(static_cast<unsigned char>(*str)) !=
            std::tolower(static_cast<unsigned char>(*prefix))) {
            return false;
        }
        ++str;
        ++prefix;
    }
    return true;
}

const char* skipSpaces(const char* p) {
    while (*p != '\0' && std::isspace(static_cast<unsigned char>(*p))) {
        ++p;
    }
    return p;
}

void handleSerialCommand(char* line) {
    while (*line != '\0' && std::isspace(static_cast<unsigned char>(*line))) {
        ++line;
    }
    size_t len = std::strlen(line);
    while (len > 0 && std::isspace(static_cast<unsigned char>(line[len - 1]))) {
        line[--len] = '\0';
    }
    if (len == 0) {
        return;
    }

    if (startsWithIgnoreCase(line, "I2CSCAN") && line[7] == '\0') {
        sunkpint::RtcClock::logI2cBusScan();
        return;
    }
    if (startsWithIgnoreCase(line, "DIAG") && line[4] == '\0') {
        g_ui.openDiagnostics(!g_ui.isDiagnosticsOpen());
        refreshDiagnosticsPanel();
        return;
    }
    if (startsWithIgnoreCase(line, "DECK") && line[4] == '\0') {
        logActiveDeck();
        return;
    }
    if (startsWithIgnoreCase(line, "ROOM") && line[4] == '\0') {
        g_bonusGold = 0U;
        initDungeonRoom();
        refreshTopBar();
        Serial.println("[ISO] Reset cellar demo room.");
        return;
    }
    if (startsWithIgnoreCase(line, "RESEED") && line[6] == '\0') {
        Serial.println("[DATA] Force-reseeding /game_data/*.json from built-in defaults...");
        reloadAllFromFs(true);
        return;
    }
    if (startsWithIgnoreCase(line, "FOG") && (line[3] == '\0' || std::isspace(static_cast<unsigned char>(line[3])))) {
        const char* arg = skipSpaces(line + 3);
        if (*arg == '\0') {
            Serial.printf("[ISO] Torch radius=%u\n", static_cast<unsigned>(g_torchRadius));
        } else {
            char* endPtr = nullptr;
            const unsigned long r = std::strtoul(arg, &endPtr, 10);
            if (endPtr != arg && *endPtr == '\0' && r >= 1UL && r <= 5UL) {
                g_torchRadius      = static_cast<uint8_t>(r);
                g_room.torchRadius = g_torchRadius;
                sunkpint::IsoRenderer::updateFogOfWar(g_room, g_room.entities[0].col, g_room.entities[0].row);
                refreshIsoHighlights();
                if (g_isoReady && g_ui.mode() == sunkpint::ShellMode::kDungeon) {
                    g_iso.render(g_room);
                }
                Serial.printf("[ISO] Torch radius set to %u\n", static_cast<unsigned>(g_torchRadius));
            } else {
                Serial.println("[ISO] Usage: FOG [1-5]");
            }
        }
        return;
    }
    if (startsWithIgnoreCase(line, "AP") && (line[2] == '\0' || std::isspace(static_cast<unsigned char>(line[2])))) {
        const char* arg = skipSpaces(line + 2);
        const uint8_t cap = maxApForActiveClass();
        if (*arg == '\0') {
            setDungeonAp(cap);
            Serial.printf("[CARD] AP refilled to %u/%u\n", static_cast<unsigned>(g_currentAp), static_cast<unsigned>(cap));
        } else {
            char* endPtr = nullptr;
            const unsigned long val = std::strtoul(arg, &endPtr, 10);
            if (endPtr != arg && *endPtr == '\0' && val <= cap) {
                setDungeonAp(static_cast<uint8_t>(val));
                Serial.printf("[CARD] AP set to %u/%u\n", static_cast<unsigned>(g_currentAp), static_cast<unsigned>(cap));
            } else {
                Serial.printf("[CARD] Usage: AP [0-%u]\n", static_cast<unsigned>(cap));
            }
        }
        return;
    }
    if (startsWithIgnoreCase(line, "CLASS") && (line[5] == '\0' || std::isspace(static_cast<unsigned char>(line[5])))) {
        const char* arg = skipSpaces(line + 5);
        const uint8_t total = g_gameData.classCount();
        if (*arg == '\0') {
            for (uint8_t i = 0; i < total; ++i) {
                const sunkpint::ClassDef* c = g_gameData.classAt(i);
                Serial.printf(" %c [%u] %s — %s (HP %u, AP %u, %uG)\n",
                              (i == g_activeClassIdx) ? '*' : ' ',
                              static_cast<unsigned>(i + 1U), c->name, c->title,
                              static_cast<unsigned>(c->baseHp), static_cast<unsigned>(c->baseAp),
                              static_cast<unsigned>(c->startGold));
            }
        } else {
            char* endPtr = nullptr;
            const unsigned long pick = std::strtoul(arg, &endPtr, 10);
            if (endPtr != arg && *endPtr == '\0' && pick >= 1UL && pick <= total) {
                g_activeClassIdx = static_cast<uint8_t>(pick - 1UL);
                syncActiveClassToUi();
                scheduleClassSave();
                logActiveDeck();
            } else {
                Serial.printf("[DATA] Usage: CLASS [1-%u]\n", static_cast<unsigned>(total));
            }
        }
        return;
    }
    if (startsWithIgnoreCase(line, "MODE") && std::isspace(static_cast<unsigned char>(line[4]))) {
        const char* arg = skipSpaces(line + 4);
        if (startsWithIgnoreCase(arg, "dungeon") && arg[7] == '\0') {
            g_ui.setMode(sunkpint::ShellMode::kDungeon);
            applyShellModeHooks(sunkpint::ShellMode::kDungeon);
            Serial.println("[UI] Mode set to DUNGEON.");
        } else if (startsWithIgnoreCase(arg, "tavern") && arg[6] == '\0') {
            g_ui.setMode(sunkpint::ShellMode::kTavern);
            applyShellModeHooks(sunkpint::ShellMode::kTavern);
            Serial.println("[UI] Mode set to TAVERN.");
        } else {
            Serial.println("[UI] Usage: MODE tavern | MODE dungeon");
        }
        return;
    }
    if (startsWithIgnoreCase(line, "BEEP") && (line[4] == '\0' || std::isspace(static_cast<unsigned char>(line[4])))) {
        const char* arg = skipSpaces(line + 4);
        if (*arg == '\0') {
            g_audio.playTestChime();
            Serial.println("[AUDIO] Queued test chime.");
        } else {
            unsigned int freq = 0, dur = 0;
            if (std::sscanf(arg, "%u %u", &freq, &dur) == 2 && freq >= 50 && freq <= 8000 && dur > 0 && dur <= 5000) {
                g_audio.playTone(static_cast<uint16_t>(freq), static_cast<uint16_t>(dur));
                Serial.printf("[AUDIO] Queued tone %u Hz for %u ms.\n", freq, dur);
            } else {
                Serial.println("[AUDIO] Usage: BEEP  OR  BEEP <freqHz 50-8000> <durationMs 1-5000>");
            }
        }
        return;
    }
    if (startsWithIgnoreCase(line, "VOL") && (line[3] == '\0' || std::isspace(static_cast<unsigned char>(line[3])))) {
        const char* arg = skipSpaces(line + 3);
        if (*arg == '\0') {
            Serial.printf("[AUDIO] Volume=%u%%, Muted=%s\n",
                          static_cast<unsigned>(g_audio.volume()), g_audio.isMuted() ? "yes" : "no");
        } else {
            char* endPtr = nullptr;
            const unsigned long val = std::strtoul(arg, &endPtr, 10);
            if (endPtr != arg && *endPtr == '\0' && val <= 100UL) {
                g_audio.setVolume(static_cast<uint8_t>(val));
                refreshDiagnosticsPanel();
                Serial.printf("[AUDIO] Volume set to %lu%%\n", val);
            } else {
                Serial.println("[AUDIO] Usage: VOL <0-100>");
            }
        }
        return;
    }
    if (startsWithIgnoreCase(line, "MUTE") && line[4] == '\0') {
        onShellMuteToggled();
        return;
    }
    if (startsWithIgnoreCase(line, "STOP") && line[4] == '\0') {
        g_audio.stop();
        Serial.println("[AUDIO] Playback stopped.");
        return;
    }
    if (startsWithIgnoreCase(line, "PLAY") && std::isspace(static_cast<unsigned char>(line[4]))) {
        const char* path = skipSpaces(line + 4);
        if (path[0] == '/') {
            Serial.printf("[AUDIO] %s WAV: %s\n", g_audio.playWav(path) ? "Queued" : "Failed to queue", path);
        } else {
            Serial.println("[AUDIO] Usage: PLAY /audio/sfx/example.wav");
        }
        return;
    }
    if (startsWithIgnoreCase(line, "TIME") && (line[4] == '\0' || std::isspace(static_cast<unsigned char>(line[4])))) {
        const char* arg = skipSpaces(line + 4);
        if (*arg == '\0') {
            sunkpint::RtcDateTime now{};
            if (g_rtc.read(now)) {
                char iso[24];
                sunkpint::RtcClock::formatIso(now, iso, sizeof(iso));
                Serial.printf("[RTC] Current time: %s (VL=%d)\n", iso, now.voltageLow ? 1 : 0);
            } else {
                Serial.println("[RTC] Unable to read RTC.");
            }
            return;
        }
        sunkpint::RtcDateTime target{};
        if (!sunkpint::RtcClock::parseIsoDateTime(arg, target)) {
            Serial.println("[RTC] Usage: TIME YYYY-MM-DD HH:MM:SS");
            return;
        }
        if (g_rtc.write(target)) {
            char iso[24];
            sunkpint::RtcClock::formatIso(target, iso, sizeof(iso));
            Serial.printf("[RTC] Updated RTC to %s\n", iso);
            refreshClockHud();
        } else {
            Serial.println("[RTC] ERROR: Failed writing time to PCF8563 (0x51).");
        }
        return;
    }

    Serial.println("[CLI] Commands: CLASS [1-8] | DECK | AP [0-6] | FOG [1-5] | ROOM | RESEED | MODE tavern|dungeon | DIAG | TIME | I2CSCAN | BEEP | VOL | MUTE | PLAY | STOP");
}

void pollSerialCli() {
    while (Serial.available() > 0) {
        const char ch = static_cast<char>(Serial.read());
        if (ch == '\r' || ch == '\n') {
            if (g_serialCmdLen > 0) {
                g_serialCmdBuf[g_serialCmdLen] = '\0';
                handleSerialCommand(g_serialCmdBuf);
                g_serialCmdLen = 0;
            }
        } else if (g_serialCmdLen + 1 < kSerialCmdBufSize) {
            g_serialCmdBuf[g_serialCmdLen++] = ch;
        }
    }
}

}  // namespace

void setup() {
    Serial.begin(115200);
    delay(1000);
    g_nodeId = readEfuseNodeId();

    Serial.println("=== CrowPanel Advance 5.0: Booting Display, I2C & LVGL ===");
    g_displayReady = DisplayDriver::init();

    Serial.println("=== CrowPanel Advance 5.0: Probing Onboard RTC ===");
    sunkpint::RtcClock::logI2cBusScan();
    g_rtcReady = g_rtc.begin(true);

    Serial.println("=== CrowPanel Advance 5.0: Mounting LittleFS, Config & GameData ===");
    g_fsMounted  = g_storage.begin();
    g_cfgLoaded  = g_config.load(g_storage);
    g_dataLoaded = g_gameData.load(g_storage, false);
    g_config.logSummary();
    restoreClassFromConfig();
    applyConfigBrightness();

    Serial.println("=== CrowPanel Advance 5.0: Starting I2S Audio Engine ===");
    g_audioReady = g_audio.begin(&g_storage, DisplayDriver::setAmpEnabled);
    applyConfigAudio();

    if (g_displayReady) {
        sunkpint::ShellCallbacks cb{};
        cb.onModeChanged    = onShellModeChanged;
        cb.onDockSlotTapped = onShellDockTapped;
        cb.onCardPlayed     = onShellCardPlayed;
        cb.onCardDiscarded  = onShellCardDiscarded;
        cb.onCycleClass     = onShellCycleClass;
        cb.onMuteToggled    = onShellMuteToggled;
        cb.onTestAudio      = onShellTestAudio;
        cb.onReloadFs       = onShellReloadFs;
        g_ui.init(cb);
        g_isoReady = g_iso.init(g_ui.stageContainer(), onIsoTileTapped, nullptr);
        syncActiveClassToUi();
        refreshClockHud();
        refreshDiagnosticsPanel();
    } else {
        Serial.println("[CrowPanel 5.0] FATAL: DisplayDriver::init() failed.");
    }

    updateHeartbeatAndTelemetry();
    Serial.printf("[CrowPanel 5.0] Boot complete (Display=%d, RTC=%d, FS=%d, Data=%d, Audio=%d, Iso=%d)\n",
                  g_displayReady ? 1 : 0, g_rtcReady ? 1 : 0, g_fsMounted ? 1 : 0,
                  g_dataLoaded ? 1 : 0, g_audioReady ? 1 : 0, g_isoReady ? 1 : 0);

    if (g_audioReady) {
        g_audio.playTestChime();
    }
}

void loop() {
    DisplayDriver::tick();
    g_audio.tick();
    pollSerialCli();

    const uint32_t now = millis();
    serviceDeferredConfigSave(now);

    if (now - g_lastClockMs >= kClockIntervalMs) {
        g_lastClockMs = now;
        refreshClockHud();
    }

    if (now - g_lastHeartbeatMs >= kHeartbeatIntervalMs) {
        g_lastHeartbeatMs = now;
        updateHeartbeatAndTelemetry();
    }
}