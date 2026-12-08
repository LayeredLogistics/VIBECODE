#pragma once

#include "CardWidget.h"

#include <cstdint>
#include <lvgl.h>

namespace sunkpint {

struct EncounterDef;
struct EncounterOutcome;

constexpr uint8_t kDockSlotCount        = 4;
constexpr uint8_t kTavernLandmarkCount  = 6;

enum class ShellMode : uint8_t {
    kTavern  = 0,
    kDungeon = 1
};

enum class TavernLandmark : uint8_t {
    kBarkeep        = 0,
    kNoticeBoard    = 1,
    kHeroAtTable    = 2,
    kStorageTrunk   = 3,
    kCellarStairs   = 4,
    kCemeteryPlaque = 5
};

struct ShellCallbacks {
    void (*onModeChanged)(ShellMode newMode)                  = nullptr;
    void (*onDockSlotTapped)(ShellMode mode, uint8_t slotIdx) = nullptr;
    void (*onCardPlayed)(uint8_t slotIdx)                     = nullptr;
    void (*onCardDiscarded)(uint8_t slotIdx)                  = nullptr;
    void (*onDungeonAction)()                                 = nullptr;
    void (*onEncounterChoice)(uint8_t choiceIdx)              = nullptr;
    void (*onTavernSlotOpened)(uint8_t slotIdx)               = nullptr;
    void (*onTavernLandmarkTapped)(TavernLandmark landmark)   = nullptr;
    void (*onTavernModalAction)(uint8_t actionIdx)            = nullptr;
    void (*onShameOpened)()                                   = nullptr;
    void (*onPayPenance)()                                    = nullptr;
    void (*onWakeUpReset)()                                   = nullptr;
    void (*onCycleClass)()                                    = nullptr;
    void (*onAiGenRequested)()                                = nullptr;
    void (*onHearRumorRequested)()                            = nullptr;
    void (*onMuteToggled)()                                   = nullptr;
    void (*onAdjustSfxVol)(int8_t deltaPct)                   = nullptr;
    void (*onAdjustVoiceVol)(int8_t deltaPct)                 = nullptr;
    void (*onTestAudio)()                                     = nullptr;
    void (*onReloadFs)()                                      = nullptr;
    void (*onRoomOrFloorCue)(bool isNewFloor)                 = nullptr;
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
    uint32_t nodeId         = 0;
    bool     fsMounted      = false;
    uint32_t fsUsedKb       = 0;
    uint32_t fsTotalKb      = 0;
    bool     cfgLoaded      = false;
    uint8_t  classCount     = 0;
    uint8_t  cardCount      = 0;
    uint8_t  monsterCount   = 0;
    uint8_t  curseCount     = 0;
    bool     rtcPresent     = false;
    bool     rtcLowBatt     = false;
    bool     audioReady     = false;
    uint8_t  volumePct      = 75;
    uint8_t  voiceVolumePct = 85;
    bool     muted          = false;
    uint32_t uptimeSec      = 0;
    uint16_t seqNum         = 0;
    bool     crcOk          = false;
    uint16_t freeHeapKb     = 0;
    uint16_t freePsramKb    = 0;
    uint32_t tapCount       = 0;
    char     netState[12]   = "OFFLINE";
    int8_t   netRssiDbm     = 0;
    char     netIp[20]      = "0.0.0.0";
    uint32_t netTxFrames    = 0;
    uint32_t netRxFrames    = 0;
};

class UiShell {
public:
    UiShell() = default;

    bool init(const ShellCallbacks& callbacks);

    void setMasterMode(bool isMaster);
    bool isMasterMode() const;

    void setMode(ShellMode mode);
    ShellMode mode() const;

    void setActiveClass(const ClassDef* cls, uint8_t classIdx, uint8_t totalClasses);
    void pulseBarkeepSpeech(const char* line = nullptr);
    void setBarkeepSpeaking(bool speaking);
    bool isBarkeepSpeaking() const;
    void setDungeonHand(const CardDef* const cards[kDockSlotCount], uint8_t availableAp);
    void setAvailableAp(uint8_t availableAp);
    void clearDockSelection();
    int8_t selectedDockSlot() const;

