# System Architecture & Hardware Truth

**Project:** *Dungeons & Dumbasses: The Sunken Pint* (`layeredlogistics/vibecode`)
**Concept:** Adult-humor, tabletop-inspired 2.5D isometric multiplayer dungeon crawler (*Gloomhaven* + *Munchkin* + *D&D*) for up to 8 players on identical CrowPanel Advance 5.0" units, with a Desk Master Server, Wi-Fi/MQTT sync, Two-Tier Remote OTA, and Gemini AI Director + voiced NPCs.

## 1. Current Repository Layout
- `platformio.ini` — Dual-env build (`crowpanel_5_advance`, `heltec_v4_r8`) with `default_envs = crowpanel_5_advance`, `src_dir = .`, and `build_src_filter`.
- `partitions_sunkpint_16mb.csv` — Custom 16 MB Flash layout: two 4.5 MB OTA slots (`app0`/`app1`) + ~6.87 MB internal LittleFS (`spiffs` subtype).
- `include/lv_conf.h` — Single global LVGL v8.4 configuration resolved across all libraries via `-Iinclude` (enables Montserrat `12`–`28` + `36` for carved title plaques).
- `shared/Protocol.h` — Single source of truth for packed binary structs, message enums, and inline CRC16 helpers.
- `crowpanel_5_advance/include/` — `DisplayDriver.h`, `StorageManager.h`, `AppConfig.h`, `RtcClock.h`, `AudioEngine.h`, `NetBridge.h`, `MasterEngine.h`, `CoopEngine.h`, `OtaUpdater.h`, `AiDirector.h`, `VoiceEngine.h`, `TitleSplash.h`, `UiTheme.h`, `UiShell.h`, `GameData.h`, `GameDataDefaults.h`, `CardWidget.h`, `IsoRenderer.h`, `ExplorationEngine.h`, `CombatEngine.h`, `WalkOfShame.h`, `TavernHub.h`, `GearVault.h`, `SaveManager.h`.
- `crowpanel_5_advance/src/` — `DisplayDriver.cpp`, `StorageManager.cpp`, `AppConfig.cpp`, `RtcClock.cpp`, `AudioEngine.cpp`, `NetBridge.cpp`, `MasterEngine.cpp`, `CoopEngine.cpp`, `OtaUpdater.cpp`, `AiDirector.cpp`, `VoiceEngine.cpp`, `TitleSplash.cpp`, `UiTheme.cpp`, `UiShell.cpp`, `GameData.cpp`, `GameDataDefaults.cpp`, `CardWidget.cpp`, `IsoRenderer.cpp`, `ExplorationEngine.cpp`, `CombatEngine.cpp`, `WalkOfShame.cpp`, `TavernHub.cpp`, `GearVault.cpp`, `SaveManager.cpp`, `main.cpp`.
- `heltec_v4_r8/src/` — `main.cpp` (optional off-grid LoRa / ESP-NOW companion node).
- `docs/ARCHITECTURE.md` — Static hardware truth, build flags, bus constraints, and game architecture.
- `docs/STATE.md` — Rolling session checkpoint, deferred test notes, active working files, and phased Goal roadmap.

## 2. Primary Fleet Hardware: Elecrow CrowPanel Advance 5.0 (`DIS02050A`)
All units (1 Desk Master + up to 8 Player Handhelds) flash the exact same `crowpanel_5_advance` firmware binary. On boot, `littlefs:/config.ini` sets `role=master` (Desk World Server & War-Room display) or `role=player` (Player Handheld).

