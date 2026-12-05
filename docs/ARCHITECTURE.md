# System Architecture & Hardware Truth

## 1. Repository Layout
- `docs/ARCHITECTURE.md` — Static hardware pinouts, build flags, and bus constraints (upload to Gemini Knowledge).
- `docs/STATE.md` — Rolling session checkpoint, active working files, and next task.
- `shared/Protocol.h` — Single source of truth for packed binary structs, message enums, and inline CRC helpers.
- `crowpanel_5_advance/` — PlatformIO target 1 (HMI Master: LVGL UI, touch, RTC, audio/SD).
- `heltec_v4_r8/` — PlatformIO target 2 (RF Node: SX1262 915 MHz LoRa transceiver & sensor/packet bridge).

## 2. Node 1: Elecrow CrowPanel Advance 5.0 (HMI Master)
- **MCU / Memory:** ESP32-S3-WROOM-1-N16R8 (Dual-core Xtensa LX7 @ 240 MHz, 16 MB Flash, 8 MB Octal PSRAM).
- **Display:** 5.0" 800x480 IPS RGB parallel panel + GT911 capacitive touch controller.
- **Onboard Peripherals:** Hardware RTC (PCF8563 / BM8563 over I2C), built-in microphone, speaker amp, microSD slot, and replaceable wireless module bay (UART/SPI header).
- **PlatformIO Flags:**
  - `board = esp32-s3-devkitc-1`
  - `board_build.arduino.memory_type = qio_opi`
  - `board_build.partitions = default_16MB.csv`
  - `build_flags = -DBOARD_HAS_PSRAM -DARDUINO_USB_CDC_ON_BOOT=1`
- **Known Bus & Pin Constraints (`DO NOT CHANGE`):**
  - Allocate all LVGL draw buffers and large world/simulation state arrays in PSRAM (`ps_malloc`), never internal SRAM.
  - Onboard microphone and microSD card share multiplexed pins on the Advance 5.0—do not enable I2S mic sampling simultaneously with microSD file writes.
  - Verify exact RGB LCD data/sync pins and I2C SDA/SCL pins against the Elecrow CrowPanel Advance 5.0 schematic before modifying display/touch initialization.

## 3. Node 2: Heltec V4 R8 (RF / Telemetry Node)
- **MCU / Radio:** ESP32-S3 + Semtech SX1262 LoRa transceiver (US915 / 902–928 MHz band).
- **PlatformIO Flags:**
  - `board = esp32-s3-devkitc-1`
  - `build_flags = -DARDUINO_USB_CDC_ON_BOOT=1`
- **Known Bus & Pin Constraints (`DO NOT CHANGE`):**
  - Keep SX1262 `DIO1` ISR (`IRAM_ATTR`) strictly limited to setting a `volatile bool rxFlag = true;`—perform all SPI packet reads in `loop()` or a dedicated FreeRTOS task.
  - Never share the SX1262 hardware SPI bus with external peripherals without explicit chip-select (`CS`) isolation and `SPI.beginTransaction()`.

## 4. Inter-Node Communication
- **Transport:** Binary packet framing defined in `shared/Protocol.h` (over 915 MHz LoRa, ESP-NOW, or 115200/921600 baud UART link).
- **Struct Rules:** All wire structs must use `__attribute__((packed))`, fixed-width integers (`uint8_t`, `uint16_t`, `int32_t`), a magic sync byte (`0xA5`), protocol version byte, and trailing CRC16 checksum.

## 5. C++ Hygiene & Anti-Regression Rules
- **No Function Definitions in `.h` Files:** Headers contain `#pragma once`, `#include`s, `constexpr` constants, structs, and function declarations only. All implementations belong in `.cpp` files (unless explicitly `static inline`).
- **DO NOT CHANGE Log:**
  - *(Add verified hardware/driver fixes here as you lock them in so future chats never revert them.)*