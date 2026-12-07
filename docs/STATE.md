# Project Checkpoint & Roadmap (`STATE.md`)

**Project:** *Dungeons & Dumbasses: The Sunken Pint* (`layeredlogistics/vibecode`)
**Target Hardware:** Elecrow CrowPanel Advance 5.0" (`DIS02050A`, `ESP32-S3-N16R8`, DIP `0 0` `mic&spk`, unified `role=master|player`) + optional `heltec_v4_r8`
**Status:** **Phases 1–4 + Goals 5.1 & 5.2 Complete & Hardware-Verified.** CrowPanel Advance 5.0 runs the full persistent solo loop with jitter-free `800x20` x 2 Internal DMA SRAM LVGL draw buffers, PSRAM-allocated atomic `SaveManager` (`/saves/hero_save.json`), `NetBridge` Wi-Fi/SoftAP captive portal + MQTT binary frame bridge, and now includes **Goal 5.2 (`MasterEngine` + War-Room UI)**: `role=master` Desk Master Server tracking up to 8 Player seats, Spire Cross-Section + live Chronicle Ticker display, `PLAYER_STATUS` / `WORLD_STATE` MQTT sync ticks, PSRAM-safe atomic `/saves/world_state.json` persistence, and `ROLE`/`WORLD`/`SIMSEAT` Serial CLI commands.

## Exact Next Task
> **Phase 5 — Goal 5.3 (Drop-In Co-Op & Mischief Cards):**
> 1. Extend `shared/Protocol.h` with packed `MischiefCastPayload` and `CoopSyncPayload` structs so Tavern players can fire remote *Mischief Cards* (`Suddenly, Bees!`, `Buttered Floor`, `Mystery Meat`) into an active delve over MQTT.
> 2. Add a Tavern **Mischief** targeting flow (pick an online delving seat + cast a Mischief card) and incoming Mischief receiver in Dungeon mode (applies AoE bees, greased-floor slide/trip, or mystery meat roulette with floating popups, screen-shake, and Chronicle log).
> 3. Render allied drop-in players (`IsoEntityKind::kAlly`) on the 5x4 isometric stage when multiple seats occupy the same Floor/Room, and add `MISCHIEF` Serial CLI for single-board testing.

