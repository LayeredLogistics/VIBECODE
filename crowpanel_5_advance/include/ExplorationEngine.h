#pragma once

#include "IsoRenderer.h"

#include <cstdint>

namespace sunkpint {

class GameData;

constexpr uint8_t kMaxPathSteps         = 16;
constexpr uint8_t kEncounterChoiceCount = 3;
constexpr uint8_t kRoomsPerFloor        = 5;  // 4 standard rooms + Room 5 Boss Room
constexpr uint8_t kMinDailyFloors       = 3;

struct GridCoord {
    uint8_t col = 0;
    uint8_t row = 0;
};

struct IsoStepPath {
    GridCoord steps[kMaxPathSteps]{};
    uint8_t   length = 0;
    uint8_t   cursor = 0;

    bool hasNext() const { return cursor < length; }
    void clear() {
        length = 0;
        cursor = 0;
    }
};

struct EncounterChoice {
    const char* label;
    uint8_t     dc;          // 0 = auto-success (hidden from player)
    int8_t      passHp;
    int16_t     passGold;
    int8_t      passTorch;
    const char* passText;
    int8_t      failHp;
    int16_t     failGold;
    int8_t      failTorch;
    const char* failText;
};

struct EncounterDef {
    const char*     title;
    const char*     prompt;
    EncounterChoice choices[kEncounterChoiceCount];
};

struct EncounterOutcome {
    uint8_t     rawRoll    = 10;
    int8_t      bonus      = 0;
    int16_t     totalRoll  = 10;
    uint8_t     dc         = 0;
    bool        success    = true;
    int8_t      hpDelta    = 0;
    int16_t     goldDelta  = 0;
    int8_t      torchDelta = 0;
    const char* summary    = "";
};

class ExplorationEngine {
public:
    static bool isWalkable(IsoTileType type);

    static uint32_t computeRoomSeed(uint32_t dailyWorldSeed, uint8_t floorNum, uint8_t roomNum);
    static bool     isBossRoom(uint8_t roomNum);
    static bool     isBreakTavernAfterFloor(uint8_t clearedFloor, uint8_t tavernInterval);

    static bool findPath(const IsoRoomState& room,
                         uint8_t startCol,
                         uint8_t startRow,
                         uint8_t dstCol,
                         uint8_t dstRow,
                         IsoStepPath& outPath);

    static void generateRoom(IsoRoomState& room,
                             uint8_t floorNum,
                             uint8_t roomNum,
                             uint8_t torchRadius,
                             const char* heroName,
                             uint16_t heroHp,
                             uint16_t heroMaxHp,
                             const GameData& data,
                             uint32_t seed);

    static const EncounterDef& pickEncounter(uint32_t seed);
    static void shuffleChoiceOrder(uint8_t outOrder[kEncounterChoiceCount], uint32_t seed);
    static EncounterOutcome resolveChoice(const EncounterDef& enc,
                                          uint8_t choiceIdx,
                                          int8_t classD20Bonus,
                                          uint32_t rollSeed);
};

}  // namespace sunkpint