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

constexpr int32_t kTileHalfW   = 68;
constexpr int32_t kTileHalfH   = 28;
constexpr int32_t kTileDepth   = 14;
constexpr int32_t kWallRise    = 26;
constexpr int32_t kBaseOriginX = 396;
constexpr int32_t kBaseOriginY = 44;
constexpr int32_t kMaxPanX     = 190;
constexpr int32_t kMaxPanY     = 110;
constexpr int32_t kDragDeadPx  = 10;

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
    {0x0B090F, 0x3D3752, 0x312C42, 0x221E30, 0x171421, 0x585070, 0x39344C, 0x262235},
    {0x070E14, 0x2A4B60, 0x203B4D, 0x162A38, 0x0E1C26, 0x3C6882, 0x264559, 0x182E3C},
    {0x120809, 0x52302A, 0x422622, 0x301916, 0x1F100E, 0x734238, 0x4C2A24, 0x331C18},
    {0x0A0812, 0x393052, 0x2D2641, 0x201A30, 0x151120, 0x564978, 0x382F52, 0x251F38}
};

constexpr uint32_t kPitHex    = 0x050408;
constexpr uint32_t kUnseenHex = 0x0D0A14;

int32_t clampVal(int32_t v, int32_t lo, int32_t hi) { return (v < lo) ? lo : ((v > hi) ? hi : v); }
const BiomePalette& biomeForFloor(uint8_t floorNum) { return kBiomes[floorNum % 4U]; }
void copyStr(char* dst, size_t dstSize, const char* src) { if (dst && dstSize) std::snprintf(dst, dstSize, "%s", src ? src : ""); }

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
    if (!classId) return HeroSpriteStyle::kKegKnight;
    if (std::strcmp(classId, "hex_slinger") == 0)        return HeroSpriteStyle::kHexSlinger;
    if (std::strcmp(classId, "back_alley_bastard") == 0) return HeroSpriteStyle::kBackAlleyBastard;
    if (std::strcmp(classId, "plague_barber") == 0)      return HeroSpriteStyle::kPlagueBarber;
    if (std::strcmp(classId, "tax_collector") == 0)      return HeroSpriteStyle::kTaxCollector;
    if (std::strcmp(classId, "barrel_mancer") == 0)      return HeroSpriteStyle::kBarrelMancer;
    if (std::strcmp(classId, "doom_bard") == 0)          return HeroSpriteStyle::kDoomBard;
    if (std::strcmp(classId, "feral_janitor") == 0)      return HeroSpriteStyle::kFeralJanitor;
    return HeroSpriteStyle::kKegKnight;
}

IsoRenderer::IsoRenderer()
    : canvas_(nullptr), popupLabel_(nullptr), canvasBuf_(nullptr),
      onTileTap_(nullptr), userData_(nullptr),
      camOffsetX_(0), camOffsetY_(0), panOffsetX_(0), panOffsetY_(0),
      dragLastX_(0), dragLastY_(0), dragging_(false), dragMoved_(false), ready_(false) {
    for (uint8_t i = 0; i < kMaxNameplates; ++i) nameplateLbl_[i] = nullptr;
}

IsoRenderer::~IsoRenderer() { shutdown(); }