## Current Verified Baseline
- [x] **Goal 0.1:** Root `platformio.ini` (`src_dir = .`), root `include/lv_conf.h`, and dual-env build structure established.
- [x] **Goal 0.2:** Base `shared/Protocol.h` packed CRC16 framing and `heltec_v4_r8/src/main.cpp` scaffolded.
- [x] **Goal 0.3:** Final game design, 8 starter classes, Walk-of-Shame penalties, Two-Tier Wi-Fi OTA, and Gemini voice pipeline locked in `docs/ARCHITECTURE.md`.
- [x] **Goal 1.1 — 16MB Dual-OTA Flags & Persistent Storage:** Verified on DIP `0 0` with `partitions_sunkpint_16mb.csv` (dual 4.5 MB OTA + ~6.87 MB LittleFS), `StorageManager.h/.cpp`, and `AppConfig.h/.cpp` (`/config.ini`).
- [x] **Goal 1.2 — Display, Touch & RTC Verified:** `DisplayDriver.h/.cpp` (`DIS02050A` RGB565 @ 14 MHz PCLK, `0x30` backlight + amp gate, GT911 `0x5D`, dual `800x20` Internal DMA SRAM LVGL v8.4 draw buffers with PSRAM fallback for zero-jitter RGB GDMA scanout) and `RtcClock.h/.cpp` (PCF8563/BM8563 `0x51`, `VL=0` verified).
- [x] **Goal 1.3 — Non-Blocking I2S Audio Engine Verified:** `AudioEngine.h/.cpp` on dedicated Core 0 FreeRTOS task via `<driver/i2s_std.h>` (`DOUT=4, BCLK=5, LRC=6`), Core 1 `0x30` amp gate (`248`/`249`), LittleFS WAV + PSRAM 24 kHz PCM playback.
- [x] **Goal 2.1 — Dark-Fantasy Tavern/Dungeon LVGL Shell Verified:** `UiTheme.h/.cpp` and `UiShell.h/.cpp` with locked `800x480` layout, GT911 single-touch sizing (`>= 56x56` px), and pop-over **SYS** Diagnostics modal.
- [x] **Goal 2.2 — 8-Class Data Engine & Persistent Class Selection Verified:** `GameData.h/.cpp`, `GameDataDefaults.h/.cpp`, PSRAM `GameDatabase` + ArduinoJson v7 allocator, LittleFS auto-seeding, live **NEXT CLASS** cycling + 2.5 s debounced `/config.ini` persistence.
- [x] **Goal 2.3 — Animated Tactile Cards Verified:** `CardWidget.h/.cpp` (`180x104` cards, rarity glow, kind accents, AP affordability dimming, lift/cast/discard/draw animations, Arm → Card Detail Modal, live AP tracking).
- [x] **Goal 3.1 — PSRAM 2.5D Isometric Stage Verified:** `IsoRenderer.h/.cpp` mounted in full-bleed `800x316` Dungeon viewport (`792x308` RGB565 PSRAM canvas, ~476 KB; `144x58` px diamonds with `14 px` extrusions), radial torch fog-of-war + warm hero halo, props/Ale Stop shrine, hero & monster tokens with HP bars, floating popups + ±4 px screen-shake, floating Dungeon HUD pills + context-sensitive `END TURN`/`ALE STOP` button, and Serial `FOG`/`ROOM` CLI.
- [x] **Goal 3.2 — Exploration, BFS Pathfinding & Blind d20 Encounters Verified:** `ExplorationEngine.h/.cpp` integrated with zero-heap BFS pathfinding (`160 ms/step`), Torch fuel pips (`0–8` scaling radius `1–3`), doorway breach transitions into procedural 5x4 rooms with random Ale Stop spawns, 6-event 3-choice blind d20 encounters (hidden DCs, uniform buttons, Fisher-Yates shuffled order, class `d20Bonus`), and Serial `BREACH`/`ROLL` CLI.
- [x] **Goal 3.3 — 5x4 Card Combat & Juice Verified:** `CombatEngine.h/.cpp` integrated with armed-card crimson/emerald target highlights, direct tap-to-cast + modal auto-target, Defense block (`BLK`), Utility heal/charge, directional knockback (wall/pillar slam `+2`, spike trap `+4`, pit instant-kill), monster death + gold drops, room-clear `+20G` reward, enemy turn AI on **END TURN**, floating popups, screen-shake, and KO return-to-Tavern hook.
- [x] **Goal 3.4 — Walk-of-Shame Knockout System Verified:** `WalkOfShame.h/.cpp` integrated with progressive Strikes 1–4+, Cursed Trait Card injected into Dungeon slot 4, glowing **Dunce Cap** sprite (`IsoEntity::dunceCap`), live Tavern **WALK OF SHAME** dock card & Penance modal (`PAY BAIL`), automatic floor-clear Dunce Cap pardon, and Serial `KO`/`PENANCE` CLI.
- [x] **Goal 4.1 — The Rusty Tankard Screens Verified:** `TavernHub.h/.cpp` integrated with reusable `UiShell` Tavern Modal (`openTavernModal()`), double-tap dock triggers for **BOUNTY BOARD**, **FORGE & BREW**, **TAVERN GOSSIP**, and Serial `GOSSIP` CLI.
- [x] **Goal 4.2 — Gear, Banking & Scaling Penance Verified:** `GearVault.h/.cpp` integrated with PSRAM `/game_data/loot_tables.json` (`32 × 32 × 24` = 24,576+ procedural items, expandable to `48 × 48 × 36` via OTA/Master), 8 equipment slots (`Main`, `Off`, `Armor`, `Head`, `Feet`, `Ring 1`, `Ring 2`, `Neck/Trinket`) with live stat rollups, weightless 24-slot Delve Backpack + 32-slot safe Tavern Footlocker + 4-way sorting, split Carried/Vaulted Gold (`BANK ALL`), scaling Walk-of-Shame repeat-offender confiscation (1–2 highest-rarity backpack items, `-15%` to `-35%` carried gold, `+25%` to `+50%` shop surcharge, `-1` to `-2` AP), Penance Bounty strike relief, and Serial `LOOT`/`BANK`/`BAG`/`SORT` CLI.
- [x] **Goal 4.3 — Atomic Local Saves & Display Stability Verified:** `SaveManager.h/.cpp` + `main.cpp` allocate the ~7.5 KB `HeroSaveSnapshot` in PSRAM (`ps_calloc`) and zero it in-place with `std::memset` during `SaveManager::load()`. `DisplayDriver.cpp` allocates LVGL double draw buffers (`800x20` x 2, 64 KB) in Internal DMA SRAM to eliminate PSRAM bus contention and RGB565 scanline jitter.
- [x] **Goal 5.1 — Wi-Fi Portal & MQTT Bridge Verified:** Added `knolleary/PubSubClient@^2.8` to `platformio.ini`; implemented `NetBridge.h/.cpp` with non-blocking Wi-Fi STA, first-boot SoftAP captive portal (`SunkenPint-Setup-XXXX` at `192.168.4.1`) with MSPI-safe deferred `/config.ini` save, and MQTT binary frame transport wrapping `shared/Protocol.h` (`<prefix>/frames`, CRC16 validation, self-echo drop). Surfaced live `NET:` state, IP, RSSI, and TX/RX counters in **SYS** Diagnostics (`UiShell.h/.cpp`) and added `WIFI`, `MQTT`, and `PORTAL` Serial CLI commands (`main.cpp`).
- [x] **Goal 5.2 — Master War-Room (`role=master`) Verified:** Added `MsgType::PLAYER_STATUS` + packed `PlayerStatusPayload` to `shared/Protocol.h`; implemented `MasterEngine.h/.cpp` tracking 8 player seats, online/stale timeouts, live Chronicle Ticker ring buffer, and PSRAM-safe atomic `/saves/world_state.json` persistence. Added Master War-Room Spire Cross-Section & Chronicle Ticker view to `UiShell.h/.cpp`, wired `WORLD_STATE`/`PLAYER_STATUS` MQTT broadcasts, and added `ROLE`, `WORLD`, and `SIMSEAT` Serial CLI commands (`main.cpp`).

