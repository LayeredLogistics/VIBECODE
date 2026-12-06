# Project Checkpoint & Roadmap (`STATE.md`)

**Project:** *Dungeons & Dumbasses: The Sunken Pint* (`layeredlogistics/vibecode`)
**Target Hardware:** Elecrow CrowPanel Advance 5.0" (`DIS02050A`, `ESP32-S3-N16R8`, DIP `0 0` `mic&spk`, unified `role=master|player`) + optional `heltec_v4_r8`
**Status:** **Phase 1 & Phase 2 Complete and Hardware-Verified.** CrowPanel Advance 5.0 runs the dark-fantasy Tavern (*The Rusty Tankard*) and Dungeon LVGL v8.4 shell (`UiTheme` + `UiShell`) with animated tactile `CardWidget` hand cards (rarity glow, kind accents, AP affordability dimming, lift/cast/discard/draw animations, and tap-to-inspect Play/Discard modal), backed by `GameData` (PSRAM-allocated database auto-seeding 8 classes, 39 cards, 8 monsters, and 4 Walk-of-Shame curses on `littlefs:/game_data/*.json`), debounced reboot-persistent `starter_class` in `/config.ini`, live `HH:MM:SS` PCF8563 RTC clock, Core 0 I2S audio, **SYS** Diagnostics modal, and Serial CLI.

## Exact Next Task
> **Start Phase 3 — Goal 3.1 (PSRAM 2.5D Isometric Stage — `IsoRenderer.h/.cpp`):**
> 1. Implement `IsoRenderer` mounting a PSRAM-allocated RGB565 `lv_canvas` directly inside `UiShell::stageContainer()` (`536x236` viewport) with zero internal SRAM framebuffer usage.
> 2. Render a 2.5D isometric 5x4 room grid with raised stone tile edges, walls/doors/chests, hero & monster tokens (with HP pips and class/boss tinting), radial torch fog-of-war, and single-touch screen-to-iso tile picking (`screenToTile`) with active tile highlights.

## Current Verified Baseline
- [x] **Goal 0.1:** Root `platformio.ini` (`src_dir = .`), root `include/lv_conf.h`, and dual-env build structure established.
- [x] **Goal 0.2:** Base `shared/Protocol.h` packed CRC16 framing and `heltec_v4_r8/src/main.cpp` scaffolded.
- [x] **Goal 0.3:** Final game design, 8 starter classes, Walk-of-Shame penalties, Two-Tier Wi-Fi OTA, and Gemini voice pipeline locked in `docs/ARCHITECTURE.md`.
- [x] **Goal 1.1 — 16MB Dual-OTA Flags & Persistent Storage:** Verified on DIP `0 0` with `partitions_sunkpint_16mb.csv` (dual 4.5 MB OTA + ~6.87 MB LittleFS), `StorageManager.h/.cpp` (LittleFS-backed, mutex-serialized, atomic `.tmp` writes), and `AppConfig.h/.cpp` (`/config.ini`).
- [x] **Goal 1.2 — PSRAM Display, Touch & RTC Verified:** `DisplayDriver.h/.cpp` (`DIS02050A` RGB565 @ 14 MHz PCLK, `0x30` backlight + amp gate, GT911 `0x5D`, dual PSRAM LVGL v8.4 buffers `800x60` x 2) and `RtcClock.h/.cpp` (PCF8563/BM8563 `0x51`, `VL=0` verified across power cycles, live HUD clock, Serial `TIME`/`I2CSCAN` CLI).
- [x] **Goal 1.3 — Non-Blocking I2S Audio Engine Verified:** `AudioEngine.h/.cpp` running on dedicated Core 0 FreeRTOS task via modern ESP-IDF `<driver/i2s_std.h>` (`DOUT=4, BCLK=5, LRC=6`), main-loop `0x30` amp gate (`248` ON / `249` OFF with 500 ms idle-off), LittleFS 16-bit WAV streaming, PSRAM 24 kHz mono PCM playback, volume/mute controls, and Serial `BEEP`/`VOL`/`MUTE`/`PLAY`/`STOP` CLI.
- [x] **Goal 2.1 — Dark-Fantasy Tavern/Dungeon LVGL Shell Verified:** `UiTheme.h/.cpp` and `UiShell.h/.cpp` verified on hardware with locked `800x480` four-zone layout (`800x44` top bar, `560x316` center stage with `536x236` viewport, `240x316` right inspector/controls, `800x120` 4-card `180x104` bottom dock), GT911 single-touch sizing (`>= 56x56` px), tactile I2S audio cues, pop-over **SYS** Hardware Diagnostics modal, and Serial `MODE`/`DIAG` CLI.
- [x] **Goal 2.2 — 8-Class Data Engine & Persistent Class Selection Verified:** `GameData.h/.cpp`, `GameDataDefaults.h/.cpp`, and `[player] starter_class` in `AppConfig.h/.cpp` verified on hardware—allocates `GameDatabase` in PSRAM, parses via a PSRAM-backed ArduinoJson v7 allocator, auto-seeds missing `/game_data/{classes,cards,monsters,curses}.json` atomically on LittleFS (8 classes, 39 cards, 8 monsters, 4 Walk-of-Shame curses), wires live **NEXT CLASS** cycling + 2.5 s debounced `/config.ini` persistence and 4-card starter hands into `UiShell`, displays pack counts in **SYS**, and adds Serial `CLASS`/`DECK`/`RESEED` CLI.
- [x] **Goal 2.3 — Animated Tactile Cards Verified:** `CardWidget.h/.cpp` integrated into `UiShell` bottom dock with `LV_OBJ_FLAG_OVERFLOW_VISIBLE`, rarity glow borders, card-kind color accent bar & tags (`ATK`/`DEF`/`UTL`/`MSC`/`CRS`), AP pill badge with affordability dimming, smooth LVGL lift/cast/discard/draw animations, single-touch Arm → Card Detail Modal (`PLAY`/`DISCARD`/`CLOSE`), live AP tracking, and Serial `AP [0-6]` CLI.

