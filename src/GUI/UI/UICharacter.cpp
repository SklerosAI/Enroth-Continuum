#include "UICharacter.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <memory>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "Engine/Mods/ArcomageArtifacts.h"
#include "Engine/MM8/MM8ItemTint.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/MM8/MM8CharacterClass.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Mods/MinotaurCleric.h"
#include "Engine/Mods/MinotaurEquipment.h"
#include "Engine/Mods/MinotaurItemArt.h"

#include "Engine/AssetsManager.h"
#include "Engine/Graphics/MM8AppearanceGraphics.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Localization.h"
#include "Engine/MM6/MM6PaperdollEquip.h"
#include "Engine/MM6/MM6Arena.h"
#include "Engine/Party.h"
#include "Engine/Data/AwardEnumFunctions.h"
#include "Engine/Spells/CastSpellInfo.h"
#include "Engine/Timer.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/AwardTable.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Data/AwardEnums.h"

#include "GUI/GUIWindow.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/UI/ItemGrid.h"
#include "GUI/UI/MM6CharacterScreen.h"
#include "GUI/UI/MM6PaperdollArt.h"
#include "GUI/UI/MM8Paperdoll.h"
#include "GUI/UI/MM8SkillScreen.h"
#include "GUI/UI/MM8Spellbook.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/Houses/MM8AdventurersInn.h"
#include "GUI/UI/UIPopup.h"
#include "GUI/UI/MM8CharacterLayout.h"
#include "GUI/UI/UIInventory.h"
#include "GUI/UI/UIStatusBar.h"
#include "GUI/UI/UIGame.h"

#include "Io/Mouse.h"
#include "Io/KeyboardInputHandler.h"

#include "Media/Audio/AudioPlayer.h"

#include "Utility/IndexedArray.h"
#include "Utility/Exception.h"
#include "Utility/MapAccess.h"
#include "Utility/String/Transformations.h"

void CharacterUI_LoadPaperdollTextures();

static void CharacterUI_DrawItem(int x, int y, Item *item, int id, GraphicsImage *item_texture = nullptr, bool doZDraw = false);

/**
 * Prepare textures of character doll with wetsuit on.
 *
 * @param characterIndex                0-based index of the character.
 * @offset 0x43EF2B
 */
static void WetsuitOn(int characterIndex);

/**
 * Prepare textures of character doll with wetsuit off.
 *
 * @param characterIndex                0-based index of the character.
 * @offset 0x43F0BD
 */
static void WetsuitOff(int characterIndex);

HitMap<int> equipmentHitMap;

int bRingsShownInCharScreen;  // 5118E0

Color ui_mainmenu_copyright_color;

Color ui_character_tooltip_header_default_color;
Color ui_character_default_text_color;
Color ui_character_skill_highlight_color;
Color ui_character_header_text_color;
Color ui_character_bonus_text_color;
Color ui_character_bonus_text_color_neg;
Color ui_character_skill_upgradeable_color;
Color ui_character_skill_default_color;
Color ui_character_stat_default_color;
Color ui_character_stat_buffed_color;
Color ui_character_stat_debuffed_color;
Color ui_character_skillinfo_can_learn;
Color ui_character_skillinfo_can_learn_gm;
Color ui_character_skillinfo_cant_learn;
Color ui_character_condition_normal_color;
Color ui_character_condition_light_color;
Color ui_character_condition_moderate_color;
Color ui_character_condition_severe_color;
std::array<Color, 6> ui_character_award_color;

Color ui_game_minimap_outline_color;
Color ui_game_minimap_actor_friendly_color;
Color ui_game_minimap_actor_hostile_color;
Color ui_game_minimap_actor_corpse_color;
Color ui_game_minimap_decoration_color_1;
Color ui_game_minimap_projectile_color;
Color ui_game_minimap_treasure_color;
Color ui_game_minimap_artifact_color;

Color ui_gamemenu_video_gamma_title_color;
Color ui_gamemenu_keys_action_name_color;
Color ui_gamemenu_keys_key_selection_blink_color_1;
Color ui_gamemenu_keys_key_selection_blink_color_2;
Color ui_gamemenu_keys_key_default_color;

Color ui_book_quests_title_color;
Color ui_book_quests_text_color;
Color ui_book_autonotes_title_color;
Color ui_book_autonotes_text_color;
Color ui_book_map_title_color;
Color ui_book_map_coordinates_color;

Color ui_book_calendar_title_color;
Color ui_book_calendar_time_color;
Color ui_book_calendar_day_color;
Color ui_book_calendar_month_color;
Color ui_book_calendar_year_color;
Color ui_book_calendar_moon_color;
Color ui_book_calendar_location_color;

Color ui_book_journal_title_color;
Color ui_book_journal_text_color;
Color ui_book_journal_text_shadow;

Color ui_game_dialogue_npc_name_color;
Color ui_game_dialogue_option_highlight_color;
Color ui_game_dialogue_option_normal_color;

Color ui_house_player_cant_interact_color;

void set_default_ui_skin_colors() {
    ui_mainmenu_copyright_color = colorTable.White;

    ui_character_tooltip_header_default_color = colorTable.PaleCanary;
    ui_character_default_text_color = colorTable.White;
    ui_character_header_text_color = colorTable.PaleCanary;
    ui_character_bonus_text_color = colorTable.Green;
    ui_character_bonus_text_color_neg = colorTable.Red;

    ui_character_skill_upgradeable_color = colorTable.BoltBlue;
    ui_character_skill_default_color = colorTable.Red;
    ui_character_skill_highlight_color = colorTable.Red;

    ui_character_stat_default_color = colorTable.White;
    ui_character_stat_buffed_color = colorTable.Green;
    ui_character_stat_debuffed_color = colorTable.Scarlet;

    ui_character_skillinfo_can_learn = colorTable.White;
    ui_character_skillinfo_can_learn_gm = colorTable.Yellow;
    ui_character_skillinfo_cant_learn = colorTable.Red;

    ui_character_condition_normal_color = colorTable.White;
    ui_character_condition_light_color = colorTable.Green;
    ui_character_condition_moderate_color = colorTable.Sunflower;
    ui_character_condition_severe_color = colorTable.Scarlet;

    ui_character_award_color[0] = colorTable.Magenta;
    ui_character_award_color[1] = colorTable.Malibu;
    ui_character_award_color[2] = colorTable.MoonRaker;
    ui_character_award_color[3] = colorTable.ScreaminGreen;
    ui_character_award_color[4] = colorTable.Canary;
    ui_character_award_color[5] = colorTable.Mimosa;

    ui_game_minimap_outline_color = colorTable.Blue;
    ui_game_minimap_actor_friendly_color = colorTable.Green;
    ui_game_minimap_actor_hostile_color = colorTable.Red;
    ui_game_minimap_actor_corpse_color = colorTable.Yellow;
    ui_game_minimap_decoration_color_1 = colorTable.White;
    ui_game_minimap_projectile_color = colorTable.Red;
    ui_game_minimap_treasure_color = colorTable.Blue;
    ui_game_minimap_artifact_color = colorTable.ElectricViolet;

    ui_gamemenu_video_gamma_title_color = colorTable.PaleCanary;
    ui_gamemenu_keys_action_name_color = colorTable.White;
    ui_gamemenu_keys_key_selection_blink_color_1 = colorTable.Temptress;
    ui_gamemenu_keys_key_selection_blink_color_2 = colorTable.Sunflower;
    ui_gamemenu_keys_key_default_color = colorTable.White;

    ui_book_quests_title_color = colorTable.White;
    ui_book_quests_text_color = colorTable.White;
    ui_book_autonotes_title_color = colorTable.White;
    ui_book_autonotes_text_color = colorTable.White;
    ui_book_map_title_color = colorTable.White;
    ui_book_map_coordinates_color = colorTable.White;

    ui_book_calendar_title_color = colorTable.White;
    ui_book_calendar_time_color = colorTable.Tundora;
    ui_book_calendar_day_color = colorTable.Tundora;
    ui_book_calendar_month_color = colorTable.Tundora;
    ui_book_calendar_year_color = colorTable.Tundora;
    ui_book_calendar_moon_color = colorTable.Tundora;
    ui_book_calendar_location_color = colorTable.Tundora;

    ui_book_journal_title_color = colorTable.White;
    ui_book_journal_text_color = colorTable.White;
    ui_book_journal_text_shadow = colorTable.Black;

    ui_game_dialogue_npc_name_color = colorTable.EasternBlue;
    ui_game_dialogue_option_highlight_color = colorTable.Sunflower;
    ui_game_dialogue_option_normal_color = colorTable.White;

    ui_house_player_cant_interact_color = colorTable.PaleCanary;
}

GraphicsImage *paperdoll_drhs[5];
GraphicsImage *paperdoll_dlhus[5];
GraphicsImage *paperdoll_dlhs[5];
GraphicsImage *paperdoll_dbods[5];
IndexedArray<std::array<std::array<GraphicsImage *, 3>, 17>, BODY_TYPE_FIRST, BODY_TYPE_LAST> paperdoll_armor_texture;  // 0x511294
// int paperdoll_array_51132C[165];
GraphicsImage *paperdoll_dlaus[5];
GraphicsImage *paperdoll_dlads[5];
GraphicsImage *paperdoll_flying_feet[27];      // 005115E0
IndexedArray<std::array<GraphicsImage *, 6>, BODY_TYPE_FIRST, BODY_TYPE_LAST> paperdoll_boots_texture;  // 511638
IndexedArray<std::array<GraphicsImage *, 10>, BODY_TYPE_FIRST, BODY_TYPE_LAST> paperdoll_cloak_collar_texture;
IndexedArray<std::array<GraphicsImage *, 10>, BODY_TYPE_FIRST, BODY_TYPE_LAST> paperdoll_cloak_texture;
IndexedArray<std::array<GraphicsImage *, 16>, BODY_TYPE_HUMAN_MALE, BODY_TYPE_HUMAN_FEMALE> paperdoll_helm_texture;  // 511698
IndexedArray<std::array<GraphicsImage *, 7>, BODY_TYPE_FIRST, BODY_TYPE_LAST> paperdoll_belt_texture;  // 511718

const IndexedArray<std::array<std::array<int, 2>, 16>, BODY_TYPE_FIRST, BODY_TYPE_LAST> paperdoll_Weapon = {  // 4E4C30
    {BODY_TYPE_HUMAN_MALE, {{
        {128, 205}, {30, 144}, {88, 85}, {0, 0}, {0, 0}, {0, 0}, {17, 104}, {0, 0},
        {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0},
    }}},
    {BODY_TYPE_HUMAN_FEMALE, {{
        {131, 201}, {38, 158}, {98, 87}, {0, 0}, {0, 0}, {0, 0}, {21, 100}, {0, 0},
        {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0},
    }}},
    {BODY_TYPE_DWARF_MALE, {{
        {131, 216}, {29, 186}, {88, 119}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0},
        {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0},
    }}},
    {BODY_TYPE_DWARF_FEMALE, {{
        {123, 216}, {35, 184}, {98, 119}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0},
        {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0},
    }}},
};

const IndexedArray<std::array<std::array<int, 2>, 7>, BODY_TYPE_FIRST, BODY_TYPE_LAST> paperdoll_Boot = {  // 4E5490
    {BODY_TYPE_HUMAN_MALE, {{
        {0x0E, 0x11D}, {0x0D, 0x11D}, {0x0C, 0x10A}, {0x0A, 0xFF}, {0x0D, 0xF9}, {0x0C, 0x10E}, {0x0D, 0x137},
    }}},
    {BODY_TYPE_HUMAN_FEMALE, {{
        {0x14, 0x125}, {0x13, 0x122}, {0x15, 0x120}, {0x15, 0x114}, {0x13, 0x10A}, {0x11, 0x116}, {0x11, 0x13E},
    }}},
    {BODY_TYPE_DWARF_MALE, {{
        {0x1D, 0x121}, {0x1C, 0x11F}, {0x1B, 0x11B}, {0x1C, 0x117}, {0x16, 0x116}, {0x1B, 0x11B}, {0x1B, 0x137},
    }}},
    {BODY_TYPE_DWARF_FEMALE, {{
        {0x1F, 0x127}, {0x1F, 0x122}, {0x1B, 0x11B}, {0x1D, 0x117}, {0x1D, 0x116}, {0x1B, 0x11F}, {0x1D, 0x137},
    }}},
};
const std::unordered_map<ItemId, int> paperdoll_boots_indexByType = {
    {ITEM_LEATHER_BOOTS, 0},
    {ITEM_STEEL_PLATED_BOOTS, 1},
    {ITEM_RANGER_BOOTS, 2},
    {ITEM_KNIGHTS_BOOTS, 3},
    {ITEM_PALADIN_BOOTS, 4},
    {ITEM_ARTIFACT_SEVEN_LEAGUE_BOOTS, 5},
    {ITEM_ARTIFACT_HERMES_SANDALS, 6},
};
const std::unordered_map<int, ItemId> paperdoll_boots_typeByIndex = inverted(paperdoll_boots_indexByType);

const IndexedArray<std::array<std::array<int, 2>, 10>, BODY_TYPE_FIRST, BODY_TYPE_LAST> paperdoll_Cloak = {  // 4E5570
    {BODY_TYPE_HUMAN_MALE, {{
        {0x11, 0x68}, {0x0F, 0x68}, {0x14, 0x71}, {0x19, 0x6B}, {0x21, 0x6F}, {0x05, 0x68}, {0x05, 0x68}, {0x14, 0x71},
        {0x03, 0x6B}, {0x0F, 0x6F},
    }}},
    {BODY_TYPE_HUMAN_FEMALE, {{
        {0x15, 0x64}, {0xB, 0x6B}, {0x0E, 0x67}, {0x15, 0x6B}, {0x1B, 0x6F}, {0x03, 0x6B}, {0, 0x6B}, {0xE, 0x67},
        {0, 0x6B}, {0x3, 0x6F},
    }}},
    {BODY_TYPE_DWARF_MALE, {{
        {0x10, 0x8A}, {0x9, 0x8B}, {0x18, 0x98}, {0x25, 0x91}, {0x29, 0x90}, {0x08, 0x8A}, {0x9, 0x8B}, {0x18, 0x98},
        {0x3, 0x91}, {0x3, 0x90},
    }}},
    {BODY_TYPE_DWARF_FEMALE, {{
        {0x14, 0x92}, {0x10, 0x92}, {0x15, 0x98}, {0x1F, 0x91}, {0x22, 0x90}, {0x08, 0x92}, {0x0C, 0x92}, {0x15, 0x98},
        {0x03, 0x91}, {0x03, 0x90},
    }}},
};
const std::unordered_map<ItemId, int> paperdoll_cloak_indexByType = {
    {ITEM_LEATHER_CLOAK, 0},
    {ITEM_HUNTSMANS_CLOAK, 1},
    {ITEM_RANGERS_CLOAK, 2},
    {ITEM_ELEGANT_CLOAK, 3},
    {ITEM_GLORIOUS_CLOAK, 4},
    {ITEM_RELIC_TWILIGHT, 5},
    {ITEM_ARTIFACT_CLOAK_OF_THE_SHEEP, 6},
    {ITEM_SPECIAL_SUN_CLOAK, 7},
    {ITEM_SPECIAL_MOON_CLOAK, 8},
    {ITEM_SPECIAL_VAMPIRES_CAPE, 9}
};
const std::unordered_map<int, ItemId> paperdoll_cloak_typeByIndex = inverted(paperdoll_cloak_indexByType);

const IndexedArray<std::array<std::array<int, 2>, 10>, BODY_TYPE_FIRST, BODY_TYPE_LAST> paperdoll_CloakCollar = {  // 4E56B0
    {BODY_TYPE_HUMAN_MALE, {{
        {0, 0}, {0x34, 0x64}, {0x21, 0x69}, {0x1D, 0x67}, {0x20, 0x67}, {0x21, 0x68}, {0x34, 0x64}, {0x21, 0x69},
        {0x1D, 0x67}, {0x1F, 0x67},
    }}},
    {BODY_TYPE_HUMAN_FEMALE, {{
        {0, 0}, {0x35, 0x66}, {0x29, 0x68}, {0x1F, 0x68}, {0x1F, 0x6A}, {0x21, 0x6A}, {0x2B, 0x66}, {0x26, 0x68},
        {0x1F, 0x68}, {0x1F, 0x6A},
    }}},
    {BODY_TYPE_DWARF_MALE, {{
        {0, 0}, {0x30, 0x87}, {0x1E, 0x86}, {0x1B, 0x86}, {0x1C, 0x8A}, {0x21, 0x87}, {0x30, 0x87}, {0x1E, 0x86},
        {0x1B, 0x86}, {0x1C, 0x8A},
    }}},
    {BODY_TYPE_DWARF_FEMALE, {{
        {0, 0}, {0x38, 0x8A}, {0x24, 0x8B}, {0x1D, 0x8B}, {0x21, 0x8C}, {0x27, 0x8A}, {0x34, 0x8A}, {0x24, 0x8B},
        {0x25, 0x8B}, {0x21, 0x8C},
    }}},
};
// int dword_4E56B4;
const IndexedArray<std::array<std::array<int, 2>, 7>, BODY_TYPE_FIRST, BODY_TYPE_LAST> paperdoll_Belt = {  // 4E57F0
    {BODY_TYPE_HUMAN_MALE, {{
        {0x3A, 0xB6}, {0x37, 0xB2}, {0x34, 0xB9}, {0x3A, 0xB9}, {0x37, 0xB7}, {0x38, 0xAC}, {0x37, 0xB7},
    }}},
    {BODY_TYPE_HUMAN_FEMALE, {{
        {0x3E, 0xAD}, {0x3A, 0xAC}, {0x37, 0xB0}, {0x3A, 0xB1}, {0x39, 0xB0}, {0x3C, 0xA5}, {0x39, 0xB0},
    }}},
    {BODY_TYPE_DWARF_MALE, {{
        {0x3B, 0xD5}, {0x37, 0xD2}, {0x31, 0xD5}, {0x39, 0xD6}, {0x37, 0xD8}, {0x37, 0xD1}, {0x37, 0xD8},
    }}},
    {BODY_TYPE_DWARF_FEMALE, {{
        {0x42, 0xD2}, {0x3F, 0xD0}, {0x3B, 0xD7}, {0x3C, 0xD5}, {0x3B, 0xD6}, {0x3E, 0xCF}, {0x36, 0xD6},
    }}},
};
const std::unordered_map<ItemId, int> paperdoll_belt_indexByType = {
    {ITEM_LEATHER_BELT, 0},
    {ITEM_FINE_BELT, 1},
    {ITEM_STRONG_BELT, 2},
    {ITEM_SILVER_BELT, 3},
    {ITEM_GILDED_BELT, 4},
    {ITEM_RELIC_TITANS_BELT, 5},
    {ITEM_ARTIFACT_HEROS_BELT, 6}
};
const std::unordered_map<int, ItemId> paperdoll_belt_typeByIndex = inverted(paperdoll_belt_indexByType);

const IndexedArray<std::array<std::array<int, 2>, 16>, BODY_TYPE_FIRST, BODY_TYPE_LAST> paperdoll_Helm = {  // 4E58D0
    {BODY_TYPE_HUMAN_MALE, {{
        {0x3E, 0x1F}, {0x41, 0x2C}, {0x37, 0x2F}, {0x31, 0x32}, {0x37, 0x2A}, {0x39, 0x28}, {0x36, 0x34}, {0x41, 0x38},
        {0x40, 0x31}, {0x40, 0x21}, {0x40, 0x31}, {0x3C, 0x33}, {0x3D, 0x24}, {0x3A, 0x1A}, {0x37, 0x2A}, {0x41, 0x48},
    }}},
    {BODY_TYPE_HUMAN_FEMALE, {{
        {0x41, 0x1E}, {0x42, 0x2B}, {0x37, 0x2F}, {0x34, 0x30}, {0x39, 0x29}, {0x3A, 0x26}, {0x36, 0x34}, {0x41, 0x37},
        {0x42, 0x32}, {0x40, 0x21}, {0x40, 0x31}, {0x40, 0x2F}, {0x3E, 0x22}, {0x3B, 0x1A}, {0x39, 0x29}, {0x42, 0x47},
    }}},
    {BODY_TYPE_DWARF_MALE, {{
        {0x3F, 0x47}, {0x41, 0x56}, {0x37, 0x59}, {0x32, 0x5E}, {0x37, 0x58}, {0x39, 0x54}, {0x34, 0x61}, {0x40, 0x61},
        {0x41, 0x5D}, {0x3E, 0x4F}, {0x3E, 0x5B}, {0x3D, 0x5B}, {0x3F, 0x4C}, {0x3B, 0x45}, {0x37, 0x58}, {0x41, 0x74},
    }}},
    {BODY_TYPE_DWARF_FEMALE, {{
        {0x45, 0x45}, {0x46, 0x54}, {0x3A, 0x55}, {0x38, 0x58}, {0x3C, 0x54}, {0x3F, 0x52}, {0x39, 0x5B}, {0x45, 0x5C},
        {0x47, 0x5C}, {0x44, 0x4B}, {0x44, 0x57}, {0x43, 0x55}, {0x44, 0x4A}, {0x3E, 0x45}, {0x3C, 0x54}, {0x47, 0x70},
    }}},
};
const std::unordered_map<ItemId, int> paperdoll_helm_indexByType = {
    {ITEM_HORNED_HELM, 0},
    {ITEM_CONSCRIPTS_HELM, 1},
    {ITEM_FULL_HELM, 2},
    {ITEM_PHYNAXIAN_HELM, 3},
    {ITEM_MOGRED_HELM, 4},
    {ITEM_PEASANT_HAT, 5},
    {ITEM_TRAVELLERS_HAT, 6},
    {ITEM_FANCY_HAT, 7},
    {ITEM_CROWN, 8},
    {ITEM_NOBLE_CROWN, 9},
    {ITEM_REGAL_CROWN, 10},
    {ITEM_RELIC_TALEDONS_HELM, 11},
    {ITEM_RELIC_SCHOLARS_CAP, 12},
    {ITEM_RELIC_PHYNAXIAN_CROWN, 13},
    {ITEM_ARTIFACT_MINDS_EYE, 14},
    {ITEM_SPECIAL_SHADOWS_MASK, 15}
};
const std::unordered_map<int, ItemId> paperdoll_helm_typeByIndex = inverted(paperdoll_helm_indexByType);

