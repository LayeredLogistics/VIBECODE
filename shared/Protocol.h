#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace MeshProto {

// ============================================================================
// 1. PROTOCOL CONSTANTS & LIMITS
// ============================================================================
constexpr uint8_t  SYNC_BYTE_0      = 0xA5;
constexpr uint8_t  SYNC_BYTE_1      = 0x5A;
constexpr uint8_t  PROTOCOL_VERSION = 0x01;
constexpr size_t   MAX_PAYLOAD_SIZE = 200;   // Safe for SX1262 LoRa & ESP-NOW (250B max)
constexpr size_t   NODE_NAME_LEN    = 16;
constexpr size_t   SHORT_NAME_LEN   = 5;     // 4 chars + null terminator
constexpr uint8_t  MAX_SYNC_MONSTERS = 4;

// ============================================================================
// 2. NODE ROLES & MESSAGE TYPES
// ============================================================================
enum class NodeRole : uint8_t {
    UNKNOWN         = 0x00,
    CROWPANEL_HMI   = 0x01,  // Elecrow CrowPanel Advance 5.0 Master
    HELTEC_V4_RF    = 0x02,  // Heltec V4 R8 SX1262 LoRa / Telemetry Node
    SAT_DISPLAY     = 0x03   // Auxiliary Satellite Display
};

enum class MsgType : uint8_t {
    HEARTBEAT       = 0x01,  // Node presence, uptime, battery, heap/PSRAM health
    TELEMETRY_ENV   = 0x02,  // Standard weather & environment sensors
    LORA_RX_PACKET  = 0x03,  // Forwarded RF packet summary (RSSI/SNR + raw payload)
    LORA_TX_REQUEST = 0x04,  // Command from HMI to Heltec V4 R8 to transmit over LoRa
    WORLD_STATE     = 0x05,  // Simulation / realm state sync tick
    NODE_COMMAND    = 0x06,  // Reboot, radio preset change, screen sleep, etc.
    PLAYER_STATUS   = 0x07,  // Live player seat telemetry (floor, room, tile, HP, gold, strikes)
    MISCHIEF_CAST   = 0x08,  // Remote Mischief Card cast from Tavern into an active delve
    DAILY_SEED      = 0x09,  // Retained Master daily world seed & dungeon layout rules
    PARTY_ROOM_SYNC = 0x0A,  // Shared party monster HP & room state sync over MQTT
    ACK             = 0x7F   // Packet acknowledgment
};

enum class CommandId : uint8_t {
    NOP             = 0x00,
    PING            = 0x01,
    REBOOT          = 0x02,
    SET_TX_POWER    = 0x03,  // param0 = dBm (e.g., 22)
    SET_LORA_FREQ   = 0x04,  // param32 = Hz (e.g., 906875000)
    REQUEST_TELEM   = 0x05
};

enum class MischiefKind : uint8_t {
    SUDDENLY_BEES   = 0x00,  // 4 DMG panic to hero + nearby foes
    BUTTERED_FLOOR  = 0x01,  // Greases tiles around hero + 2 DMG slip
    MYSTERY_MEAT    = 0x02   // Roulette: Heal +5 HP or food poisoning -3 HP
};

// ============================================================================
// 3. PACKED WIRE STRUCTURES (LITTLE-ENDIAN ESP32 NATIVE)
// ============================================================================
#pragma pack(push, 1)

struct PacketHeader {
    uint8_t  sync0;          // SYNC_BYTE_0 (0xA5)
    uint8_t  sync1;          // SYNC_BYTE_1 (0x5A)
    uint8_t  version;        // PROTOCOL_VERSION
    uint8_t  msgType;        // Cast from MsgType
    uint32_t srcNodeId;      // Lower 32 bits of ESP32 eFuse MAC
    uint32_t dstNodeId;      // Target node ID or 0xFFFFFFFF for broadcast
    uint16_t seqNum;         // Rolling per-sender sequence counter
    uint8_t  payloadLen;     // Byte count of payload following this header
};

struct HeartbeatPayload {
    uint8_t  role;           // Cast from NodeRole
    char     shortName[SHORT_NAME_LEN];
    uint32_t uptimeSec;
    uint16_t batteryMv;      // Millivolts (0 if USB/mains powered)
    int8_t   radioTempC;     // MCU / radio die temp in Celsius
    uint16_t freeHeapKb;     // Free internal SRAM in KB
    uint16_t freePsramKb;    // Free PSRAM in KB (0 if none)
};

