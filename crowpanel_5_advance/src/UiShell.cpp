#include "UiShell.h"

#include "GameData.h"
#include "UiTheme.h"

#include <cstdio>

namespace sunkpint {

static_assert(kDockSlotCount == kStarterDeckSize, "Dock slots must match starter hand size");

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

lv_obj_t* makeLabel(lv_obj_t* parent, const lv_font_t* font,
                    uint32_t colorHex, const char* text) {
    lv_obj_t* lbl = lv_label_create(parent);
    lv_obj_set_style_text_font(lbl, font, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl, lv_color_hex(colorHex), LV_PART_MAIN);
    lv_label_set_text(lbl, text);
    return lbl;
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

    lv_obj_t* lbl = makeLabel(btn, UiTheme::fontSmall(), UiColors::kTextParchment, labelText);
    lv_obj_center(lbl);
    if (outLabel != nullptr) {
        *outLabel = lbl;
    }
    return btn;
}

}  // namespace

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

void UiShell::setActiveClass(const ClassDef* cls, uint8_t classIdx, uint8_t totalClasses) {
    activeClass_    = cls;
    activeClassIdx_ = classIdx;
    totalClasses_   = totalClasses;
    if (initialized_) {
        refreshStageViewport();
    }
}

void UiShell::setDungeonHand(const CardDef* const cards[kDockSlotCount]) {
    for (uint8_t i = 0; i < kDockSlotCount; ++i) {
        dungeonHand_[i] = (cards != nullptr) ? cards[i] : nullptr;
    }
    if (initialized_ && mode_ == ShellMode::kDungeon) {
        selectedSlot_ = -1;
        refreshDockCards();
    }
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
    lv_label_set_text_fmt(lblRoleSeat_, "%s S%u | %s",
                          state.isMaster ? "MASTER" : "PLAYER",
                          static_cast<unsigned>(state.seatId), state.heroName);
    lv_label_set_text_fmt(lblVitals_, "HP %u/%u  |  AP %u/%u  |  %luG",
                          static_cast<unsigned>(state.hp), static_cast<unsigned>(state.maxHp),
                          static_cast<unsigned>(state.ap), static_cast<unsigned>(state.maxAp),
                          static_cast<unsigned long>(state.gold));
    if (lblMute_ != nullptr) {
        lv_label_set_text(lblMute_, state.muted ? "MUTED" : "AUDIO");
        lv_obj_set_style_text_color(
            lblMute_, lv_color_hex(state.muted ? UiColors::kCrimson : UiColors::kTextParchment),
            LV_PART_MAIN
        );
    }
}