## Locked Hardware & Build Truths (`DO NOT CHANGE`)
- **`platformio.ini` Defaults:** Keep `default_envs = crowpanel_5_advance` so toolbar Upload never overwrites the CrowPanel with `heltec_v4_r8`.
- **Rear DIP Switch (`0 0`):** Permanently set to `0 0` (`mic&spk`). `GPIO4`/`5`/`6` are dedicated to I2S speaker output; storage lives on internal LittleFS (`partitions_sunkpint_16mb.csv`).
- **Serial Console Routing:** `crowpanel_5_advance` MUST use `-DARDUINO_USB_CDC_ON_BOOT=0` (CH340 UART0); `heltec_v4_r8` keeps `-DARDUINO_USB_CDC_ON_BOOT=1`.
- **LVGL v8.4 & Include Path:** `lvgl/lvgl@^8.4.0` is pinned; `-Iinclude` is mandatory in `[env:crowpanel_5_advance]` so LVGL resolves root `include/lv_conf.h`.
- **LVGL Internal DMA SRAM Draw Buffers:** Keep LVGL double draw buffers (`800x20` x 2, 64 KB total) in `MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA` (with PSRAM fallback). Placing LVGL draw buffers in PSRAM causes PSRAM-to-PSRAM bus contention with the 14 MHz RGB565 LCD GDMA scanout and triggers horizontal scanline jitter.
- **No Large Structs on `loopTask` Stack:** Arduino-ESP32 `loopTask` has an 8 KB stack. Never instantiate `HeroSaveSnapshot` (~7.5 KB) or assign `outSnap = HeroSaveSnapshot{}` on the stack; always allocate in PSRAM (`ps_calloc`) and zero in-place with `std::memset`.
- **ESP-IDF I2S Driver API:** Installed Arduino-ESP32 toolchain uses modern `<driver/i2s_std.h>` (`constexpr auto kI2sPort = I2S_NUM_0;`). Never touch `Wire` from Core 0; always gate `0x30` via `AudioEngine::tick()` on Core 1.
- **MSPI Flash/PSRAM RGB Anti-Glitch Rule:** Internal QIO Flash and Octal PSRAM share the ESP32-S3 MSPI bus; LittleFS sector erases stall PSRAM reads and can shift the RGB565 GDMA scanline. **NEVER** write to LittleFS synchronously inside an LVGL touch callback—always debounce/defer flash writes in `loop()` while audio is idle.
- **16MB Dual-OTA + LittleFS Flash:** `partitions_sunkpint_16mb.csv` provides two 4.5 MB OTA slots (`app0`/`app1`) + ~6.87 MB LittleFS; keep `board_upload.flash_size = 16MB`, `board_upload.maximum_size = 16777216`, and `board_build.filesystem = littlefs`.
- **CrowPanel Advance 5.0 (`DIS02050A`) I2C, RGB & I2S:**
  - I2C bus: `SDA=GPIO15`, `SCL=GPIO16` (`0x30` STC8H1K28, `0x51` PCF8563/BM8563 RTC, `0x5D` GT911 with wake pulse `GPIO1`).
  - I2S speaker bus: `DOUT=GPIO4`, `BCLK=GPIO5`, `LRC=GPIO6`, amp gate via `0x30` (`248` ON / `249` OFF).
  - RGB565 bus: `B0..B4 = 21,47,48,45,38`, `G0..G5 = 9,10,11,12,13,14`, `R0..R4 = 7,17,18,3,46`, `DE=42`, `VSYNC=41`, `HSYNC=40`, `PCLK=39`, `freq_write = 14000000`.
  - Never assign touch reset to `GPIO38` (it is RGB Blue bit `B4`).

