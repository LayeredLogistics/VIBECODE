#include "CombatEngine.h"

#include "ExplorationEngine.h"
#include "UiTheme.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace sunkpint {

namespace {

uint32_t nextRng(uint32_t& state) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

bool isEnemy(const IsoEntity& e) {
    return e.alive && (e.kind == IsoEntityKind::kMonster || e.kind == IsoEntityKind::kBoss);
}

void spreadPoisonAdjacent(IsoRoomState& room, uint8_t col, uint8_t row) {
    for (uint8_t i = 1; i < room.entityCount && i < kIsoMaxEntities; ++i) {
        IsoEntity& other = room.entities[i];
        if (isEnemy(other) && CombatEngine::manhattan(col, row, other.col, other.row) == 1U) {
            other.statusMask |= kStatusPoisoned;
        }
    }
}

void triggerAreaBlast(IsoRoomState& room, CombatHeroState& heroState, uint8_t cx, uint8_t cy,
                      uint16_t blastDmg, bool leaveWet, CardCastResult& res) {
    if (heroState.classPerk == HeroClassPerk::kBarrelMancer) {
        blastDmg = static_cast<uint16_t>(blastDmg + 2U);
        res.perkTriggered = true;
    }

    for (int32_t dr = -1; dr <= 1; ++dr) {
        for (int32_t dc = -1; dc <= 1; ++dc) {
            const int32_t nc = static_cast<int32_t>(cx) + dc;
            const int32_t nr = static_cast<int32_t>(cy) + dr;
            if (nc < 0 || nc >= kIsoCols || nr < 0 || nr >= kIsoRows) continue;
            const uint8_t uc = static_cast<uint8_t>(nc), ur = static_cast<uint8_t>(nr);

            if (room.tiles[ur][uc] == IsoTileType::kFloor || room.tiles[ur][uc] == IsoTileType::kWetFloor) {
                room.tiles[ur][uc] = (uc == cx && ur == cy) ? IsoTileType::kScorched
                                   : (leaveWet ? IsoTileType::kWetFloor : IsoTileType::kScorched);
            } else if (room.tiles[ur][uc] == IsoTileType::kExplosiveKeg && !(uc == cx && ur == cy)) {
                room.tiles[ur][uc] = IsoTileType::kScorched;
            }

            const int8_t eIdx = IsoRenderer::findEntityAt(room, uc, ur);
            if (eIdx > 0 && isEnemy(room.entities[eIdx])) {
                IsoEntity& foe = room.entities[eIdx];
                foe.hp = (foe.hp > blastDmg) ? static_cast<uint16_t>(foe.hp - blastDmg) : 0U;
                foe.statusMask |= kStatusBurning;
                res.totalDamage += blastDmg;
                ++res.targetsHit;
                if (foe.hp == 0U && foe.alive) {
                    foe.alive = false;
                    ++res.kills;
                    res.goldEarned += (foe.kind == IsoEntityKind::kBoss) ? 35U : 12U;
                    if (heroState.classPerk == HeroClassPerk::kPlagueBarber) spreadPoisonAdjacent(room, foe.col, foe.row);
                }
            }
        }
    }
}

void applyKnockback(IsoRoomState& room, CombatHeroState& heroState, uint8_t heroCol, uint8_t heroRow,
                    IsoEntity& foe, CardCastResult& res) {
    if (heroState.classPerk == HeroClassPerk::kKegKnight) {
        heroState.block   = static_cast<uint8_t>(heroState.block + 2U);
        res.blockGained   = static_cast<uint8_t>(res.blockGained + 2U);
        res.perkTriggered = true;
    }

    int8_t dc = 0, dr = 0;
    const int32_t dx = static_cast<int32_t>(foe.col) - static_cast<int32_t>(heroCol);
    const int32_t dy = static_cast<int32_t>(foe.row) - static_cast<int32_t>(heroRow);
    if (std::abs(dx) >= std::abs(dy)) dc = (dx >= 0) ? 1 : -1;
    else dr = (dy >= 0) ? 1 : -1;

    const int32_t nc = static_cast<int32_t>(foe.col) + dc;
    const int32_t nr = static_cast<int32_t>(foe.row) + dr;
    const bool hasCritTag = (foe.statusMask & (kStatusStunned | kStatusMarked)) != 0U;
    const uint16_t slamBonus = hasCritTag ? 4U : 2U;

    if (nc < 0 || nc >= kIsoCols || nr < 0 || nr >= kIsoRows) {
        foe.hp = (foe.hp > slamBonus) ? static_cast<uint16_t>(foe.hp - slamBonus) : 0U;
        res.totalDamage += slamBonus;
        if (hasCritTag) res.critSlam = true;
        return;
    }

    const uint8_t uCol = static_cast<uint8_t>(nc), uRow = static_cast<uint8_t>(nr);
    const IsoTileType dest = room.tiles[uRow][uCol];

    if (dest == IsoTileType::kPit) {
        foe.col = uCol; foe.row = uRow; foe.hp = 0U;
        res.pitKill = true;
        return;
    }
    if (dest == IsoTileType::kCrackedWall) {
        room.tiles[uRow][uCol] = IsoTileType::kChestClosed;
        foe.hp = (foe.hp > slamBonus) ? static_cast<uint16_t>(foe.hp - slamBonus) : 0U;
        res.totalDamage += slamBonus;
        res.secretWallBroken = true;
        return;
    }
    if (dest == IsoTileType::kExplosiveKeg) {
        room.tiles[uRow][uCol] = IsoTileType::kScorched;
        res.kegExploded = true;
        triggerAreaBlast(room, heroState, uCol, uRow, 6U, true, res);
        return;
    }

    const int8_t blocker = IsoRenderer::findEntityAt(room, uCol, uRow);
    if (blocker > 0 && room.entities[blocker].kind == IsoEntityKind::kAlly) {
        IsoEntity& ally = room.entities[blocker];
        ally.hp = (ally.hp > 2U) ? static_cast<uint16_t>(ally.hp - 2U) : 1U;
        foe.hp  = (foe.hp > slamBonus) ? static_cast<uint16_t>(foe.hp - slamBonus) : 0U;
        res.totalDamage += slamBonus;
        res.friendlyFire = true;
        return;
    }
    if (!ExplorationEngine::isWalkable(dest) || blocker >= 0) {
        foe.hp = (foe.hp > slamBonus) ? static_cast<uint16_t>(foe.hp - slamBonus) : 0U;
        res.totalDamage += slamBonus;
        if (hasCritTag) res.critSlam = true;
        return;
    }

    foe.col = uCol; foe.row = uRow;
    if (dest == IsoTileType::kTrap) {
        const uint16_t trapDmg = hasCritTag ? 6U : 4U;
        foe.hp = (foe.hp > trapDmg) ? static_cast<uint16_t>(foe.hp - trapDmg) : 0U;
        res.totalDamage += trapDmg;
        res.trapHit = true;
        if (hasCritTag) res.critSlam = true;
    }
}

void strikeEntity(IsoRoomState& room, CombatHeroState& heroState, const IsoEntity& hero,
                  IsoEntity& foe, const CardDef& card, uint16_t dmg, CardCastResult& res) {
    // Back-Alley Bastard: +2 DMG vs Stunned or Marked foes
    if (heroState.classPerk == HeroClassPerk::kBackAlley &&
        (foe.statusMask & (kStatusStunned | kStatusMarked)) != 0U) {
        dmg = static_cast<uint16_t>(dmg + 2U);
        res.perkTriggered = true;
    }

    if (foe.statusMask & kStatusMarked) {
        dmg = static_cast<uint16_t>(dmg + 2U);
        foe.statusMask &= static_cast<uint8_t>(~kStatusMarked);
    }

    foe.hp = (foe.hp > dmg) ? static_cast<uint16_t>(foe.hp - dmg) : 0U;
    res.totalDamage += dmg;
    ++res.targetsHit;
    res.focusCol = foe.col;
    res.focusRow = foe.row;

    // Tax-Collector: +2 Gold on direct card damage
    if (heroState.classPerk == HeroClassPerk::kTaxCollector) {
        res.goldEarned    = static_cast<uint16_t>(res.goldEarned + 2U);
        res.perkTriggered = true;
    }

    if (card.aoe)              foe.statusMask |= kStatusBurning;
    else if (card.range >= 3U) foe.statusMask |= kStatusMarked;
    else if (card.knockback)   foe.statusMask |= kStatusStunned;

    if ((foe.statusMask & kStatusBurning) != 0U && room.tiles[foe.row][foe.col] == IsoTileType::kWetFloor) {
        res.boozeBlast = true;
        triggerAreaBlast(room, heroState, foe.col, foe.row, 5U, false, res);
    }

    if (card.knockback && foe.hp > 0U) {
        applyKnockback(room, heroState, hero.col, hero.row, foe, res);
        res.focusCol = foe.col;
        res.focusRow = foe.row;
    }

    if (foe.hp == 0U && foe.alive) {
        foe.alive = false;
        ++res.kills;
        res.goldEarned += (foe.kind == IsoEntityKind::kBoss) ? 35U : 12U;
        if (heroState.classPerk == HeroClassPerk::kPlagueBarber) {
            spreadPoisonAdjacent(room, foe.col, foe.row);
            res.perkTriggered = true;
        }
    }
}

}  // namespace