    void setDungeonRoomBadge(const char* text);
    void notifyRoomOrFloorChange(uint8_t floorNum, uint8_t roomNum, const char* floorBannerText = nullptr);
    void setDungeonAction(const char* label, bool isAleStop);
    void setBountyStatus(const char* subtitle, const char* badge);
    void setGossipCount(uint8_t count);
    void setWalkOfShameStatus(uint8_t strikes,
                              const char* subtitle,
                              const char* badge,
                              const char* inspectText);

    void updateMasterWarRoom(const char* spireText,
                             const char* chronicleText,
                             uint8_t onlineCount,
                             uint32_t worldTick);

    void animateCardPlay(uint8_t slotIdx, bool autoRedraw = true);
    void animateCardDiscard(uint8_t slotIdx, bool autoRedraw = true);
    void stepDockSelection(int8_t delta);

    void updateTopBar(const TopBarState& state);
    void updateClockText(const char* clockText, bool warning);
    void updateDiagnostics(const DiagTelemetry& diag);
    void setInspectorText(const char* title, const char* body);

    void openDiagnostics(bool open);
    bool isDiagnosticsOpen() const;

    void openCardModal(uint8_t slotIdx);
    void closeCardModal();
    bool isCardModalOpen() const;

    void openEncounterModal(const EncounterDef& enc,
                            const uint8_t choiceOrder[3],
                            int8_t classBonus);
    void showEncounterOutcome(const EncounterOutcome& outcome);
    void closeEncounterModal();
    bool isEncounterModalOpen() const;

    void openTavernModal(const char* title,
                         const char* body,
                         uint32_t borderHex,
                         const char* const btnLabels[3],
                         const bool btnEnabled[3],
                         uint8_t btnCount);
    void closeTavernModal();
    bool isTavernModalOpen() const;

    void openShameModal(const char* headline,
                        const char* body,
                        uint32_t penanceCost,
                        bool canAfford,
                        bool showWakeUp = false);
    void closeShameModal();
    bool isShameModalOpen() const;

    lv_obj_t* stageContainer() const;

private:
    void buildTopBar(lv_obj_t* scr);
    void buildStage(lv_obj_t* scr);
    void buildTavernScene(lv_obj_t* scr);
    void buildDungeonHud();
    void buildRightPanel(lv_obj_t* scr);
    void buildBottomDock(lv_obj_t* scr);
    void buildDiagnosticsModal(lv_obj_t* scr);
    void buildCardModal(lv_obj_t* scr);
    void buildEncounterModal(lv_obj_t* scr);
    void buildTavernModal(lv_obj_t* scr);
    void buildShameModal(lv_obj_t* scr);

    void applyModeVisuals();
    void refreshTavernScene();
    void refreshStageViewport();
    void refreshDockCards();
    void refreshCornerStatsBubble();
    void triggerRoomPulseR3();
    void triggerFloorBannerR2(const char* bannerText);
    void applyCarouselOffset(lv_coord_t offsetX, bool animate);
    void selectDockSlot(uint8_t idx);
    void handleDockTap(uint8_t slotIdx);
    void handleDockPointerEvent(lv_event_t* e);

