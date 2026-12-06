#include "IsoRenderer.h"

#include "GameData.h"
#include "UiTheme.h"

#include <Arduino.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace sunkpint {

namespace {

constexpr int32_t kTileHalfW  = 48;
constexpr int32_t kTileHalfH  = 21;
constexpr int32_t kTileDepth  = 10;
constexpr int32_t kWallRise   = 16;
constexpr int32_t kOriginX    = 242;
constexpr int32_t kOriginY    = 46;

constexpr uint32_t kBgHex          = 0x0B090F;
constexpr uint32_t kStoneLightHex  = 0x353145;
constexpr uint32_t kStoneDarkHex   = 0x2C283A;
constexpr uint32_t kStoneLeftHex   = 0x201C2B;
constexpr uint32_t kStoneRightHex  = 0x16131E;
constexpr uint32_t kWallTopHex     = 0x4C465F;
constexpr uint32_t kWallLeftHex    = 0x342F44;
constexpr uint32_t kWallRightHex   = 0x231F30;
constexpr uint32_t kPitHex         = 0x08060C;
constexpr uint32_t kUnseenHex      = 0x100D17;

void copyStr(char* dst, size_t dstSize, const char* src) {
    if (dst == nullptr || dstSize == 0U) {
        return;
    }
    if (src == nullptr) {
        dst[0] = '\0';
        return;
    }
    std::snprintf(dst, dstSize, "%s", src);
}

}  // namespace

IsoRenderer::IsoRenderer()
    : canvas_(nullptr),
      canvasBuf_(nullptr),
      onTileTap_(nullptr),
      userData_(nullptr),
      ready_(false) {}

IsoRenderer::~IsoRenderer() {
    shutdown();
}