bool IsoRenderer::init(lv_obj_t* parent, IsoTileTapCallback onTileTap, void* userData) {
    shutdown();
    if (!parent) return false;
    const size_t bufBytes = LV_CANVAS_BUF_SIZE_TRUE_COLOR(kIsoCanvasW, kIsoCanvasH);
    canvasBuf_ = static_cast<lv_color_t*>(ps_malloc(bufBytes));
    if (!canvasBuf_) return false;

    onTileTap_ = onTileTap; userData_ = userData;
    canvas_ = lv_canvas_create(parent);
    lv_canvas_set_buffer(canvas_, canvasBuf_, kIsoCanvasW, kIsoCanvasH, LV_IMG_CF_TRUE_COLOR);
    lv_obj_center(canvas_);
    lv_obj_add_flag(canvas_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(canvas_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(canvas_, onCanvasEvent, LV_EVENT_PRESSED, this);
    lv_obj_add_event_cb(canvas_, onCanvasEvent, LV_EVENT_PRESSING, this);
    lv_obj_add_event_cb(canvas_, onCanvasEvent, LV_EVENT_RELEASED, this);
    lv_obj_add_event_cb(canvas_, onCanvasEvent, LV_EVENT_PRESS_LOST, this);

    for (uint8_t i = 0; i < kMaxNameplates; ++i) {
        nameplateLbl_[i] = lv_label_create(canvas_);
        lv_obj_set_style_text_font(nameplateLbl_[i], UiTheme::fontSmall(), LV_PART_MAIN);
        lv_obj_set_style_text_color(nameplateLbl_[i], lv_color_hex(UiColors::kTextParchment), LV_PART_MAIN);
        lv_obj_set_style_bg_color(nameplateLbl_[i], lv_color_hex(0x0E0A14), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(nameplateLbl_[i], LV_OPA_80, LV_PART_MAIN);
        lv_obj_set_style_radius(nameplateLbl_[i], 4, LV_PART_MAIN);
        lv_obj_set_style_pad_left(nameplateLbl_[i], 4, LV_PART_MAIN);
        lv_obj_set_style_pad_right(nameplateLbl_[i], 4, LV_PART_MAIN);
        lv_obj_add_flag(nameplateLbl_[i], LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(nameplateLbl_[i], LV_OBJ_FLAG_CLICKABLE);
    }

    popupLabel_ = lv_label_create(canvas_);
    lv_obj_set_style_text_font(popupLabel_, UiTheme::fontMedium(), LV_PART_MAIN);
    lv_obj_set_style_text_color(popupLabel_, lv_color_hex(UiColors::kGold), LV_PART_MAIN);
    lv_obj_set_style_bg_color(popupLabel_, lv_color_hex(0x120B18), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(popupLabel_, LV_OPA_90, LV_PART_MAIN);
    lv_obj_set_style_border_color(popupLabel_, lv_color_hex(UiColors::kGold), LV_PART_MAIN);
    lv_obj_set_style_border_width(popupLabel_, 1, LV_PART_MAIN);
    lv_obj_set_style_radius(popupLabel_, 5, LV_PART_MAIN);
    lv_obj_set_style_pad_left(popupLabel_, 7, LV_PART_MAIN);
    lv_obj_set_style_pad_right(popupLabel_, 7, LV_PART_MAIN);
    lv_obj_add_flag(popupLabel_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(popupLabel_, LV_OBJ_FLAG_CLICKABLE);

    clearBuffer(lv_color_hex(kBiomes[1].bgHex));
    lv_obj_add_flag(canvas_, LV_OBJ_FLAG_HIDDEN);
    ready_ = true;
    return true;
}

void IsoRenderer::shutdown() {
    if (canvas_) {
        lv_anim_del(canvas_, execShakeX);
        if (popupLabel_) { lv_anim_del(popupLabel_, execPopupY); lv_anim_del(popupLabel_, execPopupOpa); }
        lv_obj_del(canvas_);
        canvas_ = nullptr; popupLabel_ = nullptr;
        for (uint8_t i = 0; i < kMaxNameplates; ++i) nameplateLbl_[i] = nullptr;
    }
    if (canvasBuf_) { std::free(canvasBuf_); canvasBuf_ = nullptr; }
    onTileTap_ = nullptr; userData_ = nullptr; ready_ = false;
}

bool IsoRenderer::isReady() const { return ready_; }

void IsoRenderer::setVisible(bool visible) {
    if (!ready_ || !canvas_) return;
    if (visible) {
        lv_obj_clear_flag(canvas_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(canvas_);
        if (popupLabel_ && !lv_obj_has_flag(popupLabel_, LV_OBJ_FLAG_HIDDEN)) lv_obj_move_foreground(popupLabel_);
    } else {
        for (uint8_t i = 0; i < kMaxNameplates; ++i) if (nameplateLbl_[i]) lv_obj_add_flag(nameplateLbl_[i], LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(canvas_, LV_OBJ_FLAG_HIDDEN);
    }
}

bool IsoRenderer::isVisible() const { return ready_ && canvas_ && !lv_obj_has_flag(canvas_, LV_OBJ_FLAG_HIDDEN); }

void IsoRenderer::setPanOffset(int32_t panX, int32_t panY) {
    panOffsetX_ = clampVal(panX, -kMaxPanX, kMaxPanX);
    panOffsetY_ = clampVal(panY, -kMaxPanY, kMaxPanY);
}

void IsoRenderer::resetPanOffset() { panOffsetX_ = 0; panOffsetY_ = 0; }

void IsoRenderer::updateCameraFollow(const IsoRoomState& room) {
    if (room.entityCount == 0U || !room.entities[0].alive) { camOffsetX_ = 0; camOffsetY_ = 0; return; }
    const int32_t rawX = kBaseOriginX + (static_cast<int32_t>(room.entities[0].col) - static_cast<int32_t>(room.entities[0].row)) * kTileHalfW;
    const int32_t rawY = kBaseOriginY + (static_cast<int32_t>(room.entities[0].col) + static_cast<int32_t>(room.entities[0].row)) * kTileHalfH;
    camOffsetX_ = clampVal((kIsoCanvasW / 2) - rawX, -kMaxPanX / 2, kMaxPanX / 2);
    camOffsetY_ = clampVal((kIsoCanvasH / 2) - rawY, -kMaxPanY / 2, kMaxPanY / 2);
}

void IsoRenderer::render(const IsoRoomState& room) {
    if (!ready_ || !canvasBuf_ || !canvas_) return;
    if (!dragging_) updateCameraFollow(room);
    clearBuffer(lv_color_hex(biomeForFloor(room.floorNum).bgHex));
    for (uint8_t row = 0; row < kIsoRows; ++row) {
        for (uint8_t col = 0; col < kIsoCols; ++col) {
            drawTile(room, col, row);
            const int8_t entIdx = findEntityAt(room, col, row);
            if (entIdx >= 0) drawEntity(room.entities[entIdx], room.vis[row][col]);
        }
    }
    applyRadialTorchGlow(room);
    applyBiomeVignette(room.floorNum);
    syncNameplates(room);
    if (popupLabel_ && !lv_obj_has_flag(popupLabel_, LV_OBJ_FLAG_HIDDEN)) lv_obj_move_foreground(popupLabel_);
    lv_obj_invalidate(canvas_);
}

void IsoRenderer::syncNameplates(const IsoRoomState& room) {
    uint8_t plateIdx = 0;
    for (uint8_t i = 0; i < room.entityCount && i < kIsoMaxEntities && plateIdx < kMaxNameplates; ++i) {
        const IsoEntity& e = room.entities[i];
        if (!e.alive || e.kind == IsoEntityKind::kHero || e.kind == IsoEntityKind::kCat || e.kind == IsoEntityKind::kAlly) continue;
        if (room.vis[e.row][e.col] != IsoVisibility::kLit) continue;
        lv_obj_t* lbl = nameplateLbl_[plateIdx++];
        if (!lbl) continue;
        int32_t cx = 0, cy = 0; tileToScreen(e.col, e.row, cx, cy);
        const bool isBoss = (e.kind == IsoEntityKind::kBoss);
        if (isBoss) lv_label_set_text_fmt(lbl, "* %s *", e.name); else lv_label_set_text(lbl, e.name);
        lv_obj_set_style_text_color(lbl, lv_color_hex(isBoss ? UiColors::kGold : UiColors::kTextParchment), LV_PART_MAIN);
        lv_obj_set_style_border_color(lbl, lv_color_hex(isBoss ? UiColors::kGold : UiColors::kCrimson), LV_PART_MAIN);
        lv_obj_set_style_border_width(lbl, 1, LV_PART_MAIN);
        lv_obj_set_pos(lbl, static_cast<lv_coord_t>(cx - 36), static_cast<lv_coord_t>(isBoss ? (cy - 82) : (cy - 68)));
        lv_obj_clear_flag(lbl, LV_OBJ_FLAG_HIDDEN); lv_obj_move_foreground(lbl);
    }
    for (; plateIdx < kMaxNameplates; ++plateIdx) if (nameplateLbl_[plateIdx]) lv_obj_add_flag(nameplateLbl_[plateIdx], LV_OBJ_FLAG_HIDDEN);
}

void IsoRenderer::showPopup(uint8_t col, uint8_t row, const char* text, uint32_t colorHex) {
    if (!ready_ || !popupLabel_ || !text) return;
    int32_t cx = 0, cy = 0; tileToScreen(col, row, cx, cy);
    const int32_t startY = clampVal(cy - 92, 6, kIsoCanvasH - 36);
    const int32_t endY   = clampVal(cy - 122, 4, kIsoCanvasH - 42);
    lv_anim_del(popupLabel_, execPopupY); lv_anim_del(popupLabel_, execPopupOpa);
    lv_label_set_text(popupLabel_, text);
    lv_obj_set_style_text_color(popupLabel_, lv_color_hex(colorHex), LV_PART_MAIN);
    lv_obj_set_style_border_color(popupLabel_, lv_color_hex(colorHex), LV_PART_MAIN);
    lv_obj_set_pos(popupLabel_, static_cast<lv_coord_t>(clampVal(cx - 38, 6, kIsoCanvasW - 92)), static_cast<lv_coord_t>(startY));
    lv_obj_set_style_opa(popupLabel_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_clear_flag(popupLabel_, LV_OBJ_FLAG_HIDDEN); lv_obj_move_foreground(popupLabel_);
    lv_anim_t ay; lv_anim_init(&ay); lv_anim_set_var(&ay, popupLabel_); lv_anim_set_exec_cb(&ay, execPopupY);
    lv_anim_set_values(&ay, startY, endY); lv_anim_set_time(&ay, 780); lv_anim_set_path_cb(&ay, lv_anim_path_ease_out); lv_anim_start(&ay);
    lv_anim_t ao; lv_anim_init(&ao); lv_anim_set_var(&ao, popupLabel_); lv_anim_set_exec_cb(&ao, execPopupOpa);
    lv_anim_set_values(&ao, LV_OPA_COVER, LV_OPA_TRANSP); lv_anim_set_delay(&ao, 440); lv_anim_set_time(&ao, 340); lv_anim_set_ready_cb(&ao, onPopupDone); lv_anim_start(&ao);
}

void IsoRenderer::triggerShake() {
    if (!ready_ || !canvas_) return;
    lv_anim_del(canvas_, execShakeX);
    lv_anim_t a; lv_anim_init(&a); lv_anim_set_var(&a, canvas_); lv_anim_set_exec_cb(&a, execShakeX);
    lv_anim_set_values(&a, -5, 5); lv_anim_set_time(&a, 45); lv_anim_set_playback_time(&a, 45); lv_anim_set_repeat_count(&a, 2);
    lv_anim_set_ready_cb(&a, [](lv_anim_t* anim) { lv_obj_set_style_translate_x(static_cast<lv_obj_t*>(anim->var), 0, LV_PART_MAIN); });
    lv_anim_start(&a);
}

bool IsoRenderer::screenToTile(lv_coord_t localX, lv_coord_t localY, uint8_t& outCol, uint8_t& outRow) const {
    const int32_t ox = kBaseOriginX + camOffsetX_ + panOffsetX_;
    const int32_t oy = kBaseOriginY + camOffsetY_ + panOffsetY_;
    const float fx = static_cast<float>(localX - ox) / static_cast<float>(kTileHalfW);
    const float fy = static_cast<float>(localY - oy) / static_cast<float>(kTileHalfH);
    const int32_t col = static_cast<int32_t>(std::floor(0.5f * (fx + fy) + 0.5f));
    const int32_t row = static_cast<int32_t>(std::floor(0.5f * (fy - fx) + 0.5f));
    if (col < 0 || col >= kIsoCols || row < 0 || row >= kIsoRows) return false;
    outCol = static_cast<uint8_t>(col); outRow = static_cast<uint8_t>(row); return true;
}

void IsoRenderer::tileToScreen(uint8_t col, uint8_t row, int32_t& outCx, int32_t& outCy) const {
    const int32_t ox = kBaseOriginX + camOffsetX_ + panOffsetX_;
    const int32_t oy = kBaseOriginY + camOffsetY_ + panOffsetY_;
    outCx = ox + (static_cast<int32_t>(col) - static_cast<int32_t>(row)) * kTileHalfW;
    outCy = oy + (static_cast<int32_t>(col) + static_cast<int32_t>(row)) * kTileHalfH;
}

void IsoRenderer::resetRoom(IsoRoomState& room) {
    room.floorNum = 1; room.roomNum = 1; room.torchRadius = 2;
    room.selectedCol = -1; room.selectedRow = -1; room.entityCount = 0;
    room.sceneryTapped = false; room.fenceUsed = false; room.catAdopted = false;
    for (uint8_t r = 0; r < kIsoRows; ++r)
        for (uint8_t c = 0; c < kIsoCols; ++c) {
            room.tiles[r][c] = IsoTileType::kFloor; room.vis[r][c] = IsoVisibility::kUnseen;
            room.explored[r][c] = false; room.highlights[r][c] = IsoHighlight::kNone;
        }
    for (uint8_t i = 0; i < kIsoMaxEntities; ++i) room.entities[i] = IsoEntity{};
}

void IsoRenderer::clearHighlights(IsoRoomState& room) {
    for (uint8_t r = 0; r < kIsoRows; ++r) for (uint8_t c = 0; c < kIsoCols; ++c) room.highlights[r][c] = IsoHighlight::kNone;
}

void IsoRenderer::updateFogOfWar(IsoRoomState& room, uint8_t originCol, uint8_t originRow) {
    for (uint8_t r = 0; r < kIsoRows; ++r) {
        for (uint8_t c = 0; c < kIsoCols; ++c) {
            const int32_t dist = std::abs(static_cast<int32_t>(c) - originCol) + std::abs(static_cast<int32_t>(r) - originRow);
            if (dist <= static_cast<int32_t>(room.torchRadius)) {
                room.vis[r][c] = IsoVisibility::kLit;
                room.explored[r][c] = true;
            } else if (room.explored[r][c]) {
                room.vis[r][c] = IsoVisibility::kShrouded;
            } else {
                room.vis[r][c] = IsoVisibility::kUnseen;
            }
        }
    }
}

void IsoRenderer::buildCellarDemoRoom(IsoRoomState& room, const char* heroName, uint16_t heroHp,
                                      const MonsterDef* mobA, const MonsterDef* mobB) {
    resetRoom(room);
    room.tiles[1][2] = IsoTileType::kWall; room.tiles[2][3] = IsoTileType::kWater;
    room.tiles[4][2] = IsoTileType::kPit; room.tiles[1][4] = IsoTileType::kSecretFlagstone;
    room.tiles[3][4] = IsoTileType::kSecretRugGrate; room.tiles[2][5] = IsoTileType::kSecretRunePlate;
    room.tiles[2][kIsoCols - 1U] = IsoTileType::kDoorOpen; room.tiles[0][kIsoCols - 1U] = IsoTileType::kChestClosed;
    room.tiles[4][kIsoCols - 1U] = IsoTileType::kAleStop;

    IsoEntity& hero = room.entities[room.entityCount++];
    hero.kind = IsoEntityKind::kHero; hero.col = 0; hero.row = 1;
    hero.hp = heroHp ? heroHp : 24U; hero.maxHp = hero.hp; hero.accentHex = UiColors::kArcane;
    copyStr(hero.name, sizeof(hero.name), (heroName && heroName[0]) ? heroName : "Hero");

    IsoEntity& foe1 = room.entities[room.entityCount++];
    foe1.kind = (mobA && mobA->isBoss) ? IsoEntityKind::kBoss : IsoEntityKind::kMonster;
    foe1.col = 4; foe1.row = 1; foe1.hp = mobA ? mobA->maxHp : 15U; foe1.maxHp = foe1.hp;
    foe1.accentHex = UiColors::kCrimson; foe1.intent = EnemyIntent::kAttack; foe1.intentVal = 4;
    copyStr(foe1.name, sizeof(foe1.name), mobA ? mobA->name : "Goblin Bouncer");

    IsoEntity& foe2 = room.entities[room.entityCount++];
    foe2.kind = (mobB && mobB->isBoss) ? IsoEntityKind::kBoss : IsoEntityKind::kMonster;
    foe2.col = 4; foe2.row = 4; foe2.hp = mobB ? mobB->maxHp : 18U; foe2.maxHp = foe2.hp;
    foe2.accentHex = (foe2.kind == IsoEntityKind::kBoss) ? UiColors::kViolet : 0xD97724;
    foe2.intent = EnemyIntent::kPoison; foe2.intentVal = 3;
    copyStr(foe2.name, sizeof(foe2.name), mobB ? mobB->name : "Mimic Keg");
    updateFogOfWar(room, hero.col, hero.row);
}

const char* IsoRenderer::tileTypeName(IsoTileType type) {
    switch (type) {
        case IsoTileType::kWall: return "Stone Pillar"; case IsoTileType::kCrackedWall: return "Cracked Pillar";
        case IsoTileType::kDoorClosed: case IsoTileType::kDoorOpen: return "Stone Steps Down";
        case IsoTileType::kChestClosed: return "Loot Chest (Sealed)"; case IsoTileType::kChestOpen: return "Loot Chest (Looted)";
        case IsoTileType::kTrap: return "Spike Pressure Plate"; case IsoTileType::kWetFloor: return "Slick Ale Spill";
        case IsoTileType::kWater: return "Cellar Water"; case IsoTileType::kPit: return "Deep Chasm";
        case IsoTileType::kAleStop: return "Ale Stop Keg Shrine"; case IsoTileType::kExplosiveKeg: return "High-Proof Keg";
        case IsoTileType::kScorched: return "Scorched Stone"; case IsoTileType::kDebris: return "Splintered Debris";
        case IsoTileType::kShadyFence: return "The Shady Fence"; case IsoTileType::kScenery: return "Cellar Chalkboard";
        case IsoTileType::kSecretFlagstone: return "Cracked Flagstone Secret";
        case IsoTileType::kSecretRugGrate: return "Suspicious Grate Secret";
        case IsoTileType::kSecretRunePlate: return "Rune Pressure Plate";
        default: return "Cellar Flagstone";
    }
}

const char* IsoRenderer::intentName(EnemyIntent intent) {
    switch (intent) {
        case EnemyIntent::kAttack: return "ATK"; case EnemyIntent::kCharge: return "CHARGE";
        case EnemyIntent::kHeal: return "HEAL"; case EnemyIntent::kPoison: return "POISON";
        case EnemyIntent::kSummon: return "SUMMON"; default: return "IDLE";
    }
}

int8_t IsoRenderer::findEntityAt(const IsoRoomState& room, uint8_t col, uint8_t row) {
    for (uint8_t i = 0; i < room.entityCount && i < kIsoMaxEntities; ++i)
        if (room.entities[i].alive && room.entities[i].col == col && room.entities[i].row == row) return static_cast<int8_t>(i);
    return -1;
}

void IsoRenderer::clearBuffer(lv_color_t color) { std::fill(canvasBuf_, canvasBuf_ + static_cast<size_t>(kIsoCanvasW) * kIsoCanvasH, color); }

void IsoRenderer::applyRadialTorchGlow(const IsoRoomState& room) {
    if (room.entityCount == 0U || !room.entities[0].alive) return;
    int32_t hx = 0, hy = 0; tileToScreen(room.entities[0].col, room.entities[0].row, hx, hy);
    const int32_t glowR = 54 + static_cast<int32_t>(room.torchRadius) * 26;
    const lv_color_t warm = lv_color_hex(0xFFAF3B);
    const int32_t y0 = std::max<int32_t>(0, hy - glowR), y1 = std::min<int32_t>(kIsoCanvasH - 1, hy + glowR);
    const int32_t x0 = std::max<int32_t>(0, hx - glowR), x1 = std::min<int32_t>(kIsoCanvasW - 1, hx + glowR);
    for (int32_t py = y0; py <= y1; ++py) {
        const int32_t dy = py - hy; lv_color_t* rp = canvasBuf_ + py * kIsoCanvasW;
        for (int32_t px = x0; px <= x1; ++px) {
            const int32_t dx = px - hx, d2 = dx * dx + dy * dy;
            if (d2 < glowR * glowR) {
                const int32_t dist = static_cast<int32_t>(std::sqrt(static_cast<float>(d2)));
                rp[px] = lv_color_mix(warm, rp[px], static_cast<uint8_t>(((glowR - dist) * 44) / glowR));
            }
        }
    }
}

void IsoRenderer::applyBiomeVignette(uint8_t floorNum) {
    const lv_color_t edgeTint = lv_color_hex(biomeForFloor(floorNum).bgHex);
    constexpr int32_t kBorderW = 12;
    for (int32_t y = 0; y < kIsoCanvasH; ++y) {
        const int32_t dyEdge = std::min<int32_t>(y, kIsoCanvasH - 1 - y);
        lv_color_t* rowPtr = canvasBuf_ + y * kIsoCanvasW;
        for (int32_t x = 0; x < kIsoCanvasW; ++x) {
            const int32_t edgeDist = std::min<int32_t>(std::min<int32_t>(x, kIsoCanvasW - 1 - x), dyEdge);
            if (edgeDist < kBorderW) rowPtr[x] = lv_color_mix(edgeTint, rowPtr[x], static_cast<uint8_t>(((kBorderW - edgeDist) * 135) / kBorderW));
        }
    }
}

void IsoRenderer::putPixel(int32_t x, int32_t y, lv_color_t color) { if (x >= 0 && x < kIsoCanvasW && y >= 0 && y < kIsoCanvasH) canvasBuf_[y * kIsoCanvasW + x] = color; }

void IsoRenderer::fillRect(int32_t x, int32_t y, int32_t w, int32_t h, lv_color_t color) {
    const int32_t x0 = std::max<int32_t>(0, x), y0 = std::max<int32_t>(0, y);
    const int32_t x1 = std::min<int32_t>(kIsoCanvasW - 1, x + w - 1), y1 = std::min<int32_t>(kIsoCanvasH - 1, y + h - 1);
    for (int32_t py = y0; py <= y1; ++py) { lv_color_t* r = canvasBuf_ + py * kIsoCanvasW; for (int32_t px = x0; px <= x1; ++px) r[px] = color; }
}

void IsoRenderer::drawLine(int32_t x0, int32_t y0, int32_t x1, int32_t y1, lv_color_t color) {
    const int32_t dx = std::abs(x1 - x0), sx = (x0 < x1) ? 1 : -1, dy = -std::abs(y1 - y0), sy = (y0 < y1) ? 1 : -1;
    int32_t err = dx + dy;
    while (true) { putPixel(x0, y0, color); if (x0 == x1 && y0 == y1) break; const int32_t e2 = 2 * err; if (e2 >= dy) { err += dy; x0 += sx; } if (e2 <= dx) { err += dx; y0 += sy; } }
}

void IsoRenderer::fillCircle(int32_t cx, int32_t cy, int32_t radius, lv_color_t color) {
    const int32_t r2 = radius * radius;
    for (int32_t dy = -radius; dy <= radius; ++dy) for (int32_t dx = -radius; dx <= radius; ++dx) if (dx * dx + dy * dy <= r2) putPixel(cx + dx, cy + dy, color);
}

void IsoRenderer::fillDiamond(int32_t cx, int32_t cy, int32_t halfW, int32_t halfH, lv_color_t color) {
    if (halfW <= 0 || halfH <= 0) return;
    for (int32_t dy = -halfH; dy <= halfH; ++dy) {
        const int32_t py = cy + dy; if (py < 0 || py >= kIsoCanvasH) continue;
        const int32_t span = (halfW * (halfH - std::abs(dy))) / halfH;
        const int32_t x0 = std::max<int32_t>(0, cx - span), x1 = std::min<int32_t>(kIsoCanvasW - 1, cx + span);
        lv_color_t* r = canvasBuf_ + py * kIsoCanvasW; for (int32_t px = x0; px <= x1; ++px) r[px] = color;
    }
}

void IsoRenderer::drawDiamondOutline(int32_t cx, int32_t cy, int32_t halfW, int32_t halfH, lv_color_t color) {
    drawLine(cx, cy - halfH, cx + halfW, cy, color); drawLine(cx + halfW, cy, cx, cy + halfH, color);
    drawLine(cx, cy + halfH, cx - halfW, cy, color); drawLine(cx - halfW, cy, cx, cy - halfH, color);
}

void IsoRenderer::fillIsoExtrusion(int32_t cx, int32_t cy, int32_t halfW, int32_t halfH, int32_t depth, lv_color_t leftColor, lv_color_t rightColor) {
    if (halfW <= 0 || depth <= 0) return;
    for (int32_t dx = -halfW; dx <= halfW; ++dx) {
        const int32_t px = cx + dx; if (px < 0 || px >= kIsoCanvasW) continue;
        const int32_t edgeY = cy + ((halfW - std::abs(dx)) * halfH) / halfW;
        const lv_color_t c = (dx <= 0) ? leftColor : rightColor;
        const int32_t y0 = std::max<int32_t>(0, edgeY), y1 = std::min<int32_t>(kIsoCanvasH - 1, edgeY + depth - 1);
        for (int32_t py = y0; py <= y1; ++py) canvasBuf_[py * kIsoCanvasW + px] = c;
    }
}

void IsoRenderer::drawTile(const IsoRoomState& room, uint8_t col, uint8_t row) {
    int32_t cx = 0, cy = 0; tileToScreen(col, row, cx, cy);
    const BiomePalette& bio = biomeForFloor(room.floorNum);
    const IsoVisibility vis = room.vis[row][col]; const bool seen = room.explored[row][col]; const IsoTileType type = room.tiles[row][col];
    if (!seen && vis == IsoVisibility::kUnseen) { fillDiamond(cx, cy, kTileHalfW - 1, kTileHalfH - 1, lv_color_hex(kUnseenHex)); drawDiamondOutline(cx, cy, kTileHalfW - 1, kTileHalfH - 1, lv_color_hex(0x181322)); return; }
    if (type == IsoTileType::kPit) {
        fillDiamond(cx, cy, kTileHalfW - 1, kTileHalfH - 1, lv_color_hex(kPitHex));
        drawDiamondOutline(cx, cy, kTileHalfW - 2, kTileHalfH - 2, shadeForMemory(lv_color_hex(0x5A3A6E), vis, seen));
        drawDiamondOutline(cx, cy, kTileHalfW - 6, kTileHalfH - 4, shadeForMemory(lv_color_hex(0x23172E), vis, seen));
        return;
    }
    if (type == IsoTileType::kWall || type == IsoTileType::kCrackedWall) {
        const int32_t topY = cy - kWallRise, colHalfW = 24, colHalfH = 11;
        fillIsoExtrusion(cx, topY, colHalfW, colHalfH, kWallRise + kTileDepth, shadeForMemory(lv_color_hex(bio.wallLeftHex), vis, seen), shadeForMemory(lv_color_hex(bio.wallRightHex), vis, seen));
        fillDiamond(cx, topY, colHalfW + 3, colHalfH + 2, shadeForMemory(lv_color_hex(bio.wallTopHex), vis, seen));
        drawDiamondOutline(cx, topY, colHalfW + 3, colHalfH + 2, shadeForMemory(lv_color_hex(UiColors::kBorderBrass), vis, seen));
        return;
    }
    const bool alt = ((col + row) & 1U) != 0U;
    lv_color_t topColor = shadeForMemory(lv_color_hex(alt ? bio.stoneLightHex : bio.stoneDarkHex), vis, seen);
    if (type == IsoTileType::kWater) topColor = shadeForMemory(lv_color_hex(0x1D5E7E), vis, seen);
    const IsoHighlight hi = room.highlights[row][col];
    if (hi == IsoHighlight::kMove) topColor = lv_color_mix(lv_color_hex(UiColors::kEmerald), topColor, 95);
    else if (hi == IsoHighlight::kAttack) topColor = lv_color_mix(lv_color_hex(UiColors::kCrimson), topColor, 110);
    else if (hi == IsoHighlight::kHazard) topColor = lv_color_mix(lv_color_hex(UiColors::kViolet), topColor, 100);
    fillIsoExtrusion(cx, cy, kTileHalfW - 1, kTileHalfH - 1, kTileDepth, shadeForMemory(lv_color_hex(bio.stoneLeftHex), vis, seen), shadeForMemory(lv_color_hex(bio.stoneRightHex), vis, seen));
    fillDiamond(cx, cy, kTileHalfW - 1, kTileHalfH - 1, topColor);
    drawDiamondOutline(cx, cy, kTileHalfW - 1, kTileHalfH - 1, shadeForMemory(lv_color_hex(0x4D4663), vis, seen));
    drawTileProp(type, seen || vis != IsoVisibility::kUnseen, cx, cy);
    const bool isSel = (room.selectedCol == static_cast<int8_t>(col) && room.selectedRow == static_cast<int8_t>(row)) || (hi == IsoHighlight::kSelected);
    if (isSel) { const lv_color_t gold = lv_color_hex(UiColors::kGold); drawDiamondOutline(cx, cy, kTileHalfW - 3, kTileHalfH - 2, gold); drawDiamondOutline(cx, cy, kTileHalfW - 5, kTileHalfH - 3, gold); }
    else if (hi != IsoHighlight::kNone) { drawDiamondOutline(cx, cy, kTileHalfW - 3, kTileHalfH - 2, lv_color_hex(hi == IsoHighlight::kMove ? UiColors::kEmerald : (hi == IsoHighlight::kAttack ? UiColors::kCrimson : UiColors::kViolet))); }
}

void IsoRenderer::drawTileProp(IsoTileType type, bool isExplored, int32_t cx, int32_t cy) {
    const IsoVisibility v = isExplored ? IsoVisibility::kShrouded : IsoVisibility::kLit;
    if (type == IsoTileType::kWater) { fillDiamond(cx, cy, 42, 16, shadeForMemory(lv_color_hex(0x277CA6), v, true)); drawLine(cx - 18, cy - 2, cx + 10, cy - 2, shadeForMemory(lv_color_hex(0x8FE3FF), v, true)); drawLine(cx - 8, cy + 5, cx + 20, cy + 5, shadeForMemory(lv_color_hex(0x8FE3FF), v, true)); }
    else if (type == IsoTileType::kSecretFlagstone) { const lv_color_t s = shadeForMemory(lv_color_hex(UiColors::kGold), v, true); drawLine(cx - 14, cy - 4, cx + 2, cy + 3, s); drawLine(cx + 2, cy + 3, cx + 12, cy - 5, s); drawLine(cx, cy + 3, cx - 5, cy + 10, s); }
    else if (type == IsoTileType::kSecretRugGrate) { fillDiamond(cx, cy, 24, 10, shadeForMemory(lv_color_hex(0x592632), v, true)); drawDiamondOutline(cx, cy, 24, 10, shadeForMemory(lv_color_hex(UiColors::kGold), v, true)); drawLine(cx - 10, cy, cx + 10, cy, shadeForMemory(lv_color_hex(0x16121C), v, true)); }
    else if (type == IsoTileType::kSecretRunePlate) { fillDiamond(cx, cy, 20, 8, shadeForMemory(lv_color_hex(0x294D6E), v, true)); drawDiamondOutline(cx, cy, 20, 8, shadeForMemory(lv_color_hex(UiColors::kArcane), v, true)); fillCircle(cx, cy, 3, shadeForMemory(lv_color_hex(UiColors::kGold), v, true)); }
    else if (type == IsoTileType::kDoorClosed || type == IsoTileType::kDoorOpen) {
        const lv_color_t stLight = shadeForMemory(lv_color_hex(0x9A8F7A), v, true), stDark = shadeForMemory(lv_color_hex(0x595144), v, true);
        for (int32_t s = 0; s < 4; ++s) fillRect(cx - 18 + s * 2, cy - 16 + s * 6, 36 - s * 4, 4, (s & 1) ? stDark : stLight);
        drawLine(cx, cy + 10, cx, cy + 16, shadeForMemory(lv_color_hex(UiColors::kGold), v, true));
    } else if (type == IsoTileType::kWetFloor) { fillDiamond(cx, cy, 34, 14, shadeForMemory(lv_color_hex(0x286D8F), v, true)); }
    else if (type == IsoTileType::kScorched) { fillDiamond(cx, cy, 30, 12, shadeForMemory(lv_color_hex(0x161114), v, true)); }
    else if (type == IsoTileType::kDebris) { const lv_color_t wd = shadeForMemory(lv_color_hex(0x6E4726), v, true); fillRect(cx - 14, cy - 3, 12, 4, wd); fillRect(cx + 2, cy - 5, 10, 4, wd); }
    else if (type == IsoTileType::kTrap) { fillDiamond(cx, cy, 24, 10, shadeForMemory(lv_color_hex(0x524C61), v, true)); const lv_color_t sp = shadeForMemory(lv_color_hex(0xE2DFEE), v, true); fillRect(cx - 10, cy - 5, 4, 6, sp); fillRect(cx + 6, cy - 5, 4, 6, sp); }
    else if (type == IsoTileType::kExplosiveKeg) { fillRect(cx - 13, cy - 23, 26, 23, shadeForMemory(lv_color_hex(0x8A2525), v, true)); fillRect(cx - 14, cy - 19, 28, 3, shadeForMemory(lv_color_hex(UiColors::kGold), v, true)); }
    else if (type == IsoTileType::kShadyFence) { fillRect(cx - 14, cy - 24, 28, 24, shadeForMemory(lv_color_hex(0x3A244A), v, true)); fillCircle(cx, cy - 28, 7, shadeForMemory(lv_color_hex(0x22142E), v, true)); }
    else if (type == IsoTileType::kScenery) { fillRect(cx - 13, cy - 24, 26, 18, shadeForMemory(lv_color_hex(0x262936), v, true)); fillRect(cx - 8, cy - 18, 16, 2, shadeForMemory(lv_color_hex(0xDCD8C8), v, true)); }
    else if (type == IsoTileType::kChestClosed || type == IsoTileType::kChestOpen) { const lv_color_t wood = shadeForMemory(lv_color_hex(0x7A4B24), v, true), brass = shadeForMemory(lv_color_hex(UiColors::kGold), v, true); fillRect(cx - 16, cy - 16, 32, 18, wood); fillRect(cx - 16, cy - 16, 32, 4, brass); if (type == IsoTileType::kChestOpen) fillRect(cx - 13, cy - 12, 26, 8, lv_color_hex(0x140E0A)); }
    else if (type == IsoTileType::kAleStop) { fillDiamond(cx, cy, 32, 13, shadeForMemory(lv_color_hex(0x523915), v, true)); fillRect(cx - 13, cy - 22, 26, 22, shadeForMemory(lv_color_hex(0x8C5320), v, true)); fillCircle(cx, cy - 26, 5, shadeForMemory(lv_color_hex(UiColors::kGold), v, true)); }
}

void IsoRenderer::drawFriendlySprite(const IsoEntity& entity, int32_t cx, int32_t cy) {
    const lv_color_t accent = lv_color_hex(entity.accentHex), dark = lv_color_mix(accent, lv_color_black(), 120), light = lv_color_mix(accent, lv_color_white(), 180), gold = lv_color_hex(UiColors::kGold);
    fillRect(cx - 14, cy - 29, 28, 29, dark); fillRect(cx - 10, cy - 25, 20, 21, accent); fillRect(cx - 15, cy - 27, 30, 4, gold); fillCircle(cx, cy - 36, 10, light);
    switch (entity.heroStyle) {
        case HeroSpriteStyle::kHexSlinger: fillRect(cx - 12, cy - 43, 24, 3, gold); fillRect(cx - 7, cy - 49, 14, 6, dark); drawLine(cx + 14, cy - 17, cx + 24, cy - 22, gold); break;
        case HeroSpriteStyle::kBackAlleyBastard: fillRect(cx - 12, cy - 42, 24, 4, lv_color_hex(0x2A2338)); drawLine(cx - 14, cy - 14, cx - 22, cy - 26, lv_color_hex(0xE2DFEE)); break;
        case HeroSpriteStyle::kPlagueBarber: fillCircle(cx, cy - 36, 10, lv_color_hex(0x5E576E)); fillRect(cx - 2, cy - 35, 5, 7, gold); drawLine(cx + 16, cy - 10, cx + 16, cy - 34, lv_color_hex(0x8CE642)); break;
        case HeroSpriteStyle::kTaxCollector: fillRect(cx - 10, cy - 47, 20, 7, gold); fillRect(cx - 17, cy - 17, 7, 8, gold); break;
        case HeroSpriteStyle::kBarrelMancer: fillRect(cx - 14, cy - 27, 28, 25, lv_color_hex(0x8C5320)); fillRect(cx - 15, cy - 22, 30, 3, gold); fillCircle(cx + 18, cy - 29, 5, lv_color_hex(0xFF8C24)); break;
        case HeroSpriteStyle::kDoomBard: drawLine(cx - 10, cy - 43, cx - 18, cy - 54, lv_color_hex(UiColors::kViolet)); fillRect(cx + 14, cy - 29, 7, 15, gold); break;
        case HeroSpriteStyle::kFeralJanitor: drawLine(cx + 16, cy - 4, cx + 18, cy - 38, lv_color_hex(0x8C5320)); fillRect(cx + 12, cy - 43, 12, 6, lv_color_hex(0xE6DFC8)); break;
        case HeroSpriteStyle::kKegKnight: default: fillRect(cx - 16, cy - 22, 7, 17, gold); break;
    }
    if (entity.dunceCap) { const lv_color_t cap = lv_color_hex(0xF5F0D8); drawLine(cx, cy - 55, cx - 8, cy - 42, cap); drawLine(cx, cy - 55, cx + 8, cy - 42, cap); fillRect(cx - 6, cy - 46, 13, 5, cap); }
}

void IsoRenderer::drawFoeSprite(const IsoEntity& entity, int32_t cx, int32_t cy) {
    const lv_color_t accent = lv_color_hex(entity.accentHex), dark = lv_color_mix(accent, lv_color_black(), 120);
    const bool isBoss = (entity.kind == IsoEntityKind::kBoss);
    const int32_t hw = isBoss ? 19 : 14, bh = isBoss ? 34 : 25;
    if (isBoss) fillDiamond(cx, cy - 16, hw + 9, bh - 4, lv_color_mix(accent, lv_color_black(), 150));
    fillRect(cx - hw, cy - bh, hw * 2, bh, dark); fillCircle(cx, cy - bh - 7, isBoss ? 12 : 9, accent);
    fillRect(cx - 5, cy - bh - 9, 3, 3, lv_color_hex(UiColors::kGold)); fillRect(cx + 2, cy - bh - 9, 3, 3, lv_color_hex(UiColors::kGold));
    if (isBoss) {
        fillRect(cx - 13, cy - bh - 23, 26, 5, lv_color_hex(UiColors::kGold));
        fillRect(cx - 9, cy - bh - 27, 4, 4, lv_color_hex(UiColors::kCrimson)); fillRect(cx + 5, cy - bh - 27, 4, 4, lv_color_hex(UiColors::kCrimson));
        drawLine(cx - hw, cy - bh, cx - hw - 8, cy - bh - 13, lv_color_hex(UiColors::kCrimson)); drawLine(cx + hw, cy - bh, cx + hw + 8, cy - bh - 13, lv_color_hex(UiColors::kCrimson));
    } else if (entity.intent == EnemyIntent::kPoison) { fillCircle(cx + hw + 5, cy - 12, 5, lv_color_hex(0x8CE642)); }
    else if (entity.intent == EnemyIntent::kCharge) { fillRect(cx - hw - 6, cy - 17, 6, 12, lv_color_hex(UiColors::kGold)); }
}

void IsoRenderer::drawEntity(const IsoEntity& entity, IsoVisibility vis) {
    if (!entity.alive) return;
    const bool isFriendly = (entity.kind == IsoEntityKind::kHero || entity.kind == IsoEntityKind::kAlly || entity.kind == IsoEntityKind::kCat);
    if (!isFriendly && vis != IsoVisibility::kLit) return;
    int32_t cx = 0, cy = 0; tileToScreen(entity.col, entity.row, cx, cy);
    fillDiamond(cx, cy + 3, (entity.kind == IsoEntityKind::kCat) ? 16 : 26, 10, lv_color_hex(0x0A0810));
    if (entity.kind == IsoEntityKind::kCat) {
        fillRect(cx - 10, cy - 15, 20, 13, lv_color_hex(0xE68A2E)); fillCircle(cx + 8, cy - 17, 6, lv_color_hex(0xF5A442));
        fillRect(cx + 4, cy - 25, 4, 5, lv_color_hex(0xE68A2E)); fillRect(cx + 10, cy - 25, 4, 5, lv_color_hex(0xE68A2E));
        drawLine(cx - 10, cy - 10, cx - 17, cy - 20, lv_color_hex(0xE68A2E)); return;
    }
    const bool isBoss = (entity.kind == IsoEntityKind::kBoss);
    if (isFriendly) drawFriendlySprite(entity, cx, cy); else drawFoeSprite(entity, cx, cy);

    const int32_t barW = 40, barY = isBoss ? (cy - 65) : (cy - 53);
    const uint16_t maxH = (entity.maxHp > 0U) ? entity.maxHp : 1U;
    const int32_t fillW = static_cast<int32_t>((static_cast<uint32_t>(entity.hp) * (barW - 2)) / maxH);
    fillRect(cx - barW / 2, barY, barW, 7, lv_color_hex(0x160C12));
    if (fillW > 0) fillRect(cx - barW / 2 + 1, barY + 1, std::min(fillW, barW - 2), 5, lv_color_hex(isFriendly ? UiColors::kEmerald : UiColors::kCrimson));
    if (!isFriendly && entity.intent != EnemyIntent::kNone) fillDiamond(cx, barY - 6, 6, 4, lv_color_hex(intentColorHex(entity.intent)));

    int32_t dotX = cx + barW / 2 + 4;
    if (entity.statusMask & kStatusBurning)  { fillRect(dotX, barY + 1, 5, 5, lv_color_hex(0xFF6B24)); dotX += 6; }
    if (entity.statusMask & kStatusPoisoned) { fillRect(dotX, barY + 1, 5, 5, lv_color_hex(0x8CE642)); dotX += 6; }
    if (entity.statusMask & kStatusStunned)  { fillRect(dotX, barY + 1, 5, 5, lv_color_hex(UiColors::kGold)); dotX += 6; }
    if (entity.statusMask & kStatusMarked)   { fillRect(dotX, barY + 1, 5, 5, lv_color_hex(UiColors::kViolet)); dotX += 6; }
    if (entity.statusMask & kStatusTipsy)    { fillRect(dotX, barY + 1, 5, 5, lv_color_hex(UiColors::kArcane)); }
}

lv_color_t IsoRenderer::shadeForMemory(lv_color_t base, IsoVisibility vis, bool isExplored) {
    if (vis == IsoVisibility::kLit) return base;
    if (vis == IsoVisibility::kShrouded || isExplored) return lv_color_mix(base, lv_color_hex(0x09070D), 125);
    return lv_color_hex(kUnseenHex);
}

void IsoRenderer::onCanvasEvent(lv_event_t* e) {
    auto* self = static_cast<IsoRenderer*>(lv_event_get_user_data(e));
    if (!self || !self->canvas_) return;
    lv_indev_t* indev = lv_indev_get_act(); if (!indev) return;
    lv_point_t pt{}; lv_indev_get_point(indev, &pt);
    const lv_event_code_t code = lv_event_get_code(e);

    if (code == LV_EVENT_PRESSED) {
        self->dragging_ = true; self->dragMoved_ = false; self->dragLastX_ = pt.x; self->dragLastY_ = pt.y;
    } else if (code == LV_EVENT_PRESSING && self->dragging_) {
        const int32_t dx = pt.x - self->dragLastX_, dy = pt.y - self->dragLastY_;
        if (std::abs(dx) >= kDragDeadPx || std::abs(dy) >= kDragDeadPx) {
            self->dragMoved_ = true;
            self->setPanOffset(self->panOffsetX_ + dx, self->panOffsetY_ + dy);
            self->dragLastX_ = pt.x; self->dragLastY_ = pt.y;
        }
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        const bool wasTap = self->dragging_ && !self->dragMoved_ && (code == LV_EVENT_RELEASED);
        self->dragging_ = false;
        if (wasTap && self->onTileTap_) {
            lv_area_t area{}; lv_obj_get_coords(self->canvas_, &area);
            uint8_t col = 0, row = 0;
            if (self->screenToTile(static_cast<lv_coord_t>(pt.x - area.x1), static_cast<lv_coord_t>(pt.y - area.y1), col, row)) {
                self->onTileTap_(col, row, self->userData_);
            }
        }
        self->dragMoved_ = false;
    }
}

void IsoRenderer::execShakeX(void* var, int32_t val) { lv_obj_set_style_translate_x(static_cast<lv_obj_t*>(var), static_cast<lv_coord_t>(val), LV_PART_MAIN); }
void IsoRenderer::execPopupY(void* var, int32_t val) { lv_obj_set_y(static_cast<lv_obj_t*>(var), static_cast<lv_coord_t>(val)); }
void IsoRenderer::execPopupOpa(void* var, int32_t val) { lv_obj_set_style_opa(static_cast<lv_obj_t*>(var), static_cast<lv_opa_t>(val), LV_PART_MAIN); }
void IsoRenderer::onPopupDone(lv_anim_t* anim) { lv_obj_add_flag(static_cast<lv_obj_t*>(anim->var), LV_OBJ_FLAG_HIDDEN); }

}  // namespace sunkpint