const int pPaperdoll_Beards[4] = {  // 4E5AD0
    52,
    130,
    56,
    136,
};
const IndexedArray<std::array<int, 2>, BODY_TYPE_FIRST, BODY_TYPE_LAST> pPaperdoll_LeftHand = {  // 4E5AE0
    {BODY_TYPE_HUMAN_MALE, {0x67, 0x6A}},
    {BODY_TYPE_HUMAN_FEMALE, {0x65, 0x6C}},
    {BODY_TYPE_DWARF_MALE, {0x74, 0x8D}},
    {BODY_TYPE_DWARF_FEMALE, {0x74, 0x93}},
};
const IndexedArray<std::array<int, 2>, BODY_TYPE_FIRST, BODY_TYPE_LAST> pPaperdoll_SecondLeftHand = {  // 4E5B00
    {BODY_TYPE_HUMAN_MALE, {0x1A, 0x6B}},
    {BODY_TYPE_HUMAN_FEMALE, {0x28, 0x6D}},
    {BODY_TYPE_DWARF_MALE, {0x19, 0x8D}},
    {BODY_TYPE_DWARF_FEMALE, {0x20, 0x92}},
};
const IndexedArray<std::array<int, 2>, BODY_TYPE_FIRST, BODY_TYPE_LAST> pPaperdoll_RightHand = {  // 4E5B20
    {BODY_TYPE_HUMAN_MALE, {0x1E, 0x90}},
    {BODY_TYPE_HUMAN_FEMALE, {0x22, 0x9E}},
    {BODY_TYPE_DWARF_MALE, {0x19, 0xBA}},
    {BODY_TYPE_DWARF_FEMALE, {0x1F, 0xB8}},
};
const IndexedArray<std::array<int, 2>, BODY_TYPE_FIRST, BODY_TYPE_LAST> pPaperdollLeftEmptyHand = {  // 4E5B40
    {BODY_TYPE_HUMAN_MALE, {0x80, 0xCD}},
    {BODY_TYPE_HUMAN_FEMALE, {0x83, 0xC9}},
    {BODY_TYPE_DWARF_MALE, {0x83, 0xD8}},
    {BODY_TYPE_DWARF_FEMALE, {0x7B, 0xD8}},
};

int pPaperdoll_BodyX = 481;                  // 004E4C28
int pPaperdoll_BodyY = 0;                    // 004E4C2C
const IndexedArray<std::array<std::array<int, 2>, 17>, BODY_TYPE_FIRST, BODY_TYPE_LAST> paperdoll_Armor_Coord = {  // 4E4E30
    {BODY_TYPE_HUMAN_MALE, {{
        {0x2C, 0x67}, {0x30, 0x69}, {0x2D, 0x67}, {0x2C, 0x64}, {0x14, 0x66}, {0x22, 0x67}, {0x20, 0x66}, {0x25, 0x66},
        {0x12, 0x66}, {0x0A, 0x66}, {0x13, 0x64}, {0x0E, 0x64}, {0x0A, 0x63}, {0x14, 0x66}, {0x0A, 0x63}, {0x0A, 0x66},
        {0x25, 0x66},
    }}},
    {BODY_TYPE_HUMAN_FEMALE, {{
        {0x32, 0x68}, {0x32, 0x69}, {0x35, 0x69}, {0x33, 0x68}, {0x24, 0x67}, {0x30, 0x69}, {0x33, 0x68}, {0x31, 0x69},
        {0x19, 0x69}, {0x19, 0x6A}, {0x16, 0x66}, {0x16, 0x65}, {0x0F, 0x6B}, {0x24, 0x67}, {0x0F, 0x6B}, {0x19, 0x6A},
        {0x31, 0x69},
    }}},
    {BODY_TYPE_DWARF_MALE, {{
        {0x2A, 0x8C}, {0x29, 0x8C}, {0x2A, 0x89}, {0x29, 0x86}, {0x12, 0x87}, {0x2D, 0x89}, {0x2A, 0x88}, {0x25, 0x87},
        {0x12, 0x8B}, {0x12, 0x8B}, {0x11, 0x8A}, {0x15, 0x87}, {0x09, 0x89}, {0x12, 0x87}, {0x09, 0x89}, {0x12, 0x8B},
        {0x25, 0x87},
    }}},
    {BODY_TYPE_DWARF_FEMALE, {{
        {0x33, 0x90}, {0x32, 0x90}, {0x34, 0x91}, {0x32, 0x8E}, {0x21, 0x8B}, {0x31, 0x8B}, {0x33, 0x8E}, {0x2F, 0x8F},
        {0x16, 0x8D}, {0x18, 0x8C}, {0x19, 0x8C}, {0x1B, 0x8E}, {0x0C, 0x8C}, {0x21, 0x8B}, {0x0C, 0x8C}, {0x18, 0x8C},
        {0x2F, 0x8F},
    }}},
};
const std::unordered_map<ItemId, int> paperdoll_armor_indexByType = {
    {ITEM_LEATHER_ARMOR, 0},
    {ITEM_STUDDED_LEATHER, 1},
    {ITEM_OFFICERS_LEATHER, 2},
    {ITEM_REGNAN_LEATHER, 3},
    {ITEM_ROYAL_LEATHER, 4},
    {ITEM_CHAIN_MAIL, 5},
    {ITEM_STEEL_CHAIN_MAIL, 6},
    {ITEM_FINE_CHAIN_MAIL, 7},
    {ITEM_RESPLENDENT_CHAIN_MAIL, 8},
    {ITEM_GOLDEN_CHAIN_MAIL, 9},
    {ITEM_PLATE_ARMOR, 10},
    {ITEM_SPLENDID_PLATE_ARMOR, 11},
    {ITEM_NOBLE_PLATE_ARMOR, 12},
    {ITEM_RELIC_HARECKS_LEATHER, 13},
    {ITEM_ARTIFACT_YORUBA, 14},
    {ITEM_ARTIFACT_GOVERNORS_ARMOR, 15},
    {ITEM_ARTIFACT_ELVEN_CHAINMAIL, 16}
};
const std::unordered_map<int, ItemId> paperdoll_armor_typeByIndex = inverted(paperdoll_armor_indexByType);

const IndexedArray<std::array<std::array<int, 2>, 17>, BODY_TYPE_FIRST, BODY_TYPE_LAST> paperdoll_shoulder_coord = {  // 4E5050
    {BODY_TYPE_HUMAN_MALE, {{
        {0x64, 0x67}, {0x61, 0x67}, {0x65, 0x68}, {0x6E, 0x74}, {0x6C, 0x68}, {0x61, 0x67}, {0x66, 0x68}, {0x6C, 0x6A},
        {0x6E, 0x6D}, {0x67, 0x69}, {0x70, 0x67}, {0x6E, 0x6D}, {0x6C, 0x6F}, {0x6C, 0x68}, {0x6C, 0x6F}, {0x67, 0x69},
        {0x6C, 0x6A},
    }}},
    {BODY_TYPE_HUMAN_FEMALE, {{
        {0x60, 0x6B}, {0x60, 0x6C}, {0x60, 0x6B}, {0x61, 0x6A}, {0x60, 0x69}, {0, 0}, {0x60, 0x6A}, {0x61, 0x69},
        {0x63, 0x6A}, {0x64, 0x6A}, {0x61, 0x66}, {0x66, 0x67}, {0x64, 0x6C}, {0x60, 0x69}, {0x64, 0x6C}, {0x64, 0x6A},
        {0x61, 0x69},
    }}},
    {BODY_TYPE_DWARF_MALE, {{
        {0x6D, 0x8C}, {0x75, 0x8C}, {0, 0}, {0x72, 0x8D}, {0x6A, 0x89}, {0, 0}, {0x73, 0x8C}, {0x69, 0x8C},
        {0x6E, 0x8D}, {0x71, 0x8D}, {0x70, 0x8D}, {0x72, 0x8D}, {0x74, 0x8E}, {0x6A, 0x89}, {0x74, 0x8E}, {0x71, 0x8D},
        {0x69, 0x8C},
    }}},
    {BODY_TYPE_DWARF_FEMALE, {{
        {0x72, 0x91}, {0x72, 0x91}, {0, 0}, {0x6E, 0x92}, {0x6F, 0x91}, {0, 0}, {0, 0}, {0x6E, 0x91},
        {0x71, 0x90}, {0x72, 0x8D}, {0x72, 0x90}, {0x73, 0x93}, {0x73, 0x90}, {0x6F, 0x91}, {0x73, 0x90}, {0x72, 0x8D},
        {0x6E, 0x91},
    }}},
};
const IndexedArray<std::array<std::array<int, 2>, 17>, BODY_TYPE_FIRST, BODY_TYPE_LAST> paperdoll_shoulder_second_coord = {  // dword_4E5270
    {BODY_TYPE_HUMAN_MALE, {{
        {0, 0}, {0x61, 0x67}, {0, 0}, {0x64, 0x69}, {0x64, 0x68}, {0, 0}, {0, 0}, {0x5E, 0x66},
        {0x5F, 0x69}, {0x55, 0x69}, {0x5F, 0x67}, {0x5F, 0x68}, {0x32, 0x69}, {0x64, 0x68}, {0x32, 0x69}, {0x55, 0x69},
        {0x5E, 0x66},
    }}},
    {BODY_TYPE_HUMAN_FEMALE, {{
        {0, 0}, {0, 0}, {0, 0}, {0x60, 0x6C}, {0x5E, 0x69}, {0, 0}, {0, 0}, {0x5D, 0x6A},
        {0x5B, 0x6A}, {0x5B, 0x6A}, {0x59, 0x69}, {0x56, 0x68}, {0x38, 0x6E}, {0x5E, 0x69}, {0x38, 0x6E}, {0x5B, 0x6A},
        {0x5D, 0x6A},
    }}},
    {BODY_TYPE_DWARF_MALE, {{
        {0, 0}, {0, 0}, {0, 0}, {0x72, 0x8D}, {0x62, 0x89}, {0, 0}, {0, 0}, {0x69, 0x8C},
        {0x5E, 0x8D}, {0x61, 0x8D}, {0x5F, 0x8D}, {0x60, 0x8D}, {0x2E, 0x8C}, {0x62, 0x89}, {0x2E, 0x8C}, {0x61, 0x8D},
        {0x69, 0x8C},
    }}},
    {BODY_TYPE_DWARF_FEMALE, {{
        {0, 0}, {0, 0}, {0, 0}, {0x72, 0x91}, {0x67, 0x8F}, {0, 0}, {0, 0}, {0, 0},
        {0x64, 0x93}, {0x65, 0x8C}, {0x65, 0x91}, {0x67, 0x91}, {0x36, 0x90}, {0x67, 0x8F}, {0x36, 0x90}, {0x65, 0x8C},
        {0x6E, 0x91},
    }}},
};

static constexpr std::array<const char *, 25> dlad_texnames_by_face = {
    "pc01lad", "pc02lad", "pc03lad", "pc04lad", "pc05lad", "pc06lad", "pc07lad",
    "pc08lad", "pc09lad", "pc10lad", "pc11lad", "pc12lad", "pc13lad", "pc14lad",
    "pc15lad", "pc16lad", "pc17lad", "pc18lad", "pc19lad", "pc20lad", "pc21lad",
    "pc22lad", "pc23lad", "pc24lad", "pc25lad"};
static constexpr std::array<const char *, 25> dlau_texnames_by_face = {
    "pc01lau", "pc02lau", "pc03lau", "pc04lau", "pc05lau", "pc06lau", "pc07lau",
    "pc08lau", "pc09lau", "pc10lau", "pc11lau", "pc12lau", "pc13lau", "pc14lau",
    "pc15lau", "pc16lau", "pc17lau", "pc18lau", "pc19lau", "pc20lau", "pc21lau",
    "pc22lau", "pc23lau", "pc24lau", "pc25lau"};
static constexpr std::array<const char *, 25> dbod_texnames_by_face = {
    "pc01bod", "pc02bod", "pc03bod", "pc04bod", "pc05bod", "pc06bod", "pc07bod",
    "pc08bod", "pc09bod", "pc10bod", "pc11bod", "pc12bod", "pc13bod", "pc14bod",
    "pc15bod", "pc16bod", "pc17bod", "pc18bod", "pc19bod", "pc20bod", "pc21bod",
    "pc22bod", "pc23bod", "pc24bod", "pc25bod"};
static constexpr std::array<const char *, 25> drh_texnames_by_face = {
    "pc01rh", "pc02rh", "pc03rh", "pc04rh", "pc05rh", "pc06rh", "pc07rh",
    "pc08rh", "pc09rh", "pc10rh", "pc11rh", "pc12rh", "pc13rh", "pc14rh",
    "pc15rh", "pc16rh", "pc17rh", "pc18rh", "pc19rh", "pc20rh", "pc21rh",
    "pc22rh", "pc23rh", "pc24rh", "pc25rh"};
static constexpr std::array<const char *, 25> dlh_texnames_by_face = {
    "pc01lh", "pc02lh", "pc03lh", "pc04lh", "pc05lh", "pc06lh", "pc07lh",
    "pc08lh", "pc09lh", "pc10lh", "pc11lh", "pc12lh", "pc13lh", "pc14lh",
    "pc15lh", "pc16lh", "pc17lh", "pc18lh", "pc19lh", "pc20lh", "pc21lh",
    "pc22lh", "pc23lh", "pc24lh", "pc25lh"};
static constexpr std::array<const char *, 25> dlhu_texnames_by_face = {
    "pc01lhu", "pc02lhu", "pc03lhu", "pc04lhu", "pc05lhu", "pc06lhu", "pc07lhu",
    "pc08lhu", "pc09lhu", "pc10lhu", "pc11lhu", "pc12lhu", "pc13lhu", "pc14lhu",
    "pc15lhu", "pc16lhu", "pc17lhu", "pc18lhu", "pc19lhu", "pc20lhu", "pc21lhu",
    "pc22lhu", "pc23lhu", "pc24lhu", "pc25lhu"};

GraphicsImage *ui_character_skills_background = nullptr;
GraphicsImage *ui_character_awards_background = nullptr;
GraphicsImage *ui_character_stats_background = nullptr;
GraphicsImage *ui_character_inventory_background = nullptr;
GraphicsImage *ui_character_inventory_background_strip = nullptr;
GraphicsImage *ui_character_inventory_magnification_glass = nullptr;
GraphicsImage *ui_character_inventory_paperdoll_background = nullptr;
GraphicsImage *ui_character_inventory_paperdoll_rings_background = nullptr;

static GraphicsImage *scrollstop = nullptr;

std::array<GraphicsImage *, 16> paperdoll_dbrds;

Recti savedInventoryLeftClickButtonRect;

static Skill hoveredSkill(GUIWindow *window) {
    for (GUIButton *button : window->vButtons)
        if (button->msg == UIMSG_SkillUp && button->Contains(mouse->position()))
            return static_cast<Skill>(button->msg_param);
    return SKILL_INVALID;
}

/**
 * @param character                     Character shown on the skills tab.
 * @return                              Skills that get a row there, in screen order. A worn championship ring adds
 *                                      the skill it grants.
 */
static std::vector<Skill> skillTabRows(const Character &character) {
    std::vector<Skill> result;
    for (CharacterSkillGroup group : {CharacterSkillGroup::Weapons, CharacterSkillGroup::Magic, CharacterSkillGroup::Armor, CharacterSkillGroup::Misc})
        for (Skill skill : characterSkillGroup(engine->gameTitle(), group))
            if (arcomage::applySkillEffects(character, skill, character.getSkillValue(skill)).level())
                result.push_back(skill);
    return result;
}

struct GUIWindow_CharacterRecord::NativeCanvas {
    NativeCanvas() : previous(render->setRenderDimensionsOverride(Sizei(640, 480))) {}

    ~NativeCanvas() {
        if (render)
            render->setRenderDimensionsOverride(previous);
    }

    std::optional<Sizei> previous;
};

GUIWindow_CharacterRecord::GUIWindow_CharacterRecord(ScreenType screen, std::optional<mm8::RecruitOffer> inspection)
    : GUIWindow(WINDOW_CHARACTER_RECORD, {0, 0}, render->GetRenderDimensions()), _inspection(std::move(inspection)) {
    if (_inspection) {
        if (engine->gameTitle() != GameTitle::MM8 || !window_SpeakInHouse || !engine->_mm8SessionResources)
            throw Exception("MM8 recruit inspection requires the current Inn and selected resources");
        _inspectionParty = pParty;
        _inspectionInn = window_SpeakInHouse.get();
        _inspectionSession = mm8SessionBackingGeneration();
        _inspectionResources = engine->_mm8SessionResources->generation();
        const auto offers = mm8::availableInnRecruitOffers(*pParty, engine->_mm8SessionResources->view().customRecruits,
            mm8InnVenue(window_SpeakInHouse->houseId()));
        const auto found = std::ranges::find(offers, *_inspection);
        if (found == offers.end() || found->binding.rosterIndex != _inspection->binding.rosterIndex)
            throw Exception("MM8 recruit inspection requires a current retained identity");
        static uint32_t nextInspection = 0;
        _inspectionControlToken = (++nextInspection & 0x7fffff) << 8;
        _inspectionPreview = std::make_unique<Character>(pParty->pCharacters.rosterAt(_inspection->binding.rosterIndex));
        std::string biography = _inspectionPreview->mm8Biography;
        if (engine->config->gameplay.FixMM8BiographyLineBreaks.value())
            biography = replaceAll(biography, "\r\n", "\n");
        for (char &c : biography)
            if (c == '\r')
                c = '\n';
            else if (static_cast<unsigned char>(c) < 32 && c != '\n')
                c = ' ';
        std::istringstream lines(assets->pFontArrus->WrapText(biography, 405, 1));
        for (std::string line; std::getline(lines, line);)
            _biographyLines.push_back(std::move(line));
    }
    gameTimer->setPaused(true);
    bRingsShownInCharScreen = false;
    CharacterUI_LoadPaperdollTextures();
    current_screen_type = screen;

    if (engine->gameTitle() == GameTitle::MM6) {
        createMM6CharacterScreenButtons(this);
    } else if (engine->gameTitle() == GameTitle::MM8) {
        createMM8CharacterScreenButtons(this);
    } else {
        pCharacterScreen_StatsBtn = CreateButton(pViewport.topLeft() + Pointi(12, 308),
                                                 paperdoll_dbrds[9]->size(), BUTTON_TYPE_NORMAL, 0,
                                                 UIMSG_ClickStatsBtn, 0, INPUT_ACTION_OPEN_STATS, localization->str(LSTR_STATS),
                                                 {{paperdoll_dbrds[10], paperdoll_dbrds[9]}});
        pCharacterScreen_SkillsBtn = CreateButton(pViewport.topLeft() + Pointi(102, 308),
                                                  paperdoll_dbrds[7]->size(), BUTTON_TYPE_NORMAL, 0,
                                                  UIMSG_ClickSkillsBtn, 0, INPUT_ACTION_OPEN_SKILLS, localization->str(LSTR_SKILLS),
                                                  {{paperdoll_dbrds[8], paperdoll_dbrds[7]}});
        pCharacterScreen_InventoryBtn = CreateButton(pViewport.topLeft() + Pointi(192, 308),
                                                     paperdoll_dbrds[5]->size(), BUTTON_TYPE_NORMAL, 0,
                                                     UIMSG_ClickInventoryBtn, 0, INPUT_ACTION_OPEN_INVENTORY,
                                                     localization->str(LSTR_INVENTORY),
                                                     {{paperdoll_dbrds[6], paperdoll_dbrds[5]}});
        pCharacterScreen_AwardsBtn = CreateButton(pViewport.topLeft() + Pointi(282, 308),
                                                  paperdoll_dbrds[3]->size(), BUTTON_TYPE_NORMAL, 0,
                                                  UIMSG_ClickAwardsBtn, 0, INPUT_ACTION_OPEN_AWARDS, localization->str(LSTR_AWARDS),
                                                  {{paperdoll_dbrds[4], paperdoll_dbrds[3]}});
        pCharacterScreen_ExitBtn = CreateButton(pViewport.topLeft() + Pointi(371, 308),
                                                paperdoll_dbrds[1]->size(), BUTTON_TYPE_NORMAL, 0,
                                                UIMSG_ClickExitCharacterWindowBtn, 0, INPUT_ACTION_INVALID,
                                                localization->str(LSTR_EXIT_DIALOGUE),
                                                {{paperdoll_dbrds[2], paperdoll_dbrds[1]}});
    }
    if (!isMM8Inspection())
        CreateButton({0, 0}, engine->gameTitle() == GameTitle::MM8 ? Sizei(466, 339) : Sizei(476, 345),
            BUTTON_TYPE_NORMAL, 122, UIMSG_InventoryLeftClick, 0);
    pCharacterScreen_DetalizBtn = CreateButton({600, 300}, {30, 30}, BUTTON_TYPE_NORMAL, 0,
        UIMSG_ChangeDetaliz, 0, INPUT_ACTION_INVALID, localization->str(LSTR_DETAIL_TOGGLE));
    pCharacterScreen_DollBtn = engine->gameTitle() == GameTitle::MM8 ?
        CreateButton(mm8PaperdollViewport.topLeft(), {mm8PaperdollViewport.w - 1, mm8PaperdollViewport.h - 1},
            BUTTON_TYPE_NORMAL, 0, UIMSG_ClickPaperdoll, 0) :
        CreateButton({476, 0}, {164, 345}, BUTTON_TYPE_NORMAL, 0, UIMSG_ClickPaperdoll, 0);

    if (!isMM8Inspection())
        CreateCharacterButtons();
    else
        createInspectionControls();

    fillAwardsData();

    ui_character_skills_background = assets->getIcon("fr_skill");
    ui_character_awards_background = assets->getIcon("fr_award");
    ui_character_stats_background = assets->getIcon("fr_stats");
    ui_character_inventory_background_strip = engine->gameTitle() == GameTitle::MM8 ? nullptr : assets->getIcon("fr_strip");

    scrollstop = engine->gameTitle() == GameTitle::MM8 ? nullptr : assets->getIcon("con_x");
    updateMM8DismissButton();
    if (engine->gameTitle() == GameTitle::MM8 && engine->config->gameplay.FixMM8NativePaperdoll.value()) {
        static std::weak_ptr<NativeCanvas> openRecordCanvas;
        _nativeCanvas = openRecordCanvas.lock();
        if (!_nativeCanvas) {
            _nativeCanvas = std::make_shared<NativeCanvas>();
            openRecordCanvas = _nativeCanvas;
        }
        frameRect = Recti(0, 0, 640, 480);
    }
}

static const mm8::CustomRecruitCatalog *characterScreenCustomRecruits() {
    return engine->_mm8SessionResources ? engine->_mm8SessionResources->view().customRecruits : nullptr;
}

GUIWindow_CharacterRecord::~GUIWindow_CharacterRecord() = default;

bool GUIWindow_CharacterRecord::isMM8Inspection() const {
    return _inspection.has_value();
}

