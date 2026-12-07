#pragma once

#include "Protocol.h"

#include <cstddef>
#include <cstdint>

namespace sunkpint {

class StorageManager;

constexpr uint8_t kMaxPlayerSeats       = 8;
constexpr uint8_t kChronicleMaxEntries  = 6;
constexpr size_t  kChronicleLineLen     = 64;
constexpr uint8_t kPlayerFlagInDungeon  = 0x01;
constexpr uint8_t kPlayerFlagDunceCap   = 0x02;

struct MasterSeatState {
    bool     active     = false;
    bool     online     = false;
    uint8_t  seatId     = 0;
    uint32_t nodeId     = 0;
    uint32_t lastSeenMs = 0;
    uint8_t  floorNum   = 0;  // 0 = Tavern, 1+ = Cellar Floor
    uint8_t  roomNum    = 1;
    uint8_t  strikes    = 0;
    uint16_t hp         = 0;
    uint16_t maxHp      = 0;
    uint32_t totalGold  = 0;
    bool     inDungeon  = false;
    bool     dunceCap   = false;
    char     heroName[MeshProto::NODE_NAME_LEN] = "";
};

class MasterEngine {
public:
    MasterEngine();

    void reset();

    // Loads/saves authoritative world state (/saves/world_state.json) using PSRAM scratchpads.
    bool loadWorldState(StorageManager& storage);
    bool saveWorldState(StorageManager& storage) const;

    // Processes an incoming MQTT/Protocol.h frame from a Player unit.
    // Returns true if world state changed (caller should refresh War-Room UI / schedule save).
    bool handleIncomingFrame(const MeshProto::Frame& frame, uint32_t nowMs);

    // Marks seats offline if no packet received within timeoutMs; advances worldTick_.
    bool pruneStaleSeats(uint32_t nowMs, uint32_t timeoutMs = 15000);

    // Builds a WORLD_STATE broadcast payload for MQTT sync ticks.
    MeshProto::WorldStatePayload buildWorldStatePayload();

    void addChronicle(const char* fmt, ...);

    uint32_t worldTick() const;
    uint8_t  onlineCount() const;
    uint32_t totalPartyGold() const;
    const MasterSeatState* seatAt(uint8_t seatIdx) const;  // 0..7 -> Seat 1..8

    // Formats multi-line Spire Cross-Section & Chronicle Ticker text for UiShell War-Room.
    void formatSpireOverview(char* buf, size_t bufSize) const;
    void formatChronicleBody(char* buf, size_t bufSize) const;

private:
    uint32_t        worldTick_ = 0;
    MasterSeatState seats_[kMaxPlayerSeats]{};

    char    chronicle_[kChronicleMaxEntries][kChronicleLineLen]{};
    uint8_t chronicleCount_ = 0;
    uint8_t chronicleHead_  = 0;
};

}  // namespace sunkpint