# Project Checkpoint & Roadmap (`STATE.md`)

**Project:** *Dungeons & Dumbasses: The Sunken Pint* (`layeredlogistics/vibecode`)
**Target Hardware:** Elecrow CrowPanel Advance 5.0" (`DIS02050A`, `ESP32-S3-N16R8`, DIP `0 0` `mic&spk`, unified `role=master|player`) + optional `heltec_v4_r8`
**Status:** **Phase 9 Underway — Goal 8.5 Hardware-Verified & Phase 9 Visual/Card Livery Part 1–2 Complete (`gemini-3.5-flash-lite` & `gemini-3.8-flash-tts` Live + Serial CLI/Ticker Restored).** CrowPanel Advance 5.0 runs the full zero-jitter persistent hardware/UI/audio/network/AI/campaign baseline plus Goal 8.5 strike-out permadeath, Trophy renovations, Sunken Cemetery & dream-reset loop, and Phase 9 8-class sprites, expanded monster/boss silhouettes, overhead nameplates, biome palettes, vignette, and type-decorated card livery. **Next up: Phase 9 Touch UX & Full-Screen Vault/Tavern/Cemetery Livery.**

## Immediate Next Task (Phase 9 — Swipeable Card Carousels, Full-Screen Vault/Tavern/Cemetery Livery)
> **Build out streamlined touch UX and visual livery across `UiShell` and `main.cpp`:**
> - **Card Carousels & Zero-Modal Touch:** Swipeable/steppable card browsing and fast single/double-tap touch flow.
> - **Full-Screen Vault, Tavern & Cemetery Livery:** Interactive hero silhouette paper-doll, tavern livery, visual war-room spire, and moonlit Sunken Cemetery view.

## Verified Recent Milestones & Phase 9 Updates
- **Phase 9 Visual World & Card Livery (`IsoRenderer.h/.cpp`, `CardWidget.h/.cpp`, `main.cpp`):** Added 8 distinct hero class sprite motifs (`HeroSpriteStyle`), expanded monster/boss silhouettes & overhead nameplate bars, 4-floor biome palettes + edge vignette, and type-decorated card livery with power/range/push/AoE readouts.
- **Goal 8.5 Hardware-Verified (`WalkOfShame.h/.cpp`, `TavernHub.h/.cpp`, `SaveManager.h/.cpp`, `UiShell.h/.cpp`, `main.cpp`):** Verified 4-strike / Greed-KO per-class strike-out (`deadClassMask`) with Sunken Cemetery tombstone epitaphs, Trophy-funded Permanent Tavern Renovations, Campaign Stats tracking, and "It Was All a Dream" (`WAKE UP`) reset.
- **Goal 8.4 Implemented (`shared/Protocol.h`, `AiDirector.h/.cpp`, `VoiceEngine.h/.cpp`, `MasterEngine.h/.cpp`, `CoopEngine.h/.cpp`, `CombatEngine.h/.cpp`, `main.cpp`):** Added `<= 50%` HP Boss Enrage, piggybacked daily AI relic/house-rule/blind d20 encounter + reactive barkeep roast, distinct NPC Studio voices (`Charon`, `Fenrir`, `Puck`, `Kore`) + `/audio/tts/banter` cache, Master-generates-once MQTT broadcast, Party Politics & Betrayal, and Master Game Night mutators + superlatives.
- **Gemini Model Guard & Serial CLI/Ticker Restoration Verified (`AppConfig.cpp`, `AiDirector.h/.cpp`, `main.cpp`):** Guarded `AppConfig::applyKeyValue()` and `AppConfig::load()` so stale `gemini-2.5-flash` entries in `/config.ini` are ignored/migrated to `gemini-3.5-flash-lite` (`v1beta/models/%s:generateContent`), verified live `AI GEN` and `gemini-3.8-flash-tts` voice playback, and restored `PORTAL`, `WIFI`, and `MQTT` serial CLI commands along with the periodic `[CrowPanel 5.0]` heartbeat status line in `main.cpp`.
- **Goal 8.3 Verified (`CombatEngine.h/.cpp`, `main.cpp`):** Wired all 8 mechanical class perks, `0–100%` Liquid Courage charging, and 8 class-specific 0-AP Class Ultimates.
- **Goal 8.2 Verified (`GameData.h`, `GameDataDefaults.cpp`, `GearVault.h/.cpp`, `TavernHub.h/.cpp`, `SaveManager.h/.cpp`, `main.cpp`):** Expanded `cards.json` to 64 cards, 12–16 card Draw/Discard/Short Rest + 1-of-3 Card Drafting, `48×48×36` loot + gear set bonuses, upgradeable Satchel/Trunk, 3-slot Quick-Belt, Salvage/Reforge Bench, Bar Tab, Drink Flights, Bar Bets, Wheel of Bad Decisions, High-Low d20, RTC Happy Hour / 2-AM Last Call, and atomic PSRAM save persistence.
- **Goal 8.1 Verified (`IsoRenderer.h/.cpp`, `CombatEngine.h/.cpp`, `ExplorationEngine.cpp`, `AudioEngine.h/.cpp`, `main.cpp`):** Telegraphed Enemy Intents, status bitmask, Booze Explosions, Explosive Kegs, Cracked Secret Walls, Friendly-Fire Knockback, Hold My Beer adrenaline + low-HP heartbeat, Mimic Chests, The Shady Fence, Stray Tavern Cat, Tappable Scenery, persistent battlefield scars, and PSRAM-synthesized arcade audio stingers.
- **Phases 1–7 Verified:** Full zero-jitter Beta Build (`docs/GAME_NIGHT_GUIDE.md` authored), Solo/Party Delve + Tavern-Only Persistent Mischief, 8-Slot Gear Stat Integration + True Blind d20 Encounters, Final Boss Trophy + 1/Day Re-Dive & Brutal Greed Penalty, Master Scheduled Daily Rollover + Shared Deterministic Dungeons, Take-Home API Guardrails, Independent SFX/Voice volumes, and crunch-free Gemini TTS + LittleFS WAV cache.