bool GUIWindow_CharacterRecord::inspectionSpellbookOpen() const {
    return _inspectionTab == 2;
}

Character *GUIWindow_CharacterRecord::displayedCharacter() const {
    if (!_inspection)
        return pParty && pParty->hasActiveCharacter() ? &pParty->activeCharacter() : nullptr;
    if (engine->gameTitle() != GameTitle::MM8 || pParty != _inspectionParty || window_SpeakInHouse.get() != _inspectionInn ||
        current_screen_type != SCREEN_CHARACTERS || mm8SessionBackingGeneration() != _inspectionSession ||
        !engine->_mm8SessionResources || engine->_mm8SessionResources->generation() != _inspectionResources)
        return nullptr;
    const auto offers = mm8::availableInnRecruitOffers(*pParty, characterScreenCustomRecruits(), mm8InnVenue(window_SpeakInHouse->houseId()));
    const auto found = std::ranges::find(offers, *_inspection);
    return found != offers.end() && found->binding.rosterIndex == _inspection->binding.rosterIndex ? _inspectionPreview.get() : nullptr;
}

int GUIWindow_CharacterRecord::displayedCharacterId() const {
    return _inspection ? static_cast<int>(_inspection->binding.rosterIndex) : pParty->activeCharacterIndex();
}

uint32_t GUIWindow_CharacterRecord::inspectionControlMessage(int control) const {
    return _inspectionControlToken | static_cast<uint32_t>(control);
}

Character *characterScreenCharacter() {
    if (auto *record = dynamic_cast<GUIWindow_CharacterRecord *>(pGUIWindow_CurrentMenu.get()))
        return record->displayedCharacter();
    return pParty && pParty->hasActiveCharacter() ? &pParty->activeCharacter() : nullptr;
}

bool handleMM8InspectionMessage(UIMessageType message, int parameter) {
    auto *record = dynamic_cast<GUIWindow_CharacterRecord *>(pGUIWindow_CurrentMenu.get());
    if (!record || !record->isMM8Inspection() || message == UIMSG_ChangeGameState)
        return false;
    if (message == UIMSG_Escape || message == UIMSG_ClickExitCharacterWindowBtn) {
        if (record->inspectionSpellbookOpen() && record->displayedCharacter()) {
            record->inspectionControl(record->inspectionControlMessage(2));
            return true;
        }
        CharacterUI_ReleaseButtons();
        record->releaseAwardsScrollBar();
        holdingMouseRightButton = false;
        engine->_messageQueue->clear();
        pGUIWindow_CurrentMenu.reset();
        current_screen_type = window_SpeakInHouse ? SCREEN_HOUSE : SCREEN_GAME;
        gameTimer->setPaused(window_SpeakInHouse != nullptr);
        return true;
    }
    if (!record->displayedCharacter())
        return true;
    if (message == UIMSG_MM8InspectControl) {
        record->inspectionControl(parameter);
        return true;
    }
    if (record->inspectionSpellbookOpen()) {
        if (message == UIMSG_CycleCharacters || message == UIMSG_SpellBook_PressTab) {
            const auto *character = record->displayedCharacter();
            const int step = keyboardInputHandler->IsSpellBackcycleToggled() ? -1 : 1;
            for (int offset = 1; offset <= MM8_SPELLBOOK_PAGE_COUNT; ++offset) {
                const int page = (character->mm8SpellbookPage + step * offset + MM8_SPELLBOOK_PAGE_COUNT) % MM8_SPELLBOOK_PAGE_COUNT;
                if (mm8InspectionHasSpellPage(*character, page)) {
                    record->inspectionControl(record->inspectionControlMessage(16 + page));
                    break;
                }
            }
        }
        return true;
    }
    switch (message) {
    case UIMSG_ClickStatsBtn:
    case UIMSG_ClickSkillsBtn:
    case UIMSG_ClickInventoryBtn:
    case UIMSG_ClickAwardsBtn:
        return false;
    case UIMSG_ClickAwardScrollBar:
    case UIMSG_ClickAwardsUpBtn:
    case UIMSG_ClickAwardsDownBtn:
    case UIMSG_ChangeDetaliz:
        return !std::ranges::any_of(record->vButtons, [message](const GUIButton *button) {
            return button->msg == message && !button->rect.isEmpty();
        });
    default:
        return true;
    }
}

void GUIWindow_CharacterRecord::createInspectionControls() {
    CreateButton("MM8Inspect_Biography", {483, 392}, {150, 26}, BUTTON_TYPE_NORMAL, 0, UIMSG_MM8InspectControl, inspectionControlMessage(0),
        INPUT_ACTION_INVALID, "Biography");
    CreateButton("MM8Inspect_Spells", {483, 430}, {150, 26}, BUTTON_TYPE_NORMAL, 0, UIMSG_MM8InspectControl, inspectionControlMessage(1),
        INPUT_ACTION_INVALID, "Spells");
    if (!std::ranges::any_of(vButtons, [](const GUIButton *button) {
            return button->msg == UIMSG_ChangeDetaliz;
        }))
        pCharacterScreen_DetalizBtn = CreateButton({600, 300}, {30, 30}, BUTTON_TYPE_NORMAL, 0, UIMSG_ChangeDetaliz, 0);
}

void GUIWindow_CharacterRecord::inspectionControl(int control) {
    auto *character = displayedCharacter();
    if (!isMM8Inspection() || !character)
        return;
    const uint32_t message = static_cast<uint32_t>(control);
    if ((message & 0xffffff00) != _inspectionControlToken || !std::ranges::any_of(vButtons, [message](const GUIButton *button) {
            return button->msg == UIMSG_MM8InspectControl && button->msg_param == message && !button->rect.isEmpty();
        }))
        return;
    control = message & 0xff;
    if (_inspectionTab == 2 && control >= 16 && control < 16 + MM8_SPELLBOOK_PAGE_COUNT) {
        const int page = control - 16;
        if (!mm8InspectionHasSpellPage(*character, page))
            return;
        character->mm8SpellbookPage = page;
        DeleteButtons();
        createMM8SpellbookInspectionButtons(this, *character, _inspectionControlToken);
        return;
    }
    if (_inspectionTab == 1 && (control == 3 || control == 4)) {
        _biographyStart = std::clamp(_biographyStart + (control == 3 ? -1 : 1), 0,
            std::max(0, static_cast<int>(_biographyLines.size()) -
                (1 + (262 - assets->pFontArrus->GetHeight()) / std::max(1, assets->pFontArrus->GetHeight() - 3))));
        return;
    }
    if (control < 0 || control > 2)
        return;
    CharacterUI_ReleaseButtons();
    releaseAwardsScrollBar();
    if (_inspectionTab == 2) {
        DeleteButtons();
        createMM8CharacterScreenButtons(this);
        createInspectionControls();
    }
    _inspectionTab = control == 0 ? 1 : control == 1 ? 2 : 0;
    if (_inspectionTab == 2) {
        DeleteButtons();
        character->mm8SpellbookPage = 0;
        for (int page = 0; page < MM8_SPELLBOOK_PAGE_COUNT; ++page)
            if (mm8InspectionHasSpellPage(*character, page)) {
                character->mm8SpellbookPage = page;
                break;
            }
        createMM8SpellbookInspectionButtons(this, *character, _inspectionControlToken);
    } else if (_inspectionTab == 1) {
        _biographyStart = 0;
        if (!std::ranges::any_of(vButtons, [](const GUIButton *button) {
                return button->id == "MM8Inspect_BioUp";
            })) {
            CreateButton("MM8Inspect_BioUp", mm8AwardsUpPosition, {15, 15}, BUTTON_TYPE_NORMAL, 0, UIMSG_MM8InspectControl,
                inspectionControlMessage(3), INPUT_ACTION_INVALID, "Scroll up");
            CreateButton("MM8Inspect_BioDown", mm8AwardsDownPosition, {15, 15}, BUTTON_TYPE_NORMAL, 0, UIMSG_MM8InspectControl,
                inspectionControlMessage(4), INPUT_ACTION_INVALID, "Scroll down");
        }
    } else {
        ShowStatsTab();
    }
}

void GUIWindow_CharacterRecord::drawInspectionBiography() {
    render->DrawQuad2D(ui_character_awards_background, mm8CharacterPanelPosition);
    DrawTextInRect(assets->pFontArrus.get(), {16, 34}, colorTable.PaleCanary, "Biography", 415, 0);
    const int step = std::max(1, assets->pFontArrus->GetHeight() - 3);
    int y = 64;
    for (int line = _biographyStart; line < std::ssize(_biographyLines) && y + assets->pFontArrus->GetHeight() <= 326; ++line, y += step)
        DrawText(assets->pFontArrus.get(), {16, y}, colorTable.White, _biographyLines[line], frameRect, 326);
    render->DrawQuad2D(ui_ar_up_up, mm8AwardsUpPosition);
    render->DrawQuad2D(ui_ar_dn_up, mm8AwardsDownPosition);
}

void GUIWindow_CharacterRecord::updateMM8DismissButton() {
    if (engine->gameTitle() != GameTitle::MM8 || isMM8Inspection())
        return;
    const auto active = !pGUIWindow_CastTargetedSpell && pParty->hasActiveCharacter() && pParty->activeCharacterIndex() > 0 ?
        mm8::activeRecruitOffer(*pParty, pParty->activeCharacterIndex(), characterScreenCustomRecruits()) : std::nullopt;
    if (active == _displayedDismissMember)
        return;
    _dismissConfirmation.reset();
    _displayedDismissMember = active;
    if (_dismissButton) {
        _dismissButton->Release();
        _dismissButton = nullptr;
    }
    if (active) {
        static uint32_t nextToken = 0;
        _dismissToken = ++nextToken;
        auto *normal = assets->getLocalizedIcon("but26u");
        // Native 0x4CC696..0x4CC6E6: localized Dismiss at (520, 420), hidden for occupied slot one.
        _dismissButton = CreateButton("CharacterWindow_Dismiss", {520, 420}, Sizei(normal->width() - 1, normal->height() - 1),
            BUTTON_TYPE_NORMAL, 0, UIMSG_MM8DismissCharacter, _dismissToken, INPUT_ACTION_INVALID,
            localization->format(LSTR_DISMISS_S, pParty->activeCharacter().name),
            {normal, assets->getLocalizedIcon("but26d")});
    }
}

void GUIWindow_CharacterRecord::clickMM8Dismiss(uint32_t token) {
    if (engine->gameTitle() != GameTitle::MM8 || current_screen_type != SCREEN_CHARACTERS || pGUIWindow_CastTargetedSpell)
        return;
    const auto active = pParty->hasActiveCharacter() ?
        mm8::activeRecruitOffer(*pParty, pParty->activeCharacterIndex(), characterScreenCustomRecruits()) : std::nullopt;
    if (!_dismissButton || token != _dismissToken || !active || active != _displayedDismissMember ||
        pParty->activeCharacterIndex() == 0) {
        updateMM8DismissButton();
        return;
    }
    if (pParty->bTurnBasedModeOn) {
        _dismissConfirmation.reset();
        engine->_statusBar->setEvent("Dismissal is unavailable during turn-based combat.");
        return;
    }
    if (_dismissConfirmation != active) {
        _dismissConfirmation = active;
        engine->_statusBar->setEvent(static_cast<LstrId>(704)); // Native two-click confirmation prompt.
        return;
    }
    _dismissConfirmation.reset();
    // Both native player interfaces protect the first occupied member and retain the dismissed body for rehire.
    if (mm8::dismissRosterMember(*pParty, *active, mm8::RosterActionPolicy::ROSTER_ACTION_INN,
        characterScreenCustomRecruits()) == mm8::RosterActionResult::ROSTER_ACTION_DISMISSED) {
        pParty->setActiveCharacterIndex(0); // Native character-record dismissal returns to occupied slot one.
        for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
            GameUI_ReloadPlayerPortraits(slot, pParty->pCharacters[slot].uCurrentFace);
        for (const auto buttons = vButtons; GUIButton *button : buttons)
            if (button->msg == UIMSG_SelectCharacter)
                button->Release();
        CreateCharacterButtons();
        engine->_statusBar->clearEvent();
    }
    updateMM8DismissButton();
}

void GUIWindow_CharacterRecord::releaseAwardsScrollBar() {
    if (_awardsScrollBarCreated) {
        _awardsScrollBarCreated = false;
        pBtn_Scroll->Release();
        pBtn_Up->Release();
        pBtn_Down->Release();
        pBtn_Down = 0;
        pBtn_Up = 0;
        for (GUIButton *pButton : pGUIWindow_CurrentMenu->vButtons) {
            if (pButton->msg == UIMSG_InventoryLeftClick) {
                pButton->rect = savedInventoryLeftClickButtonRect;
            }
        }
    }
}

void GUIWindow_CharacterRecord::createAwardsScrollBar() {
    if (!_awardsScrollBarCreated) {
        _awardsScrollBarCreated = true;
        for (GUIButton *pButton : pGUIWindow_CurrentMenu->vButtons) {
            if (pButton->msg == UIMSG_InventoryLeftClick) {
                savedInventoryLeftClickButtonRect = pButton->rect;
                pButton->rect = {};
            }
        }
        const bool isMM6 = engine->gameTitle() == GameTitle::MM6;
        const bool isMM8 = engine->gameTitle() == GameTitle::MM8;
        // CreateButton adds a pixel to the size. MM6/MM8 arrow hit boxes are exactly 16x16.
        pBtn_Up = pGUIWindow_CurrentMenu->CreateButton(isMM6 ? Pointi(440, 45) : isMM8 ? mm8AwardsUpPosition : Pointi(438, 46),
                                                       isMM6 || isMM8 ? Sizei(15, 15) : ui_ar_up_up->size(),
                                                       BUTTON_TYPE_NORMAL, 0, UIMSG_ClickAwardsUpBtn, 0, INPUT_ACTION_INVALID, "", {{ui_ar_up_up, ui_ar_up_dn}});
        pBtn_Down = pGUIWindow_CurrentMenu->CreateButton(isMM6 ? Pointi(440, 294) : isMM8 ? mm8AwardsDownPosition : Pointi(438, 292),
                                                         isMM6 || isMM8 ? Sizei(15, 15) : ui_ar_dn_up->size(),
                                                         BUTTON_TYPE_NORMAL, 0, UIMSG_ClickAwardsDownBtn, 0, INPUT_ACTION_INVALID, "", {{ui_ar_dn_up, ui_ar_dn_dn}});
        pBtn_Scroll = pGUIWindow_CurrentMenu->CreateButton(isMM8 ? mm8AwardsScrollRect.topLeft() : Pointi(440, 62),
                                                           isMM8 ? Sizei(mm8AwardsScrollRect.w - 1, mm8AwardsScrollRect.h - 1) :
                                                           isMM6 ? Sizei(15, 231) : Sizei(16, 232), BUTTON_TYPE_NORMAL, 0,
                                                           UIMSG_ClickAwardScrollBar, 0, INPUT_ACTION_INVALID, "");
    }
}

void GUIWindow_CharacterRecord::Update() {
    for (auto *button : vButtons) {
        if (button->id == "MM8Inspect_BioUp")
            button->rect = _inspectionTab == 1 ? Recti(mm8AwardsUpPosition, Sizei(16, 16)) : Recti();
        if (button->id == "MM8Inspect_BioDown")
            button->rect = _inspectionTab == 1 ? Recti(mm8AwardsDownPosition, Sizei(16, 16)) : Recti();
    }
    auto *player = displayedCharacter();
    if (!player) {
        if (isMM8Inspection()) {
            render->FillRect({0, 23, 640, 344}, Color(24, 29, 27));
            Recti popup(115, 120, 410, 120);
            DrawMessageBox(popup, "This recruit view is no longer current. Press Escape to return to the Inn.");
        }
        return;
    }
    if (isMM8Inspection() && _inspectionTab == 2) {
        drawMM8SpellbookInspection(*player);
        return;
    }
    updateMM8DismissButton();
    const bool isMM6 = engine->gameTitle() == GameTitle::MM6;

    if (isMM6)
        drawMM6CharacterScreenUnderlay();

    if (_inspectionTab == 1) {
        drawInspectionBiography();
    } else {
        switch (current_character_screen_window) {
            case WINDOW_CHARACTER_STATS: {
                CharacterUI_ReleaseButtons();
                releaseAwardsScrollBar();
                if (isMM6) {
                    drawMM6StatsTab(this, player);
                } else {
                    CharacterUI_StatsTab_Draw(player);
                    if (engine->gameTitle() != GameTitle::MM8)
                        render->DrawQuad2D(assets->getIcon("ib-cd1-d"), pCharacterScreen_StatsBtn->rect.topLeft());
                }
                break;
            }
            case WINDOW_CHARACTER_SKILLS: {
                if (dword_507CC0_activ_ch != displayedCharacterId() || _skillRows != skillTabRows(*player)) {
                    CharacterUI_ReleaseButtons();
                    CharacterUI_SkillsTab_CreateButtons();
                }
                releaseAwardsScrollBar();
                if (Skill hovered = hoveredSkill(this); isMM6 && hovered != SKILL_INVALID)
                    _focusedSkill = hovered;
                CharacterUI_SkillsTab_Draw(player);
                if (!isMM6 && engine->gameTitle() != GameTitle::MM8)
                    render->DrawQuad2D(assets->getIcon("ib-cd2-d"), pCharacterScreen_SkillsBtn->rect.topLeft());
                break;
            }
            case WINDOW_CHARACTER_AWARDS: {
                CharacterUI_ReleaseButtons();
                createAwardsScrollBar();
                CharacterUI_AwardsTab_Draw(player);
                if (!isMM6 && engine->gameTitle() != GameTitle::MM8)
                    render->DrawQuad2D(assets->getIcon("ib-cd4-d"), pCharacterScreen_AwardsBtn->rect.topLeft());
                break;
            }
            case WINDOW_CHARACTER_INVENTORY: {
                CharacterUI_ReleaseButtons();
                releaseAwardsScrollBar();
                CharacterUI_InventoryTab_Draw(player, false);
                if (!isMM6 && engine->gameTitle() != GameTitle::MM8)
                    render->DrawQuad2D(assets->getIcon("ib-cd3-d"), pCharacterScreen_InventoryBtn->rect.topLeft());
                break;
            }
            default:
                assert(false);
                break;
        }
    }

    if (isMM6)
        drawMM6CharacterScreenActiveTab(current_character_screen_window);
    else if (engine->gameTitle() == GameTitle::MM8)
        drawMM8CharacterScreenButtons();

    if (bRingsShownInCharScreen)
        CharacterUI_DrawPaperdollWithRingOverlay(player);
    else
        CharacterUI_DrawPaperdoll(player);

    if (isMM6)
        drawMM6CharacterScreenBorders();
    if (_dismissButton)
        render->DrawQuad2D(_dismissButton->vTextures[0], _dismissButton->rect.topLeft());
    if (isMM8Inspection()) {
        DrawTextInRect(assets->pFontSmallnum.get(), {483, 372}, colorTable.White, player->name, 150, 0);
        DrawTextInRect(assets->pFontSmallnum.get(), {483, 466}, colorTable.White, "View only", 150, 0);
        for (GUIButton *button : vButtons)
            if (button->msg == UIMSG_MM8InspectControl && (button->msg_param & 0xff) < 2) {
                render->FillRect(button->rect, Color(70, 81, 73));
                render->FillRect(Recti(button->rect.x + 1, button->rect.y + 1, button->rect.w - 2, button->rect.h - 2), Color(24, 29, 27));
                button->DrawLabel(button->label, assets->pFontArrus.get(), colorTable.White);
            }
    }
}

void GUIWindow_CharacterRecord::ShowStatsTab() {
    _inspectionTab = 0;
    current_character_screen_window = WINDOW_CHARACTER_STATS;
    CharacterUI_ReleaseButtons();
    releaseAwardsScrollBar();
    new OnButtonClick3(WINDOW_CHARACTER_STATS,
        pCharacterScreen_StatsBtn->rect.topLeft(), {0, 0}, pCharacterScreen_StatsBtn);
}

void GUIWindow_CharacterRecord::ShowSkillsTab() {
    _inspectionTab = 0;
    current_character_screen_window = WINDOW_CHARACTER_SKILLS;
    CharacterUI_ReleaseButtons();
    releaseAwardsScrollBar();
    CharacterUI_SkillsTab_CreateButtons();
    new OnButtonClick3(WINDOW_CHARACTER_SKILLS,
        pCharacterScreen_SkillsBtn->rect.topLeft(), {0, 0}, pCharacterScreen_SkillsBtn);
}

void GUIWindow_CharacterRecord::ShowInventoryTab() {
    _inspectionTab = 0;
    current_character_screen_window = WINDOW_CHARACTER_INVENTORY;
    releaseAwardsScrollBar();
    CharacterUI_ReleaseButtons();
    new OnButtonClick3(WINDOW_CHARACTER_INVENTORY,
        pCharacterScreen_InventoryBtn->rect.topLeft(), {0, 0}, pCharacterScreen_InventoryBtn);
}

void GUIWindow_CharacterRecord::ShowAwardsTab() {
    _inspectionTab = 0;
    releaseAwardsScrollBar();
    CharacterUI_ReleaseButtons();
    createAwardsScrollBar();
    current_character_screen_window = WINDOW_CHARACTER_AWARDS;
    new OnButtonClick3(WINDOW_CHARACTER_AWARDS,
        pCharacterScreen_AwardsBtn->rect.topLeft(), {0, 0}, pCharacterScreen_AwardsBtn);
    fillAwardsData();
}

void GUIWindow_CharacterRecord::ToggleRingsOverlay() {
    int x, y, w, h;

    bRingsShownInCharScreen ^= 1;
    pCharacterScreen_DetalizBtn->Release();
    pCharacterScreen_DollBtn->Release();
    if (engine->gameTitle() == GameTitle::MM8) {
        h = 30;
        w = 30;
        y = 300;
        x = 600;
    } else if (bRingsShownInCharScreen && engine->gameTitle() == GameTitle::MM6) {
        h = 31; // CreateButton adds a pixel, MM6's hit box is 64x32.
        w = 63;
        y = MM6_DETAIL_TOGGLE_POSITION.y;
        x = MM6_DETAIL_TOGGLE_POSITION.x;
    } else if (bRingsShownInCharScreen) {
        h = ui_exit_cancel_button_background->height();
        w = ui_exit_cancel_button_background->width();
        y = 445;
        x = 471;
    } else {
        h = 30;
        w = 30;
        y = 300;
        x = 600;
    }
    pCharacterScreen_DetalizBtn = pGUIWindow_CurrentMenu->CreateButton({x, y}, {w, h}, BUTTON_TYPE_NORMAL, 0,
        UIMSG_ChangeDetaliz, 0, INPUT_ACTION_INVALID, localization->str(LSTR_DETAIL_TOGGLE));
    pCharacterScreen_DollBtn = engine->gameTitle() == GameTitle::MM8 ?
        pGUIWindow_CurrentMenu->CreateButton(mm8PaperdollViewport.topLeft(), {mm8PaperdollViewport.w - 1, mm8PaperdollViewport.h - 1},
            BUTTON_TYPE_NORMAL, 0, UIMSG_ClickPaperdoll, 0) :
        pGUIWindow_CurrentMenu->CreateButton({476, 0}, {164, 345}, BUTTON_TYPE_NORMAL, 0, UIMSG_ClickPaperdoll, 0);
}

