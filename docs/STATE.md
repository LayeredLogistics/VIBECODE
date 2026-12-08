# Project Checkpoint & Roadmap (`STATE.md`)

**Project:** *Dungeons & Dumbasses: The Sunken Pint* (`layeredlogistics/vibecode`)
**Target Hardware:** Elecrow CrowPanel Advance 5.0" (`DIS02050A`, `ESP32-S3-N16R8`, DIP `0 0` `mic&spk`, unified `role=master|player`) + optional `heltec_v4_r8`
**Status:** **Phase 8 Underway — Goals 8.1, 8.2 & 8.3 Verified (`gemini-3.5-flash-lite` & `gemini-3.8-flash-tts` Live + Serial CLI/Ticker Restored).** CrowPanel Advance 5.0 runs the full zero-jitter persistent hardware/UI/audio/network/AI/campaign baseline plus Goal 8.1 tactical depth, Goal 8.2 expanded deck/loot/tavern economy, and Goal 8.3 mechanical class perks & `0–100%` Liquid Courage Ultimates across all 8 starter classes. **Next up: Goal 8.4 — Boss Phases, Multiplayer Betrayal, Master "Game Night" & Next-Level Gemini.**

## Immediate Next Task (Goal 8.4 — Boss Phases, Multiplayer Betrayal, Master "Game Night" & Next-Level Gemini)
> **Build out Boss Enrage phases, next-level Gemini Director/Voice features, party politics/betrayal, and Master War-Room "Game Night" mode across `Protocol.h`, `MasterEngine`, `CoopEngine`, `CombatEngine`, `AiDirector`, `VoiceEngine`, and `main.cpp`:**
> - **50% HP Boss Enrage:** Floor bosses shift phases at `<= 50%` HP (spawning `kWetFloor` grease hazards, summoning adds, gaining `+2` ATK, and firing Gemini `bossTaunt` via `VoiceEngine`).
> - **Next-Level Gemini Integration (Zero-Waste Quota):**
>   - Piggyback **1 Daily AI-Forged Signature Relic**, **1 Daily "House Rule" Tavern Sign**, and **1 Custom Daily Blind d20 Encounter** onto `AiDirector`'s single daily JSON call.
>   - Feed a 1-line **Reactive Barkeep Memory** summary of the hero's last KO/run into `AI GEN` for personalized roasts.
>   - Assign **Distinct Studio Voices** per NPC (`Charon` Barkeep, `Fenrir` Boss, `Puck` Shady Fence, `Kore` Debt-Collector) + **Multi-Speaker Tavern Banter** cached to LittleFS (`/audio/tts/`).
>   - Support **Master-Generates-Once** MQTT broadcast of the daily AI pack across all player handhelds so only 1 API call is spent per game night.
> - **Party Politics & Betrayal (MQTT):** Tavern-to-Cellar **Helpful Pint** / bribe offers, **Pass-the-Curse ("Hot Potato")** (`10G` to mail a Cursed Relic over MQTT; holder at daily rollover gets a Strike), **Bounties on Friends**, and **Chalk Outlines** where party allies got KO'd (loot loose coins or *Pour One Out* for `+2 BLK`).
> - **Master War-Room "Game Night" Mode & Superlatives:** Push live session mutators (*Happy Hour*, *Blackout*, *Brawl Night*) and track nightly superlatives (*Most Pit Kills*, *Biggest Bar Tab*, *Most Strikes*, *Biggest Greed KO*).

## Remaining Phase 8 & Phase 9 Roadmap
- **Goal 8.5 — Strike-Out Permadeath, Tavern Renovations, The Sunken Cemetery & "It Was All a Dream" Reset (`SaveManager`, `WalkOfShame`, `UiShell`, `main.cpp`):** Strike 4 (or Greed KO) permadeath (`deadClassMask`) + Heirloom Vault, Trophy-funded Tavern Renovations, Custom Tombstone Epitaphs, Sunken Cemetery + Campaign Stats & hangover **WAKE UP** reset.
- **Goals 9.1–9.3 (Phase 9) — Graphical, Zero-Modal Touch UX (Option B) & UI Livery Overhaul:** 8 Class Sprites, Expanded Monster/Boss Sprites, Overhead Nameplates, Biome Palettes, Torch Vignette, Type-Decorated Card Livery, Swipeable Visual Card Carousels, Full-Screen 3-Tab Vault + Interactive Hero Silhouette Paper-Doll, Tavern Livery, Visual War-Room Spire & Moonlit Sunken Cemetery.