## Locked Hardware & Build Truths (`DO NOT CHANGE`)
- **`platformio.ini` Defaults:** Keep `default_envs = crowpanel_5_advance`.
- **Rear DIP Switch (`0 0`):** Permanently set to `0 0` (`mic&spk`). `GPIO4`/`GPIO5`/`GPIO6` are I2S audio; storage lives on internal LittleFS (`partitions_sunkpint_16mb.csv`).
- **Serial Console Routing:** `crowpanel_5_advance` uses `-DARDUINO_USB_CDC_ON_BOOT=0` (CH340 UART0); `heltec_v4_r8` keeps `-DARDUINO_USB_CDC_ON_BOOT=1`.
- **LVGL v8.4 & Internal DMA SRAM Buffers:** `-Iinclude` mandatory; keep `LV_FONT_MONTSERRAT_36 1` enabled and keep LVGL double draw buffers (`800x20` x 2, 64 KB) in `MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA`.
- **RGB565 PCLK & Tavern-Idle Save Gate:** Keep `freq_write = 12000000` (12 MHz) in `DisplayDriver.cpp` and gate all deferred LittleFS writes in `main.cpp` behind `isSafeForFlashWrite()`.
- **No Large Structs on `loopTask` Stack:** Allocate `HeroSaveSnapshot` (~7.5 KB) in PSRAM via `ps_calloc` and zero in-place with `std::memset`.
- **ESP-IDF I2S Driver API & Amp Gating:** Use `<driver/i2s_std.h>` (`I2S_NUM_0`); never touch `Wire` from Core 0. Keep the STC8H1K28 (`0x30`) speaker amp stably enabled while unmuted and flush all 6 DMA descriptors with silence.
- **Gemini API & Chunked HTTP:** Use `gemini-3.5-flash-lite` (Director) and `gemini-3.8-flash-tts` (Voice, raw spoken text only in `parts[0].text`), reading responses via `HTTPClient::writeToStream()` into a `Stream`-derived PSRAM sink.

## Progressive Build Roadmap (Attainable Goals)
- [x] **Phases 1–7:** Full Beta Build + `docs/GAME_NIGHT_GUIDE.md` *(COMPLETE)*
- [x] **Goal 8.1:** Enemy Intent, Status Effects, Booze Combos, Explosive Kegs, Secret Walls, Hold My Beer, Friendly-Fire Knockback, Mimic Chests, Shady Fence, Stray Cat, Tappable Scenery, Battlefield Scars & Audio Stingers *(COMPLETE)*
- [x] **Goal 8.2:** 64+ Card Pool, 12–16 Card Draw/Discard/Short Rest, Card Drafting, Full `48×48×36` Loot + Card/Cursed Relics + Gear Set Bonuses, Upgradeable Satchel/Trunk, Quick-Belt, Salvage/Reforge Bench, Bar Tab, Drink Flights, Bar Bets, Wheel of Bad Decisions, High-Low d20 & RTC Happy Hour / 2-AM Last Call *(COMPLETE)*
- [x] **Goal 8.3:** Mechanical Class Perks (all 8 classes) & 0–100% Liquid Courage Ultimates *(COMPLETE)*
- [x] **Goal 8.4:** 50% HP Boss Enrage, Next-Level Gemini, Helpful Pint / Bribes, Pass-the-Curse Hot Potato, Friend Bounties, Chalk Outlines, Master Game Night Mutators & Superlatives *(COMPLETE)*
- [x] **Goal 8.5:** Strike-Out Permadeath (`deadClassMask`) + Heirloom Vault, Permanent Tavern Renovations (Trophy Unlocks), Custom Tombstone Epitaphs, Sunken Cemetery + Campaign Stats & "It Was All a Dream" Fresh Reset *(VERIFIED ON HARDWARE)*
- [ ] **Goals 9.1–9.3 (Phase 9):** Graphical, Zero-Modal Touch UX (Option B) & UI Livery Overhaul *(IN PROGRESS — SPRITES, BIOMES & CARD LIVERY DONE)*