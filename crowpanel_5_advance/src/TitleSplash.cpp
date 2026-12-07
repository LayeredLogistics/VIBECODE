#include "TitleSplash.h"

#include "UiTheme.h"

#include <Arduino.h>
#include <cstdio>
#include <cstring>

namespace sunkpint {

namespace {

constexpr const char* kRow1Text = "DUNGEONS";
constexpr const char* kRow2Text = "& DUMBASSES";

constexpr const char* kBuiltInTaunts[] = {
    "100% OSHA Non-Compliant!",
    "Now with 40% more liver damage!",
    "Suddenly, Bees!",
    "Roll a 1, win a Dunce Cap!",
    "Your vault is safe. Your dignity isn't.",
    "Tastes like expired IPA and regret!",
    "8 Classes, 0 Brain Cells!",
    "Ask the Barkeep about the toilet!",
    "Friends don't let friends delve sober!",
    "Sponsored by Questionable Stew!",
    "Greased floors & bad decisions!",
    "Warning: Contains Mystery Meat!",
    "Double-tap cards, triple-tap kegs!",
    "Soul-Debt collectors hate this trick!",
    "800x480 Pixels of Pure Mischief!",
    "Powered by Duct Tape & PSRAM!",
    "Never split the bar tab!",
    "Penance Bounties available nightly!",
    "Certified Cellar Crawling Idiots!",
    "No goblins were harmed (mostly)!"
};

constexpr size_t kBuiltInTauntCount = sizeof(kBuiltInTaunts) / sizeof(kBuiltInTaunts[0]);

void makeChainStrip(lv_obj_t* parent, lv_coord_t x) {
    lv_obj_t* chain = lv_obj_create(parent);
    lv_obj_remove_style_all(chain);
    lv_obj_set_pos(chain, x, 0);
    lv_obj_set_size(chain, 12, 46);
    lv_obj_set_style_bg_color(chain, lv_color_hex(0x2A2433), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(chain, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(chain, lv_color_hex(UiColors::kBorderIron), LV_PART_MAIN);
    lv_obj_set_style_border_width(chain, 2, LV_PART_MAIN);
    lv_obj_clear_flag(chain, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(chain, LV_OBJ_FLAG_CLICKABLE);

    for (lv_coord_t ry = 6; ry <= 32; ry += 13) {
        lv_obj_t* link = lv_obj_create(chain);
        lv_obj_remove_style_all(link);
        lv_obj_set_pos(link, 2, ry);
        lv_obj_set_size(link, 4, 6);
        lv_obj_set_style_bg_color(link, lv_color_hex(UiColors::kGold), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(link, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_radius(link, 2, LV_PART_MAIN);
        lv_obj_clear_flag(link, LV_OBJ_FLAG_CLICKABLE);
    }
}

void addCornerRivet(lv_obj_t* parent, lv_align_t align, lv_coord_t xOfs, lv_coord_t yOfs) {
    lv_obj_t* r = lv_obj_create(parent);
    lv_obj_remove_style_all(r);
    lv_obj_set_size(r, 11, 11);
    lv_obj_align(r, align, xOfs, yOfs);
    lv_obj_set_style_bg_color(r, lv_color_hex(UiColors::kGold), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(r, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(r, lv_color_hex(UiColors::kBrassDark), LV_PART_MAIN);
    lv_obj_set_style_border_width(r, 2, LV_PART_MAIN);
    lv_obj_set_style_radius(r, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_clear_flag(r, LV_OBJ_FLAG_CLICKABLE);
}

}  // namespace

bool TitleSplash::show(lv_obj_t* parent,
                       const TitleSplashContext& ctx,
                       const TitleSplashCallbacks& cb) {
    if (parent == nullptr) return false;
    if (active_) dismiss();

    cb_              = cb;
    plaqueCount_     = 0;
    tauntTapCount_   = 0;
    statusPage_      = 0;
    easterEggActive_ = false;

    buildTauntPool(ctx);
    tauntIdx_ = (tauntCount_ > 0U) ? static_cast<uint8_t>(esp_random() % tauntCount_) : 0U;

    root_ = lv_obj_create(parent);
    lv_obj_remove_style_all(root_);
    lv_obj_set_pos(root_, 0, 0);
    lv_obj_set_size(root_, UiLayout::kScreenW, UiLayout::kScreenH);
    lv_obj_set_style_bg_color(root_, lv_color_hex(0x09070D), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(root_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(root_, lv_color_hex(0x2E2218), LV_PART_MAIN);
    lv_obj_set_style_border_width(root_, 3, LV_PART_MAIN);
    lv_obj_clear_flag(root_, LV_OBJ_FLAG_SCROLLABLE);

    buildTorches();
    buildChainsAndSign();
    buildLetterPlaques();
    buildTankardCrest();
    buildFooter(ctx);
    buildSplashTag();

    lv_obj_move_foreground(root_);
    active_ = true;

    startEntranceAnimations();
    return true;
}

void TitleSplash::updateStatus(const char* statusLine) {
    if (statusLine == nullptr) return;
    std::snprintf(netStatusLine_, sizeof(netStatusLine_), "%s", statusLine);
    if (active_ && lblStatus_ != nullptr && statusPage_ == 0U) {
        lv_label_set_text(lblStatus_, netStatusLine_);
    }
}

void TitleSplash::dismiss() {
    if (!active_) return;
    active_ = false;

    if (signBox_ != nullptr) lv_anim_del(signBox_, nullptr);
    if (subRule_ != nullptr) lv_anim_del(subRule_, nullptr);
    if (splashTagBox_ != nullptr) lv_anim_del(splashTagBox_, nullptr);
    for (uint8_t i = 0; i < plaqueCount_; ++i) {
        if (plaques_[i] != nullptr) lv_anim_del(plaques_[i], nullptr);
        plaques_[i] = nullptr;
    }
    for (uint8_t i = 0; i < 2U; ++i) {
        if (flameOuter_[i] != nullptr) lv_anim_del(flameOuter_[i], nullptr);
        if (flameInner_[i] != nullptr) lv_anim_del(flameInner_[i], nullptr);
        flameOuter_[i] = nullptr;
        flameInner_[i] = nullptr;
    }

    if (root_ != nullptr) {
        lv_obj_del(root_);
        root_ = nullptr;
    }
    signBox_      = nullptr;
    subRule_      = nullptr;
    splashTagBox_ = nullptr;
    lblSplashTag_ = nullptr;
    statusPill_   = nullptr;
    lblStatus_    = nullptr;
    btnEnter_     = nullptr;
}

bool TitleSplash::isActive() const {
    return active_;
}

void TitleSplash::buildTauntPool(const TitleSplashContext& ctx) {
    tauntCount_ = 0;
    if (ctx.aiBossName != nullptr && ctx.aiBossName[0] != '\0') {
        std::snprintf(aiBossLine_, sizeof(aiBossLine_), "TONIGHT'S BOSS: %s", ctx.aiBossName);
        if (tauntCount_ < kMaxTaunts) {
            std::snprintf(tauntPool_[tauntCount_++], sizeof(tauntPool_[0]),
                          "Tonight's Boss: %s!", ctx.aiBossName);
        }
    } else {
        aiBossLine_[0] = '\0';
    }

    if (ctx.aiFloorTheme != nullptr && ctx.aiFloorTheme[0] != '\0') {
        std::snprintf(aiThemeLine_, sizeof(aiThemeLine_), "CELLAR THEME: %s", ctx.aiFloorTheme);
        if (tauntCount_ < kMaxTaunts) {
            std::snprintf(tauntPool_[tauntCount_++], sizeof(tauntPool_[0]),
                          "Tonight: %s!", ctx.aiFloorTheme);
        }
    } else {
        aiThemeLine_[0] = '\0';
    }

    if (ctx.isMaster && tauntCount_ < kMaxTaunts) {
        std::snprintf(tauntPool_[tauntCount_++], sizeof(tauntPool_[0]),
                      "ALL HAIL THE DESK MASTER!");
    }
    for (size_t i = 0; i < kBuiltInTauntCount && tauntCount_ < kMaxTaunts; ++i) {
        std::snprintf(tauntPool_[tauntCount_++], sizeof(tauntPool_[0]), "%s", kBuiltInTaunts[i]);
    }
}

void TitleSplash::buildTorches() {
    static constexpr lv_coord_t kTorchX[2] = {20, 748};
    for (uint8_t i = 0; i < 2U; ++i) {
        const lv_coord_t tx = kTorchX[i];

        lv_obj_t* handle = lv_obj_create(root_);
        lv_obj_remove_style_all(handle);
        lv_obj_set_pos(handle, tx + 9, 134);
        lv_obj_set_size(handle, 8, 38);
        lv_obj_set_style_bg_color(handle, lv_color_hex(0x4A2E1B), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(handle, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_border_color(handle, lv_color_hex(UiColors::kBorderIron), LV_PART_MAIN);
        lv_obj_set_style_border_width(handle, 2, LV_PART_MAIN);
        lv_obj_set_style_radius(handle, 2, LV_PART_MAIN);
        lv_obj_clear_flag(handle, LV_OBJ_FLAG_CLICKABLE);

        lv_obj_t* cup = lv_obj_create(root_);
        lv_obj_remove_style_all(cup);
        lv_obj_set_pos(cup, tx + 4, 128);
        lv_obj_set_size(cup, 18, 8);
        lv_obj_set_style_bg_color(cup, lv_color_hex(UiColors::kBrassDark), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(cup, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_radius(cup, 3, LV_PART_MAIN);
        lv_obj_clear_flag(cup, LV_OBJ_FLAG_CLICKABLE);

        // Opaque fixed-size flame shapes (animSetY flicker avoids per-frame mask rebuilds)
        lv_obj_t* fOut = lv_obj_create(root_);
        lv_obj_remove_style_all(fOut);
        lv_obj_set_pos(fOut, tx + 4, 98);
        lv_obj_set_size(fOut, 18, 28);
        lv_obj_set_style_bg_color(fOut, lv_color_hex(0xE86A17), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(fOut, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_radius(fOut, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_clear_flag(fOut, LV_OBJ_FLAG_CLICKABLE);
        flameOuter_[i] = fOut;

        lv_obj_t* fIn = lv_obj_create(root_);
        lv_obj_remove_style_all(fIn);
        lv_obj_set_pos(fIn, tx + 8, 108);
        lv_obj_set_size(fIn, 10, 17);
        lv_obj_set_style_bg_color(fIn, lv_color_hex(0xFFF0A6), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(fIn, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_radius(fIn, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_clear_flag(fIn, LV_OBJ_FLAG_CLICKABLE);
        flameInner_[i] = fIn;
    }
}

void TitleSplash::buildChainsAndSign() {
    makeChainStrip(root_, 168);
    makeChainStrip(root_, 620);

    // Heavy Oak Tavern Sign (660x226 centered at x=70, y=38)
    signBox_ = lv_obj_create(root_);
    lv_obj_remove_style_all(signBox_);
    lv_obj_set_pos(signBox_, 70, 38);
    lv_obj_set_size(signBox_, 660, 226);
    lv_obj_set_style_bg_color(signBox_, lv_color_hex(0x1C120C), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(signBox_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(signBox_, lv_color_hex(UiColors::kBorderBrass), LV_PART_MAIN);
    lv_obj_set_style_border_width(signBox_, 5, LV_PART_MAIN);
    lv_obj_set_style_radius(signBox_, 14, LV_PART_MAIN);
    lv_obj_clear_flag(signBox_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(signBox_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(signBox_, onSignClicked, LV_EVENT_CLICKED, this);

    lv_obj_t* innerTrim = lv_obj_create(signBox_);
    lv_obj_remove_style_all(innerTrim);
    lv_obj_set_pos(innerTrim, 8, 8);
    lv_obj_set_size(innerTrim, 634, 200);
    lv_obj_set_style_bg_opa(innerTrim, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_color(innerTrim, lv_color_hex(0x422918), LV_PART_MAIN);
    lv_obj_set_style_border_width(innerTrim, 2, LV_PART_MAIN);
    lv_obj_set_style_radius(innerTrim, 9, LV_PART_MAIN);
    lv_obj_clear_flag(innerTrim, LV_OBJ_FLAG_CLICKABLE);

    addCornerRivet(signBox_, LV_ALIGN_TOP_LEFT, 12, 12);
    addCornerRivet(signBox_, LV_ALIGN_TOP_RIGHT, -12, 12);
    addCornerRivet(signBox_, LV_ALIGN_BOTTOM_LEFT, 12, -12);
    addCornerRivet(signBox_, LV_ALIGN_BOTTOM_RIGHT, -12, -12);

    subRule_ = lv_obj_create(signBox_);
    lv_obj_remove_style_all(subRule_);
    lv_obj_set_pos(subRule_, 95, 138);
    lv_obj_set_size(subRule_, 460, 2);
    lv_obj_set_style_bg_color(subRule_, lv_color_hex(UiColors::kGold), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(subRule_, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_clear_flag(subRule_, LV_OBJ_FLAG_CLICKABLE);
}

void TitleSplash::buildLetterPlaques() {
    const lv_font_t* bigFont = &lv_font_montserrat_36;

    // Row 1: "DUNGEONS" (8 carved oak/brass plaques, 48x50 px each)
    const size_t r1Len      = std::strlen(kRow1Text);
    const lv_coord_t r1Step = 52;
    const lv_coord_t r1X0   = static_cast<lv_coord_t>((650 - (static_cast<int>(r1Len) * r1Step - 4)) / 2);
    for (size_t i = 0; i < r1Len && plaqueCount_ < kMaxPlaques; ++i) {
        if (kRow1Text[i] == ' ') continue;
        char ch[2] = {kRow1Text[i], '\0'};

        lv_obj_t* tile = lv_obj_create(signBox_);
        lv_obj_remove_style_all(tile);
        lv_obj_set_pos(tile, r1X0 + static_cast<lv_coord_t>(i) * r1Step, -56);
        lv_obj_set_size(tile, 48, 50);
        lv_obj_set_style_bg_color(tile, lv_color_hex(0x2B1D14), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(tile, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_border_color(tile, lv_color_hex(0x7A5A28), LV_PART_MAIN);
        lv_obj_set_style_border_width(tile, 2, LV_PART_MAIN);
        lv_obj_set_style_radius(tile, 6, LV_PART_MAIN);
        lv_obj_clear_flag(tile, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_clear_flag(tile, LV_OBJ_FLAG_CLICKABLE);

        lv_obj_t* lbl = lv_label_create(tile);
        lv_obj_set_style_bg_opa(lbl, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_text_font(lbl, bigFont, LV_PART_MAIN);
        lv_obj_set_style_text_color(lbl, lv_color_hex(0xFAF2E1), LV_PART_MAIN);
        lv_label_set_text(lbl, ch);
        lv_obj_center(lbl);
        lv_obj_clear_flag(lbl, LV_OBJ_FLAG_CLICKABLE);

        plaqueTargetY_[plaqueCount_] = 18;
        plaques_[plaqueCount_]       = tile;
        ++plaqueCount_;
    }

    // Row 2: "& DUMBASSES" (10 visible plaques, 48x50 px each)
    const size_t r2Len      = std::strlen(kRow2Text);
    const lv_coord_t r2Step = 50;
    const lv_coord_t r2X0   = static_cast<lv_coord_t>((650 - (static_cast<int>(r2Len) * r2Step - 2)) / 2);
    for (size_t i = 0; i < r2Len && plaqueCount_ < kMaxPlaques; ++i) {
        if (kRow2Text[i] == ' ') continue;
        char ch[2] = {kRow2Text[i], '\0'};
        const bool isAmp = (i == 0U);

        lv_obj_t* tile = lv_obj_create(signBox_);
        lv_obj_remove_style_all(tile);
        lv_obj_set_pos(tile, r2X0 + static_cast<lv_coord_t>(i) * r2Step, -56);
        lv_obj_set_size(tile, 48, 50);
        lv_obj_set_style_bg_color(tile, lv_color_hex(isAmp ? 0x3A161C : 0x1A1524), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(tile, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_border_color(tile, lv_color_hex(isAmp ? UiColors::kCrimson : UiColors::kBorderBrass), LV_PART_MAIN);
        lv_obj_set_style_border_width(tile, 2, LV_PART_MAIN);
        lv_obj_set_style_radius(tile, 6, LV_PART_MAIN);
        lv_obj_clear_flag(tile, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_clear_flag(tile, LV_OBJ_FLAG_CLICKABLE);

        lv_obj_t* lbl = lv_label_create(tile);
        lv_obj_set_style_bg_opa(lbl, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_text_font(lbl, bigFont, LV_PART_MAIN);
        lv_obj_set_style_text_color(lbl, lv_color_hex(isAmp ? 0xFF7B89 : UiColors::kGold), LV_PART_MAIN);
        lv_label_set_text(lbl, ch);
        lv_obj_center(lbl);
        lv_obj_clear_flag(lbl, LV_OBJ_FLAG_CLICKABLE);

        plaqueTargetY_[plaqueCount_] = 76;
        plaques_[plaqueCount_]       = tile;
        ++plaqueCount_;
    }
}

void TitleSplash::buildTankardCrest() {
    lv_obj_t* crestRow = lv_obj_create(signBox_);
    lv_obj_remove_style_all(crestRow);
    lv_obj_set_pos(crestRow, 115, 148);
    lv_obj_set_size(crestRow, 420, 48);
    lv_obj_set_style_bg_opa(crestRow, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_clear_flag(crestRow, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(crestRow, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t* handle = lv_obj_create(crestRow);
    lv_obj_remove_style_all(handle);
    lv_obj_set_pos(handle, 30, 16);
    lv_obj_set_size(handle, 10, 18);
    lv_obj_set_style_bg_opa(handle, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_color(handle, lv_color_hex(UiColors::kGold), LV_PART_MAIN);
    lv_obj_set_style_border_width(handle, 3, LV_PART_MAIN);
    lv_obj_set_style_radius(handle, 4, LV_PART_MAIN);
    lv_obj_clear_flag(handle, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t* mug = lv_obj_create(crestRow);
    lv_obj_remove_style_all(mug);
    lv_obj_set_pos(mug, 12, 12);
    lv_obj_set_size(mug, 22, 28);
    lv_obj_set_style_bg_color(mug, lv_color_hex(0xD98218), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(mug, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(mug, lv_color_hex(UiColors::kBrassDark), LV_PART_MAIN);
    lv_obj_set_style_border_width(mug, 2, LV_PART_MAIN);
    lv_obj_set_style_radius(mug, 4, LV_PART_MAIN);
    lv_obj_clear_flag(mug, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t* foam = lv_obj_create(crestRow);
    lv_obj_remove_style_all(foam);
    lv_obj_set_pos(foam, 10, 6);
    lv_obj_set_size(foam, 26, 10);
    lv_obj_set_style_bg_color(foam, lv_color_hex(0xFFF6DF), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(foam, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(foam, 5, LV_PART_MAIN);
    lv_obj_clear_flag(foam, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t* lblSub = lv_label_create(crestRow);
    lv_obj_set_style_bg_opa(lblSub, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_text_font(lblSub, UiTheme::fontLarge(), LV_PART_MAIN);
    lv_obj_set_style_text_color(lblSub, lv_color_hex(UiColors::kGold), LV_PART_MAIN);
    lv_label_set_text(lblSub, "~ THE SUNKEN PINT ~");
    lv_obj_align(lblSub, LV_ALIGN_CENTER, 18, 2);
    lv_obj_clear_flag(lblSub, LV_OBJ_FLAG_CLICKABLE);
}

void TitleSplash::buildSplashTag() {
    splashTagBox_ = lv_obj_create(root_);
    lv_obj_remove_style_all(splashTagBox_);
    lv_obj_set_size(splashTagBox_, 386, 46);
    lv_obj_set_pos(splashTagBox_, 384, 244);
    lv_obj_set_style_bg_color(splashTagBox_, lv_color_hex(0x1C1329), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(splashTagBox_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(splashTagBox_, lv_color_hex(UiColors::kGold), LV_PART_MAIN);
    lv_obj_set_style_border_width(splashTagBox_, 2, LV_PART_MAIN);
    lv_obj_set_style_radius(splashTagBox_, 10, LV_PART_MAIN);
    lv_obj_clear_flag(splashTagBox_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(splashTagBox_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(splashTagBox_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_event_cb(splashTagBox_, onTauntClicked, LV_EVENT_CLICKED, this);

    lblSplashTag_ = lv_label_create(splashTagBox_);
    lv_obj_set_style_bg_opa(lblSplashTag_, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_text_font(lblSplashTag_, UiTheme::fontSmall(), LV_PART_MAIN);
    lv_obj_set_style_text_color(lblSplashTag_, lv_color_hex(UiColors::kGold), LV_PART_MAIN);
    lv_label_set_text(lblSplashTag_, (tauntCount_ > 0U) ? tauntPool_[tauntIdx_] : "100% OSHA Non-Compliant!");
    lv_obj_center(lblSplashTag_);
    lv_obj_add_flag(lblSplashTag_, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_clear_flag(lblSplashTag_, LV_OBJ_FLAG_CLICKABLE);
}

void TitleSplash::buildFooter(const TitleSplashContext& ctx) {
    if (ctx.isMaster) {
        std::snprintf(netStatusLine_, sizeof(netStatusLine_),
                      "DESK MASTER SERVER  •  %u CLASSES  •  CONNECTING...",
                      static_cast<unsigned>(ctx.classCount));
    } else {
        std::snprintf(netStatusLine_, sizeof(netStatusLine_),
                      "PLAYER SEAT %u  •  %s  •  CONNECTING...",
                      static_cast<unsigned>(ctx.seatId),
                      ctx.hasSave ? "HERO SAVE READY" : "NEW ADVENTURER");
    }

    statusPill_ = lv_obj_create(root_);
    lv_obj_remove_style_all(statusPill_);
    lv_obj_set_size(statusPill_, 620, 36);
    lv_obj_align(statusPill_, LV_ALIGN_BOTTOM_MID, 0, -104);
    lv_obj_set_style_bg_color(statusPill_, lv_color_hex(UiColors::kBgPanel), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(statusPill_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(statusPill_, lv_color_hex(UiColors::kBorderIron), LV_PART_MAIN);
    lv_obj_set_style_border_width(statusPill_, 1, LV_PART_MAIN);
    lv_obj_set_style_radius(statusPill_, 8, LV_PART_MAIN);
    lv_obj_clear_flag(statusPill_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(statusPill_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(statusPill_, onStatusClicked, LV_EVENT_CLICKED, this);

    lblStatus_ = lv_label_create(statusPill_);
    lv_obj_set_style_bg_opa(lblStatus_, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_text_font(lblStatus_, UiTheme::fontSmall(), LV_PART_MAIN);
    lv_obj_set_style_text_color(lblStatus_, lv_color_hex(UiColors::kTextParchment), LV_PART_MAIN);
    lv_label_set_text(lblStatus_, netStatusLine_);
    lv_obj_center(lblStatus_);
    lv_obj_add_flag(lblStatus_, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_clear_flag(lblStatus_, LV_OBJ_FLAG_CLICKABLE);

    btnEnter_ = lv_btn_create(root_);
    lv_obj_remove_style_all(btnEnter_);
    lv_obj_add_style(btnEnter_, UiTheme::btnBrassStyle(), LV_PART_MAIN);
    lv_obj_add_style(btnEnter_, UiTheme::btnPressedStyle(), LV_STATE_PRESSED);
    lv_obj_set_size(btnEnter_, 340, 64);
    lv_obj_align(btnEnter_, LV_ALIGN_BOTTOM_MID, 0, -24);
    lv_obj_clear_flag(btnEnter_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(btnEnter_, onEnterClicked, LV_EVENT_CLICKED, this);

    lv_obj_t* lblBtn = lv_label_create(btnEnter_);
    lv_obj_set_style_bg_opa(lblBtn, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_text_font(lblBtn, UiTheme::fontLarge(), LV_PART_MAIN);
    lv_obj_set_style_text_color(lblBtn, lv_color_hex(UiColors::kGold), LV_PART_MAIN);
    lv_label_set_text(lblBtn, ctx.isMaster ? "OPEN WAR-ROOM" : "ENTER THE TAVERN");
    lv_obj_center(lblBtn);
}

void TitleSplash::startEntranceAnimations() {
    // 1. Deliberate letter-by-letter slam synchronized to AudioEngine::playSplashFanfare()
    for (uint8_t i = 0; i < plaqueCount_; ++i) {
        lv_obj_t* tile = plaques_[i];
        if (tile == nullptr) continue;
        const lv_coord_t targetY = plaqueTargetY_[i];
        const uint32_t delayMs   = (i < 8U)
                                       ? (110U + static_cast<uint32_t>(i) * 38U)
                                       : (470U + static_cast<uint32_t>(i - 8U) * 38U);

        lv_anim_t aY;
        lv_anim_init(&aY);
        lv_anim_set_var(&aY, tile);
        lv_anim_set_values(&aY, -56, targetY);
        lv_anim_set_time(&aY, 210);
        lv_anim_set_delay(&aY, delayMs);
        lv_anim_set_path_cb(&aY, lv_anim_path_overshoot);
        lv_anim_set_exec_cb(&aY, animSetY);
        if (i + 1U == plaqueCount_) {
            lv_anim_set_ready_cb(&aY, onPlaquesLanded);
            lv_anim_set_user_data(&aY, this);
        }
        lv_anim_start(&aY);
    }

    // 2. Lightweight Y-bobbing wall torch flicker (zero corner-mask recalculation)
    for (uint8_t i = 0; i < 2U; ++i) {
        if (flameOuter_[i] != nullptr) {
            lv_anim_t aFo;
            lv_anim_init(&aFo);
            lv_anim_set_var(&aFo, flameOuter_[i]);
            lv_anim_set_values(&aFo, 99, 95);
            lv_anim_set_time(&aFo, 220 + i * 50);
            lv_anim_set_playback_time(&aFo, 200 + i * 45);
            lv_anim_set_exec_cb(&aFo, animSetY);
            lv_anim_set_repeat_count(&aFo, LV_ANIM_REPEAT_INFINITE);
            lv_anim_start(&aFo);
        }
        if (flameInner_[i] != nullptr) {
            lv_anim_t aFi;
            lv_anim_init(&aFi);
            lv_anim_set_var(&aFi, flameInner_[i]);
            lv_anim_set_values(&aFi, 109, 105);
            lv_anim_set_time(&aFi, 170 + i * 40);
            lv_anim_set_playback_time(&aFi, 160 + i * 35);
            lv_anim_set_exec_cb(&aFi, animSetY);
            lv_anim_set_repeat_count(&aFi, LV_ANIM_REPEAT_INFINITE);
            lv_anim_start(&aFi);
        }
    }
}

void TitleSplash::startSplashBounce() {
    if (!active_ || splashTagBox_ == nullptr) return;
    lv_anim_del(splashTagBox_, nullptr);

    lv_anim_t aBounce;
    lv_anim_init(&aBounce);
    lv_anim_set_var(&aBounce, splashTagBox_);
    lv_anim_set_values(&aBounce, 246, 236);
    lv_anim_set_time(&aBounce, 460);
    lv_anim_set_playback_time(&aBounce, 460);
    lv_anim_set_path_cb(&aBounce, lv_anim_path_ease_in_out);
    lv_anim_set_exec_cb(&aBounce, animSetY);
    lv_anim_set_repeat_count(&aBounce, LV_ANIM_REPEAT_INFINITE);
    lv_anim_start(&aBounce);
}

void TitleSplash::shakeSign(lv_coord_t amplitude) {
    if (!active_ || signBox_ == nullptr) return;
    lv_anim_del(signBox_, nullptr);

    lv_anim_t aShake;
    lv_anim_init(&aShake);
    lv_anim_set_var(&aShake, signBox_);
    lv_anim_set_values(&aShake, 70 - amplitude, 70);
    lv_anim_set_time(&aShake, 160);
    lv_anim_set_path_cb(&aShake, lv_anim_path_overshoot);
    lv_anim_set_exec_cb(&aShake, animSetX);
    lv_anim_start(&aShake);
}

void TitleSplash::cycleTaunt() {
    if (!active_ || tauntCount_ == 0U || lblSplashTag_ == nullptr || splashTagBox_ == nullptr) return;
    ++tauntTapCount_;
    if (!easterEggActive_ && tauntTapCount_ >= 5U) {
        triggerSignEasterEgg();
        return;
    }

    if (easterEggActive_) {
        easterEggActive_ = false;
        tauntTapCount_   = 1U;
        if (signBox_ != nullptr) {
            lv_obj_set_style_border_color(signBox_, lv_color_hex(UiColors::kBorderBrass), LV_PART_MAIN);
        }
    }

    tauntIdx_ = static_cast<uint8_t>((tauntIdx_ + 1U) % tauntCount_);
    lv_obj_set_style_border_color(splashTagBox_, lv_color_hex(UiColors::kGold), LV_PART_MAIN);
    lv_obj_set_style_text_color(lblSplashTag_, lv_color_hex(UiColors::kGold), LV_PART_MAIN);
    lv_label_set_text(lblSplashTag_, tauntPool_[tauntIdx_]);
    startSplashBounce();

    if (cb_.onSplashCycled != nullptr) cb_.onSplashCycled();
}

void TitleSplash::triggerSignEasterEgg() {
    if (!active_ || lblSplashTag_ == nullptr || splashTagBox_ == nullptr) return;
    easterEggActive_ = true;
    lv_obj_clear_flag(splashTagBox_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_border_color(splashTagBox_, lv_color_hex(UiColors::kCrimson), LV_PART_MAIN);
    lv_obj_set_style_text_color(lblSplashTag_, lv_color_hex(UiColors::kCrimson), LV_PART_MAIN);
    lv_label_set_text(lblSplashTag_, "BAR TAB OVERDUE — PAY UP, DUMBASS!");
    if (signBox_ != nullptr) {
        lv_obj_set_style_border_color(signBox_, lv_color_hex(UiColors::kCrimson), LV_PART_MAIN);
    }
    shakeSign(14);
    startSplashBounce();
    if (cb_.onEasterEgg != nullptr) cb_.onEasterEgg();
}

void TitleSplash::cycleStatusTeaser() {
    if (!active_ || lblStatus_ == nullptr) return;
    statusPage_ = static_cast<uint8_t>((statusPage_ + 1U) % 3U);
    if (statusPage_ == 1U && aiThemeLine_[0] != '\0') {
        lv_label_set_text(lblStatus_, aiThemeLine_);
    } else if (statusPage_ == 2U && aiBossLine_[0] != '\0') {
        lv_label_set_text(lblStatus_, aiBossLine_);
    } else {
        statusPage_ = 0U;
        lv_label_set_text(lblStatus_, netStatusLine_);
    }
    if (cb_.onSplashCycled != nullptr) cb_.onSplashCycled();
}

void TitleSplash::animSetY(void* var, int32_t v) {
    lv_obj_set_y(static_cast<lv_obj_t*>(var), static_cast<lv_coord_t>(v));
}

void TitleSplash::animSetX(void* var, int32_t v) {
    lv_obj_set_x(static_cast<lv_obj_t*>(var), static_cast<lv_coord_t>(v));
}

void TitleSplash::animSetBgOpa(void* var, int32_t v) {
    lv_obj_set_style_bg_opa(static_cast<lv_obj_t*>(var), static_cast<lv_opa_t>(v), LV_PART_MAIN);
}

void TitleSplash::onPlaquesLanded(lv_anim_t* a) {
    auto* self = static_cast<TitleSplash*>(a->user_data);
    if (self == nullptr || !self->active_) return;

    self->shakeSign(10);
    if (self->cb_.onSignSlam != nullptr) self->cb_.onSignSlam();

    if (self->subRule_ != nullptr) {
        lv_anim_t aRule;
        lv_anim_init(&aRule);
        lv_anim_set_var(&aRule, self->subRule_);
        lv_anim_set_values(&aRule, LV_OPA_TRANSP, LV_OPA_COVER);
        lv_anim_set_time(&aRule, 260);
        lv_anim_set_exec_cb(&aRule, animSetBgOpa);
        lv_anim_start(&aRule);
    }

    if (self->splashTagBox_ != nullptr) {
        lv_obj_clear_flag(self->splashTagBox_, LV_OBJ_FLAG_HIDDEN);
        self->startSplashBounce();
    }
}

void TitleSplash::onEnterClicked(lv_event_t* e) {
    auto* self = static_cast<TitleSplash*>(lv_event_get_user_data(e));
    if (self == nullptr || !self->active_) return;
    auto enterCb = self->cb_.onEnterGame;
    self->dismiss();
    if (enterCb != nullptr) enterCb();
}

void TitleSplash::onTauntClicked(lv_event_t* e) {
    auto* self = static_cast<TitleSplash*>(lv_event_get_user_data(e));
    if (self != nullptr && self->active_) self->cycleTaunt();
}

void TitleSplash::onSignClicked(lv_event_t* e) {
    auto* self = static_cast<TitleSplash*>(lv_event_get_user_data(e));
    if (self == nullptr || !self->active_) return;
    ++self->tauntTapCount_;
    self->shakeSign(8);
    if (!self->easterEggActive_ && self->tauntTapCount_ >= 5U) {
        self->triggerSignEasterEgg();
    } else if (self->cb_.onSplashCycled != nullptr) {
        self->cb_.onSplashCycled();
    }
}

void TitleSplash::onStatusClicked(lv_event_t* e) {
    auto* self = static_cast<TitleSplash*>(lv_event_get_user_data(e));
    if (self != nullptr && self->active_) self->cycleStatusTeaser();
}

}  // namespace sunkpint