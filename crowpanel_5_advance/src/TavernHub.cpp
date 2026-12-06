#include "TavernHub.h"

#include <cstdarg>
#include <cstdio>

namespace sunkpint {

namespace {

constexpr BountyDef kBounties[kBountyOptionCount] = {
    {"PEST CONTROL", "Slay 3 cellar monsters.",   BountyKind::kSlayFoes,   3, 35},
    {"DEEP DELVER",  "Breach 3 cellar rooms.",    BountyKind::kBreachRoom, 3, 40},
    {"LOOT GOBLIN",  "Pry open 2 brass chests.",  BountyKind::kOpenChests, 2, 30}
};

constexpr ShopItemDef kShopItems[kShopItemCount] = {
    {"STEW (HEAL)",  "Restore full HP at the bar.",         15},
    {"TORCH (8/8)",  "Refill torch fuel to maximum.",       12},
    {"WHETSTONE",    "+1 permanent delve DMG (max +3).",    25}
};

}  // namespace

TavernHub::TavernHub() {
    reset();
}

void TavernHub::reset() {
    activeBounty_  = -1;
    bountyProg_    = 0;
    forgeBonusDmg_ = 0;
    gossipCount_   = 0;
    gossipHead_    = 0;
    addGossip("Barkeep: 'Cellar rats stole my good tap handle again.'");
    addGossip("Rumor: 'Golden Ale Stops let you haul loot back safely.'");
}

void TavernHub::restoreState(int8_t activeBounty, uint8_t bountyProgress, uint8_t forgeBonusDmg) {
    activeBounty_  = (activeBounty >= 0 && activeBounty < static_cast<int8_t>(kBountyOptionCount))
                         ? activeBounty
                         : -1;
    bountyProg_    = (activeBounty_ >= 0) ? bountyProgress : 0U;
    forgeBonusDmg_ = (forgeBonusDmg > 3U) ? 3U : forgeBonusDmg;
}

const BountyDef& TavernHub::bountyDef(uint8_t idx) {
    return kBounties[(idx < kBountyOptionCount) ? idx : 0U];
}

bool TavernHub::hasActiveBounty() const {
    return activeBounty_ >= 0 && activeBounty_ < static_cast<int8_t>(kBountyOptionCount);
}

int8_t TavernHub::activeBountyIdx() const {
    return activeBounty_;
}

uint8_t TavernHub::bountyProgress() const {
    return bountyProg_;
}

bool TavernHub::isBountyComplete() const {
    if (!hasActiveBounty()) return false;
    return bountyProg_ >= kBounties[activeBounty_].target;
}

bool TavernHub::acceptBounty(uint8_t idx) {
    if (idx >= kBountyOptionCount) return false;
    activeBounty_ = static_cast<int8_t>(idx);
    bountyProg_   = 0U;
    addGossip("Accepted bounty: %s (+%uG).",
              kBounties[idx].title, static_cast<unsigned>(kBounties[idx].rewardGold));
    return true;
}

bool TavernHub::recordBountyProgress(BountyKind kind, uint8_t amount) {
    if (!hasActiveBounty() || amount == 0U) return false;
    const BountyDef& def = kBounties[activeBounty_];
    if (def.kind != kind || bountyProg_ >= def.target) return false;

    const uint16_t next = static_cast<uint16_t>(bountyProg_) + amount;
    bountyProg_         = (next >= def.target) ? def.target : static_cast<uint8_t>(next);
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
        std::snprintf(buf, bufSize,
                      "ACTIVE: %s (%u/%u)  |  REWARD: +%uG\n%s\n%s",
                      def.title,
                      static_cast<unsigned>(bountyProg_),
                      static_cast<unsigned>(def.target),
                      static_cast<unsigned>(def.rewardGold),
                      def.desc,
                      isBountyComplete()
                          ? "Contract complete! Tap button 1 to claim gold."
                          : "Pick another contract below to replace it.");
    } else {
        std::snprintf(buf, bufSize,
                      "Select a cellar contract to earn bonus gold:\n"
                      "1) %s: %s (+%uG)\n"
                      "2) %s: %s (+%uG)\n"
                      "3) %s: %s (+%uG)",
                      kBounties[0].title, kBounties[0].desc, static_cast<unsigned>(kBounties[0].rewardGold),
                      kBounties[1].title, kBounties[1].desc, static_cast<unsigned>(kBounties[1].rewardGold),
                      kBounties[2].title, kBounties[2].desc, static_cast<unsigned>(kBounties[2].rewardGold));
    }
}

const ShopItemDef& TavernHub::shopItemDef(uint8_t idx) {
    return kShopItems[(idx < kShopItemCount) ? idx : 0U];
}

uint32_t TavernHub::shopItemPrice(uint8_t idx, uint8_t surchargePct) {
    const uint32_t base = shopItemDef(idx).baseCost;
    return base + (base * surchargePct + 50U) / 100U;
}

uint8_t TavernHub::forgeBonusDmg() const {
    return forgeBonusDmg_;
}

void TavernHub::addForgeBonusDmg(uint8_t amount) {
    const uint16_t next = static_cast<uint16_t>(forgeBonusDmg_) + amount;
    forgeBonusDmg_      = (next > 3U) ? 3U : static_cast<uint8_t>(next);
}

void TavernHub::formatShopBody(char* buf, size_t bufSize, uint8_t surchargePct) const {
    if (buf == nullptr || bufSize == 0U) return;
    std::snprintf(buf, bufSize,
                  "Forge Bonus: +%u/3 DMG  |  Surcharge: +%u%%\n"
                  "1) %s (%luG): %s\n"
                  "2) %s (%luG): %s\n"
                  "3) %s (%luG): %s",
                  static_cast<unsigned>(forgeBonusDmg_),
                  static_cast<unsigned>(surchargePct),
                  kShopItems[0].label, static_cast<unsigned long>(shopItemPrice(0, surchargePct)), kShopItems[0].desc,
                  kShopItems[1].label, static_cast<unsigned long>(shopItemPrice(1, surchargePct)), kShopItems[1].desc,
                  kShopItems[2].label, static_cast<unsigned long>(shopItemPrice(2, surchargePct)), kShopItems[2].desc);
}

void TavernHub::addGossip(const char* fmt, ...) {
    if (fmt == nullptr) return;
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(gossip_[gossipHead_], kGossipLineLen, fmt, args);
    va_end(args);

    gossipHead_ = static_cast<uint8_t>((gossipHead_ + 1U) % kGossipMaxEntries);
    if (gossipCount_ < kGossipMaxEntries) {
        ++gossipCount_;
    }
}

uint8_t TavernHub::gossipCount() const {
    return gossipCount_;
}

void TavernHub::formatGossipBody(char* buf, size_t bufSize) const {
    if (buf == nullptr || bufSize == 0U) return;
    buf[0] = '\0';
    size_t pos = 0;

    for (uint8_t i = 0; i < gossipCount_; ++i) {
        const uint8_t idx = static_cast<uint8_t>(
            (gossipHead_ + kGossipMaxEntries - 1U - i) % kGossipMaxEntries
        );
        const int written = std::snprintf(buf + pos, bufSize - pos, "%s- %s",
                                          (i == 0U) ? "" : "\n", gossip_[idx]);
        if (written <= 0 || static_cast<size_t>(written) >= (bufSize - pos)) break;
        pos += static_cast<size_t>(written);
    }
}

}  // namespace sunkpint