std::unique_ptr<TargetedSpellUI> CastSpellInfo::GetCastSpellInInventoryWindow() {
    gameTimer->setPaused(true);
    bRingsShownInCharScreen = 0;
    CharacterUI_LoadPaperdollTextures();
    current_screen_type = SCREEN_CASTING;
    std::unique_ptr<TargetedSpellUI> CS_inventory_window = std::make_unique<GUIWindow_Inventory_CastSpell>(Pointi(0, 0), render->GetRenderDimensions(), this, "");
    const bool isMM6 = engine->gameTitle() == GameTitle::MM6; // MM6's screen has no paperdoll and only the window's Cancel button.
    const bool isMM8 = engine->gameTitle() == GameTitle::MM8;
    if (!isMM6 && !isMM8) {
        pCharacterScreen_ExitBtn = CS_inventory_window->CreateButton({394, 318}, {75, 33}, BUTTON_TYPE_NORMAL, 0,
            UIMSG_ClickExitCharacterWindowBtn, 0, INPUT_ACTION_INVALID, localization->str(LSTR_EXIT_DIALOGUE),
            {{paperdoll_dbrds[2], paperdoll_dbrds[1]}});
    }
    CS_inventory_window->CreateButton({0, 0}, isMM8 ? Sizei(466, 339) : Sizei(476, 345),
        BUTTON_TYPE_NORMAL, 122, UIMSG_InventoryLeftClick, 0);
    if (isMM8) {
        pCharacterScreen_DollBtn = CS_inventory_window->CreateButton(mm8PaperdollViewport.topLeft(),
            {mm8PaperdollViewport.w - 1, mm8PaperdollViewport.h - 1}, BUTTON_TYPE_NORMAL, 0, UIMSG_ClickPaperdoll, 0);
    } else if (!isMM6) {
        pCharacterScreen_DollBtn = CS_inventory_window->CreateButton({476, 0}, {164, 345}, BUTTON_TYPE_NORMAL, 0, UIMSG_ClickPaperdoll, 0);
    }

    CS_inventory_window->CreateCharacterButtons();

    return CS_inventory_window;
}

static int drawSkillTable(Character *player, int x, int y, std::span<const Skill> skill_list,
                          int right_margin, std::string_view skill_group_name, Skill focusedSkill) {
    int y_offset = y;
    Pointi pt = mouse->position();
    const bool isMM8 = engine->gameTitle() == GameTitle::MM8;
    const auto *record = dynamic_cast<GUIWindow_CharacterRecord *>(pGUIWindow_CurrentMenu.get());
    const bool inspection = record && record->isMM8Inspection();
    const int headerX = isMM8 ? (x == 24 ? 16 : 241) : x;
    const int headerMargin = isMM8 ? (x == 24 ? 408 : 185) : right_margin;

    auto str = fmt::format("{}\r{:03}{}", skill_group_name, headerMargin, localization->str(LSTR_LEVEL));
    GUIWindow::DrawText(assets->pFontArrus.get(), {headerX, y}, ui_character_header_text_color, str, pGUIWindow_CurrentMenu->frameRect);

    int num_skills_drawn = 0;
    for (Skill skill : skill_list) {
        for (size_t j = 0; j < pGUIWindow_CurrentMenu->vButtons.size(); ++j) {
            GUIButton *button = pGUIWindow_CurrentMenu->GetControl(j);
            if ((short)(button->uData) >= 0) {
                continue;  // skips an of the stats skills innv awards buttons
            }

            if (static_cast<Skill>(button->uData & 0x7FFF) != skill) {
                continue;  // skips buttons that dont match skill
            }

            ++num_skills_drawn;
            y_offset = button->rect.y;

            const CombinedSkillValue trained = player->getSkillValue(skill);
            const bool ringEffect = arcomage::applySkillEffects(*player, skill, trained) != trained;
            const CombinedSkillValue displayed = ringEffect ? player->getActualSkillValue(skill) : trained;
            const int invested = player->getSkillValue(skill).level();
            const int cap = engine->gameTitle() == GameTitle::MM8 ? mm8SkillPurchaseLimit(skill) : skills_max_level[skill];
            int skill_level = displayed.level();

            Color skill_color = colorTable.White;
            Color skill_mastery_color;
            if (!inspection && invested > 0 && player->uSkillPoints > invested && cap != 1 &&
                (engine->gameTitle() != GameTitle::MM8 || invested < cap)) {
                skill_color = ui_character_skill_upgradeable_color;
            }

            if (!inspection && (engine->gameTitle() == GameTitle::MM6 ? skill == focusedSkill : button->Contains(pt))) {
                if (invested > 0 && player->uSkillPoints > invested && cap > invested && cap != 1) {
                    skill_mastery_color = ui_character_bonus_text_color;
                } else {
                    skill_mastery_color = ui_character_skill_default_color;
                }
                skill_color = skill_mastery_color;
            }

            Mastery skill_mastery = displayed.mastery();
            if (isMM8) {
                if (skill_mastery_color == Color())
                    skill_mastery_color = ui_character_header_text_color;
                std::string label = localization->skillName(skill);
                if (skill_mastery > MASTERY_NOVICE)
                    label += fmt::format(" {::}{}", skill_mastery_color.tag(), localization->masteryName(skill_mastery));
                auto *font = assets->pFontLucida.get();
                if (font->GetLineWidth(label) > 163) {
                    int fittedWidth = 0;
                    label.resize(font->GetTextLenLimitedByWidth(label, 163, fittedWidth));
                }
                GUIWindow::DrawText(font, {x, button->rect.y}, skill_color, label, pGUIWindow_CurrentMenu->frameRect);
                const std::string rank = std::to_string(skill_level);
                // Native rank labels occupy 30px fields at x188 and x409, independently of group headings.
                const int rankRight = x == 24 ? 218 : 439;
                GUIWindow::DrawText(font, {rankRight - font->GetLineWidth(rank), button->rect.y}, skill_color,
                    rank, pGUIWindow_CurrentMenu->frameRect);
                continue;
            }
            if (skill_mastery == MASTERY_NOVICE) {
                std::string Strsk;
                if (cap == 1) { // Non-investable skill
                    Strsk = fmt::format("{}\r{:03}-", localization->skillName(skill), right_margin);
                } else {
                    Strsk = fmt::format("{}\r{:03}{}", localization->skillName(skill), right_margin, skill_level);
                }
                GUIWindow::DrawText(assets->pFontLucida.get(), {x, button->rect.y}, skill_color, Strsk, pGUIWindow_CurrentMenu->frameRect);
            } else {
                std::string skill_level_str = skill_mastery == MASTERY_NOVICE ? "" : localization->masteryName(skill_mastery);

                if (skill_mastery_color == Color()) {
                    skill_mastery_color = ui_character_header_text_color;
                }

                auto Strsk = fmt::format("{} {::}{}{::}\r{:03}{}",
                        localization->skillName(skill), skill_mastery_color.tag(), skill_level_str, skill_color.tag(), right_margin, skill_level);
                GUIWindow::DrawText(assets->pFontLucida.get(), {x, button->rect.y}, skill_color, Strsk, pGUIWindow_CurrentMenu->frameRect);
            }
        }
    }

    if (!num_skills_drawn) {
        y_offset += assets->pFontLucida->GetHeight() - 3;
        GUIWindow::DrawText(assets->pFontLucida.get(), {x, y_offset}, colorTable.White, localization->str(LSTR_NONE), pGUIWindow_CurrentMenu->frameRect);
    }

    return y_offset;
}

//----- (00419719) --------------------------------------------------------
void GUIWindow_CharacterRecord::CharacterUI_SkillsTab_Draw(Character *player) {
    const bool isMM6 = engine->gameTitle() == GameTitle::MM6;
    const bool isMM8 = engine->gameTitle() == GameTitle::MM8;
    render->DrawQuad2D(ui_character_skills_background, isMM6 ? MM6_CHARACTER_TAB_BACKGROUND_POSITION :
        isMM8 ? mm8CharacterPanelPosition : Pointi(8, 8));
    const int groupGap = 2 * assets->pFontLucida->GetHeight() - (isMM6 ? 6 : 10);

    auto str = fmt::format(
        "{} {::}{}\f00000\r177{}: {::}{}\f00000",  // ^Pv[]
                     localization->str(LSTR_SKILLS_FOR),
                     ui_character_header_text_color.tag(), player->name,
                     localization->str(LSTR_SKILL_POINTS),
                     player->uSkillPoints ? ui_character_bonus_text_color.tag()
                                          : ui_character_default_text_color.tag(),
                     player->uSkillPoints);
    if (isMM8) {
        GUIWindow::DrawText(assets->pFontArrus.get(), mm8SkillsHeaderPosition, colorTable.White,
            localization->str(LSTR_SKILLS_FOR), frameRect);
        DrawTextInRect(assets->pFontArrus.get(), {106, 34}, ui_character_header_text_color, player->name, 220, 0);
        GUIWindow::DrawText(assets->pFontArrus.get(), mm8SkillsHeaderPosition, colorTable.White,
            fmt::format("\r190{}: {::}{}", localization->str(LSTR_SKILL_POINTS),
                player->uSkillPoints ? ui_character_bonus_text_color.tag() : ui_character_default_text_color.tag(), player->uSkillPoints), frameRect);
    } else {
        GUIWindow::DrawText(assets->pFontArrus.get(), {24, 18}, colorTable.White, str, pGUIWindow_CurrentMenu->frameRect);
    }

    int y = 2 * assets->pFontLucida->GetHeight() + (isMM8 ? 28 : 13);
    y = drawSkillTable(player, 24, y, characterSkillGroup(engine->gameTitle(), CharacterSkillGroup::Weapons), 400, localization->str(LSTR_WEAPONS), _focusedSkill);

    y += groupGap;
    drawSkillTable(player, 24, y, characterSkillGroup(engine->gameTitle(), CharacterSkillGroup::Magic), 400, localization->str(LSTR_MAGIC), _focusedSkill);

    y = 2 * assets->pFontLucida->GetHeight() + (isMM8 ? 28 : 13);
    y = drawSkillTable(player, isMM8 ? 246 : 248, y, characterSkillGroup(engine->gameTitle(), CharacterSkillGroup::Armor), 177, localization->str(LSTR_ARMOR), _focusedSkill);

    y += groupGap;
    y = drawSkillTable(player, isMM8 ? 246 : 248, y, characterSkillGroup(engine->gameTitle(), CharacterSkillGroup::Misc), 177, localization->str(LSTR_MISC), _focusedSkill);
}

std::string GUIWindow_CharacterRecord::getAchievedAwardsString(int idx) {
    std::string str;

    if (engine->gameTitle() == GameTitle::MM8) {
        const std::string &text = pAwards[_achievedAwardsList[idx]].pText;
        int counter;
        // MM8-Rel.exe 0x41A7FB uses native award IDs for these party counters.
        switch (std::to_underlying(_achievedAwardsList[idx])) {
        case 36: counter = pParty->uNumArcomageWins; break;
        case 37: counter = pParty->uNumArcomageLoses; break;
        case 43: counter = pParty->uNumDeaths; break;
        case 44: counter = pParty->uNumBountiesCollected; break;
        case 45: counter = pParty->uNumPrisonTerms; break;
        case 46: counter = pParty->uNumArenaWins[ARENA_LEVEL_PAGE]; break;
        case 47: counter = pParty->uNumArenaWins[ARENA_LEVEL_SQUIRE]; break;
        case 48: counter = pParty->uNumArenaWins[ARENA_LEVEL_KNIGHT]; break;
        case 49: counter = pParty->uNumArenaWins[ARENA_LEVEL_LORD]; break;
        default: return text;
        }
        return counter == -1 ? text : fmt::sprintf(text, counter);
    }

    // Only the mapped native MM6 Arena counters use formatted award rows.
    if (engine->gameTitle() == GameTitle::MM6) {
        const int award = std::to_underlying(_achievedAwardsList[idx]);
        const std::string &text = pAwards[_achievedAwardsList[idx]].pText;
        if (mm6::isArenaAward(_achievedAwardsList[idx]))
            return fmt::sprintf(text, pParty->uNumArenaWins[static_cast<ArenaLevel>(award - 83)]);
        return canRenderAwardText(GameTitle::MM6, text) ? text : str;
    }

    // TODO(captainurist): fmt can throw
    switch (_achievedAwardsList[idx]) {
    case AWARD_ARENA_PAGE_WINS:
        str = fmt::sprintf(pAwards[_achievedAwardsList[idx]].pText, pParty->uNumArenaWins[ARENA_LEVEL_PAGE]);
        break;
    case AWARD_ARENA_SQUIRE_WINS:
        str = fmt::sprintf(pAwards[_achievedAwardsList[idx]].pText, pParty->uNumArenaWins[ARENA_LEVEL_SQUIRE]);
        break;
    case AWARD_ARENA_KNIGHT_WINS:
        str = fmt::sprintf(pAwards[_achievedAwardsList[idx]].pText, pParty->uNumArenaWins[ARENA_LEVEL_KNIGHT]);
        break;
    case AWARD_ARENA_LORD_WINS:
        str = fmt::sprintf(pAwards[_achievedAwardsList[idx]].pText, pParty->uNumArenaWins[ARENA_LEVEL_LORD]);
        break;
    case AWARD_ARCOMAGE_WINS:
        str = fmt::sprintf(pAwards[_achievedAwardsList[idx]].pText, pParty->uNumArcomageWins);
        break;
    case AWARD_ARCOMAGE_LOSES:
        str = fmt::sprintf(pAwards[_achievedAwardsList[idx]].pText, pParty->uNumArcomageLoses);
        break;
    case AWARD_DEATHS:
        str = fmt::sprintf(pAwards[_achievedAwardsList[idx]].pText, pParty->uNumDeaths);
        break;
    case AWARD_BOUNTIES_COLLECTED:
        str = fmt::sprintf(pAwards[_achievedAwardsList[idx]].pText, pParty->uNumBountiesCollected);
        break;
    case AWARD_FINE:
        str = fmt::sprintf(pAwards[_achievedAwardsList[idx]].pText, pParty->uFine);
        break;
    case AWARD_PRISON_TERMS:
        str = fmt::sprintf(pAwards[_achievedAwardsList[idx]].pText, pParty->uNumPrisonTerms);
        break;
    default:
        break;
    }

    if (str.empty()) {
        str = std::string(pAwards[_achievedAwardsList[idx]].pText);
    }

    return str;
}

void GUIWindow_CharacterRecord::clickAwardsUp() {
    if (_startAwardElem) {
        _startAwardElem--;
    }
}

void GUIWindow_CharacterRecord::clickAwardsDown() {
    if (!_awardLimitReached) {
        _startAwardElem++;
    }
}

void GUIWindow_CharacterRecord::clickAwardsScroll(int yPos) {
    if (!_scrollableAwardSteps) {
        return;
    }

    if (engine->gameTitle() == GameTitle::MM8) {
        const int top = std::max(pBtn_Scroll->rect.y, pBtn_Up->rect.y + pBtn_Up->rect.h);
        const int bottom = std::min(pBtn_Scroll->rect.y + pBtn_Scroll->rect.h - 1, pBtn_Down->rect.y - 1);
        const float position = float(yPos - top) / (bottom - top);
        _startAwardElem = std::clamp(int(std::round(position * _scrollableAwardSteps)), 0, _scrollableAwardSteps);
        return;
    }

    int segmentHeight = pBtn_Scroll->rect.h / _scrollableAwardSteps;

    _startAwardElem = std::clamp((int)std::round((float)(yPos - pBtn_Scroll->rect.y) / segmentHeight), 0, _scrollableAwardSteps);
}

void GUIWindow_CharacterRecord::CharacterUI_AwardsTab_Draw(Character *player) {
    const bool isMM8 = engine->gameTitle() == GameTitle::MM8;
    Recti window = isMM8 ? mm8AwardsTextRect : Recti(12, 48, 424, 290);
    int stopPos = 0;

    const bool isMM6 = engine->gameTitle() == GameTitle::MM6;
    render->DrawQuad2D(ui_character_awards_background, isMM6 ? MM6_CHARACTER_TAB_BACKGROUND_POSITION :
        isMM8 ? mm8CharacterPanelPosition : Pointi(8, 8));

    std::string str = fmt::format("{} {::}{}\f00000", localization->str(LSTR_AWARDS_FOR),
                                  ui_character_header_text_color.tag(), isMM8 ? player->name : NameAndTitle(*player));

    if (isMM8)
        DrawTextInRect(assets->pFontArrus.get(), mm8AwardsHeaderPosition, colorTable.White, str, 420, 0);
    else
        GUIWindow::DrawText(assets->pFontArrus.get(), {24, 18}, colorTable.White, str, pGUIWindow_CurrentMenu->frameRect);


    if (_awardsCharacterId != displayedCharacterId()) {
        fillAwardsData();
    }

    int currentlyDisplayedElems = 0;
    for (int i = _startAwardElem; i < _achievedAwardsList.size(); ++i) {
        std::string str = getAchievedAwardsString(i);

        GUIWindow::DrawText(assets->pFontArrus.get(), {0, 0}, ui_character_award_color[pAwards[_achievedAwardsList[i]].uPriority % 6], str, window);
        window.y += assets->pFontArrus->CalcTextHeight(str, window.w, 0) + (isMM6 ? MM6_AWARD_SPACING : isMM8 ? 4 : 8);
        currentlyDisplayedElems++;
        if (window.y > window.h) {
            break;
        }
    }

    _awardLimitReached = (_startAwardElem + currentlyDisplayedElems) == _achievedAwardsList.size();

    if (_startAwardElem) {
        if (!_awardLimitReached) {
            stopPos = (float(_startAwardElem) / _scrollableAwardSteps) * 211.0f;
        } else {
            stopPos = 211;
        }
    }
    if (isMM6 || isMM8) { // These award frames have no embedded arrows or scroll position marker.
        render->DrawQuad2D(ui_ar_up_up, pBtn_Up->rect.topLeft());
        render->DrawQuad2D(ui_ar_dn_up, pBtn_Down->rect.topLeft());
    } else if (scrollstop) {
        render->DrawQuad2D(scrollstop, {439, 65 + stopPos});
    }
}

//----- (0041A2C1) --------------------------------------------------------
int GetSizeInInventorySlots(int uNumPixels) {
    if (uNumPixels < 14)
        uNumPixels = 14;

    return ((uNumPixels - 14) >> 5) + 1;
}

//----- (0041A556) --------------------------------------------------------
void draw_leather() {
    render->DrawQuad2D(ui_leather_mm7, {8, 8});
}

