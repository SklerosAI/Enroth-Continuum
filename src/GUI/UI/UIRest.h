#pragma once

#include <memory>

#include "GUI/GUIWindow.h"

#include "Core/Time/Time.h"

class GUIWindow_Rest : public GUIWindow {
 public:
    /**
     * @offset 0x41F6C1
     */
    GUIWindow_Rest();
    ~GUIWindow_Rest() override;

    /**
     * @offset 0x41FA01
     */
    virtual void Update() override;

 private:
    void updateMM8();
    std::unique_ptr<GUIFont> _mm8Font;
    Duration hourglassLoopTimer;
    bool _cancelQueued = false;
};

enum class RestType {
    REST_NONE = 0,
    REST_WAIT = 1,
    REST_HEAL = 2
};
using enum RestType;

extern GraphicsImage *rest_ui_sky_frame_current;

extern int foodRequiredToRest;
extern Duration remainingRestTime;
extern RestType currentRestType;
