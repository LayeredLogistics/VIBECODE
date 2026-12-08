#include "TavernHub.h"

#include <cstdarg>
#include <cstdio>

namespace sunkpint {

namespace {

uint32_t nextRng(uint32_t& s) {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
}

constexpr BountyDef kBounties[kBountyOptionCount] = {
    {"PEST CONTROL", "Slay 3 cellar monsters.",   BountyKind::kSlayFoes,   3, 35},
    {"DEEP DELVER",  "Breach 3 cellar rooms.",    BountyKind::kBreachRoom, 3, 40},
    {"LOOT GOBLIN",  "Pry open 2 brass chests.",  BountyKind::kOpenChests, 2, 30}
};

constexpr ShopItemDef kShopItems[kShopItemCount] = {
    {"STEW (HEAL)",  "Restore full HP at the bar.",      15},
    {"TORCH (8/8)",  "Refill torch fuel to maximum.",    12},
    {"WHETSTONE",    "+1 permanent delve DMG (max +3).", 25}
};

constexpr TavernRenoDef kRenovations[kRenoOptionCount] = {
    {"GILDED TAP",       "+1 Max AP & +15G Happy Hour loot.",    1, (1U << 0)},
    {"REINFORCED OAK",   "+4 Max HP & sturdy bar framing.",      2, (1U << 1)},
    {"MEMORIAL LANTERN", "+1 Torch fuel & +1 Boss Trophy.",      3, (1U << 2)}
};

constexpr WheelOutcome kWheelOutcomes[] = {
    { 35,  0,  0, 0, false, "JACKPOT! Barkeep's tip jar spilled (+35G)!"},
    {  0,  0,  0, 0, true,  "LUCKY SPIN! Won a mystery gear drop!"},
    {  0,  6,  2, 0, false, "FREE ROUND! +6 HP and +2 Torch!"},
    {  0,  0,  0, 4, false, "SCRAP HEAP! Salvaged +4 Reforge Scrap!"},
    {-15,  0,  0, 0, false, "HOUSE WINS! Lost an extra -15G!"},
    {  0, -4,  0, 0, false, "WELL TEQUILA! Violent heartburn (-4 HP)!"}
};

}  // namespace

TavernHub::TavernHub() {
    reset();
}

void TavernHub::reset() {
    activeBounty_  = -1;
    bountyProg_    = 0U;
    forgeBonusDmg_ = 0U;
    renoMask_      = 0U;
    stats_         = CampaignStats{};
    barTabDebt_    = 0U;
    activeFlight_  = DrinkFlight::kNone;
    activeBarBet_  = BarBetKind::kNone;
    wheelSpinDay_  = 0UL;
    gossipCount_   = 0U;
    gossipHead_    = 0U;
    addGossip("Barkeep: 'Cellar rats stole my good tap handle again.'");
    addGossip("Rumor: 'Golden Ale Stops let you haul loot back safely.'");
}

void TavernHub::resetRunStateKeepCampaign() {
    activeBounty_  = -1;
    bountyProg_    = 0U;
    forgeBonusDmg_ = 0U;
    barTabDebt_    = 0U;
    activeFlight_  = DrinkFlight::kNone;
    activeBarBet_  = BarBetKind::kNone;
    addGossip("You wake up with a mug of lukewarm water. Was it a dream?");
}

void TavernHub::restoreState(int8_t activeBounty, uint8_t bountyProgress, uint8_t forgeBonusDmg) {
    activeBounty_  = (activeBounty >= 0 && activeBounty < static_cast<int8_t>(kBountyOptionCount))
                         ? activeBounty
                         : static_cast<int8_t>(-1);
    bountyProg_    = (activeBounty_ >= 0) ? bountyProgress : 0U;
    forgeBonusDmg_ = (forgeBonusDmg > 3U) ? 3U : forgeBonusDmg;
}

bool TavernHub::isHappyHour(uint8_t hour24) { return hour24 >= 17U && hour24 < 20U; }
bool TavernHub::isLastCall(uint8_t hour24)  { return hour24 < 4U; }

const BountyDef& TavernHub::bountyDef(uint8_t idx) { return kBounties[(idx < kBountyOptionCount) ? idx : 0U]; }
bool     TavernHub::hasActiveBounty() const { return activeBounty_ >= 0 && activeBounty_ < static_cast<int8_t>(kBountyOptionCount); }
int8_t   TavernHub::activeBountyIdx() const { return activeBounty_; }
uint8_t  TavernHub::bountyProgress() const  { return bountyProg_; }
bool     TavernHub::isBountyComplete() const { return hasActiveBounty() && bountyProg_ >= kBounties[activeBounty_].target; }

bool TavernHub::acceptBounty(uint8_t idx) {
    if (idx >= kBountyOptionCount) return false;
    activeBounty_ = static_cast<int8_t>(idx);
    bountyProg_   = 0U;
    addGossip("Accepted bounty: %s (+%uG).", kBounties[idx].title, static_cast<unsigned>(kBounties[idx].rewardGold));
    return true;
}

bool TavernHub::recordBountyProgress(BountyKind kind, uint8_t amount) {
    if (!hasActiveBounty() || amount == 0U) return false;
    const BountyDef& def = kBounties[activeBounty_];
    if (def.kind != kind || bountyProg_ >= def.target) return false;
    const uint16_t next = static_cast<uint16_t>(bountyProg_) + amount;
    bountyProg_ = (next >= def.target) ? def.target : static_cast<uint8_t>(next);
    if (bountyProg_ >= def.target) {
        addGossip("Bounty ready to claim: %s!", def.title);
        return true;
    }
    return false;
}

uint16_t TavernHub::claimBountyReward() {
    if (!isBountyComplete()) return 0U;
    const BountyDef& def = kBounties[activeBounty_];
    const uint16_t gold  = def.rewardGold;
    addGossip("Claimed %s bounty (+%uG)!", def.title, static_cast<unsigned>(gold));
    activeBounty_ = -1;
    bountyProg_   = 0U;
    return gold;
}

void TavernHub::formatBountyDockSub(char* buf, size_t bufSize) const {
    if (buf == nullptr || bufSize == 0U) return;
    if (!hasActiveBounty()) {
        std::snprintf(buf, bufSize, "Pick a Contract");
        return;
    }
    const BountyDef& def = kBounties[activeBounty_];
    if (bountyProg_ >= def.target) {
        std::snprintf(buf, bufSize, "CLAIM +%uG!", static_cast<unsigned>(def.rewardGold));
    } else {
        std::snprintf(buf, bufSize, "%u/%u (%uG)",
                      static_cast<unsigned>(bountyProg_),
                      static_cast<unsigned>(def.target),
                      static_cast<unsigned>(def.rewardGold));
    }
}

const char* TavernHub::bountyDockBadge() const {
    if (!hasActiveBounty()) return "OPEN";
    return isBountyComplete() ? "CLAIM" : "ACTIVE";
}

void TavernHub::formatBountyBody(char* buf, size_t bufSize) const {
    if (buf == nullptr || bufSize == 0U) return;
    if (hasActiveBounty()) {
        const BountyDef& def = kBounties[activeBounty_];
        std::snprintf(buf, bufSize, "ACTIVE: %s (%u/%u) | REWARD: +%uG\n%s\n%s",
                      def.title, static_cast<unsigned>(bountyProg_), static_cast<unsigned>(def.target),
                      static_cast<unsigned>(def.rewardGold), def.desc,
                      isBountyComplete() ? "Contract complete! Tap button 1 to claim gold."
                                         : "Pick another contract below to replace it.");
    } else {
        std::snprintf(buf, bufSize,
                      "Select a cellar contract to earn bonus gold:\n"
                      "1) %s: %s (+%uG)\n2) %s: %s (+%uG)\n3) %s: %s (+%uG)",
                      kBounties[0].title, kBounties[0].desc, static_cast<unsigned>(kBounties[0].rewardGold),
                      kBounties[1].title, kBounties[1].desc, static_cast<unsigned>(kBounties[1].rewardGold),
                      kBounties[2].title, kBounties[2].desc, static_cast<unsigned>(kBounties[2].rewardGold));
    }
}

const ShopItemDef& TavernHub::shopItemDef(uint8_t idx) { return kShopItems[(idx < kShopItemCount) ? idx : 0U]; }

uint32_t TavernHub::shopItemPrice(uint8_t idx, uint8_t surchargePct, bool happyHour) {
    uint32_t base = shopItemDef(idx).baseCost;
    if (happyHour && idx == 0U) base = (base + 1U) / 2U;
    return base + (base * surchargePct + 50U) / 100U;
}

uint8_t TavernHub::forgeBonusDmg() const { return forgeBonusDmg_; }
void    TavernHub::addForgeBonusDmg(uint8_t amount) {
    const uint16_t next = static_cast<uint16_t>(forgeBonusDmg_) + amount;
    forgeBonusDmg_ = (next > 3U) ? 3U : static_cast<uint8_t>(next);
}

void TavernHub::formatShopBody(char* buf, size_t bufSize, uint8_t surchargePct, bool happyHour) const {
    if (buf == nullptr || bufSize == 0U) return;
    std::snprintf(buf, bufSize,
                  "Forge: +%u/3 DMG | Surcharge: +%u%%%s\n"
                  "1) %s (%luG): %s\n2) %s (%luG): %s\n3) %s (%luG): %s",
                  static_cast<unsigned>(forgeBonusDmg_), static_cast<unsigned>(surchargePct),
                  happyHour ? " | HAPPY HOUR!" : "",
                  kShopItems[0].label, static_cast<unsigned long>(shopItemPrice(0, surchargePct, happyHour)), kShopItems[0].desc,
                  kShopItems[1].label, static_cast<unsigned long>(shopItemPrice(1, surchargePct, happyHour)), kShopItems[1].desc,
                  kShopItems[2].label, static_cast<unsigned long>(shopItemPrice(2, surchargePct, happyHour)), kShopItems[2].desc);
}

const TavernRenoDef& TavernHub::renoDef(uint8_t idx) {
    return kRenovations[(idx < kRenoOptionCount) ? idx : 0U];
}

uint8_t TavernHub::renovationMask() const { return renoMask_; }
void    TavernHub::setRenovationMask(uint8_t mask) { renoMask_ = mask & 0x07U; }

bool TavernHub::hasRenovation(TavernRenoKind reno) const {
    const uint8_t bit = static_cast<uint8_t>(1U << static_cast<uint8_t>(reno));
    return (renoMask_ & bit) != 0U;
}

bool TavernHub::purchaseRenovation(uint8_t idx, uint16_t& inOutTrophies) {
    if (idx >= kRenoOptionCount) return false;
    const TavernRenoDef& def = kRenovations[idx];
    if ((renoMask_ & def.maskBit) != 0U) return false;
    if (inOutTrophies < def.trophyCost) return false;

    inOutTrophies = static_cast<uint16_t>(inOutTrophies - def.trophyCost);
    renoMask_ |= def.maskBit;
    addGossip("Tavern renovated: %s (-%u Trophy)!", def.title, static_cast<unsigned>(def.trophyCost));
    return true;
}

uint8_t TavernHub::renoBonusAp() const {
    return hasRenovation(TavernRenoKind::kGildedTap) ? 1U : 0U;
}

uint8_t TavernHub::renoBonusHp() const {
    return hasRenovation(TavernRenoKind::kReinforcedOak) ? 4U : 0U;
}

uint8_t TavernHub::renoBonusTorch() const {
    return hasRenovation(TavernRenoKind::kMemorialLanterns) ? 1U : 0U;
}

uint8_t TavernHub::renoBonusBossTrophies() const {
    return hasRenovation(TavernRenoKind::kMemorialLanterns) ? 1U : 0U;
}

void TavernHub::formatRenovationsBody(char* buf, size_t bufSize, uint16_t trophies) const {
    if (buf == nullptr || bufSize == 0U) return;
    std::snprintf(buf, bufSize,
                  "Trophies Available: %u\n"
                  "1) %s [%uT]: %s (%s)\n"
                  "2) %s [%uT]: %s (%s)\n"
                  "3) %s [%uT]: %s (%s)",
                  static_cast<unsigned>(trophies),
                  kRenovations[0].title, static_cast<unsigned>(kRenovations[0].trophyCost),
                  kRenovations[0].desc, (renoMask_ & kRenovations[0].maskBit) ? "BUILT" : "OPEN",
                  kRenovations[1].title, static_cast<unsigned>(kRenovations[1].trophyCost),
                  kRenovations[1].desc, (renoMask_ & kRenovations[1].maskBit) ? "BUILT" : "OPEN",
                  kRenovations[2].title, static_cast<unsigned>(kRenovations[2].trophyCost),
                  kRenovations[2].desc, (renoMask_ & kRenovations[2].maskBit) ? "BUILT" : "OPEN");
}

const CampaignStats& TavernHub::stats() const { return stats_; }
void TavernHub::setStats(const CampaignStats& st) { stats_ = st; }

void TavernHub::recordRunStarted() {
    if (stats_.totalRuns < 65535U) ++stats_.totalRuns;
}

void TavernHub::recordKill(uint8_t count) {
    const uint32_t next = static_cast<uint32_t>(stats_.totalKills) + count;
    stats_.totalKills = (next > 65535UL) ? 65535U : static_cast<uint16_t>(next);
}

void TavernHub::recordBossKill(uint8_t count) {
    const uint32_t next = static_cast<uint32_t>(stats_.totalBosses) + count;
    stats_.totalBosses = (next > 65535UL) ? 65535U : static_cast<uint16_t>(next);
}

void TavernHub::recordGoldEarned(uint32_t gold) {
    stats_.totalGoldEarned += gold;
}

void TavernHub::recordDreamReset() {
    if (stats_.dreamResets < 65535U) ++stats_.dreamResets;
}

void TavernHub::formatCampaignStats(char* buf, size_t bufSize, uint16_t trophies) const {
    if (buf == nullptr || bufSize == 0U) return;
    std::snprintf(buf, bufSize,
                  "Runs: %u | Kills: %u | Bosses: %u\n"
                  "Gold Earned: %luG | Trophies: %u | Wake-Ups: %u",
                  static_cast<unsigned>(stats_.totalRuns),
                  static_cast<unsigned>(stats_.totalKills),
                  static_cast<unsigned>(stats_.totalBosses),
                  static_cast<unsigned long>(stats_.totalGoldEarned),
                  static_cast<unsigned>(trophies),
                  static_cast<unsigned>(stats_.dreamResets));
}

uint16_t TavernHub::barTabDebt() const { return barTabDebt_; }
void     TavernHub::setBarTabDebt(uint16_t debt) { barTabDebt_ = debt; }

bool TavernHub::borrowBarTab(uint16_t amount) {
    if (amount == 0U || static_cast<uint32_t>(barTabDebt_) + amount > kMaxBarTabCredit) return false;
    barTabDebt_ = static_cast<uint16_t>(barTabDebt_ + amount);
    addGossip("Put %uG on the Bar Tab (Debt: %uG).", static_cast<unsigned>(amount), static_cast<unsigned>(barTabDebt_));
    return true;
}

uint16_t TavernHub::payBarTab(uint16_t amount) {
    const uint16_t paid = (amount >= barTabDebt_) ? barTabDebt_ : amount;
    barTabDebt_ = static_cast<uint16_t>(barTabDebt_ - paid);
    if (paid > 0U) addGossip("Paid %uG toward Bar Tab (%uG left).", static_cast<unsigned>(paid), static_cast<unsigned>(barTabDebt_));
    return paid;
}

void TavernHub::accrueBarTabInterest() {
    if (barTabDebt_ == 0U) return;
    const uint16_t interest = static_cast<uint16_t>((barTabDebt_ + 9U) / 10U);
    barTabDebt_ = static_cast<uint16_t>(barTabDebt_ + interest);
    addGossip("Bar Tab interest accrued! Debt now %uG.", static_cast<unsigned>(barTabDebt_));
}

bool TavernHub::isBouncerDue() const { return barTabDebt_ > kMaxBarTabCredit; }

DrinkFlight TavernHub::activeFlight() const { return activeFlight_; }
void        TavernHub::setActiveFlight(DrinkFlight flight) { activeFlight_ = flight; }

uint32_t TavernHub::flightPrice(DrinkFlight flight, bool happyHour) {
    uint32_t base = (flight == DrinkFlight::kEspressoStout) ? 24U : 18U;
    return happyHour ? (base / 2U) : base;
}

const char* TavernHub::flightName(DrinkFlight flight) {
    switch (flight) {
        case DrinkFlight::kHairOfTheDog:  return "Hair of the Dog (+4HP/+3BLK)";
        case DrinkFlight::kWellWhiskey:   return "Well Whiskey (+2DMG/-1d20)";
        case DrinkFlight::kEspressoStout: return "Espresso Stout (+1AP/+2TRC)";
        default:                          return "None";
    }
}

BarBetKind TavernHub::activeBarBet() const { return activeBarBet_; }
void       TavernHub::setActiveBarBet(BarBetKind bet) { activeBarBet_ = bet; }

const char* TavernHub::barBetName(BarBetKind bet) {
    switch (bet) {
        case BarBetKind::kBlindDrunk:  return "Blind Drunk (Torch 1 -> 2xG)";
        case BarBetKind::kGlassCannon: return "Glass Cannon (50%HP/+3DMG)";
        default:                       return "None";
    }
}

uint32_t TavernHub::wheelSpinDay() const { return wheelSpinDay_; }
void     TavernHub::setWheelSpinDay(uint32_t dayStamp) { wheelSpinDay_ = dayStamp; }
bool     TavernHub::canSpinWheelToday(uint32_t dayStamp) const { return wheelSpinDay_ != dayStamp; }

WheelOutcome TavernHub::spinWheelOfBadDecisions(uint32_t seed) {
    uint32_t rng = (seed != 0U) ? seed : 0xBADDEC15UL;
    return kWheelOutcomes[nextRng(rng) % (sizeof(kWheelOutcomes) / sizeof(kWheelOutcomes[0]))];
}

HighLowResult TavernHub::playHighLowD20(bool guessHigh, uint32_t seed) {
    uint32_t rng = (seed != 0U) ? seed : 0xD20B37UL;
    HighLowResult r{};
    r.houseRoll  = static_cast<uint8_t>(1U + (nextRng(rng) % 20U));
    r.playerRoll = static_cast<uint8_t>(1U + (nextRng(rng) % 20U));
    r.won        = guessHigh ? (r.playerRoll > r.houseRoll) : (r.playerRoll < r.houseRoll);
    r.goldDelta  = r.won ? static_cast<int16_t>(kHighLowWagerG) : -static_cast<int16_t>(kHighLowWagerG);
    r.text       = r.won ? "YOU WIN! Barkeep slides +15G across the oak."
                         : "HOUSE WINS! Barkeep pockets your 15G.";
    return r;
}

void TavernHub::addGossip(const char* fmt, ...) {
    if (fmt == nullptr) return;
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(gossip_[gossipHead_], kGossipLineLen, fmt, args);
    va_end(args);
    gossipHead_ = static_cast<uint8_t>((gossipHead_ + 1U) % kGossipMaxEntries);
    if (gossipCount_ < kGossipMaxEntries) ++gossipCount_;
}

uint8_t TavernHub::gossipCount() const { return gossipCount_; }

void TavernHub::formatGossipBody(char* buf, size_t bufSize) const {
    if (buf == nullptr || bufSize == 0U) return;
    buf[0] = '\0';
    size_t pos = 0U;
    for (uint8_t i = 0U; i < gossipCount_; ++i) {
        const uint8_t idx = static_cast<uint8_t>((gossipHead_ + kGossipMaxEntries - 1U - i) % kGossipMaxEntries);
        const int written = std::snprintf(buf + pos, bufSize - pos, "%s- %s", (i == 0U) ? "" : "\n", gossip_[idx]);
        if (written <= 0 || static_cast<size_t>(written) >= (bufSize - pos)) break;
        pos += static_cast<size_t>(written);
    }
}

}  // namespace sunkpint