    static void execPillPulse(void* var, int32_t value);
    static void execBannerOpa(void* var, int32_t value);
    static void execBarkeepBob(void* var, int32_t value);
    static void execShimmerOpa(void* var, int32_t value);
    static void onBannerDone(lv_anim_t* anim);
    static void onTavernLandmarkEvent(lv_event_t* e);
    static void onDockCardTapped(uint8_t slotIdx, void* userData);
    static void onDockPointerEvent(lv_event_t* e);
    static void onDockGestureEvent(lv_event_t* e);
    static void onModeBtnEvent(lv_event_t* e);
    static void onDungeonActionEvent(lv_event_t* e);
    static void onCycleClassEvent(lv_event_t* e);
    static void onAiGenEvent(lv_event_t* e);
    static void onHearRumorEvent(lv_event_t* e);
    static void onMuteBtnEvent(lv_event_t* e);
    static void onDiagOpenEvent(lv_event_t* e);
    static void onDiagCloseEvent(lv_event_t* e);
    static void onDiagSfxMinusEvent(lv_event_t* e);
    static void onDiagSfxPlusEvent(lv_event_t* e);
    static void onDiagVoxMinusEvent(lv_event_t* e);
    static void onDiagVoxPlusEvent(lv_event_t* e);
    static void onDiagAudioEvent(lv_event_t* e);
    static void onDiagReloadEvent(lv_event_t* e);
    static void onCardPlayEvent(lv_event_t* e);
    static void onCardDiscardEvent(lv_event_t* e);
    static void onCardCloseEvent(lv_event_t* e);
    static void onEncChoiceEvent(lv_event_t* e);
    static void onEncCloseEvent(lv_event_t* e);
    static void onTavernActionEvent(lv_event_t* e);
    static void onTavernCloseEvent(lv_event_t* e);
    static void onShamePayEvent(lv_event_t* e);
    static void onShameWakeEvent(lv_event_t* e);
    static void onShameCloseEvent(lv_event_t* e);

    ShellCallbacks cb_{};
    ShellMode      mode_            = ShellMode::kTavern;
    bool           masterMode_      = false;
    bool           barkeepSpeaking_ = false;
    int8_t         selectedSlot_    = -1;
    int8_t         modalSlot_       = -1;
    bool           modalPlayable_   = false;
    bool           shameCanAfford_  = false;
    bool           shameWakeOk_     = false;
    bool           tavernBtnOk_[3]  = {false, false, false};
    bool           initialized_     = false;
    bool           dockDragging_    = false;
    bool           suppressTap_     = false;
    bool           hasFrState_      = false;
    uint8_t        lastFloorNum_    = 1;
    uint8_t        lastRoomNum_     = 1;
    uint8_t        tavernVisitSeq_  = 0;
    uint16_t       hudHp_           = 24;
    uint8_t        hudAp_           = 6;
    uint32_t       hudGold_         = 50;
    lv_coord_t     dragStartX_      = 0;
    lv_coord_t     dragStartOffX_   = 0;
    lv_coord_t     carouselOffX_    = 0;

    const ClassDef* activeClass_    = nullptr;
    uint8_t         activeClassIdx_ = 0;
    uint8_t         totalClasses_   = 0;
    uint8_t         availableAp_    = 6;
    const CardDef*  dungeonHand_[kDockSlotCount] = {nullptr, nullptr, nullptr, nullptr};

    char     bountySub_[28]       = "Pick a Contract";
    char     bountyBadge_[12]     = "OPEN";
    char     gossipSub_[28]       = "Rumors & Recaps";
    uint8_t  shameStrikes_        = 0;
    char     shameSub_[28]        = "Strikes: 0/4";
    char     shameBadge_[12]      = "CLEAN";
    char     shameInspect_[160]   = "No active Hangover, Dunce Cap, or Debt.";

    uint8_t  masterOnline_        = 0;
    uint32_t masterTick_          = 0;
    char     masterSpire_[448]    = "SPIRE CROSS-SECTION\nAwaiting Player seats...";
    char     masterChronicle_[320]= "- Master War-Room online.";

    lv_obj_t* topBar_            = nullptr;
    lv_obj_t* lblRoleSeat_       = nullptr;
    lv_obj_t* lblVitals_         = nullptr;
    lv_obj_t* lblClock_          = nullptr;

    lv_obj_t* tavernScene_       = nullptr;
    lv_obj_t* tavernPatronA_     = nullptr;
    lv_obj_t* tavernPatronB_     = nullptr;
    lv_obj_t* tavernPropA_       = nullptr;
    lv_obj_t* tavernPropB_       = nullptr;
    lv_obj_t* barkeepBody_       = nullptr;
    lv_obj_t* barkeepBubble_     = nullptr;
    lv_obj_t* lblBarkeepBubble_  = nullptr;
    lv_obj_t* heroTableSwatch_   = nullptr;
    lv_obj_t* lblHeroTableName_  = nullptr;
    lv_obj_t* landmarkBtn_[kTavernLandmarkCount]     = {nullptr};
    lv_obj_t* landmarkShimmer_[kTavernLandmarkCount] = {nullptr};

