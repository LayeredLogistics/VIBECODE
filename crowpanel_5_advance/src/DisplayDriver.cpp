#include "DisplayDriver.h"
#include <esp_heap_caps.h>

namespace DisplayDriver {

namespace {
CrowPanel5LGFX g_lcd;
lv_disp_draw_buf_t g_drawBuf;
lv_color_t* g_buf1 = nullptr;
lv_color_t* g_buf2 = nullptr;
lv_disp_drv_t g_dispDrv;
lv_indev_drv_t g_indevDrv;

void lvglFlushCb(lv_disp_drv_t* disp, const lv_area_t* area, lv_color_t* colorP) {
    const uint32_t w = static_cast<uint32_t>(area->x2 - area->x1 + 1);
    const uint32_t h = static_cast<uint32_t>(area->y2 - area->y1 + 1);

    g_lcd.startWrite();
    g_lcd.setAddrWindow(area->x1, area->y1, w, h);
    g_lcd.writePixels(reinterpret_cast<lgfx::rgb565_t*>(&colorP->full), w * h);
    g_lcd.endWrite();

    lv_disp_flush_ready(disp);
}

void lvglTouchReadCb(lv_indev_drv_t* indevDrv, lv_indev_data_t* data) {
    (void)indevDrv;
    uint16_t touchX = 0;
    uint16_t touchY = 0;

    if (g_lcd.getTouch(&touchX, &touchY)) {
        data->state   = LV_INDEV_STATE_PR;
        data->point.x = static_cast<lv_coord_t>(touchX);
        data->point.y = static_cast<lv_coord_t>(touchY);
    } else {
        data->state = LV_INDEV_STATE_REL;
    }
}
} // namespace

CrowPanel5LGFX::CrowPanel5LGFX() {
    {
        auto cfg = _busInstance.config();
        cfg.panel = &_panelInstance;

        // Blue pins (B0 - B4)
        cfg.pin_d0  = GPIO_NUM_8;
        cfg.pin_d1  = GPIO_NUM_3;
        cfg.pin_d2  = GPIO_NUM_46;
        cfg.pin_d3  = GPIO_NUM_9;
        cfg.pin_d4  = GPIO_NUM_1;

        // Green pins (G0 - G5)
        cfg.pin_d5  = GPIO_NUM_5;
        cfg.pin_d6  = GPIO_NUM_6;
        cfg.pin_d7  = GPIO_NUM_7;
        cfg.pin_d8  = GPIO_NUM_15;
        cfg.pin_d9  = GPIO_NUM_16;
        cfg.pin_d10 = GPIO_NUM_4;

        // Red pins (R0 - R4)
        cfg.pin_d11 = GPIO_NUM_45;
        cfg.pin_d12 = GPIO_NUM_48;
        cfg.pin_d13 = GPIO_NUM_47;
        cfg.pin_d14 = GPIO_NUM_21;
        cfg.pin_d15 = GPIO_NUM_14;

        // Sync & Clock pins
        cfg.pin_henable = GPIO_NUM_40;
        cfg.pin_vsync   = GPIO_NUM_41;
        cfg.pin_hsync   = GPIO_NUM_39;
        cfg.pin_pclk    = GPIO_NUM_42;
        cfg.freq_write  = 14000000;

        cfg.hsync_polarity    = 0;
        cfg.hsync_front_porch = 8;
        cfg.hsync_pulse_width = 4;
        cfg.hsync_back_porch  = 43;

        cfg.vsync_polarity    = 0;
        cfg.vsync_front_porch = 8;
        cfg.vsync_pulse_width = 4;
        cfg.vsync_back_porch  = 12;

        cfg.pclk_active_neg = 1;
        cfg.de_idle_high    = 0;
        cfg.pclk_idle_high  = 0;

        _busInstance.config(cfg);
    }

    {
        auto cfg = _panelInstance.config();
        cfg.memory_width  = SCREEN_WIDTH;
        cfg.memory_height = SCREEN_HEIGHT;
        cfg.panel_width   = SCREEN_WIDTH;
        cfg.panel_height  = SCREEN_HEIGHT;
        cfg.offset_x      = 0;
        cfg.offset_y      = 0;
        _panelInstance.config(cfg);
    }

    _panelInstance.setBus(&_busInstance);

    {
        auto cfg = _lightInstance.config();
        cfg.pin_bl      = PIN_BL_PWM;
        cfg.invert      = false;
        cfg.freq        = 44100;
        cfg.pwm_channel = 7;
        _lightInstance.config(cfg);
        _panelInstance.setLight(&_lightInstance);
    }

    {
        auto cfg = _touchInstance.config();
        cfg.x_min          = 0;
        cfg.x_max          = SCREEN_WIDTH - 1;
        cfg.y_min          = 0;
        cfg.y_max          = SCREEN_HEIGHT - 1;
        cfg.pin_int        = PIN_TOUCH_INT;
        cfg.pin_rst        = PIN_TOUCH_RST;
        cfg.bus_shared     = false;
        cfg.offset_rotation = 0;
        cfg.i2c_port       = 1;
        cfg.pin_sda        = PIN_TOUCH_SDA;
        cfg.pin_scl        = PIN_TOUCH_SCL;
        cfg.freq           = 400000;
        cfg.i2c_addr       = 0x5D;
        _touchInstance.config(cfg);
        _panelInstance.setTouch(&_touchInstance);
    }

    setPanel(&_panelInstance);
}

bool init() {
    if (!g_lcd.init()) {
        Serial.println("[DisplayDriver] ERROR: LovyanGFX init failed.");
        return false;
    }

    g_lcd.setRotation(0);
    g_lcd.setBrightness(220);
    g_lcd.fillScreen(TFT_BLACK);

    lv_init();

    // Allocate two 1/4-screen buffers in Octal PSRAM to keep internal SRAM free
    const size_t bufPixels = SCREEN_WIDTH * (SCREEN_HEIGHT / 4);
    const size_t bufBytes  = bufPixels * sizeof(lv_color_t);

    g_buf1 = static_cast<lv_color_t*>(heap_caps_malloc(bufBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    g_buf2 = static_cast<lv_color_t*>(heap_caps_malloc(bufBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));

    if (!g_buf1 || !g_buf2) {
        Serial.println("[DisplayDriver] ERROR: PSRAM LVGL buffer allocation failed.");
        return false;
    }

    lv_disp_draw_buf_init(&g_drawBuf, g_buf1, g_buf2, bufPixels);

    lv_disp_drv_init(&g_dispDrv);
    g_dispDrv.hor_res  = SCREEN_WIDTH;
    g_dispDrv.ver_res  = SCREEN_HEIGHT;
    g_dispDrv.flush_cb = lvglFlushCb;
    g_dispDrv.draw_buf = &g_drawBuf;
    lv_disp_drv_register(&g_dispDrv);

    lv_indev_drv_init(&g_indevDrv);
    g_indevDrv.type    = LV_INDEV_TYPE_POINTER;
    g_indevDrv.read_cb = lvglTouchReadCb;
    lv_indev_drv_register(&g_indevDrv);

    Serial.println("[DisplayDriver] 800x480 RGB + GT911 + LVGL initialized in PSRAM.");
    return true;
}

void tick() {
    lv_timer_handler();
}

void setBrightness(uint8_t level) {
    g_lcd.setBrightness(level);
}

} // namespace DisplayDriver