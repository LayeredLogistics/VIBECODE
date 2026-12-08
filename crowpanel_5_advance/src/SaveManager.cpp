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
constexpr size_t      kSaveJsonBufSize = 16384;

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
    obj["n"] = it.name;
    obj["s"] = static_cast<uint8_t>(it.slot);
    obj["c"] = static_cast<uint8_t>(it.category);
    obj["r"] = static_cast<uint8_t>(it.rarity);
    obj["d"] = it.bonusDmg;
    obj["h"] = it.bonusHp;
    obj["b"] = it.bonusBlock;
    obj["x"] = it.bonusD20;
    obj["l"] = it.bonusTorch;
    obj["v"] = it.goldValue;
}

GearItem readGearItem(JsonObjectConst obj) {
    GearItem it{};
    const char* name = obj["n"] | "";
    if (name[0] == '\0') return it;

    it.valid      = true;
    it.slot       = static_cast<EquipSlot>(static_cast<uint8_t>(obj["s"] | 0) % kEquipSlotCount);
    it.category   = static_cast<ItemCategory>(obj["c"] | 1);
    it.rarity     = static_cast<RarityTier>(obj["r"] | 0);
    it.bonusDmg   = obj["d"] | 0;
    it.bonusHp    = obj["h"] | 0;
    it.bonusBlock = obj["b"] | 0;
    it.bonusD20   = obj["x"] | 0;
    it.bonusTorch = obj["l"] | 0;
    it.goldValue  = obj["v"] | 10;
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
        if (!snap.backpack[i].valid) continue;
        writeGearItem(bag.add<JsonObject>(), snap.backpack[i]);
    }

    JsonArray lock = doc["lock"].to<JsonArray>();
    for (uint8_t i = 0; i < snap.footlockerCount && i < kFootlockerCap; ++i) {
        if (!snap.footlocker[i].valid) continue;
        writeGearItem(lock.add<JsonObject>(), snap.footlocker[i]);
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

    if (ok) {
        Serial.printf("[SAVE] Atomic save OK (%u bytes): cls=%s F%u-R%u %luG/%luG bag=%u lock=%u trp=%u\n",
                      static_cast<unsigned>(written), snap.classId,
                      static_cast<unsigned>(snap.floorNum), static_cast<unsigned>(snap.roomNum),
                      static_cast<unsigned long>(snap.carriedGold),
                      static_cast<unsigned long>(snap.vaultedGold),
                      static_cast<unsigned>(snap.backpackCount),
                      static_cast<unsigned>(snap.footlockerCount),
                      static_cast<unsigned>(snap.trophies));
    } else {
        Serial.println("[SAVE] Atomic save FAILED");
    }
    return ok;
}

bool SaveManager::load(StorageManager& storage, HeroSaveSnapshot& outSnap) {
    if (!storage.exists(kHeroSavePath)) return false;

    char* buf = static_cast<char*>(heap_caps_malloc(kSaveJsonBufSize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (buf == nullptr) buf = static_cast<char*>(std::malloc(kSaveJsonBufSize));
    if (buf == nullptr) return false;

    const size_t readLen = storage.readTextFile(kHeroSavePath, buf, kSaveJsonBufSize);
    if (readLen == 0U) {
        std::free(buf);
        return false;
    }

    PsramJsonAllocator alloc;
    JsonDocument doc(&alloc);
    const DeserializationError err = deserializeJson(doc, buf, readLen);
    std::free(buf);
    if (err) {
        Serial.printf("[SAVE] hero_save.json parse error: %s\n", err.c_str());
        return false;
    }

    const uint8_t ver = doc["v"] | 0;
    if (ver != kSaveSchemaVersion) {
        return false;
    }

    // Zero in-place in PSRAM (never construct a ~7.5 KB HeroSaveSnapshot temporary on the stack)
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
        if (idx < kEquipSlotCount) {
            outSnap.equipped[idx] = readGearItem(o);
        }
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

    Serial.printf("[SAVE] Restored hero_save.json: cls=%s F%u-R%u %luG/%luG bag=%u lock=%u strikes=%u trp=%u\n",
                  outSnap.classId, static_cast<unsigned>(outSnap.floorNum),
                  static_cast<unsigned>(outSnap.roomNum),
                  static_cast<unsigned long>(outSnap.carriedGold),
                  static_cast<unsigned long>(outSnap.vaultedGold),
                  static_cast<unsigned>(outSnap.backpackCount),
                  static_cast<unsigned>(outSnap.footlockerCount),
                  static_cast<unsigned>(outSnap.shame.strikes),
                  static_cast<unsigned>(outSnap.trophies));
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