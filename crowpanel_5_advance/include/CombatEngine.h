#pragma once

#include "GameData.h"
#include "IsoRenderer.h"

#include <cstdint>

namespace sunkpint {

struct CombatHeroState {
    uint8_t block       = 0;
    uint8_t bonusDamage = 0;

    void resetForRoom() {
        block       = 0;
        bonusDamage = 0;
    }
};

struct CardCastResult {
    bool     success          = false;
    uint8_t  targetsHit       = 0;
    uint8_t  kills            = 0;
    uint16_t totalDamage      = 0;
    uint16_t goldEarned       = 0;
    uint8_t  blockGained      = 0;
    uint8_t  healGained       = 0;
    bool     pitKill          = false;
    bool     trapHit          = false;
    bool     boozeBlast       = false;
    bool     kegExploded      = false;
    bool     secretWallBroken = false;
    bool     friendlyFire     = false;
    bool     critSlam         = false;
    uint8_t  focusCol         = 0;
    uint8_t  focusRow         = 0;
    char     summary[96]      = "";
};

struct EnemyTurnResult {
    uint8_t  enemiesMoved    = 0;
    uint8_t  enemiesAttacked = 0;
    uint16_t damageToHero    = 0;
    uint16_t damageBlocked   = 0;
    uint8_t  statusTickDmg   = 0;
    bool     catBatted       = false;
    bool     enemyHealed     = false;
    bool     enemySummoned   = false;
    bool     heroKnockedOut  = false;
    uint8_t  attackerCol     = 0;
    uint8_t  attackerRow     = 0;
    char     summary[96]     = "";
};

class CombatEngine {
public:
    static uint8_t manhattan(uint8_t c0, uint8_t r0, uint8_t c1, uint8_t r1);
    static bool    isHoldMyBeerActive(const IsoRoomState& room);

    // Assigns telegraphed next-turn intent (ATK/CHARGE/HEAL/POISON/SUMMON) to each living monster.
    static void rollEnemyIntents(IsoRoomState& room, uint32_t seed);

    // Highlights valid targets on the 5x4 grid for an armed card (including Explosive Kegs).
    static void highlightCardTargets(IsoRoomState& room, const CardDef& card);

    // Checks if (col, row) is a legal target tile for the given card.
    static bool isValidTarget(const IsoRoomState& room,
                              const CardDef& card,
                              uint8_t col,
                              uint8_t row);

    // Finds the nearest living, visible monster within card.range (returns entity index or -1).
    static int8_t findNearestTargetInRange(const IsoRoomState& room, const CardDef& card);

    // Resolves playing a card on (targetCol, targetRow).
    static CardCastResult resolveCard(IsoRoomState& room,
                                      CombatHeroState& heroState,
                                      const CardDef& card,
                                      uint8_t targetCol,
                                      uint8_t targetRow);

    // Runs status ticks, Stray Cat assist, enemy intents/movement/attacks, then rolls next intents.
    static EnemyTurnResult resolveEnemyTurn(IsoRoomState& room,
                                            CombatHeroState& heroState,
                                            uint32_t seed);

    static bool isRoomCleared(const IsoRoomState& room);
};

}  // namespace sunkpint