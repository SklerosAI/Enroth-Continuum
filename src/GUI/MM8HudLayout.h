#pragma once

#include <array>
#include <string_view>

#include "Library/Geometry/Point.h"
#include "Library/Geometry/Rect.h"
#include "Library/Geometry/Size.h"

/**
 * Archive that MM8-Rel.exe reads an interface image from.
 */
enum class MM8HudArchive {
    MM8_HUD_ARCHIVE_ICONS, // icons.lod only.
    MM8_HUD_ARCHIVE_LANGUAGE // EnglishD.lod, falling back to icons.lod. Entries need `lod::convertLanguageEntry`.
};
using enum MM8HudArchive;

/**
 * An MM8 interface image and where MM8-Rel.exe draws its top left corner.
 */
struct MM8HudImage {
    std::string_view name; // As MM8-Rel.exe spells it. Archive lookups ignore case.
    MM8HudArchive archive = MM8_HUD_ARCHIVE_ICONS;
    Pointi position;
};

/**
 * A clickable MM8 interface button.
 */
struct MM8HudButton {
    Pointi position;
    std::string_view normal;
    std::string_view pressed; // Empty when MM8-Rel.exe gives the button no pressed image.
    std::string_view hover;
};

inline constexpr int mm8HudPartySlotCount = 5;

inline constexpr Recti mm8HudViewport = {0, 29, 640, 338}; // The 3D view between the top bar and the base bar.

inline constexpr MM8HudImage mm8HudTopBar = {"topbar", MM8_HUD_ARCHIVE_ICONS, {0, 0}};
inline constexpr MM8HudImage mm8HudHouseTopBar = {"topbar2", MM8_HUD_ARCHIVE_ICONS, {0, 0}}; // Six rows shorter, so the house view starts at y=23.
inline constexpr MM8HudImage mm8HudConversationSideBar = {"ib-8pxbar", MM8_HUD_ARCHIVE_ICONS, {0, 21}}; // Covers the strip left of a house or street conversation.
inline constexpr MM8HudImage mm8HudMessageSideBar = {"ib-8pxbar", MM8_HUD_ARCHIVE_ICONS, {0, 23}}; // MM8-Rel.exe 0x442E76 draws a branchless message's bar two rows lower.
inline constexpr Pointi mm8HouseViewPosition = {8, 23}; // MM8-Rel.exe 0x4BF27E blits the house movie 8 pixels in and 6 above the 3D view.
inline constexpr MM8HudImage mm8HudBaseBar = {"Basebar", MM8_HUD_ARCHIVE_ICONS, {0, 367}}; // 114 rows, the last one falls off the screen.
inline constexpr std::string_view mm8SharedExitIcon = "but24u";

inline constexpr Pointi mm8HudStatusTextPosition = {11, 369};
inline constexpr int mm8HudStatusTextWidth = 450; // MM8-Rel.exe cuts the text to this width and centers it.

inline constexpr MM8HudImage mm8HudFoodGoldBackground = {"scoreBG", MM8_HUD_ARCHIVE_ICONS, {82, 2}};
inline constexpr Pointi mm8HudFoodTextPosition = {135, 5};
inline constexpr Pointi mm8HudGoldTextPosition = {235, 5};
inline constexpr Recti mm8HudGoldHoverRect = {213, 2, 82, 19}; // Port hover surface over the native gold field.

inline constexpr MM8HudArchive mm8HudButtonArchive = MM8_HUD_ARCHIVE_ICONS;
inline constexpr std::array<MM8HudButton, 4> mm8HudTopBarButtons = {{
    {{380, 2}, "butn1u", "butn1d", "butn1d"},
    {{425, 2}, "butn2u", "butn2d", "butn2d"},
    {{470, 2}, "butn3u", "butn3d", "butn3d"},
    {{525, 2}, "butn4u", "butn4d", "butn4d"}
}};

/**
 * Compass letters. They show through `mm8HudCompassClipRect`, and compcovr is drawn over them centered on x = 319.
 */
inline constexpr std::string_view mm8HudCompassStrip = "IB-COMP-A";
inline constexpr Recti mm8HudCompassClipRect = {307, 0, 26, 20};
inline constexpr MM8HudImage mm8HudCompassCover = {"compcovr", MM8_HUD_ARCHIVE_ICONS, {295, 4}};

/**
 * @param yaw                           Party yaw, in 0..2047.
 * @return                              Top left of the compass strip.
 */