## Locked Hardware & Build Truths (`DO NOT CHANGE`)
- **`platformio.ini` Defaults:** Keep `default_envs = crowpanel_5_advance` so toolbar Upload never overwrites the CrowPanel with `heltec_v4_r8`.
- **Rear DIP Switch (`0 0`):** Permanently set to `0 0` (`mic&spk`). `GPIO4`/`5`/`6` are dedicated to I2S speaker output; storage lives on internal LittleFS (`partitions_sunkpint_16mb.csv`).
- **Serial Console Routing:** `crowpanel_5_advance` MUST use `-DARDUINO_USB_CDC_ON_BOOT=0` (CH340 UART0); `heltec_v4_r8` keeps `-DARDUINO_USB_CDC_ON_BOOT=1`.
- **LVGL v8.4 & Include Path:** `lvgl/lvgl@^8.4.0` is pinned; `-Iinclude` is mandatory in `[env:crowpanel_5_advance]` so LVGL resolves root `include/lv_conf.h`.
- **ESP-IDF I2S Driver API:** Installed Arduino-ESP32 toolchain uses modern `<driver/i2s_std.h>` (no legacy `<driver/i2s.h>`, and `I2S_NUM_0` is not typed `i2s_port_t`—keep `constexpr auto kI2sPort = I2S_NUM_0;`). Never touch `Wire` from the Core 0 audio task; always gate `0x30` via `AudioEngine::tick()` on Core 1.
- **MSPI Flash/PSRAM RGB Anti-Glitch Rule:** Internal QIO Flash and Octal PSRAM share the ESP32-S3 MSPI bus; LittleFS sector erases stall PSRAM reads and can shift the RGB565 GDMA scanline. **NEVER** write to LittleFS synchronously inside an LVGL touch callback—always debounce/defer flash writes in `loop()` (e.g., 2.5 s debounce while audio is idle) or behind scene transitions.
- **16MB Dual-OTA + LittleFS Flash:** `partitions_sunkpint_16mb.csv` provides two 4.5 MB OTA slots (`app0`/`app1`) + ~6.87 MB LittleFS; keep `board_upload.flash_size = 16MB`, `board_upload.maximum_size = 16777216`, and `board_build.filesystem = littlefs`.
- **CrowPanel Advance 5.0 (`DIS02050A`) I2C, RGB & I2S:**
  - I2C bus: `SDA=GPIO15`, `SCL=GPIO16` (STC8H1K28 `0x30`, PCF8563/BM8563 RTC `0x51`, GT911 `0x5D` with wake pulse `GPIO1`).
  - I2S speaker bus: `DOUT=GPIO4`, `BCLK=GPIO5`, `LRC=GPIO6`, amp gate via `0x30` (`248` ON / `249` OFF).
  - RGB565 bus: `B0..B4 = 21,47,48,45,38`, `G0..G5 = 9,10,11,12,13,14`, `R0..R4 = 7,17,18,3,46`, `DE=42`, `VSYNC=41`, `HSYNC=40`, `PCLK=39`, `freq_write = 14000000`.
  - Never assign touch reset to `GPIO38` (it is RGB Blue bit `B4`).

## Progressive Build Roadmap (Attainable Goals)

