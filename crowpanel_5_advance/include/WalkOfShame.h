#pragma once

#include <cstddef>
#include <cstdint>

namespace sunkpint {

class GameData;
class GearVault;
struct CardDef;

constexpr uint8_t kMaxStrikeOutCount = 4;
constexpr uint8_t kCemeteryMaxEntries = 12;
constexpr size_t  kEpitaphTextLen    = 72;
constexpr size_t  kClassNameCopyLen  = 24;

struct WalkOfShameState {
    uint8_t  strikes          = 0;
    bool     blackEye         = false;
    bool     dunceCap         = false;
    uint8_t  shopSurchargePct = 0;
    uint8_t  apPenalty        = 0;
    uint16_t soulDebt         = 0;
    bool     hasCurseCard     = false;
    char     curseCardId[24]  = "";
};

struct TombstoneEntry {
    bool     used                        = false;
    uint8_t  classIdx                    = 0;
    uint8_t  floorReached                = 1;
    uint8_t  strikesAtFall               = kMaxStrikeOutCount;
    bool     greedKo                     = false;
    char     className[kClassNameCopyLen] = "";
    char     epitaph[kEpitaphTextLen]     = "";
};

struct KnockoutReport {
    uint8_t  strikeNum             = 1;
    uint16_t wakeHp                = 12;
    uint32_t goldLost              = 0;
    uint8_t  itemsConfiscated      = 0;
    bool     dunceCapApplied       = false;
    uint16_t soulDebtAdded         = 0;
    bool     classStruckOut        = false;
    bool     allClassesFallen      = false;
    char     confiscatedNames[96]  = "";
    char     curseCardName[32]     = "";
    char     epitaph[kEpitaphTextLen] = "";
    char     headline[40]          = "WALK OF SHAME";
    char     summary[224]          = "";
};

class WalkOfShame {
public:
    WalkOfShame() = default;

    const WalkOfShameState& state() const;
    void reset();
    void resetRunStrikesOnly();
    void restoreState(const WalkOfShameState& state);

    // Per-class strike-out bitmask (bit `classIdx` set when strikes >= 4 or Greed KO).
    uint16_t deadClassMask() const;
    void setDeadClassMask(uint16_t mask);
    bool isClassDead(uint8_t classIdx) const;
    uint8_t deadClassCount() const;
    bool areAllClassesDead(uint8_t totalClasses) const;

    // Applies progressive knockout strike and checks 4-strike / Greed-KO permadeath.
    KnockoutReport applyKnockout(uint16_t heroMaxHp,
                                 GearVault& vault,
                                 const GameData& data,
                                 uint32_t seed,
                                 uint8_t classIdx = 0,
                                 const char* className = "Hero",
                                 uint8_t floorNum = 1,
                                 bool greedKo = false,
                                 uint8_t totalClasses = 8);

    // Sunken Cemetery memorial records (newest first).
    uint8_t cemeteryCount() const;
    const TombstoneEntry* cemeteryAt(uint8_t index) const;
    void restoreCemetery(const TombstoneEntry* entries, uint8_t count);
    void clearCemetery();
    void formatCemeterySummary(char* buf, size_t bufSize) const;

    const CardDef* activeCurseCard(const GameData& data) const;
    bool pardonOnFloorClear();
    bool reduceShameByBounty();

    uint32_t penanceCost() const;
    uint8_t effectiveMaxAp(uint8_t baseAp) const;

    void formatDockSubtitle(char* buf, size_t bufSize) const;
    const char* dockBadge() const;
    void formatInspectorSummary(char* buf, size_t bufSize) const;

private:
    void recordTombstone(uint8_t classIdx,
                         const char* className,
                         uint8_t floorNum,
                         uint8_t strikes,
                         bool greedKo,
                         uint32_t seed,
                         char* outEpitaph,
                         size_t epitaphLen);

    WalkOfShameState state_{};
    uint16_t         deadClassMask_ = 0;
    TombstoneEntry   cemetery_[kCemeteryMaxEntries]{};
    uint8_t          cemeteryCount_ = 0;
};

}  // namespace sunkpint