uint8_t CombatEngine::manhattan(uint8_t c0, uint8_t r0, uint8_t c1, uint8_t r1) {
    return static_cast<uint8_t>(std::abs(static_cast<int32_t>(c0) - static_cast<int32_t>(c1)) +
                                std::abs(static_cast<int32_t>(r0) - static_cast<int32_t>(r1)));
}

bool CombatEngine::isHoldMyBeerActive(const IsoRoomState& room) {
    if (room.entityCount == 0U || !room.entities[0].alive) return false;
    const IsoEntity& h = room.entities[0];
    return h.maxHp > 0U && (static_cast<uint32_t>(h.hp) * 4U <= static_cast<uint32_t>(h.maxHp));
}

HeroClassPerk CombatEngine::classPerkFromId(const char* classId) {
    if (classId == nullptr) return HeroClassPerk::kNone;
    if (std::strcmp(classId, "keg_knight") == 0)         return HeroClassPerk::kKegKnight;
    if (std::strcmp(classId, "hex_slinger") == 0)        return HeroClassPerk::kHexSlinger;
    if (std::strcmp(classId, "back_alley_bastard") == 0) return HeroClassPerk::kBackAlley;
    if (std::strcmp(classId, "plague_barber") == 0)      return HeroClassPerk::kPlagueBarber;
    if (std::strcmp(classId, "tax_collector") == 0)      return HeroClassPerk::kTaxCollector;
    if (std::strcmp(classId, "barrel_mancer") == 0)      return HeroClassPerk::kBarrelMancer;
    if (std::strcmp(classId, "doom_bard") == 0)          return HeroClassPerk::kDoomBard;
    if (std::strcmp(classId, "feral_janitor") == 0)      return HeroClassPerk::kFeralJanitor;
    return HeroClassPerk::kNone;
}

