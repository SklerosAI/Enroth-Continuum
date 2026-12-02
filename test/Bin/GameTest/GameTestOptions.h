#pragma once

#include <cfloat>

#include "Application/Startup/GameStarterOptions.h"

#include "Utility/System/Path.h"

struct GameTestOptions : GameStarterOptions {
    Path testPath;
    bool disposableMm7Profile = false; // Exact-filter, owner-only temp profile for a two-process MM7 save gate.
    Path mm8DisposableProfile; // Exact-filter, marked owner-only MM8 session/class fixture profile. Broad tests remain RAM-only.
    Path mm6ChainProfile; // Exact-filter, owner-only temp profile of an MM6 campaign chain chapter, empty when not in one.
    float speed = FLT_MAX; // Test playback speed.
    bool helpPrinted = false;
    bool listRequested = false;

    static GameTestOptions parse(int argc, char **argv);
};