### Phase 1: Hardware, OTA Config, PSRAM & Audio *(COMPLETE)*
- [x] **Goal 1.1 — 16MB Dual-OTA Flags & LittleFS Config:** Verified on hardware with `partitions_sunkpint_16mb.csv` + LittleFS on DIP `0 0`.
- [x] **Goal 1.2 — PSRAM Display, Touch & RTC:** Verified on hardware (`0x30`, `0x51`, `0x5D`, 7244 KB free PSRAM).
- [x] **Goal 1.3 — Non-Blocking I2S Audio Engine:** Verified on hardware (`AudioEngine` Core 0 task, `<driver/i2s_std.h>`, `0x30` amp gate, chime/WAV/PSRAM PCM, volume/mute).

### Phase 2: Dark-Fantasy UI, 8-Class JSON Loader & Card Widgets *(COMPLETE)*
- [x] **Goal 2.1 — Tavern/Dungeon LVGL Shell:** Verified on hardware (`UiTheme` + `UiShell`, `800x44` top bar, `560x316` stage, `240x316` right panel, `800x120` 4-card dock, `>= 56x56` px targets, **SYS** Diagnostics modal).
- [x] **Goal 2.2 — 8-Class Data Engine:** Verified on hardware (`GameData` + `GameDataDefaults`, PSRAM database + ArduinoJson v7 allocator, LittleFS auto-seeding, 8 classes / 39 cards / 8 monsters / 4 curses, live class switcher with debounced `/config.ini` persistence & starter hands).
- [x] **Goal 2.3 — Animated Tactile Cards:** Verified on hardware (`CardWidget` `180x104` cards with rarity glow, kind accents, AP affordability dimming, lift/cast/discard/draw animations, and tap-to-inspect Play/Discard modal).

### Phase 3: 2.5D Isometric Dungeon & Tactical Combat (Solo Loop)
- [ ] **Goal 3.1 — PSRAM 2.5D Isometric Stage:** Implement `IsoRenderer` with isometric tiles, doors/chests, hero/monster sprites, and radial fog-of-war in PSRAM.
- [ ] **Goal 3.2 — Exploration & d20 Encounters:** Add tap-to-move pathfinding, Torch/Stamina pips, doorway breaches, and 3-choice skill-check rooms with dice SFX.
- [ ] **Goal 3.3 — 5x4 Card Combat & Juice:** Implement `CombatEngine` (6 AP/turn, card targeting, traps/knockbacks, damage popups, screen shake, particle bursts).
- [ ] **Goal 3.4 — Walk-of-Shame Knockout System:** Implement Strikes 1-4+ (Cursed Trait Cards, confiscated loot, black-eye portrait, Dunce Cap sprite, AP drop, Soul-Debt).

### Phase 4: Tavern Hub & Persistent Saves
- [ ] **Goal 4.1 — The Rusty Tankard Screens:** Build Bounty Board, Forge/Apothecary, and Tavern Gossip log screens.
- [ ] **Goal 4.2 — Gear, Banking & Penance:** Add equipment slots, gold vault, and Hangover/Dunce-Cap/Soul-Debt clearing mechanics.
- [ ] **Goal 4.3 — Atomic Local Saves:** Save/restore character progression, gear, and active floor state cleanly to LittleFS.

### Phase 5: 8-Player Wi-Fi Relay, Master Mode & Remote OTA
- [ ] **Goal 5.1 — Wi-Fi Portal & MQTT Bridge:** Implement first-boot captive-portal Wi-Fi setup and MQTT transport wrapping `shared/Protocol.h`.
- [ ] **Goal 5.2 — Master War-Room (`role=master`):** Implement authoritative world state persistence on Master LittleFS plus Spire Cross-Section and live Chronicle Ticker UI.
- [ ] **Goal 5.3 — Drop-In Co-Op & Mischief Cards:** Enable shared-room co-op combat and remote *Mischief Cards* sent from town into active runs.
- [ ] **Goal 5.4 — Two-Tier Remote Wi-Fi OTA:** Implement `OtaUpdater` for Tier-1 LittleFS `manifest.json` asset sync and Tier-2 HTTPS SHA256-verified `firmware.bin` updates.

### Phase 6: Gemini AI Director & Voiced NPCs
- [ ] **Goal 6.1 — Procedural Floors & Bounties:** Add async Master-only Gemini JSON generator for daily floors, bosses, and custom loot cached to LittleFS.
- [ ] **Goal 6.2 — Voiced NPCs & Tavern Recaps:** Integrate `gemini-3.8-flash-tts` (24 kHz audio) on Master and stream clips to player PSRAM + I2S speakers.

### Phase 7: Final Polish & Release Prep
- [ ] **Goal 7.1 — Splash, Audio Mix & Battery UX:** Add intro splash, audio ducking, and low-battery sleep warnings.
- [ ] **Goal 7.2 — 8-Player Stress Test & Modding Guide:** Stress-test 8 concurrent clients, verify OTA rollback, and document LittleFS content packs.