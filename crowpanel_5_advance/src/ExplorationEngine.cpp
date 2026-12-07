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

constexpr EncounterDef kEncounters[] = {
    {
        "SUSPICIOUS MYSTERY KEG",
        "A glowing oak keg hisses in the corner. A chalk sign reads: 'DO NOT TAP (AGAIN).'",
        {
            {"CHUG IT", 12, 6, 0, 1, "Liquid courage! +6 HP and +1 Torch.",
             -4, 0, 0, "Violent heartburn! -4 HP."},
            {"SIPHON GOLD", 14, 0, 25, 0, "Fished out 25G of tipsy coins!",
             -2, 0, 0, "Keg burped acid! -2 HP."},
            {"LEAVE IT", 0, 0, 5, 0, "Smart move. Found 5G by the spigot.",
             0, 0, 0, ""}
        }
    },
    {
        "TAX-AUDIT GOBLIN",
        "A goblin in spectacles blocks the hall with a clipboard: 'Unreported tavern loot!'",
        {
            {"INTIMIDATE", 13, 0, 20, 0, "He drops his coin pouch (+20G) and flees!",
             -3, -10, 0, "He fines you -10G and whacks your shin (-3 HP)."},
            {"FORGE RECEIPT", 11, 0, 15, 0, "Approved! Tax refund of +15G!",
             0, -12, 0, "Audit failed! Confiscated -12G."},
            {"PAY BRIBE", 0, 0, -5, 1, "Paid 5G; he lends you a fresh torch (+1).",
             0, 0, 0, ""}
        }
    },
    {
        "SENTIENT MOP BUCKET",
        "A soapy iron bucket growls at your boots, guarding a shiny cellar key.",
        {
            {"KICK BUCKET", 11, 0, 18, 0, "Splash! Grabbed +18G from the suds.",
             -3, 0, 0, "Slipped hard on the stones! -3 HP."},
            {"PET HANDLE", 13, 5, 10, 0, "It purrs! Healed +5 HP and +10G.",
             -2, 0, 0, "It bit your thumb! -2 HP."},
            {"STEP AROUND", 0, 2, 0, 0, "Caught your breath safely (+2 HP).",
             0, 0, 0, ""}
        }
    },
    {
        "CURSED BARSTOOL",
        "A velvet barstool floats three inches off the flagstones, humming a sea shanty.",
        {
            {"TAKE A SEAT", 14, 8, 15, 0, "Best nap ever! +8 HP and +15G.",
             -5, 0, 0, "It bucked you into a pillar! -5 HP."},
            {"PRY VELVET", 12, 0, 22, 0, "Stash of +22G sewn under the cushion!",
             0, 0, -1, "Static shock snuffs your torch (-1 Torch)."},
            {"HUM ALONG", 0, 0, 0, 1, "The stool cheers up and brightens your torch (+1).",
             0, 0, 0, ""}
        }
    },
    {
        "ARCANE SLUDGE PIPE",
        "A cracked brass pipe drips neon-green ale onto a pile of tavern tokens.",
        {
            {"SCOOP TOKENS", 13, 0, 30, 0, "Fast hands! Pocketed +30G!",
             -4, 0, 0, "Sludge burned your sleeves! -4 HP."},
            {"PATCH PIPE", 11, 4, 10, 1, "Heroic plumbing! +4 HP, +10G, +1 Torch.",
             -2, 0, 0, "Pipe sprayed your face! -2 HP."},
            {"KEEP WALKING", 0, 1, 0, 0, "No sludge on your boots (+1 HP).",
             0, 0, 0, ""}
        }
    },
    {
        "SLEEPING OGRE BOUNCER",
        "A massive ogre snores beside a velvet rope, clutching a glowing lantern.",
        {
            {"SWIPE LANTERN", 14, 0, 15, 2, "Yoinked +2 Torch and +15G!",
             -5, 0, 0, "He swatted you in his sleep! -5 HP."},
            {"PICKPOCKET", 12, 0, 25, 0, "Clean lift! +25G from his apron.",
             -3, 0, 0, "He rolled onto your foot! -3 HP."},
            {"TIPTOE PAST", 0, 0, 5, 0, "Snuck past and found 5G on the floor.",
             0, 0, 0, ""}
        }
    }
};

