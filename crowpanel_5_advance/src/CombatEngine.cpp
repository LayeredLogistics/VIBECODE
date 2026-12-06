#include "CombatEngine.h"

#include "ExplorationEngine.h"

#include <cstdio>
#include <cstdlib>

namespace sunkpint {

namespace {

bool isEnemy(const IsoEntity& e) {
    return e.alive && (e.kind == IsoEntityKind::kMonster || e.kind == IsoEntityKind::kBoss);
}

void applyKnockback(IsoRoomState& room,
                    uint8_t heroCol,
                    uint8_t heroRow,
                    IsoEntity& foe,
                    CardCastResult& res) {
    int8_t dc = 0;
    int8_t dr = 0;
    const int32_t dx = static_cast<int32_t>(foe.col) - static_cast<int32_t>(heroCol);
    const int32_t dy = static_cast<int32_t>(foe.row) - static_cast<int32_t>(heroRow);

    if (std::abs(dx) >= std::abs(dy)) {
        dc = (dx >= 0) ? 1 : -1;
    } else {
        dr = (dy >= 0) ? 1 : -1;
    }

    const int32_t nc = static_cast<int32_t>(foe.col) + dc;
    const int32_t nr = static_cast<int32_t>(foe.row) + dr;

    if (nc < 0 || nc >= kIsoCols || nr < 0 || nr >= kIsoRows) {
        // Wall slam bonus
        const uint16_t slam = 2U;
        foe.hp = (foe.hp > slam) ? static_cast<uint16_t>(foe.hp - slam) : 0U;
        res.totalDamage += slam;
        return;
    }

    const uint8_t uCol = static_cast<uint8_t>(nc);
    const uint8_t uRow = static_cast<uint8_t>(nr);
    const IsoTileType dest = room.tiles[uRow][uCol];

    if (dest == IsoTileType::kPit) {
        foe.col     = uCol;
        foe.row     = uRow;
        foe.hp      = 0U;
        res.pitKill = true;
        return;
    }

    if (!ExplorationEngine::isWalkable(dest) || IsoRenderer::findEntityAt(room, uCol, uRow) >= 0) {
        // Slammed into pillar or another body
        const uint16_t slam = 2U;
        foe.hp = (foe.hp > slam) ? static_cast<uint16_t>(foe.hp - slam) : 0U;
        res.totalDamage += slam;
        return;
    }

    foe.col = uCol;
    foe.row = uRow;
    if (dest == IsoTileType::kTrap) {
        const uint16_t trapDmg = 4U;
        foe.hp = (foe.hp > trapDmg) ? static_cast<uint16_t>(foe.hp - trapDmg) : 0U;
        res.totalDamage += trapDmg;
        res.trapHit = true;
    }
}

void strikeEntity(IsoRoomState& room,
                  const IsoEntity& hero,
                  IsoEntity& foe,
                  const CardDef& card,
                  uint16_t dmg,
                  CardCastResult& res) {
    foe.hp = (foe.hp > dmg) ? static_cast<uint16_t>(foe.hp - dmg) : 0U;
    res.totalDamage += dmg;
    ++res.targetsHit;
    res.focusCol = foe.col;
    res.focusRow = foe.row;

    if (card.knockback && foe.hp > 0U) {
        applyKnockback(room, hero.col, hero.row, foe, res);
        res.focusCol = foe.col;
        res.focusRow = foe.row;
    }

    if (foe.hp == 0U && foe.alive) {
        foe.alive = false;
        ++res.kills;
        res.goldEarned += (foe.kind == IsoEntityKind::kBoss) ? 35U : 12U;
    }
}

}  // namespace

uint8_t CombatEngine::manhattan(uint8_t c0, uint8_t r0, uint8_t c1, uint8_t r1) {
    return static_cast<uint8_t>(std::abs(static_cast<int32_t>(c0) - static_cast<int32_t>(c1)) +
                                std::abs(static_cast<int32_t>(r0) - static_cast<int32_t>(r1)));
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
        if (!isEnemy(foe)) continue;
        if (room.vis[foe.row][foe.col] != IsoVisibility::kLit) continue;
        if (manhattan(hero.col, hero.row, foe.col, foe.row) <= rng) {
            room.highlights[foe.row][foe.col] = IsoHighlight::kAttack;
        }
    }
}

bool CombatEngine::isValidTarget(const IsoRoomState& room,
                                 const CardDef& card,
                                 uint8_t col,
                                 uint8_t row) {
    if (room.entityCount == 0U || !room.entities[0].alive) return false;
    if (col >= kIsoCols || row >= kIsoRows) return false;

    const IsoEntity& hero = room.entities[0];
    if (card.kind == CardKind::kDefense || card.kind == CardKind::kUtility) {
        return true;
    }
    if (card.kind != CardKind::kAttack) return false;

    const int8_t entIdx = IsoRenderer::findEntityAt(room, col, row);
    if (entIdx <= 0 || !isEnemy(room.entities[entIdx])) return false;
    if (room.vis[row][col] != IsoVisibility::kLit) return false;

    const uint8_t rng = (card.range > 0U) ? card.range : 1U;
    return manhattan(hero.col, hero.row, col, row) <= rng;
}

