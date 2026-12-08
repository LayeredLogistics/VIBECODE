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

constexpr int32_t kTileHalfW = 72;
constexpr int32_t kTileHalfH = 29;
constexpr int32_t kTileDepth = 14;
constexpr int32_t kWallRise  = 22;
constexpr int32_t kOriginX   = 360;
constexpr int32_t kOriginY   = 58;

struct BiomePalette {
    uint32_t bgHex;
    uint32_t stoneLightHex;
    uint32_t stoneDarkHex;
    uint32_t stoneLeftHex;
    uint32_t stoneRightHex;
    uint32_t wallTopHex;
    uint32_t wallLeftHex;
    uint32_t wallRightHex;
};

constexpr BiomePalette kBiomes[4] = {
    // Floor 1 (mod 4 == 1): Classic Sunken Cellar
    {0x0B090F, 0x38334A, 0x2E2A3D, 0x211D2D, 0x16131E, 0x524B68, 0x363147, 0x242031},
    // Floor 2 (mod 4 == 2): Flooded Cistern
    {0x070E14, 0x254254, 0x1D3545, 0x142633, 0x0D1922, 0x355D75, 0x223E50, 0x162936},
    // Floor 3 (mod 4 == 3): Scorched Distillery
    {0x120809, 0x4A2B26, 0x3C221F, 0x2B1614, 0x1C0E0D, 0x693C33, 0x452620, 0x2E1915},
    // Floor 4 / 0: Deep Vault Catacombs
    {0x0A0812, 0x342C4A, 0x29223B, 0x1D172B, 0x130F1D, 0x4E426E, 0x332B4A, 0x221C32}
};

constexpr uint32_t kPitHex    = 0x07050B;
constexpr uint32_t kUnseenHex = 0x100D17;

const BiomePalette& biomeForFloor(uint8_t floorNum) {
    return kBiomes[floorNum % 4U];
}

void copyStr(char* dst, size_t dstSize, const char* src) {
    if (dst == nullptr || dstSize == 0U) return;
    std::snprintf(dst, dstSize, "%s", (src != nullptr) ? src : "");
}

uint32_t intentColorHex(EnemyIntent intent) {
    switch (intent) {
        case EnemyIntent::kAttack: return UiColors::kCrimson;
        case EnemyIntent::kCharge: return UiColors::kGold;
        case EnemyIntent::kHeal:   return UiColors::kEmerald;
        case EnemyIntent::kPoison: return 0x8CE642;
        case EnemyIntent::kSummon: return UiColors::kViolet;
        default:                   return 0x7A748E;
    }
}

}  // namespace

HeroSpriteStyle IsoRenderer::spriteStyleFromClassId(const char* classId) {
    if (classId == nullptr) return HeroSpriteStyle::kKegKnight;
    if (std::strcmp(classId, "hex_slinger") == 0)       return HeroSpriteStyle::kHexSlinger;
    if (std::strcmp(classId, "back_alley_bastard") == 0) return HeroSpriteStyle::kBackAlleyBastard;
    if (std::strcmp(classId, "plague_barber") == 0)     return HeroSpriteStyle::kPlagueBarber;
    if (std::strcmp(classId, "tax_collector") == 0)     return HeroSpriteStyle::kTaxCollector;
    if (std::strcmp(classId, "barrel_mancer") == 0)     return HeroSpriteStyle::kBarrelMancer;
    if (std::strcmp(classId, "doom_bard") == 0)         return HeroSpriteStyle::kDoomBard;
    if (std::strcmp(classId, "feral_janitor") == 0)     return HeroSpriteStyle::kFeralJanitor;
    return HeroSpriteStyle::kKegKnight;
}

IsoRenderer::IsoRenderer()
    : canvas_(nullptr), popupLabel_(nullptr), canvasBuf_(nullptr),
      onTileTap_(nullptr), userData_(nullptr), ready_(false) {}

IsoRenderer::~IsoRenderer() { shutdown(); }

