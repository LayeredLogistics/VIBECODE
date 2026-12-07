#pragma once

#include <cstdint>
#include <lvgl.h>

namespace sunkpint {

struct TitleSplashCallbacks {
    void (*onEnterGame)()    = nullptr;
    void (*onSplashCycled)() = nullptr;
    void (*onSignSlam)()     = nullptr;
    void (*onEasterEgg)()    = nullptr;
};

struct TitleSplashContext {
    bool        isMaster     = false;
    uint8_t     seatId       = 1;
    uint8_t     classCount   = 8;
    bool        hasSave      = false;
    const char* aiBossName   = nullptr;
    const char* aiFloorTheme = nullptr;
    const char* aiRumor      = nullptr;
};

class TitleSplash {
public:
    TitleSplash() = default;

    bool show(lv_obj_t* parent,
              const TitleSplashContext& ctx,
              const TitleSplashCallbacks& cb);

    void updateStatus(const char* statusLine);
    void dismiss();
    bool isActive() const;

private:
    static constexpr uint8_t kMaxPlaques = 18;
    static constexpr uint8_t kMaxTaunts  = 24;

    void buildTauntPool(const TitleSplashContext& ctx);
    void buildTorches();
    void buildChainsAndSign();
    void buildLetterPlaques();
    void buildTankardCrest();
    void buildSplashTag();
    void buildFooter(const TitleSplashContext& ctx);

    void startEntranceAnimations();
    void startSplashBounce();
    void shakeSign(lv_coord_t amplitude);
    void cycleTaunt();
    void triggerSignEasterEgg();
    void cycleStatusTeaser();

    static void animSetY(void* var, int32_t v);
    static void animSetX(void* var, int32_t v);
    static void animSetBgOpa(void* var, int32_t v);

    static void onPlaquesLanded(lv_anim_t* a);
    static void onEnterClicked(lv_event_t* e);
    static void onTauntClicked(lv_event_t* e);
    static void onSignClicked(lv_event_t* e);
    static void onStatusClicked(lv_event_t* e);

    TitleSplashCallbacks cb_{};
    bool                 active_          = false;
    uint8_t              plaqueCount_     = 0;
    uint8_t              tauntCount_      = 0;
    uint8_t              tauntIdx_        = 0;
    uint8_t              tauntTapCount_   = 0;
    uint8_t              statusPage_      = 0;
    bool                 easterEggActive_ = false;

    lv_coord_t plaqueTargetY_[kMaxPlaques] = {0};
    char       tauntPool_[kMaxTaunts][68]  = {{0}};
    char       netStatusLine_[96]          = "";
    char       aiThemeLine_[96]            = "";
    char       aiBossLine_[96]             = "";

    lv_obj_t* root_                 = nullptr;
    lv_obj_t* signBox_              = nullptr;
    lv_obj_t* subRule_              = nullptr;
    lv_obj_t* splashTagBox_         = nullptr;
    lv_obj_t* lblSplashTag_         = nullptr;
    lv_obj_t* statusPill_           = nullptr;
    lv_obj_t* lblStatus_            = nullptr;
    lv_obj_t* btnEnter_             = nullptr;
    lv_obj_t* plaques_[kMaxPlaques] = {nullptr};
    lv_obj_t* flameOuter_[2]        = {nullptr, nullptr};
    lv_obj_t* flameInner_[2]        = {nullptr, nullptr};
};

}  // namespace sunkpint