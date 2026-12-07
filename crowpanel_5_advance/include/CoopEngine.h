#pragma once

#include "IsoRenderer.h"
#include "Protocol.h"

#include <cstddef>
#include <cstdint>

namespace sunkpint {

constexpr uint8_t  kMaxCoopPeers   = 8;
constexpr uint32_t kMischiefCostG  = 15;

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

    // Syncs remote peers in the same Floor & Room into IsoRoomState as IsoEntityKind::kAlly.
    uint8_t syncAlliesToRoom(IsoRoomState& room, uint8_t floorNum, uint8_t roomNum) const;

    // Applies an incoming Mischief Card onto the active Dungeon room.
    static MischiefOutcome applyMischief(IsoRoomState& room,
                                         const MeshProto::MischiefCastPayload& cast,
                                         uint32_t seed);

    static const char* mischiefName(MeshProto::MischiefKind kind);

    uint8_t delvingPeerCount() const;
    const CoopPeerState* peerAt(uint8_t idx) const;

private:
    CoopPeerState peers_[kMaxCoopPeers]{};
};

}  // namespace sunkpint