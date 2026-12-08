#pragma once

#include "GameData.h"
#include "IsoRenderer.h"

#include <cstdint>

namespace sunkpint {

enum class HeroClassPerk : uint8_t {
    kNone            = 0,
    kKegKnight       = 1,  // Room start +3 BLK; +2 BLK on knockback shove
    kHexSlinger      = 2,  // First ranged attack each turn +2 DMG
    kBackAlley       = 3,  // +2 DMG vs Stunned or Marked foes
    kPlagueBarber    = 4,  // Utility cleanses Poison; kills spread Poison to adjacent foes
    kTaxCollector    = 5,  // +2G on direct card damage; +1 DMG per 100G carried (max +3)
    kBarrelMancer    = 6,  // Explosive kegs & AoE/Booze blasts deal +2 bonus splash DMG
    kDoomBard        = 7,  // First AoE/riff per room grants +1 AP
    kFeralJanitor    = 8   // Immune to wet floor; +2 DMG & +2 HP regen on wet/debris tiles
};

struct CombatHeroState {
    uint8_t       block            = 0;
    uint8_t       bonusDamage      = 0;
    HeroClassPerk classPerk        = HeroClassPerk::kNone;
    uint8_t       liquidCourage    = 0;      // 0..100% Ultimate meter
    bool          rangedUsedTurn   = false;  // Hex-Slinger per-turn tracker
    bool          bardRiffUsedRoom = false;  // Doom-Bard per-room tracker
    uint32_t      carriedGoldRef   = 0;      // Tax-Collector DMG scaling snapshot

    void resetForRoom() {
        block            = 0;
        bonusDamage      = 0;
        rangedUsedTurn   = false;
        bardRiffUsedRoom = false;
    }

    void resetForTurn() {
        rangedUsedTurn = false;
    }

    void addLiquidCourage(uint8_t amount) {
        const uint16_t next = static_cast<uint16_t>(liquidCourage) + amount;
        liquidCourage       = (next > 100U) ? 100U : static_cast<uint8_t>(next);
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
    uint8_t  apGained         = 0;
    bool     pitKill          = false;
    bool     trapHit          = false;
    bool     boozeBlast       = false;
    bool     kegExploded      = false;
    bool     secretWallBroken = false;
    bool     friendlyFire     = false;
    bool     critSlam         = false;
    bool     perkTriggered    = false;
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
    static uint8_t       manhattan(uint8_t c0, uint8_t r0, uint8_t c1, uint8_t r1);
    static bool          isHoldMyBeerActive(const IsoRoomState& room);
    static HeroClassPerk classPerkFromId(const char* classId);
    static const char*   ultimateName(HeroClassPerk perk);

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

    // Unleashes the active class's 0-AP Liquid Courage Ultimate (requires liquidCourage >= 100).
    static CardCastResult resolveClassUltimate(IsoRoomState& room, CombatHeroState& heroState);

    // Runs status ticks, Stray Cat assist, enemy intents/movement/attacks, then rolls next intents.
    static EnemyTurnResult resolveEnemyTurn(IsoRoomState& room,
                                            CombatHeroState& heroState,
                                            uint32_t seed);

    static bool isRoomCleared(const IsoRoomState& room);
};

}  // namespace sunkpint