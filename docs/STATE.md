# Project Checkpoint & Roadmap (`STATE.md`)

**Project:** *Dungeons & Dumbasses: The Sunken Pint* (`layeredlogistics/vibecode`)
**Target Hardware:** Elecrow CrowPanel Advance 5.0" (`DIS02050A`, `ESP32-S3-N16R8`, unified `role=master|player`) + optional `heltec_v4_r8`
**Status:** CrowPanel Advance 5.0 boots rock-steady at 800x480 with PSRAM double-buffering, STC8H1K28 (`0x30`) backlight, GT911 (`0x5D`) touch, CH340 Serial logging, and `StorageManager` / `AppConfig` compiled and wired into `main.cpp`. Next up: confirm microSD mount on hardware and add onboard RTC to close Goal 1.1 & Goal 1.2.

## Exact Next Task
> **Finish Goal 1.1 & Start Goal 1.2 (microSD Mount Verification + Onboard RTC):**
> 1. Confirm FAT32 microSD card mounts cleanly on hardware (`SD: OK` + auto-created `/config.ini` and game folders) with the back DIP switch matched to board revision (`1 0` or `1 1`), and verify `SD_CS` pin behavior if mount still fails.
> 2. Add onboard hardware RTC (I2C on `GPIO15`/`GPIO16`) read/set helpers to `crowpanel_5_advance` and display live world time on the boot HUD.

## Current Verified Baseline
- [x] **Goal 0.1:** Root `platformio.ini` (`src_dir = .`), root `include/lv_conf.h`, and dual-env build structure established.
- [x] **Goal 0.2:** Base `shared/Protocol.h` packed CRC16 framing and `heltec_v4_r8/src/main.cpp` scaffolded.
- [x] **Goal 0.3:** Final game design, 8 starter classes, Walk-of-Shame penalties, Two-Tier Wi-Fi OTA, and Gemini voice pipeline locked in `docs/ARCHITECTURE.md`.
- [x] **Goal 1.1a — Build & Config Code:** Removed duplicate `crowpanel_5_advance/include/lv_conf.h`, locked `platformio.ini` (16MB OTA flags, `-Iinclude`, `ArduinoJson@^7.2.0`, `default_envs = crowpanel_5_advance`, CH340 UART0 serial), and implemented `StorageManager.h/.cpp` + `AppConfig.h/.cpp` wired into `main.cpp`.
- [x] **Goal 1.2a — Advance 5.0 Display & Touch Verified:** Rewrote `DisplayDriver.h/.cpp` for verified `DIS02050A` RGB565 pins (`14 MHz` PCLK), I2C `0x30` backlight, GT911 `0x5D` touch on `GPIO15`/`GPIO16`, and dual PSRAM LVGL v8.4 buffers (`800x60` x 2). Confirmed rock-steady display and working touch on hardware.
- [ ] **Goal 1.1b — Hardware microSD Mount:** Verify FAT32 microSD card mount (`SD: OK`) and `/config.ini` creation on hardware.
- [ ] **Goal 1.2b — Onboard RTC:** Probe and integrate onboard I2C RTC on `GPIO15`/`GPIO16` for persistent world clock.

## Locked Hardware & Build Truths (`DO NOT CHANGE`)
- **`platformio.ini` Defaults:** Keep `default_envs = crowpanel_5_advance` so toolbar Upload never overwrites the CrowPanel with `heltec_v4_r8`.
- **Serial Console Routing:** `crowpanel_5_advance` MUST use `-DARDUINO_USB_CDC_ON_BOOT=0` (CH340 UART0); `heltec_v4_r8` keeps `-DARDUINO_USB_CDC_ON_BOOT=1`.
- **LVGL v8.4 & Include Path:** `lvgl/lvgl@^8.4.0` is pinned; `-Iinclude` is mandatory in `[env:crowpanel_5_advance]` so LVGL resolves root `include/lv_conf.h`.
- **16MB Dual-OTA Flash:** `default_16MB.csv` provides two 6.25MB OTA slots; keep `board_upload.flash_size = 16MB` and `board_upload.maximum_size = 16777216`.
- **CrowPanel Advance 5.0 (`DIS02050A`) Display & Touch:**
  - I2C bus: `SDA=GPIO15`, `SCL=GPIO16` (STC8H1K28 backlight at `0x30`, GT911 touch at `0x5D`, wake pulse `GPIO1`).
  - RGB565 bus: `B0..B4 = 21,47,48,45,38`, `G0..G5 = 9,10,11,12,13,14`, `R0..R4 = 7,17,18,3,46`, `DE=42`, `VSYNC=41`, `HSYNC=40`, `PCLK=39`, `freq_write = 14000000`.
  - Never assign touch reset to `GPIO38` (it is RGB Blue bit `B4`).

