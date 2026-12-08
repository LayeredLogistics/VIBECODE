#pragma once

#include "UiTheme.h"

#include <cstddef>
#include <cstdint>

namespace sunkpint {

class StorageManager;

constexpr uint8_t kEquipSlotCount    = 8;
constexpr uint8_t kBackpackCapacity  = 24;
constexpr uint8_t kFootlockerCap     = 32;
constexpr uint8_t kMaxLootPrefixes   = 48;
constexpr uint8_t kMaxLootBases      = 48;
constexpr uint8_t kMaxLootSuffixes   = 36;

enum class EquipSlot : uint8_t {
    kMainHand = 0,
    kOffHand  = 1,
    kArmor    = 2,
    kHead     = 3,
    kFeet     = 4,
    kRing1    = 5,
    kRing2    = 6,
    kTrinket  = 7
};

enum class ItemCategory : uint8_t {
    kAll       = 0,
    kWeapon    = 1,
    kArmor     = 2,
    kJewelry   = 3,
    kCardRelic = 4
};

enum class GearSortMode : uint8_t {
    kRarityDesc = 0,
    kSlotAsc    = 1,
    kValueDesc  = 2,
    kPowerDesc  = 3
};

struct GearItem {
    bool         valid       = false;
    EquipSlot    slot        = EquipSlot::kMainHand;
    ItemCategory category    = ItemCategory::kWeapon;
    RarityTier   rarity      = RarityTier::kCommon;
    int8_t       bonusDmg    = 0;
    int8_t       bonusHp     = 0;
    int8_t       bonusBlock  = 0;
    int8_t       bonusD20    = 0;
    int8_t       bonusTorch  = 0;
    uint16_t     goldValue   = 10;
    char         name[48]    = "";
    char         flavor[56]  = "";
};

struct GearStatTotals {
    int16_t bonusDmg   = 0;
    int16_t bonusHp    = 0;
    int16_t bonusBlock = 0;
    int16_t bonusD20   = 0;
    int16_t bonusTorch = 0;
};

struct GreedPenaltyReport {
    uint8_t  equippedLost    = 0;
    uint8_t  backpackLost    = 0;
    uint32_t carriedGoldLost = 0;
    uint32_t vaultedGoldLost = 0;
};

struct LootAffix {
    char   text[24];
    int8_t dmg;
    int8_t hp;
    int8_t blk;
    int8_t d20;
    int8_t torch;
};

struct LootBaseDef {
    char         name[24];
    EquipSlot    slot;
    ItemCategory category;
    int8_t       dmg;
    int8_t       hp;
    int8_t       blk;
    int8_t       d20;
    int8_t       torch;
    uint16_t     baseValue;
};

struct LootTableDb {
    LootAffix   prefixes[kMaxLootPrefixes];
    uint8_t     prefixCount = 0;
    LootBaseDef bases[kMaxLootBases];
    uint8_t     baseCount   = 0;
    LootAffix   suffixes[kMaxLootSuffixes];
    uint8_t     suffixCount = 0;
};

class GearVault {
public:
    GearVault() = default;
    ~GearVault();

    // Loads /game_data/loot_tables.json into PSRAM (seeds defaults if missing or forceReseed).
    bool loadTables(StorageManager& storage, bool forceReseed = false);
    void resetCharacter(uint32_t startingCarriedGold);
    void restoreState(uint32_t carriedGold,
                      uint32_t vaultedGold,
                      const GearItem equipped[kEquipSlotCount],
                      const GearItem* backpack,
                      uint8_t backpackCount,
                      const GearItem* footlocker,
                      uint8_t footlockerCount);

    // --- Gold Vault (Carried vs Banked) ---
    uint32_t carriedGold() const;
    uint32_t vaultedGold() const;
    uint32_t totalGold() const;
    void     addCarriedGold(uint32_t amount);
    uint32_t deductCarriedPercent(uint8_t pct);
    uint32_t deductCarriedFlat(uint32_t amount);
    bool     spendGold(uint32_t amount);  // Draws from Carried first, then Vaulted
    uint32_t bankAllGold();
    uint32_t withdrawAllGold();

    // --- Procedural Loot Generation ---
    GearItem rollLoot(uint8_t floorNum, bool isBossDrop, uint32_t seed) const;

    // --- Backpack (24) & Footlocker (32) ---
    uint8_t         backpackCount() const;
    uint8_t         footlockerCount() const;
    const GearItem* backpackAt(uint8_t idx) const;
    const GearItem* footlockerAt(uint8_t idx) const;
    const GearItem* equippedAt(EquipSlot slot) const;

    bool     addToBackpack(const GearItem& item);
    bool     equipFromBackpack(uint8_t bagIdx);
    bool     unequipToBackpack(EquipSlot slot);
    bool     moveToFootlocker(uint8_t bagIdx);
    bool     moveToBackpack(uint8_t lockerIdx);
    uint16_t sellFromBackpack(uint8_t bagIdx);

    void sortBackpack(GearSortMode mode);
    void sortFootlocker(GearSortMode mode);
    uint8_t countBackpackCategory(ItemCategory cat) const;

    // Confiscates up to `count` highest-rarity items from the Delve Backpack (Footlocker is safe).
    uint8_t confiscateHighestRarity(uint8_t count, char* outNames, size_t outSize);

    // Brutal Greed Penalty (Goal 7.2c): wipes all equipped gear, all backpack gear,
    // all carried gold, and `vaultLossPct`% of vaulted gold (Footlocker stays safe).
    GreedPenaltyReport applyGreedPenalty(uint8_t vaultLossPct = 25);

    GearStatTotals equippedTotals() const;

    static const char* slotName(EquipSlot slot);
    static const char* categoryName(ItemCategory cat);
    static const char* sortModeName(GearSortMode mode);
    static int16_t     itemPowerScore(const GearItem& item);
    static void        formatItemStats(const GearItem& item, char* buf, size_t bufSize);

private:
    bool seedDefaultTables(StorageManager& storage);
    void sortArray(GearItem* arr, uint8_t count, GearSortMode mode);

    LootTableDb* db_ = nullptr;

    uint32_t carriedGold_ = 50;
    uint32_t vaultedGold_ = 0;

    GearItem equipped_[kEquipSlotCount]{};
    GearItem backpack_[kBackpackCapacity]{};
    uint8_t  backpackCount_ = 0;
    GearItem footlocker_[kFootlockerCap]{};
    uint8_t  footlockerCount_ = 0;
};

}  // namespace sunkpint