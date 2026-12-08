#include "UiShell.h"

#include "ExplorationEngine.h"
#include "IsoRenderer.h"
#include "UiTheme.h"

#include <cstdio>
#include <cstdlib>

namespace sunkpint {

static_assert(kDockSlotCount == kStarterDeckSize, "Dock slots must match starter hand size");

namespace {

constexpr lv_coord_t kDragDeadbandPx = 14;
constexpr lv_coord_t kMaxCarouselPx  = 56;
constexpr lv_coord_t kStepShiftStep  = 28;
constexpr uint32_t   kRoomPulseMs    = 260;
constexpr uint32_t   kFloorBannerMs  = 1350;

struct LandmarkSpec {
    TavernLandmark kind;
    const char*    label;
    lv_coord_t     x;
    lv_coord_t     y;
    lv_coord_t     w;
    lv_coord_t     h;
    uint32_t       glowHex;
    uint32_t       bgHex;
};

constexpr LandmarkSpec kLandmarks[kTavernLandmarkCount] = {
    {TavernLandmark::kBarkeep,        "BARKEEP",   265,  46, 170,  76, 0xE5A93C, 0x2B1B12},
    {TavernLandmark::kNoticeBoard,    "BOARD",      46,  42, 152,  76, UiColors::kGold,    0x261E14},
    {TavernLandmark::kHeroAtTable,    "HERO",      250, 218, 210, 118, UiColors::kArcane,  0x172233},
    {TavernLandmark::kStorageTrunk,   "TRUNK",     512, 232, 168,  92, UiColors::kEmerald, 0x152820},
    {TavernLandmark::kCellarStairs,   "CELLAR",    618,  42, 156,  84, UiColors::kCrimson, 0x2C151B},
    {TavernLandmark::kCemeteryPlaque, "CEMETERY",   46, 242, 152,  82, UiColors::kViolet,  0x22172E}
};

constexpr uint32_t kPatronColors[4] = {0x7A4B2A, 0x3B5E7A, 0x6B3B5E, 0x4E6B3B};
constexpr uint32_t kPropColors[3]   = {0x5C3A1E, 0x7A5424, 0x3B4A5E};

uint32_t accentHexForClass(const ClassDef* cls) {
    if (cls == nullptr) return UiColors::kArcane;
    switch (IsoRenderer::spriteStyleFromClassId(cls->id)) {
        case HeroSpriteStyle::kHexSlinger:       return UiColors::kGold;
        case HeroSpriteStyle::kBackAlleyBastard: return 0x8CE642;
        case HeroSpriteStyle::kPlagueBarber:     return UiColors::kEmerald;
        case HeroSpriteStyle::kTaxCollector:     return 0xE5A93C;
        case HeroSpriteStyle::kBarrelMancer:     return 0xFF8C24;
        case HeroSpriteStyle::kDoomBard:         return UiColors::kViolet;
        case HeroSpriteStyle::kFeralJanitor:     return 0xD8CCB8;
        case HeroSpriteStyle::kKegKnight:
        default:                                 return UiColors::kArcane;
    }
}

lv_coord_t clampCarousel(lv_coord_t v) {
    if (v > kMaxCarouselPx) return kMaxCarouselPx;
    if (v < -kMaxCarouselPx) return -kMaxCarouselPx;
    return v;
}

lv_obj_t* makeStaticBox(lv_obj_t* parent, lv_coord_t x, lv_coord_t y,
                        lv_coord_t w, lv_coord_t h, lv_style_t* style) {
    lv_obj_t* obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_add_style(obj, style, LV_PART_MAIN);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    return obj;
}

lv_obj_t* makeLabel(lv_obj_t* parent, const lv_font_t* font,
                    uint32_t colorHex, const char* text) {
    lv_obj_t* lbl = lv_label_create(parent);
    lv_obj_set_style_text_font(lbl, font, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl, lv_color_hex(colorHex), LV_PART_MAIN);
    lv_label_set_text(lbl, text);
    return lbl;
}

lv_obj_t* makeActionBtn(lv_obj_t* parent, lv_coord_t x, lv_coord_t y,
                        lv_coord_t w, lv_coord_t h, lv_style_t* style,
                        const char* labelText, lv_obj_t** outLabel) {
    lv_obj_t* btn = lv_btn_create(parent);
    lv_obj_remove_style_all(btn);
    lv_obj_add_style(btn, style, LV_PART_MAIN);
    lv_obj_add_style(btn, UiTheme::btnPressedStyle(), LV_STATE_PRESSED);
    lv_obj_set_pos(btn, x, y);
    lv_obj_set_size(btn, w, h);
    lv_obj_clear_flag(btn, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t* lbl = makeLabel(btn, UiTheme::fontSmall(), UiColors::kTextParchment, labelText);
    lv_obj_center(lbl);
    if (outLabel != nullptr) *outLabel = lbl;
    return btn;
}

lv_obj_t* makeGlassPill(lv_obj_t* parent, uint32_t borderHex) {
    lv_obj_t* pill = lv_obj_create(parent);
    lv_obj_remove_style_all(pill);
    lv_obj_set_style_bg_color(pill, lv_color_hex(UiColors::kBgPanel), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(pill, LV_OPA_80, LV_PART_MAIN);
    lv_obj_set_style_border_color(pill, lv_color_hex(borderHex), LV_PART_MAIN);
    lv_obj_set_style_border_width(pill, 1, LV_PART_MAIN);
    lv_obj_set_style_radius(pill, 6, LV_PART_MAIN);
    lv_obj_set_style_pad_left(pill, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_right(pill, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_top(pill, 5, LV_PART_MAIN);
    lv_obj_set_style_pad_bottom(pill, 5, LV_PART_MAIN);
    lv_obj_clear_flag(pill, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(pill, LV_OBJ_FLAG_CLICKABLE);
    return pill;
}

}  // namespace

bool UiShell::init(const ShellCallbacks& callbacks) {
    cb_ = callbacks;
    UiTheme::init();

    lv_obj_t* scr = lv_scr_act();
    lv_obj_clean(scr);
    lv_obj_remove_style_all(scr);
    lv_obj_add_style(scr, UiTheme::screenStyle(), LV_PART_MAIN);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    buildTopBar(scr);
    buildStage(scr);
    buildTavernScene(scr);
    buildDungeonHud();
    buildRightPanel(scr);
    buildBottomDock(scr);
    buildDiagnosticsModal(scr);
    buildCardModal(scr);
    buildEncounterModal(scr);
    buildTavernModal(scr);
    buildShameModal(scr);

    initialized_ = true;
    applyModeVisuals();
    return true;
}

void UiShell::setMasterMode(bool isMaster) {
    masterMode_ = isMaster;
    if (initialized_) applyModeVisuals();
}

bool UiShell::isMasterMode() const { return masterMode_; }

void UiShell::setMode(ShellMode mode) {
    if (!initialized_) return;
    closeCardModal();
    closeEncounterModal();
    closeTavernModal();
    closeShameModal();
    setBarkeepSpeaking(false);
    mode_         = mode;
    selectedSlot_ = -1;
    if (mode_ == ShellMode::kTavern) ++tavernVisitSeq_;
    applyCarouselOffset(0, false);
    applyModeVisuals();
}

ShellMode UiShell::mode() const { return mode_; }

void UiShell::setActiveClass(const ClassDef* cls, uint8_t classIdx, uint8_t totalClasses) {
    activeClass_    = cls;
    activeClassIdx_ = classIdx;
    totalClasses_   = totalClasses;
    if (initialized_) {
        refreshTavernScene();
        refreshStageViewport();
    }
}

void UiShell::pulseBarkeepSpeech(const char* line) {
    if (!initialized_ || barkeepBubble_ == nullptr || lblBarkeepBubble_ == nullptr) return;
    if (line != nullptr && line[0] != '\0') lv_label_set_text(lblBarkeepBubble_, line);
    else lv_label_set_text(lblBarkeepBubble_, "Pouring & scheming...");
    lv_obj_set_pos(barkeepBubble_, 215, 128);
    lv_obj_clear_flag(barkeepBubble_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(barkeepBubble_);
    if (!barkeepSpeaking_ && barkeepBody_ != nullptr) {
        lv_anim_del(barkeepBody_, execBarkeepBob);
        lv_anim_t a;
        lv_anim_init(&a);
        lv_anim_set_var(&a, barkeepBody_);
        lv_anim_set_exec_cb(&a, execBarkeepBob);
        lv_anim_set_values(&a, -4, 4);
        lv_anim_set_time(&a, 220);
        lv_anim_set_playback_time(&a, 220);
        lv_anim_set_repeat_count(&a, 2);
        lv_anim_start(&a);
    }
}

void UiShell::setBarkeepSpeaking(bool speaking) {
    if (!initialized_) return;
    if (barkeepSpeaking_ == speaking) {
        if (speaking && barkeepBubble_ != nullptr && !lv_obj_has_flag(barkeepBubble_, LV_OBJ_FLAG_HIDDEN)) {
            lv_obj_move_foreground(barkeepBubble_);
        }
        return;
    }
    barkeepSpeaking_ = speaking;
    if (barkeepBody_ == nullptr) return;

    lv_anim_del(barkeepBody_, execBarkeepBob);
    if (speaking) {
        if (barkeepBubble_ != nullptr && !lv_obj_has_flag(barkeepBubble_, LV_OBJ_FLAG_HIDDEN)) {
            lv_obj_move_foreground(barkeepBubble_);
        }
        lv_anim_t a;
        lv_anim_init(&a);
        lv_anim_set_var(&a, barkeepBody_);
        lv_anim_set_exec_cb(&a, execBarkeepBob);
        lv_anim_set_values(&a, -5, 5);
        lv_anim_set_time(&a, 190);
        lv_anim_set_playback_time(&a, 190);
        lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
        lv_anim_start(&a);
    } else {
        lv_obj_set_style_translate_y(barkeepBody_, 0, LV_PART_MAIN);
        if (barkeepBubble_ != nullptr) {
            lv_obj_add_flag(barkeepBubble_, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

bool UiShell::isBarkeepSpeaking() const {
    return barkeepSpeaking_;
}

void UiShell::buildTavernScene(lv_obj_t* scr) {
    const lv_coord_t sceneY = UiLayout::kTopBarH;
    const lv_coord_t sceneH = UiLayout::kScreenH - UiLayout::kTopBarH;
    tavernScene_ = makeStaticBox(scr, 0, sceneY, UiLayout::kScreenW, sceneH, UiTheme::stageStyle());
    lv_obj_set_style_bg_color(tavernScene_, lv_color_hex(0x140E0B), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(tavernScene_, LV_OPA_COVER, LV_PART_MAIN);

    lv_obj_t* barCounter = makeStaticBox(tavernScene_, 210, 114, 280, 26, UiTheme::cardStyle());
    lv_obj_set_style_bg_color(barCounter, lv_color_hex(0x4A2E19), LV_PART_MAIN);
    lv_obj_set_style_border_color(barCounter, lv_color_hex(0x8C5A2B), LV_PART_MAIN);

    tavernPatronA_ = makeStaticBox(tavernScene_, 464, 152, 46, 46, UiTheme::cardStyle());
    lv_obj_set_style_radius(tavernPatronA_, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_clear_flag(tavernPatronA_, LV_OBJ_FLAG_CLICKABLE);

    tavernPatronB_ = makeStaticBox(tavernScene_, 188, 152, 42, 42, UiTheme::cardStyle());
    lv_obj_set_style_radius(tavernPatronB_, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_clear_flag(tavernPatronB_, LV_OBJ_FLAG_CLICKABLE);

    tavernPropA_ = makeStaticBox(tavernScene_, 492, 62, 76, 54, UiTheme::cardStyle());
    lv_obj_clear_flag(tavernPropA_, LV_OBJ_FLAG_CLICKABLE);
    tavernPropB_ = makeStaticBox(tavernScene_, 474, 342, 180, 32, UiTheme::cardStyle());
    lv_obj_clear_flag(tavernPropB_, LV_OBJ_FLAG_CLICKABLE);

    for (uint8_t i = 0; i < kTavernLandmarkCount; ++i) {
        const LandmarkSpec& spec = kLandmarks[i];
        landmarkShimmer_[i] = lv_obj_create(tavernScene_);
        lv_obj_remove_style_all(landmarkShimmer_[i]);
        lv_obj_set_pos(landmarkShimmer_[i], spec.x - 5, spec.y - 5);
        lv_obj_set_size(landmarkShimmer_[i], spec.w + 10, spec.h + 10);
        lv_obj_set_style_radius(landmarkShimmer_[i], 14, LV_PART_MAIN);
        lv_obj_set_style_bg_color(landmarkShimmer_[i], lv_color_hex(spec.glowHex), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(landmarkShimmer_[i], LV_OPA_20, LV_PART_MAIN);
        lv_obj_set_style_border_color(landmarkShimmer_[i], lv_color_hex(spec.glowHex), LV_PART_MAIN);
        lv_obj_set_style_border_width(landmarkShimmer_[i], 2, LV_PART_MAIN);
        lv_obj_set_style_border_opa(landmarkShimmer_[i], LV_OPA_60, LV_PART_MAIN);
        lv_obj_clear_flag(landmarkShimmer_[i], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(landmarkShimmer_[i], LV_OBJ_FLAG_SCROLLABLE);

        lv_anim_t sh;
        lv_anim_init(&sh);
        lv_anim_set_var(&sh, landmarkShimmer_[i]);
        lv_anim_set_exec_cb(&sh, execShimmerOpa);
        lv_anim_set_values(&sh, 45, 130);
        lv_anim_set_time(&sh, 950);
        lv_anim_set_playback_time(&sh, 950);
        lv_anim_set_repeat_count(&sh, LV_ANIM_REPEAT_INFINITE);
        lv_anim_start(&sh);

        landmarkBtn_[i] = makeActionBtn(tavernScene_, spec.x, spec.y, spec.w, spec.h,
                                        UiTheme::cardStyle(), spec.label, nullptr);
        lv_obj_set_style_bg_color(landmarkBtn_[i], lv_color_hex(spec.bgHex), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(landmarkBtn_[i], LV_OPA_90, LV_PART_MAIN);
        lv_obj_set_style_border_color(landmarkBtn_[i], lv_color_hex(spec.glowHex), LV_PART_MAIN);
        lv_obj_set_style_border_width(landmarkBtn_[i], 2, LV_PART_MAIN);
        lv_obj_set_style_radius(landmarkBtn_[i], 10, LV_PART_MAIN);
        lv_obj_add_event_cb(landmarkBtn_[i], onTavernLandmarkEvent, LV_EVENT_CLICKED, this);
    }

    barkeepBody_ = landmarkBtn_[static_cast<uint8_t>(TavernLandmark::kBarkeep)];
    barkeepBubble_ = makeGlassPill(tavernScene_, 0xE5A93C);
    lv_obj_set_pos(barkeepBubble_, 215, 128);
    lv_obj_set_width(barkeepBubble_, 260);
    lblBarkeepBubble_ = makeLabel(barkeepBubble_, UiTheme::fontSmall(), UiColors::kGold, "Welcome to The Sunken Pint!");
    lv_obj_set_width(lblBarkeepBubble_, 236);
    lv_label_set_long_mode(lblBarkeepBubble_, LV_LABEL_LONG_WRAP);
    lv_obj_add_flag(barkeepBubble_, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t* heroBtn = landmarkBtn_[static_cast<uint8_t>(TavernLandmark::kHeroAtTable)];
    heroTableSwatch_ = makeStaticBox(heroBtn, 12, 14, 22, 22, UiTheme::cardStyle());
    lv_obj_set_style_radius(heroTableSwatch_, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_clear_flag(heroTableSwatch_, LV_OBJ_FLAG_CLICKABLE);
    lblHeroTableName_ = makeLabel(heroBtn, UiTheme::fontSmall(), UiColors::kGold, "Keg-Knight");
    lv_obj_align(lblHeroTableName_, LV_ALIGN_BOTTOM_MID, 0, -10);

    lv_obj_t* btnTavAi = makeActionBtn(tavernScene_, 46, 356, 122, 46, UiTheme::btnBrassStyle(), "AI GEN", nullptr);
    lv_obj_add_event_cb(btnTavAi, onAiGenEvent, LV_EVENT_CLICKED, this);

    lv_obj_t* btnTavRumor = makeActionBtn(tavernScene_, 178, 356, 122, 46, UiTheme::btnSlateStyle(), "RUMOR", nullptr);
    lv_obj_add_event_cb(btnTavRumor, onHearRumorEvent, LV_EVENT_CLICKED, this);

    lv_obj_t* btnQuickDiag = makeActionBtn(tavernScene_, 656, 356, 118, 46, UiTheme::btnSlateStyle(), "SYS", nullptr);
    lv_obj_add_event_cb(btnQuickDiag, onDiagOpenEvent, LV_EVENT_CLICKED, this);

    refreshTavernScene();
    lv_obj_add_flag(tavernScene_, LV_OBJ_FLAG_HIDDEN);
}

void UiShell::refreshTavernScene() {
    if (!initialized_) return;
    const uint8_t s = tavernVisitSeq_;
    if (tavernPatronA_) {
        lv_obj_set_style_bg_color(tavernPatronA_, lv_color_hex(kPatronColors[s % 4U]), LV_PART_MAIN);
        lv_obj_set_pos(tavernPatronA_, (s & 1U) ? 464 : 154, (s & 2U) ? 156 : 144);
    }
    if (tavernPatronB_) {
        lv_obj_set_style_bg_color(tavernPatronB_, lv_color_hex(kPatronColors[(s + 2U) % 4U]), LV_PART_MAIN);
        lv_obj_set_pos(tavernPatronB_, (s & 1U) ? 186 : 478, (s & 2U) ? 148 : 162);
    }
    if (tavernPropA_) lv_obj_set_style_bg_color(tavernPropA_, lv_color_hex(kPropColors[s % 3U]), LV_PART_MAIN);
    if (tavernPropB_) lv_obj_set_style_bg_color(tavernPropB_, lv_color_hex(kPropColors[(s + 1U) % 3U]), LV_PART_MAIN);

    if (lblHeroTableName_ != nullptr) {
        lv_label_set_text(lblHeroTableName_, (activeClass_ != nullptr) ? activeClass_->name : "Keg-Knight");
        lv_obj_align(lblHeroTableName_, LV_ALIGN_BOTTOM_MID, 0, -10);
    }
    if (heroTableSwatch_ != nullptr) {
        lv_obj_set_pos(heroTableSwatch_, 12, 14);
        lv_obj_set_style_bg_color(heroTableSwatch_, lv_color_hex(accentHexForClass(activeClass_)), LV_PART_MAIN);
        lv_obj_set_style_border_color(heroTableSwatch_, lv_color_hex(UiColors::kGold), LV_PART_MAIN);
    }
}

void UiShell::setDungeonHand(const CardDef* const cards[kDockSlotCount], uint8_t availableAp) {
    availableAp_ = availableAp;
    for (uint8_t i = 0; i < kDockSlotCount; ++i) dungeonHand_[i] = (cards != nullptr) ? cards[i] : nullptr;
    if (initialized_ && mode_ == ShellMode::kDungeon) {
        closeCardModal(); selectedSlot_ = -1; applyCarouselOffset(0, true); refreshDockCards();
    }
}

void UiShell::setAvailableAp(uint8_t availableAp) {
    availableAp_ = availableAp; hudAp_ = availableAp;
    if (initialized_) refreshCornerStatsBubble();
    if (!initialized_ || mode_ != ShellMode::kDungeon) return;
    for (uint8_t i = 0; i < kDockSlotCount; ++i) {
        const CardDef* c = dungeonHand_[i];
        dockCards_[i].setAffordable((c != nullptr) && (c->kind != CardKind::kCurse) && (availableAp_ >= c->apCost));
    }
}

void UiShell::clearDockSelection() {
    if (!initialized_) return;
    selectedSlot_ = -1;
    for (uint8_t i = 0; i < kDockSlotCount; ++i) dockCards_[i].setSelected(false, true);
}

int8_t UiShell::selectedDockSlot() const { return selectedSlot_; }
void UiShell::setDungeonRoomBadge(const char* text) { if (initialized_ && lblHudRoom_ && text) lv_label_set_text(lblHudRoom_, text); }

void UiShell::notifyRoomOrFloorChange(uint8_t floorNum, uint8_t roomNum, const char* floorBannerText) {
    if (!hasFrState_) { hasFrState_ = true; lastFloorNum_ = floorNum; lastRoomNum_ = roomNum; return; }
    const bool newFloor = (floorNum != lastFloorNum_);
    const bool newRoom  = newFloor || (roomNum != lastRoomNum_);
    lastFloorNum_ = floorNum; lastRoomNum_ = roomNum;
    if (!initialized_ || !newRoom) return;
    if (newFloor) {
        triggerRoomPulseR3();
        char defBanner[48];
        std::snprintf(defBanner, sizeof(defBanner), "FLOOR %u — DEEPER CELLARS", static_cast<unsigned>(floorNum));
        triggerFloorBannerR2((floorBannerText && floorBannerText[0]) ? floorBannerText : defBanner);
        if (cb_.onRoomOrFloorCue) cb_.onRoomOrFloorCue(true);
    } else {
        triggerRoomPulseR3();
        if (cb_.onRoomOrFloorCue) cb_.onRoomOrFloorCue(false);
    }
}

void UiShell::triggerRoomPulseR3() {
    if (!hudRoomPill_) return;
    lv_obj_set_style_border_color(hudRoomPill_, lv_color_hex(UiColors::kGold), LV_PART_MAIN);
    lv_obj_set_style_bg_color(hudRoomPill_, lv_color_hex(UiColors::kBrassDark), LV_PART_MAIN);
    lv_anim_del(hudRoomPill_, execPillPulse);
    lv_anim_t a; lv_anim_init(&a); lv_anim_set_var(&a, hudRoomPill_); lv_anim_set_exec_cb(&a, execPillPulse);
    lv_anim_set_values(&a, 340, 320); lv_anim_set_time(&a, kRoomPulseMs); lv_anim_set_path_cb(&a, lv_anim_path_ease_out); lv_anim_start(&a);
}

void UiShell::triggerFloorBannerR2(const char* bannerText) {
    if (!hudFloorBanner_ || !lblHudFloorBanner_ || !bannerText) return;
    lv_label_set_text(lblHudFloorBanner_, bannerText);
    lv_obj_clear_flag(hudFloorBanner_, LV_OBJ_FLAG_HIDDEN); lv_obj_move_foreground(hudFloorBanner_);
    lv_anim_del(hudFloorBanner_, execBannerOpa);
    lv_anim_t a; lv_anim_init(&a); lv_anim_set_var(&a, hudFloorBanner_); lv_anim_set_exec_cb(&a, execBannerOpa);
    lv_anim_set_values(&a, LV_OPA_COVER, LV_OPA_TRANSP); lv_anim_set_delay(&a, kFloorBannerMs / 2U);
    lv_anim_set_time(&a, kFloorBannerMs / 2U); lv_anim_set_ready_cb(&a, onBannerDone); lv_anim_start(&a);
}

void UiShell::refreshCornerStatsBubble() {
    if (!initialized_ || !lblHudHp_ || !lblHudAp_ || !lblHudGold_) return;
    lv_label_set_text_fmt(lblHudHp_, "HP %u", static_cast<unsigned>(hudHp_));
    lv_label_set_text_fmt(lblHudAp_, "AP %u", static_cast<unsigned>(hudAp_));
    lv_label_set_text_fmt(lblHudGold_, "%luG", static_cast<unsigned long>(hudGold_));
}

void UiShell::setDungeonAction(const char* label, bool isAleStop) {
    if (!initialized_ || !btnDungeonAction_ || !lblDungeonAction_) return;
    lv_label_set_text(lblDungeonAction_, label ? label : "END TURN");
    lv_obj_set_style_bg_color(btnDungeonAction_, lv_color_hex(isAleStop ? UiColors::kBrassDark : UiColors::kBgPanel), LV_PART_MAIN);
    lv_obj_set_style_border_color(btnDungeonAction_, lv_color_hex(isAleStop ? UiColors::kGold : UiColors::kBorderBrass), LV_PART_MAIN);
    lv_obj_set_style_text_color(lblDungeonAction_, lv_color_hex(isAleStop ? UiColors::kGold : UiColors::kTextParchment), LV_PART_MAIN);
}

void UiShell::setBountyStatus(const char* subtitle, const char* badge) {
    if (subtitle) std::snprintf(bountySub_, sizeof(bountySub_), "%s", subtitle);
    if (badge)    std::snprintf(bountyBadge_, sizeof(bountyBadge_), "%s", badge);
}

void UiShell::setGossipCount(uint8_t count) {
    std::snprintf(gossipSub_, sizeof(gossipSub_), "%u Entries", static_cast<unsigned>(count));
}

void UiShell::setWalkOfShameStatus(uint8_t strikes, const char* subtitle, const char* badge, const char* inspectText) {
    shameStrikes_ = strikes;
    if (subtitle)    std::snprintf(shameSub_, sizeof(shameSub_), "%s", subtitle);
    if (badge)       std::snprintf(shameBadge_, sizeof(shameBadge_), "%s", badge);
    if (inspectText) std::snprintf(shameInspect_, sizeof(shameInspect_), "%s", inspectText);
}

void UiShell::updateMasterWarRoom(const char* spireText, const char* chronicleText, uint8_t onlineCount, uint32_t worldTick) {
    masterOnline_ = onlineCount; masterTick_ = worldTick;
    if (spireText)     std::snprintf(masterSpire_, sizeof(masterSpire_), "%s", spireText);
    if (chronicleText) std::snprintf(masterChronicle_, sizeof(masterChronicle_), "%s", chronicleText);
    if (initialized_ && masterMode_ && mode_ == ShellMode::kTavern) refreshStageViewport();
}

void UiShell::animateCardPlay(uint8_t slotIdx, bool autoRedraw) {
    if (!initialized_ || slotIdx >= kDockSlotCount) return;
    if (selectedSlot_ == static_cast<int8_t>(slotIdx)) selectedSlot_ = -1;
    dockCards_[slotIdx].playCastAnimation(autoRedraw);
}

void UiShell::animateCardDiscard(uint8_t slotIdx, bool autoRedraw) {
    if (!initialized_ || slotIdx >= kDockSlotCount) return;
    if (selectedSlot_ == static_cast<int8_t>(slotIdx)) selectedSlot_ = -1;
    dockCards_[slotIdx].playDiscardAnimation(autoRedraw);
}

void UiShell::stepDockSelection(int8_t delta) {
    if (!initialized_ || kDockSlotCount == 0U) return;
    int32_t cur = (selectedSlot_ < 0) ? 0 : static_cast<int32_t>(selectedSlot_);
    const int32_t count = static_cast<int32_t>(kDockSlotCount);
    cur = (cur + static_cast<int32_t>(delta)) % count;
    if (cur < 0) cur += count;
    const uint8_t nextIdx = static_cast<uint8_t>(cur);
    applyCarouselOffset(clampCarousel(static_cast<lv_coord_t>(-static_cast<int32_t>(nextIdx) * kStepShiftStep + kStepShiftStep)), true);
    selectDockSlot(nextIdx);
    if (cb_.onDockSlotTapped) cb_.onDockSlotTapped(mode_, nextIdx);
}

void UiShell::applyCarouselOffset(lv_coord_t offsetX, bool animate) {
    carouselOffX_ = clampCarousel(offsetX);
    for (uint8_t i = 0; i < kDockSlotCount; ++i) dockCards_[i].setCarouselShift(carouselOffX_, animate);
}

void UiShell::updateTopBar(const TopBarState& state) {
    hudHp_ = state.hp; hudAp_ = state.ap; hudGold_ = state.gold;
    if (!initialized_) return;
    refreshCornerStatsBubble();
    lv_obj_set_style_text_color(lblRoleSeat_, lv_color_hex(state.isMaster ? UiColors::kGold : UiColors::kTextParchment), LV_PART_MAIN);
    lv_label_set_text_fmt(lblRoleSeat_, "%s S%u | %s", state.isMaster ? "MASTER" : "PLAYER", static_cast<unsigned>(state.seatId), state.heroName);
    lv_label_set_text_fmt(lblVitals_, "HP %u/%u  |  AP %u/%u  |  %luG", static_cast<unsigned>(state.hp), static_cast<unsigned>(state.maxHp),
                          static_cast<unsigned>(state.ap), static_cast<unsigned>(state.maxAp), static_cast<unsigned long>(state.gold));
    if (lblMute_) {
        lv_label_set_text(lblMute_, state.muted ? "MUTED" : "AUDIO");
        lv_obj_set_style_text_color(lblMute_, lv_color_hex(state.muted ? UiColors::kCrimson : UiColors::kTextParchment), LV_PART_MAIN);
    }
}

void UiShell::updateClockText(const char* clockText, bool warning) {
    if (!initialized_ || !lblClock_ || !clockText) return;
    lv_obj_set_style_text_color(lblClock_, lv_color_hex(warning ? UiColors::kCrimson : UiColors::kGold), LV_PART_MAIN);
    lv_label_set_text(lblClock_, clockText);
}

void UiShell::updateDiagnostics(const DiagTelemetry& diag) {
    if (!initialized_ || !lblDiagBody_) return;
    lv_label_set_text_fmt(
        lblDiagBody_,
        "NODE: 0x%08lX  |  UPTIME: %lus  |  SEQ: %u (CRC %s)\n"
        "LITTLEFS: %s (%lu/%lu KB)  |  CFG: %s\n"
        "GAMEDATA: %u cls / %u cards / %u mobs / %u curses\n"
        "MEM: SRAM %u KB  |  PSRAM %u KB  |  TAPS: %lu\n"
        "RTC (0x51): %s%s  |  I2S: %s (SFX %u%% / VOX %u%% %s)\n"
        "NET: %s (%s, %ddBm)  |  TX %lu / RX %lu",
        static_cast<unsigned long>(diag.nodeId), static_cast<unsigned long>(diag.uptimeSec),
        static_cast<unsigned>(diag.seqNum), diag.crcOk ? "OK" : "ERR",
        diag.fsMounted ? "OK" : "FAIL", static_cast<unsigned long>(diag.fsUsedKb), static_cast<unsigned long>(diag.fsTotalKb),
        diag.cfgLoaded ? "/config.ini" : "DEFAULTS",
        static_cast<unsigned>(diag.classCount), static_cast<unsigned>(diag.cardCount),
        static_cast<unsigned>(diag.monsterCount), static_cast<unsigned>(diag.curseCount),
        static_cast<unsigned>(diag.freeHeapKb), static_cast<unsigned>(diag.freePsramKb),
        static_cast<unsigned long>(diag.tapCount),
        diag.rtcPresent ? "OK" : "MISSING", diag.rtcLowBatt ? " [VL]" : "",
        diag.audioReady ? "OK" : "FAIL", static_cast<unsigned>(diag.volumePct),
        static_cast<unsigned>(diag.voiceVolumePct), diag.muted ? "MUTED" : "ON",
        diag.netState, diag.netIp, static_cast<int>(diag.netRssiDbm),
        static_cast<unsigned long>(diag.netTxFrames), static_cast<unsigned long>(diag.netRxFrames)
    );
}

void UiShell::setInspectorText(const char* title, const char* body) {
    if (!initialized_) return;
    if (title) {
        if (lblInspectorTitle_) lv_label_set_text(lblInspectorTitle_, title);
        if (lblHudToastTitle_)  lv_label_set_text(lblHudToastTitle_, title);
    }
    if (body) {
        if (lblInspectorBody_) lv_label_set_text(lblInspectorBody_, body);
        if (lblHudToastBody_)  lv_label_set_text(lblHudToastBody_, body);
    }
}

void UiShell::openDiagnostics(bool open) {
    if (!initialized_ || !diagBackdrop_) return;
    if (open) { closeCardModal(); closeEncounterModal(); closeTavernModal(); closeShameModal(); lv_obj_clear_flag(diagBackdrop_, LV_OBJ_FLAG_HIDDEN); lv_obj_move_foreground(diagBackdrop_); }
    else lv_obj_add_flag(diagBackdrop_, LV_OBJ_FLAG_HIDDEN);
}

bool UiShell::isDiagnosticsOpen() const { return initialized_ && diagBackdrop_ && !lv_obj_has_flag(diagBackdrop_, LV_OBJ_FLAG_HIDDEN); }

void UiShell::openCardModal(uint8_t slotIdx) {
    if (!initialized_ || mode_ != ShellMode::kDungeon || slotIdx >= kDockSlotCount || !dungeonHand_[slotIdx]) return;
    const CardDef* card = dungeonHand_[slotIdx];
    modalSlot_ = static_cast<int8_t>(slotIdx); modalPlayable_ = (card->kind != CardKind::kCurse) && (availableAp_ >= card->apCost);
    lv_obj_set_style_border_color(cardModalBox_, UiTheme::rarityColor(card->rarity), LV_PART_MAIN);
    lv_label_set_text(lblCardTitle_, card->name);
    lv_obj_set_style_text_color(lblCardMeta_, lv_color_hex(CardWidget::kindAccentHex(card->kind)), LV_PART_MAIN);
    lv_label_set_text_fmt(lblCardMeta_, "%s  |  %s", CardWidget::rarityName(card->rarity), CardWidget::kindName(card->kind));
    lv_label_set_text_fmt(lblCardStats_, "COST: %u AP   |   POW: %u   |   RNG: %u%s%s", static_cast<unsigned>(card->apCost), static_cast<unsigned>(card->power), static_cast<unsigned>(card->range), card->knockback ? "   |   PUSH" : "", card->aoe ? "   |   AOE" : "");
    lv_label_set_text(lblCardDesc_, card->description);
    if (card->kind == CardKind::kCurse) lv_label_set_text(lblCardPlay_, "CURSED");
    else if (modalPlayable_) lv_label_set_text_fmt(lblCardPlay_, "PLAY (%u AP)", static_cast<unsigned>(card->apCost));
    else lv_label_set_text_fmt(lblCardPlay_, "NEED %u AP", static_cast<unsigned>(card->apCost));
    lv_obj_set_style_opa(btnCardPlay_, modalPlayable_ ? LV_OPA_COVER : LV_OPA_50, LV_PART_MAIN);
    if (modalPlayable_) lv_obj_add_flag(btnCardPlay_, LV_OBJ_FLAG_CLICKABLE); else lv_obj_clear_flag(btnCardPlay_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(cardBackdrop_, LV_OBJ_FLAG_HIDDEN); lv_obj_move_foreground(cardBackdrop_);
}

void UiShell::closeCardModal() { modalSlot_ = -1; modalPlayable_ = false; if (initialized_ && cardBackdrop_) lv_obj_add_flag(cardBackdrop_, LV_OBJ_FLAG_HIDDEN); }
bool UiShell::isCardModalOpen() const { return initialized_ && cardBackdrop_ && !lv_obj_has_flag(cardBackdrop_, LV_OBJ_FLAG_HIDDEN); }

void UiShell::openEncounterModal(const EncounterDef& enc, const uint8_t choiceOrder[3], int8_t classBonus) {
    if (!initialized_ || !encBackdrop_) return;
    closeCardModal(); closeTavernModal(); closeShameModal(); openDiagnostics(false);
    lv_label_set_text(lblEncTitle_, enc.title); lv_label_set_text_fmt(lblEncBonus_, "d20 %+d", static_cast<int>(classBonus));
    lv_obj_add_flag(lblEncRoll_, LV_OBJ_FLAG_HIDDEN); lv_label_set_text(lblEncBody_, enc.prompt); lv_obj_set_pos(lblEncBody_, 0, 52);
    for (uint8_t i = 0; i < 3; ++i) {
        const uint8_t mapped = (choiceOrder && choiceOrder[i] < kEncounterChoiceCount) ? choiceOrder[i] : i;
        lv_label_set_text(lblEncChoice_[i], enc.choices[mapped].label); lv_obj_clear_flag(btnEncChoice_[i], LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_add_flag(btnEncContinue_, LV_OBJ_FLAG_HIDDEN); lv_obj_clear_flag(encBackdrop_, LV_OBJ_FLAG_HIDDEN); lv_obj_move_foreground(encBackdrop_);
}

void UiShell::showEncounterOutcome(const EncounterOutcome& outcome) {
    if (!initialized_ || !encBackdrop_) return;
    if (outcome.dc > 0U) lv_label_set_text_fmt(lblEncRoll_, "ROLLED %u %+d = %d  |  %s", static_cast<unsigned>(outcome.rawRoll), static_cast<int>(outcome.bonus), static_cast<int>(outcome.totalRoll), outcome.success ? "SUCCESS!" : "FAIL!");
    else lv_label_set_text(lblEncRoll_, "NO ROLL NEEDED");
    lv_obj_set_style_text_color(lblEncRoll_, lv_color_hex(outcome.success ? UiColors::kEmerald : UiColors::kCrimson), LV_PART_MAIN);
    lv_obj_clear_flag(lblEncRoll_, LV_OBJ_FLAG_HIDDEN); lv_obj_set_pos(lblEncBody_, 0, 82); lv_label_set_text(lblEncBody_, outcome.summary);
    for (uint8_t i = 0; i < 3; ++i) lv_obj_add_flag(btnEncChoice_[i], LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(btnEncContinue_, LV_OBJ_FLAG_HIDDEN);
}

void UiShell::closeEncounterModal() { if (initialized_ && encBackdrop_) lv_obj_add_flag(encBackdrop_, LV_OBJ_FLAG_HIDDEN); }
bool UiShell::isEncounterModalOpen() const { return initialized_ && encBackdrop_ && !lv_obj_has_flag(encBackdrop_, LV_OBJ_FLAG_HIDDEN); }

void UiShell::openTavernModal(const char* title, const char* body, uint32_t borderHex,
                              const char* const btnLabels[3], const bool btnEnabled[3], uint8_t btnCount) {
    if (!initialized_ || !tavernBackdrop_) return;
    closeCardModal(); closeEncounterModal(); closeShameModal(); openDiagnostics(false);
    lv_obj_set_style_border_color(tavernModalBox_, lv_color_hex(borderHex), LV_PART_MAIN);
    lv_label_set_text(lblTavernTitle_, title ? title : "TAVERN");
    lv_obj_set_style_text_color(lblTavernTitle_, lv_color_hex(borderHex), LV_PART_MAIN);
    lv_label_set_text(lblTavernBody_, body ? body : "");
    for (uint8_t i = 0; i < 3; ++i) {
        const bool show = (i < btnCount) && btnLabels && btnLabels[i];
        tavernBtnOk_[i] = show && (!btnEnabled || btnEnabled[i]);
        if (show) {
            lv_label_set_text(lblTavernAct_[i], btnLabels[i]);
            lv_obj_set_style_opa(btnTavernAct_[i], tavernBtnOk_[i] ? LV_OPA_COVER : LV_OPA_50, LV_PART_MAIN);
            if (tavernBtnOk_[i]) lv_obj_add_flag(btnTavernAct_[i], LV_OBJ_FLAG_CLICKABLE); else lv_obj_clear_flag(btnTavernAct_[i], LV_OBJ_FLAG_CLICKABLE);
            lv_obj_clear_flag(btnTavernAct_[i], LV_OBJ_FLAG_HIDDEN);
        } else lv_obj_add_flag(btnTavernAct_[i], LV_OBJ_FLAG_HIDDEN);
    }
    if (btnCount == 0U) { lv_obj_set_pos(btnTavernClose_, 202, 222); lv_obj_set_size(btnTavernClose_, 220, 60); }
    else { lv_obj_set_pos(btnTavernClose_, 474, 222); lv_obj_set_size(btnTavernClose_, 148, 60); }
    lv_obj_clear_flag(tavernBackdrop_, LV_OBJ_FLAG_HIDDEN); lv_obj_move_foreground(tavernBackdrop_);
}

void UiShell::closeTavernModal() { if (initialized_ && tavernBackdrop_) lv_obj_add_flag(tavernBackdrop_, LV_OBJ_FLAG_HIDDEN); }
bool UiShell::isTavernModalOpen() const { return initialized_ && tavernBackdrop_ && !lv_obj_has_flag(tavernBackdrop_, LV_OBJ_FLAG_HIDDEN); }

void UiShell::openShameModal(const char* headline, const char* body, uint32_t penanceCost, bool canAfford, bool showWakeUp) {
    if (!initialized_ || !shameBackdrop_) return;
    closeCardModal(); closeEncounterModal(); closeTavernModal(); openDiagnostics(false);
    shameCanAfford_ = (penanceCost > 0U) && canAfford; shameWakeOk_ = showWakeUp;
    lv_label_set_text(lblShameTitle_, headline ? headline : "WALK OF SHAME");
    lv_label_set_text(lblShameBody_, body ? body : "");
    if (penanceCost > 0U && !showWakeUp) {
        lv_label_set_text_fmt(lblShamePay_, "PAY BAIL (%luG)", static_cast<unsigned long>(penanceCost));
        lv_obj_set_style_opa(btnShamePay_, shameCanAfford_ ? LV_OPA_COVER : LV_OPA_50, LV_PART_MAIN);
        if (shameCanAfford_) lv_obj_add_flag(btnShamePay_, LV_OBJ_FLAG_CLICKABLE); else lv_obj_clear_flag(btnShamePay_, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(btnShamePay_, LV_OBJ_FLAG_HIDDEN); lv_obj_add_flag(btnShameWake_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_pos(btnShameClose_, 308, 202); lv_obj_set_size(btnShameClose_, 276, 60);
    } else if (showWakeUp) {
        lv_obj_add_flag(btnShamePay_, LV_OBJ_FLAG_HIDDEN); lv_obj_clear_flag(btnShameWake_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_pos(btnShameWake_, 0, 202); lv_obj_set_size(btnShameWake_, 276, 60);
        lv_obj_set_pos(btnShameClose_, 308, 202); lv_obj_set_size(btnShameClose_, 276, 60);
    } else {
        lv_obj_add_flag(btnShamePay_, LV_OBJ_FLAG_HIDDEN); lv_obj_add_flag(btnShameWake_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_pos(btnShameClose_, 154, 202); lv_obj_set_size(btnShameClose_, 276, 60);
    }
    lv_obj_clear_flag(shameBackdrop_, LV_OBJ_FLAG_HIDDEN); lv_obj_move_foreground(shameBackdrop_);
}

void UiShell::closeShameModal() { shameCanAfford_ = false; shameWakeOk_ = false; if (initialized_ && shameBackdrop_) lv_obj_add_flag(shameBackdrop_, LV_OBJ_FLAG_HIDDEN); }
bool UiShell::isShameModalOpen() const { return initialized_ && shameBackdrop_ && !lv_obj_has_flag(shameBackdrop_, LV_OBJ_FLAG_HIDDEN); }
lv_obj_t* UiShell::stageContainer() const { return stageViewport_; }

void UiShell::buildTopBar(lv_obj_t* scr) {
    topBar_      = makeStaticBox(scr, 0, 0, UiLayout::kScreenW, UiLayout::kTopBarH, UiTheme::topBarStyle());
    lblRoleSeat_ = makeLabel(topBar_, UiTheme::fontSmall(), UiColors::kTextParchment, "PLAYER S1");
    lv_obj_align(lblRoleSeat_, LV_ALIGN_LEFT_MID, 0, 0);
    lblVitals_   = makeLabel(topBar_, UiTheme::fontSmall(), UiColors::kArcane, "HP 24/24 | AP 6/6 | 50G");
    lv_obj_align(lblVitals_, LV_ALIGN_CENTER, 28, 0);
    lblClock_    = makeLabel(topBar_, UiTheme::fontSmall(), UiColors::kGold, "--:--:--");
    lv_obj_align(lblClock_, LV_ALIGN_RIGHT_MID, 0, 0);
}

void UiShell::buildStage(lv_obj_t* scr) {
    stage_ = makeStaticBox(scr, 0, UiLayout::kTopBarH, UiLayout::kStageW, UiLayout::kStageH, UiTheme::stageStyle());
    lblStageBanner_ = makeLabel(stage_, UiTheme::fontLarge(), UiColors::kGold, ""); lv_obj_set_pos(lblStageBanner_, 0, 0);
    lblStageSub_    = makeLabel(stage_, UiTheme::fontSmall(), UiColors::kTextMuted, ""); lv_obj_set_pos(lblStageSub_, 0, 28);
    stageViewport_  = lv_obj_create(stage_); lv_obj_remove_style_all(stageViewport_);
    lv_obj_set_pos(stageViewport_, 0, 56); lv_obj_set_size(stageViewport_, UiLayout::kStageW - 24, UiLayout::kStageH - 80);
    lv_obj_set_style_bg_color(stageViewport_, lv_color_hex(0x0B090F), LV_PART_MAIN); lv_obj_set_style_bg_opa(stageViewport_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(stageViewport_, lv_color_hex(UiColors::kBorderIron), LV_PART_MAIN); lv_obj_set_style_border_width(stageViewport_, 2, LV_PART_MAIN);
    lv_obj_set_style_radius(stageViewport_, 8, LV_PART_MAIN); lv_obj_clear_flag(stageViewport_, LV_OBJ_FLAG_SCROLLABLE);

    lblStageInfo_ = makeLabel(stageViewport_, UiTheme::fontSmall(), UiColors::kTextParchment, "");
    lv_obj_set_style_text_align(lblStageInfo_, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN); lv_obj_set_width(lblStageInfo_, UiLayout::kStageW - 56);
    lv_label_set_long_mode(lblStageInfo_, LV_LABEL_LONG_WRAP); lv_obj_align(lblStageInfo_, LV_ALIGN_TOP_MID, 0, 14);

    btnNextClass_ = makeActionBtn(stageViewport_, 0, 0, 164, 56, UiTheme::btnSlateStyle(), "NEXT CLASS >", nullptr);
    lv_obj_align(btnNextClass_, LV_ALIGN_BOTTOM_LEFT, 10, -10); lv_obj_add_event_cb(btnNextClass_, onCycleClassEvent, LV_EVENT_CLICKED, this);
    btnAiGen_ = makeActionBtn(stageViewport_, 0, 0, 164, 56, UiTheme::btnBrassStyle(), "AI GEN", nullptr);
    lv_obj_align(btnAiGen_, LV_ALIGN_BOTTOM_MID, 0, -10); lv_obj_add_event_cb(btnAiGen_, onAiGenEvent, LV_EVENT_CLICKED, this);
    btnHearRumor_ = makeActionBtn(stageViewport_, 0, 0, 164, 56, UiTheme::btnSlateStyle(), "RUMOR", nullptr);
    lv_obj_align(btnHearRumor_, LV_ALIGN_BOTTOM_RIGHT, -10, -10); lv_obj_add_event_cb(btnHearRumor_, onHearRumorEvent, LV_EVENT_CLICKED, this);
}

void UiShell::buildDungeonHud() {
    hudStatsBubble_ = lv_obj_create(stage_); lv_obj_remove_style_all(hudStatsBubble_);
    lv_obj_set_size(hudStatsBubble_, 236, 26); lv_obj_set_pos(hudStatsBubble_, 10, 8);
    lv_obj_clear_flag(hudStatsBubble_, LV_OBJ_FLAG_SCROLLABLE); lv_obj_clear_flag(hudStatsBubble_, LV_OBJ_FLAG_CLICKABLE);
    lblHudHp_   = makeLabel(hudStatsBubble_, UiTheme::fontSmall(), UiColors::kCrimson, "HP 24"); lv_obj_set_pos(lblHudHp_, 0, 0);
    lblHudAp_   = makeLabel(hudStatsBubble_, UiTheme::fontSmall(), UiColors::kArcane, "AP 6"); lv_obj_set_pos(lblHudAp_, 76, 0);
    lblHudGold_ = makeLabel(hudStatsBubble_, UiTheme::fontSmall(), UiColors::kGold, "50G"); lv_obj_set_pos(lblHudGold_, 146, 0);

    hudRoomPill_ = makeGlassPill(stage_, UiColors::kBorderBrass);
    lv_obj_set_size(hudRoomPill_, LV_SIZE_CONTENT, LV_SIZE_CONTENT); lv_obj_align(hudRoomPill_, LV_ALIGN_BOTTOM_LEFT, 10, -10);
    lblHudRoom_ = makeLabel(hudRoomPill_, UiTheme::fontSmall(), UiColors::kGold, "F1-R1");

    hudFloorBanner_ = makeGlassPill(stage_, UiColors::kGold);
    lv_obj_set_style_bg_color(hudFloorBanner_, lv_color_hex(UiColors::kBrassDark), LV_PART_MAIN); lv_obj_set_style_bg_opa(hudFloorBanner_, LV_OPA_90, LV_PART_MAIN);
    lv_obj_set_size(hudFloorBanner_, LV_SIZE_CONTENT, LV_SIZE_CONTENT); lv_obj_align(hudFloorBanner_, LV_ALIGN_TOP_MID, 0, 10);
    lblHudFloorBanner_ = makeLabel(hudFloorBanner_, UiTheme::fontMedium(), UiColors::kGold, ""); lv_obj_add_flag(hudFloorBanner_, LV_OBJ_FLAG_HIDDEN);

    hudToastPill_ = makeGlassPill(stage_, UiColors::kBorderIron);
    lv_obj_set_size(hudToastPill_, 324, 86); lv_obj_align(hudToastPill_, LV_ALIGN_TOP_RIGHT, -10, 8);
    lblHudToastTitle_ = makeLabel(hudToastPill_, UiTheme::fontMedium(), UiColors::kGold, "CELLAR DELVE");
    lv_obj_set_pos(lblHudToastTitle_, 0, 0); lv_obj_set_width(lblHudToastTitle_, 302); lv_label_set_long_mode(lblHudToastTitle_, LV_LABEL_LONG_DOT);
    lblHudToastBody_ = makeLabel(hudToastPill_, UiTheme::fontSmall(), UiColors::kTextParchment, "");
    lv_obj_set_pos(lblHudToastBody_, 0, 24); lv_obj_set_size(hudToastPill_, 302, 52); lv_label_set_long_mode(lblHudToastBody_, LV_LABEL_LONG_WRAP);

    btnDungeonAction_ = makeActionBtn(stage_, 0, 0, 128, 56, UiTheme::btnSlateStyle(), "END TURN", &lblDungeonAction_);
    lv_obj_align(btnDungeonAction_, LV_ALIGN_BOTTOM_RIGHT, -10, -10); lv_obj_add_event_cb(btnDungeonAction_, onDungeonActionEvent, LV_EVENT_CLICKED, this);

    lv_obj_add_flag(hudStatsBubble_, LV_OBJ_FLAG_HIDDEN); lv_obj_add_flag(hudRoomPill_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(hudToastPill_, LV_OBJ_FLAG_HIDDEN); lv_obj_add_flag(btnDungeonAction_, LV_OBJ_FLAG_HIDDEN);
}

void UiShell::buildRightPanel(lv_obj_t* scr) {
    rightPanel_ = makeStaticBox(scr, UiLayout::kStageW, UiLayout::kTopBarH, UiLayout::kRightPanelW, UiLayout::kRightPanelH, UiTheme::sidePanelStyle());
    lblInspectorTitle_ = makeLabel(rightPanel_, UiTheme::fontMedium(), UiColors::kGold, ""); lv_obj_set_pos(lblInspectorTitle_, 0, 0); lv_obj_set_width(lblInspectorTitle_, 220);
    lblInspectorBody_  = makeLabel(rightPanel_, UiTheme::fontSmall(), UiColors::kTextParchment, ""); lv_obj_set_pos(lblInspectorBody_, 0, 24); lv_obj_set_size(lblInspectorBody_, 220, 138); lv_label_set_long_mode(lblInspectorBody_, LV_LABEL_LONG_WRAP);
    btnModeToggle_ = makeActionBtn(rightPanel_, 0, 166, 220, 58, UiTheme::btnBrassStyle(), "DELVE FLOOR 1", &lblModeToggle_); lv_obj_add_event_cb(btnModeToggle_, onModeBtnEvent, LV_EVENT_CLICKED, this);
    btnMute_ = makeActionBtn(rightPanel_, 0, 234, 106, 58, UiTheme::btnSlateStyle(), "AUDIO", nullptr); lv_obj_add_event_cb(btnMute_, onMuteBtnEvent, LV_EVENT_CLICKED, this);
    btnDiag_ = makeActionBtn(rightPanel_, 114, 234, 106, 58, UiTheme::btnSlateStyle(), "SYS", nullptr); lv_obj_add_event_cb(btnDiag_, onDiagOpenEvent, LV_EVENT_CLICKED, this);
}

void UiShell::buildBottomDock(lv_obj_t* scr) {
    bottomDock_ = makeStaticBox(scr, 0, UiLayout::kTopBarH + UiLayout::kStageH, UiLayout::kScreenW, UiLayout::kBottomDockH, UiTheme::bottomDockStyle());
    lv_obj_add_flag(bottomDock_, LV_OBJ_FLAG_OVERFLOW_VISIBLE); lv_obj_add_flag(bottomDock_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(bottomDock_, onDockPointerEvent, LV_EVENT_PRESSED, this);
    lv_obj_add_event_cb(bottomDock_, onDockPointerEvent, LV_EVENT_PRESSING, this);
    lv_obj_add_event_cb(bottomDock_, onDockPointerEvent, LV_EVENT_RELEASED, this);
    lv_obj_add_event_cb(bottomDock_, onDockPointerEvent, LV_EVENT_PRESS_LOST, this);
    lv_obj_add_event_cb(bottomDock_, onDockGestureEvent, LV_EVENT_GESTURE, this);
    for (uint8_t i = 0; i < kDockSlotCount; ++i) {
        dockCards_[i].create(bottomDock_, i, UiLayout::kCardGap + static_cast<lv_coord_t>(i) * (UiLayout::kCardW + UiLayout::kCardGap), 8, onDockCardTapped, this);
    }
}

void UiShell::buildDiagnosticsModal(lv_obj_t* scr) {
    diagBackdrop_ = makeStaticBox(scr, 0, 0, UiLayout::kScreenW, UiLayout::kScreenH, UiTheme::modalBackdropStyle()); lv_obj_add_flag(diagBackdrop_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_t* box = lv_obj_create(diagBackdrop_); lv_obj_remove_style_all(box); lv_obj_add_style(box, UiTheme::modalBoxStyle(), LV_PART_MAIN);
    lv_obj_set_size(box, 700, 356); lv_obj_center(box); lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE);
    makeLabel(box, UiTheme::fontLarge(), UiColors::kGold, "HARDWARE DIAGNOSTICS & AUDIO");
    lblDiagBody_ = makeLabel(box, UiTheme::fontSmall(), UiColors::kTextParchment, "Collecting..."); lv_obj_set_pos(lblDiagBody_, 0, 34); lv_obj_set_size(lblDiagBody_, 664, 148); lv_label_set_long_mode(lblDiagBody_, LV_LABEL_LONG_WRAP);
    lv_obj_add_event_cb(makeActionBtn(box, 0, 190, 158, 52, UiTheme::btnSlateStyle(), "SFX -10%", nullptr), onDiagSfxMinusEvent, LV_EVENT_CLICKED, this);
    lv_obj_add_event_cb(makeActionBtn(box, 168, 190, 158, 52, UiTheme::btnSlateStyle(), "SFX +10%", nullptr), onDiagSfxPlusEvent, LV_EVENT_CLICKED, this);
    lv_obj_add_event_cb(makeActionBtn(box, 338, 190, 158, 52, UiTheme::btnSlateStyle(), "VOX -10%", nullptr), onDiagVoxMinusEvent, LV_EVENT_CLICKED, this);
    lv_obj_add_event_cb(makeActionBtn(box, 506, 190, 158, 52, UiTheme::btnSlateStyle(), "VOX +10%", nullptr), onDiagVoxPlusEvent, LV_EVENT_CLICKED, this);
    lv_obj_add_event_cb(makeActionBtn(box, 0, 254, 158, 58, UiTheme::btnSlateStyle(), "AUDIO MUTE", &lblMute_), onMuteBtnEvent, LV_EVENT_CLICKED, this);
    lv_obj_add_event_cb(makeActionBtn(box, 168, 254, 158, 58, UiTheme::btnBrassStyle(), "TEST AUDIO", nullptr), onDiagAudioEvent, LV_EVENT_CLICKED, this);
    lv_obj_add_event_cb(makeActionBtn(box, 338, 254, 158, 58, UiTheme::btnSlateStyle(), "RELOAD FS", nullptr), onDiagReloadEvent, LV_EVENT_CLICKED, this);
    lv_obj_add_event_cb(makeActionBtn(box, 506, 254, 158, 58, UiTheme::btnCrimsonStyle(), "CLOSE", nullptr), onDiagCloseEvent, LV_EVENT_CLICKED, this);
}

void UiShell::buildCardModal(lv_obj_t* scr) {
    cardBackdrop_ = makeStaticBox(scr, 0, 0, UiLayout::kScreenW, UiLayout::kScreenH, UiTheme::modalBackdropStyle()); lv_obj_add_flag(cardBackdrop_, LV_OBJ_FLAG_HIDDEN);
    cardModalBox_ = lv_obj_create(cardBackdrop_); lv_obj_remove_style_all(cardModalBox_); lv_obj_add_style(cardModalBox_, UiTheme::modalBoxStyle(), LV_PART_MAIN);
    lv_obj_set_size(cardModalBox_, 620, 300); lv_obj_center(cardModalBox_); lv_obj_clear_flag(cardModalBox_, LV_OBJ_FLAG_SCROLLABLE);
    lblCardTitle_ = makeLabel(cardModalBox_, UiTheme::fontLarge(), UiColors::kTextParchment, ""); lblCardMeta_ = makeLabel(cardModalBox_, UiTheme::fontSmall(), UiColors::kGold, ""); lv_obj_align(lblCardMeta_, LV_ALIGN_TOP_RIGHT, 0, 6);
    lblCardStats_ = makeLabel(cardModalBox_, UiTheme::fontSmall(), UiColors::kArcane, ""); lv_obj_set_pos(lblCardStats_, 0, 42); lv_obj_set_width(lblCardStats_, 584);
    lblCardDesc_  = makeLabel(cardModalBox_, UiTheme::fontMedium(), UiColors::kTextParchment, ""); lv_obj_set_pos(lblCardDesc_, 0, 76); lv_obj_set_size(lblCardDesc_, 584, 112); lv_label_set_long_mode(lblCardDesc_, LV_LABEL_LONG_WRAP);
    btnCardPlay_  = makeActionBtn(cardModalBox_, 0, 202, 184, 60, UiTheme::btnBrassStyle(), "PLAY", &lblCardPlay_); lv_obj_add_event_cb(btnCardPlay_, onCardPlayEvent, LV_EVENT_CLICKED, this);
    lv_obj_add_event_cb(makeActionBtn(cardModalBox_, 200, 202, 184, 60, UiTheme::btnCrimsonStyle(), "DISCARD", nullptr), onCardDiscardEvent, LV_EVENT_CLICKED, this);
    lv_obj_add_event_cb(makeActionBtn(cardModalBox_, 400, 202, 184, 60, UiTheme::btnSlateStyle(), "CLOSE", nullptr), onCardCloseEvent, LV_EVENT_CLICKED, this);
}

void UiShell::buildEncounterModal(lv_obj_t* scr) {
    encBackdrop_ = makeStaticBox(scr, 0, 0, UiLayout::kScreenW, UiLayout::kScreenH, UiTheme::modalBackdropStyle()); lv_obj_add_flag(encBackdrop_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_t* box = lv_obj_create(encBackdrop_); lv_obj_remove_style_all(box); lv_obj_add_style(box, UiTheme::modalBoxStyle(), LV_PART_MAIN);
    lv_obj_set_size(box, 640, 320); lv_obj_center(box); lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE);
    lblEncTitle_ = makeLabel(box, UiTheme::fontLarge(), UiColors::kGold, "ENCOUNTER"); lblEncBonus_ = makeLabel(box, UiTheme::fontSmall(), UiColors::kArcane, "d20 +0"); lv_obj_align(lblEncBonus_, LV_ALIGN_TOP_RIGHT, 0, 6);
    lblEncRoll_  = makeLabel(box, UiTheme::fontMedium(), UiColors::kEmerald, ""); lv_obj_set_pos(lblEncRoll_, 0, 44); lv_obj_set_width(lblEncRoll_, 604); lv_obj_add_flag(lblEncRoll_, LV_OBJ_FLAG_HIDDEN);
    lblEncBody_  = makeLabel(box, UiTheme::fontMedium(), UiColors::kTextParchment, ""); lv_obj_set_pos(lblEncBody_, 0, 52); lv_obj_set_size(lblEncBody_, 604, 148); lv_label_set_long_mode(lblEncBody_, LV_LABEL_LONG_WRAP);
    for (uint8_t i = 0; i < 3; ++i) { btnEncChoice_[i] = makeActionBtn(box, static_cast<lv_coord_t>(i * 204), 222, 196, 60, UiTheme::btnSlateStyle(), "OPTION", &lblEncChoice_[i]); lv_obj_add_event_cb(btnEncChoice_[i], onEncChoiceEvent, LV_EVENT_CLICKED, this); }
    btnEncContinue_ = makeActionBtn(box, 192, 222, 220, 60, UiTheme::btnBrassStyle(), "CONTINUE", nullptr); lv_obj_add_event_cb(btnEncContinue_, onEncCloseEvent, LV_EVENT_CLICKED, this); lv_obj_add_flag(btnEncContinue_, LV_OBJ_FLAG_HIDDEN);
}

void UiShell::buildTavernModal(lv_obj_t* scr) {
    tavernBackdrop_ = makeStaticBox(scr, 0, 0, UiLayout::kScreenW, UiLayout::kScreenH, UiTheme::modalBackdropStyle()); lv_obj_add_flag(tavernBackdrop_, LV_OBJ_FLAG_HIDDEN);
    tavernModalBox_ = lv_obj_create(tavernBackdrop_); lv_obj_remove_style_all(tavernModalBox_); lv_obj_add_style(tavernModalBox_, UiTheme::modalBoxStyle(), LV_PART_MAIN);
    lv_obj_set_size(tavernModalBox_, 660, 320); lv_obj_center(tavernModalBox_); lv_obj_clear_flag(tavernModalBox_, LV_OBJ_FLAG_SCROLLABLE);
    lblTavernTitle_ = makeLabel(tavernModalBox_, UiTheme::fontLarge(), UiColors::kGold, "TAVERN");
    lblTavernBody_  = makeLabel(tavernModalBox_, UiTheme::fontSmall(), UiColors::kTextParchment, ""); lv_obj_set_pos(lblTavernBody_, 0, 34); lv_obj_set_size(lblTavernBody_, 632, 182); lv_label_set_long_mode(lblTavernBody_, LV_LABEL_LONG_WRAP);
    for (uint8_t i = 0; i < 3; ++i) { btnTavernAct_[i] = makeActionBtn(tavernModalBox_, static_cast<lv_coord_t>(i * 158), 222, 148, 60, UiTheme::btnBrassStyle(), "ACTION", &lblTavernAct_[i]); lv_obj_add_event_cb(btnTavernAct_[i], onTavernActionEvent, LV_EVENT_CLICKED, this); }
    btnTavernClose_ = makeActionBtn(tavernModalBox_, 474, 222, 148, 60, UiTheme::btnSlateStyle(), "CLOSE", nullptr); lv_obj_add_event_cb(btnTavernClose_, onTavernCloseEvent, LV_EVENT_CLICKED, this);
}

void UiShell::buildShameModal(lv_obj_t* scr) {
    shameBackdrop_ = makeStaticBox(scr, 0, 0, UiLayout::kScreenW, UiLayout::kScreenH, UiTheme::modalBackdropStyle()); lv_obj_add_flag(shameBackdrop_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_t* box = lv_obj_create(shameBackdrop_); lv_obj_remove_style_all(box); lv_obj_add_style(box, UiTheme::modalBoxStyle(), LV_PART_MAIN);
    lv_obj_set_style_border_color(box, lv_color_hex(UiColors::kCrimson), LV_PART_MAIN); lv_obj_set_size(box, 620, 300); lv_obj_center(box); lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE);
    lblShameTitle_ = makeLabel(box, UiTheme::fontLarge(), UiColors::kCrimson, "WALK OF SHAME");
    lblShameBody_  = makeLabel(box, UiTheme::fontMedium(), UiColors::kTextParchment, ""); lv_obj_set_pos(lblShameBody_, 0, 44); lv_obj_set_size(lblShameBody_, 584, 146); lv_label_set_long_mode(lblShameBody_, LV_LABEL_LONG_WRAP);
    btnShamePay_   = makeActionBtn(box, 0, 202, 276, 60, UiTheme::btnBrassStyle(), "PAY BAIL", &lblShamePay_); lv_obj_add_event_cb(btnShamePay_, onShamePayEvent, LV_EVENT_CLICKED, this);
    btnShameWake_  = makeActionBtn(box, 0, 202, 276, 60, UiTheme::btnBrassStyle(), "WAKE UP (RESET)", nullptr); lv_obj_add_event_cb(btnShameWake_, onShameWakeEvent, LV_EVENT_CLICKED, this); lv_obj_add_flag(btnShameWake_, LV_OBJ_FLAG_HIDDEN);
    btnShameClose_ = makeActionBtn(box, 308, 202, 276, 60, UiTheme::btnSlateStyle(), "CLOSE", nullptr); lv_obj_add_event_cb(btnShameClose_, onShameCloseEvent, LV_EVENT_CLICKED, this);
}

void UiShell::applyModeVisuals() {
    const bool inDungeon = (mode_ == ShellMode::kDungeon);
    if (topBar_) { if (inDungeon) lv_obj_add_flag(topBar_, LV_OBJ_FLAG_HIDDEN); else lv_obj_clear_flag(topBar_, LV_OBJ_FLAG_HIDDEN); }

    if (inDungeon) {
        if (tavernScene_) lv_obj_add_flag(tavernScene_, LV_OBJ_FLAG_HIDDEN);
        if (bottomDock_) lv_obj_clear_flag(bottomDock_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(rightPanel_, LV_OBJ_FLAG_HIDDEN); lv_obj_add_flag(lblStageBanner_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(lblStageSub_, LV_OBJ_FLAG_HIDDEN); lv_obj_add_flag(lblStageInfo_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(btnNextClass_, LV_OBJ_FLAG_HIDDEN); lv_obj_add_flag(btnAiGen_, LV_OBJ_FLAG_HIDDEN); lv_obj_add_flag(btnHearRumor_, LV_OBJ_FLAG_HIDDEN);

        lv_obj_set_pos(stage_, 0, 0); lv_obj_set_size(stage_, UiLayout::kScreenW, UiLayout::kScreenH - UiLayout::kBottomDockH);
        lv_obj_set_style_pad_all(stage_, 0, LV_PART_MAIN); lv_obj_set_pos(stageViewport_, 0, 0);
        lv_obj_set_size(stageViewport_, UiLayout::kScreenW, UiLayout::kScreenH - UiLayout::kBottomDockH);
        lv_obj_set_style_border_width(stageViewport_, 0, LV_PART_MAIN); lv_obj_set_style_radius(stageViewport_, 0, LV_PART_MAIN);

        refreshCornerStatsBubble();
        lv_obj_clear_flag(hudStatsBubble_, LV_OBJ_FLAG_HIDDEN); lv_obj_clear_flag(hudRoomPill_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(hudToastPill_, LV_OBJ_FLAG_HIDDEN); lv_obj_clear_flag(btnDungeonAction_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(hudStatsBubble_); lv_obj_move_foreground(hudRoomPill_);
        lv_obj_move_foreground(hudToastPill_); lv_obj_move_foreground(btnDungeonAction_);
        if (hudFloorBanner_ && !lv_obj_has_flag(hudFloorBanner_, LV_OBJ_FLAG_HIDDEN)) lv_obj_move_foreground(hudFloorBanner_);
        lv_obj_move_foreground(bottomDock_);
        setInspectorText("CELLAR DELVE", "Tap card to lift & highlight.\nTap again or tap target tile.");
        refreshDockCards();
    } else {
        if (bottomDock_) lv_obj_add_flag(bottomDock_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(hudStatsBubble_, LV_OBJ_FLAG_HIDDEN); lv_obj_add_flag(hudRoomPill_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(hudFloorBanner_, LV_OBJ_FLAG_HIDDEN); lv_obj_add_flag(hudToastPill_, LV_OBJ_FLAG_HIDDEN); lv_obj_add_flag(btnDungeonAction_, LV_OBJ_FLAG_HIDDEN);

        if (masterMode_) {
            if (tavernScene_) lv_obj_add_flag(tavernScene_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_clear_flag(rightPanel_, LV_OBJ_FLAG_HIDDEN); lv_obj_clear_flag(lblStageBanner_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_clear_flag(lblStageSub_, LV_OBJ_FLAG_HIDDEN); lv_obj_clear_flag(lblStageInfo_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(btnNextClass_, LV_OBJ_FLAG_HIDDEN); lv_obj_clear_flag(btnAiGen_, LV_OBJ_FLAG_HIDDEN); lv_obj_clear_flag(btnHearRumor_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_set_pos(stage_, 0, UiLayout::kTopBarH); lv_obj_set_size(stage_, UiLayout::kStageW, UiLayout::kStageH);
            lv_obj_set_style_pad_all(stage_, 12, LV_PART_MAIN); lv_obj_set_pos(stageViewport_, 0, 56);
            lv_obj_set_size(stageViewport_, UiLayout::kStageW - 24, UiLayout::kStageH - 80);
            lv_label_set_text(lblStageBanner_, "THE SUNKEN PINT: WAR-ROOM");
            lv_label_set_text_fmt(lblStageSub_, "Desk Master Server  |  Tick #%lu  |  Online: %u/8", static_cast<unsigned long>(masterTick_), static_cast<unsigned>(masterOnline_));
            lv_label_set_text(lblModeToggle_, "PREVIEW DUNGEON");
            refreshStageViewport();
        } else {
            refreshTavernScene();
            if (tavernScene_) { lv_obj_clear_flag(tavernScene_, LV_OBJ_FLAG_HIDDEN); lv_obj_move_foreground(tavernScene_); }
            if (topBar_) lv_obj_move_foreground(topBar_);
        }
    }
}

void UiShell::refreshStageViewport() {
    if (mode_ == ShellMode::kDungeon || !masterMode_) return;
    lv_obj_set_style_text_align(lblStageInfo_, LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);
    lv_obj_set_width(lblStageInfo_, UiLayout::kStageW - 44);
    lv_obj_align(lblStageInfo_, LV_ALIGN_TOP_LEFT, 10, 10);
    lv_label_set_text(lblStageInfo_, masterSpire_);
}

void UiShell::refreshDockCards() {
    if (mode_ != ShellMode::kDungeon) return;
    for (uint8_t i = 0; i < kDockSlotCount; ++i) {
        dockCards_[i].bindCard(dungeonHand_[i], availableAp_);
        dockCards_[i].playDrawAnimation();
        dockCards_[i].setCarouselShift(carouselOffX_, false);
    }
}

void UiShell::selectDockSlot(uint8_t idx) {
    if (idx >= kDockSlotCount) return;
    for (uint8_t i = 0; i < kDockSlotCount; ++i) dockCards_[i].setSelected(i == idx, true);
    selectedSlot_ = static_cast<int8_t>(idx);
    const CardDef* card = dungeonHand_[idx];
    if (!card) { setInspectorText("EMPTY SLOT", "No card assigned to this slot."); return; }
    const bool playable = (card->kind != CardKind::kCurse) && (availableAp_ >= card->apCost);
    char body[160];
    std::snprintf(body, sizeof(body), "%u AP | Pow %u | Rng %u%s%s\n%s",
                  static_cast<unsigned>(card->apCost), static_cast<unsigned>(card->power), static_cast<unsigned>(card->range),
                  card->knockback ? " | Push" : "", card->aoe ? " | AoE" : "",
                  playable ? "Tap again or tap target tile to play." : "Not enough AP or Cursed.");
    setInspectorText(card->name, body);
}

void UiShell::handleDockTap(uint8_t slotIdx) {
    if (suppressTap_) { suppressTap_ = false; return; }
    if (slotIdx >= kDockSlotCount || mode_ != ShellMode::kDungeon) return;
    if (selectedSlot_ == static_cast<int8_t>(slotIdx) && dungeonHand_[slotIdx] != nullptr) {
        const CardDef* card = dungeonHand_[slotIdx];
        const bool playable = (card->kind != CardKind::kCurse) && (availableAp_ >= card->apCost);
        if (playable && cb_.onCardPlayed) { cb_.onCardPlayed(slotIdx); return; }
        clearDockSelection(); setInspectorText("CELLAR DELVE", "Card unselected. Tap card to lift & aim."); return;
    }
    selectDockSlot(slotIdx);
    if (cb_.onDockSlotTapped) cb_.onDockSlotTapped(mode_, slotIdx);
}

void UiShell::handleDockPointerEvent(lv_event_t* e) {
    lv_indev_t* indev = lv_indev_get_act(); if (!indev) return;
    const lv_event_code_t code = lv_event_get_code(e);
    lv_point_t pt{}; lv_indev_get_point(indev, &pt);
    if (code == LV_EVENT_PRESSED) { dockDragging_ = true; suppressTap_ = false; dragStartX_ = pt.x; dragStartOffX_ = carouselOffX_; }
    else if (code == LV_EVENT_PRESSING && dockDragging_) {
        const lv_coord_t dx = pt.x - dragStartX_;
        if (std::abs(dx) >= kDragDeadbandPx) { suppressTap_ = true; applyCarouselOffset(dragStartOffX_ + dx, false); }
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        if (dockDragging_) {
            const lv_coord_t dx = pt.x - dragStartX_; dockDragging_ = false;
            if (std::abs(dx) >= kDragDeadbandPx) stepDockSelection((dx < 0) ? 1 : -1);
            else applyCarouselOffset(carouselOffX_, true);
        }
    }
}

void UiShell::execPillPulse(void* var, int32_t value) {
    auto* pill = static_cast<lv_obj_t*>(var); if (!pill) return;
    lv_obj_set_width(pill, static_cast<lv_coord_t>(value));
    if (value <= 322) { lv_obj_set_style_border_color(pill, lv_color_hex(UiColors::kBorderBrass), LV_PART_MAIN); lv_obj_set_style_bg_color(pill, lv_color_hex(UiColors::kBgPanel), LV_PART_MAIN); }
}

void UiShell::execBannerOpa(void* var, int32_t value) { auto* b = static_cast<lv_obj_t*>(var); if (b) lv_obj_set_style_opa(b, static_cast<lv_opa_t>(value), LV_PART_MAIN); }
void UiShell::execBarkeepBob(void* var, int32_t value) { auto* b = static_cast<lv_obj_t*>(var); if (b) lv_obj_set_style_translate_y(b, static_cast<lv_coord_t>(value), LV_PART_MAIN); }
void UiShell::execShimmerOpa(void* var, int32_t value) { auto* s = static_cast<lv_obj_t*>(var); if (s) lv_obj_set_style_bg_opa(s, static_cast<lv_opa_t>(value), LV_PART_MAIN); }
void UiShell::onBannerDone(lv_anim_t* anim) { auto* b = static_cast<lv_obj_t*>(anim->var); if (b) { lv_obj_add_flag(b, LV_OBJ_FLAG_HIDDEN); lv_obj_set_style_opa(b, LV_OPA_COVER, LV_PART_MAIN); } }

void UiShell::onTavernLandmarkEvent(lv_event_t* e) {
    auto* self = static_cast<UiShell*>(lv_event_get_user_data(e));
    if (!self) return;
    lv_obj_t* target = lv_event_get_target(e);
    for (uint8_t i = 0; i < kTavernLandmarkCount; ++i) {
        if (self->landmarkBtn_[i] == target) {
            const TavernLandmark lm = kLandmarks[i].kind;
            if (lm == TavernLandmark::kBarkeep) self->pulseBarkeepSpeech("Stew, flights, or a bad bet?");
            if (self->cb_.onTavernLandmarkTapped) self->cb_.onTavernLandmarkTapped(lm);
            return;
        }
    }
}

void UiShell::onDockCardTapped(uint8_t slotIdx, void* userData) { auto* s = static_cast<UiShell*>(userData); if (s) s->handleDockTap(slotIdx); }
void UiShell::onDockPointerEvent(lv_event_t* e) { auto* s = static_cast<UiShell*>(lv_event_get_user_data(e)); if (s) s->handleDockPointerEvent(e); }
void UiShell::onDockGestureEvent(lv_event_t* e) {
    auto* self = static_cast<UiShell*>(lv_event_get_user_data(e)); if (!self) return;
    lv_indev_t* indev = lv_indev_get_act(); if (!indev) return;
    const lv_dir_t dir = lv_indev_get_gesture_dir(indev);
    if (dir == LV_DIR_LEFT) { self->suppressTap_ = true; self->stepDockSelection(1); }
    else if (dir == LV_DIR_RIGHT) { self->suppressTap_ = true; self->stepDockSelection(-1); }
}

void UiShell::onModeBtnEvent(lv_event_t* e) {
    auto* self = static_cast<UiShell*>(lv_event_get_user_data(e)); if (!self) return;
    const ShellMode next = (self->mode_ == ShellMode::kTavern) ? ShellMode::kDungeon : ShellMode::kTavern;
    self->setMode(next); if (self->cb_.onModeChanged) self->cb_.onModeChanged(next);
}

void UiShell::onDungeonActionEvent(lv_event_t* e) { auto* s = static_cast<UiShell*>(lv_event_get_user_data(e)); if (s && s->cb_.onDungeonAction) s->cb_.onDungeonAction(); }
void UiShell::onCycleClassEvent(lv_event_t* e)    { auto* s = static_cast<UiShell*>(lv_event_get_user_data(e)); if (s && s->cb_.onCycleClass) s->cb_.onCycleClass(); }
void UiShell::onAiGenEvent(lv_event_t* e)         { auto* s = static_cast<UiShell*>(lv_event_get_user_data(e)); if (s && s->cb_.onAiGenRequested) s->cb_.onAiGenRequested(); }
void UiShell::onHearRumorEvent(lv_event_t* e)     { auto* s = static_cast<UiShell*>(lv_event_get_user_data(e)); if (s && s->cb_.onHearRumorRequested) s->cb_.onHearRumorRequested(); }
void UiShell::onMuteBtnEvent(lv_event_t* e)       { auto* s = static_cast<UiShell*>(lv_event_get_user_data(e)); if (s && s->cb_.onMuteToggled) s->cb_.onMuteToggled(); }
void UiShell::onDiagOpenEvent(lv_event_t* e)      { auto* s = static_cast<UiShell*>(lv_event_get_user_data(e)); if (s) s->openDiagnostics(true); }
void UiShell::onDiagCloseEvent(lv_event_t* e)     { auto* s = static_cast<UiShell*>(lv_event_get_user_data(e)); if (s) s->openDiagnostics(false); }
void UiShell::onDiagSfxMinusEvent(lv_event_t* e)  { auto* s = static_cast<UiShell*>(lv_event_get_user_data(e)); if (s && s->cb_.onAdjustSfxVol) s->cb_.onAdjustSfxVol(-10); }
void UiShell::onDiagSfxPlusEvent(lv_event_t* e)   { auto* s = static_cast<UiShell*>(lv_event_get_user_data(e)); if (s && s->cb_.onAdjustSfxVol) s->cb_.onAdjustSfxVol(10); }
void UiShell::onDiagVoxMinusEvent(lv_event_t* e)  { auto* s = static_cast<UiShell*>(lv_event_get_user_data(e)); if (s && s->cb_.onAdjustVoiceVol) s->cb_.onAdjustVoiceVol(-10); }
void UiShell::onDiagVoxPlusEvent(lv_event_t* e)   { auto* s = static_cast<UiShell*>(lv_event_get_user_data(e)); if (s && s->cb_.onAdjustVoiceVol) s->cb_.onAdjustVoiceVol(10); }
void UiShell::onDiagAudioEvent(lv_event_t* e)     { auto* s = static_cast<UiShell*>(lv_event_get_user_data(e)); if (s && s->cb_.onTestAudio) s->cb_.onTestAudio(); }
void UiShell::onDiagReloadEvent(lv_event_t* e)    { auto* s = static_cast<UiShell*>(lv_event_get_user_data(e)); if (s && s->cb_.onReloadFs) s->cb_.onReloadFs(); }
void UiShell::onCardCloseEvent(lv_event_t* e)     { auto* s = static_cast<UiShell*>(lv_event_get_user_data(e)); if (s) s->closeCardModal(); }
void UiShell::onEncCloseEvent(lv_event_t* e)      { auto* s = static_cast<UiShell*>(lv_event_get_user_data(e)); if (s) s->closeEncounterModal(); }
void UiShell::onTavernCloseEvent(lv_event_t* e)   { auto* s = static_cast<UiShell*>(lv_event_get_user_data(e)); if (s) s->closeTavernModal(); }
void UiShell::onShameCloseEvent(lv_event_t* e)    { auto* s = static_cast<UiShell*>(lv_event_get_user_data(e)); if (s) s->closeShameModal(); }

void UiShell::onCardPlayEvent(lv_event_t* e) {
    auto* s = static_cast<UiShell*>(lv_event_get_user_data(e));
    if (!s || !s->modalPlayable_ || s->modalSlot_ < 0) return;
    const uint8_t slot = static_cast<uint8_t>(s->modalSlot_); s->closeCardModal();
    if (s->cb_.onCardPlayed) s->cb_.onCardPlayed(slot);
}

void UiShell::onCardDiscardEvent(lv_event_t* e) {
    auto* s = static_cast<UiShell*>(lv_event_get_user_data(e));
    if (!s || s->modalSlot_ < 0) return;
    const uint8_t slot = static_cast<uint8_t>(s->modalSlot_); s->closeCardModal();
    if (s->cb_.onCardDiscarded) s->cb_.onCardDiscarded(slot);
}

void UiShell::onEncChoiceEvent(lv_event_t* e) {
    auto* s = static_cast<UiShell*>(lv_event_get_user_data(e));
    if (!s || !s->cb_.onEncounterChoice) return;
    lv_obj_t* target = lv_event_get_target(e);
    for (uint8_t i = 0; i < 3; ++i) if (s->btnEncChoice_[i] == target) { s->cb_.onEncounterChoice(i); return; }
}

void UiShell::onTavernActionEvent(lv_event_t* e) {
    auto* s = static_cast<UiShell*>(lv_event_get_user_data(e));
    if (!s || !s->cb_.onTavernModalAction) return;
    lv_obj_t* target = lv_event_get_target(e);
    for (uint8_t i = 0; i < 3; ++i) if (s->btnTavernAct_[i] == target && s->tavernBtnOk_[i]) { s->cb_.onTavernModalAction(i); return; }
}

void UiShell::onShamePayEvent(lv_event_t* e) {
    auto* s = static_cast<UiShell*>(lv_event_get_user_data(e));
    if (!s || !s->shameCanAfford_) return;
    s->closeShameModal(); if (s->cb_.onPayPenance) s->cb_.onPayPenance();
}

void UiShell::onShameWakeEvent(lv_event_t* e) {
    auto* s = static_cast<UiShell*>(lv_event_get_user_data(e));
    if (!s || !s->shameWakeOk_) return;
    s->closeShameModal(); if (s->cb_.onWakeUpReset) s->cb_.onWakeUpReset();
}

}  // namespace sunkpint