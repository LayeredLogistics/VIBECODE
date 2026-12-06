# System Architecture & Hardware Truth

**Project:** *Dungeons & Dumbasses: The Sunken Pint* (`layeredlogistics/vibecode`)
**Concept:** Adult-humor, tabletop-inspired 2.5D isometric multiplayer dungeon crawler (*Gloomhaven* + *Munchkin* + *D&D*) for up to 8 players on identical CrowPanel Advance 5.0" units, with a Desk Master Server, Wi-Fi/MQTT sync, Two-Tier Remote OTA, and Gemini AI Director + voiced NPCs.

## 1. Current Repository Layout
- `platformio.ini` — Dual-env build (`crowpanel_5_advance`, `heltec_v4_r8`) with `default_envs = crowpanel_5_advance`, `src_dir = .`, and `build_src_filter`.
- `include/lv_conf.h` — Single global LVGL v8.4 configuration resolved across all libraries via `-Iinclude`.
- `shared/Protocol.h` — Single source of truth for packed binary structs, message enums, and inline CRC16 helpers.
- `crowpanel_5_advance/include/` — `DisplayDriver.h`, `StorageManager.h`, `AppConfig.h`.
- `crowpanel_5_advance/src/` — `DisplayDriver.cpp`, `StorageManager.cpp`, `AppConfig.cpp`, `main.cpp`.
- `heltec_v4_r8/src/` — `main.cpp` (optional off-grid LoRa / ESP-NOW companion node).
- `docs/ARCHITECTURE.md` — Static hardware truth, build flags, bus constraints, and game architecture.
- `docs/STATE.md` — Rolling session checkpoint, active working files, and phased Goal roadmap.

## 2. Primary Fleet Hardware: Elecrow CrowPanel Advance 5.0 (`DIS02050A`)
All units (1 Desk Master + up to 8 Player Handhelds) flash the exact same `crowpanel_5_advance` firmware binary. On boot, `sd:/config.ini` sets `role=master` (Desk World Server & War-Room display) or `role=player` (Player Handheld).

- **MCU / Memory:** ESP32-S3-WROOM-1-N16R8 (Dual-core Xtensa LX7 @ 240 MHz, 16 MB QIO Flash, 8 MB Octal PSRAM).
- **Display & Touch:** 5.0" 800x480 IPS RGB565 parallel panel + GT911 capacitive single-touch (`0x5D`) + STC8H1K28 backlight/buzzer controller (`0x30`).
- **Onboard Peripherals:** Hardware I2C RTC, built-in speaker amplifier, microSD slot, built-in mic (disabled to avoid SD conflict), replaceable wireless module bay.
- **Locked PlatformIO Flags (`[env:crowpanel_5_advance]`):**
  - `default_envs = crowpanel_5_advance` (prevents toolbar Upload from overwriting CrowPanel with `heltec_v4_r8`).
  - `board = esp32-s3-devkitc-1`, `board_build.mcu = esp32s3`, `board_build.f_cpu = 240000000L`, `board_build.f_flash = 80000000L`.
  - `board_build.flash_mode = qio`, `board_build.arduino.memory_type = qio_opi`.
  - `board_upload.flash_size = 16MB`, `board_upload.maximum_size = 16777216`, `board_build.partitions = default_16MB.csv` (provides two 6.25 MB OTA slots; no custom CSV needed).
  - `build_flags`: `-Iinclude`, `-Icrowpanel_5_advance/include`, `-DNODE_ROLE_CROWPANEL=1`, `-DBOARD_HAS_PSRAM`, `-DARDUINO_USB_MODE=1`, `-DARDUINO_USB_CDC_ON_BOOT=0` (CH340 UART0 serial), `-DLV_CONF_INCLUDE_SIMPLE`.
  - `lib_deps`: `lvgl/lvgl@^8.4.0`, `lovyan03/LovyanGFX@^1.2.0`, `bblanchon/ArduinoJson@^7.2.0`.
- **Verified Pinouts & Bus Constraints (`DO NOT CHANGE`):**
  - **I2C Bus (`Wire`):** `SDA=GPIO15`, `SCL=GPIO16` (STC8H1K28 backlight controller at `0x30`, GT911 touch at `0x5D` with wake pulse on `GPIO1`, onboard RTC).
  - **RGB565 Panel Bus:** `B0..B4 = 21, 47, 48, 45, 38`, `G0..G5 = 9, 10, 11, 12, 13, 14`, `R0..R4 = 7, 17, 18, 3, 46`, `DE=42`, `VSYNC=41`, `HSYNC=40`, `PCLK=39`, `freq_write = 14000000`.
  - **Never** assign touch reset to `GPIO38` (active RGB Blue bit `B4`) or backlight PWM to `GPIO2`.
  - **PSRAM Allocation:** Allocate LVGL v8.4 double draw buffers (`800x60` x 2), isometric tile atlases, and world state arrays in PSRAM (`ps_malloc`), never internal SRAM.
  - **microSD SPI (`HSPI`):** `MOSI=GPIO6`, `MISO=GPIO4`, `SCK=GPIO5`, `CS=GPIO0`, serialized via `StorageManager` FreeRTOS mutex. Set the back PCB DIP switch to the board revision's TF Card setting (`1 0` on V1.0/1.1, `1 1` on V1.2/1.3+) and keep I2S mic permanently disabled in firmware.
  - **Single-Touch UX Guardrail:** GT911 is single-touch—no dual-thumb virtual joysticks. Use tap-to-move tiles, tap-card -> tap-target combat, and >= 56x56 px touch targets.

