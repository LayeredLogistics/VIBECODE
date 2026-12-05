#pragma once

#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <lgfx/v1/platforms/esp32s3/Bus_RGB.hpp>
#include <lgfx/v1/platforms/esp32s3/Panel_RGB.hpp>
#include <lvgl.h>

namespace DisplayDriver {

constexpr uint16_t SCREEN_WIDTH  = 800;
constexpr uint16_t SCREEN_HEIGHT = 480;

// Elecrow CrowPanel Advance 5.0 (ESP32-S3-N16R8) Hardware Pinout
// Note: Verify against your specific board revision schematic if colors or touch axes invert
constexpr int PIN_BL_PWM     = 2;
constexpr int PIN_TOUCH_SDA  = 19;
constexpr int PIN_TOUCH_SCL  = 20;
constexpr int PIN_TOUCH_INT  = -1;
constexpr int PIN_TOUCH_RST  = 38;

class CrowPanel5LGFX : public lgfx::LGFX_Device {
public:
    CrowPanel5LGFX();

private:
    lgfx::Panel_RGB   _panelInstance;
    lgfx::Bus_RGB     _busInstance;
    lgfx::Light_PWM   _lightInstance;
    lgfx::Touch_GT911 _touchInstance;
};

// Initializes RGB panel, GT911 touch, PSRAM LVGL buffers, and backlight
bool init();

// Must be called regularly in loop() to service LVGL timers & rendering
void tick();

// Sets display backlight brightness (0 - 255)
void setBrightness(uint8_t level);

} // namespace DisplayDriver