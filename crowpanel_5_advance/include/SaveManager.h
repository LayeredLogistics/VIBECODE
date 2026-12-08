#pragma once

#include "GearVault.h"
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