int8_t CombatEngine::findNearestTargetInRange(const IsoRoomState& room, const CardDef& card) {
    if (room.entityCount == 0U || !room.entities[0].alive) return -1;
    const IsoEntity& hero = room.entities[0];
    const uint8_t rng     = (card.range > 0U) ? card.range : 1U;

    int8_t  bestIdx  = -1;
    uint8_t bestDist = 255U;
    for (uint8_t i = 1; i < room.entityCount && i < kIsoMaxEntities; ++i) {
        const IsoEntity& foe = room.entities[i];
        if (!isEnemy(foe)) continue;
        if (room.vis[foe.row][foe.col] != IsoVisibility::kLit) continue;
        const uint8_t d = manhattan(hero.col, hero.row, foe.col, foe.row);
        if (d <= rng && d < bestDist) {
            bestDist = d;
            bestIdx  = static_cast<int8_t>(i);
        }
    }
    return bestIdx;
}

CardCastResult CombatEngine::resolveCard(IsoRoomState& room,
                                         CombatHeroState& heroState,
                                         const CardDef& card,
                                         uint8_t targetCol,
                                         uint8_t targetRow) {
    CardCastResult res{};
    if (room.entityCount == 0U || !room.entities[0].alive) return res;

    IsoEntity& hero = room.entities[0];
    res.focusCol    = hero.col;
    res.focusRow    = hero.row;

    if (card.kind == CardKind::kDefense) {
        const uint8_t gain = (card.power > 0U) ? card.power : 4U;
        heroState.block    = static_cast<uint8_t>(heroState.block + gain);
        res.blockGained    = gain;
        res.success        = true;
        std::snprintf(res.summary, sizeof(res.summary), "+%u Block (Total %u)!",
                      static_cast<unsigned>(gain), static_cast<unsigned>(heroState.block));
        return res;
    }

    if (card.kind == CardKind::kUtility) {
        const uint8_t val = (card.power > 0U) ? card.power : 3U;
        if (hero.hp < hero.maxHp) {
            const uint16_t missing = static_cast<uint16_t>(hero.maxHp - hero.hp);
            const uint16_t heal    = (val < missing) ? val : missing;
            hero.hp                = static_cast<uint16_t>(hero.hp + heal);
            res.healGained         = static_cast<uint8_t>(heal);
            std::snprintf(res.summary, sizeof(res.summary), "Healed +%u HP!",
                          static_cast<unsigned>(heal));
        } else {
            heroState.bonusDamage = static_cast<uint8_t>(heroState.bonusDamage + 2U);
            std::snprintf(res.summary, sizeof(res.summary), "Charged! Next attack +2 DMG.");
        }
        res.success = true;
        return res;
    }

    if (card.kind != CardKind::kAttack) {
        std::snprintf(res.summary, sizeof(res.summary), "Cannot cast %s here.", card.name);
        return res;
    }

    const uint16_t dmg = static_cast<uint16_t>((card.power > 0U ? card.power : 3U) + heroState.bonusDamage);
    const uint8_t  rng = (card.range > 0U) ? card.range : 1U;

    if (card.aoe) {
        for (uint8_t i = 1; i < room.entityCount && i < kIsoMaxEntities; ++i) {
            IsoEntity& foe = room.entities[i];
            if (!isEnemy(foe) || room.vis[foe.row][foe.col] != IsoVisibility::kLit) continue;
            if (manhattan(hero.col, hero.row, foe.col, foe.row) <= rng) {
                strikeEntity(room, hero, foe, card, dmg, res);
            }
        }
    } else {
        const int8_t entIdx = IsoRenderer::findEntityAt(room, targetCol, targetRow);
        if (entIdx > 0 && isEnemy(room.entities[entIdx]) &&
            room.vis[targetRow][targetCol] == IsoVisibility::kLit &&
            manhattan(hero.col, hero.row, targetCol, targetRow) <= rng) {
            strikeEntity(room, hero, room.entities[entIdx], card, dmg, res);
        }
    }

    if (res.targetsHit == 0U) {
        std::snprintf(res.summary, sizeof(res.summary), "No enemy within range %u!",
                      static_cast<unsigned>(rng));
        return res;
    }

    heroState.bonusDamage = 0U;
    res.success           = true;

    if (res.pitKill) {
        std::snprintf(res.summary, sizeof(res.summary), "PIT KILL! +%uG!",
                      static_cast<unsigned>(res.goldEarned));
    } else if (res.kills > 0U) {
        std::snprintf(res.summary, sizeof(res.summary), "Hit %u for %u DMG! %u slain (+%uG).",
                      static_cast<unsigned>(res.targetsHit), static_cast<unsigned>(res.totalDamage),
                      static_cast<unsigned>(res.kills), static_cast<unsigned>(res.goldEarned));
    } else if (res.trapHit) {
        std::snprintf(res.summary, sizeof(res.summary), "Pushed into spikes! %u total DMG!",
                      static_cast<unsigned>(res.totalDamage));
    } else {
        std::snprintf(res.summary, sizeof(res.summary), "Hit %u foe(s) for %u DMG!",
                      static_cast<unsigned>(res.targetsHit), static_cast<unsigned>(res.totalDamage));
    }
    return res;
}