const char* CombatEngine::ultimateName(HeroClassPerk perk) {
    switch (perk) {
        case HeroClassPerk::kKegKnight:    return "KEG-STAND FORTRESS";
        case HeroClassPerk::kHexSlinger:   return "HIGH NOON HEX";
        case HeroClassPerk::kBackAlley:    return "SMOKE & SHIVS";
        case HeroClassPerk::kPlagueBarber: return "PLAGUE DOCTOR BREW";
        case HeroClassPerk::kTaxCollector: return "HOSTILE TAKEOVER";
        case HeroClassPerk::kBarrelMancer: return "CELLAR DETONATION";
        case HeroClassPerk::kDoomBard:     return "ENCORE OF RUIN";
        case HeroClassPerk::kFeralJanitor: return "BLEACH FLOOD";
        default:                           return "LIQUID COURAGE";
    }
}

void CombatEngine::rollEnemyIntents(IsoRoomState& room, uint32_t seed) {
    uint32_t rng = (seed != 0U) ? seed : 0xCAFEBABEUL;
    for (uint8_t i = 1; i < room.entityCount && i < kIsoMaxEntities; ++i) {
        IsoEntity& foe = room.entities[i];
        if (!isEnemy(foe)) { foe.intent = EnemyIntent::kNone; continue; }
        const uint8_t baseAtk = static_cast<uint8_t>(3U + room.floorNum + (foe.kind == IsoEntityKind::kBoss ? 2U : 0U));
        const uint8_t roll    = static_cast<uint8_t>(nextRng(rng) % 100U);
        if (foe.kind == IsoEntityKind::kBoss && roll < 22U && room.entityCount < kIsoMaxEntities) { foe.intent = EnemyIntent::kSummon; foe.intentVal = 1U; }
        else if (foe.hp < (foe.maxHp / 2U) && roll < 38U) { foe.intent = EnemyIntent::kHeal; foe.intentVal = static_cast<uint8_t>(3U + room.floorNum); }
        else if (roll < 56U) { foe.intent = EnemyIntent::kPoison; foe.intentVal = baseAtk; }
        else if (roll < 72U) { foe.intent = EnemyIntent::kCharge; foe.intentVal = static_cast<uint8_t>(baseAtk + 2U); }
        else                 { foe.intent = EnemyIntent::kAttack; foe.intentVal = baseAtk; }
    }
}