## Progressive Build Roadmap (Attainable Goals)

### Phase 1: Hardware, OTA Config, PSRAM & Audio
- [ ] **Goal 1.1 — 16MB Dual-OTA Flags & SD Config:** *(Code done; pending physical FAT32 microSD mount verification.)*
- [ ] **Goal 1.2 — PSRAM Display, Touch & RTC:** *(Display & GT911 verified on hardware; pending onboard I2C RTC integration.)*
- [ ] **Goal 1.3 — Non-Blocking SD WAV Audio Engine:** Implement `AudioEngine` on a dedicated FreeRTOS task streaming 24 kHz mono WAV SFX from microSD with mute/volume controls.

### Phase 2: Dark-Fantasy UI, 8-Class JSON Loader & Card Widgets
- [ ] **Goal 2.1 — Tavern/Dungeon LVGL Shell:** Build dark-fantasy theme, fonts, top status bar (`800x44`), right context panel (`240x316`), and bottom card dock (`800x120`) with >= 56x56 px targets.
- [ ] **Goal 2.2 — 8-Class Data Engine:** Implement `GameData` loading all 8 starter classes, card decks, monsters, and curses from `sd:/game_data/`.
- [ ] **Goal 2.3 — Animated Tactile Cards:** Build reusable `180x104` card widget with rarity glow, tap-to-inspect modal, and play/discard animation.

### Phase 3: 2.5D Isometric Dungeon & Tactical Combat (Solo Loop)
- [ ] **Goal 3.1 — PSRAM 2.5D Isometric Stage:** Implement `IsoRenderer` with isometric tiles, doors/chests, hero/monster sprites, and radial fog-of-war in PSRAM.
- [ ] **Goal 3.2 — Exploration & d20 Encounters:** Add tap-to-move pathfinding, Torch/Stamina pips, doorway breaches, and 3-choice skill-check rooms with dice SFX.
- [ ] **Goal 3.3 — 5x4 Card Combat & Juice:** Implement `CombatEngine` (6 AP/turn, card targeting, traps/knockbacks, damage popups, screen shake, particle bursts).
- [ ] **Goal 3.4 — Walk-of-Shame Knockout System:** Implement Strikes 1-4+ (Cursed Trait Cards, confiscated loot, black-eye portrait, Dunce Cap sprite, AP drop, Soul-Debt).

### Phase 4: Tavern Hub & Persistent Saves
- [ ] **Goal 4.1 — The Rusty Tankard Screens:** Build Bounty Board, Forge/Apothecary, and Tavern Gossip log screens.
- [ ] **Goal 4.2 — Gear, Banking & Penance:** Add equipment slots, gold vault, and Hangover/Dunce-Cap/Soul-Debt clearing mechanics.
- [ ] **Goal 4.3 — Atomic Local Saves:** Save/restore character progression, gear, and active floor state cleanly to microSD.

### Phase 5: 8-Player Wi-Fi Relay, Master Mode & Remote OTA
- [ ] **Goal 5.1 — Wi-Fi Portal & MQTT Bridge:** Implement first-boot captive-portal Wi-Fi setup and MQTT transport wrapping `shared/Protocol.h`.
- [ ] **Goal 5.2 — Master War-Room (`role=master`):** Implement authoritative world state persistence on Master SD plus Spire Cross-Section and live Chronicle Ticker UI.
- [ ] **Goal 5.3 — Drop-In Co-Op & Mischief Cards:** Enable shared-room co-op combat and remote *Mischief Cards* sent from town into active runs.
- [ ] **Goal 5.4 — Two-Tier Remote Wi-Fi OTA:** Implement `OtaUpdater` for Tier-1 SD `manifest.json` asset sync and Tier-2 HTTPS SHA256-verified `firmware.bin` updates.

### Phase 6: Gemini AI Director & Voiced NPCs
- [ ] **Goal 6.1 — Procedural Floors & Bounties:** Add async Master-only Gemini JSON generator for daily floors, bosses, and custom loot cached to SD.
- [ ] **Goal 6.2 — Voiced NPCs & Tavern Recaps:** Integrate `gemini-3.8-flash-tts` (24 kHz WAV) on Master, cache clips on SD, and stream to player speakers.

### Phase 7: Final Polish & Release Prep
- [ ] **Goal 7.1 — Splash, Audio Mix & Battery UX:** Add intro splash, audio ducking, and low-battery sleep warnings.
- [ ] **Goal 7.2 — 8-Player Stress Test & Modding Guide:** Stress-test 8 concurrent clients, verify OTA rollback, and document SD-card expansion packs.