#pragma once

#include <cstdint>
#include <lvgl.h>

namespace sunkpint {

struct MonsterDef;

constexpr uint8_t    kIsoCols        = 7;
constexpr uint8_t    kIsoRows        = 6;
constexpr uint8_t    kIsoMaxEntities = 8;

constexpr lv_coord_t kIsoCanvasW     = 792;
constexpr lv_coord_t kIsoCanvasH     = 308;

constexpr uint8_t kStatusTipsy    = (1U << 0);
constexpr uint8_t kStatusBurning  = (1U << 1);
constexpr uint8_t kStatusPoisoned = (1U << 2);
constexpr uint8_t kStatusStunned  = (1U << 3);
constexpr uint8_t kStatusMarked   = (1U << 4);

enum class HeroSpriteStyle : uint8_t {
    kKegKnight        = 0,
    kHexSlinger       = 1,
    kBackAlleyBastard = 2,
    kPlagueBarber     = 3,
    kTaxCollector     = 4,
    kBarrelMancer     = 5,
    kDoomBard         = 6,
    kFeralJanitor     = 7
};

enum class IsoTileType : uint8_t {
    kFloor           = 0,
    kWall            = 1,   // Architectural Stone Pillar
    kDoorClosed      = 2,   // Descending Stone Steps (Sealed/Guard)
    kDoorOpen        = 3,   // Descending Stone Steps (Open)
    kChestClosed     = 4,
    kChestOpen       = 5,
    kTrap            = 6,
    kWetFloor        = 7,
    kPit             = 8,   // Deep Chasm / Hole
    kAleStop         = 9,
    kExplosiveKeg    = 10,
    kCrackedWall     = 11,
    kScorched        = 12,
    kDebris          = 13,
    kShadyFence      = 14,
    kScenery         = 15,
    kWater           = 16,  // Water pool
    kSecretFlagstone = 17,  // Cracked flagstone secret
    kSecretRugGrate  = 18,  // Suspicious rug/grate secret
    kSecretRunePlate = 19   // Rune pressure plate secret
};

enum class IsoVisibility : uint8_t {
    kUnseen   = 0,
    kShrouded = 1,
    kLit      = 2
};

enum class IsoHighlight : uint8_t {
    kNone     = 0,
    kSelected = 1,
    kMove     = 2,
    kAttack   = 3,
    kHazard   = 4
};

enum class IsoEntityKind : uint8_t {
    kNone    = 0,
    kHero    = 1,
    kMonster = 2,
    kBoss    = 3,
    kAlly    = 4,
    kCat     = 5
};

enum class EnemyIntent : uint8_t {
    kNone   = 0,
    kAttack = 1,
    kCharge = 2,
    kHeal   = 3,
    kPoison = 4,
    kSummon = 5
};

struct IsoEntity {
    IsoEntityKind   kind        = IsoEntityKind::kNone;
    HeroSpriteStyle heroStyle   = HeroSpriteStyle::kKegKnight;
    uint8_t         col         = 0;
    uint8_t         row         = 0;
    uint16_t        hp          = 10;
    uint16_t        maxHp       = 10;
    uint32_t        accentHex   = 0x4DA3FF;
    uint8_t         statusMask  = 0;
    EnemyIntent     intent      = EnemyIntent::kNone;
    uint8_t         intentVal   = 0;
    bool            dunceCap    = false;
    bool            alive       = true;
    char            name[24]    = "";
};

struct IsoRoomState {
    uint8_t       floorNum      = 1;
    uint8_t       roomNum       = 1;
    uint8_t       torchRadius   = 2;
    int8_t        selectedCol   = -1;
    int8_t        selectedRow   = -1;
    uint8_t       entityCount   = 0;
    bool          sceneryTapped = false;
    bool          fenceUsed     = false;
    bool          catAdopted    = false;

    IsoTileType   tiles[kIsoRows][kIsoCols];
    IsoVisibility vis[kIsoRows][kIsoCols];
    bool          explored[kIsoRows][kIsoCols];
    IsoHighlight  highlights[kIsoRows][kIsoCols];
    IsoEntity     entities[kIsoMaxEntities];
};

using IsoTileTapCallback = void (*)(uint8_t col, uint8_t row, void* userData);

class IsoRenderer {
public:
    IsoRenderer();
    ~IsoRenderer();