void CombatEngine::highlightCardTargets(IsoRoomState& room, const CardDef& card) {
    IsoRenderer::clearHighlights(room);
    if (room.entityCount == 0U || !room.entities[0].alive) return;
    const IsoEntity& hero = room.entities[0];
    if (card.kind == CardKind::kDefense || card.kind == CardKind::kUtility) {
        room.highlights[hero.row][hero.col] = IsoHighlight::kMove;
        return;
    }
    if (card.kind != CardKind::kAttack) return;
    const uint8_t rng = (card.range > 0U) ? card.range : 1U;
    for (uint8_t i = 1; i < room.entityCount && i < kIsoMaxEntities; ++i) {
        const IsoEntity& foe = room.entities[i];
        if (isEnemy(foe) && room.vis[foe.row][foe.col] == IsoVisibility::kLit && manhattan(hero.col, hero.row, foe.col, foe.row) <= rng)
            room.highlights[foe.row][foe.col] = IsoHighlight::kAttack;
    }
    for (uint8_t r = 0; r < kIsoRows; ++r)
        for (uint8_t c = 0; c < kIsoCols; ++c)
            if (room.tiles[r][c] == IsoTileType::kExplosiveKeg && room.vis[r][c] == IsoVisibility::kLit && manhattan(hero.col, hero.row, c, r) <= rng)
                room.highlights[r][c] = IsoHighlight::kAttack;
}

bool CombatEngine::isValidTarget(const IsoRoomState& room, const CardDef& card, uint8_t col, uint8_t row) {
    if (room.entityCount == 0U || !room.entities[0].alive || col >= kIsoCols || row >= kIsoRows) return false;
    const IsoEntity& hero = room.entities[0];
    if (card.kind == CardKind::kDefense || card.kind == CardKind::kUtility) return true;
    if (card.kind != CardKind::kAttack || room.vis[row][col] != IsoVisibility::kLit) return false;
    const uint8_t rng = (card.range > 0U) ? card.range : 1U;
    if (manhattan(hero.col, hero.row, col, row) > rng) return false;
    if (room.tiles[row][col] == IsoTileType::kExplosiveKeg) return true;
    const int8_t entIdx = IsoRenderer::findEntityAt(room, col, row);
    return entIdx > 0 && isEnemy(room.entities[entIdx]);
}

int8_t CombatEngine::findNearestTargetInRange(const IsoRoomState& room, const CardDef& card) {
    if (room.entityCount == 0U || !room.entities[0].alive) return -1;
    const IsoEntity& hero = room.entities[0];
    const uint8_t rng     = (card.range > 0U) ? card.range : 1U;
    int8_t bestIdx = -1; uint8_t bestDist = 255U;
    for (uint8_t i = 1; i < room.entityCount && i < kIsoMaxEntities; ++i) {
        const IsoEntity& foe = room.entities[i];
        if (!isEnemy(foe) || room.vis[foe.row][foe.col] != IsoVisibility::kLit) continue;
        const uint8_t d = manhattan(hero.col, hero.row, foe.col, foe.row);
        if (d <= rng && d < bestDist) { bestDist = d; bestIdx = static_cast<int8_t>(i); }
    }
    return bestIdx;
}

