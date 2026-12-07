# Project Checkpoint & Roadmap (`STATE.md`)

**Project:** *Dungeons & Dumbasses: The Sunken Pint* (`layeredlogistics/vibecode`)
**Target Hardware:** Elecrow CrowPanel Advance 5.0" (`DIS02050A`, `ESP32-S3-N16R8`, DIP `0 0` `mic&spk`, unified `role=master|player`) + optional `heltec_v4_r8`
**Status:** **Phases 1–6 + Goal 7.1a & 7.1b Complete, Flashed & Verified (Zero-Jitter).** CrowPanel Advance 5.0 runs the full persistent solo/co-op loop with `12 MHz` RGB565 PCLK, `800x20` x 2 Internal DMA SRAM LVGL draw buffers, Tavern-Idle Flash Save Gate (`isSafeForFlashWrite()`), PSRAM-allocated atomic `SaveManager`, `NetBridge` Wi-Fi/SoftAP captive portal + MQTT binary frame bridge, `MasterEngine` War-Room (`role=master`), `CoopEngine` drop-in allies + Mischief cards, `OtaUpdater` (Tier-1 Content + Tier-2 Firmware SHA-256 OTA), `AiDirector` (`gemini-3.5-flash-lite`), `VoiceEngine` (`gemini-3.8-flash-tts` with quiet-gap-to-spike trailing artifact trimmer + FNV-1a LittleFS `/audio/tts/` WAV caching), on-screen Tavern **AI GEN** & **HEAR RUMOR** buttons (`UiShell`), persistent `gemini_api_key`/`muted`/`volume`/`starter_class` saving to `/config.ini`, and the animated arcade `TitleSplash` screen with synchronized Core 0 audio fanfare, wood-knock taunt cycling, and 5-tap trombone Easter egg.

## Deferred TTS Verification Notes (Pending Quota Reset @ 00:00 PT / 03:00 EST)
> `VoiceEngine` compilation, boot init, `VOICE STATUS` (`Cache=[rumor:N taunt:N say:N]`), `AudioEngine::renderWavFile()` PSRAM WAV playback under `StorageManager::getBusMutex()`, on-screen **HEAR RUMOR** triggers, and `HTTP 429` Inspector error handling are verified. Run these live audio checks once the `gemini-3.8-flash-tts` daily free-tier quota (10 req/day) resets:
1. **Verify Quiet-Gap-to-Spike Tail Trimmer (`VoiceEngine.cpp` -> `trimTrailingArtifact()`):** Run `VOICE RUMOR` or tap **HEAR RUMOR** and confirm Serial prints `[VOICE] Trimmed trailing crunch (...)` and that the 160 ms `32752–32767` full-scale clipping burst at the end of Gemini TTS clips is cleanly stripped with a smooth 25 ms fade-out.
2. **Verify Raw-Text TTS Output (`VoiceEngine.cpp` -> `speak()`):** Confirm Gemini TTS speaks only the rumor/taunt line verbatim without reading any stage direction aloud.
3. **Verify LittleFS WAV Cache & Offline Replay (`VoiceEngine.cpp` -> `tryPlayCached()` / `flushPendingCache()`):** After the first `VOICE RUMOR` finishes playing in Tavern mode, confirm Serial prints `[VOICE] Cached /audio/tts/rumor.wav (...)`, then tap **HEAR RUMOR** a second time (and after a reboot / with Wi-Fi off) to verify `[VOICE] Cache HIT` plays immediately with zero API call.

## Exact Next Task
> **Phase 7 — Goal 7.2 (8-Player Fleet Stress Test, Offline Game-Night Verification & Modding Guide):**
> 1. Run a simulated 8-seat Master War-Room + Co-Op / Mischief / AI Director / OTA stress test across `role=master` and `role=player` nodes to verify zero RGB565 jitter, clean MQTT telemetry, and atomic save integrity under load.
> 2. Author a concise player/host Game-Night & Content-Pack Modding Guide (`docs/GAME_NIGHT_GUIDE.md`) covering first-boot SoftAP setup, `role=master` vs `role=player` configuration, Two-Tier OTA hosting, and custom JSON content packs.