constexpr size_t kEncounterCount = sizeof(kEncounters) / sizeof(kEncounters[0]);

}  // namespace

bool ExplorationEngine::isWalkable(IsoTileType type) {
    return type == IsoTileType::kFloor ||
           type == IsoTileType::kDoorOpen ||
           type == IsoTileType::kChestOpen ||
           type == IsoTileType::kTrap ||
           type == IsoTileType::kWetFloor;
}

uint32_t ExplorationEngine::computeRoomSeed(uint32_t dailyWorldSeed, uint8_t floorNum, uint8_t roomNum) {
    const uint32_t base = (dailyWorldSeed != 0U) ? dailyWorldSeed : 0x5A17BEEFUL;
    const uint32_t mixed = base ^ (static_cast<uint32_t>(floorNum) << 8) ^ static_cast<uint32_t>(roomNum);
    return (mixed != 0U) ? mixed : 0x5A17BEEFUL;
}

bool ExplorationEngine::isBossRoom(uint8_t roomNum) {
    return roomNum >= kRoomsPerFloor;
}

bool ExplorationEngine::isBreakTavernAfterFloor(uint8_t clearedFloor, uint8_t tavernInterval) {
    if (clearedFloor == 0U || tavernInterval == 0U) return false;
    return (clearedFloor % tavernInterval) == 0U;
}

bool ExplorationEngine::findPath(const IsoRoomState& room,
                                 uint8_t startCol,
                                 uint8_t startRow,
                                 uint8_t dstCol,
                                 uint8_t dstRow,
                                 IsoStepPath& outPath) {
    outPath.clear();
    if (startCol >= kIsoCols || startRow >= kIsoRows || dstCol >= kIsoCols || dstRow >= kIsoRows) {
        return false;
    }
    if (startCol == dstCol && startRow == dstRow) {
        return false;
    }
    if (room.vis[dstRow][dstCol] == IsoVisibility::kUnseen ||
        !isWalkable(room.tiles[dstRow][dstCol]) ||
        IsoRenderer::findEntityAt(room, dstCol, dstRow) >= 0) {
        return false;
    }

    constexpr uint8_t kCells = kIsoCols * kIsoRows;
    bool    visited[kCells]  = {false};
    int8_t  parent[kCells];
    uint8_t queue[kCells];
    for (uint8_t i = 0; i < kCells; ++i) parent[i] = -1;

    const uint8_t startIdx = static_cast<uint8_t>(startRow * kIsoCols + startCol);
    const uint8_t dstIdx   = static_cast<uint8_t>(dstRow * kIsoCols + dstCol);

    uint8_t qHead = 0, qTail = 0;
    queue[qTail++]    = startIdx;
    visited[startIdx] = true;

    constexpr int8_t kDc[4] = {1, -1, 0, 0};
    constexpr int8_t kDr[4] = {0, 0, 1, -1};

    bool found = false;
    while (qHead < qTail) {
        const uint8_t cur = queue[qHead++];
        if (cur == dstIdx) {
            found = true;
            break;
        }
        const int8_t cc = static_cast<int8_t>(cur % kIsoCols);
        const int8_t cr = static_cast<int8_t>(cur / kIsoCols);

        for (uint8_t d = 0; d < 4; ++d) {
            const int8_t nc = static_cast<int8_t>(cc + kDc[d]);
            const int8_t nr = static_cast<int8_t>(cr + kDr[d]);
            if (nc < 0 || nc >= kIsoCols || nr < 0 || nr >= kIsoRows) continue;

            const uint8_t nIdx = static_cast<uint8_t>(nr * kIsoCols + nc);
            if (visited[nIdx]) continue;
            if (room.vis[nr][nc] == IsoVisibility::kUnseen) continue;
            if (!isWalkable(room.tiles[nr][nc])) continue;
            if (IsoRenderer::findEntityAt(room, static_cast<uint8_t>(nc), static_cast<uint8_t>(nr)) >= 0) {
                continue;
            }

            visited[nIdx]  = true;
            parent[nIdx]   = static_cast<int8_t>(cur);
            queue[qTail++] = nIdx;
        }
    }

    if (!found) return false;

    GridCoord rev[kMaxPathSteps]{};
    uint8_t   revLen = 0;
    int8_t    walk   = static_cast<int8_t>(dstIdx);
    while (walk != static_cast<int8_t>(startIdx) && walk >= 0 && revLen < kMaxPathSteps) {
        rev[revLen].col = static_cast<uint8_t>(walk % kIsoCols);
        rev[revLen].row = static_cast<uint8_t>(walk / kIsoCols);
        ++revLen;
        walk = parent[walk];
    }

    for (uint8_t i = 0; i < revLen; ++i) {
        outPath.steps[i] = rev[revLen - 1U - i];
    }
    outPath.length = revLen;
    outPath.cursor = 0;
    return outPath.length > 0U;
}

