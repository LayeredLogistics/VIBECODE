#include "CoopEngine.h"

#include "MasterEngine.h"
#include "UiTheme.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace sunkpint {

namespace {

uint8_t manhattanDist(uint8_t c0, uint8_t r0, uint8_t c1, uint8_t r1) {
    return static_cast<uint8_t>(std::abs(static_cast<int32_t>(c0) - static_cast<int32_t>(c1)) +
                                std::abs(static_cast<int32_t>(r0) - static_cast<int32_t>(r1)));
}

}  // namespace

CoopEngine::CoopEngine() {
    reset();
}

void CoopEngine::reset() {
    hazardCount_ = 0;
    for (uint8_t i = 0; i < kMaxCoopPeers; ++i) {
        peers_[i]        = CoopPeerState{};
        peers_[i].seatId = static_cast<uint8_t>(i + 1U);
    }
    for (uint8_t i = 0; i < kMaxPendingHazards; ++i) {
        hazards_[i] = MeshProto::MischiefCastPayload{};
    }
}

bool CoopEngine::updatePeer(const MeshProto::PlayerStatusPayload& ps,
                            uint8_t localSeatId,
                            uint32_t nowMs) {
    if (ps.seatId < 1U || ps.seatId > kMaxCoopPeers || ps.seatId == localSeatId) {
        return false;
    }

    CoopPeerState& p = peers_[ps.seatId - 1U];
    p.online     = true;
    p.seatId     = ps.seatId;
    p.lastSeenMs = nowMs;
    p.floorNum   = ps.floorNum;
    p.roomNum    = ps.roomNum;
    p.col        = (ps.heroCol < kIsoCols) ? ps.heroCol : 0U;
    p.row        = (ps.heroRow < kIsoRows) ? ps.heroRow : 2U;
    p.hp         = ps.hp;
    p.maxHp      = (ps.maxHp > 0U) ? ps.maxHp : 24U;
    p.inDungeon  = (ps.flags & kPlayerFlagInDungeon) != 0U;
    p.dunceCap   = (ps.flags & kPlayerFlagDunceCap) != 0U;
    p.partyDelve = (ps.flags & kPlayerFlagPartyDelve) != 0U;
    std::snprintf(p.heroName, sizeof(p.heroName), "%.15s",
                  (ps.heroName[0] != '\0') ? ps.heroName : "Ally");
    return true;
}

bool CoopEngine::pruneStalePeers(uint32_t nowMs, uint32_t timeoutMs) {
    bool changed = false;
    for (uint8_t i = 0; i < kMaxCoopPeers; ++i) {
        if (peers_[i].online && (nowMs - peers_[i].lastSeenMs >= timeoutMs)) {
            peers_[i].online = false;
            changed          = true;
        }
    }
    return changed;
}

uint8_t CoopEngine::syncAlliesToRoom(IsoRoomState& room,
                                     uint8_t floorNum,
                                     uint8_t roomNum,
                                     bool partyMode) const {
    uint8_t writeIdx = 0;
    for (uint8_t i = 0; i < room.entityCount && i < kIsoMaxEntities; ++i) {
        if (room.entities[i].kind == IsoEntityKind::kAlly) continue;
        if (writeIdx != i) room.entities[writeIdx] = room.entities[i];
        ++writeIdx;
    }
    room.entityCount = writeIdx;

    if (!partyMode) return 0U;

    uint8_t added = 0;
    for (uint8_t i = 0; i < kMaxCoopPeers && room.entityCount < kIsoMaxEntities; ++i) {
        const CoopPeerState& p = peers_[i];
        if (!p.online || !p.inDungeon || !p.partyDelve) continue;
        if (p.floorNum != floorNum || p.roomNum != roomNum) continue;

        uint8_t ac = p.col;
        uint8_t ar = p.row;
        if (IsoRenderer::findEntityAt(room, ac, ar) >= 0) {
            bool placed = false;
            for (uint8_t r = 0; r < kIsoRows && !placed; ++r) {
                for (uint8_t c = 0; c < kIsoCols && !placed; ++c) {
                    if (room.tiles[r][c] == IsoTileType::kFloor &&
                        IsoRenderer::findEntityAt(room, c, r) < 0) {
                        ac     = c;
                        ar     = r;
                        placed = true;
                    }
                }
            }
            if (!placed) continue;
        }

        IsoEntity& ally = room.entities[room.entityCount++];
        ally            = IsoEntity{};
        ally.kind       = IsoEntityKind::kAlly;
        ally.col        = ac;
        ally.row        = ar;
        ally.hp         = (p.hp > 0U) ? p.hp : 1U;
        ally.maxHp      = (p.maxHp > 0U) ? p.maxHp : 24U;
        ally.accentHex  = UiColors::kEmerald;
        ally.dunceCap   = p.dunceCap;
        ally.alive      = true;
        std::snprintf(ally.name, sizeof(ally.name), "%.23s", p.heroName);
        ++added;
    }
    return added;
}