## Progressive Build Roadmap (Attainable Goals)

### Phase 1: Hardware, OTA Config, PSRAM & Audio *(COMPLETE)*
- [x] **Goal 1.1 — 16MB Dual-OTA Flags & LittleFS Config**
- [x] **Goal 1.2 — Display, Touch & RTC**
- [x] **Goal 1.3 — Non-Blocking I2S Audio Engine**

### Phase 2: Dark-Fantasy UI, 8-Class JSON Loader & Card Widgets *(COMPLETE)*
- [x] **Goal 2.1 — Tavern/Dungeon LVGL Shell**
- [x] **Goal 2.2 — 8-Class Data Engine & Persistent Class Selection**
- [x] **Goal 2.3 — Animated Tactile Cards**

### Phase 3: 2.5D Isometric Dungeon & Tactical Combat (Solo Loop) *(COMPLETE)*
- [x] **Goal 3.1 — PSRAM 2.5D Isometric Stage**
- [x] **Goal 3.2 — Exploration & Blind d20 Encounters**
- [x] **Goal 3.3 — 5x4 Card Combat & Juice**
- [x] **Goal 3.4 — Walk-of-Shame Knockout System**

### Phase 4: Tavern Hub & Persistent Saves *(COMPLETE)*
- [x] **Goal 4.1 — The Rusty Tankard Screens**
- [x] **Goal 4.2 — Gear, Banking & Penance**
- [x] **Goal 4.3 — Atomic Local Saves & Display Stability**

### Phase 5: 8-Player Wi-Fi Relay, Master Mode & Remote OTA
- [x] **Goal 5.1 — Wi-Fi Portal & MQTT Bridge**
- [x] **Goal 5.2 — Master War-Room (`role=master`)**
- [ ] **Goal 5.3 — Drop-In Co-Op & Mischief Cards:** Enable shared-room co-op combat and remote *Mischief Cards* sent from town into active runs.
- [ ] **Goal 5.4 — Two-Tier Remote Wi-Fi OTA:** Implement `OtaUpdater` for Tier-1 LittleFS `manifest.json` asset sync and Tier-2 HTTPS SHA256-verified `firmware.bin` updates.

