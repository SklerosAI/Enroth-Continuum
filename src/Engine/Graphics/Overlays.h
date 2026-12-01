#pragma once

#include <cstdint>
#include <array>

#include "Engine/Pid.h"

#include "Core/Time/Duration.h"

// TODO(pskelton): Overlays in MM7/ MM8 are blank so most of this isnt used. MM6 does have overlays - investigate if needed

struct ActiveOverlay {
    ActiveOverlay();
    void Reset();

    int16_t indexToOverlayTable = 0;
    int16_t spriteFrameTime = 0;
    int16_t animLength = 0;
    int16_t screenSpaceX = 0;
    int16_t screenSpaceY = 0;
    Pid pid;
    int16_t projSize = 0;
    int fpDamageMod = 0;
    uint16_t mm8OpaqueWord = 0; // Native record+0, retained by Reset and cleared by allocation.
};

struct ActiveOverlayList {
    void Reset();
    int _4418B6(int uOverlayID, Pid pid, Duration animLength, int fpDamageMod, int16_t projSize);

    std::array<ActiveOverlay, 50> pOverlays;
    uint32_t mm8OpaqueTail = 0;
    uint32_t mm8Redraw = 0;
};

extern ActiveOverlayList *pActiveOverlayList;

namespace mm8 {
/** Native travel visibility uses bit0 of record+0x0E. Handle0 is absent, not memory before the overlay bank. */
void validateOverlayHandle(int handle);
void releaseBuffOverlay(ActiveOverlayList *overlays, uint16_t handle);
void setTravelOverlayHidden(ActiveOverlayList *overlays, uint16_t handle, bool hidden);
}