struct TelemetryEnvPayload {
    int32_t  latitudeE7;     // Degrees * 1e7 (hardcoded or GPS)
    int32_t  longitudeE7;    // Degrees * 1e7
    int16_t  altitudeM;      // Meters above sea level
    int16_t  tempC_x100;     // Celsius * 100 (e.g., 2145 = 21.45 C)
    uint16_t humidity_x100;  // %RH * 100 (e.g., 6540 = 65.40%)
    uint32_t pressurePa;     // Pascals (e.g., 101325)
    uint16_t lux;            // Ambient light (VEML7700)
    uint16_t iaqOrCo2;       // IAQ index or CO2 ppm
};

struct LoraPacketPayload {
    int16_t  rssiDbm;        // Received RSSI in dBm (0 for TX request)
    int8_t   snrDb_x4;       // SNR * 4 (0.25 dB resolution)
    uint8_t  channel;        // Frequency slot / channel index
    uint8_t  dataLen;        // Actual bytes in data[]
    uint8_t  data[160];      // Raw LoRa frame bytes
};

struct WorldStatePayload {
    uint32_t worldTick;
    uint16_t realmId;
    uint16_t activeNodes;
    uint32_t etherPool;
    uint8_t  weatherCode;    // Mapped from live local telemetry
    uint8_t  alertFlags;
};

struct NodeCommandPayload {
    uint8_t  cmdId;          // Cast from CommandId
    uint8_t  param0;
    uint16_t param16;
    uint32_t param32;
};

struct PlayerStatusPayload {
    uint8_t  seatId;         // 1..8
    uint8_t  floorNum;       // 0 = Tavern, 1+ = Cellar Floor
    uint8_t  roomNum;        // 1..5 (4 standard rooms + Room 5 Boss Room)
    uint8_t  strikes;        // Walk-of-Shame strike count
    uint16_t hp;
    uint16_t maxHp;
    uint32_t totalGold;
    uint8_t  flags;          // bit0 = inDungeon, bit1 = dunceCap, bit2 = partyDelve
    uint8_t  heroCol;        // 0..4 on 5x4 isometric grid
    uint8_t  heroRow;        // 0..3 on 5x4 isometric grid
    char     heroName[NODE_NAME_LEN];
};

struct MischiefCastPayload {
    uint8_t  srcSeatId;      // Caster seat (0 = Master, 1..8 = Player)
    uint8_t  dstSeatId;      // Target seat (0 = all delving players, 1..8 = specific)
    uint8_t  mischiefKind;   // Cast from MischiefKind
    uint8_t  targetCol;
    uint8_t  targetRow;
    char     senderName[NODE_NAME_LEN];
};

struct DailySeedPayload {
    uint32_t dayStamp;       // RTC YYYYMMDD (or rolling day counter)
    uint32_t dailyWorldSeed; // Shared deterministic dungeon seed
    uint8_t  totalFloors;    // Minimum 3 floors (3..6)
    uint8_t  roomsPerFloor;  // 5 (4 standard rooms + 1 Boss Room)
    uint8_t  tavernInterval; // Break / Dungeon Tavern every 1..5 floors beaten
    uint8_t  rolloverHour;   // Scheduled Master rollover hour (0..23)
    uint8_t  rolloverMinute; // Scheduled Master rollover minute (0..59)
    uint8_t  flags;          // Reserved for daily rule modifiers
};

struct PartyRoomSyncPayload {
    uint8_t  srcSeatId;      // Sender seat (1..8)
    uint8_t  floorNum;       // Cellar floor
    uint8_t  roomNum;        // Cellar room (1..5)
    uint8_t  monsterCount;   // Active monster slots included (0..MAX_SYNC_MONSTERS)
    uint16_t monsterHp[MAX_SYNC_MONSTERS];
    uint8_t  flags;          // Reserved
};

struct AckPayload {
    uint16_t ackedSeqNum;
    uint8_t  ackedMsgType;
    uint8_t  statusCode;     // 0 = OK, non-zero = error code
};

// Complete transport frame wrapper (Header + Payload + Trailing CRC16)
struct Frame {
    PacketHeader header;
    uint8_t      payload[MAX_PAYLOAD_SIZE];
    uint16_t     crc16;      // Computed over header + payload[0..payloadLen-1]
};

#pragma pack(pop)