inline constexpr Pointi mm8HudCompassPosition(int yaw) {
    // MM8-Rel.exe scales by 15/128 on the FPU and rounds half to even.
    int scaled = yaw * 15;
    int offset = scaled >> 7;
    int remainder = scaled & 127;
    if (remainder > 64 || (remainder == 64 && (offset & 1)))
        offset++;
    return {51 + offset, 10};
}

inline constexpr MM8HudImage mm8HudMinimapFrame = {"mapframe", MM8_HUD_ARCHIVE_ICONS, {482, 367}}; // One column falls off the screen.
inline constexpr Recti mm8HudMinimapRect = {498, 373, 137, 105};
inline constexpr Recti mm8HudMinimapDrawRect(bool centered) {
    Recti rect = mm8HudMinimapRect;
    if (centered)
        rect.x -= 6; // GrayFace MM8 draw bounds at 0x4C6E37 and 0x4CDFAC.
    return rect;
}

inline constexpr std::array<std::string_view, 8> mm8HudMinimapArrows = {{
    "MAPDIR1", "MAPDIR2", "MAPDIR3", "MAPDIR4", "MAPDIR5", "MAPDIR6", "MAPDIR7", "MAPDIR8"
}};
inline constexpr MM8HudButton mm8HudMapPlusButton = {{624, 373}, "map+up", {}, "map+ht"};
// Port-only Fortune switches occupy the map frame's left stone strip, clear of the map and party vitals.
inline constexpr std::array<Recti, 2> mm8HudFortuneSwitchRects = {{{482, 400, 12, 12}, {482, 415, 12, 12}}};

inline constexpr MM8HudButton mm8HudMapMinusButton = {{624, 460}, "map-up", {}, "map-ht"};

/**
 * Party buff panels in the top corners. Each overlay covers the whole panel and is drawn while its buff is active.
 * The buff indices are MM8-Rel.exe's party buff numbers.
 */
struct MM8HudBuffPanel {
    MM8HudImage base;
    int count; // Of overlays.
    std::array<std::string_view, 10> overlays;
    std::array<int, 10> buffs; // Party buff that shows the overlay at the same index.
};

inline constexpr MM8HudBuffPanel mm8HudLeftBuffPanel = {
    {"asiL00", MM8_HUD_ARCHIVE_ICONS, {0, 0}},
    10,
    {{"asiL01", "asiL02", "asiL03", "asiL04", "asiL05", "asiL06", "asiL07", "asiL08", "asiL09", "asiL10"}},
    {{6, 17, 0, 4, 12, 1, 14, 9, 8, 10}}
};

inline constexpr MM8HudBuffPanel mm8HudRightBuffPanel = {
    {"asiR00", MM8_HUD_ARCHIVE_ICONS, {576, 0}},
    7,
    {{"asiR01", "asiR02", "asiR03", "asiR04", "asiR05", "asiR06", "asiR07"}},
    {{15, 19, 3, 13, 2, 16, 5}}
};

/**
 * Left edge of each party slot. Portraits, the selection ring and the click boxes start here, and the alert gem and
 * the buff marker are placed relative to it.
 */
inline constexpr std::array<int, mm8HudPartySlotCount> mm8HudPartySlotX = {{19, 118, 213, 308, 405}};
inline constexpr int mm8HudPortraitY = 389;
inline constexpr Sizei mm8HudPortraitHitSize = {62, 80};

/**
 * @param slot                          Party slot, in 0..4.
 * @return                              Top left of the portrait in that slot.
 */
inline constexpr Pointi mm8HudPortraitPosition(int slot) {
    return {mm8HudPartySlotX[slot], mm8HudPortraitY};
}

inline constexpr std::string_view mm8HudPortraitFrameFormat = "pc{:02}-{:02}"; // Face set, then frame, both from 1.
inline constexpr int mm8HudPortraitFaceSetCount = 28; // MM8-Rel.exe names 30 sets, icons.lod has art for 28.
inline constexpr int mm8HudPortraitFrameCount = 56;
inline constexpr std::string_view mm8HudPortraitDead = "DEAD";
inline constexpr std::string_view mm8HudPortraitEradicated = "ERADCATE";
inline constexpr std::string_view mm8HudPortraitMask = "FACEMASK"; // Panel background with a transparent face oval.
inline constexpr std::string_view mm8HudMistformShimmer = "sptext01";

inline constexpr std::string_view mm8HudSelectionRing = "selring"; // Drawn at the active slot's portrait position.

/**
 * Readiness gems. MM8-Rel.exe also loads statBL but never draws it.
 */
struct MM8HudAlertResources {
    std::string_view green;
    std::string_view yellow;
    std::string_view red;
};