CardCastResult CombatEngine::resolveCard(IsoRoomState& room, CombatHeroState& heroState,
                                         const CardDef& card, uint8_t targetCol, uint8_t targetRow) {
    CardCastResult res{};
    if (room.entityCount == 0U || !room.entities[0].alive) return res;

    IsoEntity& hero       = room.entities[0];
    const bool adrenaline = isHoldMyBeerActive(room);
    res.focusCol = hero.col; res.focusRow = hero.row;

    // Feral Janitor: +2 HP regen when acting on kWetFloor or kDebris
    const IsoTileType heroTile = room.tiles[hero.row][hero.col];
    const bool onMessyTile     = (heroTile == IsoTileType::kWetFloor || heroTile == IsoTileType::kDebris);
    if (heroState.classPerk == HeroClassPerk::kFeralJanitor && onMessyTile && hero.hp < hero.maxHp) {
        hero.hp = (hero.hp + 2U > hero.maxHp) ? hero.maxHp : static_cast<uint16_t>(hero.hp + 2U);
        res.healGained += 2U;
        res.perkTriggered = true;
    }

    if (card.kind == CardKind::kDefense) {
        uint8_t gain = (card.power > 0U) ? card.power : 4U;
        if (adrenaline && gain > 1U) --gain;
        heroState.block = static_cast<uint8_t>(heroState.block + gain);
        res.blockGained = gain; res.success = true;
        heroState.addLiquidCourage(10U);
        std::snprintf(res.summary, sizeof(res.summary), "+%u Block (Total %u)!", static_cast<unsigned>(gain), static_cast<unsigned>(heroState.block));
        return res;
    }

    if (card.kind == CardKind::kUtility) {
        // Plague-Barber: Utility cleanses Poisoned
        if (heroState.classPerk == HeroClassPerk::kPlagueBarber && (hero.statusMask & kStatusPoisoned)) {
            hero.statusMask &= static_cast<uint8_t>(~kStatusPoisoned);
            res.perkTriggered = true;
        }
        const uint8_t val = (card.power > 0U) ? card.power : 3U;
        if (hero.hp < hero.maxHp) {
            const uint16_t missing = static_cast<uint16_t>(hero.maxHp - hero.hp);
            const uint16_t heal    = (val < missing) ? val : missing;
            hero.hp = static_cast<uint16_t>(hero.hp + heal);
            res.healGained = static_cast<uint8_t>(res.healGained + heal);
            std::snprintf(res.summary, sizeof(res.summary), "Healed +%u HP%s", static_cast<unsigned>(res.healGained),
                          res.perkTriggered ? " & Cleansed!" : "!");
        } else {
            heroState.bonusDamage = static_cast<uint8_t>(heroState.bonusDamage + 2U);
            std::snprintf(res.summary, sizeof(res.summary), "Charged! Next attack +2 DMG.");
        }
        res.success = true;
        heroState.addLiquidCourage(10U);
        return res;
    }

    if (card.kind != CardKind::kAttack) {
        std::snprintf(res.summary, sizeof(res.summary), "Cannot cast %s here.", card.name);
        return res;
    }

    uint16_t dmg = static_cast<uint16_t>((card.power > 0U ? card.power : 3U) + heroState.bonusDamage + (adrenaline ? 2U : 0U));
    const uint8_t rng = (card.range > 0U) ? card.range : 1U;

    // Class damage perks
    if (heroState.classPerk == HeroClassPerk::kHexSlinger && rng >= 2U && !heroState.rangedUsedTurn) {
        dmg += 2U; heroState.rangedUsedTurn = true; res.perkTriggered = true;
    } else if (heroState.classPerk == HeroClassPerk::kTaxCollector) {
        const uint16_t goldBonus = static_cast<uint16_t>((heroState.carriedGoldRef / 100U) > 3U ? 3U : (heroState.carriedGoldRef / 100U));
        if (goldBonus > 0U) { dmg += goldBonus; res.perkTriggered = true; }
    } else if (heroState.classPerk == HeroClassPerk::kFeralJanitor && onMessyTile) {
        dmg += 2U; res.perkTriggered = true;
    } else if (heroState.classPerk == HeroClassPerk::kBarrelMancer && card.aoe) {
        dmg += 2U; res.perkTriggered = true;
    }

    if (room.tiles[targetRow][targetCol] == IsoTileType::kExplosiveKeg && manhattan(hero.col, hero.row, targetCol, targetRow) <= rng) {
        room.tiles[targetRow][targetCol] = IsoTileType::kScorched;
        res.kegExploded = true; res.focusCol = targetCol; res.focusRow = targetRow;
        triggerAreaBlast(room, heroState, targetCol, targetRow, 6U, true, res);
        res.success = true; heroState.bonusDamage = 0U;
        heroState.addLiquidCourage(20U);
        std::snprintf(res.summary, sizeof(res.summary), "KEG BLAST! Hit %u for %u DMG!",
                      static_cast<unsigned>(res.targetsHit), static_cast<unsigned>(res.totalDamage));
        return res;
    }

    if (card.aoe) {
        for (uint8_t i = 1; i < room.entityCount && i < kIsoMaxEntities; ++i) {
            IsoEntity& foe = room.entities[i];
            if (isEnemy(foe) && room.vis[foe.row][foe.col] == IsoVisibility::kLit && manhattan(hero.col, hero.row, foe.col, foe.row) <= rng)
                strikeEntity(room, heroState, hero, foe, card, dmg, res);
        }
        // Doom-Bard: first AoE/riff per room grants +1 AP
        if (res.targetsHit > 0U && heroState.classPerk == HeroClassPerk::kDoomBard && !heroState.bardRiffUsedRoom) {
            heroState.bardRiffUsedRoom = true;
            res.apGained = 1U;
            res.perkTriggered = true;
        }
    } else {
        const int8_t entIdx = IsoRenderer::findEntityAt(room, targetCol, targetRow);
        if (entIdx > 0 && isEnemy(room.entities[entIdx]) &&
            room.vis[targetRow][targetCol] == IsoVisibility::kLit && manhattan(hero.col, hero.row, targetCol, targetRow) <= rng) {
            strikeEntity(room, heroState, hero, room.entities[entIdx], card, dmg, res);
        }
    }

    if (res.targetsHit == 0U) {
        std::snprintf(res.summary, sizeof(res.summary), "No enemy within range %u!", static_cast<unsigned>(rng));
        return res;
    }

    heroState.bonusDamage = 0U;
    res.success           = true;
    heroState.addLiquidCourage(static_cast<uint8_t>(15U + res.kills * 10U));

    if (res.secretWallBroken) std::snprintf(res.summary, sizeof(res.summary), "SECRET WALL SMASHED! Bonus chest!");
    else if (res.boozeBlast)  std::snprintf(res.summary, sizeof(res.summary), "BOOZE EXPLOSION! %u total DMG!", static_cast<unsigned>(res.totalDamage));
    else if (res.pitKill)     std::snprintf(res.summary, sizeof(res.summary), "PIT KILL! +%uG!", static_cast<unsigned>(res.goldEarned));
    else if (res.kills > 0U)  std::snprintf(res.summary, sizeof(res.summary), "Hit %u for %u DMG! %u slain (+%uG).",
                                            static_cast<unsigned>(res.targetsHit), static_cast<unsigned>(res.totalDamage),
                                            static_cast<unsigned>(res.kills), static_cast<unsigned>(res.goldEarned));
    else                      std::snprintf(res.summary, sizeof(res.summary), "Hit %u foe(s) for %u DMG%s",
                                            static_cast<unsigned>(res.targetsHit), static_cast<unsigned>(res.totalDamage),
                                            res.perkTriggered ? " [PERK!]" : "!");
    return res;
}

