#pragma once

#include <cstdint>
#include <lvgl.h>

namespace sunkpint {

constexpr uint8_t kDockSlotCount = 4;

enum class ShellMode : uint8_t {
    kTavern  = 0,
    kDungeon = 1
};

struct ShellCallbacks {
    void (*onModeChanged)(ShellMode newMode)                   = nullptr;
    void (*onDockSlotTapped)(ShellMode mode, uint8_t slotIdx)  = nullptr;
    void (*onMuteToggled)()                                    = nullptr;
    void (*onTestAudio)()                                      = nullptr;
    void (*onReloadFs)()                                       = nullptr;
};

struct TopBarState {
    bool     isMaster     = false;
    uint8_t  seatId       = 1;
    char     heroName[24] = "Keg-Knight";
    uint16_t hp           = 24;
    uint16_t maxHp        = 24;
    uint8_t  ap           = 6;
    uint8_t  maxAp        = 6;
    uint32_t gold         = 50;
    bool     muted        = false;
};

struct DiagTelemetry {
    uint32_t nodeId      = 0;
    bool     fsMounted   = false;
    uint32_t fsUsedKb    = 0;
    uint32_t fsTotalKb   = 0;
    bool     cfgLoaded   = false;
    bool     rtcPresent  = false;
    bool     rtcLowBatt  = false;
    bool     audioReady  = false;
    uint8_t  volumePct   = 75;
    bool     muted       = false;
    uint32_t uptimeSec   = 0;
    uint16_t seqNum      = 0;
    bool     crcOk       = false;
    uint16_t freeHeapKb  = 0;
    uint16_t freePsramKb = 0;
    uint32_t tapCount    = 0;
};

class UiShell {
public:
    UiShell();

    bool init(const ShellCallbacks& callbacks);

    void setMode(ShellMode mode);
    ShellMode mode() const;

    void updateTopBar(const TopBarState& state);
    void updateClockText(const char* clockText, bool warning);
    void updateDiagnostics(const DiagTelemetry& diag);
    void setInspectorText(const char* title, const char* body);

    void openDiagnostics(bool open);
    bool isDiagnosticsOpen() const;

    lv_obj_t* stageContainer() const;

private:
    void buildTopBar(lv_obj_t* scr);
    void buildStage(lv_obj_t* scr);
    void buildRightPanel(lv_obj_t* scr);
    void buildBottomDock(lv_obj_t* scr);
    void buildDiagnosticsModal(lv_obj_t* scr);

    void applyModeVisuals();
    void selectDockSlot(uint8_t idx);
    void handleDockClick(lv_obj_t* target);

    static void onModeBtnEvent(lv_event_t* e);
    static void onMuteBtnEvent(lv_event_t* e);
    static void onDiagOpenEvent(lv_event_t* e);
    static void onDiagCloseEvent(lv_event_t* e);
    static void onDiagAudioEvent(lv_event_t* e);
    static void onDiagReloadEvent(lv_event_t* e);
    static void onDockCardEvent(lv_event_t* e);

    ShellCallbacks cb_;
    ShellMode      mode_;
    int8_t         selectedSlot_;
    bool           initialized_;

    lv_obj_t* topBar_;
    lv_obj_t* lblRoleSeat_;
    lv_obj_t* lblVitals_;
    lv_obj_t* lblClock_;

    lv_obj_t* stage_;
    lv_obj_t* lblStageBanner_;
    lv_obj_t* lblStageSub_;
    lv_obj_t* stageViewport_;
    lv_obj_t* lblStagePlaceholder_;

    lv_obj_t* rightPanel_;
    lv_obj_t* lblInspectorTitle_;
    lv_obj_t* lblInspectorBody_;
    lv_obj_t* btnModeToggle_;
    lv_obj_t* lblModeToggle_;
    lv_obj_t* btnMute_;
    lv_obj_t* lblMute_;
    lv_obj_t* btnDiag_;

    lv_obj_t* bottomDock_;
    lv_obj_t* dockBtns_[kDockSlotCount];
    lv_obj_t* dockTitles_[kDockSlotCount];
    lv_obj_t* dockSubs_[kDockSlotCount];
    lv_obj_t* dockCosts_[kDockSlotCount];

    lv_obj_t* diagBackdrop_;
    lv_obj_t* lblDiagBody_;
};

}  // namespace sunkpint