EnemyTurnResult CombatEngine::resolveEnemyTurn(IsoRoomState& room, CombatHeroState& heroState) {
    EnemyTurnResult res{};
    if (room.entityCount == 0U || !room.entities[0].alive) return res;

    IsoEntity& hero = room.entities[0];
    constexpr int8_t kDc[4] = {1, -1, 0, 0};
    constexpr int8_t kDr[4] = {0, 0, 1, -1};

    for (uint8_t i = 1; i < room.entityCount && i < kIsoMaxEntities; ++i) {
        IsoEntity& foe = room.entities[i];
        if (!isEnemy(foe) || room.vis[foe.row][foe.col] != IsoVisibility::kLit) continue;

        uint8_t dist = manhattan(foe.col, foe.row, hero.col, hero.row);
        if (dist > 1U) {
            uint8_t bestC = foe.col, bestR = foe.row, bestD = dist;
            for (uint8_t d = 0; d < 4; ++d) {
                const int32_t nc = static_cast<int32_t>(foe.col) + kDc[d];
                const int32_t nr = static_cast<int32_t>(foe.row) + kDr[d];
                if (nc < 0 || nc >= kIsoCols || nr < 0 || nr >= kIsoRows) continue;
                const uint8_t uc = static_cast<uint8_t>(nc), ur = static_cast<uint8_t>(nr);
                if (!ExplorationEngine::isWalkable(room.tiles[ur][uc])) continue;
                if (IsoRenderer::findEntityAt(room, uc, ur) >= 0) continue;
                const uint8_t nd = manhattan(uc, ur, hero.col, hero.row);
                if (nd < bestD) {
                    bestD = nd;
                    bestC = uc;
                    bestR = ur;
                }
            }
            if (bestC != foe.col || bestR != foe.row) {
                foe.col = bestC;
                foe.row = bestR;
                ++res.enemiesMoved;
                dist = bestD;
            }
        }

        if (dist == 1U) {
            const uint16_t rawAtk = static_cast<uint16_t>(
                3U + room.floorNum + (foe.kind == IsoEntityKind::kBoss ? 2U : 0U)
            );
            const uint16_t blocked = (heroState.block >= rawAtk) ? rawAtk : heroState.block;
            heroState.block        = static_cast<uint8_t>(heroState.block - blocked);
            const uint16_t dealt   = static_cast<uint16_t>(rawAtk - blocked);

            res.damageBlocked += blocked;
            res.damageToHero  += dealt;
            res.attackerCol    = foe.col;
            res.attackerRow    = foe.row;
            ++res.enemiesAttacked;

            if (dealt >= hero.hp) {
                hero.hp            = 0U;
                hero.alive         = false;
                res.heroKnockedOut = true;
                break;
            }
            hero.hp = static_cast<uint16_t>(hero.hp - dealt);
        }
    }

    // Leftover block expires at the start of the hero's next turn
    heroState.block = 0U;

    if (res.heroKnockedOut) {
        std::snprintf(res.summary, sizeof(res.summary), "KNOCKED OUT! Walk of Shame awaits...");
    } else if (res.enemiesAttacked > 0U) {
        std::snprintf(res.summary, sizeof(res.summary), "Foes dealt %u DMG (%u blocked)!",
                      static_cast<unsigned>(res.damageToHero),
                      static_cast<unsigned>(res.damageBlocked));
    } else if (res.enemiesMoved > 0U) {
        std::snprintf(res.summary, sizeof(res.summary), "%u foe(s) closed in. Your turn!",
                      static_cast<unsigned>(res.enemiesMoved));
    } else {
        std::snprintf(res.summary, sizeof(res.summary), "AP refilled. Your turn!");
    }
    return res;
}

bool CombatEngine::isRoomCleared(const IsoRoomState& room) {
    for (uint8_t i = 1; i < room.entityCount && i < kIsoMaxEntities; ++i) {
        if (isEnemy(room.entities[i])) return false;
    }
    return true;
}

}  // namespace sunkpint