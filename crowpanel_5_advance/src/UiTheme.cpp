#include "UiTheme.h"

namespace sunkpint {
namespace UiTheme {

namespace {

bool       g_initialized = false;
lv_style_t g_screenStyle;
lv_style_t g_topBarStyle;
lv_style_t g_stageStyle;
lv_style_t g_sidePanelStyle;
lv_style_t g_bottomDockStyle;
lv_style_t g_cardStyle;
lv_style_t g_cardSelectedStyle;
lv_style_t g_btnSlateStyle;
lv_style_t g_btnBrassStyle;
lv_style_t g_btnCrimsonStyle;
lv_style_t g_btnPressedStyle;
lv_style_t g_modalBackdropStyle;
lv_style_t g_modalBoxStyle;

void initBaseContainer(lv_style_t* style, uint32_t bgHex) {
    lv_style_init(style);
    lv_style_set_bg_color(style, lv_color_hex(bgHex));
    lv_style_set_bg_opa(style, LV_OPA_COVER);
    lv_style_set_radius(style, 0);
    lv_style_set_pad_all(style, 0);
    lv_style_set_border_width(style, 0);
    lv_style_set_outline_width(style, 0);
}

void initBaseButton(lv_style_t* style, uint32_t bgHex, uint32_t borderHex) {
    lv_style_init(style);
    lv_style_set_bg_color(style, lv_color_hex(bgHex));
    lv_style_set_bg_opa(style, LV_OPA_COVER);
    lv_style_set_border_color(style, lv_color_hex(borderHex));
    lv_style_set_border_width(style, 2);
    lv_style_set_radius(style, 8);
    lv_style_set_pad_all(style, 6);
    lv_style_set_text_color(style, lv_color_hex(UiColors::kTextParchment));
    lv_style_set_text_font(style, fontSmall());
    lv_style_set_shadow_width(style, 0);
}

}  // namespace

void init() {
    if (g_initialized) {
        return;
    }

    initBaseContainer(&g_screenStyle, UiColors::kBgVoid);
    lv_style_set_text_color(&g_screenStyle, lv_color_hex(UiColors::kTextParchment));
    lv_style_set_text_font(&g_screenStyle, fontSmall());

    initBaseContainer(&g_topBarStyle, UiColors::kBgPanel);
    lv_style_set_border_color(&g_topBarStyle, lv_color_hex(UiColors::kBorderBrass));
    lv_style_set_border_width(&g_topBarStyle, 2);
    lv_style_set_border_side(&g_topBarStyle, LV_BORDER_SIDE_BOTTOM);
    lv_style_set_pad_left(&g_topBarStyle, 12);
    lv_style_set_pad_right(&g_topBarStyle, 12);

    initBaseContainer(&g_stageStyle, UiColors::kBgStage);
    lv_style_set_pad_all(&g_stageStyle, 12);

    initBaseContainer(&g_sidePanelStyle, UiColors::kBgPanel);
    lv_style_set_border_color(&g_sidePanelStyle, lv_color_hex(UiColors::kBorderIron));
    lv_style_set_border_width(&g_sidePanelStyle, 2);
    lv_style_set_border_side(&g_sidePanelStyle, LV_BORDER_SIDE_LEFT);
    lv_style_set_pad_all(&g_sidePanelStyle, 10);

    initBaseContainer(&g_bottomDockStyle, UiColors::kBgPanel);
    lv_style_set_border_color(&g_bottomDockStyle, lv_color_hex(UiColors::kBorderBrass));
    lv_style_set_border_width(&g_bottomDockStyle, 2);
    lv_style_set_border_side(&g_bottomDockStyle, LV_BORDER_SIDE_TOP);

    initBaseButton(&g_cardStyle, UiColors::kBgElevated, UiColors::kBorderIron);
    lv_style_set_radius(&g_cardStyle, 10);
    lv_style_set_pad_all(&g_cardStyle, 8);

    lv_style_init(&g_cardSelectedStyle);
    lv_style_set_bg_color(&g_cardSelectedStyle, lv_color_hex(0x2E2438));
    lv_style_set_border_color(&g_cardSelectedStyle, lv_color_hex(UiColors::kBorderGlow));
    lv_style_set_border_width(&g_cardSelectedStyle, 3);

    initBaseButton(&g_btnSlateStyle, UiColors::kBgElevated, UiColors::kBorderIron);
    initBaseButton(&g_btnBrassStyle, UiColors::kBrassDark, UiColors::kBorderBrass);
    initBaseButton(&g_btnCrimsonStyle, UiColors::kCrimsonDark, UiColors::kCrimson);

    lv_style_init(&g_btnPressedStyle);
    lv_style_set_bg_color(&g_btnPressedStyle, lv_color_hex(0x362C42));
    lv_style_set_border_color(&g_btnPressedStyle, lv_color_hex(UiColors::kBorderGlow));
    lv_style_set_translate_y(&g_btnPressedStyle, 2);

    lv_style_init(&g_modalBackdropStyle);
    lv_style_set_bg_color(&g_modalBackdropStyle, lv_color_hex(0x000000));
    lv_style_set_bg_opa(&g_modalBackdropStyle, LV_OPA_70);
    lv_style_set_border_width(&g_modalBackdropStyle, 0);
    lv_style_set_radius(&g_modalBackdropStyle, 0);
    lv_style_set_pad_all(&g_modalBackdropStyle, 0);

    lv_style_init(&g_modalBoxStyle);
    lv_style_set_bg_color(&g_modalBoxStyle, lv_color_hex(UiColors::kBgPanel));
    lv_style_set_bg_opa(&g_modalBoxStyle, LV_OPA_COVER);
    lv_style_set_border_color(&g_modalBoxStyle, lv_color_hex(UiColors::kBorderBrass));
    lv_style_set_border_width(&g_modalBoxStyle, 3);
    lv_style_set_radius(&g_modalBoxStyle, 12);
    lv_style_set_pad_all(&g_modalBoxStyle, 16);

    g_initialized = true;
}

const lv_font_t* fontSmall() {
    return &lv_font_montserrat_16;
}

const lv_font_t* fontMedium() {
    return &lv_font_montserrat_20;
}

const lv_font_t* fontLarge() {
    return &lv_font_montserrat_24;
}

lv_color_t rarityColor(RarityTier tier) {
    switch (tier) {
        case RarityTier::kUncommon:  return lv_color_hex(UiColors::kEmerald);
        case RarityTier::kRare:      return lv_color_hex(UiColors::kArcane);
        case RarityTier::kEpic:      return lv_color_hex(UiColors::kViolet);
        case RarityTier::kLegendary: return lv_color_hex(UiColors::kGold);
        case RarityTier::kCursed:    return lv_color_hex(UiColors::kCrimson);
        case RarityTier::kCommon:
        default:                     return lv_color_hex(UiColors::kBorderIron);
    }
}

lv_style_t* screenStyle()        { return &g_screenStyle; }
lv_style_t* topBarStyle()        { return &g_topBarStyle; }
lv_style_t* stageStyle()         { return &g_stageStyle; }
lv_style_t* sidePanelStyle()     { return &g_sidePanelStyle; }
lv_style_t* bottomDockStyle()    { return &g_bottomDockStyle; }
lv_style_t* cardStyle()          { return &g_cardStyle; }
lv_style_t* cardSelectedStyle()  { return &g_cardSelectedStyle; }
lv_style_t* btnSlateStyle()      { return &g_btnSlateStyle; }
lv_style_t* btnBrassStyle()      { return &g_btnBrassStyle; }
lv_style_t* btnCrimsonStyle()    { return &g_btnCrimsonStyle; }
lv_style_t* btnPressedStyle()    { return &g_btnPressedStyle; }
lv_style_t* modalBackdropStyle() { return &g_modalBackdropStyle; }
lv_style_t* modalBoxStyle()      { return &g_modalBoxStyle; }

}  // namespace UiTheme
}  // namespace sunkpint