## 3. Optional Satellite Node: Heltec V4 R8 (RF / Off-Grid Bridge)
- **MCU / Radio:** ESP32-S3 + Semtech SX1262 LoRa transceiver (US915 / 902-928 MHz).
- **Locked PlatformIO Flags (`[env:heltec_v4_r8]`):**
  - `board = esp32-s3-devkitc-1`, `board_build.mcu = esp32s3`, `board_build.f_cpu = 240000000L`, `board_build.flash_mode = qio`, `board_build.partitions = default_8MB.csv`.
  - `build_flags`: `-Iheltec_v4_r8/include`, `-DNODE_ROLE_HELTEC=1`, `-DARDUINO_USB_MODE=1`, `-DARDUINO_USB_CDC_ON_BOOT=1`, `-DRADIOLIB_STATIC_ONLY=1`.
  - `lib_deps`: `jgromes/RadioLib@^7.1.2`.
- **Known Bus & Pin Constraints (`DO NOT CHANGE`):**
  - Keep SX1262 `DIO1` ISR (`IRAM_ATTR`) strictly limited to setting `volatile bool rxFlag = true;`; perform all SPI reads in `loop()` or a FreeRTOS task.
  - Never share the SX1262 SPI bus without explicit `CS` isolation and `SPI.beginTransaction()`.

## 4. Networking, Protocol, OTA & Gemini Architecture
- **Binary Framing (`shared/Protocol.h`):** All wire structs use `__attribute__((packed))`, fixed-width integers (`uint8_t`, `uint16_t`, `int32_t`), magic sync byte `0xA5`, version byte, and trailing CRC16 checksum. Supports Wi-Fi/MQTT primary transport plus optional ESP-NOW/LoRa.
- **Multiplayer Sync (Home Wi-Fi):** Players configure Wi-Fi once via captive portal (or `/config.ini`) and connect to a central MQTT/WebSocket relay with zero router port-forwarding. The Desk Master (`role=master`) owns authoritative world state, shared dungeon rooms, and atomic microSD saves.
- **Two-Tier Remote Wi-Fi OTA:**
  - *Tier 1 (Content OTA):* Background microSD sync of `manifest.json` (classes, cards, monsters, sprites, WAVs) with zero reboot.
  - *Tier 2 (Firmware OTA):* Dual 6.25 MB OTA slots (`default_16MB.csv`) pulling SHA256-verified `firmware.bin` over HTTPS with automatic rollback protection.
- **Gemini AI Director (Master-Only Async FreeRTOS Task):**
  - Generates daily procedural dungeon floors, bounties, and tavern rumors as structured JSON cached to SD.
  - Synthesizes 24 kHz mono WAV NPC/narrator voice clips (`gemini-3.8-flash-tts`), cached on Master SD and streamed to player speakers, with local SD fallback when offline.

## 5. Game Systems (Data-Driven on `sd:/game_data/`)
- **8 Starter Classes (`classes.json`):** Keg-Knight, Hex-Slinger, Back-Alley Bastard, Plague-Barber, Tax-Collector, Barrel-Mancer, Doom-Bard, Feral Janitor.
- **Core Loop:** *The Rusty Tankard* Tavern Hub (Bounty Board, Forge, Gossip) -> 2.5D Isometric Delving (fog-of-war, traps, d20 skill checks) -> 5x4 Tactical Card Combat (4-card hand, 6 AP/turn) + remote *Mischief Cards* (*Suddenly, Bees!*, *Buttered Floor*, *Mystery Meat*).
- **Progressive Knockout ("Walk of Shame"):**
  - *Strike 1:* 50% HP at tavern, -15% unbanked gold, 1 Cursed Trait Card in hand.
  - *Strike 2:* Highest-rarity unequipped item confiscated, black-eye portrait, +25% shop prices.
  - *Strike 3:* Visible glowing Dunce Cap sprite, voiced NPC mockery, max AP 6 -> 5 until floor clear or bail.
  - *Strike 4+:* Stacking Soul-Debt requiring Penance Bounties or Master Terminal bribes.

## 6. C++ Hygiene & Anti-Regression Rules
- **Header/Source Separation:** `.h` files contain `#pragma once`, `#include`s, `constexpr` constants, structs, and declarations only. Implementations live in `.cpp` files (unless explicitly `static inline`).
- **File Sizing & Memory:** Keep `.h`/`.cpp` modules under ~300-350 lines; avoid heap-fragmenting `String` loops in `loop()` or RTOS tasks.
- **DO NOT CHANGE Log:**
  - Root `platformio.ini` uses `src_dir = .`, `default_envs = crowpanel_5_advance`, and `-Iinclude` so LVGL v8.4 resolves root `include/lv_conf.h` cleanly on Windows.
  - CrowPanel Advance 5.0 uses `-DARDUINO_USB_CDC_ON_BOOT=0` (CH340 UART0), `freq_write = 14000000`, and I2C `GPIO15`/`GPIO16` for backlight `0x30` + GT911 `0x5D`.