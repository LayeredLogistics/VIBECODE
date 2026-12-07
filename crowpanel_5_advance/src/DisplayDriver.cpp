#include "DisplayDriver.h"

#include <Wire.h>
#include <esp_heap_caps.h>

namespace DisplayDriver {

namespace {

// 20 lines x 800 px x 2 B = 32 KB per buffer (64 KB total in internal DMA SRAM)
// Eliminates PSRAM-to-PSRAM contention with the RGB565 LCD GDMA scanout.
constexpr uint16_t kLvglBufLines       = 20;
constexpr uint8_t  kBacklightOffVal    = 245;  // Values >245 are reserved for buzzer/amp/ctrl commands
constexpr uint8_t  kBacklightBootSafe  = 0x10; // Bright on both V1.0/1.1 (0x05-0x10) & V1.2/1.3 (0-245 inv)
constexpr uint8_t  kAmpEnableVal       = 248;  // STC8H1K28 speaker amplifier ON
constexpr uint8_t  kAmpDisableVal      = 249;  // STC8H1K28 speaker amplifier OFF

CrowPanel5LGFX g_lcd;
bool           g_hasCtrl0x30 = false;

lv_disp_draw_buf_t g_drawBuf;
lv_disp_drv_t      g_dispDrv;
lv_indev_drv_t     g_indevDrv;
lv_color_t*        g_buf1 = nullptr;
lv_color_t*        g_buf2 = nullptr;

bool i2cProbe(uint8_t addr) {
    Wire.beginTransmission(addr);
    return Wire.endTransmission() == 0;
}

bool sendCtrlByte(uint8_t value) {
    if (!g_hasCtrl0x30) {
        return false;
    }
    Wire.beginTransmission(I2C_ADDR_CTRL);
    Wire.write(value);
    return Wire.endTransmission() == 0;
}

void initAdvanceBoardI2c() {
    Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, 100000);
    delay(20);

    g_hasCtrl0x30 = i2cProbe(I2C_ADDR_CTRL);
    if (g_hasCtrl0x30) {
        sendCtrlByte(kBacklightBootSafe);
        sendCtrlByte(kAmpDisableVal);
        Serial.println("[DisplayDriver] STC8H1K28 controller (0x30) OK (BL on, amp muted).");
    } else {
        Serial.println("[DisplayDriver] WARNING: Controller 0x30 not detected on GPIO15/16.");
    }

    // Bounded GT911 wake pulse on GPIO1 if touch does not immediately ACK at 0x5D
    if (!i2cProbe(I2C_ADDR_GT911) && g_hasCtrl0x30) {
        pinMode(PIN_TOUCH_WAKE, OUTPUT);
        digitalWrite(PIN_TOUCH_WAKE, LOW);
        delay(20);
        pinMode(PIN_TOUCH_WAKE, INPUT);
        delay(50);
    }

    Serial.printf("[DisplayDriver] GT911 probe (0x5D): %s\n",
                  i2cProbe(I2C_ADDR_GT911) ? "OK" : "NOT FOUND");
}

void lvglFlushCb(lv_disp_drv_t* drv, const lv_area_t* area, lv_color_t* colorP) {
    const uint32_t w = static_cast<uint32_t>(area->x2 - area->x1 + 1);
    const uint32_t h = static_cast<uint32_t>(area->y2 - area->y1 + 1);

    g_lcd.pushImageDMA(area->x1, area->y1, w, h, reinterpret_cast<lgfx::rgb565_t*>(&colorP->full));
    g_lcd.waitDMA();

    lv_disp_flush_ready(drv);
}

void lvglTouchReadCb(lv_indev_drv_t* /*drv*/, lv_indev_data_t* data) {
    uint16_t tx = 0;
    uint16_t ty = 0;
    if (g_lcd.getTouch(&tx, &ty)) {
        data->state   = LV_INDEV_STATE_PR;
        data->point.x = static_cast<lv_coord_t>(tx);
        data->point.y = static_cast<lv_coord_t>(ty);
    } else {
        data->state = LV_INDEV_STATE_REL;
    }
}

}  // namespace