### Phase 6: Gemini AI Director & Voiced NPCs
- [ ] **Goal 6.1 — Procedural Floors & Bounties:** Add async Master-only Gemini JSON generator for daily floors, bosses, and custom loot cached to LittleFS.
- [ ] **Goal 6.2 — Voiced NPCs & Tavern Recaps:** Integrate `gemini-3.8-flash-tts` (24 kHz audio) on Master and stream clips to player PSRAM + I2S speakers.

### Phase 7: Final Polish & Release Prep
- [ ] **Goal 7.1 — Splash, Audio Mix & Battery UX:** Add intro splash, audio ducking, and low-battery sleep warnings.
- [ ] **Goal 7.2 — 8-Player Stress Test & Modding Guide:** Stress-test 8 concurrent clients, verify OTA rollback, and document LittleFS content packs.




# Project Checkpoint & Roadmap (`STATE.md`)

**Project:** *Dungeons & Dumbasses: The Sunken Pint* (`layeredlogistics/vibecode`)
**Target Hardware:** Elecrow CrowPanel Advance 5.0" (`DIS02050A`, `ESP32-S3-N16R8`, DIP `0 0` `mic&spk`, unified `role=master|player`) + optional `heltec_v4_r8`
**Status:** **Phases 1–4 + Goals 5.1, 5.2 & 5.3 Complete & Hardware-Verified (Zero-Jitter).** CrowPanel Advance 5.0 runs the full persistent solo/co-op loop with `12 MHz` RGB565 PCLK, `800x20` x 2 Internal DMA SRAM LVGL draw buffers, Tavern-Idle Flash Save Gate (`isSafeForFlashWrite()`), PSRAM-allocated atomic `SaveManager`, `NetBridge` Wi-Fi/SoftAP captive portal + MQTT binary frame bridge, `MasterEngine` War-Room (`role=master`), and **Goal 5.3 (`CoopEngine`)**: live drop-in `IsoEntityKind::kAlly` rendering, Tavern **MISCHIEF >** casting modal (`Suddenly, Bees!`, `Buttered Floor`, `Mystery Meat`), incoming Mischief effects with popups/shake, and `SIMALLY`/`MISCHIEF` Serial CLI commands.

## Exact Next Task
> **Phase 5 — Goal 5.4 (Two-Tier Remote Wi-Fi OTA):**
> 1. Implement `OtaUpdater` (`OtaUpdater.h/.cpp`) supporting:
>    - **Tier 1 (Content OTA):** Fetch `<ota_url>/manifest.json` over HTTP/HTTPS, compare per-file SHA256 hashes against local LittleFS `/game_data/*.json` packs, download updated packs into PSRAM, write atomically via `StorageManager::writeTextFileAtomic()`, and hot-reload `GameData` + `GearVault` with zero reboot.
>    - **Tier 2 (Firmware OTA):** Download `firmware.bin` into the inactive 4.5 MB OTA slot (`app0`/`app1` in `partitions_sunkpint_16mb.csv`) via ESP32 `Update`, verify SHA256, and reboot cleanly with automatic rollback protection.
> 2. Wire `OtaUpdater` into `main.cpp` with `OTA CHECK`, `OTA CONTENT`, `OTA FIRMWARE`, and `OTAURL <url>` Serial CLI commands (gated on Wi-Fi connected + audio stopped).

