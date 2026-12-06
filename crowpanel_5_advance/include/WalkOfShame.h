#pragma once

#include <cstddef>
#include <cstdint>

namespace sunkpint {

class GameData;
class GearVault;
struct CardDef;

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

struct KnockoutReport {
    uint8_t  strikeNum             = 1;
    uint16_t wakeHp                = 12;
    uint32_t goldLost              = 0;
    uint8_t  itemsConfiscated      = 0;
    bool     dunceCapApplied       = false;
    uint16_t soulDebtAdded         = 0;
    char     confiscatedNames[96]  = "";
    char     curseCardName[32]     = "";
    char     headline[40]          = "WALK OF SHAME";
    char     summary[224]          = "";
};

class WalkOfShame {
public:
    WalkOfShame() = default;

    const WalkOfShameState& state() const;
    void reset();
    void restoreState(const WalkOfShameState& state);

    // Applies the next progressive knockout strike (1, 2, 3, 4+) using Carried gold & Backpack.
    KnockoutReport applyKnockout(uint16_t heroMaxHp,
                                 GearVault& vault,
                                 const GameData& data,
                                 uint32_t seed);

    // Returns the active Cursed Trait Card from GameData, or nullptr if none is active.
    const CardDef* activeCurseCard(const GameData& data) const;

    // Clears Dunce Cap & AP penalty upon clearing a floor (keeps Soul-Debt if Strike 4+).
    bool pardonOnFloorClear();

    // Shaves off 1 Strike (or 25G Soul-Debt) when claiming a completed Bounty contract.
    bool reduceShameByBounty();

    // Gold required at the Tavern to clear all active Walk-of-Shame penalties.
    uint32_t penanceCost() const;

    // Effective max AP after Strike 3+ penalty (clamped >= 3).
    uint8_t effectiveMaxAp(uint8_t baseAp) const;

    // Formats concise status strings for the Tavern dock card & inspector.
    void formatDockSubtitle(char* buf, size_t bufSize) const;
    const char* dockBadge() const;
    void formatInspectorSummary(char* buf, size_t bufSize) const;

private:
    WalkOfShameState state_{};
};

}  // namespace sunkpint