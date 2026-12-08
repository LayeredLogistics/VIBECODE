#include "WalkOfShame.h"

#include "GameData.h"
#include "GearVault.h"

#include <cstdio>
#include <cstring>

namespace sunkpint {

namespace {

constexpr const char* kEpitaphTemplates[] = {
    "%s met %s on Floor %u with an empty mug and full hubris.",
    "Here lies %s (Floor %u): swore the cellar floor was dry.",
    "%s fell on Floor %u while arguing with a Mimic.",
    "Pour one out for %s: %u strikes and zero impulse control.",
    "%s (Floor %u) — out-tanked by tap water and bad choices."
};

const CardDef* pickRandomCurseCard(const GameData& data, uint32_t seed) {
    const uint8_t total = data.cardCount();
    const CardDef* curses[16] = {nullptr};
    uint8_t count = 0;

    for (uint8_t i = 0; i < total && count < 16U; ++i) {
        const CardDef* c = data.cardAt(i);
        if (c != nullptr && c->kind == CardKind::kCurse) {
            curses[count++] = c;
        }
    }
    if (count == 0U) return nullptr;
    return curses[seed % count];
}

uint32_t mixSeed(uint32_t seed, uint32_t salt) {
    uint32_t x = seed ^ (salt * 0x9E3779B9UL + 0x7F4A7C15UL);
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return x;
}

}  // namespace

const WalkOfShameState& WalkOfShame::state() const {
    return state_;
}

void WalkOfShame::reset() {
    state_         = WalkOfShameState{};
    deadClassMask_ = 0U;
    cemeteryCount_ = 0U;
    std::memset(cemetery_, 0, sizeof(cemetery_));
}

void WalkOfShame::resetRunStrikesOnly() {
    state_ = WalkOfShameState{};
}

void WalkOfShame::restoreState(const WalkOfShameState& state) {
    state_ = state;
}

uint16_t WalkOfShame::deadClassMask() const {
    return deadClassMask_;
}

void WalkOfShame::setDeadClassMask(uint16_t mask) {
    deadClassMask_ = mask;
}

bool WalkOfShame::isClassDead(uint8_t classIdx) const {
    if (classIdx >= 16U) return false;
    return (deadClassMask_ & static_cast<uint16_t>(1U << classIdx)) != 0U;
}

uint8_t WalkOfShame::deadClassCount() const {
    uint8_t count = 0U;
    for (uint8_t bit = 0U; bit < 16U; ++bit) {
        if ((deadClassMask_ & static_cast<uint16_t>(1U << bit)) != 0U) {
            ++count;
        }
    }
    return count;
}

bool WalkOfShame::areAllClassesDead(uint8_t totalClasses) const {
    if (totalClasses == 0U) return false;
    const uint8_t cap = (totalClasses > 16U) ? 16U : totalClasses;
    const uint16_t fullMask = (cap == 16U)
                                  ? 0xFFFFU
                                  : static_cast<uint16_t>((1U << cap) - 1U);
    return (deadClassMask_ & fullMask) == fullMask;
}

void WalkOfShame::recordTombstone(uint8_t classIdx,
                                  const char* className,
                                  uint8_t floorNum,
                                  uint8_t strikes,
                                  bool greedKo,
                                  uint32_t seed,
                                  char* outEpitaph,
                                  size_t epitaphLen) {
    const char* safeName = (className != nullptr && className[0] != '\0') ? className : "Hero";
    char epBuf[kEpitaphTextLen];

    if (greedKo) {
        std::snprintf(epBuf, sizeof(epBuf),
                      "%s (Floor %u) got greedy and left with nothing.",
                      safeName, static_cast<unsigned>(floorNum));
    } else {
        const uint32_t r = mixSeed(seed, static_cast<uint32_t>(classIdx) + 11U);
        const size_t nTpl = sizeof(kEpitaphTemplates) / sizeof(kEpitaphTemplates[0]);
        const size_t pick = static_cast<size_t>(r % nTpl);
        if (pick == 0U) {
            std::snprintf(epBuf, sizeof(epBuf), kEpitaphTemplates[0],
                          safeName, "the Sunken Pint", static_cast<unsigned>(floorNum));
        } else if (pick == 3U) {
            std::snprintf(epBuf, sizeof(epBuf), kEpitaphTemplates[3],
                          safeName, static_cast<unsigned>(strikes));
        } else {
            std::snprintf(epBuf, sizeof(epBuf), kEpitaphTemplates[pick],
                          safeName, static_cast<unsigned>(floorNum));
        }
    }

    if (outEpitaph != nullptr && epitaphLen > 0U) {
        std::snprintf(outEpitaph, epitaphLen, "%s", epBuf);
    }

    TombstoneEntry entry{};
    entry.used          = true;
    entry.classIdx      = classIdx;
    entry.floorReached  = floorNum;
    entry.strikesAtFall = strikes;
    entry.greedKo       = greedKo;
    std::snprintf(entry.className, sizeof(entry.className), "%s", safeName);
    std::snprintf(entry.epitaph, sizeof(entry.epitaph), "%s", epBuf);

    const uint8_t shiftLimit = (cemeteryCount_ < kCemeteryMaxEntries)
                                   ? cemeteryCount_
                                   : static_cast<uint8_t>(kCemeteryMaxEntries - 1U);
    for (uint8_t i = shiftLimit; i > 0U; --i) {
        cemetery_[i] = cemetery_[i - 1U];
    }
    cemetery_[0] = entry;
    if (cemeteryCount_ < kCemeteryMaxEntries) {
        ++cemeteryCount_;
    }
}

KnockoutReport WalkOfShame::applyKnockout(uint16_t heroMaxHp,
                                          GearVault& vault,
                                          const GameData& data,
                                          uint32_t seed,
                                          uint8_t classIdx,
                                          const char* className,
                                          uint8_t floorNum,
                                          bool greedKo,
                                          uint8_t totalClasses) {
    if (state_.strikes < 255U) {
        ++state_.strikes;
    }

    KnockoutReport rep{};
    rep.strikeNum = state_.strikes;
    rep.wakeHp    = (heroMaxHp >= 2U) ? static_cast<uint16_t>(heroMaxHp / 2U) : 1U;

    const CardDef* curse = pickRandomCurseCard(data, seed);
    if (curse != nullptr) {
        state_.hasCurseCard = true;
        std::snprintf(state_.curseCardId, sizeof(state_.curseCardId), "%.23s", curse->id);
        std::snprintf(rep.curseCardName, sizeof(rep.curseCardName), "%.31s", curse->name);
    } else {
        std::snprintf(rep.curseCardName, sizeof(rep.curseCardName), "Hangover Curse");
    }

    if (state_.strikes == 1U) {
        rep.goldLost = vault.deductCarriedPercent(15U);
        std::snprintf(rep.headline, sizeof(rep.headline), "STRIKE 1: ROUGH NIGHT");
        std::snprintf(rep.summary, sizeof(rep.summary),
                      "Woke at %u HP (-%luG carried; vault safe).\n"
                      "Cursed Card added: %s.",
                      static_cast<unsigned>(rep.wakeHp),
                      static_cast<unsigned long>(rep.goldLost),
                      rep.curseCardName);
    } else if (state_.strikes == 2U) {
        state_.blackEye         = true;
        state_.shopSurchargePct = 25U;
        rep.goldLost            = vault.deductCarriedPercent(20U);
        rep.itemsConfiscated    = vault.confiscateHighestRarity(
            1U, rep.confiscatedNames, sizeof(rep.confiscatedNames)
        );
        if (rep.itemsConfiscated == 0U) {
            rep.goldLost += vault.deductCarriedFlat(10U);
        }

        std::snprintf(rep.headline, sizeof(rep.headline), "STRIKE 2: BLACK EYE");
        if (rep.itemsConfiscated > 0U) {
            std::snprintf(rep.summary, sizeof(rep.summary),
                          "Woke at %u HP (-%luG). Confiscated: %s!\n"
                          "Shop +25%% | Curse: %s.",
                          static_cast<unsigned>(rep.wakeHp),
                          static_cast<unsigned long>(rep.goldLost),
                          rep.confiscatedNames, rep.curseCardName);
        } else {
            std::snprintf(rep.summary, sizeof(rep.summary),
                          "Woke at %u HP (-%luG). Empty bag = extra fine!\n"
                          "Shop +25%% | Curse: %s.",
                          static_cast<unsigned>(rep.wakeHp),
                          static_cast<unsigned long>(rep.goldLost),
                          rep.curseCardName);
        }
    } else if (state_.strikes == 3U) {
        state_.blackEye         = true;
        state_.shopSurchargePct = 35U;
        state_.dunceCap         = true;
        state_.apPenalty        = 1U;
        rep.dunceCapApplied     = true;
        rep.goldLost            = vault.deductCarriedPercent(25U);
        rep.itemsConfiscated    = vault.confiscateHighestRarity(
            1U, rep.confiscatedNames, sizeof(rep.confiscatedNames)
        );

        std::snprintf(rep.headline, sizeof(rep.headline), "STRIKE 3: DUNCE CAP");
        std::snprintf(rep.summary, sizeof(rep.summary),
                      "Woke at %u HP (-%luG). Glowing Dunce Cap (-1 AP)!\n"
                      "Shop +35%% | %s%s",
                      static_cast<unsigned>(rep.wakeHp),
                      static_cast<unsigned long>(rep.goldLost),
                      rep.itemsConfiscated > 0U ? "Lost: " : "Backpack spared.",
                      rep.itemsConfiscated > 0U ? rep.confiscatedNames : "");
    } else {
        state_.blackEye         = true;
        state_.shopSurchargePct = 50U;
        state_.dunceCap         = true;
        state_.apPenalty        = (state_.strikes >= 5U) ? 2U : 1U;
        rep.dunceCapApplied     = true;
        rep.goldLost            = vault.deductCarriedPercent(35U);
        rep.itemsConfiscated    = vault.confiscateHighestRarity(
            2U, rep.confiscatedNames, sizeof(rep.confiscatedNames)
        );
        rep.soulDebtAdded = static_cast<uint16_t>(50U + (state_.strikes - 4U) * 25U);
        state_.soulDebt   = static_cast<uint16_t>(state_.soulDebt + rep.soulDebtAdded);

        std::snprintf(rep.headline, sizeof(rep.headline), "STRIKE %u: REPEAT OFFENDER",
                      static_cast<unsigned>(state_.strikes));
        std::snprintf(rep.summary, sizeof(rep.summary),
                      "Woke %u HP (-%luG). +%uG Soul-Debt (Total %uG)!\n"
                      "Shop +50%% | AP -%u | Lost %u bag item(s).",
                      static_cast<unsigned>(rep.wakeHp),
                      static_cast<unsigned long>(rep.goldLost),
                      static_cast<unsigned>(rep.soulDebtAdded),
                      static_cast<unsigned>(state_.soulDebt),
                      static_cast<unsigned>(state_.apPenalty),
                      static_cast<unsigned>(rep.itemsConfiscated));
    }

    if (greedKo || state_.strikes >= kMaxStrikeOutCount) {
        if (classIdx < 16U) {
            deadClassMask_ |= static_cast<uint16_t>(1U << classIdx);
        }
        rep.classStruckOut = true;
        recordTombstone(classIdx, className, floorNum, state_.strikes, greedKo,
                        seed, rep.epitaph, sizeof(rep.epitaph));
        rep.allClassesFallen = areAllClassesDead(totalClasses);

        std::snprintf(rep.headline, sizeof(rep.headline),
                      greedKo ? "GREED KO: STRUCK OUT" : "STRIKE 4: STRUCK OUT");
        std::snprintf(rep.summary, sizeof(rep.summary),
                      "%s is buried in The Sunken Cemetery!\n"
                      "\"%s\"\n%s",
                      (className != nullptr && className[0] != '\0') ? className : "Hero",
                      rep.epitaph,
                      rep.allClassesFallen ? "All classes fallen — WAKE UP to reset!"
                                           : "Vault & heirlooms safe; pick another class.");
    }

    return rep;
}

uint8_t WalkOfShame::cemeteryCount() const {
    return cemeteryCount_;
}

const TombstoneEntry* WalkOfShame::cemeteryAt(uint8_t index) const {
    if (index >= cemeteryCount_ || index >= kCemeteryMaxEntries) return nullptr;
    return &cemetery_[index];
}

void WalkOfShame::restoreCemetery(const TombstoneEntry* entries, uint8_t count) {
    clearCemetery();
    if (entries == nullptr || count == 0U) return;
    const uint8_t n = (count > kCemeteryMaxEntries) ? kCemeteryMaxEntries : count;
    for (uint8_t i = 0U; i < n; ++i) {
        if (entries[i].used) {
            cemetery_[cemeteryCount_++] = entries[i];
        }
    }
}

void WalkOfShame::clearCemetery() {
    cemeteryCount_ = 0U;
    std::memset(cemetery_, 0, sizeof(cemetery_));
}

void WalkOfShame::formatCemeterySummary(char* buf, size_t bufSize) const {
    if (buf == nullptr || bufSize == 0U) return;
    if (cemeteryCount_ == 0U) {
        std::snprintf(buf, bufSize, "No headstones yet. Nobody has struck out... yet.");
        return;
    }
    buf[0] = '\0';
    size_t pos = 0U;
    for (uint8_t i = 0U; i < cemeteryCount_ && i < 3U; ++i) {
        const TombstoneEntry& e = cemetery_[i];
        const int w = std::snprintf(buf + pos, bufSize - pos, "%s[%s F%u] \"%s\"",
                                    (i == 0U) ? "" : "\n",
                                    e.className,
                                    static_cast<unsigned>(e.floorReached),
                                    e.epitaph);
        if (w <= 0 || static_cast<size_t>(w) >= (bufSize - pos)) break;
        pos += static_cast<size_t>(w);
    }
}

const CardDef* WalkOfShame::activeCurseCard(const GameData& data) const {
    if (!state_.hasCurseCard || state_.curseCardId[0] == '\0') return nullptr;
    return data.findCardById(state_.curseCardId);
}

bool WalkOfShame::pardonOnFloorClear() {
    if (!state_.dunceCap && state_.apPenalty == 0U) return false;
    state_.dunceCap  = false;
    state_.apPenalty = 0U;
    return true;
}

bool WalkOfShame::reduceShameByBounty() {
    if (state_.strikes == 0U) return false;
    if (state_.soulDebt > 0U) {
        state_.soulDebt = (state_.soulDebt > 25U) ? static_cast<uint16_t>(state_.soulDebt - 25U) : 0U;
    }
    --state_.strikes;
    if (state_.strikes == 0U) {
        resetRunStrikesOnly();
    } else if (state_.strikes == 1U) {
        state_.blackEye         = false;
        state_.dunceCap         = false;
        state_.apPenalty        = 0U;
        state_.shopSurchargePct = 0U;
    } else if (state_.strikes == 2U) {
        state_.dunceCap         = false;
        state_.apPenalty        = 0U;
        state_.shopSurchargePct = 25U;
    } else if (state_.strikes == 3U) {
        state_.apPenalty        = 1U;
        state_.shopSurchargePct = 35U;
    }
    return true;
}

uint32_t WalkOfShame::penanceCost() const {
    if (state_.strikes == 0U) return 0U;
    return static_cast<uint32_t>(state_.strikes) * 25U + state_.soulDebt;
}

uint8_t WalkOfShame::effectiveMaxAp(uint8_t baseAp) const {
    if (baseAp <= state_.apPenalty) return 3U;
    const uint8_t reduced = static_cast<uint8_t>(baseAp - state_.apPenalty);
    return (reduced < 3U) ? 3U : reduced;
}

void WalkOfShame::formatDockSubtitle(char* buf, size_t bufSize) const {
    if (buf == nullptr || bufSize == 0U) return;
    if (state_.strikes == 0U) {
        std::snprintf(buf, bufSize, "Strikes: 0/%u", static_cast<unsigned>(kMaxStrikeOutCount));
    } else if (state_.soulDebt > 0U) {
        std::snprintf(buf, bufSize, "S%u/%u | Debt %uG",
                      static_cast<unsigned>(state_.strikes),
                      static_cast<unsigned>(kMaxStrikeOutCount),
                      static_cast<unsigned>(state_.soulDebt));
    } else if (state_.dunceCap) {
        std::snprintf(buf, bufSize, "S%u/%u | Dunce -%uAP",
                      static_cast<unsigned>(state_.strikes),
                      static_cast<unsigned>(kMaxStrikeOutCount),
                      static_cast<unsigned>(state_.apPenalty));
    } else {
        std::snprintf(buf, bufSize, "Strikes: %u/%u",
                      static_cast<unsigned>(state_.strikes),
                      static_cast<unsigned>(kMaxStrikeOutCount));
    }
}

const char* WalkOfShame::dockBadge() const {
    if (deadClassCount() > 0U) return "RIP";
    if (state_.strikes == 0U)  return "CLEAN";
    if (state_.soulDebt > 0U)  return "DEBT";
    if (state_.dunceCap)       return "DUNCE";
    return "SHAME";
}

void WalkOfShame::formatInspectorSummary(char* buf, size_t bufSize) const {
    if (buf == nullptr || bufSize == 0U) return;
    if (state_.strikes == 0U && deadClassCount() == 0U) {
        std::snprintf(buf, bufSize, "No active Hangover, Dunce Cap, or Soul-Debt penalties.");
        return;
    }
    std::snprintf(buf, bufSize,
                  "Strikes: %u/%u | Fallen: %u | AP -%u\n"
                  "Shop +%u%% | Soul-Debt: %uG\n"
                  "Tap again for Bail (%luG) or clear a Bounty.",
                  static_cast<unsigned>(state_.strikes),
                  static_cast<unsigned>(kMaxStrikeOutCount),
                  static_cast<unsigned>(deadClassCount()),
                  static_cast<unsigned>(state_.apPenalty),
                  static_cast<unsigned>(state_.shopSurchargePct),
                  static_cast<unsigned>(state_.soulDebt),
                  static_cast<unsigned long>(penanceCost()));
}

}  // namespace sunkpint