## Current Verified Baseline
- [x] **Goal 0.1–0.3:** Dual-env `platformio.ini`, root `include/lv_conf.h`, `shared/Protocol.h`, and `docs/ARCHITECTURE.md` locked.
- [x] **Goal 1.1–1.3:** 16 MB Dual-OTA + LittleFS (`partitions_sunkpint_16mb.csv`), `StorageManager`, `AppConfig`, `DisplayDriver` (`12 MHz` PCLK, `800x20` x 2 Internal DMA SRAM LVGL buffers), `RtcClock` (`0x51`), and Core 0 I2S `AudioEngine`.
- [x] **Goal 2.1–2.3:** Dark-Fantasy `UiTheme` + `UiShell`, PSRAM `GameData` (8 classes, 39 cards, 8 monsters, 4 curses), and animated `CardWidget`.
- [x] **Goal 3.1–3.4:** PSRAM `IsoRenderer` (`792x308`), `ExplorationEngine` (BFS + blind d20), `CombatEngine` (5x4 tactical cards + knockback), and `WalkOfShame` (Strikes 1–4+, Dunce Cap, Cursed Trait Card, Penance bail).
- [x] **Goal 4.1–4.3:** `TavernHub` (Bounties, Forge & Brew, Gossip), `GearVault` (24,576+ procedural items, 8 equip slots, Backpack/Footlocker, Carried/Vaulted Gold), and PSRAM-allocated atomic `SaveManager` (`/saves/hero_save.json`).
- [x] **Goal 5.1 — Wi-Fi Portal & MQTT Bridge Verified:** `NetBridge.h/.cpp` (`PubSubClient`, SoftAP captive portal `SunkenPint-Setup-XXXX`, `<prefix>/frames` CRC16 bridge, **SYS** Diagnostics `NET:` telemetry, `WIFI`/`MQTT`/`PORTAL` CLI).
- [x] **Goal 5.2 — Master War-Room (`role=master`) Verified:** `MasterEngine.h/.cpp` (8-seat roster, Spire Cross-Section + Chronicle Ticker UI, `/saves/world_state.json`, `ROLE`/`WORLD`/`SIMSEAT` CLI).
- [x] **Goal 5.3 — Drop-In Co-Op & Mischief Cards Verified:** `CoopEngine.h/.cpp` (`IsoEntityKind::kAlly` sync, `MISCHIEF_CAST` protocol, Tavern **MISCHIEF >** modal, incoming Bees/Butter/Meat effects, `SIMALLY`/`MISCHIEF` CLI). Locked `12 MHz` PCLK + Tavern-Idle Flash Save Gate (`isSafeForFlashWrite()`) for 100% jitter-free Dungeon and modal rendering.

## Locked Hardware & Build Truths (`DO NOT CHANGE`)
- **`platformio.ini` Defaults:** Keep `default_envs = crowpanel_5_advance`.
- **Rear DIP Switch (`0 0`):** Permanently set to `0 0` (`mic&spk`). `GPIO4`/`5`/`6` are I2S audio; storage lives on internal LittleFS (`partitions_sunkpint_16mb.csv`).
- **Serial Console Routing:** `crowpanel_5_advance` uses `-DARDUINO_USB_CDC_ON_BOOT=0` (CH340 UART0); `heltec_v4_r8` keeps `-DARDUINO_USB_CDC_ON_BOOT=1`.
- **LVGL v8.4 & Internal DMA SRAM Buffers:** `-Iinclude` mandatory; keep LVGL double draw buffers (`800x20` x 2, 64 KB) in `MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA`.
- **RGB565 PCLK & Tavern-Idle Save Gate:** Keep `freq_write = 12000000` (12 MHz) in `DisplayDriver.cpp` and gate all deferred LittleFS writes in `main.cpp` behind `isSafeForFlashWrite()` (Tavern mode, no modals open, audio idle) so MSPI Flash sector erases never starve the RGB GDMA FIFO during gameplay.
- **No Large Structs on `loopTask` Stack:** Allocate `HeroSaveSnapshot` (~7.5 KB) in PSRAM via `ps_calloc` and zero in-place with `std::memset`.
- **ESP-IDF I2S Driver API:** Use `<driver/i2s_std.h>` (`I2S_NUM_0`); never touch `Wire` from Core 0.

