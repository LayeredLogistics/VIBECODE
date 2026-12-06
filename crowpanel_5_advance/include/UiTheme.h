#pragma once

#include <cstdint>
#include <lvgl.h>

namespace sunkpint {

namespace UiLayout {
constexpr lv_coord_t kScreenW     = 800;
constexpr lv_coord_t kScreenH     = 480;
constexpr lv_coord_t kTopBarH     = 44;
constexpr lv_coord_t kStageW      = 560;
constexpr lv_coord_t kStageH      = 316;
constexpr lv_coord_t kRightPanelW = 240;
constexpr lv_coord_t kRightPanelH = 316;
constexpr lv_coord_t kBottomDockH = 120;

// 4 tactile cards in bottom dock: 16 + 4*(180) + 3*(16) + 16 = 800 px
constexpr lv_coord_t kCardW       = 180;
constexpr lv_coord_t kCardH       = 104;
constexpr lv_coord_t kCardGap     = 16;

// GT911 single-touch minimum target guardrail
constexpr lv_coord_t kMinTouchPx  = 56;
}  // namespace UiLayout

namespace UiColors {
constexpr uint32_t kBgVoid        = 0x0C0A0E;
constexpr uint32_t kBgPanel       = 0x17141C;
constexpr uint32_t kBgElevated    = 0x221D29;
constexpr uint32_t kBgStage       = 0x110E15;

constexpr uint32_t kBorderIron    = 0x3A3245;
constexpr uint32_t kBorderBrass   = 0xC89B3C;
constexpr uint32_t kBorderGlow    = 0xF2CC60;

constexpr uint32_t kTextParchment = 0xEDE2CC;
constexpr uint32_t kTextMuted     = 0x9A8F80;

constexpr uint32_t kCrimson       = 0xC93B3B;
constexpr uint32_t kCrimsonDark   = 0x5A1A1E;
constexpr uint32_t kArcane        = 0x4DA3FF;
constexpr uint32_t kGold          = 0xE6B84C;
constexpr uint32_t kBrassDark     = 0x5C4315;
constexpr uint32_t kEmerald       = 0x3E9E63;
constexpr uint32_t kViolet        = 0x8F5FD3;
}  // namespace UiColors

enum class RarityTier : uint8_t {
    kCommon    = 0,
    kUncommon  = 1,
    kRare      = 2,
    kEpic      = 3,
    kLegendary = 4,
    kCursed    = 5
};

namespace UiTheme {

// Must be called once after DisplayDriver::init() (lv_init()).
void init();

const lv_font_t* fontSmall();
const lv_font_t* fontMedium();
const lv_font_t* fontLarge();

lv_color_t rarityColor(RarityTier tier);

lv_style_t* screenStyle();
lv_style_t* topBarStyle();
lv_style_t* stageStyle();
lv_style_t* sidePanelStyle();
lv_style_t* bottomDockStyle();
lv_style_t* cardStyle();
lv_style_t* cardSelectedStyle();
lv_style_t* btnSlateStyle();
lv_style_t* btnBrassStyle();
lv_style_t* btnCrimsonStyle();
lv_style_t* btnPressedStyle();
lv_style_t* modalBackdropStyle();
lv_style_t* modalBoxStyle();

}  // namespace UiTheme

}  // namespace sunkpint