void ExplorationEngine::generateRoom(IsoRoomState& room,
                                     uint8_t floorNum,
                                     uint8_t roomNum,
                                     uint8_t torchRadius,
                                     const char* heroName,
                                     uint16_t heroHp,
                                     uint16_t heroMaxHp,
                                     const GameData& data,
                                     uint32_t seed) {
    IsoRenderer::resetRoom(room);
    room.floorNum    = floorNum;
    room.roomNum     = roomNum;
    room.torchRadius = (torchRadius < 1U) ? 1U : torchRadius;

    uint32_t rng = (seed != 0U) ? seed : 0x5A17BEEFUL;

    const uint8_t doorRow  = static_cast<uint8_t>(1U + (nextRng(rng) % 2U));
    room.tiles[doorRow][4] = IsoTileType::kDoorClosed;

    const uint8_t chestRow  = (doorRow == 1U) ? 0U : 3U;
    room.tiles[chestRow][4] = IsoTileType::kChestClosed;

    const bool bossRoom     = isBossRoom(roomNum);
    const bool spawnAleStop = bossRoom || ((roomNum >= 2U) && ((nextRng(rng) % 100U) < 35U));
    if (spawnAleStop) {
        const uint8_t aleRow  = (chestRow == 0U) ? 3U : 0U;
        room.tiles[aleRow][4] = IsoTileType::kAleStop;
    }

    auto placeInterior = [&](IsoTileType type) {
        for (uint8_t tries = 0; tries < 16; ++tries) {
            const uint8_t c = static_cast<uint8_t>(1U + (nextRng(rng) % 3U));
            const uint8_t r = static_cast<uint8_t>(nextRng(rng) % kIsoRows);
            if (room.tiles[r][c] == IsoTileType::kFloor) {
                room.tiles[r][c] = type;
                return;
            }
        }
    };
    placeInterior(IsoTileType::kWall);
    placeInterior(IsoTileType::kWall);
    placeInterior(IsoTileType::kTrap);
    placeInterior(IsoTileType::kWetFloor);
    placeInterior(IsoTileType::kPit);

    IsoEntity& hero = room.entities[room.entityCount++];
    hero.kind       = IsoEntityKind::kHero;
    hero.col        = 0;
    hero.row        = 1;
    hero.maxHp      = (heroMaxHp > 0U) ? heroMaxHp : 24U;
    hero.hp         = (heroHp > 0U && heroHp <= hero.maxHp) ? heroHp : hero.maxHp;
    hero.accentHex  = UiColors::kArcane;
    hero.alive      = true;
    copyName(hero.name, sizeof(hero.name), heroName);

    const uint8_t mobCount = data.monsterCount();
    for (uint8_t m = 0; m < 2; ++m) {
        const MonsterDef* def = nullptr;
        if (mobCount > 0U) {
            if (bossRoom && m == 0U) {
                for (uint8_t i = 0; i < mobCount; ++i) {
                    const MonsterDef* cand = data.monsterAt(i);
                    if (cand != nullptr && cand->isBoss) {
                        def = cand;
                        break;
                    }
                }
            }
            if (def == nullptr) {
                def = data.monsterAt(static_cast<uint8_t>(nextRng(rng) % mobCount));
            }
        }

        uint8_t mc = 3, mr = (m == 0U) ? 1U : 2U;
        for (uint8_t tries = 0; tries < 20; ++tries) {
            const uint8_t c = static_cast<uint8_t>(2U + (nextRng(rng) % 2U));
            const uint8_t r = static_cast<uint8_t>(nextRng(rng) % kIsoRows);
            if (room.tiles[r][c] == IsoTileType::kFloor && IsoRenderer::findEntityAt(room, c, r) < 0) {
                mc = c;
                mr = r;
                break;
            }
        }

        IsoEntity& foe = room.entities[room.entityCount++];
        foe.kind       = (def != nullptr && def->isBoss) ? IsoEntityKind::kBoss : IsoEntityKind::kMonster;
        foe.col        = mc;
        foe.row        = mr;
        foe.maxHp      = (def != nullptr) ? static_cast<uint16_t>(def->maxHp + (floorNum - 1U) * 4U) : 14U;
        foe.hp         = foe.maxHp;
        foe.accentHex  = (foe.kind == IsoEntityKind::kBoss) ? UiColors::kViolet : UiColors::kCrimson;
        foe.alive      = true;
        copyName(foe.name, sizeof(foe.name), (def != nullptr) ? def->name : "Cellar Rat");
    }

    IsoRenderer::updateFogOfWar(room, hero.col, hero.row);
}

