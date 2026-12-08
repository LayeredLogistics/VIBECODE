#include "CardWidget.h"

#include <cstdio>

namespace sunkpint {

namespace {

constexpr lv_coord_t kInnerW         = UiLayout::kCardW - 16;
constexpr int32_t    kLiftOffsetY    = -12;
constexpr int32_t    kCastOffsetY    = -68;
constexpr int32_t    kDiscardOffsetY = 52;
constexpr int32_t    kDrawStartY     = 34;

constexpr uint32_t   kLiftAnimMs     = 140;
constexpr uint32_t   kShiftAnimMs    = 170;
constexpr uint32_t   kCastAnimMs     = 220;
constexpr uint32_t   kDiscardAnimMs  = 200;
constexpr uint32_t   kDrawAnimMs     = 210;

}  // namespace

CardWidget::CardWidget()
    : root_(nullptr),
      accentBar_(nullptr),
      liveryStripe_(nullptr),
      lblTitle_(nullptr),
      lblSub_(nullptr),
      lblStats_(nullptr),
      lblTag_(nullptr),
      badgePill_(nullptr),
      lblBadge_(nullptr),
      onTap_(nullptr),
      userData_(nullptr),
      baseX_(0),
      shiftX_(0),
      slotIndex_(0),
      rarity_(RarityTier::kCommon),
      selected_(false),
      affordable_(true),
      pendingRedraw_(false) {}

CardWidget::~CardWidget() {
    stopAnimations();
}

bool CardWidget::create(lv_obj_t* parent,
                        uint8_t slotIndex,
                        lv_coord_t x,
                        lv_coord_t y,
                        CardTapCallback onTap,
                        void* userData) {
    if (parent == nullptr) return false;

    slotIndex_ = slotIndex;
    baseX_     = x;
    shiftX_    = 0;
    onTap_     = onTap;
    userData_  = userData;

    root_ = lv_btn_create(parent);
    lv_obj_remove_style_all(root_);
    lv_obj_add_style(root_, UiTheme::cardStyle(), LV_PART_MAIN);
    lv_obj_add_style(root_, UiTheme::cardSelectedStyle(), LV_STATE_CHECKED);
    lv_obj_add_style(root_, UiTheme::btnPressedStyle(), LV_STATE_PRESSED);
    lv_obj_set_style_pad_all(root_, 6, LV_PART_MAIN);
    lv_obj_set_pos(root_, baseX_, y);
    lv_obj_set_size(root_, UiLayout::kCardW, UiLayout::kCardH);
    lv_obj_clear_flag(root_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(root_, onClicked, LV_EVENT_CLICKED, this);

    accentBar_ = lv_obj_create(root_);
    lv_obj_remove_style_all(accentBar_);
    lv_obj_set_pos(accentBar_, 0, 0);
    lv_obj_set_size(accentBar_, kInnerW, 4);
    lv_obj_set_style_bg_opa(accentBar_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(accentBar_, 2, LV_PART_MAIN);
    lv_obj_clear_flag(accentBar_, LV_OBJ_FLAG_CLICKABLE);

    liveryStripe_ = lv_obj_create(root_);
    lv_obj_remove_style_all(liveryStripe_);
    lv_obj_set_pos(liveryStripe_, 0, 7);
    lv_obj_set_size(liveryStripe_, 3, 52);
    lv_obj_set_style_bg_opa(liveryStripe_, LV_OPA_80, LV_PART_MAIN);
    lv_obj_set_style_radius(liveryStripe_, 1, LV_PART_MAIN);
    lv_obj_clear_flag(liveryStripe_, LV_OBJ_FLAG_CLICKABLE);

    lblTitle_ = lv_label_create(root_);
    lv_obj_set_style_text_font(lblTitle_, UiTheme::fontSmall(), LV_PART_MAIN);
    lv_obj_set_style_text_color(lblTitle_, lv_color_hex(UiColors::kTextParchment), LV_PART_MAIN);
    lv_obj_set_pos(lblTitle_, 7, 6);
    lv_obj_set_width(lblTitle_, kInnerW - 7);
    lv_label_set_long_mode(lblTitle_, LV_LABEL_LONG_DOT);

    lblSub_ = lv_label_create(root_);
    lv_obj_set_style_text_font(lblSub_, UiTheme::fontSmall(), LV_PART_MAIN);
    lv_obj_set_style_text_color(lblSub_, lv_color_hex(UiColors::kTextMuted), LV_PART_MAIN);
    lv_obj_set_pos(lblSub_, 7, 26);
    lv_obj_set_width(lblSub_, kInnerW - 7);
    lv_label_set_long_mode(lblSub_, LV_LABEL_LONG_DOT);

    lblStats_ = lv_label_create(root_);
    lv_obj_set_style_text_font(lblStats_, UiTheme::fontSmall(), LV_PART_MAIN);
    lv_obj_set_style_text_color(lblStats_, lv_color_hex(UiColors::kGold), LV_PART_MAIN);
    lv_obj_set_pos(lblStats_, 7, 45);
    lv_obj_set_width(lblStats_, kInnerW - 7);
    lv_label_set_long_mode(lblStats_, LV_LABEL_LONG_DOT);

    lblTag_ = lv_label_create(root_);
    lv_obj_set_style_text_font(lblTag_, UiTheme::fontSmall(), LV_PART_MAIN);
    lv_obj_align(lblTag_, LV_ALIGN_BOTTOM_LEFT, 0, -2);

    badgePill_ = lv_obj_create(root_);
    lv_obj_remove_style_all(badgePill_);
    lv_obj_set_style_bg_color(badgePill_, lv_color_hex(UiColors::kBrassDark), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(badgePill_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(badgePill_, lv_color_hex(UiColors::kBorderBrass), LV_PART_MAIN);
    lv_obj_set_style_border_width(badgePill_, 1, LV_PART_MAIN);
    lv_obj_set_style_radius(badgePill_, 6, LV_PART_MAIN);
    lv_obj_set_style_pad_left(badgePill_, 7, LV_PART_MAIN);
    lv_obj_set_style_pad_right(badgePill_, 7, LV_PART_MAIN);
    lv_obj_set_style_pad_top(badgePill_, 2, LV_PART_MAIN);
    lv_obj_set_style_pad_bottom(badgePill_, 2, LV_PART_MAIN);
    lv_obj_set_size(badgePill_, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_align(badgePill_, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
    lv_obj_clear_flag(badgePill_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(badgePill_, LV_OBJ_FLAG_SCROLLABLE);

    lblBadge_ = lv_label_create(badgePill_);
    lv_obj_set_style_text_font(lblBadge_, UiTheme::fontSmall(), LV_PART_MAIN);
    lv_obj_set_style_text_color(lblBadge_, lv_color_hex(UiColors::kGold), LV_PART_MAIN);
    lv_obj_center(lblBadge_);

    setEmpty();
    return true;
}

void CardWidget::bindCard(const CardDef* card, uint8_t availableAp) {
    if (card == nullptr) {
        setEmpty();
        return;
    }

    char costBuf[16];
    std::snprintf(costBuf, sizeof(costBuf), "%u AP", static_cast<unsigned>(card->apCost));

    char statBuf[32];
    std::snprintf(statBuf, sizeof(statBuf), "P%u R%u%s%s",
                  static_cast<unsigned>(card->power),
                  static_cast<unsigned>(card->range),
                  card->knockback ? " PSH" : "",
                  card->aoe ? " AOE" : "");

    CardVisualSpec spec{};
    spec.title      = card->name;
    spec.subtitle   = card->shortEffect;
    spec.tagText    = kindTag(card->kind);
    spec.badgeText  = costBuf;
    spec.statText   = statBuf;
    spec.rarity     = card->rarity;
    spec.accentHex  = kindAccentHex(card->kind);
    spec.affordable = (card->kind != CardKind::kCurse) && (availableAp >= card->apCost);

    applyVisuals(spec);
}

void CardWidget::bindCustom(const CardVisualSpec& spec) {
    applyVisuals(spec);
}

void CardWidget::setEmpty() {
    CardVisualSpec spec{};
    spec.title      = "EMPTY SLOT";
    spec.subtitle   = "No card bound";
    spec.tagText    = "---";
    spec.badgeText  = "--";
    spec.statText   = "";
    spec.rarity     = RarityTier::kCommon;
    spec.accentHex  = UiColors::kBorderIron;
    spec.affordable = true;
    applyVisuals(spec);
}

void CardWidget::setCarouselShift(lv_coord_t shiftX, bool animate) {
    if (root_ == nullptr) return;
    shiftX_ = shiftX;
    const int32_t targetX = static_cast<int32_t>(baseX_ + shiftX_);
    if (animate) {
        const int32_t curX = static_cast<int32_t>(lv_obj_get_x(root_));
        startShiftXAnim(curX, targetX, kShiftAnimMs);
    } else {
        lv_anim_del(this, execPosX);
        lv_obj_set_x(root_, static_cast<lv_coord_t>(targetX));
    }
}

lv_coord_t CardWidget::baseX() const { return baseX_; }

void CardWidget::setSelected(bool selected, bool animate) {
    if (root_ == nullptr) return;
    selected_ = selected;
    if (selected_) lv_obj_add_state(root_, LV_STATE_CHECKED);
    else lv_obj_clear_state(root_, LV_STATE_CHECKED);
    updateBorderAndGlow();

    const int32_t targetY = selected_ ? kLiftOffsetY : 0;
    if (animate) {
        const int32_t curY = lv_obj_get_style_translate_y(root_, LV_PART_MAIN);
        startTranslateYAnim(curY, targetY, kLiftAnimMs, false);
    } else {
        lv_anim_del(this, execTranslateY);
        lv_obj_set_style_translate_y(root_, static_cast<lv_coord_t>(targetY), LV_PART_MAIN);
    }
}

bool CardWidget::isSelected() const { return selected_; }

void CardWidget::setAffordable(bool affordable) {
    affordable_ = affordable;
    if (root_ == nullptr) return;
    lv_obj_set_style_opa(root_, affordable_ ? LV_OPA_COVER : LV_OPA_70, LV_PART_MAIN);
    lv_obj_set_style_bg_color(badgePill_, lv_color_hex(affordable_ ? UiColors::kBrassDark : UiColors::kCrimsonDark), LV_PART_MAIN);
    lv_obj_set_style_border_color(badgePill_, lv_color_hex(affordable_ ? UiColors::kBorderBrass : UiColors::kCrimson), LV_PART_MAIN);
    lv_obj_set_style_text_color(lblBadge_, lv_color_hex(affordable_ ? UiColors::kGold : UiColors::kCrimson), LV_PART_MAIN);
}

bool CardWidget::isAffordable() const { return affordable_; }

void CardWidget::playCastAnimation(bool autoRedraw) {
    if (root_ == nullptr) return;
    selected_ = false;
    lv_obj_clear_state(root_, LV_STATE_CHECKED);
    updateBorderAndGlow();
    stopAnimations();
    pendingRedraw_ = autoRedraw;
    startTranslateYAnim(lv_obj_get_style_translate_y(root_, LV_PART_MAIN), kCastOffsetY, kCastAnimMs, autoRedraw);
    startOpacityAnim(LV_OPA_COVER, LV_OPA_TRANSP, kCastAnimMs);
}

void CardWidget::playDiscardAnimation(bool autoRedraw) {
    if (root_ == nullptr) return;
    selected_ = false;
    lv_obj_clear_state(root_, LV_STATE_CHECKED);
    updateBorderAndGlow();
    stopAnimations();
    pendingRedraw_ = autoRedraw;
    startTranslateYAnim(lv_obj_get_style_translate_y(root_, LV_PART_MAIN), kDiscardOffsetY, kDiscardAnimMs, autoRedraw);
    startOpacityAnim(LV_OPA_COVER, LV_OPA_TRANSP, kDiscardAnimMs);
}

void CardWidget::playDrawAnimation() {
    if (root_ == nullptr) return;
    stopAnimations();
    pendingRedraw_ = false;
    startTranslateYAnim(kDrawStartY, 0, kDrawAnimMs, false);
    startOpacityAnim(LV_OPA_TRANSP, affordable_ ? LV_OPA_COVER : LV_OPA_70, kDrawAnimMs);
}

void CardWidget::resetVisualState() {
    if (root_ == nullptr) return;
    stopAnimations();
    pendingRedraw_ = false;
    selected_      = false;
    lv_obj_clear_state(root_, LV_STATE_CHECKED);
    lv_obj_set_x(root_, static_cast<lv_coord_t>(baseX_ + shiftX_));
    lv_obj_set_style_translate_y(root_, 0, LV_PART_MAIN);
    setAffordable(affordable_);
    updateBorderAndGlow();
}

lv_obj_t* CardWidget::root() const { return root_; }

const char* CardWidget::kindTag(CardKind kind) {
    switch (kind) {
        case CardKind::kDefense:  return "DEF";
        case CardKind::kUtility:  return "UTL";
        case CardKind::kMischief: return "MSC";
        case CardKind::kCurse:    return "CRS";
        case CardKind::kAttack:
        default:                  return "ATK";
    }
}

const char* CardWidget::kindName(CardKind kind) {
    switch (kind) {
        case CardKind::kDefense:  return "Defense";
        case CardKind::kUtility:  return "Utility";
        case CardKind::kMischief: return "Mischief";
        case CardKind::kCurse:    return "Curse";
        case CardKind::kAttack:
        default:                  return "Attack";
    }
}

const char* CardWidget::rarityName(RarityTier tier) {
    switch (tier) {
        case RarityTier::kUncommon:  return "Uncommon";
        case RarityTier::kRare:      return "Rare";
        case RarityTier::kEpic:      return "Epic";
        case RarityTier::kLegendary: return "Legendary";
        case RarityTier::kCursed:    return "Cursed";
        case RarityTier::kCommon:
        default:                     return "Common";
    }
}

uint32_t CardWidget::kindAccentHex(CardKind kind) {
    switch (kind) {
        case CardKind::kDefense:  return UiColors::kArcane;
        case CardKind::kUtility:  return UiColors::kEmerald;
        case CardKind::kMischief: return UiColors::kViolet;
        case CardKind::kCurse:    return 0x9B1C2E;
        case CardKind::kAttack:
        default:                  return UiColors::kCrimson;
    }
}

void CardWidget::applyVisuals(const CardVisualSpec& spec) {
    if (root_ == nullptr) return;
    rarity_     = spec.rarity;
    affordable_ = spec.affordable;

    lv_obj_set_style_bg_color(accentBar_, lv_color_hex(spec.accentHex), LV_PART_MAIN);
    lv_obj_set_style_bg_color(liveryStripe_, lv_color_hex(spec.accentHex), LV_PART_MAIN);
    lv_label_set_text(lblTitle_, (spec.title != nullptr) ? spec.title : "");
    lv_label_set_text(lblSub_, (spec.subtitle != nullptr) ? spec.subtitle : "");
    lv_label_set_text(lblStats_, (spec.statText != nullptr) ? spec.statText : "");
    lv_label_set_text(lblTag_, (spec.tagText != nullptr) ? spec.tagText : "");
    lv_obj_set_style_text_color(lblTag_, lv_color_hex(spec.accentHex), LV_PART_MAIN);
    lv_label_set_text(lblBadge_, (spec.badgeText != nullptr) ? spec.badgeText : "");

    resetVisualState();
}

void CardWidget::updateBorderAndGlow() {
    if (root_ == nullptr) return;
    const lv_color_t rColor = UiTheme::rarityColor(rarity_);
    lv_obj_set_style_border_color(root_, rColor, LV_PART_MAIN);
    lv_obj_set_style_border_color(root_, lv_color_hex(UiColors::kBorderGlow), LV_STATE_CHECKED);

    lv_obj_set_style_shadow_color(root_, rColor, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(root_, selected_ ? 18 : 6, LV_PART_MAIN);
    lv_obj_set_style_shadow_spread(root_, selected_ ? 2 : 0, LV_PART_MAIN);
    lv_obj_set_style_shadow_opa(root_, selected_ ? LV_OPA_80 : LV_OPA_30, LV_PART_MAIN);
}

void CardWidget::stopAnimations() {
    lv_anim_del(this, execTranslateY);
    lv_anim_del(this, execPosX);
    lv_anim_del(this, execOpacity);
}

void CardWidget::startTranslateYAnim(int32_t fromY, int32_t toY, uint32_t durationMs, bool triggerRedraw) {
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, this);
    lv_anim_set_exec_cb(&a, execTranslateY);
    lv_anim_set_values(&a, fromY, toY);
    lv_anim_set_time(&a, durationMs);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    if (triggerRedraw) lv_anim_set_ready_cb(&a, onSlideComplete);
    lv_anim_start(&a);
}

void CardWidget::startShiftXAnim(int32_t fromX, int32_t toX, uint32_t durationMs) {
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, this);
    lv_anim_set_exec_cb(&a, execPosX);
    lv_anim_set_values(&a, fromX, toX);
    lv_anim_set_time(&a, durationMs);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_start(&a);
}

void CardWidget::startOpacityAnim(int32_t fromOpa, int32_t toOpa, uint32_t durationMs) {
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, this);
    lv_anim_set_exec_cb(&a, execOpacity);
    lv_anim_set_values(&a, fromOpa, toOpa);
    lv_anim_set_time(&a, durationMs);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_start(&a);
}

void CardWidget::onClicked(lv_event_t* e) {
    auto* self = static_cast<CardWidget*>(lv_event_get_user_data(e));
    if (self != nullptr && self->onTap_ != nullptr) self->onTap_(self->slotIndex_, self->userData_);
}

void CardWidget::execTranslateY(void* var, int32_t value) {
    auto* self = static_cast<CardWidget*>(var);
    if (self != nullptr && self->root_ != nullptr) lv_obj_set_style_translate_y(self->root_, static_cast<lv_coord_t>(value), LV_PART_MAIN);
}

void CardWidget::execPosX(void* var, int32_t value) {
    auto* self = static_cast<CardWidget*>(var);
    if (self != nullptr && self->root_ != nullptr) lv_obj_set_x(self->root_, static_cast<lv_coord_t>(value));
}

void CardWidget::execOpacity(void* var, int32_t value) {
    auto* self = static_cast<CardWidget*>(var);
    if (self != nullptr && self->root_ != nullptr) lv_obj_set_style_opa(self->root_, static_cast<lv_opa_t>(value), LV_PART_MAIN);
}

void CardWidget::onSlideComplete(lv_anim_t* anim) {
    auto* self = static_cast<CardWidget*>(anim->var);
    if (self != nullptr && self->pendingRedraw_) self->playDrawAnimation();
}

}  // namespace sunkpint