// Compile-time safety checks to guarantee LoRa/ESP-NOW MTU compliance
static_assert(sizeof(PacketHeader) == 15, "PacketHeader must be exactly 15 bytes");
static_assert(sizeof(HeartbeatPayload) <= MAX_PAYLOAD_SIZE, "HeartbeatPayload exceeds MTU");
static_assert(sizeof(TelemetryEnvPayload) <= MAX_PAYLOAD_SIZE, "TelemetryEnvPayload exceeds MTU");
static_assert(sizeof(LoraPacketPayload) <= MAX_PAYLOAD_SIZE, "LoraPacketPayload exceeds MTU");
static_assert(sizeof(WorldStatePayload) <= MAX_PAYLOAD_SIZE, "WorldStatePayload exceeds MTU");
static_assert(sizeof(NodeCommandPayload) <= MAX_PAYLOAD_SIZE, "NodeCommandPayload exceeds MTU");
static_assert(sizeof(PlayerStatusPayload) <= MAX_PAYLOAD_SIZE, "PlayerStatusPayload exceeds MTU");
static_assert(sizeof(MischiefCastPayload) <= MAX_PAYLOAD_SIZE, "MischiefCastPayload exceeds MTU");
static_assert(sizeof(DailySeedPayload) <= MAX_PAYLOAD_SIZE, "DailySeedPayload exceeds MTU");
static_assert(sizeof(PartyRoomSyncPayload) <= MAX_PAYLOAD_SIZE, "PartyRoomSyncPayload exceeds MTU");

// ============================================================================
// 4. INLINE CRC16-CCITT (0x1021, INIT 0xFFFF) & FRAME HELPERS
// ============================================================================
static inline uint16_t computeCrc16(const uint8_t* data, size_t len) {
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i < len; ++i) {
        crc ^= static_cast<uint16_t>(data[i]) << 8;
        for (uint8_t bit = 0; bit < 8; ++bit) {
            if (crc & 0x8000) {
                crc = static_cast<uint16_t>((crc << 1) ^ 0x1021);
            } else {
                crc = static_cast<uint16_t>(crc << 1);
            }
        }
    }
    return crc;
}

template <typename T>
static inline size_t packFrame(
    Frame& outFrame,
    MsgType type,
    uint32_t srcId,
    uint32_t dstId,
    uint16_t seq,
    const T& payloadStruct
) {
    constexpr size_t pLen = sizeof(T);
    if (pLen > MAX_PAYLOAD_SIZE) {
        return 0;
    }

    outFrame.header.sync0      = SYNC_BYTE_0;
    outFrame.header.sync1      = SYNC_BYTE_1;
    outFrame.header.version    = PROTOCOL_VERSION;
    outFrame.header.msgType    = static_cast<uint8_t>(type);
    outFrame.header.srcNodeId  = srcId;
    outFrame.header.dstNodeId  = dstId;
    outFrame.header.seqNum     = seq;
    outFrame.header.payloadLen = static_cast<uint8_t>(pLen);

    std::memcpy(outFrame.payload, &payloadStruct, pLen);

    const size_t bodyLen = sizeof(PacketHeader) + pLen;
    const uint8_t* rawBytes = reinterpret_cast<const uint8_t*>(&outFrame.header);
    const uint16_t crc = computeCrc16(rawBytes, bodyLen);

    std::memcpy(outFrame.payload + pLen, &crc, sizeof(uint16_t));
    outFrame.crc16 = crc;

    return bodyLen + sizeof(uint16_t);
}

static inline bool validateRawFrame(const uint8_t* rawBuf, size_t totalLen, Frame& outFrame) {
    if (totalLen < sizeof(PacketHeader) + sizeof(uint16_t)) {
        return false;
    }

    PacketHeader hdr{};
    std::memcpy(&hdr, rawBuf, sizeof(PacketHeader));

    if (hdr.sync0 != SYNC_BYTE_0 || hdr.sync1 != SYNC_BYTE_1) {
        return false;
    }
    if (hdr.version != PROTOCOL_VERSION || hdr.payloadLen > MAX_PAYLOAD_SIZE) {
        return false;
    }

    const size_t expectedLen = sizeof(PacketHeader) + hdr.payloadLen + sizeof(uint16_t);
    if (totalLen < expectedLen) {
        return false;
    }

    const size_t bodyLen = sizeof(PacketHeader) + hdr.payloadLen;
    uint16_t wireCrc = 0;
    std::memcpy(&wireCrc, rawBuf + bodyLen, sizeof(uint16_t));

    if (computeCrc16(rawBuf, bodyLen) != wireCrc) {
        return false;
    }

    std::memset(&outFrame, 0, sizeof(Frame));
    outFrame.header = hdr;
    if (hdr.payloadLen > 0) {
        std::memcpy(outFrame.payload, rawBuf + sizeof(PacketHeader), hdr.payloadLen);
    }
    outFrame.crc16 = wireCrc;
    return true;
}

} // namespace MeshProto