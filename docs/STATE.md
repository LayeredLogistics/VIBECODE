# Project Checkpoint (`STATE.md`)

**Last Updated:** 2026-12-05  
**Git Branch / Commit:** `main` (Display & LVGL HUD checkpoint)  
**Active Build Status:**
- [x] `shared/Protocol.h` — Compiles cleanly, CRC16 frame pack/validate verified
- [x] `crowpanel_5_advance` — Base build + 800x480 LovyanGFX RGB + GT911 + LVGL HUD implemented
- [x] `heltec_v4_r8` — Base build compiles cleanly (`main.cpp`)

## What Currently Compiles & Works
- Dual-environment `platformio.ini` (`src_dir = .`) with global `include/lv_conf.h` and `shared/Protocol.h`.
- `DisplayDriver` module (`DisplayDriver.h` / `DisplayDriver.cpp`) initializing 800x480 RGB panel, GT911 touch, and dual PSRAM LVGL framebuffers.
- Interactive boot status HUD on `crowpanel_5_advance` displaying node ID, uptime, sequence number, free SRAM/PSRAM, and touch verification button.

## Files Created / Modified in Last Session
- `crowpanel_5_advance/include/DisplayDriver.h`
- `crowpanel_5_advance/src/DisplayDriver.cpp`
- `crowpanel_5_advance/src/main.cpp`
- `docs/STATE.md`

## Known Issues / Blockers
- Hardware bench verification pending on CrowPanel Advance 5.0 (verify GT911 touch coordinates and backlight pin on physical hardware).

## Exact Next Task
1. Compile (`PlatformIO: Build`) and flash `crowpanel_5_advance` to verify the 800x480 display and GT911 touch button on hardware.
2. Build `heltec_v4_r8/include/RadioDriver.h` and `heltec_v4_r8/src/RadioDriver.cpp` for SX1262 915 MHz LoRa RX/TX.
3. Add the inter-node transport bridge (`ESP-NOW` or `UART`) so live telemetry and radio packets flow between both boards.