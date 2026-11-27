#pragma once

#include <array>
#include <string_view>

#include "Engine/GameTitle.h"

#include "Utility/Exception.h"

/** Native movie archives in lookup priority order. No cross-title filename fallback. */
inline std::array<std::string_view, 2> gameMovieArchivePaths(GameTitle title) {
    switch (title) {
    case GameTitle::MM6: return {"anims/anims1.vid", "anims/anims2.vid"};
    case GameTitle::MM7: return {"anims/might7.vid", "anims/magic7.vid"};
    case GameTitle::MM8: return {"anims/mightdod.vid", "anims/magicdod.vid"};
    }
    throw Exception("Unknown game title for movie archives");
}
