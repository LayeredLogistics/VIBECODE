#pragma once

#include "IsoRenderer.h"
#include "Protocol.h"

#include <cstddef>
#include <cstdint>

namespace sunkpint {

constexpr uint8_t  kMaxCoopPeers         = 8;
constexpr uint8_t  kMaxPendingHazards    = 6;
constexpr uint32_t kMischiefCostG        = 15;
constexpr uint8_t  kPlayerFlagPartyDelve = 0x04;

struct CoopPeerState {
    bool     online     = false;
    uint8_t  seatId     = 0;
    uint32_t lastSeenMs = 0;
    uint8_t  floorNum   = 0;
    uint8_t  roomNum    = 1;
    uint8_t  col        = 0;
    uint8_t  row        = 2;
    uint16_t hp         = 20;
    uint16_t maxHp      = 20;
    bool     inDungeon  = false;
    bool     dunceCap   = false;
    bool     partyDelve = false;
    char     heroName[MeshProto::NODE_NAME_LEN] = "";
};

struct MischiefOutcome {
    bool     applied        = false;
    bool     heroKnockedOut = false;
    int8_t   heroHpDelta    = 0;
    uint8_t  foesHit        = 0;
    uint8_t  focusCol       = 0;
    uint8_t  focusRow       = 0;
    uint32_t popupColorHex  = 0x8F5FD3;
    char     popupText[24]  = "MISCHIEF!";
    char     title[32]      = "MISCHIEF!";
    char     summary[112]   = "";
};

class CoopEngine {
public:
    CoopEngine();

    void reset();

    // Updates remote peer tracking from an incoming PLAYER_STATUS packet.
    bool updatePeer(const MeshProto::PlayerStatusPayload& ps, uint8_t localSeatId, uint32_t nowMs);

    // Removes peers that have not reported within timeoutMs.
    bool pruneStalePeers(uint32_t nowMs, uint32_t timeoutMs = 15000);

    // Syncs remote party peers in the same Floor & Room into IsoRoomState as IsoEntityKind::kAlly.
    uint8_t syncAlliesToRoom(IsoRoomState& room,
                             uint8_t floorNum,
                             uint8_t roomNum,
                             bool partyMode = true) const;

    // Builds/applies shared monster HP state for Party delvers in the same Floor & Room.
    static MeshProto::PartyRoomSyncPayload buildRoomSync(const IsoRoomState& room, uint8_t seatId);
    static bool applyRoomSync(IsoRoomState& room, const MeshProto::PartyRoomSyncPayload& sync);

    // Persistent Mischief hazards queued while no local delve is active (tripped on next delve).
    bool    queuePendingMischief(const MeshProto::MischiefCastPayload& cast);
    bool    popPendingMischief(MeshProto::MischiefCastPayload& outCast);
    uint8_t pendingMischiefCount() const;
    void    clearPendingMischief();

    // Applies an incoming Mischief Card onto the active Dungeon room.
    static MischiefOutcome applyMischief(IsoRoomState& room,
                                         const MeshProto::MischiefCastPayload& cast,
                                         uint32_t seed);

    static const char* mischiefName(MeshProto::MischiefKind kind);

    uint8_t delvingPeerCount() const;
    uint8_t partyDelvingPeerCount() const;
    const CoopPeerState* peerAt(uint8_t idx) const;

private:
    CoopPeerState                 peers_[kMaxCoopPeers]{};
    MeshProto::MischiefCastPayload hazards_[kMaxPendingHazards]{};
    uint8_t                       hazardCount_ = 0;
};

}  // namespace sunkpint