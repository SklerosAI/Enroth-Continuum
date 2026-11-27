#pragma once

#include <string_view>
#include <utility>

#include "Engine/GameTitle.h"
#include "Utility/Exception.h"

struct GameTitleStartupInfo {
    std::string_view name;
    std::string_view romanNumeral;
    std::string_view configName;
    std::string_view logName;
    bool runtimeImplemented;
    int startingYear;
};

inline GameTitleStartupInfo gameTitleStartupInfo(GameTitle title) {
    switch (title) {
    case GameTitle::MM6:
        return {"MM6", "VI", "openenroth.ini", "logs/openenroth.log", true, 1165};
    case GameTitle::MM7:
#ifdef __APPLE__
        return {"MM7", "VII", "enroth-continuum-mm7.ini", "logs/enroth-continuum-mm7.log", true, 1168};
#else
        return {"MM7", "VII", "openenroth.ini", "logs/openenroth.log", true, 1168};
#endif
    case GameTitle::MM8:
        return {"MM8", "VIII", "enroth-continuum-mm8.ini", "logs/enroth-continuum-mm8.log", false, 1172};
    }
    throw Exception("Unknown game title {}", std::to_underlying(title));
}