// Native MM8 Minotaur body and fitted armor positions, from the pinned MMExtension PaperDol.txt reference.
static void drawMinotaurPaperdoll(Character *player) {
    const Pointi origin(467, 0);
    const bool isMM6 = engine->gameTitle() == GameTitle::MM6;
    const bool fitScene = isMM6 || engine->gameTitle() == GameTitle::MM7;
    auto scenePoint = [&](Pointi point) { return fitScene ? minotaur::fittedPaperdollPoint(point) : point; };
    auto sceneImage = [&](GraphicsImage *image) {
        return fitScene ? assets->getIcon(fmt::format("{}{}", minotaur::fittedIconPrefix, image->name())) : image;
    };
    const int face = isMM6 || player->uCurrentFace >= 25 ? player->uCurrentFace :
        (player->uPrevFace >= 25 ? player->uPrevFace : 25);
    const int nativeFace = 21 + face - (isMM6 ? mm6::kNativePortraitFaceCount : 25);
    auto part = [&](std::string_view suffix, Pointi offset) {
        render->DrawQuad2D(sceneImage(assets->getIcon(fmt::format("mm8-minotaur/pc{}{}", nativeFace, suffix))),
                          scenePoint(origin + offset));
    };
    auto drawItem = [&](InventoryEntry entry, Pointi position, GraphicsImage *image = nullptr) {
        if (!entry)
            return;
        if (!image) {
            const auto art = minotaur::itemArt(engine->gameTitle(), entry->itemId);
            image = assets->getIcon(art ? art->iconName : entry->GetIconName());
        }
        image = sceneImage(image);
        position = scenePoint(position);
        CharacterUI_DrawItem(position.x, position.y, entry.get(), entry.index(), image, !bRingsShownInCharScreen);
    };
    const InventoryEntry main = player->inventory.entry(ITEM_SLOT_MAIN_HAND);
    const InventoryEntry off = player->inventory.entry(ITEM_SLOT_OFF_HAND);
    const bool twoHands = main && (main->type() == ITEM_TYPE_TWO_HANDED || main->skill() == SKILL_SPEAR && !off);
    auto model = [&](InventoryEntry entry) {
        return entry ? minotaur::itemArt(engine->gameTitle(), entry->itemId) : std::nullopt;
    };
    if (InventoryEntry bow = player->inventory.entry(ITEM_SLOT_BOW)) {
        const auto art = model(bow);
        const Pointi anchor = art ? art->paperdollAnchorOffset : pItemTable->items[bow->itemId].paperdollAnchorOffset;
        drawItem(bow, origin + Pointi(48, 117) - anchor, art ? assets->getIcon(art->iconName) : nullptr);
    }
    struct Cloak { Pointi back; Pointi collar; };
    static constexpr std::array<Cloak, 5> cloakArt = {{{{40, 120}, {68, 120}}, {{40, 119}, {64, 116}},
        {{40, 115}, {65, 113}}, {{40, 119}, {65, 114}}, {{40, 123}, {48, 104}}}};
    const InventoryEntry cloak = player->inventory.entry(ITEM_SLOT_CLOAK);
    const auto cloakModel = model(cloak);
    int cloakIndex = -1;
    if (cloak) {
        cloakIndex = cloakModel ? cloakModel->fittedIndex : std::clamp(valueOr(paperdoll_cloak_indexByType, cloak->itemId, 0), 0, 4);
        drawItem(cloak, origin + (cloakModel ? cloakModel->bodyOffset : cloakArt[cloakIndex].back),
                 assets->getIcon(cloakModel ? cloakModel->backImage : fmt::format("mm8-minotaur/item{}v1a", 122 + cloakIndex)));
    }
    part("bod", nativeFace == 21 ? Pointi(47, 67) : Pointi(48, 54));
    if (off)
        part("lhu", {122, 162});
    else
        part(twoHands ? "lho" : "lhd", twoHands ? Pointi(119, 161) : Pointi(122, 162));

    struct Armor { std::string_view source; int image; Pointi offset; };
    static constexpr std::array<Armor, 13> armorArt = {{
        {"lr1icon", 84, {44, 108}}, {"lr2icon", 85, {45, 111}}, {"lr3icon", 86, {40, 101}},
        {"lr4icon", 87, {29, 107}}, {"lr5icon", 88, {38, 103}},
        {"chn1icon", 89, {46, 111}}, {"chn2icon", 90, {45, 116}}, {"chn3icon", 91, {46, 107}},
        {"chn4icon", 92, {36, 100}}, {"chn5icon", 93, {28, 105}},
        {"pl1icon", 94, {41, 115}}, {"pl2icon", 95, {39, 109}}, {"pl3icon", 96, {34, 109}},
    }};
    if (InventoryEntry armor = player->inventory.entry(ITEM_SLOT_ARMOUR)) {
        const auto fitted = model(armor);
        int index = fitted ? fitted->fittedIndex : -1;
        if (!fitted && isMM6) {
            const auto art = std::ranges::find(armorArt, armor->GetIconName(), &Armor::source);
            if (art != armorArt.end())
                index = static_cast<int>(art - armorArt.begin());
        } else if (!fitted) {
            index = valueOr(paperdoll_armor_indexByType, armor->itemId, -1);
            if (index >= 13) {
                static constexpr std::array<int, 4> artifactFits = {4, 12, 12, 7};
                index = artifactFits.at(index - 13);
            }
        }
        if (fitted) {
            drawItem(armor, origin + fitted->bodyOffset, assets->getIcon(fitted->bodyImage));
        } else if (index >= 0) {
            const Armor &art = armorArt.at(index);
            drawItem(armor, origin + art.offset, assets->getIcon(fmt::format("mm8-minotaur/item{:03}v3", art.image)));
        }
    }
    if (cloak) {
        drawItem(cloak, origin + (cloakModel ? cloakModel->collarOffset : cloakArt[cloakIndex].collar),
                 assets->getIcon(cloakModel ? cloakModel->collarImage : fmt::format("mm8-minotaur/item{}v1b", 122 + cloakIndex)));
        if (cloakModel && !cloakModel->collarExtraImage.empty())
            drawItem(cloak, origin + cloakModel->collarOffset, assets->getIcon(cloakModel->collarExtraImage));
        else if (!cloakModel && cloakIndex == 4)
            drawItem(cloak, origin + cloakArt[cloakIndex].collar, assets->getIcon("mm8-minotaur/item126v1c"));
    }
    const InventoryEntry belt = player->inventory.entry(ITEM_SLOT_BELT);
    if (belt) {
        static constexpr std::array<Pointi, 5> offsets = {{{55, 194}, {57, 194}, {54, 193}, {58, 190}, {58, 198}}};
        const auto fitted = model(belt);
        const int index = fitted ? fitted->fittedIndex : std::clamp(valueOr(paperdoll_belt_indexByType, belt->itemId, 0), 0, 4);
        drawItem(belt, origin + (fitted ? fitted->bodyOffset : offsets[index]),
            assets->getIcon(fitted ? fitted->bodyImage : fmt::format("mm8-minotaur/item{}v1", 117 + index)));
    }
    part(main ? "rhu" : "rhd", main ? Pointi(12, 166) : Pointi(14, 168));
    // Use each native MM8 grip anchor; retain original anchors only for families without an MM8 model.
    if (main) {
        const auto art = model(main);
        const Pointi anchor = art ? art->paperdollAnchorOffset : pItemTable->items[main->itemId].paperdollAnchorOffset;
        GraphicsImage *image = art ? assets->getIcon(art->iconName) :
            !isMM6 && main->itemId == ITEM_BLASTER ? assets->getIcon("item64v1") : nullptr;
        drawItem(main, isMM6 && !art ? anchor + Pointi(-26, 22) : origin + Pointi(20, 182) - anchor, image);
        part("rhb", {12, 170});
    }
    if (off) {
        const auto art = model(off);
        const Pointi original = art ? art->paperdollAnchorOffset : pItemTable->items[off->itemId].paperdollAnchorOffset;
        const Pointi position = off->isShield() ? original : mm6::paperdollOffhandPosition(off->GetIconName(), original);
        if (isMM6 && !art) {
            drawItem(off, position + Pointi(-8, 46));
        } else {
            // Native MM8's ExtraHand transform is (x, y) -> (-y, x), with the image rotated counterclockwise.
            GraphicsImage *image = assets->getIcon(art ? "minotaur-offhand/" + art->iconName :
                fmt::format("mm7-minotaur-offhand/{}", off->GetIconName()));
            const Pointi anchor(original.y, image->height() - 1 - original.x);
            drawItem(off, origin + Pointi(145, 232) - anchor, image);
            part("lhu", {122, 162}); // Put the closed fingers over the weapon grip.
        }
    }
    // Slots without a fitted native MM8 layer retain a removable item icon alongside the body.
    int y = 18;
    for (ItemSlot slot : {ITEM_SLOT_HELMET, ITEM_SLOT_BOOTS, ITEM_SLOT_BELT, ITEM_SLOT_CLOAK, ITEM_SLOT_BOW}) {
        if (slot == ITEM_SLOT_BELT || slot == ITEM_SLOT_CLOAK || slot == ITEM_SLOT_BOW)
            continue;
        if (InventoryEntry entry = player->inventory.entry(slot)) {
            drawItem(entry, {469, y});
            y += 56;
        }
    }
}

//----- (0043CC7C) --------------------------------------------------------
void CharacterUI_DrawPaperdoll(Character *player, std::optional<bool> mm8RingsOverride) {
    if (engine->gameTitle() == GameTitle::MM8) {
        const bool rings = mm8RingsOverride.value_or(bRingsShownInCharScreen);
        equipmentHitMap.clear();
        if (const auto *registered = prepareMM8AppearancePaperdoll(*player, rings)) {
            if (auto *record = dynamic_cast<GUIWindow_CharacterRecord *>(pGUIWindow_CurrentMenu.get()))
                for (GUIButton *button : record->vButtons)
                    if (button->msg == UIMSG_ChangeDetaliz)
                        button->rect = registered->supportsJewelry ? Recti(600, 300, 30, 30) : Recti();
            render->SetUIClipRect(mm8PaperdollViewport);
            render->FillRect(mm8PaperdollViewport, Color(24, 29, 27));
            for (const auto &layer : registered->layers) {
                const Pointi position = mm8PaperdollViewport.topLeft() + layer.position;
                if (layer.inventoryIndex >= 0) {
                    auto entry = player->inventory.entry(layer.inventoryIndex);
                    // Registered picking borrows the cache's exact projected pixels, never global hit-map pointers.
                    CharacterUI_DrawItem(position.x, position.y, entry.get(), entry.index(), layer.image, false);
                } else {
                    render->DrawQuad2D(layer.image, position);
                }
            }
            if (registered->supportsJewelry)
                render->DrawQuad2D(assets->getIcon("magnif-b"), {603, 299});
            render->ResetUIClipRect();
            return;
        }
        const bool unavailable = !mm8PaperdollFaces().at(player->uCurrentFace).suppliedBody;
        const auto layers = makeMM8PaperdollLayers(*player, rings);
        render->SetUIClipRect(mm8PaperdollViewport);
        // Inventory casting can outlive the last character record and its global button pointer.
        if (auto *record = dynamic_cast<GUIWindow_CharacterRecord *>(pGUIWindow_CurrentMenu.get()))
            for (GUIButton *button : record->vButtons)
                if (button->msg == UIMSG_ChangeDetaliz)
                    button->rect = unavailable ? Recti() : Recti(600, 300, 30, 30);
        if (unavailable) {
            render->FillRect({467, 23, 173, 378}, Color(24, 29, 27));
            render->FillRect({470, 26, 167, 372}, Color(47, 54, 50));
        }
        for (const MM8PaperdollLayer &layer : layers) {
            GraphicsImage *image = assets->getMM8PaperdollIcon(layer.image, layer.rotateOffhand,
                unavailable && layer.inventoryIndex >= 0);
            Pointi position = layer.position;
            if (layer.rotateOffhand)
                position.y -= image->height(); // Native rotation uses the unrotated lower-left origin.
            if (layer.centered) {
                if (!unavailable && engine->config->gameplay.FixMM8NativePaperdoll.value())
                    position += Pointi((46 - image->width()) / 2, (80 - image->height()) / 2) - Pointi(23, 40);
                else
                    position -= Pointi(image->width() / 2, image->height() / 2);
            }
            if (unavailable) {
                render->FillRect(Recti(layer.position - Pointi(18, 18), Sizei(36, 36)), Color(91, 105, 91));
                render->FillRect(Recti(layer.position - Pointi(16, 16), Sizei(32, 32)), Color(28, 35, 32));
            }
            if (layer.inventoryIndex >= 0) {
                InventoryEntry entry = player->inventory.entry(layer.inventoryIndex);
                CharacterUI_DrawItem(position.x, position.y, entry.get(), entry.index(), image, !layer.rectangularHit);
                if (layer.rectangularHit)
                    equipmentHitMap.addRect(unavailable ? Recti(layer.position - Pointi(16, 16), Sizei(32, 32)) :
                        Recti(position, image->size()), entry.index());
            } else {
                render->DrawQuad2D(image, position);
            }
        }
        if (unavailable) {
            GUIWindow::DrawText(assets->pFontArrus.get(), {480, 45}, colorTable.White,
                "Paperdoll unavailable", {0, 0, 640, 480});
            GUIWindow::DrawText(assets->pFontSmallnum.get(), {480, 310}, colorTable.White,
                "Click equipped items\nto remove them.", {0, 0, 640, 480});
        }
        render->ResetUIClipRect();
        return;
    }
    int index;
    int item_X;
    int item_Y;

    const bool isMM6 = engine->gameTitle() == GameTitle::MM6;
    bool isDwarf = player->GetRace() == RACE_DWARF;
    BodyType bodyType = isMM6 ?
        (mm6::isFemininePortraitFace(player->uCurrentFace) ? BODY_TYPE_HUMAN_FEMALE : BODY_TYPE_HUMAN_MALE) :
        player->bodyType();
    const auto mm6Art = isMM6 ? mm6::paperdollBaseArt(player->uCurrentFace) : std::nullopt;
    const bool isMinotaur = isMM6 ? mm6::isMinotaurPortraitFace(player->uCurrentFace) : player->GetRace() == RACE_MINOTAUR;
    if (isMM6 && !mm6Art && !isMinotaur)
        return;

    int uPlayerID = pParty->getCharacterIdInParty(player);

    equipmentHitMap.clear();
    render->ResetUIClipRect();
    render->DrawQuad2D(ui_character_inventory_paperdoll_background, {467, 0});

    InventoryEntry itemMainHand = player->inventory.entry(ITEM_SLOT_MAIN_HAND);
    InventoryEntry itemOffHand = player->inventory.entry(ITEM_SLOT_OFF_HAND);
    bool bTwoHandedGrip = itemMainHand && (itemMainHand->type() == ITEM_TYPE_TWO_HANDED || itemMainHand->skill() == SKILL_SPEAR && !itemOffHand);
    const mm6::PaperdollArmorArt *mm6ArmorArt = nullptr;
    if (isMM6) {
        if (InventoryEntry armor = player->inventory.entry(ITEM_SLOT_ARMOUR))
            mm6ArmorArt = mm6::paperdollArmorArt(armor->GetIconName());
    }

    if (isMinotaur && !player->hasUnderwaterSuitEquipped()) {
        drawMinotaurPaperdoll(player);
    // Aqua-Lung
    } else if (!isMM6 && player->hasUnderwaterSuitEquipped()) {
        // TODO(captainurist): need to also z-draw arms and wrists.
        render->DrawQuad2D(paperdoll_dbods[uPlayerID], {pPaperdoll_BodyX, pPaperdoll_BodyY});
        if (!bRingsShownInCharScreen)
            equipmentHitMap.add({pPaperdoll_BodyX, pPaperdoll_BodyY}, paperdoll_dbods[uPlayerID], player->inventory.entry(ITEM_SLOT_ARMOUR).index());

        // hands aren't in two handed grip pose
        if (!bTwoHandedGrip) {
            item_X = pPaperdoll_BodyX + pPaperdoll_LeftHand[bodyType][0];
            item_Y = pPaperdoll_BodyY + pPaperdoll_LeftHand[bodyType][1];

            render->DrawQuad2D(paperdoll_dlads[uPlayerID], {item_X, item_Y});
        }

        // main hand's item
        if (itemMainHand) {
            item_X = pPaperdoll_BodyX + paperdoll_Weapon[bodyType][1][0] - pItemTable->items[itemMainHand->itemId].paperdollAnchorOffset.x;
            item_Y = pPaperdoll_BodyY + paperdoll_Weapon[bodyType][1][1] - pItemTable->items[itemMainHand->itemId].paperdollAnchorOffset.y;

            GraphicsImage *texture = nullptr;
            if (itemMainHand->itemId == ITEM_BLASTER)
                texture = assets->getIcon("item64v1");

            CharacterUI_DrawItem(item_X, item_Y, itemMainHand.get(), itemMainHand.index(), texture, !bRingsShownInCharScreen);
        }
    } else {
        // bow
        if (InventoryEntry bow = player->inventory.entry(ITEM_SLOT_BOW)) {
            const Pointi position = pItemTable->items[bow->itemId].paperdollAnchorOffset;
            item_X = isMM6 ? position.x : pPaperdoll_BodyX + paperdoll_Weapon[bodyType][2][0] - position.x;
            item_Y = isMM6 ? position.y : pPaperdoll_BodyY + paperdoll_Weapon[bodyType][2][1] - position.y;

            CharacterUI_DrawItem(item_X, item_Y, bow.get(), bow.index(), nullptr, !bRingsShownInCharScreen);
        }

        // cloak
        if (InventoryEntry cloak = player->inventory.entry(ITEM_SLOT_CLOAK)) {
            if (isMM6) {
                const ItemData &data = pItemTable->items[cloak->itemId];
                const std::string_view image = mm6::paperdollCloakImage(data.iconName);
                CharacterUI_DrawItem(data.paperdollAnchorOffset.x, data.paperdollAnchorOffset.y,
                                     cloak.get(), cloak.index(), assets->getIcon(image), !bRingsShownInCharScreen);
            } else {
                index = valueOr(paperdoll_cloak_indexByType, cloak->itemId, -1);
                if (index != -1) {
                    item_X = pPaperdoll_BodyX + paperdoll_Cloak[bodyType][index][0];
                    item_Y = pPaperdoll_BodyY + paperdoll_Cloak[bodyType][index][1];

                    GraphicsImage *texture = paperdoll_cloak_texture[bodyType][index];
                    CharacterUI_DrawItem(item_X, item_Y, cloak.get(), cloak.index(), texture, !bRingsShownInCharScreen);
                }
            }
        }

        // paperdoll
        render->DrawQuad2D(paperdoll_dbods[uPlayerID], isMM6 ?
            Pointi(pPaperdoll_BodyX, pPaperdoll_BodyY) + mm6Art->bodyOffset :
            Pointi(pPaperdoll_BodyX, pPaperdoll_BodyY));

        // MM6 helmet art is behind armor in its paperdoll draw order.
        if (isMM6) {
            if (InventoryEntry helm = player->inventory.entry(ITEM_SLOT_HELMET)) {
                const ItemData &data = pItemTable->items[helm->itemId];
                const std::string_view image = mm6::paperdollEquippedImage(data.iconName, mm6::kPaperdollHelmArt);
                if (!image.empty())
                    CharacterUI_DrawItem(data.paperdollAnchorOffset.x, data.paperdollAnchorOffset.y,
                                         helm.get(), helm.index(), assets->getIcon(image), !bRingsShownInCharScreen);
            }
        }

        // armor
        if (InventoryEntry armor = player->inventory.entry(ITEM_SLOT_ARMOUR); !isMM6 && armor) {
            index = valueOr(paperdoll_armor_indexByType, armor->itemId, -1);
            if (index != -1) {
                item_X = pPaperdoll_BodyX + paperdoll_Armor_Coord[bodyType][index][0];
                item_Y = pPaperdoll_BodyY + paperdoll_Armor_Coord[bodyType][index][1];

                GraphicsImage *texture = paperdoll_armor_texture[bodyType][index][0];
                CharacterUI_DrawItem(item_X, item_Y, armor.get(), armor.index(), texture, !bRingsShownInCharScreen);
            }
        }

        // boots
        if (InventoryEntry boots = player->inventory.entry(ITEM_SLOT_BOOTS)) {
            if (isMM6) {
                const ItemData &data = pItemTable->items[boots->itemId];
                CharacterUI_DrawItem(data.paperdollAnchorOffset.x, data.paperdollAnchorOffset.y,
                                     boots.get(), boots.index(), nullptr, !bRingsShownInCharScreen);
            } else {
                index = valueOr(paperdoll_boots_indexByType, boots->itemId, -1);
                if (index != -1) {
                    item_X = pPaperdoll_BodyX + paperdoll_Boot[bodyType][index][0];
                    item_Y = pPaperdoll_BodyY + paperdoll_Boot[bodyType][index][1];

                    GraphicsImage *texture = nullptr;
                    if (boots->itemId == ITEM_ARTIFACT_HERMES_SANDALS) {
                        texture = paperdoll_flying_feet[player->uCurrentFace];
                    } else {
                        texture = paperdoll_boots_texture[bodyType][index];
                    }

                    CharacterUI_DrawItem(item_X, item_Y, boots.get(), boots.index(), texture, !bRingsShownInCharScreen);
                }
            }
        }

        // MM6 armor has a front body layer drawn over the boots, then a pose-specific arm.
        if (mm6ArmorArt) {
            InventoryEntry armor = player->inventory.entry(ITEM_SLOT_ARMOUR);
            const auto &layer = mm6ArmorArt->body;
            CharacterUI_DrawItem(pPaperdoll_BodyX + layer.offset.x, pPaperdoll_BodyY + layer.offset.y,
                                 armor.get(), armor.index(), assets->getIcon(layer.image), !bRingsShownInCharScreen);
        }

        // MM6 armor arm images are sleeve overlays. Keep the character's complete arm underneath.
        if (isMM6 && !bTwoHandedGrip) {
            const Pointi position = Pointi(pPaperdoll_BodyX, pPaperdoll_BodyY) + mm6Art->arm1Offset;
            render->DrawQuad2D(paperdoll_dlads[uPlayerID], position);
        }

        // offhand depending on grip
        if (!bTwoHandedGrip) {
            if (mm6ArmorArt) {
                const auto &layer = mm6ArmorArt->arm1;
                InventoryEntry armor = player->inventory.entry(ITEM_SLOT_ARMOUR);
                CharacterUI_DrawItem(pPaperdoll_BodyX + layer.offset.x, pPaperdoll_BodyY + layer.offset.y,
                                     armor.get(), armor.index(), assets->getIcon(layer.image), !bRingsShownInCharScreen);
            } else if (!isMM6) {
                item_X = pPaperdoll_BodyX + (isMM6 ? mm6Art->arm1Offset.x : pPaperdoll_LeftHand[bodyType][0]);
                item_Y = pPaperdoll_BodyY + (isMM6 ? mm6Art->arm1Offset.y : pPaperdoll_LeftHand[bodyType][1]);
                render->DrawQuad2D(paperdoll_dlads[uPlayerID], {item_X, item_Y});
            }
        } else {
            if (!isMM6) {
                item_X = pPaperdoll_BodyX + (isMM6 ? mm6Art->arm2Offset.x : pPaperdoll_SecondLeftHand[bodyType][0]);
                item_Y = pPaperdoll_BodyY + (isMM6 ? mm6Art->arm2Offset.y : pPaperdoll_SecondLeftHand[bodyType][1]);
                render->DrawQuad2D(paperdoll_dlaus[uPlayerID], {item_X, item_Y});
            }
        }

        // belt
        if (InventoryEntry belt = player->inventory.entry(ITEM_SLOT_BELT)) {
            if (isMM6) {
                const ItemData &data = pItemTable->items[belt->itemId];
                const std::string_view image = mm6::paperdollEquippedImage(data.iconName, mm6::kPaperdollBeltArt);
                if (!image.empty())
                    CharacterUI_DrawItem(data.paperdollAnchorOffset.x, data.paperdollAnchorOffset.y,
                                         belt.get(), belt.index(), assets->getIcon(image), !bRingsShownInCharScreen);
            } else {
                index = valueOr(paperdoll_belt_indexByType, belt->itemId, -1);
                if (index != -1) {
                    item_X = pPaperdoll_BodyX + paperdoll_Belt[bodyType][index][0];
                    item_Y = pPaperdoll_BodyY + paperdoll_Belt[bodyType][index][1];
                    GraphicsImage *texture = nullptr;
                    if (index == 5) // Titan's Belt has dwarf textures.
                        texture = paperdoll_belt_texture[bodyType][index];
                    else
                        texture = paperdoll_belt_texture[humanBodyType(bodyType)][index];

                    CharacterUI_DrawItem(item_X, item_Y, belt.get(), belt.index(), texture, !bRingsShownInCharScreen);
                }
            }
        }

        // armor's shoulders
        if (InventoryEntry armor = player->inventory.entry(ITEM_SLOT_ARMOUR); !isMM6 && armor) {
            index = valueOr(paperdoll_armor_indexByType, armor->itemId, -1);
            if (index != -1) {
                GraphicsImage *texture = nullptr;
                // Some armors doesn't have sleeves so use normal one for two-handed or none if it also unavailable
                if (bTwoHandedGrip && paperdoll_shoulder_second_coord[bodyType][index][0]) {
                    item_X = pPaperdoll_BodyX + paperdoll_shoulder_second_coord[bodyType][index][0];
                    item_Y = pPaperdoll_BodyY + paperdoll_shoulder_second_coord[bodyType][index][1];

                    texture = paperdoll_armor_texture[bodyType][index][2];
                } else if (paperdoll_shoulder_coord[bodyType][index][0]) {
                    item_X = pPaperdoll_BodyX + paperdoll_shoulder_coord[bodyType][index][0];
                    item_Y = pPaperdoll_BodyY + paperdoll_shoulder_coord[bodyType][index][1];

                    texture = paperdoll_armor_texture[bodyType][index][1];
                }

                if (texture)
                    CharacterUI_DrawItem(item_X, item_Y, armor.get(), armor.index(), texture, !bRingsShownInCharScreen);
            }
        }

        // cloak's collar
        if (InventoryEntry cloak = player->inventory.entry(ITEM_SLOT_CLOAK); !isMM6 && cloak) {
            index = valueOr(paperdoll_cloak_indexByType, cloak->itemId, -1);
            if (index != -1) {
                // leather cloak has no collar
                if (paperdoll_CloakCollar[bodyType][index][0]) {
                    item_X = pPaperdoll_BodyX + paperdoll_CloakCollar[bodyType][index][0];
                    item_Y = pPaperdoll_BodyY + paperdoll_CloakCollar[bodyType][index][1];

                    GraphicsImage *texture = paperdoll_cloak_collar_texture[bodyType][index];
                    CharacterUI_DrawItem(item_X, item_Y, cloak.get(), cloak.index(), texture, !bRingsShownInCharScreen);
                }
            }
        }

        // beard
        if ((player->uCurrentFace == 12 || player->uCurrentFace == 13) && paperdoll_dbrds[player->uCurrentFace]) {
            item_X = pPaperdoll_BodyX + pPaperdoll_Beards[2 * player->uCurrentFace - 24];
            item_Y = pPaperdoll_BodyY + pPaperdoll_Beards[2 * player->uCurrentFace - 23];

            render->DrawQuad2D(paperdoll_dbrds[player->uCurrentFace], {item_X, item_Y});
        }

        // helm
        if (InventoryEntry helm = player->inventory.entry(ITEM_SLOT_HELMET); !isMM6 && helm) {
            index = valueOr(paperdoll_helm_indexByType, helm->itemId, -1);
            if (index != -1) {
                item_X = pPaperdoll_BodyX + paperdoll_Helm[bodyType][index][0];
                item_Y = pPaperdoll_BodyY + paperdoll_Helm[bodyType][index][1];

                GraphicsImage *texture = nullptr;
                if (!isDwarf || helm->itemId != ITEM_PHYNAXIAN_HELM)
                    texture = paperdoll_helm_texture[humanBodyType(bodyType)][index];
                else
                    texture = paperdoll_dbrds[11];

                CharacterUI_DrawItem(item_X, item_Y, helm.get(), helm.index(), texture, !bRingsShownInCharScreen);
            }
        }

        // main hand's item
        if (itemMainHand) {
            const Pointi position = pItemTable->items[itemMainHand->itemId].paperdollAnchorOffset;
            item_X = isMM6 ? position.x : pPaperdoll_BodyX + paperdoll_Weapon[bodyType][1][0] - position.x;
            item_Y = isMM6 ? position.y : pPaperdoll_BodyY + paperdoll_Weapon[bodyType][1][1] - position.y;

            GraphicsImage *texture = nullptr;
            if (!isMM6 && itemMainHand->itemId == ITEM_BLASTER)
                texture = assets->getIcon("item64v1");

            CharacterUI_DrawItem(item_X, item_Y, itemMainHand.get(), itemMainHand.index(), texture, !bRingsShownInCharScreen);
        }

        // offhand's item
        if (itemOffHand) {
            const Pointi position = pItemTable->items[itemOffHand->itemId].paperdollAnchorOffset;
            if (isMM6) {
                const Pointi mm6Position = itemOffHand->skill() == SKILL_DAGGER || itemOffHand->skill() == SKILL_SWORD ?
                    mm6::paperdollOffhandPosition(itemOffHand->GetIconName(), position) : position;
                item_X = mm6Position.x;
                item_Y = mm6Position.y;
            } else {
                item_X = pPaperdoll_BodyX + paperdoll_Weapon[bodyType][0][0] - position.x;
                item_Y = pPaperdoll_BodyY + paperdoll_Weapon[bodyType][0][1] - position.y;
            }

            CharacterUI_DrawItem(item_X, item_Y, itemOffHand.get(), itemOffHand.index(), nullptr, !bRingsShownInCharScreen);
        }
    }

    // MM6 uses fixed hand art and positions from its own paperdoll layout.
    if (isMM6 && !isMinotaur) {
        render->DrawQuad2D(assets->getIcon("LEFTHAND"), {pPaperdoll_BodyX + 32, pPaperdoll_BodyY + 160});
        if (itemOffHand && !itemOffHand->isShield())
            render->DrawQuad2D(assets->getIcon("RTHAND"), {pPaperdoll_BodyX + 125, pPaperdoll_BodyY + 186});
        if (bTwoHandedGrip) {
            render->DrawQuad2D(paperdoll_dlaus[uPlayerID], Pointi(pPaperdoll_BodyX, pPaperdoll_BodyY) + mm6Art->arm2Offset);
            if (mm6ArmorArt) {
                const auto &layer = mm6ArmorArt->arm2;
                InventoryEntry armor = player->inventory.entry(ITEM_SLOT_ARMOUR);
                CharacterUI_DrawItem(pPaperdoll_BodyX + layer.offset.x, pPaperdoll_BodyY + layer.offset.y,
                                     armor.get(), armor.index(), assets->getIcon(layer.image), !bRingsShownInCharScreen);
            }
        }
    } else if (!isMM6 && (!isMinotaur || player->hasUnderwaterSuitEquipped())) {
        // mainhand's wrist
        {
            item_X = pPaperdoll_BodyX + pPaperdoll_RightHand[bodyType][0];
            item_Y = pPaperdoll_BodyY + pPaperdoll_RightHand[bodyType][1];

            render->DrawQuad2D(paperdoll_drhs[uPlayerID], {item_X, item_Y});
        }

        // offhand's wrist
        if (bTwoHandedGrip) {
            item_X = pPaperdoll_BodyX + pPaperdoll_SecondLeftHand[bodyType][0];
            item_Y = pPaperdoll_BodyY + pPaperdoll_SecondLeftHand[bodyType][1];

            render->DrawQuad2D(paperdoll_dlhus[uPlayerID], {item_X, item_Y});
        } else if (!itemOffHand || itemOffHand && !itemOffHand->isShield()) {
            item_X = pPaperdoll_BodyX + pPaperdollLeftEmptyHand[bodyType][0];
            item_Y = pPaperdoll_BodyY + pPaperdollLeftEmptyHand[bodyType][1];
            render->DrawQuad2D(paperdoll_dlhs[uPlayerID], {item_X, item_Y});
        }
    }

    // magnifying glass
    if (!bRingsShownInCharScreen)
        render->DrawQuad2D(ui_character_inventory_magnification_glass, {603, 299});

    if (game_ui_right_panel_frame)
        render->DrawQuad2D(game_ui_right_panel_frame, {468, 0});
}