- **MCU / Memory:** ESP32-S3-WROOM-1-N16R8 (Dual-core Xtensa LX7 @ 240 MHz, 16 MB QIO Flash, 8 MB Octal PSRAM).
- **Display & Touch:** 5.0" 800x480 IPS RGB565 parallel panel + GT911 capacitive single-touch (`0x5D`) + STC8H1K28 backlight/buzzer/amp controller (`0x30`).
- **Onboard Peripherals:** Hardware I2C RTC (PCF8563/BM8563 at `0x51`), built-in I2S speaker amplifier (NS4168), internal 16 MB Flash (LittleFS), replaceable wireless module bay.
- **Locked PlatformIO Flags (`[env:crowpanel_5_advance]`):**
  - `default_envs = crowpanel_5_advance` (prevents toolbar Upload from overwriting CrowPanel with `heltec_v4_r8`).
  - `board = esp32-s3-devkitc-1`, `board_build.mcu = esp32s3`, `board_build.f_cpu = 240000000L`, `board_build.f_flash = 80000000L`.
  - `board_build.flash_mode = qio`, `board_build.arduino.memory_type = qio_opi`.
  - `board_upload.flash_size = 16MB`, `board_upload.maximum_size = 16777216`, `board_build.partitions = partitions_sunkpint_16mb.csv`, `board_build.filesystem = littlefs`.
  - `build_flags`: `-Iinclude`, `-Icrowpanel_5_advance/include`, `-DNODE_ROLE_CROWPANEL=1`, `-DBOARD_HAS_PSRAM`, `-DARDUINO_USB_MODE=1`, `-DARDUINO_USB_CDC_ON_BOOT=0` (CH340 UART0 serial), `-DLV_CONF_INCLUDE_SIMPLE`.
  - `lib_deps`: `lvgl/lvgl@^8.4.0`, `lovyan03/LovyanGFX@^1.2.0`, `bblanchon/ArduinoJson@^7.2.0`, `knolleary/PubSubClient@^2.8`.
