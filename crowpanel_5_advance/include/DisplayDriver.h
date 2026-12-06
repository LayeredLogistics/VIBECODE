#pragma once

#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <lgfx/v1/platforms/esp32s3/Bus_RGB.hpp>
#include <lgfx/v1/platforms/esp32s3/Panel_RGB.hpp>
#include <lvgl.h>
#include <cstdint>

namespace DisplayDriver {

constexpr uint16_t SCREEN_WIDTH  = 800;
constexpr uint16_t SCREEN_HEIGHT = 480;

// Elecrow CrowPanel Advance 5.0 (DIS02050A, ESP32-S3-N16R8) verified I2C & touch pins
constexpr int     PIN_I2C_SDA       = 15;
constexpr int     PIN_I2C_SCL       = 16;
constexpr int     PIN_TOUCH_WAKE    = 1;
constexpr int     PIN_TOUCH_INT     = -1;
constexpr int     PIN_TOUCH_RST     = -1;
constexpr uint8_t I2C_ADDR_CTRL     = 0x30;  // STC8H1K28 backlight, buzzer & amp controller
constexpr uint8_t I2C_ADDR_GT911    = 0x5D;  // GT911 capacitive touch controller

class CrowPanel5LGFX : public lgfx::LGFX_Device {
public:
    CrowPanel5LGFX();

private:
    lgfx::Panel_RGB   _panelInstance;
    lgfx::Bus_RGB     _busInstance;
    lgfx::Touch_GT911 _touchInstance;
};

// Initializes I2C backlight/amp controller (0x30), RGB panel, GT911 touch, and PSRAM LVGL buffers
bool init();

// Must be called regularly in loop() to service LVGL timers & rendering
void tick();

// Sets display backlight brightness (0 = off, 255 = max brightness)
void setBrightness(uint8_t level);

// Gates the onboard I2S speaker amplifier via STC8H1K28 (0x30): 248 = ON, 249 = OFF.
// Call exclusively from the main loop() thread (matches sunkpint::AmpGateCallback).
void setAmpEnabled(bool enable);

}  // namespace DisplayDriver