MeshProto::PartyRoomSyncPayload CoopEngine::buildRoomSync(const IsoRoomState& room, uint8_t seatId) {
    MeshProto::PartyRoomSyncPayload sync{};
    sync.srcSeatId = seatId;
    sync.floorNum  = room.floorNum;
    sync.roomNum   = room.roomNum;
    sync.monsterCount = 0;

    for (uint8_t i = 1; i < room.entityCount && i < kIsoMaxEntities; ++i) {
        const IsoEntity& e = room.entities[i];
        if (e.kind != IsoEntityKind::kMonster && e.kind != IsoEntityKind::kBoss) continue;
        if (sync.monsterCount >= MeshProto::MAX_SYNC_MONSTERS) break;
        sync.monsterHp[sync.monsterCount++] = e.alive ? e.hp : 0U;
    }
    return sync;
}

bool CoopEngine::applyRoomSync(IsoRoomState& room, const MeshProto::PartyRoomSyncPayload& sync) {
    if (sync.floorNum != room.floorNum || sync.roomNum != room.roomNum) return false;
    bool changed = false;
    uint8_t mIdx = 0;
    for (uint8_t i = 1; i < room.entityCount && i < kIsoMaxEntities && mIdx < sync.monsterCount; ++i) {
        IsoEntity& e = room.entities[i];
        if (e.kind != IsoEntityKind::kMonster && e.kind != IsoEntityKind::kBoss) continue;
        const uint16_t remoteHp = sync.monsterHp[mIdx++];
        if (remoteHp < e.hp) {
            e.hp    = remoteHp;
            e.alive = (e.hp > 0U);
            changed = true;
        }
    }
    return changed;
}

bool CoopEngine::queuePendingMischief(const MeshProto::MischiefCastPayload& cast) {
    if (hazardCount_ >= kMaxPendingHazards) return false;
    hazards_[hazardCount_++] = cast;
    return true;
}

bool CoopEngine::popPendingMischief(MeshProto::MischiefCastPayload& outCast) {
    if (hazardCount_ == 0U) return false;
    outCast = hazards_[0];
    for (uint8_t i = 0; i + 1U < hazardCount_; ++i) {
        hazards_[i] = hazards_[i + 1U];
    }
    --hazardCount_;
    return true;
}

uint8_t CoopEngine::pendingMischiefCount() const { return hazardCount_; }
void CoopEngine::clearPendingMischief()          { hazardCount_ = 0; }