- **Verified Pinouts & Bus Constraints (`DO NOT CHANGE`):**
  - **Rear DIP Switch (`DO NOT CHANGE`):** Permanently set to **`0 0` (`mic&spk`)** on all fleet units. `GPIO4`/`GPIO5`/`GPIO6` are dedicated to I2S audio while `StorageManager` runs on internal LittleFS with zero SD/I2S bus conflict.
  - **I2C Bus (`Wire`):** `SDA=GPIO15`, `SCL=GPIO16` — STC8H1K28 (`0x30`), PCF8563/BM8563 RTC (`0x51`), GT911 touch (`0x5D` with wake pulse on `GPIO1`). All `Wire` traffic runs exclusively on Core 1.
  - **I2S Speaker Bus:** `DOUT=GPIO4`, `BCLK=GPIO5`, `LRC=GPIO6`, driven by `AudioEngine` on a dedicated Core 0 FreeRTOS task via modern ESP-IDF `<driver/i2s_std.h>` (6 DMA descriptors, `auto_clear = true`, 6-descriptor silence flush, 10 ms anti-click PCM fade). Synthesizes PSRAM multi-voice PCM fanfare (`playSplashFanfare()`), woody keg knock (`playWoodKnock()`), comic trombone riff (`playTromboneFail()`), and plays LittleFS `.wav` files by loading into PSRAM under `StorageManager::getBusMutex()` before releasing the mutex and streaming I2S frames. Amp gating via STC8H1K28 (`0x30`: `248` = ON, `249` = OFF) runs strictly on Core 1 via `AudioEngine::tick()` -> `DisplayDriver::setAmpEnabled()`, keeping the amp stably enabled while unmuted to eliminate power-down pops.
  - **RGB565 Panel Bus:** `B0..B4 = 21,47,48,45,38`, `G0..G5 = 9,10,11,12,13,14`, `R0..R4 = 7,17,18,3,46`, `DE=42`, `VSYNC=41`, `HSYNC=40`, `PCLK=39`, `freq_write = 12000000` (12 MHz PCLK for RGB GDMA headroom during Wi-Fi + LittleFS MSPI traffic).
  - **Never** assign touch reset to `GPIO38` (active RGB Blue bit `B4`) or backlight PWM to `GPIO2`.
  - **Memory Placement (Internal DMA SRAM vs. PSRAM):**
    - **Internal DMA SRAM:** Allocate LVGL v8.4 double draw buffers (`800x20` x 2, 64 KB total) via `heap_caps_malloc(..., MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA)` (with PSRAM fallback) so LVGL rendering never contends with the 12 MHz RGB565 LCD GDMA scanout on the Octal PSRAM bus.
    - **PSRAM (`ps_malloc`/`ps_calloc`):** Allocate the LovyanGFX 800x480 RGB565 framebuffer, `GameDatabase` (`GameData`), `LootTableDb` (`GearVault`), `HeroSaveSnapshot` (~7.5 KB in `main.cpp` via `allocSaveSnapshot()`), `SaveManager` 16 KB JSON scratchpads, ArduinoJson v7 allocators, the `792x308` RGB565 `IsoRenderer` canvas (~476 KB), `AiDirector` / `VoiceEngine` HTTP buffers (up to 1 MB PSRAM), and decoded/synthesized PCM & WAV buffers in PSRAM—never on the 8 KB `loopTask` stack.
  - **Internal Storage (`LittleFS`) & MSPI Bus Discipline:** Serialized via `StorageManager` FreeRTOS mutex (`getBusMutex()`) with atomic `.tmp` + `rename` writes (`writeTextFileAtomic()`). Because QIO Flash and Octal PSRAM share the ESP32-S3 MSPI bus, **never** write to LittleFS synchronously inside an LVGL touch callback—debounce/defer flash writes in `loop()` behind `isSafeForFlashWrite()` (Tavern mode, TitleSplash dismissed, no modals open, audio idle) so sector erases never starve the RGB LCD GDMA FIFO.
  - **Single-Touch UX, Title Splash & Adaptive 800x480 Shell (`TitleSplash` + `UiTheme` + `UiShell` + `CardWidget` + `IsoRenderer`):**
    - GT911 is single-touch—no dual-thumb virtual joysticks, minimum `>= 56x56` px buttons.
    - **Title Splash (`TitleSplash`):** Full-screen `800x480` oak-and-brass arcade intro with wrought-iron chains, 18 carved `Montserrat 36` letter plaques (`DUNGEONS` & `& DUMBASSES`) dropping letter-by-letter with overshoot physics synchronized to `AudioEngine::playSplashFanfare()`, foaming ale tankard crest (`~ THE SUNKEN PINT ~`), opaque Y-bobbing side wall-sconce torches (zero per-frame corner-mask rebuilds), bouncing corner taunt badge (cycles 20 built-in + live `AiDirector` jokes with `playWoodKnock()`, 5-tap crimson *"BAR TAB OVERDUE — PAY UP, DUMBASS!"* Easter egg with `playTromboneFail()`), interactive bottom status/AI teaser pill, and `ENTER THE TAVERN` / `OPEN WAR-ROOM` button (replayable anytime via `SPLASH` CLI).
    - **Tavern Mode:** `800x44` top status bar, `560x316` center stage with 3 tactile `164x56` px action buttons (`NEXT CLASS >`, `AI GEN`, `HEAR RUMOR`), `240x316` right context panel (`DELVE FLOOR 1`, `AUDIO`, `SYS`), `800x120` bottom dock (`4` x `180x104` cards with double-tap modal triggers), and pop-over **SYS** Diagnostics, **Tavern** (Bounty/Forge/Gossip/Backpack & Vault/Mischief), and **Walk-of-Shame** modals.
    - **Dungeon Mode (Full-Bleed):** Hides the right panel and Tavern header so `stageViewport_` expands to `800x316` (`792x308` PSRAM `IsoRenderer` canvas with `144x58` px tiles). Floating glass pills (Top-Left room/torch/block badge, Top-Right event toast) and a Bottom-Right `128x56` px context button (`END TURN` / `ALE STOP`) sit above the canvas without blocking tile taps; bottom dock keeps `LV_OBJ_FLAG_OVERFLOW_VISIBLE` for Arm -> Inspect/Play/Discard card animations.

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
- **Binary Framing (`shared/Protocol.h`):** All wire structs use `__attribute__((packed))`, fixed-width integers (`uint8_t`, `uint16_t`, `int32_t`), magic sync bytes `0xA5 0x5A`, version byte, and trailing CRC16 checksum. Supports Wi-Fi/MQTT primary transport plus optional ESP-NOW/LoRa.
- **Multiplayer Sync (`NetBridge` over Home Wi-Fi):** Players configure Wi-Fi & MQTT once via first-boot SoftAP captive portal (`SunkenPint-Setup-XXXX` at `192.168.4.1`) or Serial CLI (`WIFI`/`MQTT`/`PORTAL`) persisted to `/config.ini`, then connect to a central MQTT broker (`<prefix>/frames`) with zero router port-forwarding. The Desk Master (`role=master`) owns authoritative world state (`/saves/world_state.json`), War-Room Spire Cross-Section, and Chronicle Ticker; `CoopEngine` renders drop-in `kAlly` party members and applies remote Mischief cards.
- **Two-Tier Remote Wi-Fi OTA (`OtaUpdater`):**
  - *Tier 1 (Content OTA):* Background LittleFS sync of `manifest.json` (`/game_data/*.json`) using self-contained FIPS 180-4 SHA-256 verification and atomic writes with zero reboot.
  - *Tier 2 (Firmware OTA):* Dual 4.5 MB OTA slots (`partitions_sunkpint_16mb.csv`) pulling SHA-256-verified `firmware.bin` over HTTP/HTTPS with automatic rollback protection.
