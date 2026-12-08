#include "ExplorationEngine.h"

#include "GameData.h"
#include "UiTheme.h"

#include <cstdio>

namespace sunkpint {

namespace {

uint32_t nextRng(uint32_t& state) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

void copyName(char* dst, size_t dstSize, const char* src) {
    if (dst == nullptr || dstSize == 0U) return;
    std::snprintf(dst, dstSize, "%s", (src != nullptr && src[0] != '\0') ? src : "Hero");
}

struct BlindOutcomeEntry {
    int8_t      hpDelta;
    int16_t     goldDelta;
    int8_t      torchDelta;
    int8_t      blockDelta;
    const char* text;
};

constexpr BlindOutcomeEntry kCritSuccessPool[] = {
    { 8,  35,  2, 4, "NAT 20 JACKPOT! +8 HP, +35G, +2 Torch, +4 BLK!"},
    { 6,  45,  1, 3, "NAT 20 LEGEND! Found a hidden cellar stash: +6 HP, +45G, +1 Torch, +3 BLK!"},
    {10,  25,  2, 5, "NAT 20 MIRACLE! Pure tavern glory: +10 HP, +25G, +2 Torch, +5 BLK!"}
};

constexpr BlindOutcomeEntry kSuccessPool[] = {
    { 6,   0,  1, 0, "Unexpectedly refreshing! +6 HP and +1 Torch."},
    { 0,  28,  0, 0, "Smooth move! Pocketed +28G from the cellar."},
    { 0,  15,  0, 4, "Found a stout iron lid! +15G and +4 BLK."},
    { 4,  18,  0, 0, "Lucky break! +4 HP and +18G."},
    { 0,  10,  2, 0, "Scorched a fresh wick! +2 Torch and +10G."},
    { 5,   0,  0, 3, "Liquid courage & grit! +5 HP and +3 BLK."},
    { 0,  32,  0, 0, "Jackpot! Scooped up +32G in loose tavern coins."},
    { 3,  12,  1, 2, "Solid hustle! +3 HP, +12G, +1 Torch, +2 BLK."}
};

constexpr BlindOutcomeEntry kFailPool[] = {
    {-4,   0,  0, 0, "That backfired hard! -4 HP."},
    {-2, -12,  0, 0, "Cellar shakedown! -2 HP and -12G."},
    { 0,   0, -1, 0, "Damp draft snuffed your flame! -1 Torch."},
    {-3,   0, -1, 0, "Slipped in stale stout! -3 HP and -1 Torch."},
    { 0, -18,  0, 0, "Your coin pouch snagged on a nail! -18G."},
    {-5,   8,  0, 0, "Took a nasty hit (-5 HP), but grabbed +8G anyway."},
    {-3,  -8,  0, 2, "Bruised ego (-3 HP, -8G), but braced for +2 BLK."},
    {-4,   0,  0, 0, "Violent cellar heartburn! -4 HP."}
};

constexpr BlindOutcomeEntry kCritFailPool[] = {
    {-6, -20, -1, 0, "NAT 1 DISASTER! -6 HP, -20G, and -1 Torch!"},
    {-7, -15,  0, 0, "NAT 1 CATASTROPHE! Face-planted into a keg: -7 HP, -15G!"},
    {-5, -25, -1, 0, "NAT 1 FUMBLE! Dropped coins and torch: -5 HP, -25G, -1 Torch!"}
};

constexpr EncounterDef kEncounters[] = {
    {"SUSPICIOUS MYSTERY KEG", "A glowing oak keg hisses beside a chalk sign: 'DO NOT TAP (AGAIN).'",
     {{"TAP SPIGOT"}, {"SHAKE KEG"}, {"INSPECT CHALK"}}},
    {"CELLAR INSPECTOR", "A bespectacled figure blocks the stairwell with a clipboard and brass bell.",
     {{"SHOW HANDS"}, {"TALK FAST"}, {"REACH POCKET"}}},
    {"HUMMING IRON BUCKET", "A soapy iron bucket vibrates on the flagstones beside a tarnished key.",
     {{"NUDGE RIM"}, {"LIFT HANDLE"}, {"CIRCLE WIDE"}}},
    {"FLOATING BARSTOOL", "A velvet barstool hovers three inches off the stones, humming a sea shanty.",
     {{"TOUCH VELVET"}, {"SPIN SEAT"}, {"MATCH TUNE"}}},
    {"DRIPPING BRASS PIPE", "A cracked brass pipe leaks neon-green foam onto a pile of tavern tokens.",
     {{"GRAB TOKENS"}, {"TURN VALVE"}, {"STEP OVER"}}},
    {"SNORING BOUNCER", "A massive ogre snores beside a velvet rope, clutching a flickering lantern.",
     {{"PULL ROPE"}, {"CHECK APRON"}, {"SLIP PAST"}}}
};

constexpr size_t kEncounterCount = sizeof(kEncounters) / sizeof(kEncounters[0]);

}  // namespace

bool ExplorationEngine::isFloorSecret(IsoTileType type) {
    return type == IsoTileType::kSecretFlagstone ||
           type == IsoTileType::kSecretRugGrate ||
           type == IsoTileType::kSecretRunePlate;
}

bool ExplorationEngine::isStepsTile(IsoTileType type) {
    return type == IsoTileType::kDoorClosed || type == IsoTileType::kDoorOpen;
}

bool ExplorationEngine::isWalkable(IsoTileType type) {
    return type == IsoTileType::kFloor ||
           type == IsoTileType::kDoorOpen ||
           type == IsoTileType::kChestOpen ||
           type == IsoTileType::kTrap ||
           type == IsoTileType::kWetFloor ||
           type == IsoTileType::kWater ||
           isFloorSecret(type);
}

uint32_t ExplorationEngine::computeRoomSeed(uint32_t dailyWorldSeed, uint8_t floorNum, uint8_t roomNum) {
    const uint32_t base  = (dailyWorldSeed != 0U) ? dailyWorldSeed : 0x5A17BEEFUL;
    const uint32_t mixed = base ^ (static_cast<uint32_t>(floorNum) << 8) ^ static_cast<uint32_t>(roomNum);
    return (mixed != 0U) ? mixed : 0x5A17BEEFUL;
}

bool ExplorationEngine::isBossRoom(uint8_t roomNum) { return roomNum >= kRoomsPerFloor; }

bool ExplorationEngine::isBreakTavernAfterFloor(uint8_t clearedFloor, uint8_t tavernInterval) {
    return (clearedFloor != 0U && tavernInterval != 0U) ? ((clearedFloor % tavernInterval) == 0U) : false;
}

bool ExplorationEngine::findPath(const IsoRoomState& room,
                                 uint8_t startCol, uint8_t startRow,
                                 uint8_t dstCol, uint8_t dstRow,
                                 IsoStepPath& outPath) {
    outPath.clear();
    if (startCol >= kIsoCols || startRow >= kIsoRows || dstCol >= kIsoCols || dstRow >= kIsoRows) return false;
    if (startCol == dstCol && startRow == dstRow) return false;
    if (room.vis[dstRow][dstCol] == IsoVisibility::kUnseen ||
        !isWalkable(room.tiles[dstRow][dstCol]) ||
        IsoRenderer::findEntityAt(room, dstCol, dstRow) >= 0) return false;

    constexpr uint8_t kCells = kIsoCols * kIsoRows;
    bool    visited[kCells] = {false};
    int8_t  parent[kCells];
    uint8_t queue[kCells];
    for (uint8_t i = 0; i < kCells; ++i) parent[i] = -1;

    const uint8_t startIdx = static_cast<uint8_t>(startRow * kIsoCols + startCol);
    const uint8_t dstIdx   = static_cast<uint8_t>(dstRow * kIsoCols + dstCol);
    uint8_t qHead = 0, qTail = 0;
    queue[qTail++] = startIdx;
    visited[startIdx] = true;

    constexpr int8_t kDc[4] = {1, -1, 0, 0};
    constexpr int8_t kDr[4] = {0, 0, 1, -1};
    bool found = false;

    while (qHead < qTail) {
        const uint8_t cur = queue[qHead++];
        if (cur == dstIdx) { found = true; break; }
        const int8_t cc = static_cast<int8_t>(cur % kIsoCols);
        const int8_t cr = static_cast<int8_t>(cur / kIsoCols);
        for (uint8_t d = 0; d < 4; ++d) {
            const int8_t nc = static_cast<int8_t>(cc + kDc[d]);
            const int8_t nr = static_cast<int8_t>(cr + kDr[d]);
            if (nc < 0 || nc >= kIsoCols || nr < 0 || nr >= kIsoRows) continue;
            const uint8_t nIdx = static_cast<uint8_t>(nr * kIsoCols + nc);
            if (visited[nIdx] || room.vis[nr][nc] == IsoVisibility::kUnseen || !isWalkable(room.tiles[nr][nc])) continue;
            if (IsoRenderer::findEntityAt(room, static_cast<uint8_t>(nc), static_cast<uint8_t>(nr)) >= 0) continue;
            visited[nIdx] = true; parent[nIdx] = static_cast<int8_t>(cur); queue[qTail++] = nIdx;
        }
    }
    if (!found) return false;

    GridCoord rev[kMaxPathSteps]{};
    uint8_t revLen = 0;
    int8_t walk = static_cast<int8_t>(dstIdx);
    while (walk != static_cast<int8_t>(startIdx) && walk >= 0 && revLen < kMaxPathSteps) {
        rev[revLen].col = static_cast<uint8_t>(walk % kIsoCols);
        rev[revLen].row = static_cast<uint8_t>(walk / kIsoCols);
        ++revLen; walk = parent[walk];
    }
    for (uint8_t i = 0; i < revLen; ++i) outPath.steps[i] = rev[revLen - 1U - i];
    outPath.length = revLen; outPath.cursor = 0;
    return outPath.length > 0U;
}

void ExplorationEngine::generateRoom(IsoRoomState& room,
                                     uint8_t floorNum, uint8_t roomNum, uint8_t torchRadius,
                                     const char* heroName, uint16_t heroHp, uint16_t heroMaxHp,
                                     const GameData& data, uint32_t seed) {
    IsoRenderer::resetRoom(room);
    room.floorNum    = floorNum;
    room.roomNum     = roomNum;
    room.torchRadius = (torchRadius < 1U) ? 1U : torchRadius;

    uint32_t rng = (seed != 0U) ? seed : 0x5A17BEEFUL;

    // Stone steps down on eastern edge instead of doors
    const uint8_t stepsRow = static_cast<uint8_t>(1U + (nextRng(rng) % (kIsoRows - 2U)));
    room.tiles[stepsRow][kIsoCols - 1U] = IsoTileType::kDoorOpen;

    const uint8_t chestRow = (stepsRow == 1U) ? 0U : static_cast<uint8_t>(kIsoRows - 1U);
    room.tiles[chestRow][kIsoCols - 1U] = IsoTileType::kChestClosed;

    const bool bossRoom     = isBossRoom(roomNum);
    const bool spawnAleStop = bossRoom || ((roomNum >= 2U) && ((nextRng(rng) % 100U) < 35U));
    if (spawnAleStop) {
        const uint8_t aleRow = (chestRow == 0U) ? static_cast<uint8_t>(kIsoRows - 1U) : 0U;
        room.tiles[aleRow][kIsoCols - 1U] = IsoTileType::kAleStop;
    }

    auto placeInterior = [&](IsoTileType type) {
        for (uint8_t tries = 0; tries < 24; ++tries) {
            const uint8_t c = static_cast<uint8_t>(1U + (nextRng(rng) % (kIsoCols - 2U)));
            const uint8_t r = static_cast<uint8_t>(nextRng(rng) % kIsoRows);
            if (room.tiles[r][c] == IsoTileType::kFloor && !(c == 0U && r == 1U)) {
                room.tiles[r][c] = type;
                return;
            }
        }
    };

    placeInterior(IsoTileType::kWall);
    placeInterior(IsoTileType::kWall);
    placeInterior(IsoTileType::kWater);
    placeInterior(IsoTileType::kWater);
    placeInterior(IsoTileType::kPit);
    placeInterior(IsoTileType::kTrap);
    placeInterior(IsoTileType::kWetFloor);
    placeInterior(IsoTileType::kSecretFlagstone);
    placeInterior(IsoTileType::kSecretRugGrate);
    placeInterior(IsoTileType::kSecretRunePlate);
    placeInterior(IsoTileType::kScenery);

    IsoEntity& hero = room.entities[room.entityCount++];
    hero.kind      = IsoEntityKind::kHero;
    hero.col       = 0; hero.row = 1;
    hero.maxHp     = (heroMaxHp > 0U) ? heroMaxHp : 24U;
    hero.hp        = (heroHp > 0U && heroHp <= hero.maxHp) ? heroHp : hero.maxHp;
    hero.accentHex = UiColors::kArcane;
    hero.alive     = true;
    copyName(hero.name, sizeof(hero.name), heroName);

    const uint8_t mobCount = data.monsterCount();
    for (uint8_t m = 0; m < 2; ++m) {
        const MonsterDef* def = nullptr;
        if (mobCount > 0U) {
            if (bossRoom && m == 0U) {
                for (uint8_t i = 0; i < mobCount; ++i) {
                    const MonsterDef* cand = data.monsterAt(i);
                    if (cand != nullptr && cand->isBoss) { def = cand; break; }
                }
            }
            if (def == nullptr) def = data.monsterAt(static_cast<uint8_t>(nextRng(rng) % mobCount));
        }

        uint8_t mc = static_cast<uint8_t>(kIsoCols - 2U), mr = static_cast<uint8_t>(1U + m);
        for (uint8_t tries = 0; tries < 28; ++tries) {
            const uint8_t c = static_cast<uint8_t>(2U + (nextRng(rng) % (kIsoCols - 3U)));
            const uint8_t r = static_cast<uint8_t>(nextRng(rng) % kIsoRows);
            if (room.tiles[r][c] == IsoTileType::kFloor && IsoRenderer::findEntityAt(room, c, r) < 0) {
                mc = c; mr = r; break;
            }
        }

        IsoEntity& foe = room.entities[room.entityCount++];
        foe.kind      = (def != nullptr && def->isBoss) ? IsoEntityKind::kBoss : IsoEntityKind::kMonster;
        foe.col       = mc; foe.row = mr;
        foe.maxHp     = (def != nullptr) ? static_cast<uint16_t>(def->maxHp + (floorNum - 1U) * 4U) : 14U;
        foe.hp        = foe.maxHp;
        foe.accentHex = (foe.kind == IsoEntityKind::kBoss) ? UiColors::kViolet : UiColors::kCrimson;
        foe.alive     = true;
        copyName(foe.name, sizeof(foe.name), (def != nullptr) ? def->name : "Cellar Rat");
    }

    IsoRenderer::updateFogOfWar(room, hero.col, hero.row);
}

const EncounterDef& ExplorationEngine::pickEncounter(uint32_t seed) {
    uint32_t rng = (seed != 0U) ? seed : 0xC0FFEE11U;
    return kEncounters[nextRng(rng) % kEncounterCount];
}

void ExplorationEngine::shuffleChoiceOrder(uint8_t outOrder[kEncounterChoiceCount], uint32_t seed) {
    for (uint8_t i = 0; i < kEncounterChoiceCount; ++i) outOrder[i] = i;
    uint32_t rng = (seed != 0U) ? seed : 0x9E3779B9U;
    for (uint8_t i = kEncounterChoiceCount - 1U; i > 0U; --i) {
        const uint8_t j = static_cast<uint8_t>(nextRng(rng) % (i + 1U));
        const uint8_t tmp = outOrder[i]; outOrder[i] = outOrder[j]; outOrder[j] = tmp;
    }
}

EncounterOutcome ExplorationEngine::resolveChoice(const EncounterDef& enc,
                                                  uint8_t choiceIdx,
                                                  int8_t classD20Bonus,
                                                  uint32_t rollSeed) {
    (void)enc;
    uint32_t rng = ((rollSeed != 0U) ? rollSeed : 0x1337D20U) ^ (static_cast<uint32_t>(choiceIdx + 1U) * 0x9E3779B9UL);

    EncounterOutcome out{};
    out.dc        = static_cast<uint8_t>(10U + (nextRng(rng) % 6U));
    out.bonus     = classD20Bonus;
    out.rawRoll   = static_cast<uint8_t>(1U + (nextRng(rng) % 20U));
    out.totalRoll = static_cast<int16_t>(out.rawRoll) + static_cast<int16_t>(classD20Bonus);
    out.success   = (out.rawRoll == 20U) || (out.rawRoll != 1U && out.totalRoll >= static_cast<int16_t>(out.dc));

    const BlindOutcomeEntry* picked = nullptr;
    if (out.rawRoll == 20U) {
        picked = &kCritSuccessPool[nextRng(rng) % (sizeof(kCritSuccessPool) / sizeof(kCritSuccessPool[0]))];
    } else if (out.rawRoll == 1U) {
        picked = &kCritFailPool[nextRng(rng) % (sizeof(kCritFailPool) / sizeof(kCritFailPool[0]))];
    } else if (out.success) {
        picked = &kSuccessPool[nextRng(rng) % (sizeof(kSuccessPool) / sizeof(kSuccessPool[0]))];
    } else {
        picked = &kFailPool[nextRng(rng) % (sizeof(kFailPool) / sizeof(kFailPool[0]))];
    }

    out.hpDelta    = picked->hpDelta;
    out.goldDelta  = picked->goldDelta;
    out.torchDelta = picked->torchDelta;
    out.blockDelta = picked->blockDelta;
    out.summary    = picked->text;
    return out;
}

}  // namespace sunkpint