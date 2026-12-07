#include "MasterEngine.h"

#include "StorageManager.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <esp_heap_caps.h>

namespace sunkpint {

namespace {

constexpr const char* kWorldStateDir  = "/saves";
constexpr const char* kWorldStatePath = "/saves/world_state.json";
constexpr size_t      kWorldJsonBuf   = 4096;

struct PsramJsonAllocator : ArduinoJson::Allocator {
    void* allocate(size_t size) override {
        void* p = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        return (p != nullptr) ? p : std::malloc(size);
    }
    void deallocate(void* ptr) override { std::free(ptr); }
    void* reallocate(void* ptr, size_t newSize) override {
        void* p = heap_caps_realloc(ptr, newSize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        return (p != nullptr) ? p : std::realloc(ptr, newSize);
    }
};

}  // namespace

MasterEngine::MasterEngine() {
    reset();
}

void MasterEngine::reset() {
    worldTick_      = 0;
    chronicleCount_ = 0;
    chronicleHead_  = 0;
    for (uint8_t i = 0; i < kMaxPlayerSeats; ++i) {
        seats_[i]        = MasterSeatState{};
        seats_[i].seatId = static_cast<uint8_t>(i + 1U);
    }
    addChronicle("Master War-Room online. Awaiting dungeoneers...");
}

bool MasterEngine::loadWorldState(StorageManager& storage) {
    if (!storage.exists(kWorldStatePath)) return false;

    char* buf = static_cast<char*>(heap_caps_malloc(kWorldJsonBuf, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (buf == nullptr) buf = static_cast<char*>(std::malloc(kWorldJsonBuf));
    if (buf == nullptr) return false;

    const size_t readLen = storage.readTextFile(kWorldStatePath, buf, kWorldJsonBuf);
    if (readLen == 0U) {
        std::free(buf);
        return false;
    }

    PsramJsonAllocator alloc;
    JsonDocument doc(&alloc);
    const DeserializationError err = deserializeJson(doc, buf, readLen);
    std::free(buf);
    if (err) {
        Serial.printf("[MASTER] world_state.json parse error: %s\n", err.c_str());
        return false;
    }

    worldTick_ = doc["tick"] | 0UL;
    for (JsonObjectConst o : doc["seats"].as<JsonArrayConst>()) {
        const uint8_t seatId = o["s"] | 0;
        if (seatId < 1U || seatId > kMaxPlayerSeats) continue;
        MasterSeatState& st = seats_[seatId - 1U];
        st.active     = true;
        st.online     = false;  // Wait for live MQTT heartbeat/status
        st.seatId     = seatId;
        st.nodeId     = o["id"] | 0UL;
        st.floorNum   = o["flr"] | 0;
        st.roomNum    = o["rm"] | 1;
        st.strikes    = o["st"] | 0;
        st.hp         = o["hp"] | 0;
        st.maxHp      = o["mhp"] | 0;
        st.totalGold  = o["g"] | 0UL;
        st.inDungeon  = o["dng"] | false;
        st.dunceCap   = o["dc"] | false;
        std::snprintf(st.heroName, sizeof(st.heroName), "%s", o["n"] | "Hero");
    }

    addChronicle("Loaded world_state.json (tick %lu).", static_cast<unsigned long>(worldTick_));
    Serial.printf("[MASTER] Loaded /saves/world_state.json (tick=%lu)\n",
                  static_cast<unsigned long>(worldTick_));
    return true;
}

bool MasterEngine::saveWorldState(StorageManager& storage) const {
    storage.ensureDir(kWorldStateDir);

    PsramJsonAllocator alloc;
    JsonDocument doc(&alloc);
    doc["v"]    = 1;
    doc["tick"] = worldTick_;

    JsonArray arr = doc["seats"].to<JsonArray>();
    for (uint8_t i = 0; i < kMaxPlayerSeats; ++i) {
        const MasterSeatState& st = seats_[i];
        if (!st.active) continue;
        JsonObject o = arr.add<JsonObject>();
        o["s"]   = st.seatId;
        o["id"]  = st.nodeId;
        o["n"]   = st.heroName;
        o["flr"] = st.floorNum;
        o["rm"]  = st.roomNum;
        o["st"]  = st.strikes;
        o["hp"]  = st.hp;
        o["mhp"] = st.maxHp;
        o["g"]   = st.totalGold;
        o["dng"] = st.inDungeon;
        o["dc"]  = st.dunceCap;
    }

    char* buf = static_cast<char*>(heap_caps_malloc(kWorldJsonBuf, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (buf == nullptr) buf = static_cast<char*>(std::malloc(kWorldJsonBuf));
    if (buf == nullptr) return false;

    const size_t written = serializeJson(doc, buf, kWorldJsonBuf);
    bool ok = false;
    if (written > 0U && written < kWorldJsonBuf) {
        ok = storage.writeTextFileAtomic(kWorldStatePath, buf, written);
    }
    std::free(buf);
    if (ok) {
        Serial.printf("[MASTER] Saved world_state.json (%u bytes, tick=%lu)\n",
                      static_cast<unsigned>(written), static_cast<unsigned long>(worldTick_));
    }
    return ok;
}

bool MasterEngine::handleIncomingFrame(const MeshProto::Frame& frame, uint32_t nowMs) {
    const auto msgType = static_cast<MeshProto::MsgType>(frame.header.msgType);
    if (msgType != MeshProto::MsgType::PLAYER_STATUS) {
        return false;
    }
    if (frame.header.payloadLen < sizeof(MeshProto::PlayerStatusPayload)) {
        return false;
    }

    MeshProto::PlayerStatusPayload ps{};
    std::memcpy(&ps, frame.payload, sizeof(MeshProto::PlayerStatusPayload));

    if (ps.seatId < 1U || ps.seatId > kMaxPlayerSeats) {
        return false;
    }

    MasterSeatState& st   = seats_[ps.seatId - 1U];
    const bool wasOnline  = st.online;
    const bool wasDungeon = st.inDungeon;
    const uint8_t oldStrk = st.strikes;

    st.active     = true;
    st.online     = true;
    st.seatId     = ps.seatId;
    st.nodeId     = frame.header.srcNodeId;
    st.lastSeenMs = nowMs;
    st.floorNum   = ps.floorNum;
    st.roomNum    = ps.roomNum;
    st.strikes    = ps.strikes;
    st.hp         = ps.hp;
    st.maxHp      = ps.maxHp;
    st.totalGold  = ps.totalGold;
    st.inDungeon  = (ps.flags & kPlayerFlagInDungeon) != 0U;
    st.dunceCap   = (ps.flags & kPlayerFlagDunceCap) != 0U;
    std::snprintf(st.heroName, sizeof(st.heroName), "%.15s",
                  (ps.heroName[0] != '\0') ? ps.heroName : "Hero");

    if (!wasOnline) {
        addChronicle("S%u %s joined the tavern!", static_cast<unsigned>(st.seatId), st.heroName);
    } else if (!wasDungeon && st.inDungeon) {
        addChronicle("S%u %s delved into F%u-R%u!",
                     static_cast<unsigned>(st.seatId), st.heroName,
                     static_cast<unsigned>(st.floorNum), static_cast<unsigned>(st.roomNum));
    } else if (st.strikes > oldStrk) {
        addChronicle("S%u %s suffered Walk of Shame (S%u)!",
                     static_cast<unsigned>(st.seatId), st.heroName,
                     static_cast<unsigned>(st.strikes));
    }
    return true;
}

bool MasterEngine::pruneStaleSeats(uint32_t nowMs, uint32_t timeoutMs) {
    bool changed = false;
    for (uint8_t i = 0; i < kMaxPlayerSeats; ++i) {
        MasterSeatState& st = seats_[i];
        if (st.online && (nowMs - st.lastSeenMs >= timeoutMs)) {
            st.online = false;
            changed   = true;
            addChronicle("S%u %s went offline.", static_cast<unsigned>(st.seatId), st.heroName);
        }
    }
    return changed;
}

MeshProto::WorldStatePayload MasterEngine::buildWorldStatePayload() {
    ++worldTick_;
    MeshProto::WorldStatePayload ws{};
    ws.worldTick   = worldTick_;
    ws.realmId     = 1;
    ws.activeNodes = onlineCount();
    ws.etherPool   = totalPartyGold();
    ws.weatherCode = 0;
    ws.alertFlags  = 0;
    return ws;
}

void MasterEngine::addChronicle(const char* fmt, ...) {
    if (fmt == nullptr) return;
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(chronicle_[chronicleHead_], kChronicleLineLen, fmt, args);
    va_end(args);

    chronicleHead_ = static_cast<uint8_t>((chronicleHead_ + 1U) % kChronicleMaxEntries);
    if (chronicleCount_ < kChronicleMaxEntries) {
        ++chronicleCount_;
    }
}

uint32_t MasterEngine::worldTick() const { return worldTick_; }

uint8_t MasterEngine::onlineCount() const {
    uint8_t n = 0;
    for (uint8_t i = 0; i < kMaxPlayerSeats; ++i) {
        if (seats_[i].online) ++n;
    }
    return n;
}

uint32_t MasterEngine::totalPartyGold() const {
    uint32_t sum = 0;
    for (uint8_t i = 0; i < kMaxPlayerSeats; ++i) {
        if (seats_[i].active) sum += seats_[i].totalGold;
    }
    return sum;
}

const MasterSeatState* MasterEngine::seatAt(uint8_t seatIdx) const {
    return (seatIdx < kMaxPlayerSeats) ? &seats_[seatIdx] : nullptr;
}

void MasterEngine::formatSpireOverview(char* buf, size_t bufSize) const {
    if (buf == nullptr || bufSize == 0U) return;
    size_t pos = 0;
    int w = std::snprintf(buf, bufSize,
                          "SPIRE CROSS-SECTION  |  ONLINE: %u/8  |  PARTY GOLD: %luG\n",
                          static_cast<unsigned>(onlineCount()),
                          static_cast<unsigned long>(totalPartyGold()));
    if (w > 0 && static_cast<size_t>(w) < bufSize) pos = static_cast<size_t>(w);

    uint8_t shown = 0;
    for (uint8_t i = 0; i < kMaxPlayerSeats; ++i) {
        const MasterSeatState& st = seats_[i];
        if (!st.active) continue;
        char loc[12];
        if (st.inDungeon) {
            std::snprintf(loc, sizeof(loc), "F%u-R%u",
                          static_cast<unsigned>(st.floorNum), static_cast<unsigned>(st.roomNum));
        } else {
            std::snprintf(loc, sizeof(loc), "TAVERN");
        }
        w = std::snprintf(buf + pos, bufSize - pos,
                          "S%u %-11.11s [%s] HP %u/%u %luG%s%s\n",
                          static_cast<unsigned>(st.seatId), st.heroName, loc,
                          static_cast<unsigned>(st.hp), static_cast<unsigned>(st.maxHp),
                          static_cast<unsigned long>(st.totalGold),
                          st.dunceCap ? " [DUNCE]" : "",
                          st.online ? "" : " (OFF)");
        if (w <= 0 || static_cast<size_t>(w) >= (bufSize - pos)) break;
        pos += static_cast<size_t>(w);
        ++shown;
    }

    if (shown == 0U) {
        std::snprintf(buf + pos, bufSize - pos,
                      "\nNo Player seats connected yet.\n"
                      "Connect Player handhelds to the same MQTT broker\n"
                      "or type 'SIMSEAT 1' in Serial CLI to test!");
    }
}

void MasterEngine::formatChronicleBody(char* buf, size_t bufSize) const {
    if (buf == nullptr || bufSize == 0U) return;
    buf[0] = '\0';
    size_t pos = 0;
    for (uint8_t i = 0; i < chronicleCount_; ++i) {
        const uint8_t idx = static_cast<uint8_t>(
            (chronicleHead_ + kChronicleMaxEntries - 1U - i) % kChronicleMaxEntries
        );
        const int w = std::snprintf(buf + pos, bufSize - pos, "%s- %s",
                                    (i == 0U) ? "" : "\n", chronicle_[idx]);
        if (w <= 0 || static_cast<size_t>(w) >= (bufSize - pos)) break;
        pos += static_cast<size_t>(w);
    }
}

}  // namespace sunkpint