- **Gemini AI Director & Voiced NPCs (`AiDirector` + `VoiceEngine`):**
  - `AiDirector` (`gemini-3.5-flash-lite`) runs on an async Core 0 FreeRTOS task using `HTTPClient::writeToStream()` into a `Stream`-derived `PsramBufferSink`, generating daily floor themes, bosses, bounties, and tavern rumors cached to `/game_data/daily_director.json` during Tavern-Idle.
  - `VoiceEngine` (`gemini-3.8-flash-tts`, `Charon` voice) synthesizes 24 kHz 16-bit mono PCM on Core 0, trims trailing Gemini clipping artifacts (`trimTrailingArtifact()`), plays immediately via `AudioEngine::playPcmMono()`, and stages a 44-byte RIFF/WAVE copy in PSRAM to flush atomically to `/audio/tts/{rumor,taunt,say}.{wav,hash}` (FNV-1a 32-bit hash validated) during Tavern-Idle for zero-quota offline replay.

## 5. Game Systems (Data-Driven on `littlefs:/game_data/`)
- **PSRAM Data Engine (`GameData` + `GameDataDefaults`):** Auto-seeds `/game_data/{classes,cards,monsters,curses}.json` from Flash `.rodata` on first boot (atomic LittleFS writes) and parses all packs into a PSRAM-allocated `GameDatabase` (`8` starter classes, `39` cards including `3` Mischief and `4` Curse cards, `8` monsters, `4` knockout strikes) ready for Tier-1 Content OTA overrides. Active `starter_class`, `gemini_api_key`, `muted`, and `volume` persist in `/config.ini` via debounced Tavern-Idle writes.
- **Atomic Character Persistence (`SaveManager`):** Allocates `HeroSaveSnapshot` (~7.5 KB) in PSRAM (`ps_calloc`), zeros in-place via `std::memset` on load, serializes full hero state (class, Floor/Room, HP, Torch, Carried & Vaulted gold, 8 equipped slots, 24-slot Backpack, 32-slot Footlocker, Walk-of-Shame state, active Bounty, Forge DMG) to `/saves/hero_save.json` in PSRAM, and flushes via `StorageManager::writeTextFileAtomic()` on a 3.0 s deferred debounce in `loop()` while audio is idle. Auto-restores on boot; supports `SAVE` and `WIPE` CLI commands.
- **Procedural Gear & Gold Vault (`GearVault`):** Auto-seeds and loads `/game_data/loot_tables.json` into PSRAM (`32` Prefixes × `32` Bases × `24` Suffixes = **24,576+ combinations**, expandable to `48 × 48 × 36` via Master/OTA world-gen pushes). Supports **8 equipment slots** (`Main Hand`, `Off-Hand`, `Armor`, `Head`, `Feet`, `Ring 1`, `Ring 2`, `Neck/Trinket`) with live stat rollups (`+DMG`, `+Max HP`, `+Starting BLK`, `+d20`, `+Torch`), a weightless **24-slot Delve Backpack**, a **32-slot safe Tavern Footlocker**, 4-way sorting (`RARITY`, `SLOT`, `VALUE`, `POWER`), and split **Carried vs. Vaulted Gold** (`BANK ALL`).
- **Tavern Hub (`TavernHub`):** Zero-heap state for **Bounty Board** (3 contracts auto-tracking kills, room breaches, and chests with live `OPEN`/`ACTIVE`/`CLAIM` dock badges), **Forge & Brew** (Stew full heal, Torch refill, Whetstone `+1` permanent delve DMG up to `+3` respecting Walk-of-Shame surcharges), and **Tavern Gossip** (6-entry newest-first chronicle ring buffer + Vault/Backpack/Mischief access).
- **Exploration & Blind Encounters (`ExplorationEngine`):** Zero-heap BFS tap-to-move pathfinding (`160 ms/step`), Torch fuel pips (`0–8+` scaling fog radius `1–3`), procedural 5x4 cellar room breaches with random Ale Stop shrines, and 3-choice blind d20 encounters (hidden DCs, uniform button styling, Fisher-Yates shuffled choice order, class + gear `d20Bonus`).
- **Tactical 5x4 Card Combat (`CombatEngine`):** Armed-card crimson/emerald target highlights, direct tap-monster-to-cast + modal auto-target, Defense block shields (`BLK`), Utility heals/damage charge, directional knockback (wall/pillar slams `+2`, spike trap `+4`, pit instant-kills), monster death + gold drops, room-clear `+20G` + procedural loot drop, and enemy turn AI on **END TURN**.
- **Scaling Progressive Knockout (`WalkOfShame`):**
  - *Strike 1:* 50% HP at tavern, `-15%` carried gold (Vault safe), 1 Cursed Trait Card injected into Dungeon hand slot 4.
  - *Strike 2:* `-20%` carried gold, 1 highest-rarity Backpack item confiscated (Footlocker safe), black-eye flag, `+25%` Tavern shop surcharge.
  - *Strike 3:* `-25%` carried gold, 1 Backpack item confiscated, glowing Dunce Cap sprite (`IsoEntity::dunceCap`), max AP `-1` until floor clear or bail, `+35%` shop surcharge.
  - *Strike 4+:* `-35%` carried gold, 2 Backpack items confiscated, stacking Soul-Debt (`+50G` + `25G`/extra strike), `-2` max AP at Strike 5+, `+50%` shop surcharge. Cleared via Tavern `PAY BAIL` (draws from Carried + Vaulted gold) or shaved down via **Penance Bounties**.