## Progressive Build Roadmap (Attainable Goals)
- [x] **Phase 1–4:** Hardware, UI, Isometric Combat, Tavern Hub & Atomic Saves *(COMPLETE)*
- [x] **Goal 5.1 — Wi-Fi Portal & MQTT Bridge**
- [x] **Goal 5.2 — Master War-Room (`role=master`)**
- [x] **Goal 5.3 — Drop-In Co-Op & Mischief Cards**
- [ ] **Goal 5.4 — Two-Tier Remote Wi-Fi OTA:** Tier-1 LittleFS `manifest.json` asset sync + Tier-2 HTTPS SHA256-verified `firmware.bin` dual-slot updates.
- [ ] **Phase 6 — Gemini AI Director & Voiced NPCs:** Goal 6.1 (Procedural Floors & Bounties) + Goal 6.2 (`gemini-3.8-flash-tts` 24 kHz voiced NPCs).
- [ ] **Phase 7 — Final Polish & Release Prep:** Goal 7.1 (Splash, Audio Ducking, Battery UX) + Goal 7.2 (8-Player Stress Test & Modding Guide).


# Project Checkpoint & Roadmap (`STATE.md`)

**Project:** *Dungeons & Dumbasses: The Sunken Pint* (`layeredlogistics/vibecode`)
**Target Hardware:** Elecrow CrowPanel Advance 5.0" (`DIS02050A`, `ESP32-S3-N16R8`, DIP `0 0` `mic&spk`, unified `role=master|player`) + optional `heltec_v4_r8`
**Status:** **Phases 1–5 + Goal 6.1 Complete & Hardware-Verified (Zero-Jitter).** CrowPanel Advance 5.0 runs the full persistent solo/co-op loop with `12 MHz` RGB565 PCLK, `800x20` x 2 Internal DMA SRAM LVGL draw buffers, Tavern-Idle Flash Save Gate (`isSafeForFlashWrite()`), PSRAM-allocated atomic `SaveManager`, `NetBridge` Wi-Fi/SoftAP captive portal + MQTT binary frame bridge, `MasterEngine` War-Room (`role=master`), `CoopEngine` drop-in allies + Mischief cards, `OtaUpdater` (Tier-1 Content + Tier-2 Firmware SHA-256 OTA), and **Goal 6.1 (`AiDirector`)**: async Core 0 Gemini `gemini-3.5-flash-lite` JSON Director with `Stream`-based `PsramBufferSink` chunk decoding, Tavern-Idle LittleFS `/game_data/daily_director.json` caching, Tavern Gossip & Master Chronicle injection, and `AIKEY`/`AI GEN`/`AI STATUS` Serial CLI.

## Exact Next Task
> **Phase 6 — Goal 6.2 (Voiced NPCs & Tavern Recaps):**
> 1. Implement `VoiceEngine` (`VoiceEngine.h/.cpp`) running an async Core 0 FreeRTOS task that calls Gemini TTS (`responseModalities: ["AUDIO"]`, 24 kHz 16-bit mono PCM) to voice the Barkeep's daily Tavern Rumor, Boss Taunts, and custom lines.
> 2. Base64-decode the returned PCM audio directly into a PSRAM buffer and hand it off to `AudioEngine::playPcm()` on Core 1 so it plays cleanly through the onboard I2S speaker (`DOUT=4, BCLK=5, LRC=6`, `0x30` amp gate) without blocking LVGL.
> 3. Wire `VoiceEngine` into `main.cpp` with `SAY <text>` and `VOICE RUMOR` Serial CLI commands (and optional auto-voice when `AI GEN` finishes).

