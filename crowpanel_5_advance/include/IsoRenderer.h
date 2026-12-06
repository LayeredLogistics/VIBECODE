#pragma once

#include <cstdint>
#include <lvgl.h>

namespace sunkpint {

struct MonsterDef;

constexpr uint8_t    kIsoCols        = 5;
constexpr uint8_t    kIsoRows        = 4;
constexpr uint8_t    kIsoMaxEntities = 8;

// Fits cleanly inside UiShell::stageContainer() (536x236 minus 2px iron border on each side)
constexpr lv_coord_t kIsoCanvasW     = 532;
constexpr lv_coord_t kIsoCanvasH     = 232;

enum class IsoTileType : uint8_t {
    kFloor       = 0,
    kWall        = 1,
    kDoorClosed  = 2,
    kDoorOpen    = 3,
    kChestClosed = 4,
    kChestOpen   = 5,
    kTrap        = 6,
    kWetFloor    = 7,
    kPit         = 8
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
    kAlly    = 4
};

struct IsoEntity {
    IsoEntityKind kind      = IsoEntityKind::kNone;
    uint8_t       col       = 0;
    uint8_t       row       = 0;
    uint16_t      hp        = 10;
    uint16_t      maxHp     = 10;
    uint32_t      accentHex = 0x4DA3FF;
    bool          dunceCap  = false;
    bool          alive     = true;
    char          name[24]  = "";
};

struct IsoRoomState {
    uint8_t       floorNum    = 1;
    uint8_t       roomNum     = 1;
    uint8_t       torchRadius = 2;  // Manhattan radius for bright torchlight
    int8_t        selectedCol = -1;
    int8_t        selectedRow = -1;
    uint8_t       entityCount = 0;

    IsoTileType   tiles[kIsoRows][kIsoCols];
    IsoVisibility vis[kIsoRows][kIsoCols];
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

    // Allocates a 532x232 RGB565 framebuffer in PSRAM and mounts an lv_canvas on parent.
    bool init(lv_obj_t* parent, IsoTileTapCallback onTileTap, void* userData);
    void shutdown();

    bool isReady() const;
    void setVisible(bool visible);
    bool isVisible() const;

    // Re-rasterizes the full 2.5D room into the PSRAM canvas and invalidates LVGL.
    void render(const IsoRoomState& room);

    // Coordinate conversion between canvas-local pixels and 5x4 isometric grid cells.
    static bool screenToTile(lv_coord_t localX, lv_coord_t localY, uint8_t& outCol, uint8_t& outRow);
    static void tileToScreen(uint8_t col, uint8_t row, int32_t& outCx, int32_t& outCy);

    // Fog-of-war and starter cellar room helpers.
    static void resetRoom(IsoRoomState& room);
    static void clearHighlights(IsoRoomState& room);
    static void updateFogOfWar(IsoRoomState& room, uint8_t originCol, uint8_t originRow);
    static void buildCellarDemoRoom(IsoRoomState& room,
                                    const char* heroName,
                                    uint16_t heroHp,
                                    const MonsterDef* mobA,
                                    const MonsterDef* mobB);

    static const char* tileTypeName(IsoTileType type);
    static int8_t findEntityAt(const IsoRoomState& room, uint8_t col, uint8_t row);

private:
    void clearBuffer(lv_color_t color);
    void putPixel(int32_t x, int32_t y, lv_color_t color);
    void fillRect(int32_t x, int32_t y, int32_t w, int32_t h, lv_color_t color);
    void drawLine(int32_t x0, int32_t y0, int32_t x1, int32_t y1, lv_color_t color);
    void fillCircle(int32_t cx, int32_t cy, int32_t radius, lv_color_t color);
    void fillDiamond(int32_t cx, int32_t cy, int32_t halfW, int32_t halfH, lv_color_t color);
    void drawDiamondOutline(int32_t cx, int32_t cy, int32_t halfW, int32_t halfH, lv_color_t color);
    void fillIsoExtrusion(int32_t cx, int32_t cy, int32_t halfW, int32_t halfH,
                          int32_t depth, lv_color_t leftColor, lv_color_t rightColor);

    void drawTile(const IsoRoomState& room, uint8_t col, uint8_t row);
    void drawTileProp(IsoTileType type, IsoVisibility vis, int32_t cx, int32_t cy);
    void drawEntity(const IsoEntity& entity, IsoVisibility vis);

    static lv_color_t shadeForVisibility(lv_color_t base, IsoVisibility vis);
    static void onCanvasClicked(lv_event_t* e);

    lv_obj_t*          canvas_;
    lv_color_t*        canvasBuf_;
    IsoTileTapCallback onTileTap_;
    void*              userData_;
    bool               ready_;
};

}  // namespace sunkpint