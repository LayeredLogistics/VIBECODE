#include "GearVault.h"

#include "StorageManager.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <esp_heap_caps.h>

namespace sunkpint {

namespace {

constexpr const char* kLootTablesPath  = "/game_data/loot_tables.json";
constexpr size_t      kLootJsonReadBuf = 32768;

struct PsramJsonAllocator : ArduinoJson::Allocator {
    void* allocate(size_t size) override {
        void* p = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        return (p != nullptr) ? p : std::malloc(size);
    }
    void deallocate(void* ptr) override { std::free(ptr); }
    void* reallocate(void* ptr, size_t newSize) override {
        void* p = heap_caps_realloc(ptr, newSize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        return (p != nullptr) ? p : std::realloc(ptr, newSize);
    }
};

uint32_t nextRng(uint32_t& s) {
    s ^= s << 13; s ^= s >> 17; s ^= s << 5;
    return s;
}

constexpr const char kDefaultLootJson[] = R"JSON({
  "prefixes": [
    {"t":"Battered","d":1,"h":0,"b":0,"r":0,"l":0},{"t":"Stout-Soaked","d":0,"h":2,"b":1,"r":0,"l":0},
    {"t":"Spiked","d":2,"h":0,"b":0,"r":0,"l":0},{"t":"Gilded","d":0,"h":1,"b":0,"r":1,"l":0},
    {"t":"Hangover-Forged","d":2,"h":1,"b":0,"r":-1,"l":0},{"t":"Beer-Goggled","d":1,"h":0,"b":0,"r":2,"l":0},
    {"t":"Tax-Deductible","d":0,"h":0,"b":1,"r":1,"l":0},{"t":"Suspiciously Sticky","d":1,"h":0,"b":1,"r":0,"l":0},
    {"t":"2-AM","d":2,"h":0,"b":0,"r":1,"l":0},{"t":"Bar-Tab","d":0,"h":2,"b":0,"r":1,"l":0},
    {"t":"Bootleg","d":1,"h":1,"b":0,"r":0,"l":1},{"t":"Cursed-Lite","d":2,"h":0,"b":1,"r":0,"l":0},
    {"t":"Velvet-Lined","d":0,"h":3,"b":1,"r":0,"l":0},{"t":"Piss-Drunk","d":3,"h":0,"b":-1,"r":0,"l":0},
    {"t":"Tactical","d":1,"h":1,"b":1,"r":0,"l":0},{"t":"Runed","d":1,"h":0,"b":0,"r":2,"l":1},
    {"t":"Bouncer's","d":2,"h":2,"b":1,"r":0,"l":0},{"t":"Grease-Slick","d":0,"h":0,"b":2,"r":1,"l":0},
    {"t":"Overdue","d":1,"h":0,"b":0,"r":1,"l":0},{"t":"Legendary-Ish","d":2,"h":2,"b":2,"r":1,"l":0},
    {"t":"Half-Cocked","d":2,"h":0,"b":0,"r":-1,"l":1},{"t":"OSHA-Violating","d":3,"h":-1,"b":0,"r":1,"l":0},
    {"t":"Damp","d":0,"h":1,"b":1,"r":0,"l":0},{"t":"Keg-Stand","d":2,"h":2,"b":0,"r":0,"l":0},
    {"t":"Divorce-Court","d":1,"h":0,"b":2,"r":1,"l":0},{"t":"Deep-Fried","d":1,"h":3,"b":0,"r":0,"l":0},
    {"t":"Uninsured","d":2,"h":0,"b":-1,"r":2,"l":0},{"t":"Feral","d":3,"h":1,"b":0,"r":-1,"l":0},
    {"t":"Cheap-Date","d":0,"h":1,"b":1,"r":2,"l":0},{"t":"Moonshine-Cured","d":2,"h":1,"b":0,"r":0,"l":1},
    {"t":"Back-Alley","d":2,"h":0,"b":1,"r":1,"l":0},{"t":"Slightly Haunted","d":1,"h":1,"b":1,"r":1,"l":1},
    {"t":"Cellar-Rat","d":1,"h":1,"b":0,"r":1,"l":1},{"t":"Taxman's","d":1,"h":0,"b":1,"r":2,"l":0},
    {"t":"Brewmaster's","d":1,"h":2,"b":2,"r":0,"l":0},{"t":"Cursed","d":3,"h":-1,"b":0,"r":1,"l":0},
    {"t":"Foam-Crowned","d":0,"h":2,"b":2,"r":0,"l":0},{"t":"Brass-Knuckled","d":2,"h":1,"b":0,"r":0,"l":0},
    {"t":"Salty","d":1,"h":1,"b":1,"r":0,"l":0},{"t":"High-Proof","d":3,"h":0,"b":0,"r":-1,"l":1},
    {"t":"Smuggled","d":1,"h":0,"b":0,"r":2,"l":0},{"t":"Rusty-Tankard","d":1,"h":2,"b":1,"r":0,"l":0},
    {"t":"Last-Call","d":2,"h":1,"b":0,"r":1,"l":0},{"t":"Overpriced","d":0,"h":1,"b":2,"r":2,"l":0},
    {"t":"Draft-Pour","d":1,"h":2,"b":0,"r":0,"l":1},{"t":"Jukebox","d":1,"h":0,"b":1,"r":2,"l":0},
    {"t":"Sump-Pit","d":2,"h":2,"b":-1,"r":0,"l":0},{"t":"VIP-Booth","d":1,"h":2,"b":2,"r":1,"l":0}
  ],
  "bases": [
    {"n":"Barstool Leg","s":0,"c":1,"d":2,"h":0,"b":0,"r":0,"l":0,"v":14},{"n":"Broken Pint","s":0,"c":1,"d":3,"h":0,"b":0,"r":0,"l":0,"v":16},
    {"n":"Keg-Hammer","s":0,"c":1,"d":3,"h":1,"b":0,"r":0,"l":0,"v":20},{"n":"Pool Cue","s":0,"c":1,"d":2,"h":0,"b":0,"r":1,"l":0,"v":18},
    {"n":"Meat Tenderizer","s":0,"c":1,"d":4,"h":0,"b":-1,"r":0,"l":0,"v":22},{"n":"Keg-Lid Buckler","s":1,"c":2,"d":0,"h":1,"b":2,"r":0,"l":0,"v":16},
    {"n":"Parrying Corkscrew","s":1,"c":1,"d":1,"h":0,"b":1,"r":1,"l":0,"v":18},{"n":"Serving Tray","s":1,"c":2,"d":0,"h":0,"b":3,"r":0,"l":0,"v":15},
    {"n":"Foam Finger","s":1,"c":4,"d":1,"h":1,"b":1,"r":1,"l":0,"v":20},{"n":"Barrel-Plate","s":2,"c":2,"d":0,"h":4,"b":2,"r":0,"l":0,"v":24},
    {"n":"Stained Apron","s":2,"c":2,"d":0,"h":3,"b":1,"r":0,"l":0,"v":15},{"n":"Chainmail Vest","s":2,"c":2,"d":0,"h":3,"b":2,"r":0,"l":0,"v":22},
    {"n":"Bouncer's Parka","s":2,"c":2,"d":0,"h":5,"b":1,"r":0,"l":0,"v":26},
    {"n":"Copper Colander","s":3,"c":2,"d":0,"h":2,"b":1,"r":0,"l":0,"v":14},{"n":"Tin Foil Crown","s":3,"c":2,"d":0,"h":1,"b":0,"r":2,"l":0,"v":18},
    {"n":"Beer-Can Helmet","s":3,"c":2,"d":0,"h":3,"b":1,"r":1,"l":0,"v":22},
    {"n":"Velvet Pimp Hat","s":3,"c":2,"d":1,"h":1,"b":0,"r":2,"l":0,"v":24},{"n":"Steel-Toed Crocs","s":4,"c":2,"d":0,"h":2,"b":1,"r":1,"l":0,"v":18},
    {"n":"Tactical Flip-Flops","s":4,"c":2,"d":1,"h":1,"b":0,"r":1,"l":0,"v":16},{"n":"Keg-Stomper Boots","s":4,"c":2,"d":1,"h":2,"b":2,"r":0,"l":0,"v":22},
    {"n":"Bowling Shoes","s":4,"c":2,"d":0,"h":1,"b":1,"r":2,"l":0,"v":19},{"n":"Pull-Tab Ring","s":5,"c":3,"d":1,"h":0,"b":0,"r":1,"l":0,"v":18},
    {"n":"Signet of Tab","s":5,"c":3,"d":1,"h":1,"b":0,"r":1,"l":0,"v":22},{"n":"Brass Knuckle Band","s":5,"c":3,"d":2,"h":0,"b":1,"r":0,"l":0,"v":24},
    {"n":"Mood Ring","s":6,"c":3,"d":0,"h":1,"b":1,"r":1,"l":0,"v":20},{"n":"Onion Ring","s":6,"c":3,"d":0,"h":3,"b":0,"r":1,"l":0,"v":16},
    {"n":"Decoder Ring","s":6,"c":3,"d":0,"h":0,"b":1,"r":2,"l":1,"v":22},{"n":"Questionable Flask","s":7,"c":3,"d":0,"h":2,"b":0,"r":1,"l":1,"v":24},
    {"n":"Barkeep's Locket","s":7,"c":3,"d":0,"h":1,"b":1,"r":2,"l":0,"v":22},{"n":"Greasy Ace Card","s":7,"c":4,"d":2,"h":0,"b":0,"r":2,"l":0,"v":26},
    {"n":"Loaded d20 Charm","s":7,"c":4,"d":0,"h":0,"b":0,"r":3,"l":0,"v":28},{"n":"VIP Wristband","s":7,"c":3,"d":1,"h":2,"b":1,"r":1,"l":0,"v":25},
    {"n":"Tap-Handle Mace","s":0,"c":1,"d":3,"h":0,"b":1,"r":0,"l":0,"v":21},{"n":"Iron Skillet","s":0,"c":1,"d":2,"h":1,"b":2,"r":0,"l":0,"v":19},
    {"n":"Bottle-Opener Shiv","s":0,"c":1,"d":3,"h":0,"b":0,"r":1,"l":0,"v":17},{"n":"Trash-Can Lid","s":1,"c":2,"d":0,"h":2,"b":3,"r":0,"l":0,"v":18},
    {"n":"Lantern Hook","s":1,"c":1,"d":1,"h":0,"b":1,"r":0,"l":2,"v":20},{"n":"Keg-Strap Harness","s":2,"c":2,"d":1,"h":3,"b":2,"r":0,"l":0,"v":23},
    {"n":"Padded Trenchcoat","s":2,"c":2,"d":0,"h":4,"b":1,"r":1,"l":0,"v":24},{"n":"Bucket Visor","s":3,"c":2,"d":0,"h":2,"b":2,"r":0,"l":0,"v":17},
    {"n":"Barkeep's Flatcap","s":3,"c":2,"d":0,"h":1,"b":1,"r":2,"l":0,"v":19},{"n":"Spiked Galoshes","s":4,"c":2,"d":1,"h":2,"b":1,"r":0,"l":0,"v":20},
    {"n":"Non-Slip Clogs","s":4,"c":2,"d":0,"h":2,"b":2,"r":1,"l":0,"v":21},{"n":"Bottlecap Signet","s":5,"c":3,"d":1,"h":1,"b":1,"r":1,"l":0,"v":21},
    {"n":"Coin-Clip Band","s":6,"c":3,"d":1,"h":0,"b":1,"r":2,"l":0,"v":23},
    {"n":"Joker Tarot Relic","s":7,"c":4,"d":2,"h":1,"b":0,"r":2,"l":0,"v":29},
    {"n":"Bouncer's Whistle","s":7,"c":4,"d":1,"h":1,"b":2,"r":1,"l":0,"v":25},
    {"n":"Cursed Bar-Key","s":7,"c":4,"d":3,"h":-1,"b":0,"r":2,"l":1,"v":27}
  ],
  "suffixes": [
    {"t":"of the Sunken Pint","d":1,"h":1,"b":0,"r":0,"l":0},{"t":"of Bad Decisions","d":2,"h":0,"b":-1,"r":1,"l":0},
    {"t":"of Cheap Shots","d":2,"h":0,"b":0,"r":0,"l":0},{"t":"of the Iron Liver","d":0,"h":3,"b":1,"r":0,"l":0},
    {"t":"of Last Call","d":1,"h":0,"b":1,"r":1,"l":0},{"t":"of 2-AM Tacos","d":0,"h":4,"b":0,"r":0,"l":0},
    {"t":"of Unpaid Tabs","d":0,"h":0,"b":1,"r":2,"l":0},{"t":"of the Walk of Shame","d":1,"h":2,"b":0,"r":0,"l":0},
    {"t":"of Questionable Origin","d":1,"h":0,"b":0,"r":1,"l":1},{"t":"of Liquid Courage","d":2,"h":1,"b":0,"r":0,"l":0},
    {"t":"of the Bouncer","d":1,"h":2,"b":2,"r":0,"l":0},{"t":"of Pure Spite","d":3,"h":0,"b":0,"r":0,"l":0},
    {"t":"of Hair-of-the-Dog","d":0,"h":2,"b":1,"r":1,"l":0},{"t":"of Night Vision","d":0,"h":0,"b":0,"r":1,"l":2},
    {"t":"of Tip-Jar Raiding","d":1,"h":0,"b":0,"r":2,"l":0},{"t":"of Regret","d":2,"h":-1,"b":1,"r":1,"l":0},
    {"t":"of Hold My Beer","d":3,"h":0,"b":-1,"r":1,"l":0},{"t":"of the Keg-Stand","d":1,"h":3,"b":0,"r":0,"l":0},
    {"t":"of Plausible Deniability","d":0,"h":0,"b":2,"r":2,"l":0},{"t":"of the Dive Bar","d":1,"h":2,"b":1,"r":0,"l":0},
    {"t":"of Sticky Floors","d":0,"h":1,"b":3,"r":0,"l":0},{"t":"of Ex-Spouse Alimony","d":2,"h":0,"b":0,"r":2,"l":0},
    {"t":"of Emergency Sobriety","d":0,"h":2,"b":2,"r":1,"l":0},{"t":"of the Happy Hour","d":1,"h":1,"b":1,"r":1,"l":1},
    {"t":"of the Cellar Rat","d":1,"h":1,"b":0,"r":1,"l":1},{"t":"of the Taxman","d":1,"h":0,"b":1,"r":2,"l":0},
    {"t":"of the Brewmaster","d":1,"h":2,"b":2,"r":0,"l":0},{"t":"of the Cursed Keg","d":3,"h":-1,"b":0,"r":1,"l":0},
    {"t":"of Foam & Fury","d":2,"h":1,"b":1,"r":0,"l":0},{"t":"of Backroom Deals","d":1,"h":0,"b":1,"r":2,"l":0},
    {"t":"of Broken Glass","d":3,"h":0,"b":0,"r":0,"l":0},{"t":"of Bottomless Nachos","d":0,"h":4,"b":1,"r":0,"l":0},
    {"t":"of the Stray Cat","d":1,"h":1,"b":0,"r":2,"l":0},{"t":"of Double-Down","d":2,"h":0,"b":0,"r":2,"l":0},
    {"t":"of Iron Stomach","d":0,"h":3,"b":2,"r":0,"l":0},{"t":"of the Closing Bell","d":2,"h":1,"b":1,"r":1,"l":0}
  ]
})JSON";

uint8_t rarityMultiplier(RarityTier r) {
    switch (r) {
        case RarityTier::kCommon:    return 1;
        case RarityTier::kUncommon:  return 2;
        case RarityTier::kRare:      return 3;
        case RarityTier::kEpic:      return 4;
        case RarityTier::kLegendary: return 5;
        case RarityTier::kCursed:    return 2;
    }
    return 1;
}

}  // namespace

