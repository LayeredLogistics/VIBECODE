#pragma once

#include "GameData.h"
#include "GearVault.h"
#include "TavernHub.h"
#include "WalkOfShame.h"

#include <cstdint>

namespace sunkpint {

class StorageManager;

constexpr uint8_t kSaveSchemaVersion = 1;

struct HeroSaveSnapshot {
    uint8_t  version        = kSaveSchemaVersion;
    char     classId[24]    = "keg_knight";
    uint8_t  floorNum       = 1;
    uint8_t  roomNum        = 1;
    uint8_t  torchFuel      = 6;
    uint16_t heroHp         = 24;
    uint16_t heroWakeHp     = 0;

    uint32_t carriedGold    = 50;
    uint32_t vaultedGold    = 0;

    int8_t   activeBounty   = -1;
    uint8_t  bountyProgress = 0;
    uint8_t  forgeBonusDmg  = 0;

    // Goal 7.2c: Leaderboard Trophies & 1-per-day Continued Re-Dive state
    uint16_t trophies             = 0;
    uint32_t reDiveDayStamp       = 0;
    bool     reDiveUsedToday      = false;
    bool     inContinuedDive      = false;
    uint8_t  reDiveDepth          = 0;
    bool     trophyEarnedThisDive = false;

    // Goal 8.2: Scrap, Storage Tiers, Quick-Belt, Bar Tab, Flights, Bar Bets & Expanded Deck
    uint16_t      scrap           = 0;
    uint8_t       satchelTier     = 0;
    uint8_t       trunkTier       = 0;
    QuickItemKind quickBelt[kQuickBeltSlots]{};
    uint16_t      barTabDebt      = 0;
    DrinkFlight   activeFlight    = DrinkFlight::kNone;
    BarBetKind    activeBarBet    = BarBetKind::kNone;
    uint32_t      wheelSpinDay    = 0;
    uint8_t       runDeckCount    = 0;
    char          runDeckIds[kMaxRunDeckSize][24]{};

    // Goal 8.5: Strike-Out Permadeath, Tavern Renovations, Cemetery & Campaign Stats
    uint16_t       deadClassMask  = 0;
    uint8_t        renovationMask = 0;
    CampaignStats  stats{};
    uint8_t        cemeteryCount  = 0;
    TombstoneEntry cemetery[kCemeteryMaxEntries]{};

    WalkOfShameState shame{};

    GearItem equipped[kEquipSlotCount]{};
    GearItem backpack[kBackpackCapacity]{};
    uint8_t  backpackCount   = 0;
    GearItem footlocker[kFootlockerCap]{};
    uint8_t  footlockerCount = 0;
};

class SaveManager {
public:
    SaveManager() = default;

    // Atomically writes snapshot to /saves/hero_save.json using PSRAM scratch buffers.
    static bool save(StorageManager& storage, const HeroSaveSnapshot& snap);

    // Loads /saves/hero_save.json into outSnap; returns false if missing, wiped, or corrupt.
    static bool load(StorageManager& storage, HeroSaveSnapshot& outSnap);

    // Marks the save file as wiped (version 0) atomically.
    static bool wipe(StorageManager& storage);
};

}  // namespace sunkpint