    lv_obj_t* stage_             = nullptr;
    lv_obj_t* lblStageBanner_    = nullptr;
    lv_obj_t* lblStageSub_       = nullptr;
    lv_obj_t* stageViewport_     = nullptr;
    lv_obj_t* lblStageInfo_      = nullptr;
    lv_obj_t* btnNextClass_      = nullptr;
    lv_obj_t* btnAiGen_          = nullptr;
    lv_obj_t* btnHearRumor_      = nullptr;

    lv_obj_t* hudStatsBubble_    = nullptr;
    lv_obj_t* lblHudHp_          = nullptr;
    lv_obj_t* lblHudAp_          = nullptr;
    lv_obj_t* lblHudGold_        = nullptr;
    lv_obj_t* hudRoomPill_       = nullptr;
    lv_obj_t* lblHudRoom_        = nullptr;
    lv_obj_t* hudFloorBanner_    = nullptr;
    lv_obj_t* lblHudFloorBanner_ = nullptr;
    lv_obj_t* hudToastPill_      = nullptr;
    lv_obj_t* lblHudToastTitle_  = nullptr;
    lv_obj_t* lblHudToastBody_   = nullptr;
    lv_obj_t* btnDungeonAction_  = nullptr;
    lv_obj_t* lblDungeonAction_  = nullptr;

    lv_obj_t* rightPanel_        = nullptr;
    lv_obj_t* lblInspectorTitle_ = nullptr;
    lv_obj_t* lblInspectorBody_  = nullptr;
    lv_obj_t* btnModeToggle_     = nullptr;
    lv_obj_t* lblModeToggle_     = nullptr;
    lv_obj_t* btnMute_           = nullptr;
    lv_obj_t* lblMute_           = nullptr;
    lv_obj_t* btnDiag_           = nullptr;

    lv_obj_t*  bottomDock_       = nullptr;
    CardWidget dockCards_[kDockSlotCount];

    lv_obj_t* diagBackdrop_      = nullptr;
    lv_obj_t* lblDiagBody_       = nullptr;

    lv_obj_t* cardBackdrop_      = nullptr;
    lv_obj_t* cardModalBox_      = nullptr;
    lv_obj_t* lblCardTitle_      = nullptr;
    lv_obj_t* lblCardMeta_       = nullptr;
    lv_obj_t* lblCardStats_      = nullptr;
    lv_obj_t* lblCardDesc_       = nullptr;
    lv_obj_t* btnCardPlay_       = nullptr;
    lv_obj_t* lblCardPlay_       = nullptr;

    lv_obj_t* encBackdrop_       = nullptr;
    lv_obj_t* lblEncTitle_       = nullptr;
    lv_obj_t* lblEncBonus_       = nullptr;
    lv_obj_t* lblEncRoll_        = nullptr;
    lv_obj_t* lblEncBody_        = nullptr;
    lv_obj_t* btnEncChoice_[3]   = {nullptr, nullptr, nullptr};
    lv_obj_t* lblEncChoice_[3]   = {nullptr, nullptr, nullptr};
    lv_obj_t* btnEncContinue_    = nullptr;

    lv_obj_t* tavernBackdrop_    = nullptr;
    lv_obj_t* tavernModalBox_    = nullptr;
    lv_obj_t* lblTavernTitle_    = nullptr;
    lv_obj_t* lblTavernBody_     = nullptr;
    lv_obj_t* btnTavernAct_[3]   = {nullptr, nullptr, nullptr};
    lv_obj_t* lblTavernAct_[3]   = {nullptr, nullptr, nullptr};
    lv_obj_t* btnTavernClose_    = nullptr;

    lv_obj_t* shameBackdrop_     = nullptr;
    lv_obj_t* lblShameTitle_     = nullptr;
    lv_obj_t* lblShameBody_      = nullptr;
    lv_obj_t* btnShamePay_       = nullptr;
    lv_obj_t* lblShamePay_       = nullptr;
    lv_obj_t* btnShameWake_      = nullptr;
    lv_obj_t* btnShameClose_     = nullptr;
};

}  // namespace sunkpint