- **8 Starter Classes (`classes.json`):** Keg-Knight, Hex-Slinger, Back-Alley Bastard, Plague-Barber, Tax-Collector, Barrel-Mancer, Doom-Bard, Feral Janitor.

## 6. C++ Hygiene & Anti-Regression Rules
- **Header/Source Separation:** `.h` files contain `#pragma once`, `#include`s, `constexpr` constants, structs, and declarations only. Implementations live in `.cpp` files (unless explicitly `static inline`).
- **File Sizing & Memory:** Keep `.h`/`.cpp` modules under ~300-350 lines; avoid heap-fragmenting `String` loops in `loop()` or RTOS tasks; never place multi-KB structs (like `HeroSaveSnapshot`) on the 8 KB `loopTask` stack.
- **DO NOT CHANGE Log:**
  - Root `platformio.ini` uses `src_dir = .`, `default_envs = crowpanel_5_advance`, `partitions_sunkpint_16mb.csv`, and `-Iinclude` so LVGL v8.4 resolves root `include/lv_conf.h` cleanly on Windows.
  - CrowPanel Advance 5.0 uses DIP `0 0` (`mic&spk`), `-DARDUINO_USB_CDC_ON_BOOT=0` (CH340 UART0), `freq_write = 12000000`, `800x20` x 2 Internal DMA SRAM LVGL draw buffers, and I2C `GPIO15`/`GPIO16` for backlight/amp `0x30` + RTC `0x51` + GT911 `0x5D`.
  - Audio I2S uses modern ESP-IDF `<driver/i2s_std.h>` with `constexpr auto kI2sPort = I2S_NUM_0;` (legacy `<driver/i2s.h>` and `i2s_port_t` do not exist in this toolchain). Never call `Wire` from the Core 0 audio task; gate `0x30` only via Core 1 `AudioEngine::tick()`, keeping the amp stably enabled while unmuted to prevent power-down pops.
  - Never perform synchronous LittleFS writes inside LVGL touch callbacks; debounce/defer flash writes in `loop()` behind `isSafeForFlashWrite()` to prevent MSPI PSRAM stalls and RGB565 scanline glitches.