    IsoRenderer(const IsoRenderer&) = delete;
    IsoRenderer& operator=(const IsoRenderer&) = delete;

    bool init(lv_obj_t* parent, IsoTileTapCallback onTileTap, void* userData);
    void shutdown();

    bool isReady() const;
    void setVisible(bool visible);
    bool isVisible() const;

    void setPanOffset(int32_t panX, int32_t panY);
    void resetPanOffset();
    void updateCameraFollow(const IsoRoomState& room);

    void render(const IsoRoomState& room);
    void showPopup(uint8_t col, uint8_t row, const char* text, uint32_t colorHex);
    void triggerShake();

    static HeroSpriteStyle spriteStyleFromClassId(const char* classId);
    bool screenToTile(lv_coord_t localX, lv_coord_t localY, uint8_t& outCol, uint8_t& outRow) const;
    void tileToScreen(uint8_t col, uint8_t row, int32_t& outCx, int32_t& outCy) const;

    static void resetRoom(IsoRoomState& room);
    static void clearHighlights(IsoRoomState& room);
    static void updateFogOfWar(IsoRoomState& room, uint8_t originCol, uint8_t originRow);
    static void buildCellarDemoRoom(IsoRoomState& room,
                                    const char* heroName,
                                    uint16_t heroHp,
                                    const MonsterDef* mobA,
                                    const MonsterDef* mobB);

    static const char* tileTypeName(IsoTileType type);
    static const char* intentName(EnemyIntent intent);
    static int8_t findEntityAt(const IsoRoomState& room, uint8_t col, uint8_t row);

private:
    void clearBuffer(lv_color_t color);
    void applyRadialTorchGlow(const IsoRoomState& room);
    void applyBiomeVignette(uint8_t floorNum);
    void putPixel(int32_t x, int32_t y, lv_color_t color);
    void fillRect(int32_t x, int32_t y, int32_t w, int32_t h, lv_color_t color);
    void drawLine(int32_t x0, int32_t y0, int32_t x1, int32_t y1, lv_color_t color);
    void fillCircle(int32_t cx, int32_t cy, int32_t radius, lv_color_t color);
    void fillDiamond(int32_t cx, int32_t cy, int32_t halfW, int32_t halfH, lv_color_t color);
    void drawDiamondOutline(int32_t cx, int32_t cy, int32_t halfW, int32_t halfH, lv_color_t color);
    void fillIsoExtrusion(int32_t cx, int32_t cy, int32_t halfW, int32_t halfH,
                          int32_t depth, lv_color_t leftColor, lv_color_t rightColor);

    void drawTile(const IsoRoomState& room, uint8_t col, uint8_t row);
    void drawTileProp(IsoTileType type, bool isExplored, int32_t cx, int32_t cy);
    void drawFriendlySprite(const IsoEntity& entity, int32_t cx, int32_t cy);
    void drawFoeSprite(const IsoEntity& entity, int32_t cx, int32_t cy);
    void drawEntity(const IsoEntity& entity, IsoVisibility vis);
    void syncNameplates(const IsoRoomState& room);

    static lv_color_t shadeForMemory(lv_color_t base, IsoVisibility vis, bool isExplored);
    static void onCanvasEvent(lv_event_t* e);
    static void execShakeX(void* var, int32_t val);
    static void execPopupY(void* var, int32_t val);
    static void execPopupOpa(void* var, int32_t val);
    static void onPopupDone(lv_anim_t* anim);

    static constexpr uint8_t kMaxNameplates = 6;

    lv_obj_t*          canvas_;
    lv_obj_t*          popupLabel_;
    lv_obj_t*          nameplateLbl_[kMaxNameplates];
    lv_color_t*        canvasBuf_;
    IsoTileTapCallback onTileTap_;
    void*              userData_;
    int32_t            camOffsetX_;
    int32_t            camOffsetY_;
    int32_t            panOffsetX_;
    int32_t            panOffsetY_;
    int32_t            dragLastX_;
    int32_t            dragLastY_;
    bool               dragging_;
    bool               dragMoved_;
    bool               ready_;
};

}  // namespace sunkpint