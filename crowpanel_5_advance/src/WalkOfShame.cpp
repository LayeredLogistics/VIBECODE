#include "WalkOfShame.h"

#include "GameData.h"
#include "GearVault.h"

#include <cstdio>
#include <cstring>

namespace sunkpint {

namespace {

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

}  // namespace

const WalkOfShameState& WalkOfShame::state() const {
    return state_;
}

void WalkOfShame::reset() {
    state_ = WalkOfShameState{};
}

void WalkOfShame::restoreState(const WalkOfShameState& state) {
    state_ = state;
}

KnockoutReport WalkOfShame::applyKnockout(uint16_t heroMaxHp,
                                          GearVault& vault,
                                          const GameData& data,
                                          uint32_t seed) {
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

    return rep;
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
        reset();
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
        std::snprintf(buf, bufSize, "Strikes: 0");
    } else if (state_.soulDebt > 0U) {
        std::snprintf(buf, bufSize, "S%u | Debt %uG",
                      static_cast<unsigned>(state_.strikes),
                      static_cast<unsigned>(state_.soulDebt));
    } else if (state_.dunceCap) {
        std::snprintf(buf, bufSize, "S%u | Dunce -%uAP",
                      static_cast<unsigned>(state_.strikes),
                      static_cast<unsigned>(state_.apPenalty));
    } else {
        std::snprintf(buf, bufSize, "Strikes: %u", static_cast<unsigned>(state_.strikes));
    }
}

const char* WalkOfShame::dockBadge() const {
    if (state_.strikes == 0U) return "CLEAN";
    if (state_.soulDebt > 0U) return "DEBT";
    if (state_.dunceCap)      return "DUNCE";
    return "SHAME";
}

void WalkOfShame::formatInspectorSummary(char* buf, size_t bufSize) const {
    if (buf == nullptr || bufSize == 0U) return;
    if (state_.strikes == 0U) {
        std::snprintf(buf, bufSize, "No active Hangover, Dunce Cap, or Soul-Debt penalties.");
        return;
    }
    std::snprintf(buf, bufSize,
                  "Strikes: %u | AP -%u | Shop +%u%%\n"
                  "Dunce Cap: %s | Soul-Debt: %uG\n"
                  "Tap again for Bail (%luG) or clear a Bounty.",
                  static_cast<unsigned>(state_.strikes),
                  static_cast<unsigned>(state_.apPenalty),
                  static_cast<unsigned>(state_.shopSurchargePct),
                  state_.dunceCap ? "ON" : "OFF",
                  static_cast<unsigned>(state_.soulDebt),
                  static_cast<unsigned long>(penanceCost()));
}

}  // namespace sunkpint