const EncounterDef& ExplorationEngine::pickEncounter(uint32_t seed) {
    uint32_t rng = (seed != 0U) ? seed : 0xC0FFEE11U;
    return kEncounters[nextRng(rng) % kEncounterCount];
}

void ExplorationEngine::shuffleChoiceOrder(uint8_t outOrder[kEncounterChoiceCount], uint32_t seed) {
    for (uint8_t i = 0; i < kEncounterChoiceCount; ++i) {
        outOrder[i] = i;
    }
    uint32_t rng = (seed != 0U) ? seed : 0x9E3779B9U;
    for (uint8_t i = kEncounterChoiceCount - 1U; i > 0U; --i) {
        const uint8_t j   = static_cast<uint8_t>(nextRng(rng) % (i + 1U));
        const uint8_t tmp = outOrder[i];
        outOrder[i]       = outOrder[j];
        outOrder[j]       = tmp;
    }
}

EncounterOutcome ExplorationEngine::resolveChoice(const EncounterDef& enc,
                                                  uint8_t choiceIdx,
                                                  int8_t classD20Bonus,
                                                  uint32_t rollSeed) {
    if (choiceIdx >= kEncounterChoiceCount) {
        choiceIdx = kEncounterChoiceCount - 1U;
    }
    const EncounterChoice& ch = enc.choices[choiceIdx];

    EncounterOutcome out{};
    out.dc    = ch.dc;
    out.bonus = classD20Bonus;

    if (ch.dc == 0U) {
        out.rawRoll    = 0;
        out.totalRoll  = 0;
        out.success    = true;
        out.hpDelta    = ch.passHp;
        out.goldDelta  = ch.passGold;
        out.torchDelta = ch.passTorch;
        out.summary    = ch.passText;
        return out;
    }

    uint32_t rng  = (rollSeed != 0U) ? rollSeed : 0x1337D20U;
    out.rawRoll   = static_cast<uint8_t>(1U + (nextRng(rng) % 20U));
    out.totalRoll = static_cast<int16_t>(out.rawRoll) + static_cast<int16_t>(classD20Bonus);
    out.success   = (out.rawRoll == 20U) || (out.rawRoll != 1U && out.totalRoll >= static_cast<int16_t>(ch.dc));

    out.hpDelta    = out.success ? ch.passHp : ch.failHp;
    out.goldDelta  = out.success ? ch.passGold : ch.failGold;
    out.torchDelta = out.success ? ch.passTorch : ch.failTorch;
    out.summary    = out.success ? ch.passText : ch.failText;
    return out;
}

}  // namespace sunkpint