bool IsoRenderer::init(lv_obj_t* parent, IsoTileTapCallback onTileTap, void* userData) {
    shutdown();
    if (parent == nullptr) {
        return false;
    }

    const size_t bufBytes = LV_CANVAS_BUF_SIZE_TRUE_COLOR(kIsoCanvasW, kIsoCanvasH);
    canvasBuf_ = static_cast<lv_color_t*>(ps_malloc(bufBytes));
    if (canvasBuf_ == nullptr) {
        Serial.printf("[ISO] ERROR: Failed to allocate %u B canvas in PSRAM.\n",
                      static_cast<unsigned>(bufBytes));
        return false;
    }

    onTileTap_ = onTileTap;
    userData_  = userData;

    canvas_ = lv_canvas_create(parent);
    lv_canvas_set_buffer(canvas_, canvasBuf_, kIsoCanvasW, kIsoCanvasH, LV_IMG_CF_TRUE_COLOR);
    lv_obj_center(canvas_);
    lv_obj_add_flag(canvas_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(canvas_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(canvas_, onCanvasClicked, LV_EVENT_CLICKED, this);

    clearBuffer(lv_color_hex(kBgHex));
    lv_obj_add_flag(canvas_, LV_OBJ_FLAG_HIDDEN);

    ready_ = true;
    Serial.printf("[ISO] Initialized %dx%d RGB565 PSRAM canvas (%u KB)\n",
                  static_cast<int>(kIsoCanvasW),
                  static_cast<int>(kIsoCanvasH),
                  static_cast<unsigned>(bufBytes / 1024U));
    return true;
}

void IsoRenderer::shutdown() {
    if (canvas_ != nullptr) {
        lv_obj_del(canvas_);
        canvas_ = nullptr;
    }
    if (canvasBuf_ != nullptr) {
        std::free(canvasBuf_);
        canvasBuf_ = nullptr;
    }
    onTileTap_ = nullptr;
    userData_  = nullptr;
    ready_     = false;
}

bool IsoRenderer::isReady() const {
    return ready_;
}

void IsoRenderer::setVisible(bool visible) {
    if (!ready_ || canvas_ == nullptr) {
        return;
    }
    if (visible) {
        lv_obj_clear_flag(canvas_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(canvas_);
    } else {
        lv_obj_add_flag(canvas_, LV_OBJ_FLAG_HIDDEN);
    }
}

bool IsoRenderer::isVisible() const {
    return ready_ && canvas_ != nullptr && !lv_obj_has_flag(canvas_, LV_OBJ_FLAG_HIDDEN);
}

void IsoRenderer::render(const IsoRoomState& room) {
    if (!ready_ || canvasBuf_ == nullptr || canvas_ == nullptr) {
        return;
    }

    clearBuffer(lv_color_hex(kBgHex));

    // Painter's order: back-to-front by (row, col)
    for (uint8_t row = 0; row < kIsoRows; ++row) {
        for (uint8_t col = 0; col < kIsoCols; ++col) {
            drawTile(room, col, row);

            const int8_t entIdx = findEntityAt(room, col, row);
            if (entIdx >= 0) {
                drawEntity(room.entities[entIdx], room.vis[row][col]);
            }
        }
    }

    lv_obj_invalidate(canvas_);
}

bool IsoRenderer::screenToTile(lv_coord_t localX, lv_coord_t localY, uint8_t& outCol, uint8_t& outRow) {
    const float fx   = static_cast<float>(localX - kOriginX) / static_cast<float>(kTileHalfW);
    const float fy   = static_cast<float>(localY - kOriginY) / static_cast<float>(kTileHalfH);
    const float fCol = 0.5f * (fx + fy);
    const float fRow = 0.5f * (fy - fx);

    const int32_t col = static_cast<int32_t>(std::floor(fCol + 0.5f));
    const int32_t row = static_cast<int32_t>(std::floor(fRow + 0.5f));
    if (col < 0 || col >= kIsoCols || row < 0 || row >= kIsoRows) {
        return false;
    }

    outCol = static_cast<uint8_t>(col);
    outRow = static_cast<uint8_t>(row);
    return true;
}

void IsoRenderer::tileToScreen(uint8_t col, uint8_t row, int32_t& outCx, int32_t& outCy) {
    outCx = kOriginX + (static_cast<int32_t>(col) - static_cast<int32_t>(row)) * kTileHalfW;
    outCy = kOriginY + (static_cast<int32_t>(col) + static_cast<int32_t>(row)) * kTileHalfH;
}

void IsoRenderer::resetRoom(IsoRoomState& room) {
    room.floorNum    = 1;
    room.roomNum     = 1;
    room.torchRadius = 2;
    room.selectedCol = -1;
    room.selectedRow = -1;
    room.entityCount = 0;

    for (uint8_t r = 0; r < kIsoRows; ++r) {
        for (uint8_t c = 0; c < kIsoCols; ++c) {
            room.tiles[r][c]      = IsoTileType::kFloor;
            room.vis[r][c]        = IsoVisibility::kUnseen;
            room.highlights[r][c] = IsoHighlight::kNone;
        }
    }
    for (uint8_t i = 0; i < kIsoMaxEntities; ++i) {
        room.entities[i] = IsoEntity{};
    }
}

void IsoRenderer::clearHighlights(IsoRoomState& room) {
    for (uint8_t r = 0; r < kIsoRows; ++r) {
        for (uint8_t c = 0; c < kIsoCols; ++c) {
            room.highlights[r][c] = IsoHighlight::kNone;
        }
    }
}

void IsoRenderer::updateFogOfWar(IsoRoomState& room, uint8_t originCol, uint8_t originRow) {
    for (uint8_t r = 0; r < kIsoRows; ++r) {
        for (uint8_t c = 0; c < kIsoCols; ++c) {
            const int32_t dist = std::abs(static_cast<int32_t>(c) - static_cast<int32_t>(originCol)) +
                                 std::abs(static_cast<int32_t>(r) - static_cast<int32_t>(originRow));
            if (dist <= static_cast<int32_t>(room.torchRadius)) {
                room.vis[r][c] = IsoVisibility::kLit;
            } else if (dist == static_cast<int32_t>(room.torchRadius) + 1) {
                if (room.vis[r][c] != IsoVisibility::kShrouded) {
                    room.vis[r][c] = IsoVisibility::kShrouded;
                }
            } else if (room.vis[r][c] == IsoVisibility::kLit) {
                room.vis[r][c] = IsoVisibility::kShrouded;
            }
        }
    }
}

void IsoRenderer::buildCellarDemoRoom(IsoRoomState& room,
                                      const char* heroName,
                                      uint16_t heroHp,
                                      const MonsterDef* mobA,
                                      const MonsterDef* mobB) {
    resetRoom(room);

    room.tiles[0][2] = IsoTileType::kWall;
    room.tiles[2][1] = IsoTileType::kWall;
    room.tiles[0][4] = IsoTileType::kChestClosed;
    room.tiles[1][4] = IsoTileType::kDoorClosed;
    room.tiles[2][2] = IsoTileType::kTrap;
    room.tiles[2][3] = IsoTileType::kWetFloor;
    room.tiles[3][0] = IsoTileType::kPit;

    IsoEntity& hero = room.entities[room.entityCount++];
    hero.kind       = IsoEntityKind::kHero;
    hero.col        = 0;
    hero.row        = 1;
    hero.hp         = (heroHp > 0U) ? heroHp : 24U;
    hero.maxHp      = hero.hp;
    hero.accentHex  = UiColors::kArcane;
    hero.alive      = true;
    copyStr(hero.name, sizeof(hero.name), (heroName != nullptr && heroName[0] != '\0') ? heroName : "Hero");

    IsoEntity& foe1 = room.entities[room.entityCount++];
    foe1.kind       = (mobA != nullptr && mobA->isBoss) ? IsoEntityKind::kBoss : IsoEntityKind::kMonster;
    foe1.col        = 3;
    foe1.row        = 1;
    foe1.hp         = (mobA != nullptr) ? mobA->maxHp : 15U;
    foe1.maxHp      = foe1.hp;
    foe1.accentHex  = UiColors::kCrimson;
    foe1.alive      = true;
    copyStr(foe1.name, sizeof(foe1.name), (mobA != nullptr) ? mobA->name : "Goblin Bouncer");

    IsoEntity& foe2 = room.entities[room.entityCount++];
    foe2.kind       = (mobB != nullptr && mobB->isBoss) ? IsoEntityKind::kBoss : IsoEntityKind::kMonster;
    foe2.col        = 3;
    foe2.row        = 3;
    foe2.hp         = (mobB != nullptr) ? mobB->maxHp : 18U;
    foe2.maxHp      = foe2.hp;
    foe2.accentHex  = (foe2.kind == IsoEntityKind::kBoss) ? UiColors::kViolet : 0xD97724;
    foe2.alive      = true;
    copyStr(foe2.name, sizeof(foe2.name), (mobB != nullptr) ? mobB->name : "Mimic Keg");

    updateFogOfWar(room, hero.col, hero.row);
}

const char* IsoRenderer::tileTypeName(IsoTileType type) {
    switch (type) {
        case IsoTileType::kWall:        return "Stone Pillar";
        case IsoTileType::kDoorClosed:  return "Cellar Door (Closed)";
        case IsoTileType::kDoorOpen:    return "Cellar Door (Open)";
        case IsoTileType::kChestClosed: return "Loot Chest (Sealed)";
        case IsoTileType::kChestOpen:   return "Loot Chest (Looted)";
        case IsoTileType::kTrap:        return "Spike Pressure Plate";
        case IsoTileType::kWetFloor:    return "Slick Ale Spill";
        case IsoTileType::kPit:         return "Bottomless Sump Pit";
        case IsoTileType::kFloor:
        default:                        return "Cellar Flagstone";
    }
}

int8_t IsoRenderer::findEntityAt(const IsoRoomState& room, uint8_t col, uint8_t row) {
    for (uint8_t i = 0; i < room.entityCount && i < kIsoMaxEntities; ++i) {
        if (room.entities[i].alive && room.entities[i].col == col && room.entities[i].row == row) {
            return static_cast<int8_t>(i);
        }
    }
    return -1;
}

void IsoRenderer::clearBuffer(lv_color_t color) {
    const size_t total = static_cast<size_t>(kIsoCanvasW) * static_cast<size_t>(kIsoCanvasH);
    std::fill(canvasBuf_, canvasBuf_ + total, color);
}

void IsoRenderer::putPixel(int32_t x, int32_t y, lv_color_t color) {
    if (x < 0 || x >= kIsoCanvasW || y < 0 || y >= kIsoCanvasH) {
        return;
    }
    canvasBuf_[y * kIsoCanvasW + x] = color;
}

void IsoRenderer::fillRect(int32_t x, int32_t y, int32_t w, int32_t h, lv_color_t color) {
    const int32_t x0 = std::max<int32_t>(0, x);
    const int32_t y0 = std::max<int32_t>(0, y);
    const int32_t x1 = std::min<int32_t>(kIsoCanvasW - 1, x + w - 1);
    const int32_t y1 = std::min<int32_t>(kIsoCanvasH - 1, y + h - 1);
    for (int32_t py = y0; py <= y1; ++py) {
        lv_color_t* rowPtr = canvasBuf_ + py * kIsoCanvasW;
        for (int32_t px = x0; px <= x1; ++px) {
            rowPtr[px] = color;
        }
    }
}

void IsoRenderer::drawLine(int32_t x0, int32_t y0, int32_t x1, int32_t y1, lv_color_t color) {
    const int32_t dx = std::abs(x1 - x0);
    const int32_t sx = (x0 < x1) ? 1 : -1;
    const int32_t dy = -std::abs(y1 - y0);
    const int32_t sy = (y0 < y1) ? 1 : -1;
    int32_t err      = dx + dy;

    while (true) {
        putPixel(x0, y0, color);
        if (x0 == x1 && y0 == y1) {
            break;
        }
        const int32_t e2 = 2 * err;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

void IsoRenderer::fillCircle(int32_t cx, int32_t cy, int32_t radius, lv_color_t color) {
    const int32_t r2 = radius * radius;
    for (int32_t dy = -radius; dy <= radius; ++dy) {
        for (int32_t dx = -radius; dx <= radius; ++dx) {
            if (dx * dx + dy * dy <= r2) {
                putPixel(cx + dx, cy + dy, color);
            }
        }
    }
}

void IsoRenderer::fillDiamond(int32_t cx, int32_t cy, int32_t halfW, int32_t halfH, lv_color_t color) {
    if (halfW <= 0 || halfH <= 0) {
        return;
    }
    for (int32_t dy = -halfH; dy <= halfH; ++dy) {
        const int32_t py = cy + dy;
        if (py < 0 || py >= kIsoCanvasH) {
            continue;
        }
        const int32_t span = (halfW * (halfH - std::abs(dy))) / halfH;
        const int32_t x0   = std::max<int32_t>(0, cx - span);
        const int32_t x1   = std::min<int32_t>(kIsoCanvasW - 1, cx + span);
        lv_color_t* rowPtr = canvasBuf_ + py * kIsoCanvasW;
        for (int32_t px = x0; px <= x1; ++px) {
            rowPtr[px] = color;
        }
    }
}

void IsoRenderer::drawDiamondOutline(int32_t cx, int32_t cy, int32_t halfW, int32_t halfH, lv_color_t color) {
    drawLine(cx, cy - halfH, cx + halfW, cy, color);
    drawLine(cx + halfW, cy, cx, cy + halfH, color);
    drawLine(cx, cy + halfH, cx - halfW, cy, color);
    drawLine(cx - halfW, cy, cx, cy - halfH, color);
}

void IsoRenderer::fillIsoExtrusion(int32_t cx, int32_t cy, int32_t halfW, int32_t halfH,
                                   int32_t depth, lv_color_t leftColor, lv_color_t rightColor) {
    if (halfW <= 0 || depth <= 0) {
        return;
    }
    for (int32_t dx = -halfW; dx <= halfW; ++dx) {
        const int32_t px = cx + dx;
        if (px < 0 || px >= kIsoCanvasW) {
            continue;
        }
        const int32_t edgeY = cy + ((halfW - std::abs(dx)) * halfH) / halfW;
        const lv_color_t c  = (dx <= 0) ? leftColor : rightColor;
        const int32_t y0    = std::max<int32_t>(0, edgeY);
        const int32_t y1    = std::min<int32_t>(kIsoCanvasH - 1, edgeY + depth - 1);
        for (int32_t py = y0; py <= y1; ++py) {
            canvasBuf_[py * kIsoCanvasW + px] = c;
        }
    }
}

void IsoRenderer::drawTile(const IsoRoomState& room, uint8_t col, uint8_t row) {
    int32_t cx = 0;
    int32_t cy = 0;
    tileToScreen(col, row, cx, cy);

    const IsoVisibility vis  = room.vis[row][col];
    const IsoTileType   type = room.tiles[row][col];

    if (vis == IsoVisibility::kUnseen) {
        fillDiamond(cx, cy, kTileHalfW - 1, kTileHalfH - 1, lv_color_hex(kUnseenHex));
        drawDiamondOutline(cx, cy, kTileHalfW - 1, kTileHalfH - 1, lv_color_hex(0x191524));
        return;
    }

    if (type == IsoTileType::kPit) {
        fillDiamond(cx, cy, kTileHalfW - 1, kTileHalfH - 1, lv_color_hex(kPitHex));
        drawDiamondOutline(cx, cy, kTileHalfW - 1, kTileHalfH - 1,
                           shadeForVisibility(lv_color_hex(UiColors::kBorderIron), vis));
        return;
    }

    if (type == IsoTileType::kWall) {
        const int32_t topY = cy - kWallRise;
        fillIsoExtrusion(cx, topY, kTileHalfW - 2, kTileHalfH - 1, kWallRise + kTileDepth,
                         shadeForVisibility(lv_color_hex(kWallLeftHex), vis),
                         shadeForVisibility(lv_color_hex(kWallRightHex), vis));
        fillDiamond(cx, topY, kTileHalfW - 2, kTileHalfH - 1,
                    shadeForVisibility(lv_color_hex(kWallTopHex), vis));
        drawDiamondOutline(cx, topY, kTileHalfW - 2, kTileHalfH - 1,
                           shadeForVisibility(lv_color_hex(0x6D6585), vis));
        return;
    }

    const bool alt       = ((col + row) & 1U) != 0U;
    lv_color_t topColor  = shadeForVisibility(lv_color_hex(alt ? kStoneLightHex : kStoneDarkHex), vis);
    lv_color_t leftEdge  = shadeForVisibility(lv_color_hex(kStoneLeftHex), vis);
    lv_color_t rightEdge = shadeForVisibility(lv_color_hex(kStoneRightHex), vis);

    const IsoHighlight hi = room.highlights[row][col];
    if (hi == IsoHighlight::kMove) {
        topColor = lv_color_mix(lv_color_hex(UiColors::kEmerald), topColor, 95);
    } else if (hi == IsoHighlight::kAttack) {
        topColor = lv_color_mix(lv_color_hex(UiColors::kCrimson), topColor, 105);
    } else if (hi == IsoHighlight::kHazard) {
        topColor = lv_color_mix(lv_color_hex(UiColors::kViolet), topColor, 100);
    }

    fillIsoExtrusion(cx, cy, kTileHalfW - 1, kTileHalfH - 1, kTileDepth, leftEdge, rightEdge);
    fillDiamond(cx, cy, kTileHalfW - 1, kTileHalfH - 1, topColor);
    drawDiamondOutline(cx, cy, kTileHalfW - 1, kTileHalfH - 1,
                       shadeForVisibility(lv_color_hex(0x47415C), vis));

    drawTileProp(type, vis, cx, cy);

    const bool isSelected = (room.selectedCol == static_cast<int8_t>(col) &&
                             room.selectedRow == static_cast<int8_t>(row)) ||
                            (hi == IsoHighlight::kSelected);
    if (isSelected) {
        const lv_color_t gold = lv_color_hex(UiColors::kGold);
        drawDiamondOutline(cx, cy, kTileHalfW - 3, kTileHalfH - 2, gold);
        drawDiamondOutline(cx, cy, kTileHalfW - 4, kTileHalfH - 3, gold);
    } else if (hi == IsoHighlight::kMove || hi == IsoHighlight::kAttack || hi == IsoHighlight::kHazard) {
        const uint32_t hiHex = (hi == IsoHighlight::kMove) ? UiColors::kEmerald
                             : (hi == IsoHighlight::kAttack) ? UiColors::kCrimson
                             : UiColors::kViolet;
        drawDiamondOutline(cx, cy, kTileHalfW - 3, kTileHalfH - 2, lv_color_hex(hiHex));
    }
}

void IsoRenderer::drawTileProp(IsoTileType type, IsoVisibility vis, int32_t cx, int32_t cy) {
    if (type == IsoTileType::kWetFloor) {
        fillDiamond(cx, cy, 24, 10, shadeForVisibility(lv_color_hex(0x286D8F), vis));
        fillDiamond(cx - 4, cy - 2, 10, 4, shadeForVisibility(lv_color_hex(UiColors::kArcane), vis));
        return;
    }

    if (type == IsoTileType::kTrap) {
        fillDiamond(cx, cy, 18, 8, shadeForVisibility(lv_color_hex(0x524C61), vis));
        const lv_color_t spike = shadeForVisibility(lv_color_hex(0xD8D4E4), vis);
        fillRect(cx - 8, cy - 4, 3, 5, spike);
        fillRect(cx + 5, cy - 4, 3, 5, spike);
        fillRect(cx - 2, cy - 7, 3, 5, spike);
        fillRect(cx - 2, cy + 1, 3, 5, spike);
        return;
    }

    if (type == IsoTileType::kChestClosed || type == IsoTileType::kChestOpen) {
        const lv_color_t wood  = shadeForVisibility(lv_color_hex(0x7A4B24), vis);
        const lv_color_t brass = shadeForVisibility(lv_color_hex(UiColors::kGold), vis);
        fillRect(cx - 12, cy - 12, 24, 14, wood);
        fillRect(cx - 12, cy - 12, 24, 3, brass);
        fillRect(cx - 2, cy - 7, 4, 5, brass);
        if (type == IsoTileType::kChestOpen) {
            fillRect(cx - 10, cy - 10, 20, 6, lv_color_hex(0x140E0A));
        }
        return;
    }

    if (type == IsoTileType::kDoorClosed || type == IsoTileType::kDoorOpen) {
        const lv_color_t frame = shadeForVisibility(lv_color_hex(UiColors::kBorderBrass), vis);
        const lv_color_t oak   = shadeForVisibility(lv_color_hex(0x5B371C), vis);
        fillRect(cx - 13, cy - 26, 26, 26, frame);
        if (type == IsoTileType::kDoorClosed) {
            fillRect(cx - 10, cy - 23, 20, 22, oak);
            fillRect(cx + 4, cy - 12, 3, 3, shadeForVisibility(lv_color_hex(UiColors::kGold), vis));
        } else {
            fillRect(cx - 10, cy - 23, 20, 22, lv_color_hex(0x0D0A14));
        }
    }
}

void IsoRenderer::drawEntity(const IsoEntity& entity, IsoVisibility vis) {
    if (!entity.alive) {
        return;
    }
    const bool isFriendly = (entity.kind == IsoEntityKind::kHero || entity.kind == IsoEntityKind::kAlly);
    if (!isFriendly && vis != IsoVisibility::kLit) {
        return;
    }

    int32_t cx = 0;
    int32_t cy = 0;
    tileToScreen(entity.col, entity.row, cx, cy);

    // Contact shadow
    fillDiamond(cx, cy + 2, 16, 7, lv_color_hex(0x0A0810));

    const lv_color_t accent = lv_color_hex(entity.accentHex);
    const lv_color_t dark   = lv_color_mix(accent, lv_color_black(), 120);
    const lv_color_t light  = lv_color_mix(accent, lv_color_white(), 180);
    const bool       isBoss = (entity.kind == IsoEntityKind::kBoss);

    if (isFriendly) {
        fillRect(cx - 8, cy - 17, 16, 17, dark);
        fillRect(cx - 6, cy - 15, 12, 12, accent);
        fillRect(cx - 9, cy - 16, 18, 3, lv_color_hex(UiColors::kGold));
        fillCircle(cx, cy - 22, 6, light);
        if (entity.dunceCap) {
            const lv_color_t cap = lv_color_hex(0xF5F0D8);
            drawLine(cx, cy - 35, cx - 5, cy - 26, cap);
            drawLine(cx, cy - 35, cx + 5, cy - 26, cap);
            fillRect(cx - 4, cy - 29, 9, 4, cap);
        }
    } else {
        const int32_t halfW = isBoss ? 11 : 8;
        const int32_t bodyH = isBoss ? 20 : 15;
        fillRect(cx - halfW, cy - bodyH, halfW * 2, bodyH, dark);
        fillCircle(cx, cy - bodyH - 4, isBoss ? 8 : 6, accent);
        putPixel(cx - 2, cy - bodyH - 5, lv_color_hex(UiColors::kGold));
        putPixel(cx + 2, cy - bodyH - 5, lv_color_hex(UiColors::kGold));
        if (isBoss) {
            fillRect(cx - 7, cy - bodyH - 13, 14, 3, lv_color_hex(UiColors::kGold));
            fillRect(cx - 7, cy - bodyH - 16, 3, 3, lv_color_hex(UiColors::kGold));
            fillRect(cx - 1, cy - bodyH - 17, 3, 4, lv_color_hex(UiColors::kGold));
            fillRect(cx + 4, cy - bodyH - 16, 3, 3, lv_color_hex(UiColors::kGold));
        }
    }

    // Floating HP bar
    const int32_t barW  = 26;
    const int32_t barY  = isBoss ? (cy - 40) : (cy - 34);
    const uint16_t maxH = (entity.maxHp > 0U) ? entity.maxHp : 1U;
    const int32_t fillW = static_cast<int32_t>((static_cast<uint32_t>(entity.hp) * (barW - 2)) / maxH);
    fillRect(cx - barW / 2, barY, barW, 5, lv_color_hex(0x160C12));
    if (fillW > 0) {
        const uint32_t hpHex = isFriendly ? UiColors::kEmerald : UiColors::kCrimson;
        fillRect(cx - barW / 2 + 1, barY + 1, std::min(fillW, barW - 2), 3, lv_color_hex(hpHex));
    }
}

lv_color_t IsoRenderer::shadeForVisibility(lv_color_t base, IsoVisibility vis) {
    if (vis == IsoVisibility::kLit) {
        return base;
    }
    if (vis == IsoVisibility::kShrouded) {
        return lv_color_mix(base, lv_color_hex(0x0B090F), 110);
    }
    return lv_color_hex(kUnseenHex);
}

void IsoRenderer::onCanvasClicked(lv_event_t* e) {
    auto* self = static_cast<IsoRenderer*>(lv_event_get_user_data(e));
    if (self == nullptr || self->canvas_ == nullptr || self->onTileTap_ == nullptr) {
        return;
    }
    lv_indev_t* indev = lv_indev_get_act();
    if (indev == nullptr) {
        return;
    }

    lv_point_t pt{};
    lv_indev_get_point(indev, &pt);

    lv_area_t area{};
    lv_obj_get_coords(self->canvas_, &area);
    const lv_coord_t localX = static_cast<lv_coord_t>(pt.x - area.x1);
    const lv_coord_t localY = static_cast<lv_coord_t>(pt.y - area.y1);

    uint8_t col = 0;
    uint8_t row = 0;
    if (screenToTile(localX, localY, col, row)) {
        self->onTileTap_(col, row, self->userData_);
    }
}

}  // namespace sunkpint