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
    bool     success      = false;
    uint8_t  targetsHit   = 0;
    uint8_t  kills        = 0;
    uint16_t totalDamage  = 0;
    uint16_t goldEarned   = 0;
    uint8_t  blockGained  = 0;
    uint8_t  healGained   = 0;
    bool     pitKill      = false;
    bool     trapHit      = false;
    uint8_t  focusCol     = 0;
    uint8_t  focusRow     = 0;
    char     summary[96]  = "";
};

struct EnemyTurnResult {
    uint8_t  enemiesMoved    = 0;
    uint8_t  enemiesAttacked = 0;
    uint16_t damageToHero    = 0;
    uint16_t damageBlocked   = 0;
    bool     heroKnockedOut  = false;
    uint8_t  attackerCol     = 0;
    uint8_t  attackerRow     = 0;
    char     summary[96]     = "";
};

class CombatEngine {
public:
    static uint8_t manhattan(uint8_t c0, uint8_t r0, uint8_t c1, uint8_t r1);

    // Highlights valid targets on the 5x4 grid for an armed card.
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

    // Runs enemy movement & attacks on END TURN, absorbing damage with heroState.block.
    static EnemyTurnResult resolveEnemyTurn(IsoRoomState& room, CombatHeroState& heroState);

    static bool isRoomCleared(const IsoRoomState& room);
};

}  // namespace sunkpint