//----- (0041A2D1) --------------------------------------------------------
void CharacterUI_InventoryTab_Draw(Character *player, bool Cover_Strip) {
    render->DrawQuad2D(ui_character_inventory_background,
                       engine->gameTitle() == GameTitle::MM6 ? MM6_INVENTORY_BACKGROUND_POSITION :
                       engine->gameTitle() == GameTitle::MM8 ? Pointi(0, 23) : Pointi(8, 8));

    if (Cover_Strip && engine->gameTitle() == GameTitle::MM7) { // MM6 and MM8 do not have MM7's fr_strip.
        ui_character_inventory_background_strip = assets->getIcon("fr_strip");
        render->DrawQuad2D(ui_character_inventory_background_strip, {8, 305});
    }

    render->SetUIClipRect(characterInventoryGridRect(engine->gameTitle()));
    const auto *record = dynamic_cast<GUIWindow_CharacterRecord *>(pGUIWindow_CurrentMenu.get());
    if (!record || !record->isMM8Inspection())
        CharacterUI_DrawPickedItemUnderlay(characterInventoryGridOrigin(engine->gameTitle()));
    render->ResetUIClipRect();

    const bool highlightUnidentified = Cover_Strip || (engine->gameTitle() == GameTitle::MM8 &&
        engine->config->gameplay.FixRightClickInventoryTint.value() && isHoldingMouseRightButton());
    for (InventoryEntry entry : player->inventory.entries()) {
        if (entry.zone() != INVENTORY_ZONE_GRID)
            continue;

        Pointi cellPos = mapFromInventoryGrid(entry.geometry().topLeft(), characterInventoryGridOrigin(engine->gameTitle()));

        GraphicsImage *pTexture = assets->getIcon(entry->GetIconName());

        signed int X_offset = itemOffset(pTexture->width());
        signed int Y_offset = itemOffset(pTexture->height());
        CharacterUI_DrawItem(cellPos.x + X_offset, cellPos.y + Y_offset, entry.get(), highlightUnidentified, pTexture);
    }
}

void CharacterUI_DrawPickedItemUnderlay(Vec2i gridOffset) {
    if (pParty->pPickedItem.itemId != ITEM_NULL) {
        // draw shadow of position
        Pointi mousePos = mouse->position();
        Pointi mouseOffset = mouse->pickedItemOffset;

        // this is a correction so that the shadow is drawn in the same place as the item
        // in the inventory grid, and that it is not drawn centered on the mouse cursor
        Pointi inventoryPos = mapToInventoryGrid(
            Pointi(mousePos.x + mouseOffset.x, mousePos.y + mouseOffset.y),
            gridOffset, &pParty->pPickedItem
        );
        Sizei itemSize = pParty->pPickedItem.inventorySize();

        render->FillRect(Recti(inventoryPos.x * 32 + gridOffset.x, inventoryPos.y * 32 + gridOffset.y, itemSize.w * 32, itemSize.h * 32), Color(96, 96, 96, 128));
    }
}

static void CharacterUI_DrawItem(int x, int y, Item *item, int id, GraphicsImage *item_texture, bool doZDraw) {
    if (!item_texture) {
        const Character *character = characterScreenCharacter();
        const bool minotaurBody = character && (engine->gameTitle() == GameTitle::MM6 ?
            mm6::isMinotaurPortraitFace(character->uCurrentFace) : character->GetRace() == RACE_MINOTAUR);
        const auto art = minotaurBody ? minotaur::itemArt(engine->gameTitle(), item->itemId) : std::nullopt;
        item_texture = assets->getIcon(art ? art->iconName : item->GetIconName());
    }

    if (item->ItemEnchanted()) { // enchant animation
        GraphicsImage *enchantment_texture = nullptr;
        if (item->AuraEffectRed())
            enchantment_texture = assets->getIcon("sptext01");
        else if (item->AuraEffectBlue())
            enchantment_texture = assets->getIcon("sp28a");
        else if (item->AuraEffectGreen())
            enchantment_texture = assets->getIcon("sp30a");
        else if (item->AuraEffectPurple())
            enchantment_texture = assets->getIcon("sp91a");
        else
            assert(false);

        const auto *record = dynamic_cast<GUIWindow_CharacterRecord *>(pGUIWindow_CurrentMenu.get());
        if (!record || !record->isMM8Inspection()) {
            ItemEnchantmentTimer = std::max(0_ticks, ItemEnchantmentTimer - gameTimer->dt());
            if (!ItemEnchantmentTimer) {
                item->ResetEnchantAnimation(); // TODO(captainurist): doesn't belong here, and doesn't belong in Item.
                ptr_50C9A4_ItemToEnchant = nullptr;
            }
        }

        // TODO(pskelton): #time check tickcount usage here
        render->BlendTextures(x, y, item_texture, enchantment_texture, platform->tickCount() / 10, 0, 255);
    } else {
        const GameTitle title = engine->gameTitle();
        const bool fixedTint = title == GameTitle::MM8 && engine->config->gameplay.FixMM8BrokenItemTint.value();
        const auto tint = mm8::inventoryItemTint(title, fixedTint,
            current_screen_type == SCREEN_HOUSE, item->IsBroken(), item->IsIdentified(),
            engine->config->gameplay.ShowUndentifiedItem.value() || id);
        render->DrawQuad2D(item_texture, {x, y}, tint.value_or(colorTable.White));
    }

    if (doZDraw)
        equipmentHitMap.add({x, y}, item_texture, id);
}

//----- (0043E825) --------------------------------------------------------
void CharacterUI_DrawPaperdollWithRingOverlay(Character *player) {
    CharacterUI_DrawPaperdoll(player);
    if (engine->gameTitle() == GameTitle::MM8)
        return; // Native recipe includes centered jewelry and matching hit masks.

    if (engine->gameTitle() == GameTitle::MM6) {
        render->DrawQuad2D(assets->getIcon("backhand"), MM6_DETAIL_BACKGROUND_POSITION);
        render->DrawQuad2D(assets->getIcon("guy_up"), pCharacterScreen_DetalizBtn->rect.topLeft());
    } else {
        render->DrawQuad2D(ui_character_inventory_paperdoll_rings_background, {473, 0});
        if (game_ui_right_panel_frame)
            render->DrawQuad2D(game_ui_right_panel_frame, {468, 0});
        render->DrawQuad2D(ui_exit_cancel_button_background, pCharacterScreen_DetalizBtn->rect.topLeft());
    }

    for (unsigned i = 0; i < 6; ++i) {
        InventoryEntry entry = player->inventory.entry(ringSlot(i));
        if (!entry)
            continue;

        static constexpr int pPaperdollRingsX[6] = {0x1EA, 0x21A, 0x248, 0x1EA, 0x21A, 0x248};
        static constexpr int pPaperdollRingsY[6] = {0x0CA, 0x0CA, 0x0CA, 0x0FA, 0x0FA, 0x0FA};

        CharacterUI_DrawItem(
            pPaperdollRingsX[i], pPaperdollRingsY[i],
            entry.get(),
            entry.index());
    }
    if (InventoryEntry entry = player->inventory.entry(ITEM_SLOT_AMULET))
        CharacterUI_DrawItem(493, 91, entry.get(), entry.index());
    if (InventoryEntry entry = player->inventory.entry(ITEM_SLOT_GAUNTLETS))
        CharacterUI_DrawItem(586, 88, entry.get(), entry.index());
}

//----- (0043BCA7) --------------------------------------------------------
void CharacterUI_LoadPaperdollTextures() {
    ui_character_inventory_magnification_glass = assets->getIcon("MAGNIF-B");
    ui_character_inventory_paperdoll_background = assets->getIcon("BACKDOLL");
    ui_character_inventory_paperdoll_rings_background = assets->getIcon("BACKHAND");

    if (engine->gameTitle() == GameTitle::MM8) {
        // Native recipes use current Character values, never MM7 face maps or active-slot caches.
        ui_ar_up_up = assets->getIcon("ar_up_up");
        ui_ar_up_dn = assets->getIcon("ar_up_dn");
        ui_ar_dn_up = assets->getIcon("ar_dn_up");
        ui_ar_dn_dn = assets->getIcon("ar_dn_dn");
        for (int i = 0; i < 5; ++i) {
            const int index = 9 - 2 * i;
            paperdoll_dbrds[index] = assets->getLocalizedIcon(fmt::format("but{}D", 20 + i));
            paperdoll_dbrds[index + 1] = assets->getLocalizedIcon(fmt::format("but{}U", 20 + i));
        }
        return;
    }

    for (int i = 0; i < pParty->pCharacters.size(); ++i) {
        if (engine->gameTitle() != GameTitle::MM6 && pParty->pCharacters[i].hasUnderwaterSuitEquipped()) {
            WetsuitOn(i);
        } else {
            WetsuitOff(i);
        }
    }

    ui_ar_up_up = assets->getIcon("ar_up_up");
    ui_ar_up_dn = assets->getIcon("ar_up_dn");
    ui_ar_dn_up = assets->getIcon("ar_dn_up");
    ui_ar_dn_dn = assets->getIcon("ar_dn_dn");

    paperdoll_dbrds[9] = assets->getIcon("ib-cd1-d");
    paperdoll_dbrds[7] = assets->getIcon("ib-cd2-d");
    paperdoll_dbrds[5] = assets->getIcon("ib-cd3-d");
    paperdoll_dbrds[3] = assets->getIcon("ib-cd4-d");
    paperdoll_dbrds[1] = assets->getIcon("ib-cd5-d");

    auto loadTexture = [&](const auto &map, int itemIndex, BodyType bodyType, int shoulderIndex) {
        std::string name = GetItemTextureFilename(*valuePtr(map, itemIndex), std::to_underlying(bodyType), shoulderIndex);
        return assets->getIcon(name);
    };

    for (BodyType bodyType : {BODY_TYPE_HUMAN_MALE, BODY_TYPE_HUMAN_FEMALE}) {
        for (unsigned j : {0, 1, 2, 3, 4, 6}) // Belt
            paperdoll_belt_texture[bodyType][j] = loadTexture(paperdoll_belt_typeByIndex, j, bodyType, 0);

        // TODO(captainurist): MM7 ships distinct dwarf helm textures that are never loaded: item091v3, item240v3,
        //                     item344v3 and item344v4. And item092v3, loaded for dwarves below, is a copy of item092v1.
        //                     Check whether dwarves should use the dwarf variants.
        for (unsigned j = 0; j < 16; ++j)  // Helm
            paperdoll_helm_texture[bodyType][j] = loadTexture(paperdoll_helm_typeByIndex, j, bodyType, 0);

        if (IsDwarfPresentInParty(true))
            paperdoll_dbrds[11] = assets->getIcon("item092v3");
    }

    for (BodyType bodyType : allBodyTypes()) {
        if (isBodyTypeInParty(bodyType)) {
            paperdoll_belt_texture[bodyType][5] = loadTexture(paperdoll_belt_typeByIndex, 5, bodyType, 0);  // Titan's Belt

            for (int armorIndex = 0; armorIndex < 17; ++armorIndex) {
                paperdoll_armor_texture[bodyType][armorIndex][0] = loadTexture(paperdoll_armor_typeByIndex, armorIndex, bodyType, 0);  // armor
                paperdoll_armor_texture[bodyType][armorIndex][1] = loadTexture(paperdoll_armor_typeByIndex, armorIndex, bodyType, 1);  // shoulder 1
                paperdoll_armor_texture[bodyType][armorIndex][2] = loadTexture(paperdoll_armor_typeByIndex, armorIndex, bodyType, 2);  // shoulder 2
            }

            for (int bootsIndex = 0; bootsIndex < 6; ++bootsIndex)
                paperdoll_boots_texture[bodyType][bootsIndex] = loadTexture(paperdoll_boots_typeByIndex, bootsIndex, bodyType, 0);

            for (int cloakIndex = 0; cloakIndex < 10; ++cloakIndex) {
                paperdoll_cloak_texture[bodyType][cloakIndex] = loadTexture(paperdoll_cloak_typeByIndex, cloakIndex, bodyType, 0);
                paperdoll_cloak_collar_texture[bodyType][cloakIndex] = loadTexture(paperdoll_cloak_typeByIndex, cloakIndex, bodyType, 1);
            }
        }
    }
}

void GUIWindow_CharacterRecord::CharacterUI_SkillsTab_CreateButtons() {
    Skill skill;

    int buttons_count = 0;
    if (dword_507CC0_activ_ch != -1) CharacterUI_ReleaseButtons();
    dword_507CC0_activ_ch = displayedCharacterId();
    for (GUIButton *pButton : pGUIWindow_CurrentMenu->vButtons) {
        if (pButton->msg == UIMSG_InventoryLeftClick) {
            savedInventoryLeftClickButtonRect = pButton->rect;
            pButton->rect = {};
        }
        buttons_count++;
    }
    int first_rows = 0;
    Character *curr_player = displayedCharacter();
    if (!curr_player)
        return;
    const size_t firstRow = pGUIWindow_CurrentMenu->vButtons.size();

    const bool isMM8 = engine->gameTitle() == GameTitle::MM8;
    int uCurrFontHeght = assets->pFontLucida->GetHeight();
    int current_Y = 2 * uCurrFontHeght + (isMM8 ? 28 : 13);
    int width = isMM8 ? 193 : 204;
    for (Skill skill : characterSkillGroup(engine->gameTitle(), CharacterSkillGroup::Weapons)) {
        if (arcomage::applySkillEffects(*curr_player, skill, curr_player->getSkillValue(skill)).level()) {
            current_Y += uCurrFontHeght - 3;
            ++buttons_count;
            ++first_rows;
            unsigned skill_id = std::to_underlying(skill);
            GUIButton *button = pGUIWindow_CurrentMenu->CreateButton({24, current_Y}, {width, uCurrFontHeght - (isMM8 ? 4 : 3)}, BUTTON_TYPE_SKILLS, skill_id | 0x8000, UIMSG_SkillUp, skill_id);
            if (engine->gameTitle() == GameTitle::MM8)
                button->id = fmt::format("CharacterSkill_{}", *mm8::nativeSkill(skill));
        }
    }
    if (!first_rows) current_Y += uCurrFontHeght - 3;
    current_Y += 2 * uCurrFontHeght - 6;
    for (Skill skill : characterSkillGroup(engine->gameTitle(), CharacterSkillGroup::Magic)) {
        if (arcomage::applySkillEffects(*curr_player, skill, curr_player->getSkillValue(skill)).level() /*&& buttons_count < 15*/) {
            current_Y += uCurrFontHeght - 3;
            ++buttons_count;
            unsigned skill_id = std::to_underlying(skill);
            GUIButton *button = pGUIWindow_CurrentMenu->CreateButton({24, current_Y}, {width, uCurrFontHeght - (isMM8 ? 4 : 3)}, BUTTON_TYPE_SKILLS, skill_id | 0x8000, UIMSG_SkillUp, skill_id);
            if (engine->gameTitle() == GameTitle::MM8)
                button->id = fmt::format("CharacterSkill_{}", *mm8::nativeSkill(skill));
        }
    }
    first_rows = 0;
    current_Y = 2 * uCurrFontHeght + (isMM8 ? 28 : 13);
    for (Skill skill : characterSkillGroup(engine->gameTitle(), CharacterSkillGroup::Armor)) {
        if (arcomage::applySkillEffects(*curr_player, skill, curr_player->getSkillValue(skill)).level()) {
            current_Y += uCurrFontHeght - 3;
            ++buttons_count;
            ++first_rows;
            unsigned skill_id = std::to_underlying(skill);
            GUIButton *button = pGUIWindow_CurrentMenu->CreateButton({246, current_Y}, {width, uCurrFontHeght - (isMM8 ? 4 : 3)}, BUTTON_TYPE_SKILLS, skill_id | 0x8000, UIMSG_SkillUp, skill_id);
            if (engine->gameTitle() == GameTitle::MM8)
                button->id = fmt::format("CharacterSkill_{}", *mm8::nativeSkill(skill));
        }
    }
    if (!first_rows) current_Y += uCurrFontHeght - 3;
    current_Y += 2 * uCurrFontHeght - 6;
    for (Skill skill : characterSkillGroup(engine->gameTitle(), CharacterSkillGroup::Misc)) {
        if (arcomage::applySkillEffects(*curr_player, skill, curr_player->getSkillValue(skill)).level()) {
            current_Y += uCurrFontHeght - 3;
            ++buttons_count;
            unsigned skill_id = std::to_underlying(skill);
            GUIButton *button = pGUIWindow_CurrentMenu->CreateButton({246, current_Y}, {width, uCurrFontHeght - (isMM8 ? 4 : 3)}, BUTTON_TYPE_SKILLS, skill_id | 0x8000, UIMSG_SkillUp, skill_id);
            if (engine->gameTitle() == GameTitle::MM8)
                button->id = fmt::format("CharacterSkill_{}", *mm8::nativeSkill(skill));
        }
    }
    const std::vector<GUIButton *> &buttons = pGUIWindow_CurrentMenu->vButtons;
    _focusedSkill = firstRow < buttons.size() ? static_cast<Skill>(buttons[firstRow]->msg_param) : SKILL_INVALID;
    _skillRows = skillTabRows(*curr_player);
}

