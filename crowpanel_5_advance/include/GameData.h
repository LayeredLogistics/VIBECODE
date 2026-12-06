#pragma once

#include "UiTheme.h"

#include <cstddef>
#include <cstdint>

namespace sunkpint {

class StorageManager;

constexpr const char* kClassesJsonPath  = "/game_data/classes.json";
constexpr const char* kCardsJsonPath    = "/game_data/cards.json";
constexpr const char* kMonstersJsonPath = "/game_data/monsters.json";
constexpr const char* kCursesJsonPath   = "/game_data/curses.json";

constexpr uint8_t kStarterDeckSize = 4;
constexpr uint8_t kMaxClasses      = 12;
constexpr uint8_t kMaxCards        = 64;
constexpr uint8_t kMaxMonsters     = 32;
constexpr uint8_t kMaxCurses       = 12;

enum class CardKind : uint8_t {
    kAttack   = 0,
    kDefense  = 1,
    kUtility  = 2,
    kMischief = 3,
    kCurse    = 4
};

struct ClassDef {
    char     id[24]                                = "";
    char     name[24]                              = "";
    char     title[36]                             = "";
    char     perk[72]                              = "";
    uint16_t baseHp                                = 24;
    uint8_t  baseAp                                = 6;
    uint16_t startGold                             = 50;
    int8_t   d20Bonus                              = 0;
    char     starterCardIds[kStarterDeckSize][24]  = {{0}};
};

struct CardDef {
    char       id[24]          = "";
    char       name[24]        = "";
    char       shortEffect[32] = "";
    char       description[96] = "";
    uint8_t    apCost          = 1;
    uint8_t    power           = 0;
    uint8_t    range           = 1;
    CardKind   kind            = CardKind::kAttack;
    RarityTier rarity          = RarityTier::kCommon;
    bool       knockback       = false;
    bool       aoe             = false;
};

struct MonsterDef {
    char     id[24]    = "";
    char     name[24]  = "";
    char     taunt[64] = "";
    uint8_t  minFloor  = 1;
    uint16_t maxHp     = 12;
    uint8_t  atkDamage = 3;
    uint8_t  moveRange = 1;
    uint16_t goldDrop  = 10;
    bool     isBoss    = false;
};

struct CurseDef {
    uint8_t strikeLevel        = 1;
    char    name[24]           = "";
    char    cardId[24]         = "";
    char    penaltySummary[88] = "";
    uint8_t hpRestorePct       = 50;
    uint8_t goldPenaltyPct     = 15;
    uint8_t shopMarkupPct      = 0;
    uint8_t apPenalty          = 0;
    bool    confiscateItem     = false;
    bool    dunceCap           = false;
    bool    soulDebt           = false;
};

struct GameDatabase {
    uint8_t    classCount   = 0;
    uint8_t    cardCount    = 0;
    uint8_t    monsterCount = 0;
    uint8_t    curseCount   = 0;
    ClassDef   classes[kMaxClasses];
    CardDef    cards[kMaxCards];
    MonsterDef monsters[kMaxMonsters];
    CurseDef   curses[kMaxCurses];
};

class GameData {
public:
    GameData();
    ~GameData();

    GameData(const GameData&) = delete;
    GameData& operator=(const GameData&) = delete;

    // Allocates PSRAM database, seeds missing /game_data/*.json files, and loads all packs.
    bool load(StorageManager& storage, bool forceReseed = false);
    void clear();

    bool isLoaded() const;

    uint8_t classCount() const;
    uint8_t cardCount() const;
    uint8_t monsterCount() const;
    uint8_t curseCount() const;

    const ClassDef*   classAt(uint8_t index) const;
    const ClassDef*   findClassById(const char* id) const;
    const CardDef*    cardAt(uint8_t index) const;
    const CardDef*    findCardById(const char* id) const;
    const MonsterDef* monsterAt(uint8_t index) const;
    const MonsterDef* findMonsterById(const char* id) const;
    const CurseDef*   curseForStrike(uint8_t strikeLevel) const;

    // Populates up to kStarterDeckSize card pointers for the given class index.
    // Returns count of resolved starter cards.
    uint8_t getStarterDeck(uint8_t classIndex, const CardDef* outCards[kStarterDeckSize]) const;

    void logSummary() const;

private:
    bool ensureAllocated();
    bool seedMissingFiles(StorageManager& storage, bool forceOverwrite) const;
    bool loadClasses(StorageManager& storage);
    bool loadCards(StorageManager& storage);
    bool loadMonsters(StorageManager& storage);
    bool loadCurses(StorageManager& storage);

    static void       copySafe(char* dst, size_t dstSize, const char* src);
    static bool       equalsIgnoreCase(const char* a, const char* b);
    static CardKind   parseCardKind(const char* str);
    static RarityTier parseRarity(const char* str);

    GameDatabase* db_;
    bool          loaded_;
};

}  // namespace sunkpint