## Verified Recent Milestones
- **Gemini Model Guard & Serial CLI/Ticker Restoration Verified (`AppConfig.cpp`, `AiDirector.h/.cpp`, `main.cpp`):** Guarded `AppConfig::applyKeyValue()` and `AppConfig::load()` so stale `gemini-2.5-flash` entries in `/config.ini` are ignored/migrated to `gemini-3.5-flash-lite` (`v1beta/models/%s:generateContent`), verified live `AI GEN` and `gemini-3.8-flash-tts` voice playback, and restored `PORTAL`, `WIFI`, and `MQTT` serial CLI commands along with the periodic `[CrowPanel 5.0]` heartbeat status line in `main.cpp`.
- **Goal 8.3 Verified (`CombatEngine.h/.cpp`, `main.cpp`):** Wired all 8 mechanical class perks (`HeroClassPerk`: *Keg-Knight* `+3` room-start BLK & `+2` BLK on knockback shove; *Hex-Slinger* `+2` DMG on first ranged attack/turn; *Back-Alley Bastard* `+2` DMG vs `Stunned`/`Marked`; *Plague-Barber* utility cleanses `Poisoned` & kills spread `Poisoned` to adjacent foes; *Tax-Collector* `+2G` on direct card damage & `+1` DMG per `100G` carried up to `+3`; *Barrel-Mancer* `+2` splash DMG on keg/AoE blasts; *Doom-Bard* `+1` AP on first AoE riff/room; *Feral Janitor* wet-floor grip + `+2` DMG / `+2` HP regen on `kWetFloor`/`kDebris`), added `0–100%` **Liquid Courage** charging (`LC:XX%` / `ULT READY!` HUD indicator), and implemented 8 class-specific 0-AP **Class Ultimates** triggered by tapping the Hero at `100%` LC (or `ULT` CLI).
- **Goal 8.2 Verified (`GameData.h`, `GameDataDefaults.cpp`, `GearVault.h/.cpp`, `TavernHub.h/.cpp`, `SaveManager.h/.cpp`, `main.cpp`):** Expanded `cards.json` to 64 cards (`kMaxCards = 72`), implemented 12–16 card Draw/Discard/Short Rest cycling (`D:draw/disc` HUD counter) and 1-of-3 Card Drafting (bosses/chests/`DRAFT` CLI), expanded `loot_tables.json` to `48×48×36` (82,944+ combos) with 2/3-piece Gear Set Bonuses (*Cellar Rat*, *Taxman's*, *Brewmaster's*, *Cursed*), Upgradeable Satchel (12->18->24) & Trunk (16->24->32), 3-slot Quick-Belt (tap Hero to consume), Salvage & Reforge Bench (`+1` to `+3`), Bar Tab (100G credit, +10%/floor interest, Debt-Collector Bouncer spawn), Pre-Delve Drink Flights, Bar Bets, Wheel of Bad Decisions (10G/day), High-Low d20 (15G), RTC Happy Hour (5–7 PM) & 2-AM Last Call (12–4 AM), and full atomic PSRAM save persistence.
- **Goal 8.1 Verified (`IsoRenderer.h/.cpp`, `CombatEngine.h/.cpp`, `ExplorationEngine.cpp`, `AudioEngine.h/.cpp`, `main.cpp`):** Telegraphed Enemy Intents, `IsoEntity` status bitmask, Booze Explosions, Explosive Kegs, Cracked Secret Walls, Friendly-Fire Knockback, Hold My Beer adrenaline + low-HP heartbeat, Mimic Chests, The Shady Fence, Stray Tavern Cat, Tappable Scenery, persistent battlefield scars, and PSRAM-synthesized arcade audio stingers.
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
- [ ] **Goal 8.4:** 50% HP Boss Enrage, Next-Level Gemini, Helpful Pint / Bribes, Pass-the-Curse Hot Potato, Friend Bounties, Chalk Outlines, Master Game Night Mutators & Superlatives *(NEXT: 8.4)*
- [ ] **Goal 8.5:** Strike-Out Permadeath (`deadClassMask`) + Heirloom Vault, Permanent Tavern Renovations (Trophy Unlocks), Custom Tombstone Epitaphs, Sunken Cemetery + Campaign Stats & "It Was All a Dream" Fresh Reset
- [ ] **Goals 9.1–9.3 (Phase 9):** Graphical, Zero-Modal Touch UX (Option B) & UI Livery Overhaul
```[cite: 1, 2, 7, 22, 24, 25]

---

### Ready for **Goal 8.4**?
To start **Goal 8.4**, please upload:
- `shared/Protocol.h`
- `crowpanel_5_advance/include/MasterEngine.h` & `crowpanel_5_advance/src/MasterEngine.cpp`
- `crowpanel_5_advance/include/CoopEngine.h` & `crowpanel_5_advance/src/CoopEngine.cpp`
- `crowpanel_5_advance/include/VoiceEngine.h` & `crowpanel_5_advance/src/VoiceEngine.cpp` *(we already have `AiDirector.h/.cpp` in context)*[cite: 2, 22, 23]



tes test