static std::string plainMM8StatsHeader(std::string text) {
    for (char &c : text)
        if (static_cast<unsigned char>(c) < 32 || c == 127)
            c = ' ';
    return text;
}

static std::string fittedMM8StatsTitle(const Character &player, GUIFont *font, int width) {
    if (width <= 0)
        return {};
    std::string name = plainMM8StatsHeader(player.name);
    std::string title = plainMM8StatsHeader(localization->className(player));
    const auto combined = [&](std::string_view fittedName, std::string_view fittedTitle) {
        return plainMM8StatsHeader(NameAndTitle(fittedName, fittedTitle));
    };
    const auto fits = [&](const std::string &text) {
        return font->GetLineWidth(fmt::format("{::}{}\f00000", ui_character_header_text_color.tag(), text)) <= width;
    };
    std::string result = combined(name, title);
    if (fits(result))
        return result;

    // Keep the complete resolved class label when shortening only the character name can make room.
    do {
        if (!name.empty())
            name.pop_back();
        result = combined(name + "...", title);
        if (fits(result))
            return result;
    } while (!name.empty());
    if (fits(title))
        return title; // A narrow localization may leave room for the class but no name/connector.
    while (!title.empty()) {
        title.pop_back();
        result = title + "..."; // Preserve class glyphs rather than spending space on an empty name/connector.
        if (fits(result))
            return result;
    }
    result = "...";
    while (!result.empty() && !fits(result))
        result.pop_back();
    return result;
}

void GUIWindow_CharacterRecord::CharacterUI_StatsTab_Draw(Character *player) {
    const bool isMM8 = engine->gameTitle() == GameTitle::MM8;
    const int leftX = isMM8 ? 16 : 26;
    const int rightX = isMM8 ? 264 : 266;
    render->DrawQuad2D(ui_character_stats_background, isMM8 ? mm8CharacterPanelPosition : Pointi(8, 8));

    std::string title = NameAndTitle(*player);
    if (engine->gameTitle() == GameTitle::MM8) {
        const auto points = fmt::format("{}: {}", localization->str(LSTR_SKILL_POINTS), player->uSkillPoints);
        // The shared font measures right-justified text from the last digit of its margin and subtracts one pixel.
        const auto suffix = fmt::format("0{}: {::}{}\f00000\n", localization->str(LSTR_SKILL_POINTS),
            player->uSkillPoints ? ui_character_bonus_text_color.tag() : ui_character_default_text_color.tag(), player->uSkillPoints);
        const int pointsWidth = std::max(assets->pFontArrus->GetLineWidth(points), assets->pFontArrus->GetLineWidth(suffix) + 1);
        const int width = pGUIWindow_CurrentMenu->frameRect.w - 190 - pointsWidth - 8 - 16;
        title = fittedMM8StatsTitle(*player, assets->pFontArrus.get(), std::min(width, 300));
    }
    auto str1 =
        fmt::format("{::}{}\f00000\r{:03}{}: {::}{}\f00000\n\n\n",
                    ui_character_header_text_color.tag(),
                    title,
                    isMM8 ? 190 : 180,
                    localization->str(LSTR_SKILL_POINTS),
                    player->uSkillPoints ? ui_character_bonus_text_color.tag() : ui_character_default_text_color.tag(),
                    player->uSkillPoints);
    GUIWindow::DrawText(assets->pFontArrus.get(), isMM8 ? mm8StatsHeaderPosition : Pointi(26, 18), colorTable.White, str1, pGUIWindow_CurrentMenu->frameRect);

    // Left column
    auto formatLeftCol = [isMM8] (LstrId lstr, int current, int max) {
        Color color16 = UI_GetHealthManaAndOtherQualitiesStringColor(current, max);
        if (max < 1000) {
            return fmt::format("{}{::}\r{:03}{}\f00000 /\t185{}\n", localization->str(lstr), color16.tag(), isMM8 ? 428 : 424, current, max);
        } else {
            return fmt::format("{}{::}\r388{}\f00000 / {}\n", localization->str(lstr), color16.tag(), current, max);
        }
    };

    int pY = isMM8 ? 68 : 53;
    GUIWindow::DrawText(assets->pFontArrus.get(), {leftX, pY}, colorTable.White,
                                     formatLeftCol(LSTR_MIGHT, player->GetActualMight(), player->GetBaseMight()), pGUIWindow_CurrentMenu->frameRect);

    pY += assets->pFontArrus->GetHeight() - 2;
    GUIWindow::DrawText(assets->pFontArrus.get(), {leftX, pY}, colorTable.White,
                                     formatLeftCol(LSTR_INTELLECT, player->GetActualIntelligence(), player->GetBaseIntelligence()), pGUIWindow_CurrentMenu->frameRect);
    pY += assets->pFontArrus->GetHeight() - 2;
    GUIWindow::DrawText(assets->pFontArrus.get(), {leftX, pY}, colorTable.White,
                                     formatLeftCol(LSTR_PERSONALITY, player->GetActualPersonality(), player->GetBasePersonality()), pGUIWindow_CurrentMenu->frameRect);

    pY += assets->pFontArrus->GetHeight() - 2;
    GUIWindow::DrawText(assets->pFontArrus.get(), {leftX, pY}, colorTable.White,
                                     formatLeftCol(LSTR_ENDURANCE, player->GetActualEndurance(), player->GetBaseEndurance()), pGUIWindow_CurrentMenu->frameRect);
    pY += assets->pFontArrus->GetHeight() - 2;
    GUIWindow::DrawText(assets->pFontArrus.get(), {leftX, pY}, colorTable.White,
                                     formatLeftCol(LSTR_ACCURACY, player->GetActualAccuracy(), player->GetBaseAccuracy()), pGUIWindow_CurrentMenu->frameRect);

    pY += assets->pFontArrus->GetHeight() - 2;
    GUIWindow::DrawText(assets->pFontArrus.get(), {leftX, pY}, colorTable.White,
                                     formatLeftCol(LSTR_SPEED, player->GetActualSpeed(), player->GetBaseSpeed()), pGUIWindow_CurrentMenu->frameRect);
    pY += assets->pFontArrus->GetHeight() - 2;
    GUIWindow::DrawText(assets->pFontArrus.get(), {leftX, pY}, colorTable.White,
                                     formatLeftCol(LSTR_LUCK, player->GetActualLuck(), player->GetBaseLuck()), pGUIWindow_CurrentMenu->frameRect);

    pY += 2 * assets->pFontArrus->GetHeight() + 5;
    GUIWindow::DrawText(assets->pFontArrus.get(), {leftX, pY}, colorTable.White,
                                     formatLeftCol(LSTR_HIT_POINTS, player->health, player->GetMaxHealth()), pGUIWindow_CurrentMenu->frameRect);
    pY += assets->pFontArrus->GetHeight() - 2;
    GUIWindow::DrawText(assets->pFontArrus.get(), {leftX, pY}, colorTable.White,
                                     formatLeftCol(LSTR_SPELL_POINTS, player->mana, player->GetMaxMana()), pGUIWindow_CurrentMenu->frameRect);

    pY += assets->pFontArrus->GetHeight() - 2;
    GUIWindow::DrawText(assets->pFontArrus.get(), {leftX, pY}, colorTable.White,
                                     formatLeftCol(LSTR_ARMOR_CLASS, player->GetActualAC(), player->GetBaseAC()), pGUIWindow_CurrentMenu->frameRect);
    pY += 2 * assets->pFontArrus->GetHeight() - 2;
    const Condition statCondition = isMM8 ? mm8::characterStatCondition(*player) : player->GetMajorConditionIdx();
    auto str12 =
        fmt::format("{}: {::}{}\n",
                     localization->str(LSTR_CONDITION),
                     GetConditionDrawColor(statCondition).tag(),
                     localization->characterConditionName(statCondition));
    pGUIWindow_CurrentMenu->DrawTextInRect(assets->pFontArrus.get(), {leftX, pY}, colorTable.White, str12, 226, 0);

    pY += assets->pFontArrus->GetHeight() + -1;
    std::string spellName = localization->str(LSTR_NONE);
    if (player->uQuickSpell != SPELL_NONE)
        spellName = pSpellStats->pInfos[player->uQuickSpell].pShortName;
    auto str13 = fmt::format("{}: {}", localization->str(LSTR_QUICK_SPELL), spellName);
    pGUIWindow_CurrentMenu->DrawTextInRect(assets->pFontArrus.get(), {leftX, pY}, colorTable.White, str13, 226, 0);

    // Right column
    auto isImmune = [isMM8, player] (Attribute resistance) {
        if (isMM8)
            return player->GetBaseResistance(resistance) == 65000; // MM8-Rel.exe 0x418EDC shows "Immune" for this getter sentinel.
        return player->classType == CLASS_LICH && (resistance == ATTRIBUTE_RESIST_MIND || resistance == ATTRIBUTE_RESIST_BODY) &&
               player->GetBaseResistance(resistance) == 200;
    };
    auto formatRightCol = [isMM8] (LstrId lstr, int current, int max, bool immune = false) {
        Color color16 = UI_GetHealthManaAndOtherQualitiesStringColor(current, max);
        if (immune) {
            return fmt::format("{}{::}\r180{}\n", localization->str(lstr), color16.tag(), localization->str(LSTR_IMMUNE));
        } else {
            if (current < 100 && max < 100) {
                return fmt::format("{}{::}\t{:03}{}\f00000 / {}\n", localization->str(lstr), color16.tag(), isMM8 ? 100 : 110, current, max);
            } else {
                return fmt::format("{}{::}\r180{}\f00000 / {}\n", localization->str(lstr), color16.tag(), current, max);
            }
        }
    };

    pY = isMM8 ? 65 : 50;
    GUIWindow::DrawText(assets->pFontArrus.get(), {rightX, pY}, colorTable.White,
                                     formatRightCol(LSTR_AGE, player->GetActualAge(), player->GetBaseAge()), pGUIWindow_CurrentMenu->frameRect);

    pY += assets->pFontArrus->GetHeight() - 2;
    GUIWindow::DrawText(assets->pFontArrus.get(), {rightX, pY}, colorTable.White,
                                     formatRightCol(LSTR_LEVEL, player->GetActualLevel(), player->GetBaseLevel()), pGUIWindow_CurrentMenu->frameRect);

    pY += assets->pFontArrus->GetHeight() - 2;
    auto str16 =
        fmt::format("{}\r{:03}{::}{}\f00000\n\n",
                    localization->str(player->experience <= 9999999 ? LSTR_EXPERIENCE : LSTR_EXP),
                    isMM8 ? 190 : 180,
                    player->GetExperienceDisplayColor().tag(), player->experience);
    GUIWindow::DrawText(assets->pFontArrus.get(), {rightX, pY}, colorTable.White, str16, pGUIWindow_CurrentMenu->frameRect);

    pY += 2 * assets->pFontArrus->GetHeight();
    GUIWindow::DrawText(assets->pFontArrus.get(), {rightX, pY}, colorTable.White,
                                     fmt::format("{}\t100{:+}\n", localization->str(LSTR_ATTACK), player->GetActualAttack(false)), pGUIWindow_CurrentMenu->frameRect);
    pY += assets->pFontArrus->GetHeight() - 2;
    GUIWindow::DrawText(assets->pFontArrus.get(), {rightX, pY}, colorTable.White,
                                     fmt::format("{}\t100 {}\n", localization->str(LSTR_DAMAGE), player->GetMeleeDamageString()), pGUIWindow_CurrentMenu->frameRect);

    pY += assets->pFontArrus->GetHeight() - 2;
    GUIWindow::DrawText(assets->pFontArrus.get(), {rightX, pY}, colorTable.White,
                                     fmt::format("{}\t100{:+}\n", localization->str(LSTR_SHOOT), player->GetRangedAttack()), pGUIWindow_CurrentMenu->frameRect);
    pY += assets->pFontArrus->GetHeight() - 2;
    GUIWindow::DrawText(assets->pFontArrus.get(), {rightX, pY}, colorTable.White,
                                     fmt::format("{}\t100 {}\n\n", localization->str(LSTR_DAMAGE), player->GetRangedDamageString()), pGUIWindow_CurrentMenu->frameRect);

    pY += 2 * assets->pFontArrus->GetHeight() - 4;
    GUIWindow::DrawText(assets->pFontArrus.get(), {rightX, pY}, colorTable.White,
                                     formatRightCol(LSTR_FIRE, player->GetActualResistance(ATTRIBUTE_RESIST_FIRE),
                                                    player->GetBaseResistance(ATTRIBUTE_RESIST_FIRE), isImmune(ATTRIBUTE_RESIST_FIRE)), pGUIWindow_CurrentMenu->frameRect);

    pY += assets->pFontArrus->GetHeight() - 2;
    GUIWindow::DrawText(assets->pFontArrus.get(), {rightX, pY}, colorTable.White,
                                     formatRightCol(LSTR_AIR, player->GetActualResistance(ATTRIBUTE_RESIST_AIR),
                                                    player->GetBaseResistance(ATTRIBUTE_RESIST_AIR), isImmune(ATTRIBUTE_RESIST_AIR)), pGUIWindow_CurrentMenu->frameRect);

    pY += assets->pFontArrus->GetHeight() - 2;
    GUIWindow::DrawText(assets->pFontArrus.get(), {rightX, pY}, colorTable.White,
                                     formatRightCol(LSTR_WATER, player->GetActualResistance(ATTRIBUTE_RESIST_WATER),
                                                    player->GetBaseResistance(ATTRIBUTE_RESIST_WATER), isImmune(ATTRIBUTE_RESIST_WATER)), pGUIWindow_CurrentMenu->frameRect);

    pY += assets->pFontArrus->GetHeight() - 2;
    GUIWindow::DrawText(assets->pFontArrus.get(), {rightX, pY}, colorTable.White,
                                     formatRightCol(LSTR_EARTH, player->GetActualResistance(ATTRIBUTE_RESIST_EARTH),
                                                    player->GetBaseResistance(ATTRIBUTE_RESIST_EARTH), isImmune(ATTRIBUTE_RESIST_EARTH)), pGUIWindow_CurrentMenu->frameRect);

    pY += assets->pFontArrus->GetHeight() - 2;
    GUIWindow::DrawText(assets->pFontArrus.get(), {rightX, pY}, colorTable.White,
                                     formatRightCol(LSTR_MIND, player->GetActualResistance(ATTRIBUTE_RESIST_MIND),
                                                    player->GetBaseResistance(ATTRIBUTE_RESIST_MIND), isImmune(ATTRIBUTE_RESIST_MIND)), pGUIWindow_CurrentMenu->frameRect);

    pY += assets->pFontArrus->GetHeight() - 2;
    GUIWindow::DrawText(assets->pFontArrus.get(), {rightX, pY}, colorTable.White,
                                     formatRightCol(LSTR_BODY, player->GetActualResistance(ATTRIBUTE_RESIST_BODY),
                                                    player->GetBaseResistance(ATTRIBUTE_RESIST_BODY), isImmune(ATTRIBUTE_RESIST_BODY)), pGUIWindow_CurrentMenu->frameRect);
}

void GUIWindow_CharacterRecord::fillAwardsData() {
    Character *pPlayer = displayedCharacter();
    if (!pPlayer)
        return;

    _awardsCharacterId = displayedCharacterId();
    _startAwardElem = 0;
    _scrollableAwardSteps = 0;
    _awardLimitReached = false;

    _achievedAwardsList.clear();
    for (AwardId awardId : allAwards()) {
        if (pPlayer->_achievedAwardsBits[awardId] && !pAwards[awardId].pText.empty() &&
            (canRenderAwardText(engine->gameTitle(), pAwards[awardId].pText) ||
             (engine->gameTitle() == GameTitle::MM6 && mm6::isArenaAward(awardId)))) {
            _achievedAwardsList.push_back(awardId);
        }
    }

    std::stable_sort(_achievedAwardsList.begin(), _achievedAwardsList.end(), [&] (AwardId a, AwardId b) { return pAwards[a].uPriority < pAwards[b].uPriority; });

    const bool isMM8 = engine->gameTitle() == GameTitle::MM8;
    Recti window = isMM8 ? mm8AwardsTextRect : Recti(12, 48, 424, 290);
    int y = 0;

    for (int i = (_achievedAwardsList.size() - 1); i >= 0; --i) {
        std::string str = getAchievedAwardsString(i);

        y += assets->pFontArrus->CalcTextHeight(str, window.w, 0) + (isMM8 ? 4 : 8);
        if (y > (isMM8 ? window.h - window.y : window.h)) {
            _scrollableAwardSteps = i + 2;
            break;
        }
    }
}

void WetsuitOn(int characterIndex) {
    if (engine->gameTitle() == GameTitle::MM8)
        return;
    Character *player = &pParty->pCharacters[characterIndex];
    int texture_num = std::to_underlying(player->bodyType());
    paperdoll_dbods[characterIndex] = assets->getIcon(fmt::format("pc23v{}Bod", texture_num));  // Body texture
    paperdoll_dlads[characterIndex] = assets->getIcon(fmt::format("pc23v{}lad", texture_num));  // Left Hand
    paperdoll_dlaus[characterIndex] = assets->getIcon(fmt::format("pc23v{}lau", texture_num));  // Left Hand2
    paperdoll_drhs[characterIndex] = assets->getIcon(fmt::format("pc23v{}rh", texture_num));  // Right Hand
    paperdoll_dlhs[characterIndex] = assets->getIcon(fmt::format("pc23v{}lh", texture_num));  // Left Palm
    paperdoll_dlhus[characterIndex] = assets->getIcon(fmt::format("pc23v{}lhu", texture_num));  // Left Fist

    if (player->uCurrentFace == 12 || player->uCurrentFace == 13) {
        paperdoll_dbrds[player->uCurrentFace] = nullptr;
    }
    paperdoll_flying_feet[player->uCurrentFace] = nullptr;
}

void WetsuitOff(int characterIndex) {
    if (engine->gameTitle() == GameTitle::MM8)
        return;
    Character *player = &pParty->pCharacters[characterIndex];

    if (engine->gameTitle() == GameTitle::MM7 && player->GetRace() == RACE_MINOTAUR) {
        const int face = player->uCurrentFace >= 25 ? player->uCurrentFace : (player->uPrevFace >= 25 ? player->uPrevFace : 25);
        paperdoll_dbods[characterIndex] = assets->getIcon(fmt::format("mm8-minotaur/pc{}bod", face - 4));
        return;
    }
    if (engine->gameTitle() == GameTitle::MM6) {
        if (mm6::isMinotaurPortraitFace(player->uCurrentFace)) {
            paperdoll_dbods[characterIndex] = assets->getIcon(fmt::format("mm8-minotaur/pc{}bod",
                21 + player->uCurrentFace - mm6::kNativePortraitFaceCount));
            return;
        }
        const auto art = mm6::paperdollBaseArt(player->uCurrentFace);
        if (!art)
            throw std::invalid_argument("MM6 paperdoll requires a valid portrait face");
        paperdoll_dbods[characterIndex] = assets->getIcon(art->body);
        paperdoll_dlads[characterIndex] = assets->getIcon(art->arm1);
        paperdoll_dlaus[characterIndex] = assets->getIcon(art->arm2);
        return;
    }

    paperdoll_dbods[characterIndex] = assets->getIcon(dbod_texnames_by_face[player->uCurrentFace]);
    paperdoll_dlads[characterIndex] = assets->getIcon(dlad_texnames_by_face[player->uCurrentFace]);
    paperdoll_dlaus[characterIndex] = assets->getIcon(dlau_texnames_by_face[player->uCurrentFace]);
    paperdoll_drhs[characterIndex] = assets->getIcon(drh_texnames_by_face[player->uCurrentFace]);
    paperdoll_dlhs[characterIndex] = assets->getIcon(dlh_texnames_by_face[player->uCurrentFace]);
    paperdoll_dlhus[characterIndex] = assets->getIcon(dlhu_texnames_by_face[player->uCurrentFace]);

    if (player->uCurrentFace == 12 || player->uCurrentFace == 13) {
        paperdoll_dbrds[player->uCurrentFace] = assets->getIcon(fmt::format("pc{:02}brd", player->uCurrentFace + 1));
    }

    paperdoll_flying_feet[player->uCurrentFace] = assets->getIcon(fmt::format("item281pc{:02}", player->uCurrentFace + 1));
}

static Item takePaperdollSwapItem(CharacterInventory *inventory, InventoryEntry entry) {
    Item result = inventory->take(entry);
    if (engine->gameTitle() == GameTitle::MM8 && result.mm8RawRecord)
        result.mm8RawRecord->setRawByte(MM8ItemByte::BODY_SLOT, 0);
    return result;
}

static bool admitRegisteredPaperdollChange(ItemSlot target, ItemSlot displaced = ITEM_SLOT_INVALID) {
    Character &character = pParty->activeCharacter();
    if (engine->gameTitle() != GameTitle::MM8 || !character.mm8DisplayedAppearance())
        return true;
    try {
        auto candidate = std::make_unique<CharacterInventory>(character.inventory);
        for (ItemSlot slot : {target, displaced})
            if (slot != ITEM_SLOT_INVALID)
                if (auto entry = candidate->entry(slot))
                    (void)candidate->take(entry);
        if (target != ITEM_SLOT_INVALID && !candidate->tryEquip(target, pParty->pPickedItem)) {
            pAudioPlayer->playUISound(SOUND_error);
            return false;
        }
        validateMM8AppearanceEquipment(character, *candidate);
        return true;
    } catch (const Exception &) {
        character.playReaction(SPEECH_CANT_EQUIP);
        return false;
    }
}