CrowPanel5LGFX::CrowPanel5LGFX() {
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

    {
        auto cfg = _panelInstance.config_detail();
        cfg.use_psram = 1;
        _panelInstance.config_detail(cfg);
    }

    {
        auto cfg = _busInstance.config();
        cfg.panel = &_panelInstance;

        // Verified CrowPanel Advance 5.0 (DIS02050A) 16-bit RGB565 data bus
        cfg.pin_d0  = GPIO_NUM_21;  // B0
        cfg.pin_d1  = GPIO_NUM_47;  // B1
        cfg.pin_d2  = GPIO_NUM_48;  // B2
        cfg.pin_d3  = GPIO_NUM_45;  // B3
        cfg.pin_d4  = GPIO_NUM_38;  // B4
        cfg.pin_d5  = GPIO_NUM_9;   // G0
        cfg.pin_d6  = GPIO_NUM_10;  // G1
        cfg.pin_d7  = GPIO_NUM_11;  // G2
        cfg.pin_d8  = GPIO_NUM_12;  // G3
        cfg.pin_d9  = GPIO_NUM_13;  // G4
        cfg.pin_d10 = GPIO_NUM_14;  // G5
        cfg.pin_d11 = GPIO_NUM_7;   // R0
        cfg.pin_d12 = GPIO_NUM_17;  // R1
        cfg.pin_d13 = GPIO_NUM_18;  // R2
        cfg.pin_d14 = GPIO_NUM_3;   // R3
        cfg.pin_d15 = GPIO_NUM_46;  // R4

        cfg.pin_henable = GPIO_NUM_42;
        cfg.pin_vsync   = GPIO_NUM_41;
        cfg.pin_hsync   = GPIO_NUM_40;
        cfg.pin_pclk    = GPIO_NUM_39;

        // 12 MHz PCLK gives RGB GDMA headroom during Wi-Fi + LittleFS MSPI traffic
        cfg.freq_write = 12000000;

        cfg.hsync_polarity    = 0;
        cfg.hsync_front_porch = 8;
        cfg.hsync_pulse_width = 4;
        cfg.hsync_back_porch  = 8;

        cfg.vsync_polarity    = 0;
        cfg.vsync_front_porch = 8;
        cfg.vsync_pulse_width = 4;
        cfg.vsync_back_porch  = 8;

        cfg.pclk_active_neg = 1;
        cfg.de_idle_high    = 0;
        cfg.pclk_idle_high  = 0;

        _busInstance.config(cfg);
    }
    _panelInstance.setBus(&_busInstance);

    {
        auto cfg = _touchInstance.config();
        cfg.x_min           = 0;
        cfg.x_max           = SCREEN_WIDTH - 1;
        cfg.y_min           = 0;
        cfg.y_max           = SCREEN_HEIGHT - 1;
        cfg.pin_int         = PIN_TOUCH_INT;
        cfg.pin_rst         = PIN_TOUCH_RST;
        cfg.bus_shared      = false;
        cfg.offset_rotation = 0;
        cfg.i2c_port        = 0;
        cfg.i2c_addr        = I2C_ADDR_GT911;
        cfg.pin_sda         = PIN_I2C_SDA;
        cfg.pin_scl         = PIN_I2C_SCL;
        cfg.freq            = 400000;
        _touchInstance.config(cfg);
        _panelInstance.setTouch(&_touchInstance);
    }

    setPanel(&_panelInstance);
}

bool init() {
    initAdvanceBoardI2c();

    if (!g_lcd.init()) {
        Serial.println("[DisplayDriver] ERROR: LovyanGFX init() failed.");
        return false;
    }

    g_lcd.setColorDepth(16);
    g_lcd.fillScreen(TFT_BLACK);

    lv_init();

    const size_t bufPixels = static_cast<size_t>(SCREEN_WIDTH) * kLvglBufLines;
    const size_t bufBytes  = bufPixels * sizeof(lv_color_t);

    // Prefer internal DMA SRAM to avoid PSRAM bus contention with RGB LCD GDMA
    g_buf1 = static_cast<lv_color_t*>(heap_caps_malloc(bufBytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA));
    g_buf2 = static_cast<lv_color_t*>(heap_caps_malloc(bufBytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA));
    bool inInternalSram = (g_buf1 != nullptr && g_buf2 != nullptr);

    if (!inInternalSram) {
        if (g_buf1 != nullptr) { std::free(g_buf1); g_buf1 = nullptr; }
        if (g_buf2 != nullptr) { std::free(g_buf2); g_buf2 = nullptr; }
        g_buf1 = static_cast<lv_color_t*>(ps_malloc(bufBytes));
        g_buf2 = static_cast<lv_color_t*>(ps_malloc(bufBytes));
    }

    if (g_buf1 == nullptr || g_buf2 == nullptr) {
        Serial.println("[DisplayDriver] ERROR: Failed to allocate LVGL draw buffers.");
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

    Serial.printf("[DisplayDriver] CrowPanel Advance 5.0 ready (LVGL 800x%u x2 in %s, 12 MHz PCLK).\n",
                  static_cast<unsigned>(kLvglBufLines),
                  inInternalSram ? "Internal DMA SRAM" : "PSRAM");
    return true;
}

void tick() {
#if !LV_TICK_CUSTOM
    static uint32_t lastTickMs = 0;
    const uint32_t now = millis();
    if (lastTickMs == 0) {
        lastTickMs = now;
    }
    lv_tick_inc(now - lastTickMs);
    lastTickMs = now;
#endif
    lv_timer_handler();
}

void setBrightness(uint8_t level) {
    if (!g_hasCtrl0x30) {
        return;
    }
    // V1.2/V1.3+ STC8H1K28 inverted scale: 0 = brightest, 245 = off
    uint8_t ctrlVal = kBacklightOffVal;
    if (level > 0) {
        ctrlVal = static_cast<uint8_t>(
            kBacklightOffVal - ((static_cast<uint16_t>(level) * kBacklightOffVal) / 255)
        );
    }
    sendCtrlByte(ctrlVal);
}

void setAmpEnabled(bool enable) {
    sendCtrlByte(enable ? kAmpEnableVal : kAmpDisableVal);
}

}  // namespace DisplayDriver