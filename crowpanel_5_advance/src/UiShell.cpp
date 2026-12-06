#include "UiShell.h"

#include "UiTheme.h"

namespace sunkpint {

namespace {

struct DockSlotPreset {
    const char* title;
    const char* subtitle;
    const char* badge;
    const char* inspectDesc;
    RarityTier  rarity;
};

constexpr DockSlotPreset kTavernSlots[kDockSlotCount] = {
    {"BOUNTY BOARD", "Floor 1 Contracts", "HUB",
     "Pick tonight's delve contract, boss modifier, and tavern wager.", RarityTier::kLegendary},
    {"FORGE & BREW", "Gear & Tonics", "SHOP",
     "Upgrade battered iron, bank unspent gold, or buy questionable stew.", RarityTier::kUncommon},
    {"TAVERN GOSSIP", "Rumors & Recaps", "LOG",
     "Catch up on local rumors, party deaths, and Gemini bartender banter.", RarityTier::kRare},
    {"WALK OF SHAME", "Strikes: 0", "CLEAN",
     "No active Hangover, Dunce Cap, or Soul-Debt penalties. Drink responsibly.", RarityTier::kCommon}
};

constexpr DockSlotPreset kDungeonSlots[kDockSlotCount] = {
    {"KEG SLAM", "6 DMG + Knockback", "2 AP",
     "Hurl a brass-banded cask at an adjacent tile. Pushes foe 1 tile back.", RarityTier::kRare},
    {"HOLD MY ALE", "Gain +4 Block", "1 AP",
     "Plant boots and brace until next turn. Grants +1 AP if struck.", RarityTier::kUncommon},
    {"BEER GOGGLES", "Roll d20 +3", "1 AP",
     "Ignore dim-light penalties and spot hidden pressure plates nearby.", RarityTier::kCommon},
    {"SUDDEN BEES!", "Mischief Card", "2 AP",
     "Release angry cellar hornets on a 2x2 tile area. Causes Panic (1 turn).", RarityTier::kEpic}
};

lv_obj_t* makeStaticBox(lv_obj_t* parent, lv_coord_t x, lv_coord_t y,
                        lv_coord_t w, lv_coord_t h, lv_style_t* style) {
    lv_obj_t* obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_add_style(obj, style, LV_PART_MAIN);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    return obj;
}

lv_obj_t* makeActionBtn(lv_obj_t* parent, lv_coord_t x, lv_coord_t y,
                        lv_coord_t w, lv_coord_t h, lv_style_t* style,
                        const char* labelText, lv_obj_t** outLabel) {
    lv_obj_t* btn = lv_btn_create(parent);
    lv_obj_remove_style_all(btn);
    lv_obj_add_style(btn, style, LV_PART_MAIN);
    lv_obj_add_style(btn, UiTheme::btnPressedStyle(), LV_STATE_PRESSED);
    lv_obj_set_pos(btn, x, y);
    lv_obj_set_size(btn, w, h);
    lv_obj_clear_flag(btn, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* lbl = lv_label_create(btn);
    lv_obj_set_style_text_font(lbl, UiTheme::fontSmall(), LV_PART_MAIN);
    lv_label_set_text(lbl, labelText);
    lv_obj_center(lbl);
    if (outLabel != nullptr) {
        *outLabel = lbl;
    }
    return btn;
}

}  // namespace

UiShell::UiShell()
    : cb_{},
      mode_(ShellMode::kTavern),
      selectedSlot_(-1),
      initialized_(false),
      topBar_(nullptr),
      lblRoleSeat_(nullptr),
      lblVitals_(nullptr),
      lblClock_(nullptr),
      stage_(nullptr),
      lblStageBanner_(nullptr),
      lblStageSub_(nullptr),
      stageViewport_(nullptr),
      lblStagePlaceholder_(nullptr),
      rightPanel_(nullptr),
      lblInspectorTitle_(nullptr),
      lblInspectorBody_(nullptr),
      btnModeToggle_(nullptr),
      lblModeToggle_(nullptr),
      btnMute_(nullptr),
      lblMute_(nullptr),
      btnDiag_(nullptr),
      bottomDock_(nullptr),
      dockBtns_{nullptr, nullptr, nullptr, nullptr},
      dockTitles_{nullptr, nullptr, nullptr, nullptr},
      dockSubs_{nullptr, nullptr, nullptr, nullptr},
      dockCosts_{nullptr, nullptr, nullptr, nullptr},
      diagBackdrop_(nullptr),
      lblDiagBody_(nullptr) {}

bool UiShell::init(const ShellCallbacks& callbacks) {
    cb_ = callbacks;
    UiTheme::init();

    lv_obj_t* scr = lv_scr_act();
    lv_obj_clean(scr);
    lv_obj_remove_style_all(scr);
    lv_obj_add_style(scr, UiTheme::screenStyle(), LV_PART_MAIN);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    buildTopBar(scr);
    buildStage(scr);
    buildRightPanel(scr);
    buildBottomDock(scr);
    buildDiagnosticsModal(scr);

    initialized_ = true;
    applyModeVisuals();
    return true;
}

void UiShell::setMode(ShellMode mode) {
    if (!initialized_) {
        return;
    }
    mode_         = mode;
    selectedSlot_ = -1;
    applyModeVisuals();
}

ShellMode UiShell::mode() const {
    return mode_;
}

void UiShell::updateTopBar(const TopBarState& state) {
    if (!initialized_) {
        return;
    }
    lv_obj_set_style_text_color(
        lblRoleSeat_,
        lv_color_hex(state.isMaster ? UiColors::kGold : UiColors::kTextParchment),
        LV_PART_MAIN
    );
    lv_label_set_text_fmt(
        lblRoleSeat_,
        "%s S%u | %s",
        state.isMaster ? "MASTER" : "PLAYER",
        static_cast<unsigned>(state.seatId),
        state.heroName
    );
    lv_label_set_text_fmt(
        lblVitals_,
        "HP %u/%u  |  AP %u/%u  |  %luG",
        static_cast<unsigned>(state.hp),
        static_cast<unsigned>(state.maxHp),
        static_cast<unsigned>(state.ap),
        static_cast<unsigned>(state.maxAp),
        static_cast<unsigned long>(state.gold)
    );
    if (lblMute_ != nullptr) {
        lv_label_set_text(lblMute_, state.muted ? "MUTED" : "AUDIO");
        lv_obj_set_style_text_color(
            lblMute_,
            lv_color_hex(state.muted ? UiColors::kCrimson : UiColors::kTextParchment),
            LV_PART_MAIN
        );
    }
}

void UiShell::updateClockText(const char* clockText, bool warning) {
    if (!initialized_ || lblClock_ == nullptr || clockText == nullptr) {
        return;
    }
    lv_obj_set_style_text_color(
        lblClock_,
        lv_color_hex(warning ? UiColors::kCrimson : UiColors::kGold),
        LV_PART_MAIN
    );
    lv_label_set_text(lblClock_, clockText);
}

void UiShell::updateDiagnostics(const DiagTelemetry& diag) {
    if (!initialized_ || lblDiagBody_ == nullptr) {
        return;
    }
    lv_label_set_text_fmt(
        lblDiagBody_,
        "NODE: 0x%08lX  |  UPTIME: %lus  |  SEQ: %u (CRC %s)\n"
        "LITTLEFS: %s (%lu / %lu KB)  |  CONFIG: %s\n"
        "MEMORY: SRAM %u KB  |  PSRAM %u KB  |  TAPS: %lu\n"
        "RTC (0x51): %s%s  |  I2S AUDIO: %s (VOL %u%% %s)",
        static_cast<unsigned long>(diag.nodeId),
        static_cast<unsigned long>(diag.uptimeSec),
        static_cast<unsigned>(diag.seqNum),
        diag.crcOk ? "OK" : "ERR",
        diag.fsMounted ? "OK" : "FAIL",
        static_cast<unsigned long>(diag.fsUsedKb),
        static_cast<unsigned long>(diag.fsTotalKb),
        diag.cfgLoaded ? "/config.ini" : "DEFAULTS",
        static_cast<unsigned>(diag.freeHeapKb),
        static_cast<unsigned>(diag.freePsramKb),
        static_cast<unsigned long>(diag.tapCount),
        diag.rtcPresent ? "OK" : "MISSING",
        diag.rtcLowBatt ? " [VL]" : "",
        diag.audioReady ? "OK" : "FAIL",
        static_cast<unsigned>(diag.volumePct),
        diag.muted ? "MUTED" : "ON"
    );
}

void UiShell::setInspectorText(const char* title, const char* body) {
    if (!initialized_) {
        return;
    }
    if (title != nullptr && lblInspectorTitle_ != nullptr) {
        lv_label_set_text(lblInspectorTitle_, title);
    }
    if (body != nullptr && lblInspectorBody_ != nullptr) {
        lv_label_set_text(lblInspectorBody_, body);
    }
}

void UiShell::openDiagnostics(bool open) {
    if (!initialized_ || diagBackdrop_ == nullptr) {
        return;
    }
    if (open) {
        lv_obj_clear_flag(diagBackdrop_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(diagBackdrop_);
    } else {
        lv_obj_add_flag(diagBackdrop_, LV_OBJ_FLAG_HIDDEN);
    }
}

bool UiShell::isDiagnosticsOpen() const {
    return initialized_ && diagBackdrop_ != nullptr &&
           !lv_obj_has_flag(diagBackdrop_, LV_OBJ_FLAG_HIDDEN);
}

lv_obj_t* UiShell::stageContainer() const {
    return stageViewport_;
}

void UiShell::buildTopBar(lv_obj_t* scr) {
    topBar_ = makeStaticBox(scr, 0, 0, UiLayout::kScreenW, UiLayout::kTopBarH, UiTheme::topBarStyle());

    lblRoleSeat_ = lv_label_create(topBar_);
    lv_obj_set_style_text_font(lblRoleSeat_, UiTheme::fontSmall(), LV_PART_MAIN);
    lv_label_set_text(lblRoleSeat_, "PLAYER S1 | Keg-Knight");
    lv_obj_align(lblRoleSeat_, LV_ALIGN_LEFT_MID, 0, 0);

    lblVitals_ = lv_label_create(topBar_);
    lv_obj_set_style_text_font(lblVitals_, UiTheme::fontSmall(), LV_PART_MAIN);
    lv_obj_set_style_text_color(lblVitals_, lv_color_hex(UiColors::kArcane), LV_PART_MAIN);
    lv_label_set_text(lblVitals_, "HP 24/24  |  AP 6/6  |  50G");
    lv_obj_align(lblVitals_, LV_ALIGN_CENTER, 24, 0);

    lblClock_ = lv_label_create(topBar_);
    lv_obj_set_style_text_font(lblClock_, UiTheme::fontSmall(), LV_PART_MAIN);
    lv_obj_set_style_text_color(lblClock_, lv_color_hex(UiColors::kGold), LV_PART_MAIN);
    lv_label_set_text(lblClock_, "--:--:--");
    lv_obj_align(lblClock_, LV_ALIGN_RIGHT_MID, 0, 0);
}

void UiShell::buildStage(lv_obj_t* scr) {
    stage_ = makeStaticBox(
        scr, 0, UiLayout::kTopBarH, UiLayout::kStageW, UiLayout::kStageH, UiTheme::stageStyle()
    );

    lblStageBanner_ = lv_label_create(stage_);
    lv_obj_set_style_text_font(lblStageBanner_, UiTheme::fontLarge(), LV_PART_MAIN);
    lv_obj_set_style_text_color(lblStageBanner_, lv_color_hex(UiColors::kGold), LV_PART_MAIN);
    lv_obj_set_pos(lblStageBanner_, 0, 0);

    lblStageSub_ = lv_label_create(stage_);
    lv_obj_set_style_text_font(lblStageSub_, UiTheme::fontSmall(), LV_PART_MAIN);
    lv_obj_set_style_text_color(lblStageSub_, lv_color_hex(UiColors::kTextMuted), LV_PART_MAIN);
    lv_obj_set_pos(lblStageSub_, 0, 28);

    stageViewport_ = lv_obj_create(stage_);
    lv_obj_remove_style_all(stageViewport_);
    lv_obj_set_pos(stageViewport_, 0, 56);
    lv_obj_set_size(stageViewport_, UiLayout::kStageW - 24, UiLayout::kStageH - 80);
    lv_obj_set_style_bg_color(stageViewport_, lv_color_hex(0x0B090F), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(stageViewport_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(stageViewport_, lv_color_hex(UiColors::kBorderIron), LV_PART_MAIN);
    lv_obj_set_style_border_width(stageViewport_, 2, LV_PART_MAIN);
    lv_obj_set_style_radius(stageViewport_, 8, LV_PART_MAIN);
    lv_obj_clear_flag(stageViewport_, LV_OBJ_FLAG_SCROLLABLE);

    lblStagePlaceholder_ = lv_label_create(stageViewport_);
    lv_obj_set_style_text_font(lblStagePlaceholder_, UiTheme::fontSmall(), LV_PART_MAIN);
    lv_obj_set_style_text_color(lblStagePlaceholder_, lv_color_hex(UiColors::kTextMuted), LV_PART_MAIN);
    lv_obj_set_style_text_align(lblStagePlaceholder_, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_width(lblStagePlaceholder_, UiLayout::kStageW - 64);
    lv_label_set_long_mode(lblStagePlaceholder_, LV_LABEL_LONG_WRAP);
    lv_obj_center(lblStagePlaceholder_);
}

void UiShell::buildRightPanel(lv_obj_t* scr) {
    rightPanel_ = makeStaticBox(
        scr, UiLayout::kStageW, UiLayout::kTopBarH,
        UiLayout::kRightPanelW, UiLayout::kRightPanelH, UiTheme::sidePanelStyle()
    );

    lblInspectorTitle_ = lv_label_create(rightPanel_);
    lv_obj_set_style_text_font(lblInspectorTitle_, UiTheme::fontMedium(), LV_PART_MAIN);
    lv_obj_set_style_text_color(lblInspectorTitle_, lv_color_hex(UiColors::kGold), LV_PART_MAIN);
    lv_obj_set_pos(lblInspectorTitle_, 0, 0);
    lv_obj_set_width(lblInspectorTitle_, 220);

    lblInspectorBody_ = lv_label_create(rightPanel_);
    lv_obj_set_style_text_font(lblInspectorBody_, UiTheme::fontSmall(), LV_PART_MAIN);
    lv_obj_set_style_text_color(lblInspectorBody_, lv_color_hex(UiColors::kTextParchment), LV_PART_MAIN);
    lv_obj_set_pos(lblInspectorBody_, 0, 28);
    lv_obj_set_size(lblInspectorBody_, 220, 128);
    lv_label_set_long_mode(lblInspectorBody_, LV_LABEL_LONG_WRAP);

    btnModeToggle_ = makeActionBtn(
        rightPanel_, 0, 166, 220, 58, UiTheme::btnBrassStyle(), "DELVE FLOOR 1", &lblModeToggle_
    );
    lv_obj_add_event_cb(btnModeToggle_, onModeBtnEvent, LV_EVENT_CLICKED, this);

    btnMute_ = makeActionBtn(
        rightPanel_, 0, 234, 106, 58, UiTheme::btnSlateStyle(), "AUDIO", &lblMute_
    );
    lv_obj_add_event_cb(btnMute_, onMuteBtnEvent, LV_EVENT_CLICKED, this);

    btnDiag_ = makeActionBtn(
        rightPanel_, 114, 234, 106, 58, UiTheme::btnSlateStyle(), "SYS", nullptr
    );
    lv_obj_add_event_cb(btnDiag_, onDiagOpenEvent, LV_EVENT_CLICKED, this);
}

void UiShell::buildBottomDock(lv_obj_t* scr) {
    bottomDock_ = makeStaticBox(
        scr, 0, UiLayout::kTopBarH + UiLayout::kStageH,
        UiLayout::kScreenW, UiLayout::kBottomDockH, UiTheme::bottomDockStyle()
    );

    for (uint8_t i = 0; i < kDockSlotCount; ++i) {
        const lv_coord_t x = UiLayout::kCardGap +
                             static_cast<lv_coord_t>(i) * (UiLayout::kCardW + UiLayout::kCardGap);

        lv_obj_t* card = lv_btn_create(bottomDock_);
        lv_obj_remove_style_all(card);
        lv_obj_add_style(card, UiTheme::cardStyle(), LV_PART_MAIN);
        lv_obj_add_style(card, UiTheme::cardSelectedStyle(), LV_STATE_CHECKED);
        lv_obj_add_style(card, UiTheme::btnPressedStyle(), LV_STATE_PRESSED);
        lv_obj_set_pos(card, x, 8);
        lv_obj_set_size(card, UiLayout::kCardW, UiLayout::kCardH);
        lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_event_cb(card, onDockCardEvent, LV_EVENT_CLICKED, this);

        lv_obj_t* lblTitle = lv_label_create(card);
        lv_obj_set_style_text_font(lblTitle, UiTheme::fontSmall(), LV_PART_MAIN);
        lv_obj_set_style_text_color(lblTitle, lv_color_hex(UiColors::kTextParchment), LV_PART_MAIN);
        lv_obj_set_pos(lblTitle, 0, 2);

        lv_obj_t* lblSub = lv_label_create(card);
        lv_obj_set_style_text_font(lblSub, UiTheme::fontSmall(), LV_PART_MAIN);
        lv_obj_set_style_text_color(lblSub, lv_color_hex(UiColors::kTextMuted), LV_PART_MAIN);
        lv_obj_set_pos(lblSub, 0, 28);
        lv_obj_set_width(lblSub, UiLayout::kCardW - 20);
        lv_label_set_long_mode(lblSub, LV_LABEL_LONG_DOT);

        lv_obj_t* lblCost = lv_label_create(card);
        lv_obj_set_style_text_font(lblCost, UiTheme::fontSmall(), LV_PART_MAIN);
        lv_obj_set_style_text_color(lblCost, lv_color_hex(UiColors::kGold), LV_PART_MAIN);
        lv_obj_align(lblCost, LV_ALIGN_BOTTOM_RIGHT, 0, 0);

        dockBtns_[i]   = card;
        dockTitles_[i] = lblTitle;
        dockSubs_[i]   = lblSub;
        dockCosts_[i]  = lblCost;
    }
}

void UiShell::buildDiagnosticsModal(lv_obj_t* scr) {
    diagBackdrop_ = makeStaticBox(
        scr, 0, 0, UiLayout::kScreenW, UiLayout::kScreenH, UiTheme::modalBackdropStyle()
    );
    lv_obj_add_flag(diagBackdrop_, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t* box = lv_obj_create(diagBackdrop_);
    lv_obj_remove_style_all(box);
    lv_obj_add_style(box, UiTheme::modalBoxStyle(), LV_PART_MAIN);
    lv_obj_set_size(box, 680, 320);
    lv_obj_center(box);
    lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* title = lv_label_create(box);
    lv_obj_set_style_text_font(title, UiTheme::fontLarge(), LV_PART_MAIN);
    lv_obj_set_style_text_color(title, lv_color_hex(UiColors::kGold), LV_PART_MAIN);
    lv_label_set_text(title, "HARDWARE DIAGNOSTICS");
    lv_obj_set_pos(title, 0, 0);

    lblDiagBody_ = lv_label_create(box);
    lv_obj_set_style_text_font(lblDiagBody_, UiTheme::fontSmall(), LV_PART_MAIN);
    lv_obj_set_style_text_color(lblDiagBody_, lv_color_hex(UiColors::kTextParchment), LV_PART_MAIN);
    lv_obj_set_pos(lblDiagBody_, 0, 40);
    lv_obj_set_size(lblDiagBody_, 644, 156);
    lv_label_set_long_mode(lblDiagBody_, LV_LABEL_LONG_WRAP);
    lv_label_set_text(lblDiagBody_, "Collecting telemetry...");

    lv_obj_t* btnAudio = makeActionBtn(box, 0, 224, 200, 60, UiTheme::btnBrassStyle(), "TEST AUDIO", nullptr);
    lv_obj_add_event_cb(btnAudio, onDiagAudioEvent, LV_EVENT_CLICKED, this);

    lv_obj_t* btnReload = makeActionBtn(box, 222, 224, 200, 60, UiTheme::btnSlateStyle(), "RELOAD FS", nullptr);
    lv_obj_add_event_cb(btnReload, onDiagReloadEvent, LV_EVENT_CLICKED, this);

    lv_obj_t* btnClose = makeActionBtn(box, 444, 224, 200, 60, UiTheme::btnCrimsonStyle(), "CLOSE", nullptr);
    lv_obj_add_event_cb(btnClose, onDiagCloseEvent, LV_EVENT_CLICKED, this);
}

void UiShell::applyModeVisuals() {
    const bool inDungeon = (mode_ == ShellMode::kDungeon);
    const DockSlotPreset* presets = inDungeon ? kDungeonSlots : kTavernSlots;

    lv_label_set_text(lblStageBanner_, inDungeon ? "CELLAR DEPTH 1  |  ROOM 1" : "THE RUSTY TANKARD");
    lv_label_set_text(
        lblStageSub_,
        inDungeon ? "2.5D Isometric Stage (5x4 Tactical Grid Ready)" : "Tavern Hub  |  Rest, Bank Gold & Take Bounties"
    );
    lv_label_set_text(
        lblStagePlaceholder_,
        inDungeon
            ? "ISOMETRIC STAGE VIEWPORT (536x236)\nTap a card below to inspect or prime.\nGoal 3.1 IsoRenderer mounts directly here."
            : "WELCOME TO THE SUNKEN PINT\nTap a Tavern card below to inspect services,\nor tap DELVE FLOOR 1 on the right to enter the dungeon."
    );
    lv_label_set_text(lblModeToggle_, inDungeon ? "RETURN TAVERN" : "DELVE FLOOR 1");

    setInspectorText(
        inDungeon ? "TACTICAL HAND" : "TAVERN HUB",
        inDungeon
            ? "Single-touch combat: tap a card below to inspect and arm it."
            : "Prepare your class deck before descending into the cellar."
    );

    for (uint8_t i = 0; i < kDockSlotCount; ++i) {
        lv_obj_clear_state(dockBtns_[i], LV_STATE_CHECKED);
        lv_obj_set_style_border_color(
            dockBtns_[i], UiTheme::rarityColor(presets[i].rarity), LV_PART_MAIN
        );
        lv_label_set_text(dockTitles_[i], presets[i].title);
        lv_label_set_text(dockSubs_[i], presets[i].subtitle);
        lv_label_set_text(dockCosts_[i], presets[i].badge);
    }
}

void UiShell::selectDockSlot(uint8_t idx) {
    if (idx >= kDockSlotCount) {
        return;
    }
    for (uint8_t i = 0; i < kDockSlotCount; ++i) {
        if (i == idx) {
            lv_obj_add_state(dockBtns_[i], LV_STATE_CHECKED);
        } else {
            lv_obj_clear_state(dockBtns_[i], LV_STATE_CHECKED);
        }
    }
    selectedSlot_ = static_cast<int8_t>(idx);
    const DockSlotPreset* presets = (mode_ == ShellMode::kDungeon) ? kDungeonSlots : kTavernSlots;
    setInspectorText(presets[idx].title, presets[idx].inspectDesc);
}

void UiShell::handleDockClick(lv_obj_t* target) {
    for (uint8_t i = 0; i < kDockSlotCount; ++i) {
        if (dockBtns_[i] == target) {
            selectDockSlot(i);
            if (cb_.onDockSlotTapped != nullptr) {
                cb_.onDockSlotTapped(mode_, i);
            }
            return;
        }
    }
}

void UiShell::onModeBtnEvent(lv_event_t* e) {
    auto* self = static_cast<UiShell*>(lv_event_get_user_data(e));
    if (self == nullptr) {
        return;
    }
    const ShellMode next = (self->mode_ == ShellMode::kTavern) ? ShellMode::kDungeon : ShellMode::kTavern;
    self->setMode(next);
    if (self->cb_.onModeChanged != nullptr) {
        self->cb_.onModeChanged(next);
    }
}

void UiShell::onMuteBtnEvent(lv_event_t* e) {
    auto* self = static_cast<UiShell*>(lv_event_get_user_data(e));
    if (self != nullptr && self->cb_.onMuteToggled != nullptr) {
        self->cb_.onMuteToggled();
    }
}

void UiShell::onDiagOpenEvent(lv_event_t* e) {
    auto* self = static_cast<UiShell*>(lv_event_get_user_data(e));
    if (self != nullptr) {
        self->openDiagnostics(true);
    }
}

void UiShell::onDiagCloseEvent(lv_event_t* e) {
    auto* self = static_cast<UiShell*>(lv_event_get_user_data(e));
    if (self != nullptr) {
        self->openDiagnostics(false);
    }
}

void UiShell::onDiagAudioEvent(lv_event_t* e) {
    auto* self = static_cast<UiShell*>(lv_event_get_user_data(e));
    if (self != nullptr && self->cb_.onTestAudio != nullptr) {
        self->cb_.onTestAudio();
    }
}

void UiShell::onDiagReloadEvent(lv_event_t* e) {
    auto* self = static_cast<UiShell*>(lv_event_get_user_data(e));
    if (self != nullptr && self->cb_.onReloadFs != nullptr) {
        self->cb_.onReloadFs();
    }
}

void UiShell::onDockCardEvent(lv_event_t* e) {
    auto* self = static_cast<UiShell*>(lv_event_get_user_data(e));
    if (self != nullptr) {
        self->handleDockClick(lv_event_get_target(e));
    }
}

}  // namespace sunkpint