MischiefOutcome CoopEngine::applyMischief(IsoRoomState& room,
                                          const MeshProto::MischiefCastPayload& cast,
                                          uint32_t seed) {
    MischiefOutcome out{};
    if (room.entityCount == 0U || !room.entities[0].alive) return out;

    IsoEntity& hero = room.entities[0];
    const auto kind = static_cast<MeshProto::MischiefKind>(cast.mischiefKind);
    const char* who = (cast.senderName[0] != '\0') ? cast.senderName : "Tavern";

    out.applied  = true;
    out.focusCol = hero.col;
    out.focusRow = hero.row;
    std::snprintf(out.title, sizeof(out.title), "%s", mischiefName(kind));

    if (kind == MeshProto::MischiefKind::SUDDENLY_BEES) {
        constexpr uint16_t kBeeDmg = 4U;
        out.heroHpDelta   = -static_cast<int8_t>(kBeeDmg);
        out.popupColorHex = UiColors::kCrimson;
        std::snprintf(out.popupText, sizeof(out.popupText), "BEES! -4 HP");

        if (hero.hp <= kBeeDmg) {
            hero.hp            = 0U;
            hero.alive         = false;
            out.heroKnockedOut = true;
        } else {
            hero.hp = static_cast<uint16_t>(hero.hp - kBeeDmg);
        }

        for (uint8_t i = 1; i < room.entityCount && i < kIsoMaxEntities; ++i) {
            IsoEntity& e = room.entities[i];
            if (!e.alive || (e.kind != IsoEntityKind::kMonster && e.kind != IsoEntityKind::kBoss)) continue;
            if (manhattanDist(hero.col, hero.row, e.col, e.row) <= 2U) {
                e.hp = (e.hp > kBeeDmg) ? static_cast<uint16_t>(e.hp - kBeeDmg) : 0U;
                if (e.hp == 0U) e.alive = false;
                ++out.foesHit;
            }
        }
        std::snprintf(out.summary, sizeof(out.summary),
                      "%s unleashed hornets! -4 HP (%u foe(s) stung)!",
                      who, static_cast<unsigned>(out.foesHit));
        return out;
    }

    if (kind == MeshProto::MischiefKind::BUTTERED_FLOOR) {
        constexpr uint16_t kSlipDmg = 2U;
        out.heroHpDelta   = -static_cast<int8_t>(kSlipDmg);
        out.popupColorHex = UiColors::kArcane;
        std::snprintf(out.popupText, sizeof(out.popupText), "SLIPPED! -2");

        for (uint8_t r = 0; r < kIsoRows; ++r) {
            for (uint8_t c = 0; c < kIsoCols; ++c) {
                if (room.tiles[r][c] == IsoTileType::kFloor &&
                    manhattanDist(hero.col, hero.row, c, r) <= 1U) {
                    room.tiles[r][c] = IsoTileType::kWetFloor;
                }
            }
        }
        if (hero.hp <= kSlipDmg) {
            hero.hp            = 0U;
            hero.alive         = false;
            out.heroKnockedOut = true;
        } else {
            hero.hp = static_cast<uint16_t>(hero.hp - kSlipDmg);
        }
        std::snprintf(out.summary, sizeof(out.summary),
                      "%s greased the flagstones! Slipped for -2 HP!", who);
        return out;
    }

    const bool tasty = ((seed & 1UL) == 0UL);
    if (tasty) {
        const uint16_t missing = (hero.maxHp > hero.hp) ? static_cast<uint16_t>(hero.maxHp - hero.hp) : 0U;
        const uint16_t heal    = (missing < 5U) ? missing : 5U;
        hero.hp                = static_cast<uint16_t>(hero.hp + heal);
        out.heroHpDelta        = static_cast<int8_t>(heal);
        out.popupColorHex      = UiColors::kEmerald;
        std::snprintf(out.popupText, sizeof(out.popupText), "+%u HP MEAT!", static_cast<unsigned>(heal));
        std::snprintf(out.summary, sizeof(out.summary),
                      "%s sent Mystery Meat—surprisingly tasty! +%u HP.",
                      who, static_cast<unsigned>(heal));
    } else {
        constexpr uint16_t kPoisonDmg = 3U;
        out.heroHpDelta   = -static_cast<int8_t>(kPoisonDmg);
        out.popupColorHex = UiColors::kViolet;
        std::snprintf(out.popupText, sizeof(out.popupText), "BAD MEAT -3!");
        if (hero.hp <= kPoisonDmg) {
            hero.hp            = 0U;
            hero.alive         = false;
            out.heroKnockedOut = true;
        } else {
            hero.hp = static_cast<uint16_t>(hero.hp - kPoisonDmg);
        }
        std::snprintf(out.summary, sizeof(out.summary),
                      "%s sent spoiled Mystery Meat! Food poisoning -3 HP!", who);
    }
    return out;
}

const char* CoopEngine::mischiefName(MeshProto::MischiefKind kind) {
    switch (kind) {
        case MeshProto::MischiefKind::SUDDENLY_BEES:  return "SUDDENLY, BEES!";
        case MeshProto::MischiefKind::BUTTERED_FLOOR: return "BUTTERED FLOOR";
        case MeshProto::MischiefKind::MYSTERY_MEAT:   return "MYSTERY MEAT";
    }
    return "MISCHIEF!";
}

uint8_t CoopEngine::delvingPeerCount() const {
    uint8_t n = 0;
    for (uint8_t i = 0; i < kMaxCoopPeers; ++i) {
        if (peers_[i].online && peers_[i].inDungeon) ++n;
    }
    return n;
}

uint8_t CoopEngine::partyDelvingPeerCount() const {
    uint8_t n = 0;
    for (uint8_t i = 0; i < kMaxCoopPeers; ++i) {
        if (peers_[i].online && peers_[i].inDungeon && peers_[i].partyDelve) ++n;
    }
    return n;
}

const CoopPeerState* CoopEngine::peerAt(uint8_t idx) const {
    return (idx < kMaxCoopPeers) ? &peers_[idx] : nullptr;
}

}  // namespace sunkpint