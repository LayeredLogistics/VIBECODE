#pragma once

#include <cstddef>
#include <cstdint>

namespace sunkpint {

constexpr uint8_t  kBountyOptionCount  = 3;
constexpr uint8_t  kShopItemCount      = 3;
constexpr uint8_t  kRenoOptionCount    = 3;
constexpr uint8_t  kGossipMaxEntries   = 6;
constexpr size_t   kGossipLineLen      = 64;
constexpr uint16_t kMaxBarTabCredit    = 100;
constexpr uint32_t kWheelSpinCostG     = 10;
constexpr uint32_t kHighLowWagerG      = 15;

enum class BountyKind : uint8_t {
    kSlayFoes   = 0,
    kBreachRoom = 1,
    kOpenChests = 2
};

enum class DrinkFlight : uint8_t {
    kNone          = 0,
    kHairOfTheDog  = 1,
    kWellWhiskey   = 2,
    kEspressoStout = 3
};

enum class BarBetKind : uint8_t {
    kNone        = 0,
    kBlindDrunk  = 1,
    kGlassCannon = 2
};

enum class TavernRenoKind : uint8_t {
    kGildedTap        = 0,
    kReinforcedOak    = 1,
    kMemorialLanterns = 2
};

struct BountyDef {
    const char* title;
    const char* desc;
    BountyKind  kind;
    uint8_t     target;
    uint16_t    rewardGold;
};

struct ShopItemDef {
    const char* label;
    const char* desc;
    uint16_t    baseCost;
};

struct TavernRenoDef {
    const char* title;
    const char* desc;
    uint8_t     trophyCost;
    uint8_t     maskBit;
};

struct CampaignStats {
    uint16_t totalRuns       = 0;
    uint16_t totalKills      = 0;
    uint16_t totalBosses     = 0;
    uint32_t totalGoldEarned = 0;
    uint16_t dreamResets     = 0;
};

struct WheelOutcome {
    int16_t     goldDelta  = 0;
    int8_t      hpDelta    = 0;
    int8_t      torchDelta = 0;
    uint8_t     scrapDelta = 0;
    bool        grantLoot  = false;
    const char* text       = "";
};

struct HighLowResult {
    uint8_t     houseRoll  = 10;
    uint8_t     playerRoll = 10;
    bool        won        = false;
    int16_t     goldDelta  = 0;
    const char* text       = "";
};

class TavernHub {
public:
    TavernHub();

    void reset();
    void resetRunStateKeepCampaign();
    void restoreState(int8_t activeBounty, uint8_t bountyProgress, uint8_t forgeBonusDmg);

    static bool isHappyHour(uint8_t hour24);
    static bool isLastCall(uint8_t hour24);

    // --- Strict 1-Active / 1-Per-Floor Tough Bounty Board ---
    static const BountyDef& bountyDef(uint8_t idx);
    bool     hasActiveBounty() const;
    int8_t   activeBountyIdx() const;
    uint8_t  bountyProgress() const;
    bool     isBountyComplete() const;
    bool     canAcceptBountyOnFloor(uint8_t floorNum) const;
    bool     acceptBountyForFloor(uint8_t idx, uint8_t floorNum);
    bool     recordBountyProgress(BountyKind kind, uint8_t amount = 1);
    uint16_t claimBountyReward();

    void        formatBountyDockSub(char* buf, size_t bufSize) const;
    const char* bountyDockBadge() const;
    void        formatBountyBody(char* buf, size_t bufSize, uint8_t floorNum) const;

    static const ShopItemDef& shopItemDef(uint8_t idx);
    static uint32_t shopItemPrice(uint8_t idx, uint8_t surchargePct, bool happyHour = false);
    uint8_t forgeBonusDmg() const;
    void    addForgeBonusDmg(uint8_t amount);
    void    formatShopBody(char* buf, size_t bufSize, uint8_t surchargePct, bool happyHour = false) const;

    static const TavernRenoDef& renoDef(uint8_t idx);
    uint8_t renovationMask() const;
    void    setRenovationMask(uint8_t mask);
    bool    hasRenovation(TavernRenoKind reno) const;
    bool    purchaseRenovation(uint8_t idx, uint16_t& inOutTrophies);
    uint8_t renoBonusAp() const;
    uint8_t renoBonusHp() const;
    uint8_t renoBonusTorch() const;
    uint8_t renoBonusBossTrophies() const;
    void    formatRenovationsBody(char* buf, size_t bufSize, uint16_t trophies) const;

    const CampaignStats& stats() const;
    void setStats(const CampaignStats& st);
    void recordRunStarted();
    void recordKill(uint8_t count = 1);
    void recordBossKill(uint8_t count = 1);
    void recordGoldEarned(uint32_t gold);
    void recordDreamReset();
    void formatCampaignStats(char* buf, size_t bufSize, uint16_t trophies) const;

    uint16_t barTabDebt() const;
    void     setBarTabDebt(uint16_t debt);
    bool     borrowBarTab(uint16_t amount);
    uint16_t payBarTab(uint16_t amount);
    void     accrueBarTabInterest();
    bool     isBouncerDue() const;

    DrinkFlight activeFlight() const;
    void        setActiveFlight(DrinkFlight flight);
    static uint32_t    flightPrice(DrinkFlight flight, bool happyHour);
    static const char* flightName(DrinkFlight flight);

    BarBetKind activeBarBet() const;
    void       setActiveBarBet(BarBetKind bet);
    static const char* barBetName(BarBetKind bet);

    uint32_t wheelSpinDay() const;
    void     setWheelSpinDay(uint32_t dayStamp);
    bool     canSpinWheelToday(uint32_t dayStamp) const;
    static WheelOutcome  spinWheelOfBadDecisions(uint32_t seed);
    static HighLowResult playHighLowD20(bool guessHigh, uint32_t seed);

    void    addGossip(const char* fmt, ...);
    uint8_t gossipCount() const;
    void    formatGossipBody(char* buf, size_t bufSize) const;

private:
    int8_t        activeBounty_      = -1;
    uint8_t       bountyProg_        = 0;
    uint8_t       bountyFloorSlot_   = 0;
    bool          bountyUsedOnFloor_ = false;
    uint8_t       forgeBonusDmg_     = 0;
    uint8_t       renoMask_          = 0;
    CampaignStats stats_{};
    uint16_t      barTabDebt_        = 0;
    DrinkFlight   activeFlight_      = DrinkFlight::kNone;
    BarBetKind    activeBarBet_      = BarBetKind::kNone;
    uint32_t      wheelSpinDay_      = 0;
    char          gossip_[kGossipMaxEntries][kGossipLineLen]{};
    uint8_t       gossipCount_       = 0;
    uint8_t       gossipHead_        = 0;
};

}  // namespace sunkpint