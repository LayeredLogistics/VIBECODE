#include "SaveManager.h"

#include "StorageManager.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <esp_heap_caps.h>

namespace sunkpint {

namespace {

constexpr const char* kSaveDirPath     = "/saves";
constexpr const char* kHeroSavePath    = "/saves/hero_save.json";
constexpr size_t      kSaveJsonBufSize = 24576;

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

void writeGearItem(JsonObject obj, const GearItem& it) {
    obj["n"]  = it.name;
    obj["s"]  = static_cast<uint8_t>(it.slot);
    obj["c"]  = static_cast<uint8_t>(it.category);
    obj["r"]  = static_cast<uint8_t>(it.rarity);
    obj["st"] = static_cast<uint8_t>(it.setId);
    obj["rf"] = it.reforgeLevel;
    obj["d"]  = it.bonusDmg;
    obj["h"]  = it.bonusHp;
    obj["b"]  = it.bonusBlock;
    obj["x"]  = it.bonusD20;
    obj["l"]  = it.bonusTorch;
    obj["v"]  = it.goldValue;
}

GearItem readGearItem(JsonObjectConst obj) {
    GearItem it{};
    const char* name = obj["n"] | "";
    if (name[0] == '\0') return it;

    it.valid        = true;
    it.slot         = static_cast<EquipSlot>(static_cast<uint8_t>(obj["s"] | 0) % kEquipSlotCount);
    it.category     = static_cast<ItemCategory>(obj["c"] | 1);
    it.rarity       = static_cast<RarityTier>(obj["r"] | 0);
    it.setId        = static_cast<GearSetId>(obj["st"] | 0);
    it.reforgeLevel = obj["rf"] | 0;
    it.bonusDmg     = obj["d"] | 0;
    it.bonusHp      = obj["h"] | 0;
    it.bonusBlock   = obj["b"] | 0;
    it.bonusD20     = obj["x"] | 0;
    it.bonusTorch   = obj["l"] | 0;
    it.goldValue    = obj["v"] | 10;
    std::snprintf(it.name, sizeof(it.name), "%s", name);
    return it;
}

}  // namespace

bool SaveManager::save(StorageManager& storage, const HeroSaveSnapshot& snap) {
    storage.ensureDir(kSaveDirPath);

    PsramJsonAllocator alloc;
    JsonDocument doc(&alloc);

    doc["v"]   = kSaveSchemaVersion;
    doc["cls"] = snap.classId;
    doc["flr"] = snap.floorNum;
    doc["rm"]  = snap.roomNum;
    doc["trc"] = snap.torchFuel;
    doc["hp"]  = snap.heroHp;
    doc["whp"] = snap.heroWakeHp;

    doc["cg"]  = snap.carriedGold;
    doc["vg"]  = snap.vaultedGold;

    doc["bnt"] = snap.activeBounty;
    doc["bpr"] = snap.bountyProgress;
    doc["frg"] = snap.forgeBonusDmg;

    doc["trp"] = snap.trophies;
    doc["rdd"] = snap.reDiveDayStamp;
    doc["rdu"] = snap.reDiveUsedToday;
    doc["rdc"] = snap.inContinuedDive;
    doc["rdp"] = snap.reDiveDepth;
    doc["tdv"] = snap.trophyEarnedThisDive;

    // Goal 8.2 fields
    doc["scr"] = snap.scrap;
    doc["sat"] = snap.satchelTier;
    doc["trk"] = snap.trunkTier;
    doc["tab"] = snap.barTabDebt;
    doc["flt"] = static_cast<uint8_t>(snap.activeFlight);
    doc["bet"] = static_cast<uint8_t>(snap.activeBarBet);
    doc["whl"] = snap.wheelSpinDay;

    // Goal 8.5 fields
    doc["dcm"]  = snap.deadClassMask;
    doc["reno"] = snap.renovationMask;

    JsonObject stObj = doc["stats"].to<JsonObject>();
    stObj["runs"]  = snap.stats.totalRuns;
    stObj["kills"] = snap.stats.totalKills;
    stObj["boss"]  = snap.stats.totalBosses;
    stObj["gold"]  = snap.stats.totalGoldEarned;
    stObj["wakes"] = snap.stats.dreamResets;

    JsonArray cemArr = doc["cem"].to<JsonArray>();
    for (uint8_t i = 0; i < snap.cemeteryCount && i < kCemeteryMaxEntries; ++i) {
        const TombstoneEntry& e = snap.cemetery[i];
        if (!e.used) continue;
        JsonObject eo = cemArr.add<JsonObject>();
        eo["ci"] = e.classIdx;
        eo["fl"] = e.floorReached;
        eo["sk"] = e.strikesAtFall;
        eo["gk"] = e.greedKo;
        eo["cn"] = e.className;
        eo["ep"] = e.epitaph;
    }

    JsonArray qb = doc["qb"].to<JsonArray>();
    for (uint8_t i = 0; i < kQuickBeltSlots; ++i) qb.add(static_cast<uint8_t>(snap.quickBelt[i]));

    JsonArray dk = doc["dk"].to<JsonArray>();
    for (uint8_t i = 0; i < snap.runDeckCount && i < kMaxRunDeckSize; ++i) {
        if (snap.runDeckIds[i][0] != '\0') dk.add(snap.runDeckIds[i]);
    }

    JsonObject sh = doc["shame"].to<JsonObject>();
    sh["st"] = snap.shame.strikes;
    sh["be"] = snap.shame.blackEye;
    sh["dc"] = snap.shame.dunceCap;
    sh["su"] = snap.shame.shopSurchargePct;
    sh["ap"] = snap.shame.apPenalty;
    sh["sd"] = snap.shame.soulDebt;
    sh["hc"] = snap.shame.hasCurseCard;
    sh["ci"] = snap.shame.curseCardId;

    JsonArray eq = doc["eq"].to<JsonArray>();
    for (uint8_t i = 0; i < kEquipSlotCount; ++i) {
        if (!snap.equipped[i].valid) continue;
        JsonObject o = eq.add<JsonObject>();
        o["idx"] = i;
        writeGearItem(o, snap.equipped[i]);
    }

    JsonArray bag = doc["bag"].to<JsonArray>();
    for (uint8_t i = 0; i < snap.backpackCount && i < kBackpackCapacity; ++i) {
        if (snap.backpack[i].valid) writeGearItem(bag.add<JsonObject>(), snap.backpack[i]);
    }

    JsonArray lock = doc["lock"].to<JsonArray>();
    for (uint8_t i = 0; i < snap.footlockerCount && i < kFootlockerCap; ++i) {
        if (snap.footlocker[i].valid) writeGearItem(lock.add<JsonObject>(), snap.footlocker[i]);
    }

    char* buf = static_cast<char*>(heap_caps_malloc(kSaveJsonBufSize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (buf == nullptr) buf = static_cast<char*>(std::malloc(kSaveJsonBufSize));
    if (buf == nullptr) return false;

    const size_t written = serializeJson(doc, buf, kSaveJsonBufSize);
    bool ok = false;
    if (written > 0U && written < kSaveJsonBufSize) {
        ok = storage.writeTextFileAtomic(kHeroSavePath, buf, written);
    }
    std::free(buf);
    Serial.printf("[SAVE] Atomic save %s (%u B): cls=%s deadMask=0x%04X reno=0x%02X cem=%u\n",
                  ok ? "OK" : "FAIL", static_cast<unsigned>(written), snap.classId,
                  static_cast<unsigned>(snap.deadClassMask), static_cast<unsigned>(snap.renovationMask),
                  static_cast<unsigned>(snap.cemeteryCount));
    return ok;
}

bool SaveManager::load(StorageManager& storage, HeroSaveSnapshot& outSnap) {
    if (!storage.exists(kHeroSavePath)) return false;

    char* buf = static_cast<char*>(heap_caps_malloc(kSaveJsonBufSize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (buf == nullptr) buf = static_cast<char*>(std::malloc(kSaveJsonBufSize));
    if (buf == nullptr) return false;

    const size_t readLen = storage.readTextFile(kHeroSavePath, buf, kSaveJsonBufSize);
    if (readLen == 0U) { std::free(buf); return false; }

    PsramJsonAllocator alloc;
    JsonDocument doc(&alloc);
    const DeserializationError err = deserializeJson(doc, buf, readLen);
    std::free(buf);
    if (err) { Serial.printf("[SAVE] hero_save.json parse error: %s\n", err.c_str()); return false; }

    const uint8_t ver = doc["v"] | 0;
    if (ver != kSaveSchemaVersion) return false;

    std::memset(&outSnap, 0, sizeof(HeroSaveSnapshot));
    outSnap.version              = ver;
    std::snprintf(outSnap.classId, sizeof(outSnap.classId), "%s", doc["cls"] | "keg_knight");
    outSnap.floorNum             = doc["flr"] | 1;
    outSnap.roomNum              = doc["rm"]  | 1;
    outSnap.torchFuel            = doc["trc"] | 6;
    outSnap.heroHp               = doc["hp"]  | 24;
    outSnap.heroWakeHp           = doc["whp"] | 0;
    outSnap.carriedGold          = doc["cg"]  | 50;
    outSnap.vaultedGold          = doc["vg"]  | 0;
    outSnap.activeBounty         = doc["bnt"] | -1;
    outSnap.bountyProgress       = doc["bpr"] | 0;
    outSnap.forgeBonusDmg        = doc["frg"] | 0;
    outSnap.trophies             = doc["trp"] | 0;
    outSnap.reDiveDayStamp       = doc["rdd"] | 0UL;
    outSnap.reDiveUsedToday      = doc["rdu"] | false;
    outSnap.inContinuedDive      = doc["rdc"] | false;
    outSnap.reDiveDepth          = doc["rdp"] | 0;
    outSnap.trophyEarnedThisDive = doc["tdv"] | false;

    outSnap.scrap        = doc["scr"] | 0;
    outSnap.satchelTier  = doc["sat"] | 0;
    outSnap.trunkTier    = doc["trk"] | 0;
    outSnap.barTabDebt   = doc["tab"] | 0;
    outSnap.activeFlight = static_cast<DrinkFlight>(doc["flt"] | 0);
    outSnap.activeBarBet = static_cast<BarBetKind>(doc["bet"] | 0);
    outSnap.wheelSpinDay = doc["whl"] | 0UL;

    outSnap.deadClassMask  = doc["dcm"]  | 0;
    outSnap.renovationMask = doc["reno"] | 0;

    JsonObjectConst stObj = doc["stats"];
    if (!stObj.isNull()) {
        outSnap.stats.totalRuns       = stObj["runs"]  | 0;
        outSnap.stats.totalKills      = stObj["kills"] | 0;
        outSnap.stats.totalBosses     = stObj["boss"]  | 0;
        outSnap.stats.totalGoldEarned = stObj["gold"]  | 0UL;
        outSnap.stats.dreamResets     = stObj["wakes"] | 0;
    }

    for (JsonObjectConst eo : doc["cem"].as<JsonArrayConst>()) {
        if (outSnap.cemeteryCount >= kCemeteryMaxEntries) break;
        const char* ep = eo["ep"] | "";
        if (ep[0] == '\0') continue;
        TombstoneEntry& entry = outSnap.cemetery[outSnap.cemeteryCount++];
        entry.used          = true;
        entry.classIdx      = eo["ci"] | 0;
        entry.floorReached  = eo["fl"] | 1;
        entry.strikesAtFall = eo["sk"] | kMaxStrikeOutCount;
        entry.greedKo       = eo["gk"] | false;
        std::snprintf(entry.className, sizeof(entry.className), "%s", eo["cn"] | "Hero");
        std::snprintf(entry.epitaph, sizeof(entry.epitaph), "%s", ep);
    }

    uint8_t qi = 0;
    for (JsonVariantConst v : doc["qb"].as<JsonArrayConst>()) {
        if (qi >= kQuickBeltSlots) break;
        outSnap.quickBelt[qi++] = static_cast<QuickItemKind>(v | 0);
    }

    for (JsonVariantConst v : doc["dk"].as<JsonArrayConst>()) {
        if (outSnap.runDeckCount >= kMaxRunDeckSize) break;
        const char* id = v | "";
        if (id[0] != '\0') std::snprintf(outSnap.runDeckIds[outSnap.runDeckCount++], 24, "%s", id);
    }

    JsonObjectConst sh = doc["shame"];
    if (!sh.isNull()) {
        outSnap.shame.strikes          = sh["st"] | 0;
        outSnap.shame.blackEye         = sh["be"] | false;
        outSnap.shame.dunceCap         = sh["dc"] | false;
        outSnap.shame.shopSurchargePct = sh["su"] | 0;
        outSnap.shame.apPenalty        = sh["ap"] | 0;
        outSnap.shame.soulDebt         = sh["sd"] | 0;
        outSnap.shame.hasCurseCard     = sh["hc"] | false;
        std::snprintf(outSnap.shame.curseCardId, sizeof(outSnap.shame.curseCardId), "%s", sh["ci"] | "");
    }

    for (JsonObjectConst o : doc["eq"].as<JsonArrayConst>()) {
        const uint8_t idx = o["idx"] | 255;
        if (idx < kEquipSlotCount) outSnap.equipped[idx] = readGearItem(o);
    }
    for (JsonObjectConst o : doc["bag"].as<JsonArrayConst>()) {
        if (outSnap.backpackCount >= kBackpackCapacity) break;
        const GearItem it = readGearItem(o);
        if (it.valid) outSnap.backpack[outSnap.backpackCount++] = it;
    }
    for (JsonObjectConst o : doc["lock"].as<JsonArrayConst>()) {
        if (outSnap.footlockerCount >= kFootlockerCap) break;
        const GearItem it = readGearItem(o);
        if (it.valid) outSnap.footlocker[outSnap.footlockerCount++] = it;
    }
    return true;
}

bool SaveManager::wipe(StorageManager& storage) {
    storage.ensureDir(kSaveDirPath);
    constexpr const char kWipedJson[] = "{\"v\":0}";
    const bool ok = storage.writeTextFileAtomic(kHeroSavePath, kWipedJson, std::strlen(kWipedJson));
    Serial.printf("[SAVE] Wipe hero_save.json -> %s\n", ok ? "OK" : "FAIL");
    return ok;
}

}  // namespace sunkpint