GearVault::~GearVault() {
    if (db_ != nullptr) { std::free(db_); db_ = nullptr; }
}

bool GearVault::seedDefaultTables(StorageManager& storage) {
    return storage.writeTextFileAtomic(kLootTablesPath, kDefaultLootJson, std::strlen(kDefaultLootJson));
}

bool GearVault::loadTables(StorageManager& storage, bool forceReseed) {
    if (db_ == nullptr) {
        db_ = static_cast<LootTableDb*>(heap_caps_calloc(1, sizeof(LootTableDb), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if (db_ == nullptr) db_ = static_cast<LootTableDb*>(std::calloc(1, sizeof(LootTableDb)));
        if (db_ == nullptr) return false;
    } else {
        std::memset(db_, 0, sizeof(LootTableDb));
    }

    if (forceReseed || !storage.exists(kLootTablesPath)) {
        storage.ensureDir("/game_data");
        seedDefaultTables(storage);
    }

    char* raw = static_cast<char*>(heap_caps_malloc(kLootJsonReadBuf, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (raw == nullptr) raw = static_cast<char*>(std::malloc(kLootJsonReadBuf));
    if (raw == nullptr) return false;

    const size_t readLen = storage.readTextFile(kLootTablesPath, raw, kLootJsonReadBuf);
    if (readLen == 0U) { std::free(raw); return false; }

    PsramJsonAllocator alloc;
    JsonDocument doc(&alloc);
    const DeserializationError err = deserializeJson(doc, raw, readLen);
    std::free(raw);
    if (err) { Serial.printf("[GEAR] loot_tables.json parse error: %s\n", err.c_str()); return false; }

    for (JsonObject p : doc["prefixes"].as<JsonArray>()) {
        if (db_->prefixCount >= kMaxLootPrefixes) break;
        LootAffix& a = db_->prefixes[db_->prefixCount++];
        std::snprintf(a.text, sizeof(a.text), "%s", p["t"] | "Battered");
        a.dmg = p["d"] | 0; a.hp = p["h"] | 0; a.blk = p["b"] | 0; a.d20 = p["r"] | 0; a.torch = p["l"] | 0;
    }
    for (JsonObject b : doc["bases"].as<JsonArray>()) {
        if (db_->baseCount >= kMaxLootBases) break;
        LootBaseDef& d = db_->bases[db_->baseCount++];
        std::snprintf(d.name, sizeof(d.name), "%s", b["n"] | "Barstool Leg");
        d.slot = static_cast<EquipSlot>(static_cast<uint8_t>(b["s"] | 0) % kEquipSlotCount);
        d.category = static_cast<ItemCategory>(b["c"] | 1);
        d.dmg = b["d"] | 0; d.hp = b["h"] | 0; d.blk = b["b"] | 0; d.d20 = b["r"] | 0; d.torch = b["l"] | 0;
        d.baseValue = b["v"] | 12;
    }
    for (JsonObject s : doc["suffixes"].as<JsonArray>()) {
        if (db_->suffixCount >= kMaxLootSuffixes) break;
        LootAffix& a = db_->suffixes[db_->suffixCount++];
        std::snprintf(a.text, sizeof(a.text), "%s", s["t"] | "of Regret");
        a.dmg = s["d"] | 0; a.hp = s["h"] | 0; a.blk = s["b"] | 0; a.d20 = s["r"] | 0; a.torch = s["l"] | 0;
    }

    Serial.printf("[GEAR] Loaded loot_tables.json: %u x %u x %u (%lu combos)\n",
                  static_cast<unsigned>(db_->prefixCount), static_cast<unsigned>(db_->baseCount),
                  static_cast<unsigned>(db_->suffixCount),
                  static_cast<unsigned long>(db_->prefixCount) * db_->baseCount * db_->suffixCount);
    return (db_->baseCount > 0U);
}

void GearVault::resetCharacter(uint32_t startingCarriedGold) {
    carriedGold_ = startingCarriedGold; vaultedGold_ = 0; scrap_ = 0;
    satchelTier_ = 0; trunkTier_ = 0;
    backpackCount_ = 0; footlockerCount_ = 0;
    for (uint8_t i = 0; i < kQuickBeltSlots; ++i) quickBelt_[i] = QuickItemKind::kNone;
    for (uint8_t i = 0; i < kEquipSlotCount; ++i) equipped_[i] = GearItem{};
}

void GearVault::restoreState(uint32_t carriedGold, uint32_t vaultedGold,
                             const GearItem equipped[kEquipSlotCount],
                             const GearItem* backpack, uint8_t backpackCount,
                             const GearItem* footlocker, uint8_t footlockerCount) {
    carriedGold_     = carriedGold;
    vaultedGold_     = vaultedGold;
    backpackCount_   = (backpackCount > kBackpackCapacity) ? kBackpackCapacity : backpackCount;
    footlockerCount_ = (footlockerCount > kFootlockerCap) ? kFootlockerCap : footlockerCount;
    for (uint8_t i = 0; i < kEquipSlotCount; ++i) equipped_[i] = equipped ? equipped[i] : GearItem{};
    for (uint8_t i = 0; i < backpackCount_; ++i)  backpack_[i] = backpack ? backpack[i] : GearItem{};
    for (uint8_t i = 0; i < footlockerCount_; ++i) footlocker_[i] = footlocker ? footlocker[i] : GearItem{};
}

uint32_t GearVault::carriedGold() const { return carriedGold_; }
uint32_t GearVault::vaultedGold() const { return vaultedGold_; }
uint32_t GearVault::totalGold() const   { return carriedGold_ + vaultedGold_; }
void     GearVault::addCarriedGold(uint32_t amount) { carriedGold_ += amount; }

uint32_t GearVault::deductCarriedPercent(uint8_t pct) {
    const uint32_t loss = (carriedGold_ * pct) / 100U;
    carriedGold_ = (carriedGold_ > loss) ? (carriedGold_ - loss) : 0U;
    return loss;
}

uint32_t GearVault::deductCarriedFlat(uint32_t amount) {
    const uint32_t loss = (carriedGold_ >= amount) ? amount : carriedGold_;
    carriedGold_ -= loss;
    return loss;
}

bool GearVault::spendGold(uint32_t amount) {
    if (totalGold() < amount) return false;
    if (carriedGold_ >= amount) carriedGold_ -= amount;
    else { const uint32_t rem = amount - carriedGold_; carriedGold_ = 0; vaultedGold_ -= rem; }
    return true;
}

uint32_t GearVault::bankAllGold()     { const uint32_t m = carriedGold_; vaultedGold_ += m; carriedGold_ = 0; return m; }
uint32_t GearVault::withdrawAllGold() { const uint32_t m = vaultedGold_; carriedGold_ += m; vaultedGold_ = 0; return m; }

uint16_t GearVault::scrap() const { return scrap_; }
void     GearVault::setScrap(uint16_t amount) { scrap_ = amount; }
uint8_t  GearVault::satchelTier() const { return satchelTier_; }
uint8_t  GearVault::trunkTier() const   { return trunkTier_; }

uint8_t GearVault::satchelCapacity() const {
    return (satchelTier_ >= 2U) ? kBackpackCapacity : ((satchelTier_ == 1U) ? 18U : 12U);
}

uint8_t GearVault::trunkCapacity() const {
    return (trunkTier_ >= 2U) ? kFootlockerCap : ((trunkTier_ == 1U) ? 24U : 16U);
}

void GearVault::setStorageTiers(uint8_t satchelTier, uint8_t trunkTier) {
    satchelTier_ = (satchelTier > 2U) ? 2U : satchelTier;
    trunkTier_   = (trunkTier > 2U) ? 2U : trunkTier;
}

bool GearVault::upgradeSatchel() {
    if (satchelTier_ >= 2U) return false;
    const uint32_t cost = (satchelTier_ == 0U) ? 40U : 80U;
    if (!spendGold(cost)) return false;
    ++satchelTier_;
    return true;
}

bool GearVault::upgradeTrunk() {
    if (trunkTier_ >= 2U) return false;
    const uint32_t cost = (trunkTier_ == 0U) ? 50U : 95U;
    if (!spendGold(cost)) return false;
    ++trunkTier_;
    return true;
}

QuickItemKind GearVault::quickBeltAt(uint8_t slot) const {
    return (slot < kQuickBeltSlots) ? quickBelt_[slot] : QuickItemKind::kNone;
}

void GearVault::setQuickBelt(const QuickItemKind items[kQuickBeltSlots]) {
    for (uint8_t i = 0; i < kQuickBeltSlots; ++i) quickBelt_[i] = items ? items[i] : QuickItemKind::kNone;
}

bool GearVault::addQuickItem(QuickItemKind kind) {
    if (kind == QuickItemKind::kNone) return false;
    for (uint8_t i = 0; i < kQuickBeltSlots; ++i) {
        if (quickBelt_[i] == QuickItemKind::kNone) { quickBelt_[i] = kind; return true; }
    }
    return false;
}

QuickItemKind GearVault::consumeQuickItem(uint8_t slot) {
    if (slot >= kQuickBeltSlots) return QuickItemKind::kNone;
    const QuickItemKind k = quickBelt_[slot];
    quickBelt_[slot] = QuickItemKind::kNone;
    return k;
}

GearItem GearVault::rollLoot(uint8_t floorNum, bool isBossDrop, uint32_t seed, bool lastCallBonus) const {
    GearItem item{};
    if (db_ == nullptr || db_->baseCount == 0U) return item;

    uint32_t rng = (seed != 0U) ? seed : 0xB0071007U;
    const uint32_t roll = (nextRng(rng) % 100U) + (floorNum * 6U) + (isBossDrop ? 25U : 0U) + (lastCallBonus ? 14U : 0U);
    if (roll >= 105U)      item.rarity = RarityTier::kLegendary;
    else if (roll >= 85U)  item.rarity = RarityTier::kEpic;
    else if (roll >= 60U)  item.rarity = RarityTier::kRare;
    else if (roll >= 32U)  item.rarity = RarityTier::kUncommon;
    else                   item.rarity = RarityTier::kCommon;

    const LootBaseDef& base = db_->bases[nextRng(rng) % db_->baseCount];
    item.valid = true; item.slot = base.slot; item.category = base.category;
    item.bonusDmg = base.dmg; item.bonusHp = base.hp; item.bonusBlock = base.blk;
    item.bonusD20 = base.d20; item.bonusTorch = base.torch;

    if (item.rarity >= RarityTier::kRare && (nextRng(rng) % 100U) < 35U) {
        item.setId = static_cast<GearSetId>(1U + (nextRng(rng) % 4U));
        if (item.setId == GearSetId::kCursed) { item.rarity = RarityTier::kCursed; item.bonusDmg += 2; item.bonusHp -= 1; }
    }

    const bool usePrefix = (db_->prefixCount > 0U) && (item.rarity >= RarityTier::kUncommon || (nextRng(rng) % 2U == 0U));
    const bool useSuffix = (db_->suffixCount > 0U) && (item.rarity >= RarityTier::kRare);
    const LootAffix* pre = usePrefix ? &db_->prefixes[nextRng(rng) % db_->prefixCount] : nullptr;
    const LootAffix* suf = useSuffix ? &db_->suffixes[nextRng(rng) % db_->suffixCount] : nullptr;

    if (pre != nullptr) { item.bonusDmg += pre->dmg; item.bonusHp += pre->hp; item.bonusBlock += pre->blk; item.bonusD20 += pre->d20; item.bonusTorch += pre->torch; }
    if (suf != nullptr) { item.bonusDmg += suf->dmg; item.bonusHp += suf->hp; item.bonusBlock += suf->blk; item.bonusD20 += suf->d20; item.bonusTorch += suf->torch; }

    item.goldValue = static_cast<uint16_t>(base.baseValue * rarityMultiplier(item.rarity));
    if (pre != nullptr && suf != nullptr) std::snprintf(item.name, sizeof(item.name), "%s %s %s", pre->text, base.name, suf->text);
    else if (pre != nullptr)              std::snprintf(item.name, sizeof(item.name), "%s %s", pre->text, base.name);
    else if (suf != nullptr)              std::snprintf(item.name, sizeof(item.name), "%s %s", base.name, suf->text);
    else                                  std::snprintf(item.name, sizeof(item.name), "%s", base.name);
    return item;
}

uint8_t         GearVault::backpackCount() const   { return backpackCount_; }
uint8_t         GearVault::footlockerCount() const { return footlockerCount_; }
const GearItem* GearVault::backpackAt(uint8_t idx) const   { return (idx < backpackCount_) ? &backpack_[idx] : nullptr; }
const GearItem* GearVault::footlockerAt(uint8_t idx) const { return (idx < footlockerCount_) ? &footlocker_[idx] : nullptr; }
const GearItem* GearVault::equippedAt(EquipSlot slot) const {
    const uint8_t i = static_cast<uint8_t>(slot);
    return (i < kEquipSlotCount && equipped_[i].valid) ? &equipped_[i] : nullptr;
}

bool GearVault::addToBackpack(const GearItem& item) {
    if (!item.valid || backpackCount_ >= satchelCapacity()) return false;
    backpack_[backpackCount_++] = item;
    return true;
}

bool GearVault::equipFromBackpack(uint8_t bagIdx) {
    if (bagIdx >= backpackCount_) return false;
    GearItem incoming = backpack_[bagIdx];
    uint8_t targetIdx = static_cast<uint8_t>(incoming.slot);
    if (incoming.slot == EquipSlot::kRing1 && equipped_[5].valid && !equipped_[6].valid) targetIdx = 6U;
    else if (incoming.slot == EquipSlot::kRing2 && equipped_[6].valid && !equipped_[5].valid) targetIdx = 5U;

    GearItem previous = equipped_[targetIdx];
    equipped_[targetIdx] = incoming;
    if (previous.valid) backpack_[bagIdx] = previous;
    else { for (uint8_t i = bagIdx; i + 1U < backpackCount_; ++i) backpack_[i] = backpack_[i + 1U]; --backpackCount_; }
    return true;
}

bool GearVault::unequipToBackpack(EquipSlot slot) {
    const uint8_t idx = static_cast<uint8_t>(slot);
    if (idx >= kEquipSlotCount || !equipped_[idx].valid || backpackCount_ >= satchelCapacity()) return false;
    backpack_[backpackCount_++] = equipped_[idx];
    equipped_[idx] = GearItem{};
    return true;
}

bool GearVault::moveToFootlocker(uint8_t bagIdx) {
    if (bagIdx >= backpackCount_ || footlockerCount_ >= trunkCapacity()) return false;
    footlocker_[footlockerCount_++] = backpack_[bagIdx];
    for (uint8_t i = bagIdx; i + 1U < backpackCount_; ++i) backpack_[i] = backpack_[i + 1U];
    --backpackCount_;
    return true;
}

bool GearVault::moveToBackpack(uint8_t lockerIdx) {
    if (lockerIdx >= footlockerCount_ || backpackCount_ >= satchelCapacity()) return false;
    backpack_[backpackCount_++] = footlocker_[lockerIdx];
    for (uint8_t i = lockerIdx; i + 1U < footlockerCount_; ++i) footlocker_[i] = footlocker_[i + 1U];
    --footlockerCount_;
    return true;
}

uint16_t GearVault::sellFromBackpack(uint8_t bagIdx) {
    if (bagIdx >= backpackCount_) return 0U;
    const uint16_t val = backpack_[bagIdx].goldValue;
    for (uint8_t i = bagIdx; i + 1U < backpackCount_; ++i) backpack_[i] = backpack_[i + 1U];
    --backpackCount_;
    carriedGold_ += val;
    return val;
}

uint8_t GearVault::salvageFromBackpack(uint8_t bagIdx) {
    if (bagIdx >= backpackCount_) return 0U;
    const uint8_t yield = static_cast<uint8_t>(1U + rarityMultiplier(backpack_[bagIdx].rarity));
    for (uint8_t i = bagIdx; i + 1U < backpackCount_; ++i) backpack_[i] = backpack_[i + 1U];
    --backpackCount_;
    scrap_ = static_cast<uint16_t>(scrap_ + yield);
    return yield;
}

bool GearVault::reforgeEquipped(EquipSlot slot) {
    const uint8_t idx = static_cast<uint8_t>(slot);
    if (idx >= kEquipSlotCount || !equipped_[idx].valid || equipped_[idx].reforgeLevel >= 3U) return false;
    const uint16_t cost = static_cast<uint16_t>((equipped_[idx].reforgeLevel + 1U) * 3U);
    if (scrap_ < cost) return false;
    scrap_ -= cost;
    ++equipped_[idx].reforgeLevel;
    ++equipped_[idx].bonusDmg;
    ++equipped_[idx].bonusHp;
    equipped_[idx].goldValue += 15U;
    return true;
}

void GearVault::sortArray(GearItem* arr, uint8_t count, GearSortMode mode) {
    for (uint8_t i = 0; i < count; ++i) {
        for (uint8_t j = static_cast<uint8_t>(i + 1U); j < count; ++j) {
            bool swapIt = false;
            if (mode == GearSortMode::kRarityDesc)      swapIt = static_cast<uint8_t>(arr[j].rarity) > static_cast<uint8_t>(arr[i].rarity);
            else if (mode == GearSortMode::kSlotAsc)    swapIt = static_cast<uint8_t>(arr[j].slot) < static_cast<uint8_t>(arr[i].slot);
            else if (mode == GearSortMode::kValueDesc)  swapIt = arr[j].goldValue > arr[i].goldValue;
            else                                        swapIt = itemPowerScore(arr[j]) > itemPowerScore(arr[i]);
            if (swapIt) { const GearItem tmp = arr[i]; arr[i] = arr[j]; arr[j] = tmp; }
        }
    }
}

void GearVault::sortBackpack(GearSortMode mode)   { sortArray(backpack_, backpackCount_, mode); }
void GearVault::sortFootlocker(GearSortMode mode) { sortArray(footlocker_, footlockerCount_, mode); }

uint8_t GearVault::countBackpackCategory(ItemCategory cat) const {
    if (cat == ItemCategory::kAll) return backpackCount_;
    uint8_t n = 0;
    for (uint8_t i = 0; i < backpackCount_; ++i) if (backpack_[i].category == cat) ++n;
    return n;
}

uint8_t GearVault::confiscateHighestRarity(uint8_t count, char* outNames, size_t outSize) {
    if (outNames != nullptr && outSize > 0U) outNames[0] = '\0';
    uint8_t taken = 0; size_t pos = 0;
    while (taken < count && backpackCount_ > 0U) {
        uint8_t bestIdx = 0;
        for (uint8_t i = 1; i < backpackCount_; ++i) {
            if (static_cast<uint8_t>(backpack_[i].rarity) > static_cast<uint8_t>(backpack_[bestIdx].rarity) ||
                (backpack_[i].rarity == backpack_[bestIdx].rarity && backpack_[i].goldValue > backpack_[bestIdx].goldValue)) bestIdx = i;
        }
        if (outNames != nullptr && outSize > pos) {
            const int w = std::snprintf(outNames + pos, outSize - pos, "%s%s", (taken == 0U) ? "" : ", ", backpack_[bestIdx].name);
            if (w > 0 && static_cast<size_t>(w) < (outSize - pos)) pos += static_cast<size_t>(w);
        }
        for (uint8_t i = bestIdx; i + 1U < backpackCount_; ++i) backpack_[i] = backpack_[i + 1U];
        --backpackCount_; ++taken;
    }
    return taken;
}

GreedPenaltyReport GearVault::applyGreedPenalty(uint8_t vaultLossPct) {
    GreedPenaltyReport rep{};
    for (uint8_t i = 0; i < kEquipSlotCount; ++i) {
        if (equipped_[i].valid) { ++rep.equippedLost; equipped_[i] = GearItem{}; }
    }
    rep.backpackLost = backpackCount_;
    for (uint8_t i = 0; i < backpackCount_; ++i) backpack_[i] = GearItem{};
    backpackCount_ = 0;
    rep.carriedGoldLost = carriedGold_; carriedGold_ = 0;
    const uint8_t pct = (vaultLossPct > 100U) ? 100U : vaultLossPct;
    rep.vaultedGoldLost = (vaultedGold_ * pct) / 100U;
    vaultedGold_ = (vaultedGold_ > rep.vaultedGoldLost) ? (vaultedGold_ - rep.vaultedGoldLost) : 0U;
    return rep;
}

uint8_t GearVault::countEquippedSet(GearSetId setId) const {
    if (setId == GearSetId::kNone) return 0U;
    uint8_t n = 0;
    for (uint8_t i = 0; i < kEquipSlotCount; ++i) if (equipped_[i].valid && equipped_[i].setId == setId) ++n;
    return n;
}

GearStatTotals GearVault::equippedTotals() const {
    GearStatTotals t{};
    for (uint8_t i = 0; i < kEquipSlotCount; ++i) {
        if (!equipped_[i].valid) continue;
        t.bonusDmg   += equipped_[i].bonusDmg;
        t.bonusHp    += equipped_[i].bonusHp;
        t.bonusBlock += equipped_[i].bonusBlock;
        t.bonusD20   += equipped_[i].bonusD20;
        t.bonusTorch += equipped_[i].bonusTorch;
    }
    const uint8_t cRat  = countEquippedSet(GearSetId::kCellarRat);
    const uint8_t cTax  = countEquippedSet(GearSetId::kTaxmans);
    const uint8_t cBrew = countEquippedSet(GearSetId::kBrewmaster);
    const uint8_t cCurs = countEquippedSet(GearSetId::kCursed);
    if (cRat >= 2U)  { t.bonusTorch += 1; t.bonusD20 += 1; ++t.activeSets; if (cRat >= 3U)  t.bonusDmg += 2; }
    if (cTax >= 2U)  { t.bonusD20 += 2; ++t.activeSets;                    if (cTax >= 3U)  t.bonusBlock += 3; }
    if (cBrew >= 2U) { t.bonusHp += 4; t.bonusBlock += 2; ++t.activeSets;  if (cBrew >= 3U) t.bonusDmg += 2; }
    if (cCurs >= 2U) { t.bonusDmg += 3; t.bonusHp -= 2; ++t.activeSets;    if (cCurs >= 3U) t.bonusDmg += 3; }
    return t;
}

void GearVault::formatPaperDollSummary(char* buf, size_t bufSize, EquipSlot highlightSlot) const {
    if (buf == nullptr || bufSize == 0U) return;
    const uint8_t hi = static_cast<uint8_t>(highlightSlot) % kEquipSlotCount;
    const GearStatTotals tot = equippedTotals();
    std::snprintf(buf, bufSize,
                  "   [HEAD: %s]\n"
                  "[WPN: %s]  (O)  [OFF: %s]\n"
                  "  [ARMOR: %s]\n"
                  "[R1: %s] [NECK: %s] [R2: %s]\n"
                  "   [FEET: %s]\n"
                  "Totals: DMG %+d | HP %+d | BLK %+d | Sets %u",
                  equipped_[3].valid ? equipped_[3].name : (hi == 3U ? ">Empty<" : "Empty"),
                  equipped_[0].valid ? equipped_[0].name : (hi == 0U ? ">Empty<" : "Empty"),
                  equipped_[1].valid ? equipped_[1].name : (hi == 1U ? ">Empty<" : "Empty"),
                  equipped_[2].valid ? equipped_[2].name : (hi == 2U ? ">Empty<" : "Empty"),
                  equipped_[5].valid ? equipped_[5].name : (hi == 5U ? ">Empty<" : "Empty"),
                  equipped_[7].valid ? equipped_[7].name : (hi == 7U ? ">Empty<" : "Empty"),
                  equipped_[6].valid ? equipped_[6].name : (hi == 6U ? ">Empty<" : "Empty"),
                  equipped_[4].valid ? equipped_[4].name : (hi == 4U ? ">Empty<" : "Empty"),
                  static_cast<int>(tot.bonusDmg), static_cast<int>(tot.bonusHp),
                  static_cast<int>(tot.bonusBlock), static_cast<unsigned>(tot.activeSets));
}

const char* GearVault::slotName(EquipSlot slot) {
    static constexpr const char* kNames[8] = {"MAIN", "OFF", "ARMOR", "HEAD", "FEET", "RING 1", "RING 2", "NECK"};
    const uint8_t i = static_cast<uint8_t>(slot);
    return (i < 8U) ? kNames[i] : "GEAR";
}

const char* GearVault::categoryName(ItemCategory cat) {
    static constexpr const char* kNames[5] = {"ALL", "WEAPONS", "ARMOR", "JEWELRY", "RELICS"};
    const uint8_t i = static_cast<uint8_t>(cat);
    return (i < 5U) ? kNames[i] : "ALL";
}

const char* GearVault::sortModeName(GearSortMode mode) {
    static constexpr const char* kNames[4] = {"RARITY", "SLOT", "VALUE", "POWER"};
    const uint8_t i = static_cast<uint8_t>(mode);
    return (i < 4U) ? kNames[i] : "RARITY";
}

const char* GearVault::setName(GearSetId setId) {
    switch (setId) {
        case GearSetId::kCellarRat:  return "Cellar Rat";
        case GearSetId::kTaxmans:    return "Taxman's";
        case GearSetId::kBrewmaster: return "Brewmaster's";
        case GearSetId::kCursed:     return "Cursed";
        default:                     return "";
    }
}

const char* GearVault::quickItemName(QuickItemKind kind) {
    switch (kind) {
        case QuickItemKind::kAlePotion: return "Ale Potion (+6 HP)";
        case QuickItemKind::kTorchOil:  return "Torch Oil (+3 TRC)";
        case QuickItemKind::kSmokeBomb: return "Smoke Bomb (+6 BLK)";
        default:                        return "(Empty)";
    }
}

int16_t GearVault::itemPowerScore(const GearItem& item) {
    return static_cast<int16_t>(item.bonusDmg * 3 + item.bonusHp + item.bonusBlock * 2 +
                                item.bonusD20 * 2 + item.bonusTorch * 2);
}

void GearVault::formatItemStats(const GearItem& item, char* buf, size_t bufSize) {
    if (buf == nullptr || bufSize == 0U) return;
    const char* sName = setName(item.setId);
    if (item.reforgeLevel > 0U || sName[0] != '\0') {
        std::snprintf(buf, bufSize, "[%s +%u %s] DMG %+d | HP %+d | BLK %+d | d20 %+d | %uG",
                      slotName(item.slot), static_cast<unsigned>(item.reforgeLevel), sName,
                      static_cast<int>(item.bonusDmg), static_cast<int>(item.bonusHp),
                      static_cast<int>(item.bonusBlock), static_cast<int>(item.bonusD20),
                      static_cast<unsigned>(item.goldValue));
    } else {
        std::snprintf(buf, bufSize, "[%s] DMG %+d | HP %+d | BLK %+d | d20 %+d | %uG",
                      slotName(item.slot), static_cast<int>(item.bonusDmg),
                      static_cast<int>(item.bonusHp), static_cast<int>(item.bonusBlock),
                      static_cast<int>(item.bonusD20), static_cast<unsigned>(item.goldValue));
    }
}

}  // namespace sunkpint