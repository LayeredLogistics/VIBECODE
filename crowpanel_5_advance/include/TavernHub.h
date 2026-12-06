#pragma once

#include <cstddef>
#include <cstdint>

namespace sunkpint {

constexpr uint8_t kBountyOptionCount = 3;
constexpr uint8_t kShopItemCount     = 3;
constexpr uint8_t kGossipMaxEntries  = 6;
constexpr size_t  kGossipLineLen     = 64;

enum class BountyKind : uint8_t {
    kSlayFoes   = 0,
    kBreachRoom = 1,
    kOpenChests = 2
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

class TavernHub {
public:
    TavernHub();

    void reset();
    void restoreState(int8_t activeBounty, uint8_t bountyProgress, uint8_t forgeBonusDmg);

    // --- Bounty Board ---
    static const BountyDef& bountyDef(uint8_t idx);
    bool     hasActiveBounty() const;
    int8_t   activeBountyIdx() const;
    uint8_t  bountyProgress() const;
    bool     isBountyComplete() const;
    bool     acceptBounty(uint8_t idx);
    bool     recordBountyProgress(BountyKind kind, uint8_t amount = 1);
    uint16_t claimBountyReward();

    void formatBountyDockSub(char* buf, size_t bufSize) const;
    const char* bountyDockBadge() const;
    void formatBountyBody(char* buf, size_t bufSize) const;

    // --- Forge & Brew ---
    static const ShopItemDef& shopItemDef(uint8_t idx);
    static uint32_t shopItemPrice(uint8_t idx, uint8_t surchargePct);
    uint8_t forgeBonusDmg() const;
    void    addForgeBonusDmg(uint8_t amount);
    void    formatShopBody(char* buf, size_t bufSize, uint8_t surchargePct) const;

    // --- Tavern Gossip ---
    void    addGossip(const char* fmt, ...);
    uint8_t gossipCount() const;
    void    formatGossipBody(char* buf, size_t bufSize) const;

private:
    int8_t  activeBounty_  = -1;
    uint8_t bountyProg_    = 0;
    uint8_t forgeBonusDmg_ = 0;

    char    gossip_[kGossipMaxEntries][kGossipLineLen]{};
    uint8_t gossipCount_ = 0;
    uint8_t gossipHead_  = 0;
};

}  // namespace sunkpint