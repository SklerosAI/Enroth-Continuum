#pragma once

#include <array>
#include <string_view>

#include "Engine/Data/SoundEnums.h"
#include "Engine/GameTitle.h"

#include "GUI/MM8HudLayout.h"

#include "Library/Geometry/Point.h"
#include "Library/Geometry/Size.h"

struct MainMenuButtonResource {
    std::string_view icon; // Drawn while the button is hovered.
    std::string_view pressedIcon;
    Pointi position;
    std::string_view normalIcon = {};
};

/**
 * Art, hit boxes and music of the title screen.
 *
 * MM6 animates the hovered button through `start00a`..`start06a` and back, and its hit boxes are smaller than the
 * 135x45 button art. MM7 draws a still hover image and sizes its hit boxes from it.
 */
struct MainMenuResources {
    std::string_view background;
    std::array<MainMenuButtonResource, 4> buttons; // New, load, credits, exit.
    Sizei buttonSize; // Empty means the hover art's size.
    int hoverFrameCount = 1;
    MusicId music = MUSIC_MAIN_MENU;
    float musicStartSeconds = 0;
    bool exitHasHotkey = true;
    bool localized = false;
};

inline constexpr MainMenuResources mainMenuResources(GameTitle title, bool fixMM8TitleButtons = true) {
    if (title == GameTitle::MM8) {
        if (fixMM8TitleButtons) {
            MainMenuResources result{"title.pcx", {}, {106, 32}, 1, MUSIC_MAIN_MENU, 0, true, true};
            for (size_t i = 0; i < result.buttons.size(); ++i) {
                const MM8HudButton &button = mm8MainMenuButtons[i];
                result.buttons[i] = {button.hover, button.pressed, button.position, button.normal};
            }
            return result;
        }
        return {
            "title.pcx",
            {{{"T_new_ht", "T_new_dn", {515, 205}}, {"T_load_ht", "T_load_dn", {515, 243}},
              {"T_cred_ht", "T_cred_dn", {515, 281}}, {"T_quit_ht", "T_quit_dn", {515, 319}}}},
            {106, 32}, 1, MUSIC_MAIN_MENU, 0, true, true
        };
    }
    if (title == GameTitle::MM6) {
        return {
            "title.pcx",
            {{{"start00a", "mmnew1", {482, 9}}, {"start00b", "mmloa1", {482, 71}},
              {"start00c", "mmcre1", {482, 133}}, {"start00d", "mmesc1", {482, 195}}}},
            {132, 44},
            7,
            MusicId(13),
            18.5f, // MM6.exe 0x45377E plays the CD track from 18500 ms past its start.
            false
        };
    }

    return {
        "title.pcx",
        {{{"title_new", "title_new", {495, 172}}, {"title_load", "title_load", {495, 227}},
          {"title_cred", "title_cred", {495, 282}}, {"title_exit", "title_exit", {495, 337}}}}
    };
}