//----- (00468F8A) --------------------------------------------------------
void OnPaperdollLeftClick() {
    if (engine->gameTitle() == GameTitle::MM8 && !mm8PaperdollViewport.contains(mouse->position()))
        return;
    int mousex = mouse->position().x;
    int mousey = mouse->position().y;

    static constexpr int RingsX[6] = {0x1EA, 0x21A, 0x248, 0x1EA, 0x21A, 0x248};
    static constexpr int RingsY[6] = {0x0CA, 0x0CA, 0x0CA, 0x0FA, 0x0FA, 0x0FA};

    static constexpr int glovex = 586;
    static constexpr int glovey = 88;

    static constexpr int amuletx = 493;
    static constexpr int amulety = 91;

    int cellSize = 32;
    ItemSlot pos = ITEM_SLOT_INVALID;

    // uint16_t v5; // ax@7
    // int equippos; // esi@27
    // int v8; // eax@29
    Skill pSkillType = SKILL_INVALID;

    ItemType pEquipType = ITEM_TYPE_INVALID;
    CastSpellInfo *pSpellInfo;

    InventoryEntry twohandedequip;
    Item _this;  // [sp+Ch] [bp-40h]@1
    _this.Reset();
    InventoryEntry mainhandequip = pParty->activeCharacter().inventory.entry(ITEM_SLOT_MAIN_HAND);
    InventoryEntry shieldequip = pParty->activeCharacter().inventory.entry(ITEM_SLOT_OFF_HAND);

    if (mainhandequip && mainhandequip->type() == ITEM_TYPE_TWO_HANDED) {
        twohandedequip = mainhandequip;
    }

    ItemId pickeditem = pParty->pPickedItem.itemId;

    if (pParty->pPickedItem.itemId != ITEM_NULL && engine->gameTitle() == GameTitle::MM6) {
        mm6::onPaperdollLeftClickWithHeldItem();
        return;
    }

    if (pParty->pPickedItem.itemId != ITEM_NULL) {  // hold item
        pEquipType = pParty->pPickedItem.type();
        pSkillType = pParty->pPickedItem.skill();
        if (!minotaur::equipmentAllowed(engine->gameTitle(), pParty->activeCharacter().classType,
                                        pParty->activeCharacter().uCurrentFace, pEquipType, pParty->activeCharacter().uPrevFace)) {
            pParty->activeCharacter().playReaction(SPEECH_CANT_EQUIP);
            return;
        }

        if (pSkillType == SKILL_SPEAR) {
            if (shieldequip) {
                // cant use spear in one hand till master
                if (pParty->activeCharacter().getActualSkillValue(SKILL_SPEAR).mastery() < MASTERY_MASTER) {
                    pParty->activeCharacter().playReaction(SPEECH_CANT_EQUIP);

                    return;
                }

                pickeditem = pParty->pPickedItem.itemId;
            }
        } else {
            if ((pSkillType == SKILL_SHIELD || pSkillType == SKILL_SWORD || pSkillType == SKILL_DAGGER) && mainhandequip &&
                mainhandequip->skill() == SKILL_SPEAR) {
                bool keepsSpearEquipped = true;
                const bool allowSpearReplacement = engine->gameTitle() == GameTitle::MM7 ||
                    (engine->gameTitle() == GameTitle::MM8 && engine->config->gameplay.FixMM8SpearReplacement.value());
                if (allowSpearReplacement && (pSkillType == SKILL_SWORD || pSkillType == SKILL_DAGGER)) {
                    // Main-hand replacement removes the spear; only offhand additions need one-handed spear mastery.
                    if (pEquipType == ITEM_TYPE_TWO_HANDED) {
                        keepsSpearEquipped = false;
                    } else if (pEquipType == ITEM_TYPE_SINGLE_HANDED || pEquipType == ITEM_TYPE_WAND) {
                        const bool offhandMastery = pSkillType == SKILL_DAGGER ?
                            pParty->activeCharacter().getActualSkillValue(SKILL_DAGGER).mastery() >= MASTERY_EXPERT :
                            pParty->activeCharacter().getActualSkillValue(SKILL_SWORD).mastery() >= MASTERY_MASTER;
                        keepsSpearEquipped = mousex >= 560 && offhandMastery && !twohandedequip;
                    }
                }
                if (keepsSpearEquipped && pParty->activeCharacter().getActualSkillValue(SKILL_SPEAR).mastery() < MASTERY_MASTER) {
                    pParty->activeCharacter().playReaction(SPEECH_CANT_EQUIP);
                    return;
                }
            }
        }

        if (!pParty->activeCharacter().CanEquip_RaceAndAlignmentCheck(pickeditem)) {  // special item checks
            pParty->activeCharacter().playReaction(SPEECH_CANT_EQUIP);
            return;
        }

        switch (pEquipType) {
            case ITEM_TYPE_BOW:
            case ITEM_TYPE_ARMOUR:
            case ITEM_TYPE_HELMET:
            case ITEM_TYPE_BELT:
            case ITEM_TYPE_CLOAK:
            case ITEM_TYPE_GAUNTLETS:
            case ITEM_TYPE_BOOTS:
            case ITEM_TYPE_AMULET: {
                if (!pParty->activeCharacter().HasSkill(pSkillType)) {  // hasnt got the skill to use that
                    pParty->activeCharacter().playReaction(SPEECH_CANT_EQUIP);
                    return;
                }

                if (pParty->activeCharacter().hasUnderwaterSuitEquipped() && (pEquipType != ITEM_TYPE_ARMOUR || engine->IsUnderwater())) {  // cant put anything on wearing wetsuit
                    pAudioPlayer->playUISound(SOUND_error);
                    return;
                }

                bool puttingWetsuitsOn = pParty->pPickedItem.itemId == ITEM_QUEST_WETSUIT;
                bool takingWetsuitsOff = false;

                assert(itemSlotsForItemType(pEquipType).size() == 1);
                ItemSlot slot = itemSlotsForItemType(pEquipType)[0];
                if (!admitRegisteredPaperdollChange(slot))
                    return;
                if (InventoryEntry entry = pParty->activeCharacter().inventory.entry(slot)) {
                    Item tmpItem = takePaperdollSwapItem(&pParty->activeCharacter().inventory, entry);
                    takingWetsuitsOff = tmpItem.itemId == ITEM_QUEST_WETSUIT;
                    pParty->activeCharacter().inventory.equip(slot, pParty->takeHoldingItem());
                    pParty->setHoldingItem(tmpItem);
                } else {
                    // Need to check canEquip here b/c we can run out of inventory space. The branch above doesn't need
                    // this check b/c we're freeing space first.
                    if (pParty->activeCharacter().inventory.canEquip(slot)) {
                        pParty->activeCharacter().inventory.equip(slot, pParty->takeHoldingItem());
                    } else {
                        pAudioPlayer->playUISound(SOUND_error); // Out of inventory space.
                        return;
                    }
                }

                if (puttingWetsuitsOn)
                    WetsuitOn(pParty->activeCharacterIndex());
                if (takingWetsuitsOff)
                    WetsuitOff(pParty->activeCharacterIndex());

                return;
            }

            case ITEM_TYPE_RING:
                if (pParty->activeCharacter().hasUnderwaterSuitEquipped()) {  // cant put anything
                                                                                        // on wearing wetsuit
                    pAudioPlayer->playUISound(SOUND_error);
                    return;
                }

                if (!bRingsShownInCharScreen) {  // rings not displayd
                    for (ItemSlot equippos : allRingSlots()) {
                        if (pParty->activeCharacter().inventory.canEquip(equippos)) {
                            if (!admitRegisteredPaperdollChange(equippos))
                                return;
                            pParty->activeCharacter().inventory.equip(equippos, pParty->takeHoldingItem());
                            return;
                        }
                    }

                    // cant fit rings so swap out
                    InventoryEntry freeslot = pParty->activeCharacter().inventory.entry(ITEM_SLOT_RING6);  // slot of last ring
                    if (!freeslot) {
                        pAudioPlayer->playUISound(SOUND_error); // Out of inventory space.
                        return;
                    }

                    if (!admitRegisteredPaperdollChange(ITEM_SLOT_RING6))
                        return;
                    Item tmp = takePaperdollSwapItem(&pParty->activeCharacter().inventory, freeslot);
                    pParty->activeCharacter().inventory.equip(ITEM_SLOT_RING6, pParty->takeHoldingItem());
                    pParty->setHoldingItem(tmp);
                    return;

                } else {  // rings displayed if in ring area
                    if (engine->gameTitle() == GameTitle::MM8 && pParty->activeCharacter().mm8DisplayedAppearance()) {
                        try {
                            pos = registeredMM8RingSlotAt(pParty->activeCharacter(), pParty->pPickedItem,
                                mouse->position() - mm8PaperdollViewport.topLeft());
                        } catch (const Exception &) {
                            pParty->activeCharacter().playReaction(SPEECH_CANT_EQUIP);
                            return;
                        }
                    } else {
                        for (int i = 0; i < 6; ++i) {
                            if (mousex >= RingsX[i] &&
                                mousex <= (RingsX[i] + cellSize) &&
                                mousey >= RingsY[i] &&
                                mousey <= (RingsY[i] + cellSize)) {  // check against ring slots
                                pos = ringSlot(i);
                            }
                        }
                    }

                    if (pos != ITEM_SLOT_INVALID) {  // we have a position to aim for
                        if (!admitRegisteredPaperdollChange(pos))
                            return;
                        InventoryEntry entry = pParty->activeCharacter().inventory.entry(pos);
                        if (!entry) {  // no item in slot so just drop
                            if (pParty->activeCharacter().inventory.canEquip(pos)) {  // drop ring into free space
                                pParty->activeCharacter().inventory.equip(pos, pParty->takeHoldingItem());
                                return;
                            }
                        } else {  // item so swap out
                            Item tmp = takePaperdollSwapItem(&pParty->activeCharacter().inventory, entry);
                            pParty->activeCharacter().inventory.equip(pos, pParty->takeHoldingItem());
                            pParty->setHoldingItem(tmp);
                            return;
                        }
                    } else {  // not click on right area so exit
                        return;
                    }

                    return;  // shouldnt get here but in case??
                }

            case ITEM_TYPE_SHIELD:
                if (pParty->activeCharacter().hasUnderwaterSuitEquipped()) {
                    pAudioPlayer->playUISound(SOUND_error);
                    return;
                }
                if (!pParty->activeCharacter().HasSkill(pSkillType)) {
                    pParty->activeCharacter().playReaction(SPEECH_CANT_EQUIP);
                    return;
                }
                if (!admitRegisteredPaperdollChange(ITEM_SLOT_OFF_HAND, twohandedequip ? ITEM_SLOT_MAIN_HAND : ITEM_SLOT_INVALID))
                    return;
                if (shieldequip) {
                    Item tmp = takePaperdollSwapItem(&pParty->activeCharacter().inventory, shieldequip);
                    pParty->activeCharacter().inventory.equip(ITEM_SLOT_OFF_HAND, pParty->takeHoldingItem());
                    pParty->setHoldingItem(tmp);
                    if (!twohandedequip) {
                        return;
                    }
                } else {
                    if (!pParty->activeCharacter().inventory.canEquip(ITEM_SLOT_OFF_HAND)) {
                        pAudioPlayer->playUISound(SOUND_error); // Out of inventory space.
                        return;
                    }
                    if (!twohandedequip) {
                        pParty->activeCharacter().inventory.equip(ITEM_SLOT_OFF_HAND, pParty->takeHoldingItem());
                        return;
                    }
                    Item tmp = takePaperdollSwapItem(&pParty->activeCharacter().inventory, twohandedequip);
                    pParty->activeCharacter().inventory.equip(ITEM_SLOT_OFF_HAND, pParty->takeHoldingItem());
                    pParty->setHoldingItem(tmp);
                }
                return;
            case ITEM_TYPE_SINGLE_HANDED:
            case ITEM_TYPE_WAND:
                if (pParty->activeCharacter().hasUnderwaterSuitEquipped() && !isAncientWeapon(pParty->pPickedItem.itemId)) {
                    pAudioPlayer->playUISound(SOUND_error);
                    return;
                }
                if (!pParty->activeCharacter().HasSkill(pSkillType)) {
                    pParty->activeCharacter().playReaction(SPEECH_CANT_EQUIP);
                    return;
                }
                // dagger at expert or sword at master in left hand
                if (pSkillType == SKILL_DAGGER && (pParty->activeCharacter().getActualSkillValue(SKILL_DAGGER).mastery() >= MASTERY_EXPERT)
                    || pSkillType == SKILL_SWORD && (pParty->activeCharacter().getActualSkillValue(SKILL_SWORD).mastery() >= MASTERY_MASTER)) {
                    if (mouse->position().x >= 560) {
                        if (!twohandedequip) {
                            if (!admitRegisteredPaperdollChange(ITEM_SLOT_OFF_HAND))
                                return;
                            if (shieldequip) {
                                Item tmp = takePaperdollSwapItem(&pParty->activeCharacter().inventory, shieldequip);
                                pParty->activeCharacter().inventory.equip(ITEM_SLOT_OFF_HAND, pParty->takeHoldingItem());
                                pParty->setHoldingItem(tmp);
                                if (pEquipType != ITEM_TYPE_WAND) {
                                    return;
                                }
                                break;
                            }
                            if (!pParty->activeCharacter().inventory.canEquip(ITEM_SLOT_OFF_HAND)) {
                                pAudioPlayer->playUISound(SOUND_error); // Out of inventory space.
                                return;
                            }
                            pParty->activeCharacter().inventory.equip(ITEM_SLOT_OFF_HAND, pParty->takeHoldingItem());
                            if (pEquipType != ITEM_TYPE_WAND) return;
                            break;
                        }
                    }
                }
                if (!admitRegisteredPaperdollChange(ITEM_SLOT_MAIN_HAND))
                    return;
                if (!mainhandequip) {
                    if (!pParty->activeCharacter().inventory.canEquip(ITEM_SLOT_MAIN_HAND)) {
                        pAudioPlayer->playUISound(SOUND_error); // Out of inventory space.
                        return;
                    }
                    pParty->activeCharacter().inventory.equip(ITEM_SLOT_MAIN_HAND, pParty->takeHoldingItem());
                    if (pEquipType != ITEM_TYPE_WAND) return;
                    break;
                }

                {
                    Item tmp = takePaperdollSwapItem(&pParty->activeCharacter().inventory, mainhandequip);
                    pParty->activeCharacter().inventory.equip(ITEM_SLOT_MAIN_HAND, pParty->takeHoldingItem());
                    pParty->setHoldingItem(tmp);
                    break;
                }
            case ITEM_TYPE_TWO_HANDED:
                if (pParty->activeCharacter().hasUnderwaterSuitEquipped()) {
                    pAudioPlayer->playUISound(SOUND_error);
                    return;
                }
                if (!pParty->activeCharacter().HasSkill(pSkillType)) {
                    pParty->activeCharacter().playReaction(SPEECH_CANT_EQUIP);
                    return;
                }
                if (!admitRegisteredPaperdollChange(ITEM_SLOT_MAIN_HAND, ITEM_SLOT_OFF_HAND))
                    return;
                if (mainhandequip) {
                    if (shieldequip) {
                        pAudioPlayer->playUISound(SOUND_error);
                        return;
                    }
                    Item tmp = takePaperdollSwapItem(&pParty->activeCharacter().inventory, mainhandequip);
                    pParty->activeCharacter().inventory.equip(ITEM_SLOT_MAIN_HAND, pParty->takeHoldingItem());
                    pParty->setHoldingItem(tmp);
                } else {
                    if (shieldequip) {
                        Item tmp = takePaperdollSwapItem(&pParty->activeCharacter().inventory, shieldequip);
                        pParty->activeCharacter().inventory.equip(ITEM_SLOT_MAIN_HAND, pParty->takeHoldingItem());
                        pParty->setHoldingItem(tmp);
                    } else if (pParty->activeCharacter().inventory.canEquip(ITEM_SLOT_MAIN_HAND)) {
                        pParty->activeCharacter().inventory.equip(ITEM_SLOT_MAIN_HAND, pParty->takeHoldingItem());
                    } else {
                        pAudioPlayer->playUISound(SOUND_error); // Out of inventory space.
                        return;
                    }
                }
                return;
                //-------------------------------------------------------------------------------
            default:
                pParty->activeCharacter().useItem(pParty->activeCharacterIndex(), false);
                return;
        }
        return;
    }

    // no hold item

    // check if on rings screen - it doesnt use zbuffer
    if (bRingsShownInCharScreen && engine->gameTitle() != GameTitle::MM8) {
        // assume slot width 32 as per inventory
        if (mousex < 490 || mousex > 618) return;

        if (mousey < 88 || mousey > 282) return;

        if (mousex >= amuletx && mousex <= (amuletx + cellSize) &&
            mousey >= amulety && mousey <= (amulety + 2 * cellSize)) {
            // amulet
            // pitem = pParty->activeCharacter().GetAmuletItem(); //9
            pos = ITEM_SLOT_AMULET;
        }

        if (mousex >= glovex && mousex <= (glovex + cellSize) && mousey >= glovey &&
            mousey <= (glovey + 2 * cellSize)) {
            // glove
            // pitem = pParty->activeCharacter().GetGloveItem(); //7
            pos = ITEM_SLOT_GAUNTLETS;
        }

        for (int i = 0; i < 6; ++i) {
            if (mousex >= RingsX[i] && mousex <= (RingsX[i] + cellSize) &&
                mousey >= RingsY[i] && mousey <= (RingsY[i] + cellSize)) {
                // ring
                // pitem = pParty->activeCharacter().GetNthRingItem(i); //10+i
                pos = ringSlot(i);
            }
        }

        InventoryEntry entry;
        if (pos != ITEM_SLOT_INVALID)
            entry = pParty->activeCharacter().inventory.entry(pos);

        if (!entry) return;
        // pParty->activeCharacter().get

        // enchant / recharge item
        if (IsEnchantingInProgress) {
            pSpellInfo = pGUIWindow_CastTargetedSpell->spellInfo();
            pSpellInfo->flags &= ~ON_CAST_TargetedEnchantment;
            pSpellInfo->targetCharacterIndex = pParty->activeCharacterIndex();
            pSpellInfo->targetInventoryIndex = entry.index();

            ptr_50C9A4_ItemToEnchant = entry.get();
            IsEnchantingInProgress = false;
            engine->_messageQueue->clear();
            mouse->SetCursorImage("MICON1");
            AfterEnchClickEventId = UIMSG_Escape;
            AfterEnchClickEventSecondParam = 0;
            AfterEnchClickEventTimeout = Duration::fromRealtimeSeconds(2);
        } else {
            if (!ptr_50C9A4_ItemToEnchant) {
                pParty->setHoldingItem(pParty->activeCharacter().inventory.take(entry));

                // pParty->setHoldingItem(&pParty->activeCharacter().pInventoryItemList[v34
                // - 1]);
                //  pParty->activeCharacter().pEquipment[pParty->activeCharacter().pInventoryItemList[v34
                //  - 1].uBodyAnchor - 1] = 0;
                //  pParty->activeCharacter().pInventoryItemList[v34 -
                //  1].Reset();

                // return
                // &this->pInventoryItemList[this->pEquipment[index] -
                // 1];
            }
        }

        // for (unsigned i = 0; i < 6; ++i)
        //{
        // if (!player->pEquipment.uRings[i])
        //  continue;

        // CharacterUI_DrawItem(pPaperdollRingsX[i], pPaperdollRingsY[i],
        // &player->pInventoryItemList[player->pEquipment.uRings[i] - 1],
        //  player->pEquipment.uRings[i]);
        //}
        // if (player->pEquipment.uAmulet)
        // CharacterUI_DrawItem(493, 91, player->GetAmuletItem(),
        // player->pEquipment.uAmulet);
        // if (player->pEquipment.uGlove)
        // CharacterUI_DrawItem(586, 88, player->GetGloveItem(),
        // player->pEquipment.uGlove);

    } else {  // z picking as before
        int v34 = engine->gameTitle() == GameTitle::MM8 ? mm8PaperdollItemAt(mouse->position()) : equipmentHitMap.query(mouse->position(), -1);
        InventoryEntry entry = pParty->activeCharacter().inventory.entry(v34);

        if (entry) {
            pEquipType = entry->type();
            if (entry->itemId == ITEM_QUEST_WETSUIT) {
                if (engine->IsUnderwater()) {
                    pAudioPlayer->playUISound(SOUND_error);
                    return;
                }
                WetsuitOff(pParty->activeCharacterIndex());
            }

            if (IsEnchantingInProgress) {
                pSpellInfo = pGUIWindow_CastTargetedSpell->spellInfo();
                pSpellInfo->flags &= ~ON_CAST_TargetedEnchantment;
                pSpellInfo->targetCharacterIndex = pParty->activeCharacterIndex();
                pSpellInfo->targetInventoryIndex = entry.index();

                ptr_50C9A4_ItemToEnchant = entry.get();
                IsEnchantingInProgress = false;
                engine->_messageQueue->clear();
                mouse->SetCursorImage("MICON1");
                AfterEnchClickEventId = UIMSG_Escape;
                AfterEnchClickEventSecondParam = 0;
                AfterEnchClickEventTimeout = Duration::fromRealtimeSeconds(2);
            } else {
                if (!ptr_50C9A4_ItemToEnchant) {
                    if (!admitRegisteredPaperdollChange(ITEM_SLOT_INVALID, entry.slot()))
                        return;
                    pParty->setHoldingItem(pParty->activeCharacter().inventory.take(entry));
                }
            }
        } else if (engine->gameTitle() != GameTitle::MM8) {
            if (InventoryEntry entry = pParty->activeCharacter().inventory.entry(ITEM_SLOT_BOW)) {
                pParty->setHoldingItem(pParty->activeCharacter().inventory.take(entry));
            }
        }
    }
}

void CharacterUI_ReleaseButtons() {
    if (dword_507CC0_activ_ch != -1) {
        dword_507CC0_activ_ch = -1;
        std::vector<GUIButton*> to_delete;
        for (GUIButton *pButton : pGUIWindow_CurrentMenu->vButtons) {
            if (pButton->uData & 0x8000) {
                to_delete.push_back(pButton);
            }
        }
        for (GUIButton *pButton : to_delete) {
            pButton->Release();
        }
        for (GUIButton *pButton : pGUIWindow_CurrentMenu->vButtons) {
            if (pButton->msg == UIMSG_InventoryLeftClick) {
                pButton->rect = savedInventoryLeftClickButtonRect;
            }
        }
    }
}

bool ringscreenactive() { return bRingsShownInCharScreen; }