CardCastResult CombatEngine::resolveClassUltimate(IsoRoomState& room, CombatHeroState& heroState) {
    CardCastResult res{};
    if (room.entityCount == 0U || !room.entities[0].alive || heroState.liquidCourage < 100U) return res;

    IsoEntity& hero = room.entities[0];
    heroState.liquidCourage = 0U;
    res.success  = true;
    res.focusCol = hero.col;
    res.focusRow = hero.row;

    auto hitAllVisible = [&](uint16_t dmg, uint8_t statusAdd) {
        for (uint8_t i = 1; i < room.entityCount && i < kIsoMaxEntities; ++i) {
            IsoEntity& foe = room.entities[i];
            if (!isEnemy(foe) || room.vis[foe.row][foe.col] != IsoVisibility::kLit) continue;
            foe.hp = (foe.hp > dmg) ? static_cast<uint16_t>(foe.hp - dmg) : 0U;
            foe.statusMask |= statusAdd;
            res.totalDamage += dmg;
            ++res.targetsHit;
            if (foe.hp == 0U && foe.alive) {
                foe.alive = false; ++res.kills;
                res.goldEarned += (foe.kind == IsoEntityKind::kBoss) ? 35U : 12U;
            }
        }
    };

    switch (heroState.classPerk) {
        case HeroClassPerk::kKegKnight:
            heroState.block += 10U; res.blockGained = 10U; hitAllVisible(6U, kStatusStunned); break;
        case HeroClassPerk::kHexSlinger:
            hitAllVisible(9U, kStatusMarked); break;
        case HeroClassPerk::kBackAlley:
            heroState.block += 6U; res.blockGained = 6U; hitAllVisible(10U, kStatusStunned); break;
        case HeroClassPerk::kPlagueBarber:
            hero.hp = (hero.hp + 10U > hero.maxHp) ? hero.maxHp : static_cast<uint16_t>(hero.hp + 10U);
            hero.statusMask &= static_cast<uint8_t>(~kStatusPoisoned);
            res.healGained = 10U; hitAllVisible(6U, kStatusPoisoned); break;
        case HeroClassPerk::kTaxCollector:
            hitAllVisible(8U, kStatusMarked); res.goldEarned += 25U; break;
        case HeroClassPerk::kBarrelMancer:
            res.boozeBlast = true; hitAllVisible(10U, kStatusBurning); break;
        case HeroClassPerk::kDoomBard:
            heroState.block += 5U; res.blockGained = 5U; res.apGained = 3U; hitAllVisible(6U, kStatusStunned); break;
        case HeroClassPerk::kFeralJanitor:
            hero.hp = (hero.hp + 6U > hero.maxHp) ? hero.maxHp : static_cast<uint16_t>(hero.hp + 6U);
            res.healGained = 6U; hitAllVisible(8U, kStatusTipsy); break;
        default:
            hitAllVisible(8U, 0U); break;
    }

    std::snprintf(res.summary, sizeof(res.summary), "%s! %u DMG (%u slain)!",
                  ultimateName(heroState.classPerk), static_cast<unsigned>(res.totalDamage), static_cast<unsigned>(res.kills));
    return res;
}