## Current Verified Baseline
- [x] **Goal 0.1–0.3:** Dual-env `platformio.ini`, root `include/lv_conf.h`, `shared/Protocol.h`, and `docs/ARCHITECTURE.md` locked.
- [x] **Goal 1.1–1.3:** 16 MB Dual-OTA + LittleFS (`partitions_sunkpint_16mb.csv`), `StorageManager`, `AppConfig`, `DisplayDriver` (`12 MHz` PCLK, `800x20` x 2 Internal DMA SRAM LVGL buffers), `RtcClock` (`0x51`), and Core 0 I2S `AudioEngine` (stably gated `0x30` amp, 6-descriptor silence flush, 10 ms anti-click PCM fade).
- [x] **Goal 2.1–2.3:** Dark-Fantasy `UiTheme` + `UiShell`, PSRAM `GameData` (8 classes, 39 cards, 8 monsters, 4 curses), and animated `CardWidget`.
- [x] **Goal 3.1–3.4:** PSRAM `IsoRenderer` (`792x308`), `ExplorationEngine` (BFS + blind d20), `CombatEngine` (5x4 tactical cards + knockback), and `WalkOfShame` (Strikes 1–4+, Dunce Cap, Cursed Trait Card, Penance bail).
- [x] **Goal 4.1–4.3:** `TavernHub` (Bounties, Forge & Brew, Gossip), `GearVault` (24,576+ procedural items, 8 equip slots, Backpack/Footlocker, Carried/Vaulted Gold), and PSRAM-allocated atomic `SaveManager` (`/saves/hero_save.json`).
- [x] **Goal 5.1–5.4:** `NetBridge` (Wi-Fi/SoftAP portal + MQTT binary frame bridge), `MasterEngine` War-Room (`role=master`), `CoopEngine` (drop-in `kAlly` + Mischief cards), and `OtaUpdater` (self-contained FIPS 180-4 SHA-256, Tier-1 Content + Tier-2 Firmware OTA).
- [x] **Goal 6.1 — Gemini AI Director Verified:** `AiDirector.h/.cpp` (`gemini-3.5-flash-lite`), Core 0 FreeRTOS worker, `Stream`-based `PsramBufferSink`, `/game_data/daily_director.json` Tavern-Idle cache, and `AIKEY`/`AI GEN`/`AI STATUS` CLI.
- [x] **Goal 6.2 & Goal 7.1a — VoiceEngine + LittleFS TTS Cache + On-Screen Triggers:** `VoiceEngine.h/.cpp` (`gemini-3.8-flash-tts`, 24 kHz mono PCM decoded in PSRAM with quiet-gap-to-spike tail trimmer + Tavern-Idle `/audio/tts/{rumor,taunt,say}.{wav,hash}` caching), `AudioEngine::renderWavFile()` PSRAM WAV streaming, on-screen Tavern **AI GEN** & **HEAR RUMOR** buttons (`UiShell`), and persistent `AIKEY`, `muted`, and `volume` (`/config.ini`).
- [x] **Goal 7.1b — Arcade Title Splash Screen Verified:** `TitleSplash.h/.cpp` + `LV_FONT_MONTSERRAT_36` (`lv_conf.h`) featuring Heavy Oak Tavern Sign on chains, 18 carved 3D letter plaques dropping with overshoot physics synchronized to `AudioEngine::playSplashFanfare()`, foaming ale tankard crest (`~ THE SUNKEN PINT ~`), opaque Y-bobbing wall torches, interactive bouncing corner taunt badge (`playWoodKnock()` + 5-tap crimson *"BAR TAB OVERDUE"* `playTromboneFail()` Easter egg), interactive live AI/status pill, and `SPLASH` CLI replay.

## Locked Hardware & Build Truths (`DO NOT CHANGE`)
- **`platformio.ini` Defaults:** Keep `default_envs = crowpanel_5_advance`.
- **Rear DIP Switch (`0 0`):** Permanently set to `0 0` (`mic&spk`). `GPIO4`/`GPIO5`/`GPIO6` are I2S audio; storage lives on internal LittleFS (`partitions_sunkpint_16mb.csv`).
- **Serial Console Routing:** `crowpanel_5_advance` uses `-DARDUINO_USB_CDC_ON_BOOT=0` (CH340 UART0); `heltec_v4_r8` keeps `-DARDUINO_USB_CDC_ON_BOOT=1`.
- **LVGL v8.4 & Internal DMA SRAM Buffers:** `-Iinclude` mandatory; keep `LV_FONT_MONTSERRAT_36 1` enabled and keep LVGL double draw buffers (`800x20` x 2, 64 KB) in `MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA`. Avoid alpha-blended circular animations on full-screen overlays to keep GT911 touch snappy.
- **RGB565 PCLK & Tavern-Idle Save Gate:** Keep `freq_write = 12000000` (12 MHz) in `DisplayDriver.cpp` and gate all deferred LittleFS writes in `main.cpp` behind `isSafeForFlashWrite()` (`!g_splash.isActive()`, Tavern mode, no modals open, audio idle) so MSPI Flash sector erases never starve the RGB GDMA FIFO during gameplay or animations.
- **No Large Structs on `loopTask` Stack:** Allocate `HeroSaveSnapshot` (~7.5 KB) in PSRAM via `ps_calloc` and zero in-place with `std::memset`.
- **ESP-IDF I2S Driver API & Amp Gating:** Use `<driver/i2s_std.h>` (`I2S_NUM_0`); never touch `Wire` from Core 0. Keep the STC8H1K28 (`0x30`) speaker amp stably enabled while unmuted (only gating off on mute/shutdown) and flush all 6 DMA descriptors with silence to eliminate power-down pops.
- **Gemini API & Chunked HTTP:** Use `gemini-3.5-flash-lite` (Director) and `gemini-3.8-flash-tts` (Voice, raw spoken text only in `parts[0].text`), always reading responses via `HTTPClient::writeToStream()` into a `Stream`-derived PSRAM sink.

## Progressive Build Roadmap (Attainable Goals)
- [x] **Phase 1–5:** Hardware, UI, Isometric Combat, Tavern Hub, Atomic Saves, Wi-Fi/MQTT, Master War-Room, Co-Op/Mischief & Two-Tier OTA *(COMPLETE)*
- [x] **Phase 6 — Gemini AI Director & Voiced NPCs:** `AiDirector` + `VoiceEngine` *(COMPLETE — post-reset tail-trimmer & WAV cache audio verification noted above)*
- [x] **Goal 7.1a–7.1b:** On-Screen AI/Voice Triggers, Config Audio Persistence & Arcade `TitleSplash` Screen *(COMPLETE)*
- [ ] **Goal 7.2 — Final Stress Test & Game-Night / Modding Guide:** 8-seat fleet stress verification + `docs/GAME_NIGHT_GUIDE.md`.