inline constexpr MM8HudAlertResources mm8HudAlertResources = {"statG", "statY", "statR"};

/**
 * @param slot                          Party slot, in 0..4.
 * @return                              Top left of the slot's readiness gem. The gem's last row falls off the screen.
 */
inline constexpr Pointi mm8HudAlertPosition(int slot) {
    return {mm8HudPartySlotX[slot] - 8, 458};
}

/**
 * @param slot                          Party slot, in 0..4.
 * @return                              Top left of the marker shown while a character buff is active.
 */
inline constexpr Pointi mm8HudBuffMarkerPosition(int slot) {
    return {mm8HudPartySlotX[slot] + 48, 464};
}

inline constexpr std::string_view mm8HudBuffMarker = "ib_spelico";

/**
 * Hit point and spell point bars. The health image is green above half health, yellow above a quarter and red
 * otherwise.
 */
struct MM8HudVitalBarResources {
    std::string_view mana;
    std::string_view green;
    std::string_view yellow;
    std::string_view red;
    std::string_view frame;
};

inline constexpr MM8HudVitalBarResources mm8HudVitalBarResources = {"manaB", "manaG", "manaY", "manaR", "manafrm"};
inline constexpr std::array<Pointi, mm8HudPartySlotCount> mm8HudVitalFramePositions = {{{84, 429}, {181, 429}, {277, 429}, {373, 429}, {468, 429}}};
inline constexpr std::array<Pointi, mm8HudPartySlotCount> mm8HudHealthBarPositions = {{{85, 430}, {182, 430}, {278, 430}, {374, 430}, {469, 430}}};
inline constexpr std::array<Pointi, mm8HudPartySlotCount> mm8HudManaBarPositions = {{{89, 430}, {186, 430}, {282, 430}, {378, 430}, {473, 430}}};

/**
 * Covers for the empty slots of a party smaller than five. Slot 0 is never empty, so the first cover is for slot 1.
 */
inline constexpr std::array<MM8HudImage, mm8HudPartySlotCount - 1> mm8HudEmptySlotCovers = {{
    {"IBshield01", MM8_HUD_ARCHIVE_ICONS, {110, 388}},
    {"IBshield02", MM8_HUD_ARCHIVE_ICONS, {208, 388}},
    {"IBshield03", MM8_HUD_ARCHIVE_ICONS, {305, 388}},
    {"IBshield04", MM8_HUD_ARCHIVE_ICONS, {403, 388}}
}};

/**
 * Names that MM8-Rel.exe's HUD loader still requests, left over from MM7. Neither MM8 archive has them, so the loader
 * gets its `pending` placeholder.
 */
inline constexpr std::array<std::string_view, 16> mm8HudAbsentRequests = {{
    "ib-autmask-a", "IB-selec-A", "ib-m1d-a", "ib-m2d-a", "ib-m3d-a", "ib-m4d-a", "ib-bcu-a", "isg-01-a",
    "isg-02-a", "isg-03-a", "FlapL", "FlapR", "butn5u", "butn5d", "butn6u", "butn6d"
}};

/**
 * MM7 HUD images with no MM8 counterpart: the side frame pieces, the status bar, the minimap mask, the NPC hireling
 * arrows and the five book buttons. In their place MM8-Rel.exe keeps one-pixel hot spots with key bindings for
 * messages 200, 201 and 224, MM7's quest, autonote and history books.
 */
inline constexpr std::array<std::string_view, 11> mm8HudMm7ImagesWithoutCounterpart = {{
    "ib-l-A", "ib-r-A.pcx", "IB-Foot-a", "ib-autmask-a", "IB-NPCLD-A", "IB-NPCRD-A",
    "ib-td1-A", "ib-td2-A", "ib-td3-A", "ib-td4-A", "ib-td5-A"
}};

inline constexpr MM8HudImage mm8MainMenuBackground = {"title.pcx", MM8_HUD_ARCHIVE_LANGUAGE, {0, 0}};
inline constexpr MM8HudArchive mm8MainMenuButtonArchive = MM8_HUD_ARCHIVE_LANGUAGE;
inline constexpr std::array<MM8HudButton, 4> mm8MainMenuButtons = {{ // New, load, credits, exit.
    {{515, 202}, "T_new_up", "T_new_dn", "T_new_ht"},
    {{515, 241}, "T_load_up", "T_load_dn", "T_load_ht"},
    {{515, 279}, "T_cred_up", "T_cred_dn", "T_cred_ht"},
    {{515, 317}, "T_quit_up", "T_quit_dn", "T_quit_ht"}
}};