EnemyTurnResult CombatEngine::resolveEnemyTurn(IsoRoomState& room, CombatHeroState& heroState, uint32_t seed) {
    EnemyTurnResult res{};
    if (room.entityCount == 0U || !room.entities[0].alive) return res;

    IsoEntity& hero = room.entities[0];
    constexpr int8_t kDc[4] = {1, -1, 0, 0};
    constexpr int8_t kDr[4] = {0, 0, 1, -1};

    if (room.catAdopted) {
        for (uint8_t i = 1; i < room.entityCount && i < kIsoMaxEntities; ++i) {
            IsoEntity& foe = room.entities[i];
            if (!isEnemy(foe) || room.vis[foe.row][foe.col] != IsoVisibility::kLit) continue;
            foe.hp = (foe.hp > 2U) ? static_cast<uint16_t>(foe.hp - 2U) : 0U;
            if (foe.hp == 0U) foe.alive = false;
            res.catBatted = true; break;
        }
    }

    for (uint8_t i = 1; i < room.entityCount && i < kIsoMaxEntities; ++i) {
        IsoEntity& foe = room.entities[i];
        if (!isEnemy(foe) || room.vis[foe.row][foe.col] != IsoVisibility::kLit) continue;

        if (foe.statusMask & (kStatusBurning | kStatusPoisoned)) {
            const uint16_t dot = ((foe.statusMask & kStatusBurning) ? 2U : 0U) + ((foe.statusMask & kStatusPoisoned) ? 2U : 0U);
            foe.hp = (foe.hp > dot) ? static_cast<uint16_t>(foe.hp - dot) : 0U;
            foe.statusMask &= static_cast<uint8_t>(~(kStatusBurning | kStatusPoisoned));
            if (foe.hp == 0U) { foe.alive = false; continue; }
        }
        if (foe.statusMask & kStatusStunned) { foe.statusMask &= static_cast<uint8_t>(~kStatusStunned); continue; }

        if (foe.intent == EnemyIntent::kHeal) {
            const uint16_t heal = foe.intentVal > 0U ? foe.intentVal : 4U;
            foe.hp = (foe.hp + heal > foe.maxHp) ? foe.maxHp : static_cast<uint16_t>(foe.hp + heal);
            res.enemyHealed = true; continue;
        }
        if (foe.intent == EnemyIntent::kSummon && room.entityCount < kIsoMaxEntities) {
            for (uint8_t d = 0; d < 4; ++d) {
                const int32_t nc = static_cast<int32_t>(foe.col) + kDc[d], nr = static_cast<int32_t>(foe.row) + kDr[d];
                if (nc < 0 || nc >= kIsoCols || nr < 0 || nr >= kIsoRows) continue;
                const uint8_t uc = static_cast<uint8_t>(nc), ur = static_cast<uint8_t>(nr);
                if (ExplorationEngine::isWalkable(room.tiles[ur][uc]) && IsoRenderer::findEntityAt(room, uc, ur) < 0) {
                    IsoEntity& add = room.entities[room.entityCount++];
                    add.kind = IsoEntityKind::kMonster; add.col = uc; add.row = ur;
                    add.maxHp = static_cast<uint16_t>(6U + room.floorNum * 2U); add.hp = add.maxHp;
                    add.accentHex = 0xD97724; add.alive = true;
                    std::snprintf(add.name, sizeof(add.name), "Cellar Rat");
                    res.enemySummoned = true; break;
                }
            }
            continue;
        }

        uint8_t dist = manhattan(foe.col, foe.row, hero.col, hero.row);
        if (dist > 1U) {
            uint8_t bestC = foe.col, bestR = foe.row, bestD = dist;
            for (uint8_t d = 0; d < 4; ++d) {
                const int32_t nc = static_cast<int32_t>(foe.col) + kDc[d], nr = static_cast<int32_t>(foe.row) + kDr[d];
                if (nc < 0 || nc >= kIsoCols || nr < 0 || nr >= kIsoRows) continue;
                const uint8_t uc = static_cast<uint8_t>(nc), ur = static_cast<uint8_t>(nr);
                if (!ExplorationEngine::isWalkable(room.tiles[ur][uc]) || IsoRenderer::findEntityAt(room, uc, ur) >= 0) continue;
                const uint8_t nd = manhattan(uc, ur, hero.col, hero.row);
                if (nd < bestD) { bestD = nd; bestC = uc; bestR = ur; }
            }
            if (bestC != foe.col || bestR != foe.row) { foe.col = bestC; foe.row = bestR; ++res.enemiesMoved; dist = bestD; }
        }

        if (dist == 1U) {
            const uint16_t rawAtk  = (foe.intentVal > 0U) ? foe.intentVal : static_cast<uint16_t>(3U + room.floorNum);
            const uint16_t blocked = (heroState.block >= rawAtk) ? rawAtk : heroState.block;
            heroState.block        = static_cast<uint8_t>(heroState.block - blocked);
            const uint16_t dealt   = static_cast<uint16_t>(rawAtk - blocked);
            if (foe.intent == EnemyIntent::kPoison && dealt > 0U) hero.statusMask |= kStatusPoisoned;

            res.damageBlocked += blocked; res.damageToHero += dealt;
            res.attackerCol = foe.col; res.attackerRow = foe.row; ++res.enemiesAttacked;
            if (dealt > 0U) heroState.addLiquidCourage(20U);

            if (dealt >= hero.hp) { hero.hp = 0U; hero.alive = false; res.heroKnockedOut = true; break; }
            hero.hp = static_cast<uint16_t>(hero.hp - dealt);
        }
    }

    if (!res.heroKnockedOut && (hero.statusMask & kStatusPoisoned)) {
        hero.statusMask &= static_cast<uint8_t>(~kStatusPoisoned);
        res.statusTickDmg = 2U;
        if (hero.hp <= 2U) { hero.hp = 0U; hero.alive = false; res.heroKnockedOut = true; }
        else hero.hp = static_cast<uint16_t>(hero.hp - 2U);
    }

    heroState.block = 0U;
    heroState.resetForTurn();
    rollEnemyIntents(room, seed);

    if (res.heroKnockedOut)            std::snprintf(res.summary, sizeof(res.summary), "KNOCKED OUT! Walk of Shame awaits...");
    else if (res.enemiesAttacked > 0U) std::snprintf(res.summary, sizeof(res.summary), "Foes dealt %u DMG (%u blocked)!",
                                                     static_cast<unsigned>(res.damageToHero), static_cast<unsigned>(res.damageBlocked));
    else if (res.enemiesMoved > 0U)    std::snprintf(res.summary, sizeof(res.summary), "%u foe(s) closed in. Your turn!", static_cast<unsigned>(res.enemiesMoved));
    else                               std::snprintf(res.summary, sizeof(res.summary), "AP refilled. Your turn!");
    return res;
}

bool CombatEngine::isRoomCleared(const IsoRoomState& room) {
    for (uint8_t i = 1; i < room.entityCount && i < kIsoMaxEntities; ++i)
        if (isEnemy(room.entities[i])) return false;
    return true;
}

}  // namespace sunkpint