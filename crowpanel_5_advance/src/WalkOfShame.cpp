#include "WalkOfShame.h"

#include "GameData.h"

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
    if (count == 0U) {
        return nullptr;
    }
    return curses[seed % count];
}

}  // namespace

const WalkOfShameState& WalkOfShame::state() const {
    return state_;
}

void WalkOfShame::reset() {
    state_ = WalkOfShameState{};
}

KnockoutReport WalkOfShame::applyKnockout(uint16_t heroMaxHp,
                                          uint32_t& unbankedGold,
                                          const GameData& data,
                                          uint32_t seed) {
    if (state_.strikes < 255U) {
        ++state_.strikes;
    }

    KnockoutReport rep{};
    rep.strikeNum = state_.strikes;
    rep.wakeHp    = (heroMaxHp >= 2U) ? static_cast<uint16_t>(heroMaxHp / 2U) : 1U;

    // Strike 1+ baseline: -15% unbanked gold + 1 Cursed Trait Card in hand
    const uint32_t loss = (unbankedGold * 15U) / 100U;
    rep.goldLost        = loss;
    unbankedGold        = (unbankedGold > loss) ? (unbankedGold - loss) : 0U;

    const CardDef* curse = pickRandomCurseCard(data, seed);
    if (curse != nullptr) {
        state_.hasCurseCard = true;
        std::snprintf(state_.curseCardId, sizeof(state_.curseCardId), "%.23s", curse->id);
        std::snprintf(rep.curseCardName, sizeof(rep.curseCardName), "%.31s", curse->name);
    } else {
        std::snprintf(rep.curseCardName, sizeof(rep.curseCardName), "Hangover Curse");
    }

    if (state_.strikes == 1U) {
        std::snprintf(rep.headline, sizeof(rep.headline), "STRIKE 1: ROUGH NIGHT");
        std::snprintf(rep.summary, sizeof(rep.summary),
                      "Woke at %u HP (-%luG unbanked).\n"
                      "Cursed Card added: %s.",
                      static_cast<unsigned>(rep.wakeHp),
                      static_cast<unsigned long>(rep.goldLost),
                      rep.curseCardName);
    } else if (state_.strikes == 2U) {
        state_.blackEye         = true;
        state_.shopSurchargePct = 25U;
        rep.lootConfiscated     = true;
        const uint32_t extra    = (unbankedGold > 10U) ? 10U : unbankedGold;
        unbankedGold           -= extra;
        rep.goldLost           += extra;

        std::snprintf(rep.headline, sizeof(rep.headline), "STRIKE 2: BLACK EYE");
        std::snprintf(rep.summary, sizeof(rep.summary),
                      "Woke at %u HP (-%luG). Loot confiscated!\n"
                      "Tavern prices +25%% | Curse: %s.",
                      static_cast<unsigned>(rep.wakeHp),
                      static_cast<unsigned long>(rep.goldLost),
                      rep.curseCardName);
    } else if (state_.strikes == 3U) {
        state_.blackEye         = true;
        state_.shopSurchargePct = 25U;
        state_.dunceCap         = true;
        state_.apPenalty        = 1U;
        rep.dunceCapApplied     = true;

        std::snprintf(rep.headline, sizeof(rep.headline), "STRIKE 3: DUNCE CAP");
        std::snprintf(rep.summary, sizeof(rep.summary),
                      "Woke at %u HP (-%luG). Glowing Dunce Cap!\n"
                      "Max AP reduced by 1 until floor clear or bail.",
                      static_cast<unsigned>(rep.wakeHp),
                      static_cast<unsigned long>(rep.goldLost));
    } else {
        state_.blackEye         = true;
        state_.shopSurchargePct = 25U;
        state_.dunceCap         = true;
        state_.apPenalty        = 1U;
        rep.dunceCapApplied     = true;
        rep.soulDebtAdded       = 50U;
        state_.soulDebt         = static_cast<uint16_t>(state_.soulDebt + rep.soulDebtAdded);

        std::snprintf(rep.headline, sizeof(rep.headline), "STRIKE %u: SOUL-DEBT",
                      static_cast<unsigned>(state_.strikes));
        std::snprintf(rep.summary, sizeof(rep.summary),
                      "Woke at %u HP (-%luG). +%uG Soul-Debt (Total %uG)!\n"
                      "Dunce Cap active (-1 AP). Pay bail at Tavern.",
                      static_cast<unsigned>(rep.wakeHp),
                      static_cast<unsigned long>(rep.goldLost),
                      static_cast<unsigned>(rep.soulDebtAdded),
                      static_cast<unsigned>(state_.soulDebt));
    }

    return rep;
}

const CardDef* WalkOfShame::activeCurseCard(const GameData& data) const {
    if (!state_.hasCurseCard || state_.curseCardId[0] == '\0') {
        return nullptr;
    }
    return data.findCardById(state_.curseCardId);
}

bool WalkOfShame::pardonOnFloorClear() {
    if (!state_.dunceCap && state_.apPenalty == 0U) {
        return false;
    }
    state_.dunceCap  = false;
    state_.apPenalty = 0U;
    return true;
}

uint32_t WalkOfShame::penanceCost() const {
    if (state_.strikes == 0U) {
        return 0U;
    }
    return static_cast<uint32_t>(state_.strikes) * 20U + state_.soulDebt;
}

uint8_t WalkOfShame::effectiveMaxAp(uint8_t baseAp) const {
    if (baseAp <= state_.apPenalty) {
        return 3U;
    }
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
        std::snprintf(buf, bufSize, "S%u | Dunce -1AP",
                      static_cast<unsigned>(state_.strikes));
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
                  "Tap again to open Penance (%luG).",
                  static_cast<unsigned>(state_.strikes),
                  static_cast<unsigned>(state_.apPenalty),
                  static_cast<unsigned>(state_.shopSurchargePct),
                  state_.dunceCap ? "ON" : "OFF",
                  static_cast<unsigned>(state_.soulDebt),
                  static_cast<unsigned long>(penanceCost()));
}

}  // namespace sunkpint