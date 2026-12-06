#include "GameData.h"

#include "GameDataDefaults.h"
#include "StorageManager.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <new>

namespace sunkpint {

namespace {

struct PsramJsonAllocator final : ArduinoJson::Allocator {
    void* allocate(size_t size) override {
        void* ptr = ps_malloc(size);
        return (ptr != nullptr) ? ptr : std::malloc(size);
    }

    void deallocate(void* ptr) override {
        std::free(ptr);
    }

    void* reallocate(void* ptr, size_t newSize) override {
        void* resized = ps_realloc(ptr, newSize);
        return (resized != nullptr) ? resized : std::realloc(ptr, newSize);
    }
};

PsramJsonAllocator g_psramJsonAlloc;

struct DefaultPackEntry {
    const char* path;
    const char* (*jsonFn)();
};

constexpr DefaultPackEntry kDefaultPacks[] = {
    {kClassesJsonPath,  GameDataDefaults::classesJson},
    {kCardsJsonPath,    GameDataDefaults::cardsJson},
    {kMonstersJsonPath, GameDataDefaults::monstersJson},
    {kCursesJsonPath,   GameDataDefaults::cursesJson}
};

}  // namespace

GameData::GameData() : db_(nullptr), loaded_(false) {}

GameData::~GameData() {
    if (db_ != nullptr) {
        std::free(db_);
        db_ = nullptr;
    }
}

bool GameData::load(StorageManager& storage, bool forceReseed) {
    loaded_ = false;
    if (!ensureAllocated()) {
        return false;
    }
    clear();

    if (!storage.isMounted()) {
        Serial.println("[DATA] ERROR: LittleFS not mounted; cannot load /game_data.");
        return false;
    }

    storage.ensureDir("/game_data");
    if (!seedMissingFiles(storage, forceReseed)) {
        Serial.println("[DATA] WARNING: One or more default JSON packs failed to seed.");
    }

    const bool okCards    = loadCards(storage);
    const bool okClasses  = loadClasses(storage);
    const bool okMonsters = loadMonsters(storage);
    const bool okCurses   = loadCurses(storage);

    loaded_ = okCards && okClasses && (db_->classCount > 0) && (db_->cardCount > 0);
    if (!okMonsters || !okCurses) {
        Serial.println("[DATA] WARNING: Optional monster/curse pack loaded with warnings.");
    }

    logSummary();
    return loaded_;
}

void GameData::clear() {
    if (db_ != nullptr) {
        new (db_) GameDatabase{};
    }
    loaded_ = false;
}

bool GameData::isLoaded() const {
    return loaded_ && (db_ != nullptr);
}

uint8_t GameData::classCount() const {
    return (db_ != nullptr) ? db_->classCount : 0U;
}

uint8_t GameData::cardCount() const {
    return (db_ != nullptr) ? db_->cardCount : 0U;
}

uint8_t GameData::monsterCount() const {
    return (db_ != nullptr) ? db_->monsterCount : 0U;
}

uint8_t GameData::curseCount() const {
    return (db_ != nullptr) ? db_->curseCount : 0U;
}

const ClassDef* GameData::classAt(uint8_t index) const {
    if (db_ == nullptr || index >= db_->classCount) {
        return nullptr;
    }
    return &db_->classes[index];
}

const ClassDef* GameData::findClassById(const char* id) const {
    if (db_ == nullptr || id == nullptr || id[0] == '\0') {
        return nullptr;
    }
    for (uint8_t i = 0; i < db_->classCount; ++i) {
        if (equalsIgnoreCase(db_->classes[i].id, id)) {
            return &db_->classes[i];
        }
    }
    return nullptr;
}

const CardDef* GameData::cardAt(uint8_t index) const {
    if (db_ == nullptr || index >= db_->cardCount) {
        return nullptr;
    }
    return &db_->cards[index];
}

const CardDef* GameData::findCardById(const char* id) const {
    if (db_ == nullptr || id == nullptr || id[0] == '\0') {
        return nullptr;
    }
    for (uint8_t i = 0; i < db_->cardCount; ++i) {
        if (equalsIgnoreCase(db_->cards[i].id, id)) {
            return &db_->cards[i];
        }
    }
    return nullptr;
}

const MonsterDef* GameData::monsterAt(uint8_t index) const {
    if (db_ == nullptr || index >= db_->monsterCount) {
        return nullptr;
    }
    return &db_->monsters[index];
}

const MonsterDef* GameData::findMonsterById(const char* id) const {
    if (db_ == nullptr || id == nullptr || id[0] == '\0') {
        return nullptr;
    }
    for (uint8_t i = 0; i < db_->monsterCount; ++i) {
        if (equalsIgnoreCase(db_->monsters[i].id, id)) {
            return &db_->monsters[i];
        }
    }
    return nullptr;
}

const CurseDef* GameData::curseForStrike(uint8_t strikeLevel) const {
    if (db_ == nullptr || strikeLevel == 0U || db_->curseCount == 0U) {
        return nullptr;
    }
    const CurseDef* highest = nullptr;
    for (uint8_t i = 0; i < db_->curseCount; ++i) {
        const CurseDef& c = db_->curses[i];
        if (c.strikeLevel == strikeLevel) {
            return &c;
        }
        if (highest == nullptr || c.strikeLevel > highest->strikeLevel) {
            highest = &c;
        }
    }
    return highest;
}

uint8_t GameData::getStarterDeck(uint8_t classIndex, const CardDef* outCards[kStarterDeckSize]) const {
    for (uint8_t i = 0; i < kStarterDeckSize; ++i) {
        outCards[i] = nullptr;
    }
    const ClassDef* cls = classAt(classIndex);
    if (cls == nullptr) {
        return 0U;
    }

    uint8_t found = 0U;
    for (uint8_t i = 0; i < kStarterDeckSize; ++i) {
        const CardDef* card = findCardById(cls->starterCardIds[i]);
        if (card != nullptr) {
            outCards[found++] = card;
        }
    }
    return found;
}

void GameData::logSummary() const {
    Serial.printf("[DATA] Loaded %u classes, %u cards, %u monsters, %u curses (DB=%u B in PSRAM)\n",
                  static_cast<unsigned>(classCount()),
                  static_cast<unsigned>(cardCount()),
                  static_cast<unsigned>(monsterCount()),
                  static_cast<unsigned>(curseCount()),
                  static_cast<unsigned>(sizeof(GameDatabase)));
}

bool GameData::ensureAllocated() {
    if (db_ != nullptr) {
        return true;
    }
    void* mem = ps_malloc(sizeof(GameDatabase));
    if (mem == nullptr) {
        mem = std::malloc(sizeof(GameDatabase));
    }
    if (mem == nullptr) {
        Serial.println("[DATA] ERROR: Failed to allocate GameDatabase in PSRAM.");
        return false;
    }
    db_ = new (mem) GameDatabase{};
    return true;
}

bool GameData::seedMissingFiles(StorageManager& storage, bool forceOverwrite) const {
    bool allOk = true;
    for (const DefaultPackEntry& entry : kDefaultPacks) {
        if (!forceOverwrite && storage.exists(entry.path)) {
            continue;
        }
        const char* payload = entry.jsonFn();
        const size_t len    = std::strlen(payload);
        const bool ok       = storage.writeTextFileAtomic(entry.path, payload, len);
        Serial.printf("[DATA] %s %s (%u B): %s\n",
                      forceOverwrite ? "Reseeded" : "Seeded",
                      entry.path,
                      static_cast<unsigned>(len),
                      ok ? "OK" : "FAIL");
        if (!ok) {
            allOk = false;
        }
    }
    return allOk;
}

bool GameData::loadClasses(StorageManager& storage) {
    JsonDocument doc(&g_psramJsonAlloc);
    if (!storage.readJsonFile(kClassesJsonPath, doc)) {
        return false;
    }

    JsonArrayConst arr = doc["classes"].as<JsonArrayConst>();
    if (arr.isNull()) {
        return false;
    }

    for (JsonObjectConst obj : arr) {
        if (db_->classCount >= kMaxClasses) {
            break;
        }
        ClassDef& cls = db_->classes[db_->classCount];
        cls = ClassDef{};
        copySafe(cls.id, sizeof(cls.id), obj["id"] | "");
        copySafe(cls.name, sizeof(cls.name), obj["name"] | "Unnamed");
        copySafe(cls.title, sizeof(cls.title), obj["title"] | "");
        copySafe(cls.perk, sizeof(cls.perk), obj["perk"] | "");
        cls.baseHp    = static_cast<uint16_t>(obj["hp"] | 24);
        cls.baseAp    = static_cast<uint8_t>(obj["ap"] | 6);
        cls.startGold = static_cast<uint16_t>(obj["gold"] | 50);
        cls.d20Bonus  = static_cast<int8_t>(obj["d20_bonus"] | 0);

        JsonArrayConst deck = obj["starter_cards"].as<JsonArrayConst>();
        uint8_t slot = 0U;
        for (JsonVariantConst cardId : deck) {
            if (slot >= kStarterDeckSize) {
                break;
            }
            copySafe(cls.starterCardIds[slot++], sizeof(cls.starterCardIds[0]), cardId | "");
        }

        if (cls.id[0] != '\0') {
            ++db_->classCount;
        }
    }
    return db_->classCount > 0U;
}

bool GameData::loadCards(StorageManager& storage) {
    JsonDocument doc(&g_psramJsonAlloc);
    if (!storage.readJsonFile(kCardsJsonPath, doc)) {
        return false;
    }

    JsonArrayConst arr = doc["cards"].as<JsonArrayConst>();
    if (arr.isNull()) {
        return false;
    }

    for (JsonObjectConst obj : arr) {
        if (db_->cardCount >= kMaxCards) {
            break;
        }
        CardDef& c = db_->cards[db_->cardCount];
        c = CardDef{};
        copySafe(c.id, sizeof(c.id), obj["id"] | "");
        copySafe(c.name, sizeof(c.name), obj["name"] | "Card");
        copySafe(c.shortEffect, sizeof(c.shortEffect), obj["short"] | "");
        copySafe(c.description, sizeof(c.description), obj["desc"] | "");
        c.apCost    = static_cast<uint8_t>(obj["ap"] | 1);
        c.power     = static_cast<uint8_t>(obj["pow"] | 0);
        c.range     = static_cast<uint8_t>(obj["rng"] | 1);
        c.kind      = parseCardKind(obj["kind"] | "attack");
        c.rarity    = parseRarity(obj["rarity"] | "common");
        c.knockback = obj["kb"] | false;
        c.aoe       = obj["aoe"] | false;

        if (c.id[0] != '\0') {
            ++db_->cardCount;
        }
    }
    return db_->cardCount > 0U;
}

bool GameData::loadMonsters(StorageManager& storage) {
    JsonDocument doc(&g_psramJsonAlloc);
    if (!storage.readJsonFile(kMonstersJsonPath, doc)) {
        return false;
    }

    JsonArrayConst arr = doc["monsters"].as<JsonArrayConst>();
    if (arr.isNull()) {
        return false;
    }

    for (JsonObjectConst obj : arr) {
        if (db_->monsterCount >= kMaxMonsters) {
            break;
        }
        MonsterDef& m = db_->monsters[db_->monsterCount];
        m = MonsterDef{};
        copySafe(m.id, sizeof(m.id), obj["id"] | "");
        copySafe(m.name, sizeof(m.name), obj["name"] | "Goblin");
        copySafe(m.taunt, sizeof(m.taunt), obj["taunt"] | "");
        m.minFloor  = static_cast<uint8_t>(obj["floor"] | 1);
        m.maxHp     = static_cast<uint16_t>(obj["hp"] | 12);
        m.atkDamage = static_cast<uint8_t>(obj["atk"] | 3);
        m.moveRange = static_cast<uint8_t>(obj["move"] | 1);
        m.goldDrop  = static_cast<uint16_t>(obj["gold"] | 10);
        m.isBoss    = obj["boss"] | false;

        if (m.id[0] != '\0') {
            ++db_->monsterCount;
        }
    }
    return db_->monsterCount > 0U;
}

bool GameData::loadCurses(StorageManager& storage) {
    JsonDocument doc(&g_psramJsonAlloc);
    if (!storage.readJsonFile(kCursesJsonPath, doc)) {
        return false;
    }

    JsonArrayConst arr = doc["curses"].as<JsonArrayConst>();
    if (arr.isNull()) {
        return false;
    }

    for (JsonObjectConst obj : arr) {
        if (db_->curseCount >= kMaxCurses) {
            break;
        }
        CurseDef& c = db_->curses[db_->curseCount];
        c = CurseDef{};
        c.strikeLevel    = static_cast<uint8_t>(obj["strike"] | 1);
        copySafe(c.name, sizeof(c.name), obj["name"] | "Curse");
        copySafe(c.cardId, sizeof(c.cardId), obj["card_id"] | "");
        copySafe(c.penaltySummary, sizeof(c.penaltySummary), obj["summary"] | "");
        c.hpRestorePct   = static_cast<uint8_t>(obj["hp_pct"] | 50);
        c.goldPenaltyPct = static_cast<uint8_t>(obj["gold_pct"] | 15);
        c.shopMarkupPct  = static_cast<uint8_t>(obj["shop_pct"] | 0);
        c.apPenalty      = static_cast<uint8_t>(obj["ap_pen"] | 0);
        c.confiscateItem = obj["confiscate"] | false;
        c.dunceCap       = obj["dunce"] | false;
        c.soulDebt       = obj["debt"] | false;

        if (c.strikeLevel > 0U) {
            ++db_->curseCount;
        }
    }
    return db_->curseCount > 0U;
}

void GameData::copySafe(char* dst, size_t dstSize, const char* src) {
    if (dst == nullptr || dstSize == 0U) {
        return;
    }
    if (src == nullptr) {
        dst[0] = '\0';
        return;
    }
    size_t len = std::strlen(src);
    if (len >= dstSize) {
        len = dstSize - 1U;
    }
    std::memcpy(dst, src, len);
    dst[len] = '\0';
}

bool GameData::equalsIgnoreCase(const char* a, const char* b) {
    if (a == nullptr || b == nullptr) {
        return false;
    }
    while (*a != '\0' && *b != '\0') {
        if (std::tolower(static_cast<unsigned char>(*a)) !=
            std::tolower(static_cast<unsigned char>(*b))) {
            return false;
        }
        ++a;
        ++b;
    }
    return (*a == '\0' && *b == '\0');
}

CardKind GameData::parseCardKind(const char* str) {
    if (equalsIgnoreCase(str, "defense"))  return CardKind::kDefense;
    if (equalsIgnoreCase(str, "utility"))  return CardKind::kUtility;
    if (equalsIgnoreCase(str, "mischief")) return CardKind::kMischief;
    if (equalsIgnoreCase(str, "curse"))    return CardKind::kCurse;
    return CardKind::kAttack;
}

RarityTier GameData::parseRarity(const char* str) {
    if (equalsIgnoreCase(str, "uncommon"))  return RarityTier::kUncommon;
    if (equalsIgnoreCase(str, "rare"))      return RarityTier::kRare;
    if (equalsIgnoreCase(str, "epic"))      return RarityTier::kEpic;
    if (equalsIgnoreCase(str, "legendary")) return RarityTier::kLegendary;
    if (equalsIgnoreCase(str, "cursed"))    return RarityTier::kCursed;
    return RarityTier::kCommon;
}

}  // namespace sunkpint