void UiShell::updateClockText(const char* clockText, bool warning) {
    if (!initialized_ || lblClock_ == nullptr || clockText == nullptr) {
        return;
    }
    lv_obj_set_style_text_color(
        lblClock_, lv_color_hex(warning ? UiColors::kCrimson : UiColors::kGold), LV_PART_MAIN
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
        "LITTLEFS: %s (%lu/%lu KB)  |  CFG: %s\n"
        "GAMEDATA: %u cls / %u cards / %u mobs / %u curses\n"
        "MEM: SRAM %u KB  |  PSRAM %u KB  |  TAPS: %lu\n"
        "RTC (0x51): %s%s  |  I2S: %s (VOL %u%% %s)",
        static_cast<unsigned long>(diag.nodeId),
        static_cast<unsigned long>(diag.uptimeSec),
        static_cast<unsigned>(diag.seqNum), diag.crcOk ? "OK" : "ERR",
        diag.fsMounted ? "OK" : "FAIL",
        static_cast<unsigned long>(diag.fsUsedKb),
        static_cast<unsigned long>(diag.fsTotalKb),
        diag.cfgLoaded ? "/config.ini" : "DEFAULTS",
        static_cast<unsigned>(diag.classCount), static_cast<unsigned>(diag.cardCount),
        static_cast<unsigned>(diag.monsterCount), static_cast<unsigned>(diag.curseCount),
        static_cast<unsigned>(diag.freeHeapKb), static_cast<unsigned>(diag.freePsramKb),
        static_cast<unsigned long>(diag.tapCount),
        diag.rtcPresent ? "OK" : "MISSING", diag.rtcLowBatt ? " [VL]" : "",
        diag.audioReady ? "OK" : "FAIL", static_cast<unsigned>(diag.volumePct),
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
    lblRoleSeat_ = makeLabel(topBar_, UiTheme::fontSmall(), UiColors::kTextParchment, "PLAYER S1");
    lv_obj_align(lblRoleSeat_, LV_ALIGN_LEFT_MID, 0, 0);

    lblVitals_ = makeLabel(topBar_, UiTheme::fontSmall(), UiColors::kArcane, "HP 24/24 | AP 6/6 | 50G");
    lv_obj_align(lblVitals_, LV_ALIGN_CENTER, 28, 0);

    lblClock_ = makeLabel(topBar_, UiTheme::fontSmall(), UiColors::kGold, "--:--:--");
    lv_obj_align(lblClock_, LV_ALIGN_RIGHT_MID, 0, 0);
}

void UiShell::buildStage(lv_obj_t* scr) {
    stage_ = makeStaticBox(
        scr, 0, UiLayout::kTopBarH, UiLayout::kStageW, UiLayout::kStageH, UiTheme::stageStyle()
    );
    lblStageBanner_ = makeLabel(stage_, UiTheme::fontLarge(), UiColors::kGold, "");
    lv_obj_set_pos(lblStageBanner_, 0, 0);

    lblStageSub_ = makeLabel(stage_, UiTheme::fontSmall(), UiColors::kTextMuted, "");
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

    lblStageInfo_ = makeLabel(stageViewport_, UiTheme::fontSmall(), UiColors::kTextParchment, "");
    lv_obj_set_style_text_align(lblStageInfo_, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_width(lblStageInfo_, UiLayout::kStageW - 56);
    lv_label_set_long_mode(lblStageInfo_, LV_LABEL_LONG_WRAP);
    lv_obj_align(lblStageInfo_, LV_ALIGN_TOP_MID, 0, 14);

    btnNextClass_ = makeActionBtn(
        stageViewport_, 0, 0, 220, 58, UiTheme::btnSlateStyle(), "NEXT CLASS >", nullptr
    );
    lv_obj_align(btnNextClass_, LV_ALIGN_BOTTOM_MID, 0, -12);
    lv_obj_add_event_cb(btnNextClass_, onCycleClassEvent, LV_EVENT_CLICKED, this);
}

void UiShell::buildRightPanel(lv_obj_t* scr) {
    rightPanel_ = makeStaticBox(
        scr, UiLayout::kStageW, UiLayout::kTopBarH,
        UiLayout::kRightPanelW, UiLayout::kRightPanelH, UiTheme::sidePanelStyle()
    );
    lblInspectorTitle_ = makeLabel(rightPanel_, UiTheme::fontMedium(), UiColors::kGold, "");
    lv_obj_set_pos(lblInspectorTitle_, 0, 0);
    lv_obj_set_width(lblInspectorTitle_, 220);

    lblInspectorBody_ = makeLabel(rightPanel_, UiTheme::fontSmall(), UiColors::kTextParchment, "");
    lv_obj_set_pos(lblInspectorBody_, 0, 28);
    lv_obj_set_size(lblInspectorBody_, 220, 132);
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

        lv_obj_t* lblTitle = makeLabel(card, UiTheme::fontSmall(), UiColors::kTextParchment, "");
        lv_obj_set_pos(lblTitle, 0, 2);
        lv_obj_set_width(lblTitle, UiLayout::kCardW - 18);
        lv_label_set_long_mode(lblTitle, LV_LABEL_LONG_DOT);

        lv_obj_t* lblSub = makeLabel(card, UiTheme::fontSmall(), UiColors::kTextMuted, "");
        lv_obj_set_pos(lblSub, 0, 28);
        lv_obj_set_width(lblSub, UiLayout::kCardW - 18);
        lv_label_set_long_mode(lblSub, LV_LABEL_LONG_DOT);

        lv_obj_t* lblCost = makeLabel(card, UiTheme::fontSmall(), UiColors::kGold, "");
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
    lv_obj_set_size(box, 680, 340);
    lv_obj_center(box);
    lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* title = makeLabel(box, UiTheme::fontLarge(), UiColors::kGold, "HARDWARE DIAGNOSTICS");
    lv_obj_set_pos(title, 0, 0);

    lblDiagBody_ = makeLabel(box, UiTheme::fontSmall(), UiColors::kTextParchment, "Collecting...");
    lv_obj_set_pos(lblDiagBody_, 0, 38);
    lv_obj_set_size(lblDiagBody_, 644, 180);
    lv_label_set_long_mode(lblDiagBody_, LV_LABEL_LONG_WRAP);

    lv_obj_t* btnAudio = makeActionBtn(box, 0, 242, 200, 60, UiTheme::btnBrassStyle(), "TEST AUDIO", nullptr);
    lv_obj_add_event_cb(btnAudio, onDiagAudioEvent, LV_EVENT_CLICKED, this);

    lv_obj_t* btnReload = makeActionBtn(box, 222, 242, 200, 60, UiTheme::btnSlateStyle(), "RELOAD FS", nullptr);
    lv_obj_add_event_cb(btnReload, onDiagReloadEvent, LV_EVENT_CLICKED, this);

    lv_obj_t* btnClose = makeActionBtn(box, 444, 242, 200, 60, UiTheme::btnCrimsonStyle(), "CLOSE", nullptr);
    lv_obj_add_event_cb(btnClose, onDiagCloseEvent, LV_EVENT_CLICKED, this);
}

void UiShell::applyModeVisuals() {
    const bool inDungeon = (mode_ == ShellMode::kDungeon);
    lv_label_set_text(lblStageBanner_, inDungeon ? "CELLAR DEPTH 1  |  ROOM 1" : "THE RUSTY TANKARD");
    lv_label_set_text(
        lblStageSub_,
        inDungeon ? "2.5D Isometric Stage (5x4 Tactical Grid Ready)"
                  : "Tavern Hub  |  Choose Class, Bank Gold & Take Bounties"
    );
    lv_label_set_text(lblModeToggle_, inDungeon ? "RETURN TAVERN" : "DELVE FLOOR 1");

    setInspectorText(
        inDungeon ? "STARTER HAND" : "TAVERN HUB",
        inDungeon ? "Tap a class card below to inspect AP cost, power, range, and tags."
                  : "Cycle starter classes in the Tavern or tap DELVE FLOOR 1 to inspect your hand."
    );
    refreshStageViewport();
    refreshDockCards();
}

void UiShell::refreshStageViewport() {
    const bool inDungeon = (mode_ == ShellMode::kDungeon);
    if (inDungeon) {
        lv_obj_add_flag(btnNextClass_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_align(lblStageInfo_, LV_ALIGN_CENTER, 0, 0);
        lv_label_set_text_fmt(
            lblStageInfo_,
            "ISOMETRIC VIEWPORT (536x236)\nActive Hero: %s (%s)\nGoal 3.1 IsoRenderer mounts here.",
            (activeClass_ != nullptr) ? activeClass_->name : "Keg-Knight",
            (activeClass_ != nullptr) ? activeClass_->title : "Default"
        );
        return;
    }

    lv_obj_clear_flag(btnNextClass_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_align(lblStageInfo_, LV_ALIGN_TOP_MID, 0, 12);
    if (activeClass_ != nullptr) {
        lv_label_set_text_fmt(
            lblStageInfo_,
            "CLASS %u/%u: %s\n%s\nHP %u  |  AP %u  |  %uG  |  d20 %+d\nPerk: %s",
            static_cast<unsigned>(activeClassIdx_ + 1U),
            static_cast<unsigned>(totalClasses_),
            activeClass_->name,
            activeClass_->title,
            static_cast<unsigned>(activeClass_->baseHp),
            static_cast<unsigned>(activeClass_->baseAp),
            static_cast<unsigned>(activeClass_->startGold),
            static_cast<int>(activeClass_->d20Bonus),
            activeClass_->perk
        );
    } else {
        lv_label_set_text(lblStageInfo_, "No class data loaded from /game_data/classes.json.");
    }
}

void UiShell::refreshDockCards() {
    const bool inDungeon = (mode_ == ShellMode::kDungeon);
    char badgeBuf[16];

    for (uint8_t i = 0; i < kDockSlotCount; ++i) {
        lv_obj_clear_state(dockBtns_[i], LV_STATE_CHECKED);
        if (!inDungeon) {
            const DockSlotPreset& p = kTavernSlots[i];
            lv_obj_set_style_border_color(dockBtns_[i], UiTheme::rarityColor(p.rarity), LV_PART_MAIN);
            lv_label_set_text(dockTitles_[i], p.title);
            lv_label_set_text(dockSubs_[i], p.subtitle);
            lv_label_set_text(dockCosts_[i], p.badge);
        } else if (dungeonHand_[i] != nullptr) {
            const CardDef& c = *dungeonHand_[i];
            std::snprintf(badgeBuf, sizeof(badgeBuf), "%u AP", static_cast<unsigned>(c.apCost));
            lv_obj_set_style_border_color(dockBtns_[i], UiTheme::rarityColor(c.rarity), LV_PART_MAIN);
            lv_label_set_text(dockTitles_[i], c.name);
            lv_label_set_text(dockSubs_[i], c.shortEffect);
            lv_label_set_text(dockCosts_[i], badgeBuf);
        } else {
            lv_obj_set_style_border_color(dockBtns_[i], UiTheme::rarityColor(RarityTier::kCommon), LV_PART_MAIN);
            lv_label_set_text(dockTitles_[i], "EMPTY SLOT");
            lv_label_set_text(dockSubs_[i], "No card bound");
            lv_label_set_text(dockCosts_[i], "--");
        }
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

    if (mode_ == ShellMode::kTavern) {
        setInspectorText(kTavernSlots[idx].title, kTavernSlots[idx].inspectDesc);
        return;
    }

    const CardDef* card = dungeonHand_[idx];
    if (card == nullptr) {
        setInspectorText("EMPTY SLOT", "No card assigned to this slot.");
        return;
    }

    char body[160];
    std::snprintf(
        body, sizeof(body), "%u AP | Pow %u | Rng %u%s%s\n%s",
        static_cast<unsigned>(card->apCost),
        static_cast<unsigned>(card->power),
        static_cast<unsigned>(card->range),
        card->knockback ? " | Push" : "",
        card->aoe ? " | AoE" : "",
        card->description
    );
    setInspectorText(card->name, body);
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
    if (self == nullptr) return;
    const ShellMode next = (self->mode_ == ShellMode::kTavern) ? ShellMode::kDungeon : ShellMode::kTavern;
    self->setMode(next);
    if (self->cb_.onModeChanged != nullptr) self->cb_.onModeChanged(next);
}

void UiShell::onCycleClassEvent(lv_event_t* e) {
    auto* self = static_cast<UiShell*>(lv_event_get_user_data(e));
    if (self != nullptr && self->cb_.onCycleClass != nullptr) self->cb_.onCycleClass();
}

void UiShell::onMuteBtnEvent(lv_event_t* e) {
    auto* self = static_cast<UiShell*>(lv_event_get_user_data(e));
    if (self != nullptr && self->cb_.onMuteToggled != nullptr) self->cb_.onMuteToggled();
}

void UiShell::onDiagOpenEvent(lv_event_t* e) {
    auto* self = static_cast<UiShell*>(lv_event_get_user_data(e));
    if (self != nullptr) self->openDiagnostics(true);
}

void UiShell::onDiagCloseEvent(lv_event_t* e) {
    auto* self = static_cast<UiShell*>(lv_event_get_user_data(e));
    if (self != nullptr) self->openDiagnostics(false);
}

void UiShell::onDiagAudioEvent(lv_event_t* e) {
    auto* self = static_cast<UiShell*>(lv_event_get_user_data(e));
    if (self != nullptr && self->cb_.onTestAudio != nullptr) self->cb_.onTestAudio();
}

void UiShell::onDiagReloadEvent(lv_event_t* e) {
    auto* self = static_cast<UiShell*>(lv_event_get_user_data(e));
    if (self != nullptr && self->cb_.onReloadFs != nullptr) self->cb_.onReloadFs();
}

void UiShell::onDockCardEvent(lv_event_t* e) {
    auto* self = static_cast<UiShell*>(lv_event_get_user_data(e));
    if (self != nullptr) self->handleDockClick(lv_event_get_target(e));
}

}  // namespace sunkpint