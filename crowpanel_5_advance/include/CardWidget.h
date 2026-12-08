#pragma once

#include "GameData.h"
#include "UiTheme.h"

#include <cstdint>
#include <lvgl.h>

namespace sunkpint {

using CardTapCallback = void (*)(uint8_t slotIndex, void* userData);

struct CardVisualSpec {
    const char* title       = "";
    const char* subtitle    = "";
    const char* tagText     = "";
    const char* badgeText   = "";
    const char* statText    = "";
    CardKind    kind        = CardKind::kAttack;
    RarityTier  rarity      = RarityTier::kCommon;
    uint32_t    accentHex   = UiColors::kBorderBrass;
    bool        affordable  = true;
};

class CardWidget {
public:
    CardWidget();
    ~CardWidget();

    CardWidget(const CardWidget&) = delete;
    CardWidget& operator=(const CardWidget&) = delete;

    bool create(lv_obj_t* parent,
                uint8_t slotIndex,
                lv_coord_t x,
                lv_coord_t y,
                CardTapCallback onTap,
                void* userData);

    void bindCard(const CardDef* card, uint8_t availableAp);
    void bindCustom(const CardVisualSpec& spec);
    void setEmpty();

    void setCarouselShift(lv_coord_t shiftX, bool animate = true);
    lv_coord_t baseX() const;

    void setSelected(bool selected, bool animate = true);
    bool isSelected() const;

    void setAffordable(bool affordable);
    bool isAffordable() const;

    void playCastAnimation(bool autoRedraw = true);
    void playDiscardAnimation(bool autoRedraw = true);
    void playDrawAnimation();
    void resetVisualState();

    lv_obj_t* root() const;

    static const char* kindTag(CardKind kind);
    static const char* kindName(CardKind kind);
    static const char* rarityName(RarityTier tier);
    static uint32_t    kindAccentHex(CardKind kind);

private:
    void applyVisuals(const CardVisualSpec& spec);
    void applyEmblemMotif(CardKind kind, uint32_t accentHex);
    void updateBorderAndGlow();
    void stopAnimations();
    void startTranslateYAnim(int32_t fromY, int32_t toY, uint32_t durationMs, bool triggerRedraw);
    void startShiftXAnim(int32_t fromX, int32_t toX, uint32_t durationMs);
    void startOpacityAnim(int32_t fromOpa, int32_t toOpa, uint32_t durationMs);

    static void onClicked(lv_event_t* e);
    static void execTranslateY(void* var, int32_t value);
    static void execPosX(void* var, int32_t value);
    static void execOpacity(void* var, int32_t value);
    static void onSlideComplete(lv_anim_t* anim);

    lv_obj_t*       root_;
    lv_obj_t*       headerBanner_;
    lv_obj_t*       lblHeaderTag_;
    lv_obj_t*       emblemBox_;
    lv_obj_t*       emblemCore_;
    lv_obj_t*       emblemAccent_;
    lv_obj_t*       parchmentPanel_;
    lv_obj_t*       lblTitle_;
    lv_obj_t*       lblSub_;
    lv_obj_t*       lblStats_;
    lv_obj_t*       badgePill_;
    lv_obj_t*       lblBadge_;

    CardTapCallback onTap_;
    void*           userData_;
    lv_coord_t      baseX_;
    lv_coord_t      shiftX_;
    uint8_t         slotIndex_;
    RarityTier      rarity_;
    bool            selected_;
    bool            affordable_;
    bool            pendingRedraw_;
};

}  // namespace sunkpint