## Current Verified Baseline
- [x] **Goal 0.1–0.3:** Dual-env `platformio.ini`, root `include/lv_conf.h`, `shared/Protocol.h`, and `docs/ARCHITECTURE.md` locked.
- [x] **Goal 1.1–1.3:** 16 MB Dual-OTA + LittleFS (`partitions_sunkpint_16mb.csv`), `StorageManager`, `AppConfig`, `DisplayDriver` (`12 MHz` PCLK, `800x20` x 2 Internal DMA SRAM LVGL buffers), `RtcClock` (`0x51`), and Core 0 I2S `AudioEngine`.
- [x] **Goal 2.1–2.3:** Dark-Fantasy `UiTheme` + `UiShell`, PSRAM `GameData` (8 classes, 39 cards, 8 monsters, 4 curses), and animated `CardWidget`.
- [x] **Goal 3.1–3.4:** PSRAM `IsoRenderer` (`792x308`), `ExplorationEngine` (BFS + blind d20), `CombatEngine` (5x4 tactical cards + knockback), and `WalkOfShame` (Strikes 1–4+, Dunce Cap, Cursed Trait Card, Penance bail).
- [x] **Goal 4.1–4.3:** `TavernHub` (Bounties, Forge & Brew, Gossip), `GearVault` (24,576+ procedural items, 8 equip slots, Backpack/Footlocker, Carried/Vaulted Gold), and PSRAM-allocated atomic `SaveManager` (`/saves/hero_save.json`).
- [x] **Goal 5.1–5.4:** `NetBridge` (Wi-Fi/SoftAP portal + MQTT binary frame bridge), `MasterEngine` War-Room (`role=master`), `CoopEngine` (drop-in `kAlly` + Mischief cards), and `OtaUpdater` (self-contained FIPS 180-4 SHA-256, Tier-1 Content + Tier-2 Firmware OTA).
- [x] **Goal 6.1 — Gemini AI Director Verified:** `AiDirector.h/.cpp` using `gemini-3.5-flash-lite`, Core 0 FreeRTOS worker, `Stream`-based `PsramBufferSink` (de-chunked HTTP), PSRAM JSON buffers, `/game_data/daily_director.json` Tavern-Idle cache, and `AIKEY`/`AI GEN`/`AI STATUS` Serial CLI.

## Locked Hardware & Build Truths (`DO NOT CHANGE`)
- **`platformio.ini` Defaults:** Keep `default_envs = crowpanel_5_advance`.
- **Rear DIP Switch (`0 0`):** Permanently set to `0 0` (`mic&spk`). `GPIO4`/`5`/`6` are I2S audio; storage lives on internal LittleFS (`partitions_sunkpint_16mb.csv`).
- **Serial Console Routing:** `crowpanel_5_advance` uses `-DARDUINO_USB_CDC_ON_BOOT=0` (CH340 UART0); `heltec_v4_r8` keeps `-DARDUINO_USB_CDC_ON_BOOT=1`.
- **LVGL v8.4 & Internal DMA SRAM Buffers:** `-Iinclude` mandatory; keep LVGL double draw buffers (`800x20` x 2, 64 KB) in `MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA`.
- **RGB565 PCLK & Tavern-Idle Save Gate:** Keep `freq_write = 12000000` (12 MHz) in `DisplayDriver.cpp` and gate all deferred LittleFS writes in `main.cpp` behind `isSafeForFlashWrite()` (Tavern mode, no modals open, audio idle) so MSPI Flash sector erases never starve the RGB GDMA FIFO during gameplay.
- **No Large Structs on `loopTask` Stack:** Allocate `HeroSaveSnapshot` (~7.5 KB) in PSRAM via `ps_calloc` and zero in-place with `std::memset`.
- **ESP-IDF I2S Driver API:** Use `<driver/i2s_std.h>` (`I2S_NUM_0`); never touch `Wire` from Core 0.
- **Gemini API & Chunked HTTP:** Use `gemini-3.5-flash-lite` (not `gemini-2.5-flash`) and `HTTPClient::writeToStream()` with a `Stream`-derived PSRAM sink so chunked transfer encoding is decoded cleanly.

## Progressive Build Roadmap (Attainable Goals)
- [x] **Phase 1–5:** Hardware, UI, Isometric Combat, Tavern Hub, Atomic Saves, Wi-Fi/MQTT, Master War-Room, Co-Op/Mischief & Two-Tier OTA *(COMPLETE)*
- [x] **Goal 6.1 — Procedural Floors & Bounties:** Async Gemini JSON Director cached to LittleFS *(COMPLETE)*
- [ ] **Goal 6.2 — Voiced NPCs & Tavern Recaps:** Gemini TTS (24 kHz PCM) decoded into PSRAM and played via `AudioEngine` I2S speaker.
- [ ] **Phase 7 — Final Polish & Release Prep:** Goal 7.1 (Splash, Audio Ducking, Battery UX) + Goal 7.2 (8-Player Stress Test & Modding Guide).