bool IsoRenderer::init(lv_obj_t* parent, IsoTileTapCallback onTileTap, void* userData) {
    shutdown();
    if (parent == nullptr) return false;

    const size_t bufBytes = LV_CANVAS_BUF_SIZE_TRUE_COLOR(kIsoCanvasW, kIsoCanvasH);
    canvasBuf_ = static_cast<lv_color_t*>(ps_malloc(bufBytes));
    if (canvasBuf_ == nullptr) {
        Serial.printf("[ISO] ERROR: PSRAM alloc failed (%u B).\n", static_cast<unsigned>(bufBytes));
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

    popupLabel_ = lv_label_create(canvas_);
    lv_obj_set_style_text_font(popupLabel_, UiTheme::fontMedium(), LV_PART_MAIN);
    lv_obj_set_style_text_color(popupLabel_, lv_color_hex(UiColors::kGold), LV_PART_MAIN);
    lv_obj_set_style_bg_color(popupLabel_, lv_color_hex(0x0B090F), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(popupLabel_, LV_OPA_70, LV_PART_MAIN);
    lv_obj_set_style_radius(popupLabel_, 4, LV_PART_MAIN);
    lv_obj_set_style_pad_left(popupLabel_, 6, LV_PART_MAIN);
    lv_obj_set_style_pad_right(popupLabel_, 6, LV_PART_MAIN);
    lv_obj_add_flag(popupLabel_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(popupLabel_, LV_OBJ_FLAG_CLICKABLE);

    clearBuffer(lv_color_hex(kBiomes[1].bgHex));
    lv_obj_add_flag(canvas_, LV_OBJ_FLAG_HIDDEN);

    ready_ = true;
    Serial.printf("[ISO] Initialized %dx%d RGB565 PSRAM canvas (%u KB)\n",
                  static_cast<int>(kIsoCanvasW), static_cast<int>(kIsoCanvasH),
                  static_cast<unsigned>(bufBytes / 1024U));
    return true;
}

void IsoRenderer::shutdown() {
    if (canvas_ != nullptr) {
        lv_anim_del(canvas_, execShakeX);
        if (popupLabel_ != nullptr) {
            lv_anim_del(popupLabel_, execPopupY);
            lv_anim_del(popupLabel_, execPopupOpa);
        }
        lv_obj_del(canvas_);
        canvas_     = nullptr;
        popupLabel_ = nullptr;
    }
    if (canvasBuf_ != nullptr) {
        std::free(canvasBuf_);
        canvasBuf_ = nullptr;
    }
    onTileTap_ = nullptr;
    userData_  = nullptr;
    ready_     = false;
}

bool IsoRenderer::isReady() const { return ready_; }

void IsoRenderer::setVisible(bool visible) {
    if (!ready_ || canvas_ == nullptr) return;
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
    if (!ready_ || canvasBuf_ == nullptr || canvas_ == nullptr) return;
    const BiomePalette& bio = biomeForFloor(room.floorNum);
    clearBuffer(lv_color_hex(bio.bgHex));

    for (uint8_t row = 0; row < kIsoRows; ++row) {
        for (uint8_t col = 0; col < kIsoCols; ++col) {
            drawTile(room, col, row);
            const int8_t entIdx = findEntityAt(room, col, row);
            if (entIdx >= 0) drawEntity(room.entities[entIdx], room.vis[row][col]);
        }
    }
    applyBiomeVignette(room.floorNum);
    lv_obj_invalidate(canvas_);
}

void IsoRenderer::showPopup(uint8_t col, uint8_t row, const char* text, uint32_t colorHex) {
    if (!ready_ || popupLabel_ == nullptr || text == nullptr) return;
    int32_t cx = 0, cy = 0;
    tileToScreen(col, row, cx, cy);

    lv_anim_del(popupLabel_, execPopupY);
    lv_anim_del(popupLabel_, execPopupOpa);
    lv_label_set_text(popupLabel_, text);
    lv_obj_set_style_text_color(popupLabel_, lv_color_hex(colorHex), LV_PART_MAIN);
    lv_obj_set_pos(popupLabel_, static_cast<lv_coord_t>(cx - 34), static_cast<lv_coord_t>(cy - 44));
    lv_obj_set_style_opa(popupLabel_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_clear_flag(popupLabel_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(popupLabel_);

    lv_anim_t ay;
    lv_anim_init(&ay);
    lv_anim_set_var(&ay, popupLabel_);
    lv_anim_set_exec_cb(&ay, execPopupY);
    lv_anim_set_values(&ay, cy - 44, cy - 76);
    lv_anim_set_time(&ay, 680);
    lv_anim_set_path_cb(&ay, lv_anim_path_ease_out);
    lv_anim_start(&ay);

    lv_anim_t ao;
    lv_anim_init(&ao);
    lv_anim_set_var(&ao, popupLabel_);
    lv_anim_set_exec_cb(&ao, execPopupOpa);
    lv_anim_set_values(&ao, LV_OPA_COVER, LV_OPA_TRANSP);
    lv_anim_set_delay(&ao, 360);
    lv_anim_set_time(&ao, 320);
    lv_anim_set_ready_cb(&ao, onPopupDone);
    lv_anim_start(&ao);
}

void IsoRenderer::triggerShake() {
    if (!ready_ || canvas_ == nullptr) return;
    lv_anim_del(canvas_, execShakeX);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, canvas_);
    lv_anim_set_exec_cb(&a, execShakeX);
    lv_anim_set_values(&a, -4, 4);
    lv_anim_set_time(&a, 45);
    lv_anim_set_playback_time(&a, 45);
    lv_anim_set_repeat_count(&a, 2);
    lv_anim_set_ready_cb(&a, [](lv_anim_t* anim) {
        lv_obj_set_style_translate_x(static_cast<lv_obj_t*>(anim->var), 0, LV_PART_MAIN);
    });
    lv_anim_start(&a);
}

bool IsoRenderer::screenToTile(lv_coord_t localX, lv_coord_t localY, uint8_t& outCol, uint8_t& outRow) {
    const float fx    = static_cast<float>(localX - kOriginX) / static_cast<float>(kTileHalfW);
    const float fy    = static_cast<float>(localY - kOriginY) / static_cast<float>(kTileHalfH);
    const int32_t col = static_cast<int32_t>(std::floor(0.5f * (fx + fy) + 0.5f));
    const int32_t row = static_cast<int32_t>(std::floor(0.5f * (fy - fx) + 0.5f));
    if (col < 0 || col >= kIsoCols || row < 0 || row >= kIsoRows) return false;
    outCol = static_cast<uint8_t>(col);
    outRow = static_cast<uint8_t>(row);
    return true;
}

void IsoRenderer::tileToScreen(uint8_t col, uint8_t row, int32_t& outCx, int32_t& outCy) {
    outCx = kOriginX + (static_cast<int32_t>(col) - static_cast<int32_t>(row)) * kTileHalfW;
    outCy = kOriginY + (static_cast<int32_t>(col) + static_cast<int32_t>(row)) * kTileHalfH;
}

void IsoRenderer::resetRoom(IsoRoomState& room) {
    room.floorNum      = 1;
    room.roomNum       = 1;
    room.torchRadius   = 2;
    room.selectedCol   = -1;
    room.selectedRow   = -1;
    room.entityCount   = 0;
    room.sceneryTapped = false;
    room.fenceUsed     = false;
    room.catAdopted    = false;
    for (uint8_t r = 0; r < kIsoRows; ++r) {
        for (uint8_t c = 0; c < kIsoCols; ++c) {
            room.tiles[r][c]      = IsoTileType::kFloor;
            room.vis[r][c]        = IsoVisibility::kUnseen;
            room.highlights[r][c] = IsoHighlight::kNone;
        }
    }
    for (uint8_t i = 0; i < kIsoMaxEntities; ++i) room.entities[i] = IsoEntity{};
}

void IsoRenderer::clearHighlights(IsoRoomState& room) {
    for (uint8_t r = 0; r < kIsoRows; ++r) {
        for (uint8_t c = 0; c < kIsoCols; ++c) room.highlights[r][c] = IsoHighlight::kNone;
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
                if (room.vis[r][c] != IsoVisibility::kShrouded) room.vis[r][c] = IsoVisibility::kShrouded;
            } else if (room.vis[r][c] == IsoVisibility::kLit) {
                room.vis[r][c] = IsoVisibility::kShrouded;
            }
        }
    }
}

void IsoRenderer::buildCellarDemoRoom(IsoRoomState& room, const char* heroName, uint16_t heroHp,
                                      const MonsterDef* mobA, const MonsterDef* mobB) {
    resetRoom(room);
    room.tiles[0][2] = IsoTileType::kCrackedWall;
    room.tiles[2][1] = IsoTileType::kExplosiveKeg;
    room.tiles[0][4] = IsoTileType::kChestClosed;
    room.tiles[1][4] = IsoTileType::kDoorClosed;
    room.tiles[2][2] = IsoTileType::kTrap;
    room.tiles[2][3] = IsoTileType::kWetFloor;
    room.tiles[3][0] = IsoTileType::kPit;
    room.tiles[3][4] = IsoTileType::kAleStop;

    IsoEntity& hero = room.entities[room.entityCount++];
    hero.kind = IsoEntityKind::kHero; hero.col = 0; hero.row = 1;
    hero.hp = (heroHp > 0U) ? heroHp : 24U; hero.maxHp = hero.hp;
    hero.accentHex = UiColors::kArcane;
    copyStr(hero.name, sizeof(hero.name), (heroName && heroName[0]) ? heroName : "Hero");

    IsoEntity& foe1 = room.entities[room.entityCount++];
    foe1.kind = (mobA && mobA->isBoss) ? IsoEntityKind::kBoss : IsoEntityKind::kMonster;
    foe1.col = 3; foe1.row = 1;
    foe1.hp = mobA ? mobA->maxHp : 15U; foe1.maxHp = foe1.hp;
    foe1.accentHex = UiColors::kCrimson; foe1.intent = EnemyIntent::kAttack; foe1.intentVal = 4;
    copyStr(foe1.name, sizeof(foe1.name), mobA ? mobA->name : "Goblin Bouncer");

    IsoEntity& foe2 = room.entities[room.entityCount++];
    foe2.kind = (mobB && mobB->isBoss) ? IsoEntityKind::kBoss : IsoEntityKind::kMonster;
    foe2.col = 3; foe2.row = 3;
    foe2.hp = mobB ? mobB->maxHp : 18U; foe2.maxHp = foe2.hp;
    foe2.accentHex = (foe2.kind == IsoEntityKind::kBoss) ? UiColors::kViolet : 0xD97724;
    foe2.intent = EnemyIntent::kPoison; foe2.intentVal = 3;
    copyStr(foe2.name, sizeof(foe2.name), mobB ? mobB->name : "Mimic Keg");

    updateFogOfWar(room, hero.col, hero.row);
}

const char* IsoRenderer::tileTypeName(IsoTileType type) {
    switch (type) {
        case IsoTileType::kWall:         return "Stone Pillar";
        case IsoTileType::kCrackedWall:  return "Cracked Secret Wall";
        case IsoTileType::kExplosiveKeg: return "High-Proof Explosive Keg";
        case IsoTileType::kScorched:     return "Scorched Flagstone";
        case IsoTileType::kDebris:       return "Splintered Debris";
        case IsoTileType::kShadyFence:   return "The Shady Fence";
        case IsoTileType::kScenery:      return "Cellar Chalkboard";
        case IsoTileType::kDoorClosed:   return "Cellar Door (Closed)";
        case IsoTileType::kDoorOpen:     return "Cellar Door (Open)";
        case IsoTileType::kChestClosed:  return "Loot Chest (Sealed)";
        case IsoTileType::kChestOpen:    return "Loot Chest (Looted)";
        case IsoTileType::kTrap:         return "Spike Pressure Plate";
        case IsoTileType::kWetFloor:     return "Slick Ale Spill";
        case IsoTileType::kPit:          return "Bottomless Sump Pit";
        case IsoTileType::kAleStop:      return "Ale Stop Keg Shrine";
        case IsoTileType::kFloor:
        default:                         return "Cellar Flagstone";
    }
}

const char* IsoRenderer::intentName(EnemyIntent intent) {
    switch (intent) {
        case EnemyIntent::kAttack: return "ATK";
        case EnemyIntent::kCharge: return "CHARGE";
        case EnemyIntent::kHeal:   return "HEAL";
        case EnemyIntent::kPoison: return "POISON";
        case EnemyIntent::kSummon: return "SUMMON";
        default:                   return "IDLE";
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
    std::fill(canvasBuf_, canvasBuf_ + static_cast<size_t>(kIsoCanvasW) * kIsoCanvasH, color);
}

void IsoRenderer::applyBiomeVignette(uint8_t floorNum) {
    const lv_color_t edgeTint = lv_color_hex(biomeForFloor(floorNum).bgHex);
    constexpr int32_t kBorderW = 14;
    for (int32_t y = 0; y < kIsoCanvasH; ++y) {
        const int32_t dyEdge = std::min<int32_t>(y, kIsoCanvasH - 1 - y);
        lv_color_t* rowPtr = canvasBuf_ + y * kIsoCanvasW;
        for (int32_t x = 0; x < kIsoCanvasW; ++x) {
            const int32_t dxEdge = std::min<int32_t>(x, kIsoCanvasW - 1 - x);
            const int32_t edgeDist = std::min<int32_t>(dxEdge, dyEdge);
            if (edgeDist < kBorderW) {
                const uint8_t mixOpa = static_cast<uint8_t>(((kBorderW - edgeDist) * 140) / kBorderW);
                rowPtr[x] = lv_color_mix(edgeTint, rowPtr[x], mixOpa);
            }
        }
    }
}

void IsoRenderer::putPixel(int32_t x, int32_t y, lv_color_t color) {
    if (x >= 0 && x < kIsoCanvasW && y >= 0 && y < kIsoCanvasH) canvasBuf_[y * kIsoCanvasW + x] = color;
}

void IsoRenderer::fillRect(int32_t x, int32_t y, int32_t w, int32_t h, lv_color_t color) {
    const int32_t x0 = std::max<int32_t>(0, x), y0 = std::max<int32_t>(0, y);
    const int32_t x1 = std::min<int32_t>(kIsoCanvasW - 1, x + w - 1);
    const int32_t y1 = std::min<int32_t>(kIsoCanvasH - 1, y + h - 1);
    for (int32_t py = y0; py <= y1; ++py) {
        lv_color_t* rowPtr = canvasBuf_ + py * kIsoCanvasW;
        for (int32_t px = x0; px <= x1; ++px) rowPtr[px] = color;
    }
}

void IsoRenderer::drawLine(int32_t x0, int32_t y0, int32_t x1, int32_t y1, lv_color_t color) {
    const int32_t dx = std::abs(x1 - x0), sx = (x0 < x1) ? 1 : -1;
    const int32_t dy = -std::abs(y1 - y0), sy = (y0 < y1) ? 1 : -1;
    int32_t err = dx + dy;
    while (true) {
        putPixel(x0, y0, color);
        if (x0 == x1 && y0 == y1) break;
        const int32_t e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void IsoRenderer::fillCircle(int32_t cx, int32_t cy, int32_t radius, lv_color_t color) {
    const int32_t r2 = radius * radius;
    for (int32_t dy = -radius; dy <= radius; ++dy) {
        for (int32_t dx = -radius; dx <= radius; ++dx) {
            if (dx * dx + dy * dy <= r2) putPixel(cx + dx, cy + dy, color);
        }
    }
}

void IsoRenderer::fillDiamond(int32_t cx, int32_t cy, int32_t halfW, int32_t halfH, lv_color_t color) {
    if (halfW <= 0 || halfH <= 0) return;
    for (int32_t dy = -halfH; dy <= halfH; ++dy) {
        const int32_t py = cy + dy;
        if (py < 0 || py >= kIsoCanvasH) continue;
        const int32_t span = (halfW * (halfH - std::abs(dy))) / halfH;
        const int32_t x0 = std::max<int32_t>(0, cx - span);
        const int32_t x1 = std::min<int32_t>(kIsoCanvasW - 1, cx + span);
        lv_color_t* rowPtr = canvasBuf_ + py * kIsoCanvasW;
        for (int32_t px = x0; px <= x1; ++px) rowPtr[px] = color;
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
    if (halfW <= 0 || depth <= 0) return;
    for (int32_t dx = -halfW; dx <= halfW; ++dx) {
        const int32_t px = cx + dx;
        if (px < 0 || px >= kIsoCanvasW) continue;
        const int32_t edgeY = cy + ((halfW - std::abs(dx)) * halfH) / halfW;
        const lv_color_t c  = (dx <= 0) ? leftColor : rightColor;
        const int32_t y0 = std::max<int32_t>(0, edgeY);
        const int32_t y1 = std::min<int32_t>(kIsoCanvasH - 1, edgeY + depth - 1);
        for (int32_t py = y0; py <= y1; ++py) canvasBuf_[py * kIsoCanvasW + px] = c;
    }
}

void IsoRenderer::drawTile(const IsoRoomState& room, uint8_t col, uint8_t row) {
    int32_t cx = 0, cy = 0;
    tileToScreen(col, row, cx, cy);

    const BiomePalette& bio = biomeForFloor(room.floorNum);
    const IsoVisibility vis = room.vis[row][col];
    const IsoTileType type  = room.tiles[row][col];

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
    if (type == IsoTileType::kWall || type == IsoTileType::kCrackedWall) {
        const int32_t topY = cy - kWallRise;
        fillIsoExtrusion(cx, topY, kTileHalfW - 2, kTileHalfH - 1, kWallRise + kTileDepth,
                         shadeForVisibility(lv_color_hex(bio.wallLeftHex), vis),
                         shadeForVisibility(lv_color_hex(bio.wallRightHex), vis));
        fillDiamond(cx, topY, kTileHalfW - 2, kTileHalfH - 1,
                    shadeForVisibility(lv_color_hex(bio.wallTopHex), vis));
        drawDiamondOutline(cx, topY, kTileHalfW - 2, kTileHalfH - 1,
                           shadeForVisibility(lv_color_hex(0x746C8E), vis));
        if (type == IsoTileType::kCrackedWall) {
            const lv_color_t crack = shadeForVisibility(lv_color_hex(UiColors::kGold), vis);
            drawLine(cx - 12, topY - 4, cx + 2, topY + 6, crack);
            drawLine(cx + 2, topY + 6, cx - 6, topY + 18, crack);
            drawLine(cx + 2, topY + 6, cx + 14, topY + 14, crack);
        }
        return;
    }

    const bool alt = ((col + row) & 1U) != 0U;
    lv_color_t topColor = shadeForVisibility(lv_color_hex(alt ? bio.stoneLightHex : bio.stoneDarkHex), vis);
    if (vis == IsoVisibility::kLit && room.entityCount > 0U && room.entities[0].alive) {
        const int32_t dHero = std::abs(static_cast<int32_t>(col) - room.entities[0].col) +
                              std::abs(static_cast<int32_t>(row) - room.entities[0].row);
        if (dHero <= 1) topColor = lv_color_mix(lv_color_hex(0xD69C3A), topColor, 38);
    }

    const IsoHighlight hi = room.highlights[row][col];
    if (hi == IsoHighlight::kMove)        topColor = lv_color_mix(lv_color_hex(UiColors::kEmerald), topColor, 95);
    else if (hi == IsoHighlight::kAttack) topColor = lv_color_mix(lv_color_hex(UiColors::kCrimson), topColor, 110);
    else if (hi == IsoHighlight::kHazard) topColor = lv_color_mix(lv_color_hex(UiColors::kViolet), topColor, 100);

    fillIsoExtrusion(cx, cy, kTileHalfW - 1, kTileHalfH - 1, kTileDepth,
                     shadeForVisibility(lv_color_hex(bio.stoneLeftHex), vis),
                     shadeForVisibility(lv_color_hex(bio.stoneRightHex), vis));
    fillDiamond(cx, cy, kTileHalfW - 1, kTileHalfH - 1, topColor);
    drawDiamondOutline(cx, cy, kTileHalfW - 1, kTileHalfH - 1,
                       shadeForVisibility(lv_color_hex(0x4D4663), vis));

    drawTileProp(type, vis, cx, cy);

    const bool isSel = (room.selectedCol == static_cast<int8_t>(col) &&
                        room.selectedRow == static_cast<int8_t>(row)) || (hi == IsoHighlight::kSelected);
    if (isSel) {
        const lv_color_t gold = lv_color_hex(UiColors::kGold);
        drawDiamondOutline(cx, cy, kTileHalfW - 3, kTileHalfH - 2, gold);
        drawDiamondOutline(cx, cy, kTileHalfW - 5, kTileHalfH - 3, gold);
    } else if (hi != IsoHighlight::kNone) {
        const uint32_t hiHex = (hi == IsoHighlight::kMove) ? UiColors::kEmerald
                             : (hi == IsoHighlight::kAttack) ? UiColors::kCrimson : UiColors::kViolet;
        drawDiamondOutline(cx, cy, kTileHalfW - 3, kTileHalfH - 2, lv_color_hex(hiHex));
    }
}

void IsoRenderer::drawTileProp(IsoTileType type, IsoVisibility vis, int32_t cx, int32_t cy) {
    if (type == IsoTileType::kWetFloor) {
        fillDiamond(cx, cy, 34, 14, shadeForVisibility(lv_color_hex(0x286D8F), vis));
        fillDiamond(cx - 6, cy - 2, 14, 6, shadeForVisibility(lv_color_hex(UiColors::kArcane), vis));
    } else if (type == IsoTileType::kScorched) {
        fillDiamond(cx, cy, 30, 12, shadeForVisibility(lv_color_hex(0x161114), vis));
        fillDiamond(cx + 4, cy - 1, 12, 5, shadeForVisibility(lv_color_hex(0x3B1D14), vis));
    } else if (type == IsoTileType::kDebris) {
        const lv_color_t wd = shadeForVisibility(lv_color_hex(0x6E4726), vis);
        fillRect(cx - 14, cy - 3, 12, 4, wd);
        fillRect(cx + 2, cy - 6, 10, 4, wd);
        fillRect(cx - 4, cy + 2, 14, 3, shadeForVisibility(lv_color_hex(0x472D18), vis));
    } else if (type == IsoTileType::kTrap) {
        fillDiamond(cx, cy, 24, 10, shadeForVisibility(lv_color_hex(0x524C61), vis));
        const lv_color_t sp = shadeForVisibility(lv_color_hex(0xE2DFEE), vis);
        fillRect(cx - 11, cy - 6, 4, 7, sp); fillRect(cx + 7, cy - 6, 4, 7, sp);
        fillRect(cx - 2, cy - 10, 4, 7, sp); fillRect(cx - 2, cy + 1, 4, 7, sp);
    } else if (type == IsoTileType::kExplosiveKeg) {
        fillRect(cx - 12, cy - 22, 24, 22, shadeForVisibility(lv_color_hex(0x8A2525), vis));
        fillRect(cx - 13, cy - 19, 26, 3, shadeForVisibility(lv_color_hex(UiColors::kGold), vis));
        fillRect(cx - 13, cy - 6, 26, 3, shadeForVisibility(lv_color_hex(UiColors::kGold), vis));
        fillCircle(cx, cy - 25, 4, shadeForVisibility(lv_color_hex(0xFF8C24), vis));
    } else if (type == IsoTileType::kShadyFence) {
        fillRect(cx - 14, cy - 24, 28, 24, shadeForVisibility(lv_color_hex(0x3A244A), vis));
        fillCircle(cx, cy - 28, 7, shadeForVisibility(lv_color_hex(0x22142E), vis));
        fillRect(cx - 10, cy - 10, 20, 6, shadeForVisibility(lv_color_hex(UiColors::kGold), vis));
    } else if (type == IsoTileType::kScenery) {
        fillRect(cx - 12, cy - 24, 24, 18, shadeForVisibility(lv_color_hex(0x262936), vis));
        fillRect(cx - 13, cy - 25, 26, 2, shadeForVisibility(lv_color_hex(0x7A4B24), vis));
        fillRect(cx - 8, cy - 19, 16, 2, shadeForVisibility(lv_color_hex(0xDCD8C8), vis));
        fillRect(cx - 8, cy - 14, 11, 2, shadeForVisibility(lv_color_hex(0xDCD8C8), vis));
    } else if (type == IsoTileType::kChestClosed || type == IsoTileType::kChestOpen) {
        const lv_color_t wood  = shadeForVisibility(lv_color_hex(0x7A4B24), vis);
        const lv_color_t brass = shadeForVisibility(lv_color_hex(UiColors::kGold), vis);
        fillRect(cx - 16, cy - 16, 32, 18, wood);
        fillRect(cx - 16, cy - 16, 32, 4, brass);
        fillRect(cx - 3, cy - 9, 6, 6, brass);
        if (type == IsoTileType::kChestOpen) fillRect(cx - 13, cy - 13, 26, 8, lv_color_hex(0x140E0A));
    } else if (type == IsoTileType::kDoorClosed || type == IsoTileType::kDoorOpen) {
        const lv_color_t frame = shadeForVisibility(lv_color_hex(UiColors::kBorderBrass), vis);
        const lv_color_t oak   = shadeForVisibility(lv_color_hex(0x5B371C), vis);
        fillRect(cx - 17, cy - 34, 34, 34, frame);
        if (type == IsoTileType::kDoorClosed) {
            fillRect(cx - 13, cy - 30, 26, 29, oak);
            fillRect(cx + 6, cy - 16, 4, 4, shadeForVisibility(lv_color_hex(UiColors::kGold), vis));
        } else {
            fillRect(cx - 13, cy - 30, 26, 29, lv_color_hex(0x0D0A14));
        }
    } else if (type == IsoTileType::kAleStop) {
        fillDiamond(cx, cy, 32, 13, shadeForVisibility(lv_color_hex(0x523915), vis));
        fillRect(cx - 12, cy - 22, 24, 22, shadeForVisibility(lv_color_hex(0x8C5320), vis));
        fillRect(cx - 13, cy - 19, 26, 3, shadeForVisibility(lv_color_hex(UiColors::kGold), vis));
        fillRect(cx - 13, cy - 6, 26, 3, shadeForVisibility(lv_color_hex(UiColors::kGold), vis));
        fillCircle(cx, cy - 26, 5, shadeForVisibility(lv_color_hex(UiColors::kGold), vis));
    }
}

void IsoRenderer::drawFriendlySprite(const IsoEntity& entity, int32_t cx, int32_t cy) {
    const lv_color_t accent = lv_color_hex(entity.accentHex);
    const lv_color_t dark   = lv_color_mix(accent, lv_color_black(), 120);
    const lv_color_t light  = lv_color_mix(accent, lv_color_white(), 180);
    const lv_color_t gold   = lv_color_hex(UiColors::kGold);

    fillRect(cx - 11, cy - 24, 22, 24, dark);
    fillRect(cx - 8, cy - 21, 16, 17, accent);
    fillRect(cx - 12, cy - 22, 24, 4, gold);
    fillCircle(cx, cy - 30, 8, light);

    // Distinct 8-class silhouette motifs (Phase 9)
    switch (entity.heroStyle) {
        case HeroSpriteStyle::kHexSlinger:
            fillRect(cx - 10, cy - 36, 20, 3, gold);
            fillRect(cx - 6, cy - 41, 12, 5, dark);
            drawLine(cx + 12, cy - 14, cx + 20, cy - 18, gold);
            break;
        case HeroSpriteStyle::kBackAlleyBastard:
            fillRect(cx - 10, cy - 35, 20, 4, lv_color_hex(0x2A2338));
            drawLine(cx - 12, cy - 12, cx - 18, cy - 22, lv_color_hex(0xE2DFEE));
            break;
        case HeroSpriteStyle::kPlagueBarber:
            fillCircle(cx, cy - 30, 8, lv_color_hex(0x5E576E));
            fillRect(cx - 2, cy - 29, 4, 6, gold);
            drawLine(cx + 13, cy - 8, cx + 13, cy - 28, lv_color_hex(0x8CE642));
            break;
        case HeroSpriteStyle::kTaxCollector:
            fillRect(cx - 8, cy - 39, 16, 6, gold);
            fillRect(cx - 14, cy - 14, 6, 7, gold);
            break;
        case HeroSpriteStyle::kBarrelMancer:
            fillRect(cx - 11, cy - 22, 22, 20, lv_color_hex(0x8C5320));
            fillRect(cx - 12, cy - 18, 24, 3, gold);
            fillCircle(cx + 15, cy - 24, 4, lv_color_hex(0xFF8C24));
            break;
        case HeroSpriteStyle::kDoomBard:
            drawLine(cx - 8, cy - 36, cx - 15, cy - 45, lv_color_hex(UiColors::kViolet));
            fillRect(cx + 11, cy - 24, 6, 12, gold);
            break;
        case HeroSpriteStyle::kFeralJanitor:
            drawLine(cx + 13, cy - 4, cx + 15, cy - 32, lv_color_hex(0x8C5320));
            fillRect(cx + 10, cy - 36, 10, 5, lv_color_hex(0xE6DFC8));
            break;
        case HeroSpriteStyle::kKegKnight:
        default:
            fillRect(cx - 13, cy - 18, 6, 14, gold);
            break;
    }

    if (entity.dunceCap) {
        const lv_color_t cap = lv_color_hex(0xF5F0D8);
        drawLine(cx, cy - 46, cx - 7, cy - 35, cap);
        drawLine(cx, cy - 46, cx + 7, cy - 35, cap);
        fillRect(cx - 5, cy - 39, 11, 5, cap);
    }
}

void IsoRenderer::drawFoeSprite(const IsoEntity& entity, int32_t cx, int32_t cy) {
    const lv_color_t accent = lv_color_hex(entity.accentHex);
    const lv_color_t dark   = lv_color_mix(accent, lv_color_black(), 120);
    const bool isBoss       = (entity.kind == IsoEntityKind::kBoss);
    const int32_t hw        = isBoss ? 15 : 11;
    const int32_t bh        = isBoss ? 27 : 20;

    fillRect(cx - hw, cy - bh, hw * 2, bh, dark);
    fillCircle(cx, cy - bh - 6, isBoss ? 10 : 8, accent);
    fillRect(cx - 4, cy - bh - 8, 2, 2, lv_color_hex(UiColors::kGold));
    fillRect(cx + 2, cy - bh - 8, 2, 2, lv_color_hex(UiColors::kGold));

    if (isBoss) {
        fillRect(cx - 10, cy - bh - 19, 20, 4, lv_color_hex(UiColors::kGold));
        drawLine(cx - hw, cy - bh, cx - hw - 6, cy - bh - 10, lv_color_hex(UiColors::kCrimson));
        drawLine(cx + hw, cy - bh, cx + hw + 6, cy - bh - 10, lv_color_hex(UiColors::kCrimson));
    } else if (entity.intent == EnemyIntent::kPoison) {
        fillCircle(cx + hw + 4, cy - 10, 4, lv_color_hex(0x8CE642));
    } else if (entity.intent == EnemyIntent::kCharge) {
        fillRect(cx - hw - 5, cy - 14, 5, 10, lv_color_hex(UiColors::kGold));
    }
}

void IsoRenderer::drawEntity(const IsoEntity& entity, IsoVisibility vis) {
    if (!entity.alive) return;
    const bool isFriendly = (entity.kind == IsoEntityKind::kHero ||
                             entity.kind == IsoEntityKind::kAlly ||
                             entity.kind == IsoEntityKind::kCat);
    if (!isFriendly && vis != IsoVisibility::kLit) return;

    int32_t cx = 0, cy = 0;
    tileToScreen(entity.col, entity.row, cx, cy);
    fillDiamond(cx, cy + 3, (entity.kind == IsoEntityKind::kCat) ? 14 : 22, 9, lv_color_hex(0x0A0810));

    if (entity.kind == IsoEntityKind::kCat) {
        fillRect(cx - 8, cy - 12, 16, 11, lv_color_hex(0xE68A2E));
        fillCircle(cx + 6, cy - 14, 5, lv_color_hex(0xF5A442));
        fillRect(cx + 3, cy - 21, 3, 4, lv_color_hex(0xE68A2E));
        fillRect(cx + 8, cy - 21, 3, 4, lv_color_hex(0xE68A2E));
        drawLine(cx - 8, cy - 8, cx - 14, cy - 16, lv_color_hex(0xE68A2E));
        return;
    }

    const bool isBoss = (entity.kind == IsoEntityKind::kBoss);
    if (isFriendly) drawFriendlySprite(entity, cx, cy);
    else drawFoeSprite(entity, cx, cy);

    const int32_t barW  = 34, barY = isBoss ? (cy - 54) : (cy - 44);
    const uint16_t maxH = (entity.maxHp > 0U) ? entity.maxHp : 1U;
    const int32_t fillW = static_cast<int32_t>((static_cast<uint32_t>(entity.hp) * (barW - 2)) / maxH);
    fillRect(cx - barW / 2, barY, barW, 6, lv_color_hex(0x160C12));
    if (fillW > 0) {
        fillRect(cx - barW / 2 + 1, barY + 1, std::min(fillW, barW - 2), 4,
                 lv_color_hex(isFriendly ? UiColors::kEmerald : UiColors::kCrimson));
    }

    // Overhead nameplate pip above HP bar
    const uint32_t plateHex = isBoss ? UiColors::kGold : (isFriendly ? UiColors::kArcane : UiColors::kCrimson);
    fillRect(cx - 12, barY - 5, 24, 3, lv_color_hex(plateHex));

    // Telegraphed Enemy Intent pip
    if (!isFriendly && entity.intent != EnemyIntent::kNone) {
        fillDiamond(cx, barY - 10, 5, 4, lv_color_hex(intentColorHex(entity.intent)));
    }

    // Status effect dots right of HP bar
    int32_t dotX = cx + barW / 2 + 3;
    if (entity.statusMask & kStatusBurning)  { fillRect(dotX, barY + 1, 4, 4, lv_color_hex(0xFF6B24)); dotX += 5; }
    if (entity.statusMask & kStatusPoisoned) { fillRect(dotX, barY + 1, 4, 4, lv_color_hex(0x8CE642)); dotX += 5; }
    if (entity.statusMask & kStatusStunned)  { fillRect(dotX, barY + 1, 4, 4, lv_color_hex(UiColors::kGold)); dotX += 5; }
    if (entity.statusMask & kStatusMarked)   { fillRect(dotX, barY + 1, 4, 4, lv_color_hex(UiColors::kViolet)); dotX += 5; }
    if (entity.statusMask & kStatusTipsy)    { fillRect(dotX, barY + 1, 4, 4, lv_color_hex(UiColors::kArcane)); }
}

lv_color_t IsoRenderer::shadeForVisibility(lv_color_t base, IsoVisibility vis) {
    if (vis == IsoVisibility::kLit)      return base;
    if (vis == IsoVisibility::kShrouded) return lv_color_mix(base, lv_color_hex(0x0B090F), 110);
    return lv_color_hex(kUnseenHex);
}

void IsoRenderer::onCanvasClicked(lv_event_t* e) {
    auto* self = static_cast<IsoRenderer*>(lv_event_get_user_data(e));
    if (self == nullptr || self->canvas_ == nullptr || self->onTileTap_ == nullptr) return;
    lv_indev_t* indev = lv_indev_get_act();
    if (indev == nullptr) return;
    lv_point_t pt{}; lv_indev_get_point(indev, &pt);
    lv_area_t area{}; lv_obj_get_coords(self->canvas_, &area);
    uint8_t col = 0, row = 0;
    if (screenToTile(static_cast<lv_coord_t>(pt.x - area.x1),
                     static_cast<lv_coord_t>(pt.y - area.y1), col, row)) {
        self->onTileTap_(col, row, self->userData_);
    }
}

void IsoRenderer::execShakeX(void* var, int32_t val) {
    lv_obj_set_style_translate_x(static_cast<lv_obj_t*>(var), static_cast<lv_coord_t>(val), LV_PART_MAIN);
}

void IsoRenderer::execPopupY(void* var, int32_t val) {
    lv_obj_set_y(static_cast<lv_obj_t*>(var), static_cast<lv_coord_t>(val));
}

void IsoRenderer::execPopupOpa(void* var, int32_t val) {
    lv_obj_set_style_opa(static_cast<lv_obj_t*>(var), static_cast<lv_opa_t>(val), LV_PART_MAIN);
}

void IsoRenderer::onPopupDone(lv_anim_t* anim) {
    lv_obj_add_flag(static_cast<lv_obj_t*>(anim->var), LV_OBJ_FLAG_HIDDEN);
}

}  // namespace sunkpint