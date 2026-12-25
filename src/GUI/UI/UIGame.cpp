#include <unordered_map>
#include <unordered_set>
#include <algorithm>
#include <string>
#include <utility>
#include <memory>
#include <vector>

#include "GUI/UI/UIGame.h"
#include "GUI/UI/MM7SessionMods.h"
#include "GUI/UI/MM8ChestLayout.h"

#include "ItemGrid.h"
#include "Application/Game.h"

#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/MM8/MM8Currency.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/BSPModel.h"
#include "Engine/Tables/DecorationTable.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/AtlasLayout.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Localization.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/MapEnumFunctions.h"
#include "Engine/MM6/MM6Portraits.h"
#include "Engine/MM8/MM8Portraits.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Objects/RefillArtifacts.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Objects/NPC.h"
#include "Engine/Party.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/IconFrameTable.h"
#include "Engine/Tables/PortraitFrameTable.h"
#include "Engine/Timer.h"
#include "Engine/TurnEngine/TurnEngine.h"

#include "GUI/GUIButton.h"
#include "GUI/HudFrameResources.h"
#include "GUI/HudPortraitAlertResources.h"
#include "GUI/HudPortraitSelectionResources.h"
#include "GUI/HudVitalBarResources.h"
#include "GUI/MM6HudBookControls.h"
#include "GUI/MM6HudLayout.h"
#include "GUI/MM6TopPanelResources.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/GUIWindow.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/UI/Books/LloydsBook.h"
#include "GUI/UI/Books/MM6TownPortalBook.h"
#include "GUI/UI/Books/MM6LloydsBook.h"
#include "GUI/UI/Books/TownPortalBook.h"
#include "GUI/UI/UICharacter.h"
#include "GUI/UI/MM8SkillScreen.h"
#include "GUI/UI/MM8Spellbook.h"
#include "GUI/UI/MM8Paperdoll.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UIStatusBar.h"
#include "GUI/UI/UISpellbook.h"
#include "GUI/UI/UIMonsterLoot.h"
#include "GUI/UI/MM6Spellbook.h"
#include "GUI/UI/MM6GameMenuLayout.h"
#include "GUI/UI/MM8Hud.h"

#include "Io/InputEnumFunctions.h"
#include "Io/Mouse.h"

#include "Core/Serialization/PlatformKeySerialization.h"

#include "Utility/Math/TrigLut.h"
#include "Utility/Exception.h"

#include "Library/Logger/Logger.h"

std::array<int, 4> pHealthBarPos = {{23, 138, 251, 366}}; // was 22, 137
std::array<int, 4> pManaBarPos = {{102, 217, 331, 447}};
extern const int pHealthManaBarYPos = 402;

std::array<unsigned int, 2> pHiredNPCsIconsOffsetsX = {{489, 559}};
std::array<unsigned int, 2> pHiredNPCsIconsOffsetsY = {{152, 152}};

std::array<Pointi, 14> pPartySpellbuffsUI_XYs = {{
    {477, 247},
    {497, 247},
    {522, 247},
    {542, 247},
    {564, 247},
    {581, 247},
    {614, 247},
    {477, 279},
    {497, 279},
    {522, 279},
    {542, 279},
    {564, 279},
    {589, 279},
    {612, 279}
}};

std::array<uint8_t, 14> pPartySpellbuffsUI_smthns = {
    {14, 1, 10, 4, 7, 2, 9, 3, 6, 15, 8, 3, 12, 0}};

std::array<PartyBuff, 14> spellBuffsAtRightPanel = {
    {PARTY_BUFF_FEATHER_FALL, PARTY_BUFF_RESIST_FIRE, PARTY_BUFF_RESIST_AIR,
     PARTY_BUFF_RESIST_WATER, PARTY_BUFF_RESIST_MIND, PARTY_BUFF_RESIST_EARTH,
     PARTY_BUFF_RESIST_BODY, PARTY_BUFF_HEROISM, PARTY_BUFF_HASTE,
     PARTY_BUFF_SHIELD, PARTY_BUFF_STONE_SKIN, PARTY_BUFF_PROTECTION_FROM_MAGIC,
     PARTY_BUFF_IMMOLATION, PARTY_BUFF_DAY_OF_GODS}};

std::array<int, 8> BtnTurnCoord = {
    {0xA4, 0x5D, 0x16, 0xB, 0x5, 0xD, 0x7, 0x3B}};

GraphicsImage *game_ui_statusbar = nullptr;
GraphicsImage *game_ui_rightframe = nullptr;
GraphicsImage *game_ui_topframe = nullptr;
GraphicsImage *game_ui_leftframe = nullptr;
GraphicsImage *game_ui_bottomframe = nullptr;

GraphicsImage *game_ui_monster_hp_green = nullptr;
GraphicsImage *game_ui_monster_hp_yellow = nullptr;
GraphicsImage *game_ui_monster_hp_red = nullptr;
GraphicsImage *game_ui_monster_hp_background = nullptr;
GraphicsImage *game_ui_monster_hp_border_left = nullptr;
GraphicsImage *game_ui_monster_hp_border_right = nullptr;

GraphicsImage *game_ui_minimap_frame = nullptr;    // 5079D8
GraphicsImage *game_ui_minimap_compass = nullptr;  // 5079B4
std::array<GraphicsImage *, 8> game_ui_minimap_dirs;

GraphicsImage *game_ui_menu_quit = nullptr;
GraphicsImage *game_ui_menu_resume = nullptr;
GraphicsImage *game_ui_menu_controls = nullptr;
GraphicsImage *game_ui_menu_save = nullptr;
GraphicsImage *game_ui_menu_load = nullptr;
GraphicsImage *game_ui_menu_new = nullptr;
GraphicsImage *game_ui_menu_options = nullptr;

GraphicsImage *game_ui_tome_storyline = nullptr;
GraphicsImage *game_ui_tome_calendar = nullptr;
GraphicsImage *game_ui_tome_maps = nullptr;
GraphicsImage *game_ui_tome_autonotes = nullptr;
GraphicsImage *game_ui_tome_quests = nullptr;

GraphicsImage *game_ui_btn_rest = nullptr;
GraphicsImage *game_ui_btn_cast = nullptr;
GraphicsImage *game_ui_btn_zoomin = nullptr;
GraphicsImage *game_ui_btn_zoomout = nullptr;
GraphicsImage *game_ui_btn_quickref = nullptr;
GraphicsImage *game_ui_btn_settings = nullptr;

GraphicsImage *game_ui_menu_options_video_background = nullptr;
GraphicsImage *game_ui_menu_options_video_bloodsplats = nullptr;
GraphicsImage *game_ui_menu_options_video_coloredlights = nullptr;
GraphicsImage *game_ui_menu_options_video_tinting = nullptr;
std::array<GraphicsImage *, 10> game_ui_menu_options_video_gamma_positions;
std::array<GraphicsImage *, 5> game_ui_options_controls;

GraphicsImage *game_ui_evtnpc = nullptr;  // 50795C

std::array<std::array<GraphicsImage *, 56>, 5> game_ui_player_faces;
GraphicsImage *game_ui_player_face_eradicated = nullptr;
GraphicsImage *game_ui_player_face_dead = nullptr;

GraphicsImage *game_ui_player_selection_frame = nullptr;  // 50C98C
GraphicsImage *game_ui_player_alert_yellow = nullptr;     // 5079C8
GraphicsImage *game_ui_player_alert_red = nullptr;        // 5079CC
GraphicsImage *game_ui_player_alert_green = nullptr;      // 5079D0

GraphicsImage *game_ui_bar_red = nullptr;
GraphicsImage *game_ui_bar_yellow = nullptr;
GraphicsImage *game_ui_bar_green = nullptr;
GraphicsImage *game_ui_bar_blue = nullptr;

GraphicsImage *game_ui_playerbuff_pain_reflection = nullptr;
GraphicsImage *game_ui_playerbuff_hammerhands = nullptr;
GraphicsImage *game_ui_playerbuff_preservation = nullptr;
GraphicsImage *game_ui_playerbuff_bless = nullptr;

int game_ui_wizardEye = -1;
int game_ui_torchLight = -1;

bool bFlashHistoryBook;
bool bFlashAutonotesBook;
bool bFlashQuestBook;

static bool bookFlashState = false;
static Time bookFlashTimer;

extern InputAction currently_selected_action_for_binding;  // 506E68
extern std::unordered_set<InputAction> key_map_conflicted;  // 506E6C
extern std::unordered_map<InputAction, PlatformKey> curr_key_map;


GUIWindow_GameMenu::GUIWindow_GameMenu()
    : GUIWindow(WINDOW_GAME_MENU, {0, 0}, render->GetRenderDimensions()) {
    // MM8-Rel.exe reads its options screen from EnglishD.lod (0x4CC088).
    game_ui_menu_options = engine->gameTitle() == GameTitle::MM8 ? assets->getLocalizedIcon("options") : assets->getIcon("options");
    if (engine->gameTitle() == GameTitle::MM8) {
        engine->_statusBar->clearAll(); // MM8-Rel.exe 0x4CBD88 empties both status strings as the menu opens.
        // MM8-Rel.exe 0x4CBD0F creates six separate EnglishD button images on the full options canvas.
        auto button = [this](std::string_view id, std::string_view stem, Pointi position,
                             UIMessageType message, InputAction action, std::string_view label) {
            GraphicsImage *up = assets->getLocalizedIcon(std::string(stem) + "U");
            GraphicsImage *down = assets->getLocalizedIcon(std::string(stem) + "D");
            GraphicsImage *hover = assets->getLocalizedIcon(std::string(stem) + "H");
            const Sizei size = up->size();
            // OnButtonClick uses texture zero for the pressed frame.
            return CreateButton(std::string(id), position, {size.w - 1, size.h - 1}, BUTTON_TYPE_NORMAL,
                                0, message, 0, action, label, {down, up, hover});
        };
        pBtn_NewGame = button("GameMenu_NewGame", "bt_New", {71, 155}, UIMSG_StartNewGame,
                              INPUT_ACTION_NEW_GAME, localization->str(LSTR_NEW_GAME));
        pBtn_SaveGame = button("GameMenu_SaveGame", "bu_Save", {71, 249}, UIMSG_Game_OpenSaveGameDialog,
                               INPUT_ACTION_SAVE_GAME, localization->str(LSTR_SAVE_GAME));
        pBtn_LoadGame = button("GameMenu_LoadGame", "bu_Load", {71, 342}, UIMSG_Game_OpenLoadGameDialog,
                               INPUT_ACTION_LOAD_GAME, localization->str(LSTR_LOAD_GAME));
        pBtn_GameControls = button("GameMenu_Controls", "bt_Cont", {353, 155}, UIMSG_Game_OpenOptionsDialog,
                                   INPUT_ACTION_OPEN_CONTROLS, localization->str(LSTR_SOUND_KEYBOARD_GAME_OPTIONS));
        pBtn_QuitGame = button("GameMenu_Quit", "bt_Quit", {353, 249}, UIMSG_Quit,
                               INPUT_ACTION_EXIT_GAME, localization->str(LSTR_QUIT));
        pBtn_Resume = button("GameMenu_Resume", "bu_Rtrn", {353, 342}, UIMSG_GameMenu_ReturnToGame,
                             INPUT_ACTION_BACK_TO_GAME, localization->str(LSTR_RETURN_TO_GAME));
        // This status page also owns independently selectable features, including Storage with Fortune's Turn off.
        CreateButton("GameMenu_SessionMods", {213, 438}, {213, 25}, BUTTON_TYPE_NORMAL, 0,
                     UIMSG_OpenMM7SessionMods, 0, INPUT_ACTION_INVALID, "Session mods");
        setKeyboardControlGroup(static_cast<int>(vButtons.size()), false, 0, 0);
        return;
    }
    game_ui_menu_new = assets->getIcon("new1");
    game_ui_menu_load = assets->getIcon("load1");
    game_ui_menu_save = assets->getIcon("save1");
    game_ui_menu_controls = assets->getIcon(engine->gameTitle() == GameTitle::MM6 ? "control1" : "controls1");
    game_ui_menu_resume = assets->getIcon("resume1");
    game_ui_menu_quit = assets->getIcon("quit1");

    if (engine->gameTitle() == GameTitle::MM6) {
        auto button = [this](std::string_view id, const Recti &rect, UIMessageType msg, InputAction action, std::string_view label, GraphicsImage *pressed) {
            return CreateButton(std::string(id), rect.topLeft(), {rect.w - 1, rect.h - 1}, BUTTON_TYPE_NORMAL, 0, msg, 0, action, label, {pressed});
        };
        pBtn_Resume = button("GameMenu_Resume", mm6GameMenuResumeRect, UIMSG_GameMenu_ReturnToGame, INPUT_ACTION_BACK_TO_GAME,
                             localization->str(LSTR_RETURN_TO_GAME), game_ui_menu_resume);
        pBtn_NewGame = button("GameMenu_NewGame", mm6GameMenuNewRect, UIMSG_StartNewGame, INPUT_ACTION_NEW_GAME,
                              localization->str(LSTR_NEW_GAME), game_ui_menu_new);
        pBtn_LoadGame = button("GameMenu_LoadGame", mm6GameMenuLoadRect, UIMSG_Game_OpenLoadGameDialog, INPUT_ACTION_LOAD_GAME,
                               localization->str(LSTR_LOAD_GAME), game_ui_menu_load);
        pBtn_SaveGame = button("GameMenu_SaveGame", mm6GameMenuSaveRect, UIMSG_Game_OpenSaveGameDialog, INPUT_ACTION_SAVE_GAME,
                               localization->str(LSTR_SAVE_GAME), game_ui_menu_save);
        pBtn_GameControls = button("GameMenu_Controls", mm6GameMenuControlsRect, UIMSG_Game_OpenOptionsDialog, INPUT_ACTION_OPEN_CONTROLS,
                                   localization->str(LSTR_SOUND_KEYBOARD_GAME_OPTIONS), game_ui_menu_controls);
        pBtn_QuitGame = button("GameMenu_Quit", mm6GameMenuQuitRect, UIMSG_Quit, INPUT_ACTION_EXIT_GAME, localization->str(LSTR_QUIT),
                               game_ui_menu_quit);
        setKeyboardControlGroup(6, false, 0, 0);
        return;
    }

    pBtn_NewGame = CreateButton({0x13u, 0x9Bu}, {0xD6u, 0x28u}, BUTTON_TYPE_NORMAL, 0,
        UIMSG_StartNewGame, 0, INPUT_ACTION_NEW_GAME, localization->str(LSTR_NEW_GAME), {game_ui_menu_new});
    pBtn_SaveGame = CreateButton("GameMenu_SaveGame", {0x13u, 0xD1u}, {0xD6u, 0x28u}, BUTTON_TYPE_NORMAL, 0,
        UIMSG_Game_OpenSaveGameDialog, 0, INPUT_ACTION_SAVE_GAME, localization->str(LSTR_SAVE_GAME), {game_ui_menu_save});
    pBtn_LoadGame = CreateButton("GameMenu_LoadGame", {19, 263}, {0xD6u, 0x28u}, BUTTON_TYPE_NORMAL, 0,
        UIMSG_Game_OpenLoadGameDialog, 0, INPUT_ACTION_LOAD_GAME, localization->str(LSTR_LOAD_GAME), {game_ui_menu_load});
    pBtn_GameControls = CreateButton({241, 155}, {214, 40}, BUTTON_TYPE_NORMAL, 0,
        UIMSG_Game_OpenOptionsDialog, 0, INPUT_ACTION_OPEN_OPTIONS, localization->str(LSTR_SOUND_KEYBOARD_GAME_OPTIONS), {game_ui_menu_controls});
    pBtn_QuitGame = CreateButton("GameMenu_Quit", {241, 209}, {214, 40}, BUTTON_TYPE_NORMAL, 0,
        UIMSG_Quit, 0, INPUT_ACTION_EXIT_GAME, localization->str(LSTR_QUIT), {game_ui_menu_quit});
    pBtn_Resume = CreateButton({241, 263}, {214, 40}, BUTTON_TYPE_NORMAL, 0,
        UIMSG_GameMenu_ReturnToGame, 0, INPUT_ACTION_BACK_TO_GAME, localization->str(LSTR_RETURN_TO_GAME), {game_ui_menu_resume});

    CreateButton("GameMenu_SessionMods", {19, 315}, {214, 26}, BUTTON_TYPE_NORMAL, 0,
                 UIMSG_OpenMM7SessionMods, 0, INPUT_ACTION_INVALID, "Session mods");
    setKeyboardControlGroup(7, false, 0, 0);
}

void GUIWindow_GameMenu::Update() {
    if (engine->gameTitle() == GameTitle::MM8) {
        // The native options background is 640x480 at (0, 0), independent of the world viewport.
        render->DrawQuad2D(game_ui_menu_options, {0, 0});
        for (GUIButton *button : vButtons) {
            if (button->id == "GameMenu_SessionMods") {
                if (engine->_statusBar->get().empty()) // The status line takes the same strip.
                    drawMM7SessionModsButton();
                continue;
            }
            const size_t texture = button->field_2C_is_pushed ? 0 : button->Contains(mouse->position()) ? 2 : 1;
            render->DrawQuad2D(button->vTextures[texture], button->rect.topLeft());
            button->field_2C_is_pushed = false;
        }
        return;
    }
    // -----------------------------------
    // 004156F0 GUI_UpdateWindows --- part
    render->DrawQuad2D(game_ui_menu_options, pViewport.topLeft());
    if (engine->gameTitle() == GameTitle::MM6) {
        for (GUIButton *button : vButtons) {
            if (button->field_2C_is_pushed) {
                render->DrawQuad2D(button->vTextures[0], button->rect.topLeft());
                button->field_2C_is_pushed = false;
            }
        }
    } else {
        drawMM7SessionModsButton();
    }
}

//----- (00491CB5) --------------------------------------------------------
static std::string playerPortraitStem(int face) {
    if (engine->gameTitle() == GameTitle::MM8)
        return mm8::portraitRules().stems.at(face);
    if (engine->gameTitle() == GameTitle::MM6) {
        if (auto stem = mm6::portraitStem(face))
            return *stem;
        MM_WARNING("Invalid MM6 portrait face index: {}", face);
        return *mm6::portraitStem(0);
    }
    return pPlayerPortraitsNames[face];
}

void GameUI_LoadPlayerPortraitsAndVoices() {
    if (pParty->pCharacters.size() > game_ui_player_faces.size())
        throw Exception("Party has {} members, the HUD has {} portrait slots", pParty->pCharacters.size(), game_ui_player_faces.size());
    for (unsigned i = 0; i < pParty->pCharacters.size(); ++i)
        GameUI_ReloadPlayerPortraits(i, pParty->pCharacters[i].uCurrentFace);

    game_ui_player_face_eradicated =
        assets->getIcon("ERADCATE");
    game_ui_player_face_dead = assets->getIcon("DEAD");
    /*
        if (SoundSetAction[24][0])
        {
            for (unsigned i = 0; i < 4; ++i)
            {
                pSoundList->LoadSound(2 * (SoundSetAction[24][0] + 50 *
       pParty->pCharacters[i].uVoiceID) + 4998, 0); pSoundList->LoadSound(2 *
       (SoundSetAction[24][0] + 50 * pParty->pCharacters[i].uVoiceID) + 4999, 0);
            }
        }
    */
}

//----- (00491DE7) --------------------------------------------------------
void GameUI_ReloadPlayerPortraits(int player_id, int face_id) {  // the transition from the zombies to the normal state
    const unsigned frameCount = engine->gameTitle() == GameTitle::MM6 ? mm6::kPortraitFrameCount : 56;
    const std::string stem = playerPortraitStem(face_id);
    if (engine->gameTitle() == GameTitle::MM8 && engine->config->gameplay.FixMM8MissingPortraitFallbacks.value() &&
        face_id >= mm8::kClassFaceCount && !engine->resources()->hasArchiveIcon(stem + "01")) {
        game_ui_player_faces.at(player_id).fill(assets->getIcon("pending"));
        return;
    }
    for (unsigned i = 0; i < frameCount; ++i) {
        auto filename =
            fmt::format("{}{:02}", stem, stem.starts_with("mm8-minotaur/") ? std::min(i + 1, 53u) : i + 1);
        game_ui_player_faces.at(player_id)[i] =
            assets->getIcon(filename);
    }
    for (unsigned i = frameCount; i < game_ui_player_faces[player_id].size(); ++i)
        game_ui_player_faces[player_id][i] = game_ui_player_faces[player_id][0];
}

//----- (00414D24) --------------------------------------------------------
static Color GameMenuUI_GetKeyBindingColor(InputAction action) {
    if (currently_selected_action_for_binding == action) {
        // TODO(pskelton): #time check tickcount usage here
        if (platform->tickCount() % 1000 < 500)
            return ui_gamemenu_keys_key_selection_blink_color_1;
        else
            return ui_gamemenu_keys_key_selection_blink_color_2;
    } else if (key_map_conflicted.contains(action)) {
        int intensity;

        int time = platform->tickCount() % 800;
        if (time < 400)
            intensity = -70 + 70 * time / 400;
        else
            intensity = +70 - 70 * time / 800;

        return Color(185 + intensity, 40 + intensity / 4, 40 + intensity / 4);
    }

    return engine->gameTitle() == GameTitle::MM8 ? colorTable.Black : ui_gamemenu_keys_key_default_color;
}

// Text buttons also work with MM6's native assets, which have no keybindings panel.
static void drawKeyBindingsButton(Recti rect, std::string_view label) {
    render->FillRect(rect, colorTable.Tacha);
    render->FillRect({rect.x + 2, rect.y + 2, rect.w - 4, rect.h - 4}, colorTable.Cioccolato);
    GUIFont *font = assets->pFontLucida.get();
    GUIWindow::DrawText(font, {rect.x + font->AlignText_Center(rect.w, label), rect.y + (rect.h - font->GetHeight()) / 2},
                        colorTable.PaleCanary, label, {0, 0, 640, 480});
}

static GUIButton *createMM8OptionsButton(GUIWindow *window, std::string_view id, Pointi position, Sizei size,
                                        UIMessageType message, int param, std::string_view stem, bool hover = true) {
    std::vector<GraphicsImage *> textures = {
        assets->getLocalizedIcon(std::string(stem) + "U"), assets->getLocalizedIcon(std::string(stem) + "D")
    };
    if (hover)
        textures.push_back(assets->getLocalizedIcon(std::string(stem) + "H"));
    return window->CreateButton(std::string(id), position, size, BUTTON_TYPE_NORMAL, 0, message, param,
                                INPUT_ACTION_INVALID, "", textures);
}

static void drawMM8OptionsButton(GUIButton *button, bool selected = false) {
    if (button->vTextures.size() < 2)
        return;
    size_t texture = 0;
    if (selected || button->field_2C_is_pushed)
        texture = 1;
    else if (button->vTextures.size() > 2 && button->rect.contains(mouse->position()))
        texture = 2;
    render->DrawQuad2D(button->vTextures[texture], button->rect.topLeft());
    button->field_2C_is_pushed = false;
}

static constexpr std::array<int, 7> mm8KeyRowY = {154, 177, 203, 226, 251, 274, 299};

GUIWindow_GameKeyBindings::GUIWindow_GameKeyBindings()
    : GUIWindow(WINDOW_KEY_MAPPING_OPTIONS, {0, 0}, render->GetPresentDimensions()) {
    if (engine->gameTitle() == GameTitle::MM7) {
        game_ui_options_controls[0] = assets->getIcon("optkb");
        game_ui_options_controls[1] = assets->getIcon("optkb_h");
        game_ui_options_controls[2] = assets->getIcon("resume1");
        game_ui_options_controls[3] = assets->getIcon("optkb_1");
        game_ui_options_controls[4] = assets->getIcon("optkb_2");
    } else if (engine->gameTitle() == GameTitle::MM8) {
        game_ui_options_controls[0] = assets->getLocalizedIcon("optkb");
    }

    if (engine->gameTitle() == GameTitle::MM8) {
        // MM8-Rel.exe 0x4D26EC: native language art and full-screen keyboard layout.
        createMM8OptionsButton(this, "KeyBinding_Resume", {336, 362}, {222, 43}, UIMSG_Escape, 0, "bt_Rtrn");
        createMM8OptionsButton(this, "KeyBinding_Page1", {111, 337}, {91, 27}, UIMSG_SelectKeyPage1, 0, "bt_P1");
        createMM8OptionsButton(this, "KeyBinding_Page2", {208, 337}, {91, 27}, UIMSG_SelectKeyPage2, 0, "bt_P2");
        createMM8OptionsButton(this, "KeyBinding_Default", {209, 380}, {105, 37}, UIMSG_ResetKeyMapping, 0, "bt_Dflt");
        createMM8OptionsButton(this, "KeyBinding_Controls", {97, 380}, {105, 37}, UIMSG_Game_OpenOptionsDialog, 0, "bt_back");
        for (int column = 0; column < 2; ++column)
            for (int row = 0; row < 7; ++row)
                CreateButton(fmt::format("KeyBinding_Row{}", column * 7 + row), {column == 0 ? 95 : 338, mm8KeyRowY[row]},
                             {218, 17}, BUTTON_TYPE_NORMAL, 0, UIMSG_ChangeKeyButton, column * 7 + row);
    } else {
        CreateButton("KeyBinding_Resume", {241, 302}, {214, 40}, BUTTON_TYPE_NORMAL, 0, UIMSG_Escape, 0);

        CreateButton("KeyBinding_Page1", {19, 302}, {108, 20}, BUTTON_TYPE_NORMAL, 0, UIMSG_SelectKeyPage1, 0);
        CreateButton("KeyBinding_Page2", {127, 302}, {108, 20}, BUTTON_TYPE_NORMAL, 0, UIMSG_SelectKeyPage2, 0);
        CreateButton("KeyBinding_Default", {127, 324}, {108, 20}, BUTTON_TYPE_NORMAL, 0, UIMSG_ResetKeyMapping, 0);
        CreateButton("KeyBinding_Controls", {19, 324}, {108, 20}, BUTTON_TYPE_NORMAL, 0, UIMSG_Game_OpenOptionsDialog, 0);

        // Keep the clickable row aligned with its label on both pages.
        for (int column = 0; column < 2; ++column)
            for (int row = 0; row < 7; ++row)
                CreateButton(fmt::format("KeyBinding_Row{}", column * 7 + row), {column == 0 ? 127 : 350, 142 + row * 21},
                             {100, 20}, BUTTON_TYPE_NORMAL, 0, UIMSG_ChangeKeyButton, column * 7 + row);
    }

    currently_selected_action_for_binding = INPUT_ACTION_INVALID;
    KeyboardPageNum = 1;

    key_map_conflicted.clear();
    curr_key_map = keyboardActionMapping->currentKeybindings(KEYBINDINGS_CONFIGURABLE);
}

//----- (004142D3) --------------------------------------------------------
void GUIWindow_GameKeyBindings::Update() {
    // int v4;  // ecx@7
    // int v5;  // eax@8

    if (pGUIWindow_CurrentMenu->keyboard_input_status == WINDOW_INPUT_CONFIRMED) {
        InputAction action = currently_selected_action_for_binding;
        PlatformKey newKey = keyboardInputHandler->LastPressedKey();
        curr_key_map[action] = newKey;

        engine->_statusBar->clearAll();

        key_map_conflicted.clear();

        bool anyConflicts = false;
        for (auto x : curr_key_map) {
            for (auto y : curr_key_map) {
                if (x.first != y.first && x.second == y.second) {
                    key_map_conflicted.insert(x.first);
                    key_map_conflicted.insert(y.first);
                    anyConflicts = true;
                }
            }
        }

        if (anyConflicts)
            engine->_statusBar->setEvent(LSTR_KEY_CONFLICT);
        else
            engine->_statusBar->clearAll();

        keyboardInputHandler->EndTextInput();
        currently_selected_action_for_binding = INPUT_ACTION_INVALID;
    }
    if (engine->gameTitle() == GameTitle::MM6) {
        render->DrawQuad2D(game_ui_menu_options, {8, 8});
        render->FillRect({8, 132, 460, 214}, colorTable.Cioccolato);
        drawKeyBindingsButton({19, 302, 108, 20}, "Page 1");
        drawKeyBindingsButton({127, 302, 108, 20}, "Page 2");
        drawKeyBindingsButton({19, 324, 108, 20}, "Controls");
        drawKeyBindingsButton({127, 324, 108, 20}, "Default");
        drawKeyBindingsButton({241, 302, 214, 40}, "Resume game");
    } else if (engine->gameTitle() == GameTitle::MM8) {
        render->DrawQuad2D(game_ui_options_controls[0], {0, 0});
        for (GUIButton *button : vButtons)
            drawMM8OptionsButton(button,
                (button->id == "KeyBinding_Page1" && KeyboardPageNum == 1) ||
                (button->id == "KeyBinding_Page2" && KeyboardPageNum == 2));
    } else {
        render->DrawQuad2D(game_ui_options_controls[0], {8, 8});
        render->DrawQuad2D(game_ui_options_controls[KeyboardPageNum == 1 ? 3 : 4],
                           {KeyboardPageNum == 1 ? 19 : 127, 302});
    }

    const int base_controls_offset = KeyboardPageNum == 1 ? 0 : 14;

    for (int i = 0; i < 7; ++i) {
        InputAction action1 = (InputAction)(base_controls_offset + i);
        const bool mm8 = engine->gameTitle() == GameTitle::MM8;
        const int y = mm8 ? mm8KeyRowY[i] : 142 + i * 21;
        const Color actionColor = mm8 ? colorTable.Black : ui_gamemenu_keys_action_name_color;
        DrawText(assets->pFontLucida.get(), {mm8 ? 97 : 23, y}, actionColor, GetDisplayName(action1), pGUIWindow_CurrentMenu->frameRect);
        DrawText(assets->pFontLucida.get(), {mm8 ? 208 : 127, y}, GameMenuUI_GetKeyBindingColor(action1), GetDisplayName(curr_key_map[action1]), pGUIWindow_CurrentMenu->frameRect);

        int j = i + 7;
        InputAction action2 = (InputAction)(base_controls_offset + j);
        DrawText(assets->pFontLucida.get(), {mm8 ? 340 : 247, y}, actionColor, GetDisplayName(action2), pGUIWindow_CurrentMenu->frameRect);
        DrawText(assets->pFontLucida.get(), {mm8 ? 452 : 350, y}, GameMenuUI_GetKeyBindingColor(action2), GetDisplayName(curr_key_map[action2]), pGUIWindow_CurrentMenu->frameRect);
    }
}

GUIWindow_GameVideoOptions::GUIWindow_GameVideoOptions()
    : GUIWindow(WINDOW_VIDEO_OPTIONS, {0, 0}, render->GetRenderDimensions()) {
    // -------------------------------------
    // GameMenuUI_OptionsVideo_Load --- part
    if (engine->gameTitle() == GameTitle::MM8) {
        game_ui_menu_options_video_background = assets->getLocalizedIcon("optvid");
        const std::array<std::string_view, 10> levels = {
            "convol10", "convol20", "convol30", "convol40", "convol50", "convol60", "convol70", "convol80", "convol90", "convol00"
        };
        for (size_t i = 0; i < levels.size(); ++i)
            game_ui_menu_options_video_gamma_positions[i] = assets->getIcon(levels[i]);
        // The full MM8 plate already contains the arrow frames and ten 20px cells. MM8 ships no pressed arrow art.
        pBtn_SliderLeft = CreateButton("Video_GammaDecrease", {65, 202}, {16, 17}, BUTTON_TYPE_NORMAL, 0,
            UIMSG_ChangeGammaLevel, 4);
        CreateButton("Video_GammaSlider", {84, 201}, {199, 20}, BUTTON_TYPE_NORMAL, 0, UIMSG_ChangeGammaLevel, 0);
        pBtn_SliderRight = CreateButton("Video_GammaIncrease", {284, 202}, {16, 17}, BUTTON_TYPE_NORMAL, 0,
            UIMSG_ChangeGammaLevel, 5);
        createMM8OptionsButton(this, "Video_BloodSplats", {65, 354}, {235, 24}, UIMSG_ToggleBloodsplats, 0, "bl_blsp", false);
        createMM8OptionsButton(this, "Video_ColoredLights", {65, 383}, {235, 24}, UIMSG_ToggleColoredLights, 0, "bl_colt", false);
        createMM8OptionsButton(this, "Video_Tinting", {65, 411}, {235, 24}, UIMSG_ToggleTint, 0, "bl_tint", false);
        createMM8OptionsButton(this, "Video_Return", {349, 380}, {231, 54}, UIMSG_Escape, 0, "bt_Rtrn");
        gamma_preview_image = GraphicsImage::Create(render->MakeViewportScreenshot(276, 174));
        return;
    }
    game_ui_menu_options_video_background = assets->getIcon("optvid");
    game_ui_menu_options_video_bloodsplats = assets->getIcon("opvdH-bs");
    game_ui_menu_options_video_coloredlights = assets->getIcon("opvdH-cl");
    game_ui_menu_options_video_tinting = assets->getIcon("opvdH-tn");

    game_ui_menu_options_video_gamma_positions[0] = assets->getIcon("convol10");
    game_ui_menu_options_video_gamma_positions[1] = assets->getIcon("convol20");
    game_ui_menu_options_video_gamma_positions[2] = assets->getIcon("convol30");
    game_ui_menu_options_video_gamma_positions[3] = assets->getIcon("convol40");
    game_ui_menu_options_video_gamma_positions[4] = assets->getIcon("convol50");
    game_ui_menu_options_video_gamma_positions[5] = assets->getIcon("convol60");
    game_ui_menu_options_video_gamma_positions[6] = assets->getIcon("convol70");
    game_ui_menu_options_video_gamma_positions[7] = assets->getIcon("convol80");
    game_ui_menu_options_video_gamma_positions[8] = assets->getIcon("convol90");
    game_ui_menu_options_video_gamma_positions[9] = assets->getIcon("convol00");
    // not_available_bloodsplats_texture_id =
    // pIcons_LOD->LoadTexture("opvdG-bs", TEXTURE_16BIT_PALETTE);
    // not_available_us_colored_lights_texture_id =
    // pIcons_LOD->LoadTexture("opvdG-cl", TEXTURE_16BIT_PALETTE);
    // not_available_tinting_texture_id = pIcons_LOD->LoadTexture("opvdG-tn",
    // TEXTURE_16BIT_PALETTE);

    CreateButton({0xF1u, 0x12Eu}, {0xD6u, 0x28u}, BUTTON_TYPE_NORMAL, 0, UIMSG_Escape, 0);

    // gamma buttons
    pBtn_SliderLeft = CreateButton({21, 161}, {17, 17}, BUTTON_TYPE_NORMAL, 0, UIMSG_ChangeGammaLevel, 4, INPUT_ACTION_INVALID, "", { options_menu_skin.uTextureID_ArrowLeft }); // -
    CreateButton({42, 160}, {170, 17}, BUTTON_TYPE_NORMAL, 0, UIMSG_ChangeGammaLevel, 0);
    pBtn_SliderRight = CreateButton({213, 161}, {17, 17}, BUTTON_TYPE_NORMAL, 0, UIMSG_ChangeGammaLevel, 5, INPUT_ACTION_INVALID, "", { options_menu_skin.uTextureID_ArrowRight }); // +

    // if ( render->pRenderD3D )
    {
        CreateButton({0x13u, 0x118u}, {0xD6u, 0x12u}, BUTTON_TYPE_NORMAL, 0, UIMSG_ToggleBloodsplats, 0);
        CreateButton({0x13u, 0x12Eu}, {0xD6u, 0x12u}, BUTTON_TYPE_NORMAL, 0, UIMSG_ToggleColoredLights, 0);
        CreateButton({0x13u, 0x144u}, {0xD6u, 0x12u}, BUTTON_TYPE_NORMAL, 0, UIMSG_ToggleTint, 0);
    }

    // update gamma preview
    gamma_preview_image = GraphicsImage::Create(render->MakeViewportScreenshot(155, 117));
}

//----- (00414D9A) --------------------------------------------------------
void GUIWindow_GameVideoOptions::Update() {
    // -----------------------------------
    // 004156F0 GUI_UpdateWindows --- part
    int gammalevel = engine->config->graphics.Gamma.value();
    if (engine->gameTitle() == GameTitle::MM8) {
        render->DrawQuad2D(game_ui_menu_options_video_background, {0, 0});
        render->DrawQuad2D(assets->getLocalizedIcon("bl_brite"), {69, 153});
        render->DrawQuad2D(assets->getLocalizedIcon("bl_prevu"), {350, 153});
        render->DrawQuad2D(game_ui_menu_options_video_gamma_positions[gammalevel], {84 + 20 * gammalevel, 202});
        if (gamma_preview_image)
            render->DrawQuad2D(gamma_preview_image.get(), {326, 194});
        DrawTitleText(assets->pFontSmallnum.get(), 0, 8, colorTable.Black,
            localization->str(LSTR_GAMMA_CONTROLS_THE_RELATIVE_BRIGHTNESS), 3, {64, 225, 238, 118});
        for (GUIButton *button : vButtons) {
            bool enabled;
            switch (button->msg) {
            case UIMSG_ToggleBloodsplats: enabled = engine->config->graphics.BloodSplats.value(); break;
            case UIMSG_ToggleColoredLights: enabled = engine->config->graphics.ColoredLights.value(); break;
            case UIMSG_ToggleTint: enabled = engine->config->graphics.Tinting.value(); break;
            default:
                if (button->id == "Video_Return") {
                    const size_t image = button->field_2C_is_pushed ? 1 : button->rect.contains(mouse->position()) ? 2 : 0;
                    GraphicsImage *face = button->vTextures[image];
                    const Pointi padding((button->rect.w - face->width()) / 2, (button->rect.h - face->height()) / 2);
                    render->DrawQuad2D(face, button->rect.topLeft() + padding);
                    button->field_2C_is_pushed = false;
                }
                continue;
            }
            // Native U is gold/enabled; D is the gray off state, not an MM7 checkmark overlay.
            render->DrawQuad2D(button->vTextures[enabled ? 0 : 1], button->rect.topLeft());
        }
        return;
    }

    render->DrawQuad2D(game_ui_menu_options_video_background, {8, 8});  // draw base texture
    // if ( !render->bWindowMode && render->IsGammaSupported() )
    {
        render->DrawQuad2D(game_ui_menu_options_video_gamma_positions[gammalevel], {17 * gammalevel + 42, 162});

        if (gamma_preview_image)
            render->DrawQuad2D(gamma_preview_image.get(), {274, 169});

        Recti msg_window(22, 190, 211, 79);
        DrawTitleText(
            assets->pFontSmallnum.get(), 0, 0, ui_gamemenu_video_gamma_title_color,
            localization->str(LSTR_GAMMA_CONTROLS_THE_RELATIVE_BRIGHTNESS), 3, msg_window
        );
    }

    if (engine->config->graphics.BloodSplats.value())
        render->DrawQuad2D(game_ui_menu_options_video_bloodsplats, {20, 281});
    if (engine->config->graphics.ColoredLights.value())
        render->DrawQuad2D(game_ui_menu_options_video_coloredlights, {20, 303});
    if (engine->config->graphics.Tinting.value())
        render->DrawQuad2D(game_ui_menu_options_video_tinting, {20, 325});
}

OptionsMenuSkin options_menu_skin;  // 507C60

GUIWindow_GameOptions::GUIWindow_GameOptions()
    : GUIWindow(WINDOW_GAME_OPTIONS, {0, 0}, render->GetRenderDimensions()) {
    if (engine->gameTitle() == GameTitle::MM8) {
        options_menu_skin.uTextureID_Background = assets->getLocalizedIcon("ControlBG");
        const std::array<std::string_view, 10> volumes = {
            "convol10", "convol20", "convol30", "convol40", "convol50", "convol60", "convol70", "convol80", "convol90", "convol00"
        };
        for (size_t i = 0; i < volumes.size(); ++i)
            options_menu_skin.uTextureID_SoundLevels[i] = assets->getIcon(volumes[i]);
        createMM8OptionsButton(this, "Controls_KeyBindings", {80, 166}, {227, 50}, UIMSG_OpenKeyMappingOptions, 0, "bt_cfkb");
        createMM8OptionsButton(this, "Controls_Video", {80, 236}, {227, 50}, UIMSG_OpenVideoOptions, 0, "bt_vdop");
        createMM8OptionsButton(this, "Controls_Resume", {337, 377}, {222, 43}, UIMSG_Escape, 0, "bt_Rtrn");
        createMM8OptionsButton(this, "Controls_Turn16", {78, 341}, {59, 24}, UIMSG_SetTurnSpeed, 128, "bt_16x", false);
        createMM8OptionsButton(this, "Controls_Turn32", {143, 341}, {58, 24}, UIMSG_SetTurnSpeed, 64, "bt_32x", false);
        createMM8OptionsButton(this, "Controls_TurnSmooth", {207, 341}, {104, 24}, UIMSG_SetTurnSpeed, 0, "bt_Smoo", false);
        createMM8OptionsButton(this, "Controls_WalkSound", {78, 376}, {115, 24}, UIMSG_ToggleWalkSound, 0, "bt_Wksd", false);
        createMM8OptionsButton(this, "Controls_ShowDamage", {199, 376}, {113, 24}, UIMSG_ToggleShowDamage, 0, "bt_Hits", false);
        createMM8OptionsButton(this, "Controls_AlwaysRun", {78, 404}, {115, 24}, UIMSG_ToggleAlwaysRun, 0, "bt_Run", false);
        createMM8OptionsButton(this, "Controls_Flip", {199, 404}, {113, 24}, UIMSG_ToggleFlipOnExit, 0, "bt_Flip", false);
        const std::array<std::pair<int, UIMessageType>, 3> sliders = {{
            {203, UIMSG_ChangeSoundVolume}, {274, UIMSG_ChangeMusicVolume}, {344, UIMSG_ChangeVoiceVolume}
        }};
        for (const auto &[y, message] : sliders) {
            pBtn_SliderLeft = CreateButton({337, y}, {16, 18}, BUTTON_TYPE_NORMAL, 0, message, 4);
            pBtn_SliderRight = CreateButton({551, y}, {16, 18}, BUTTON_TYPE_NORMAL, 0, message, 5);
            CreateButton({356, y}, {194, 18}, BUTTON_TYPE_NORMAL, 0, message, 0);
        }
        return;
    }
    options_menu_skin.uTextureID_Background = assets->getIcon("ControlBG");
    options_menu_skin.uTextureID_TurnSpeed[2] = assets->getIcon("con_16x");
    options_menu_skin.uTextureID_TurnSpeed[1] = assets->getIcon("con_32x");
    options_menu_skin.uTextureID_TurnSpeed[0] = assets->getIcon("con_Smoo");
    options_menu_skin.uTextureID_ArrowLeft = assets->getIcon("con_ArrL");
    options_menu_skin.uTextureID_ArrowRight = assets->getIcon("con_ArrR");
    options_menu_skin.uTextureID_SoundLevels[0] = assets->getIcon("convol10");
    options_menu_skin.uTextureID_SoundLevels[1] = assets->getIcon("convol20");
    options_menu_skin.uTextureID_SoundLevels[2] = assets->getIcon("convol30");
    options_menu_skin.uTextureID_SoundLevels[3] = assets->getIcon("convol40");
    options_menu_skin.uTextureID_SoundLevels[4] = assets->getIcon("convol50");
    options_menu_skin.uTextureID_SoundLevels[5] = assets->getIcon("convol60");
    options_menu_skin.uTextureID_SoundLevels[6] = assets->getIcon("convol70");
    options_menu_skin.uTextureID_SoundLevels[7] = assets->getIcon("convol80");
    options_menu_skin.uTextureID_SoundLevels[8] = assets->getIcon("convol90");
    options_menu_skin.uTextureID_SoundLevels[9] = assets->getIcon("convol00");
    options_menu_skin.uTextureID_FlipOnExit = assets->getIcon("option04");
    options_menu_skin.uTextureID_AlwaysRun = assets->getIcon("option03");
    options_menu_skin.uTextureID_ShowDamage = assets->getIcon("option02");
    options_menu_skin.uTextureID_WalkSound = assets->getIcon("option01");

    if (engine->gameTitle() == GameTitle::MM6) {
        options_menu_skin.uTextureID_ShowDamage = assets->getIcon("con_X"); // MM6 marks both check boxes with con_X.
        options_menu_skin.uTextureID_WalkSound = options_menu_skin.uTextureID_ShowDamage;
        options_menu_skin.uTextureID_FlipOnExit = nullptr;
        options_menu_skin.uTextureID_AlwaysRun = nullptr;
        _mm6DetailHigh = assets->getIcon("con_High");
        createMM6Buttons();
        return;
    }

    CreateButton({22, 270}, options_menu_skin.uTextureID_TurnSpeed[2]->size(), BUTTON_TYPE_NORMAL, 0,
                 UIMSG_SetTurnSpeed, 0x80);
    CreateButton({93, 270}, options_menu_skin.uTextureID_TurnSpeed[1]->size(), BUTTON_TYPE_NORMAL, 0,
                 UIMSG_SetTurnSpeed, 0x40u);
    CreateButton({164, 270}, options_menu_skin.uTextureID_TurnSpeed[0]->size(), BUTTON_TYPE_NORMAL, 0,
                 UIMSG_SetTurnSpeed, 0);

    CreateButton({20, 303}, options_menu_skin.uTextureID_WalkSound->size(), BUTTON_TYPE_NORMAL, 0,
                 UIMSG_ToggleWalkSound, 0);
    CreateButton({128, 303}, options_menu_skin.uTextureID_ShowDamage->size(), BUTTON_TYPE_NORMAL, 0,
                 UIMSG_ToggleShowDamage, 0);
    CreateButton({20, 325}, options_menu_skin.uTextureID_AlwaysRun->size(), BUTTON_TYPE_NORMAL, 0,
                 UIMSG_ToggleAlwaysRun, 0);
    CreateButton({128, 325}, options_menu_skin.uTextureID_FlipOnExit->size(), BUTTON_TYPE_NORMAL, 0,
                 UIMSG_ToggleFlipOnExit, 0);

    pBtn_SliderLeft = CreateButton({243, 162}, {16, 16}, BUTTON_TYPE_NORMAL, 0, UIMSG_ChangeSoundVolume, 4, INPUT_ACTION_INVALID, "",
        {options_menu_skin.uTextureID_ArrowLeft});
    pBtn_SliderRight = CreateButton({435, 162}, {16, 16}, BUTTON_TYPE_NORMAL, 0, UIMSG_ChangeSoundVolume, 5, INPUT_ACTION_INVALID, "",
        {options_menu_skin.uTextureID_ArrowRight});
    CreateButton({263, 162}, {172, 17}, BUTTON_TYPE_NORMAL, 0, UIMSG_ChangeSoundVolume, 0);

    pBtn_SliderLeft = CreateButton({243, 216}, {16, 16}, BUTTON_TYPE_NORMAL, 0, UIMSG_ChangeMusicVolume, 4, INPUT_ACTION_INVALID, "",
        {options_menu_skin.uTextureID_ArrowLeft});
    pBtn_SliderRight = CreateButton({435, 216}, {16, 16}, BUTTON_TYPE_NORMAL, 0, UIMSG_ChangeMusicVolume, 5, INPUT_ACTION_INVALID, "",
        {options_menu_skin.uTextureID_ArrowRight});
    CreateButton({263, 216}, {172, 17}, BUTTON_TYPE_NORMAL, 0, UIMSG_ChangeMusicVolume, 0);

    pBtn_SliderLeft = CreateButton({243, 270}, {16, 16}, BUTTON_TYPE_NORMAL, 0, UIMSG_ChangeVoiceVolume, 4, INPUT_ACTION_INVALID, "",
        {options_menu_skin.uTextureID_ArrowLeft});
    pBtn_SliderRight = CreateButton({435, 270}, {16, 16}, BUTTON_TYPE_NORMAL, 0, UIMSG_ChangeVoiceVolume, 5, INPUT_ACTION_INVALID, "",
        {options_menu_skin.uTextureID_ArrowRight});
    CreateButton({263, 270}, {172, 17}, BUTTON_TYPE_NORMAL, 0, UIMSG_ChangeVoiceVolume, 0);

    CreateButton({241, 302}, {214, 40}, BUTTON_TYPE_NORMAL, 0, UIMSG_Escape, 0, INPUT_ACTION_INVALID, localization->str(LSTR_RETURN_TO_GAME));
    CreateButton("Controls_KeyBindings", {19, 140}, {214, 40}, BUTTON_TYPE_NORMAL, 0, UIMSG_OpenKeyMappingOptions, 0, INPUT_ACTION_PASS);
    CreateButton({19, 194}, {214, 40}, BUTTON_TYPE_NORMAL, 0, UIMSG_OpenVideoOptions, 0, INPUT_ACTION_OPEN_OPTIONS);
}

void GUIWindow_GameOptions::createMM6Buttons() {
    auto button = [this](const Recti &rect, UIMessageType msg, int param, std::string_view label = {}, GraphicsImage *pressed = nullptr) {
        std::vector<GraphicsImage *> textures;
        if (pressed)
            textures.push_back(pressed);
        return CreateButton(rect.topLeft(), {rect.w - 1, rect.h - 1}, BUTTON_TYPE_NORMAL, 0, msg, param, INPUT_ACTION_INVALID, label, textures);
    };

    button(mm6ControlsTurn16Rect, UIMSG_SetTurnSpeed, 128);
    button(mm6ControlsTurn32Rect, UIMSG_SetTurnSpeed, 64);
    button(mm6ControlsTurnSmoothRect, UIMSG_SetTurnSpeed, 0);
    button(mm6ControlsWalkSoundRect, UIMSG_ToggleWalkSound, 0);
    button(mm6ControlsShowDamageRect, UIMSG_ToggleShowDamage, 0);

    const std::array<std::pair<int, UIMessageType>, 3> sliders = {{
        {mm6ControlsSoundY, UIMSG_ChangeSoundVolume}, {mm6ControlsMusicY, UIMSG_ChangeMusicVolume}, {mm6ControlsVoiceY, UIMSG_ChangeVoiceVolume}
    }};
    for (const auto &[y, msg] : sliders) {
        pBtn_SliderLeft = button({mm6ControlsLeftArrowX, y, 16, 16}, msg, 4, {}, options_menu_skin.uTextureID_ArrowLeft);
        pBtn_SliderRight = button({mm6ControlsRightArrowX, y, 16, 16}, msg, 5, {}, options_menu_skin.uTextureID_ArrowRight);
        button({mm6ControlsSliderX, y, 10 * mm6ControlsSliderNotch, 16}, msg, 0);
    }

    button(mm6ControlsResumeRect, UIMSG_Escape, 0, localization->str(LSTR_RETURN_TO_GAME));
    CreateButton("Controls_KeyBindings", {19, 140}, {225, 39}, BUTTON_TYPE_NORMAL, 0, UIMSG_OpenKeyMappingOptions, 0);
}

void GUIWindow_GameOptions::Update() {
    if (engine->gameTitle() == GameTitle::MM8) {
        render->DrawQuad2D(options_menu_skin.uTextureID_Background, {0, 0});
        for (GUIButton *button : vButtons) {
            bool selected = false;
            switch (button->msg) {
            case UIMSG_SetTurnSpeed: selected = button->msg_param == engine->config->settings.TurnSpeed.value(); break;
            case UIMSG_ToggleWalkSound: selected = engine->config->settings.WalkSound.value(); break;
            case UIMSG_ToggleShowDamage: selected = engine->config->settings.ShowHits.value(); break;
            case UIMSG_ToggleAlwaysRun: selected = engine->config->settings.AlwaysRun.value(); break;
            case UIMSG_ToggleFlipOnExit: selected = engine->config->settings.FlipOnExit.value(); break;
            default: break;
            }
            drawMM8OptionsButton(button, selected);
        }
        render->DrawQuad2D(assets->getLocalizedIcon("bl_Turn"), {81, 306});
        render->DrawQuad2D(assets->getLocalizedIcon("bl_Sound"), {338, 165});
        render->DrawQuad2D(assets->getLocalizedIcon("bl_Music"), {338, 236});
        render->DrawQuad2D(assets->getLocalizedIcon("bl_Voice"), {338, 306});
        const std::array<std::pair<int, int>, 3> levels = {{
            {203, engine->config->settings.SoundLevel.value()}, {274, engine->config->settings.MusicLevel.value()},
            {344, engine->config->settings.VoiceLevel.value()}
        }};
        for (const auto &[y, level] : levels)
            render->DrawQuad2D(options_menu_skin.uTextureID_SoundLevels[level], {356 + 177 * level / 9, y});
        return;
    }
    render->DrawQuad2D(game_ui_menu_options, {8, 8});
    render->DrawQuad2D(options_menu_skin.uTextureID_Background, {8, 132});

    if (engine->gameTitle() == GameTitle::MM6) {
        drawMM6();
        return;
    }

    switch ((int) engine->config->settings.TurnSpeed.value()) {
        case 64:
            render->DrawQuad2D(options_menu_skin.uTextureID_TurnSpeed[1], {BtnTurnCoord[1], 270});
            break;
        case 128:
            render->DrawQuad2D(options_menu_skin.uTextureID_TurnSpeed[2], {BtnTurnCoord[2], 270});
            break;
        default:
            render->DrawQuad2D(options_menu_skin.uTextureID_TurnSpeed[0], {BtnTurnCoord[0], 270});
            break;
    }

    if (engine->config->settings.WalkSound.value()) {
        render->DrawQuad2D(options_menu_skin.uTextureID_WalkSound, {20, 303});
    }
    if (engine->config->settings.ShowHits.value()) {
        render->DrawQuad2D(options_menu_skin.uTextureID_ShowDamage, {128, 303});
    }
    if (engine->config->settings.FlipOnExit.value()) {
        render->DrawQuad2D(options_menu_skin.uTextureID_FlipOnExit, {128, 325});
    }
    if (engine->config->settings.AlwaysRun.value()) {
        render->DrawQuad2D(options_menu_skin.uTextureID_AlwaysRun, {20, 325});
    }

    render->DrawQuad2D(options_menu_skin.uTextureID_SoundLevels[engine->config->settings.SoundLevel.value()],
        {265 + 17 * engine->config->settings.SoundLevel.value(), 162});
    render->DrawQuad2D(options_menu_skin.uTextureID_SoundLevels[engine->config->settings.MusicLevel.value()],
        {265 + 17 * engine->config->settings.MusicLevel.value(), 216});
    render->DrawQuad2D(options_menu_skin.uTextureID_SoundLevels[engine->config->settings.VoiceLevel.value()],
        {265 + 17 * engine->config->settings.VoiceLevel.value(), 270});
}

void GUIWindow_GameOptions::drawMM6() {
    drawKeyBindingsButton({19, 140, 225, 39}, "Key bindings");
    render->DrawQuad2D(_mm6DetailHigh, mm6ControlsDetailHighMark); // OpenEnroth always draws at full detail.

    switch (engine->config->settings.TurnSpeed.value()) {
    case 128:
        render->DrawQuad2D(options_menu_skin.uTextureID_TurnSpeed[2], mm6ControlsTurn16Mark);
        break;
    case 64:
        render->DrawQuad2D(options_menu_skin.uTextureID_TurnSpeed[1], mm6ControlsTurn32Mark);
        break;
    default:
        render->DrawQuad2D(options_menu_skin.uTextureID_TurnSpeed[0], mm6ControlsTurnSmoothMark);
        break;
    }

    if (engine->config->settings.WalkSound.value())
        render->DrawQuad2D(options_menu_skin.uTextureID_WalkSound, mm6ControlsWalkSoundRect.topLeft());
    if (engine->config->settings.ShowHits.value())
        render->DrawQuad2D(options_menu_skin.uTextureID_ShowDamage, mm6ControlsShowDamageRect.topLeft());

    auto drawLevel = [](int level, int y) {
        render->DrawQuad2D(options_menu_skin.uTextureID_SoundLevels[level], {mm6ControlsSliderX + mm6ControlsSliderNotch * level, y});
    };
    drawLevel(engine->config->settings.SoundLevel.value(), mm6ControlsSoundY);
    drawLevel(engine->config->settings.MusicLevel.value(), mm6ControlsMusicY);
    drawLevel(engine->config->settings.VoiceLevel.value(), mm6ControlsVoiceY);
}

void GameUI_OnPlayerPortraitLeftClick(int uPlayerID) {
    if (uPlayerID < 0 || uPlayerID >= std::ssize(pParty->pCharacters))
        return;
    Character *player = &pParty->pCharacters[uPlayerID];
    if (pParty->pPickedItem.itemId != ITEM_NULL) {
        if (std::optional<Pointi> pos = player->inventory.findSpace(pParty->pPickedItem)) {
            player->inventory.add(*pos, pParty->takeHoldingItem());
            return;
        }

        if (!player->CanAct() && pParty->hasActiveCharacter()) {
            player = &pParty->activeCharacter();
        }
        if (player->CanAct() || !pParty->hasActiveCharacter() || !pParty->activeCharacter().CanAct()) {
            player->playReaction(SPEECH_NO_ROOM);
        }
    }

    if (current_screen_type == SCREEN_GAME) {
        if (pParty->hasActiveCharacter()) {
            if (pParty->activeCharacterIndex() != uPlayerID) {
                const bool selectRecovering = engine->gameTitle() == GameTitle::MM8 &&
                    engine->config->gameplay.FixMM8InactivePlayersActing.value();
                if (!player->CanAct() || (player->timeToRecovery && !selectRecovering)) {
                    return;
                }

                pParty->setActiveCharacterIndex(uPlayerID);
                return;
            }
            pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_CharacterRecord>(SCREEN_CHARACTERS);
            return;
        }
        if (engine->gameTitle() == GameTitle::MM8 && engine->config->gameplay.FixMM8InactivePlayersActing.value() && player->CanAct())
            pParty->setActiveCharacterIndex(uPlayerID); // All members may be recovering; inspection does not grant an attack.
        return;
    }

    if (current_screen_type == SCREEN_SPELL_BOOK) {
        return;
    }

    if (current_screen_type == SCREEN_CHEST) {
        if (pParty->hasActiveCharacter() && pParty->activeCharacterIndex() == uPlayerID) {
            current_character_screen_window = WINDOW_CHARACTER_INVENTORY;
            current_screen_type = SCREEN_CHEST_INVENTORY;
            return;
        }
        if (player->timeToRecovery &&
            !(engine->gameTitle() == GameTitle::MM8 && engine->config->gameplay.FixMM8InactivePlayersActing.value())) {
            return;
        }
        pParty->setActiveCharacterIndex(uPlayerID);
        return;
    }
    if (engine->gameTitle() == GameTitle::MM8 && current_screen_type == SCREEN_BRANCHLESS_NPC_DIALOG &&
        !pParty->pCharacters[uPlayerID].CanAct())
        return; // A waiting question or prompt resumes its event on the active member.
    if (current_screen_type != SCREEN_HOUSE) {
        if (current_screen_type == SCREEN_SHOP_INVENTORY || current_screen_type == SCREEN_CHEST_INVENTORY) {
            pParty->setActiveCharacterIndex(uPlayerID);
            return;
        }
        if (current_screen_type != SCREEN_CHEST_INVENTORY) {
            pParty->setActiveCharacterIndex(uPlayerID);
            return;
        }
        if (pParty->activeCharacterIndex() == uPlayerID) {
            current_character_screen_window = WINDOW_CHARACTER_INVENTORY;
            current_screen_type = SCREEN_CHEST_INVENTORY;
            pParty->setActiveCharacterIndex(uPlayerID);
            return;
        }
        if (player->timeToRecovery) {
            return;
        }
        pParty->setActiveCharacterIndex(uPlayerID);
        return;
    }
    if (window_SpeakInHouse->keyboard_input_status == WINDOW_INPUT_IN_PROGRESS) {
        return;
    }

    if (!pParty->hasActiveCharacter() || pParty->activeCharacterIndex() != uPlayerID) {
        pParty->setActiveCharacterIndex(uPlayerID);
        return;
    }

    if (window_SpeakInHouse->currentDialogue() == DIALOGUE_SHOP_BUY_STANDARD ||
        window_SpeakInHouse->currentDialogue() == DIALOGUE_SHOP_BUY_SPECIAL) {
        current_character_screen_window = WINDOW_CHARACTER_INVENTORY;
        pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_CharacterRecord>(SCREEN_SHOP_INVENTORY);
        return;
    }
}

std::string GameUI_GetMinimapHintText() {
    double v3;            // st7@1
    int v7;               // eax@4
    int global_coord_X;   // [sp+10h] [bp-1Ch]@1
    int global_coord_Y;   // [sp+14h] [bp-18h]@1
    int pY;      // [sp+1Ch] [bp-10h]@1
    int pX;      // [sp+28h] [bp-4h]@1

    std::string result;
    Pointi mousePos = mouse->position();
    pX = mousePos.x;
    pY = mousePos.y;
    Pointi center(557, 74);
    if (engine->gameTitle() == GameTitle::MM8) {
        center = {564, 425}; // MM8-Rel.exe 0x44218E.
        if (engine->config->gameplay.FixMM8MinimapHintCenter.value())
            center = mm8HudMinimapDrawRect(engine->config->gameplay.FixMM8MinimapCentering.value()).center();
    }
    v3 = 1.0 / (float)((signed int)viewparams->uMinimapZoom * 0.000015258789);
    global_coord_X =
        (int64_t)((double)(pX - center.x) * v3 + (double)pParty->pos.x);
    global_coord_Y =
        (int64_t)((double)pParty->pos.y - (double)(pY - center.y) * v3);
    if (uCurrentlyLoadedLevelType != LEVEL_OUTDOOR ||
        pOutdoor->pBModels.empty()) {
        if (engine->_currentLoadedMapId == MAP_INVALID)
            result = "No Maze Info for this maze on file!";
        else
            result = pMapTable->pInfos[engine->_currentLoadedMapId].name;
    } else {
        for (BSPModel &model : pOutdoor->pBModels) {
            v7 = Vec2i((int)model.boundingCenter.x - global_coord_X,
                       (int)model.boundingCenter.y - global_coord_Y).length();
            if (v7 < 2 * model.boundingRadius) {
                for (int faceId : model.faces) {
                    BLVFace &face = pOutdoor->faces[faceId];
                    if (face.eventId) {
                        if (!(face.attributes & FACE_EVENT_IS_HINT)) {
                            std::string hintString = getEventHintString(face.eventId);
                            if (!hintString.empty())
                                result = hintString;
                        }
                    }
                }
                if (!result.empty())
                    return result;
            }
        }
        if (engine->_currentLoadedMapId == MAP_INVALID)
            result = "No Maze Info for this maze on file!";
        else
            result = pMapTable->pInfos[engine->_currentLoadedMapId].name;
        return result;
    }
    return result;
}

//----- (0041AD6E) --------------------------------------------------------
void GameUI_DrawRightPanelItems() {
    if (useMm6HudBookControls(engine->gameTitle()))
        return; // Four MM6 book images are baked into the right-panel frame.

    if (bookFlashTimer > pParty->GetPlayingTime()) {
        bookFlashTimer = {};
    }

    if (pParty->GetPlayingTime() - bookFlashTimer > 128_ticks) {
        bookFlashTimer = pParty->GetPlayingTime();
        bookFlashState = !bookFlashState;
    }

    if (bookFlashState && current_screen_type != SCREEN_REST) {
        if (bFlashQuestBook) {
            render->DrawQuad2D(game_ui_tome_quests, {493, 355});
        }
        if (bFlashAutonotesBook) {
            render->DrawQuad2D(game_ui_tome_autonotes, {527, 353});
        }
        if (bFlashHistoryBook) {
            render->DrawQuad2D(game_ui_tome_storyline, {600, 361});
        }
    }

    if (current_screen_type ==  SCREEN_BOOKS) {
        if (pGUIWindow_CurrentMenu->eWindowType == WINDOW_QUEST_BOOK) {
            render->DrawQuad2D(game_ui_tome_quests, {493, 355});
        }
        if (pGUIWindow_CurrentMenu->eWindowType == WINDOW_AUTONOTES_BOOK) {
            render->DrawQuad2D(game_ui_tome_autonotes, {527, 353});
        }
        if (pGUIWindow_CurrentMenu->eWindowType == WINDOW_JOURNAL_BOOK) {
            render->DrawQuad2D(game_ui_tome_storyline, {600, 361});
        }
        if (pGUIWindow_CurrentMenu->eWindowType == WINDOW_MAPS_BOOK) {
            render->DrawQuad2D(game_ui_tome_maps, {546, 353});
        }
        if (pGUIWindow_CurrentMenu->eWindowType == WINDOW_CALENDAR_BOOK) {
            render->DrawQuad2D(game_ui_tome_calendar, {570, 353});
        }
    }
}

static std::string toCompactString(int value) {
    std::string result = value < 1000000 ? fmt::format("{}", value) : fmt::format("{:.4g}M", value * 1e-6);
    assert(result.size() <= 6);
    return result;
}

//----- (0041AEBB) --------------------------------------------------------
void GameUI_DrawFoodAndGold() {
    if (uGameState == GAME_STATE_FINAL_WINDOW)
        return;

    if (engine->gameTitle() == GameTitle::MM8) {
        drawMM8FoodAndGold();
    } else if (engine->gameTitle() == GameTitle::MM6) {
        GUIWindow::DrawText(assets->pFontSmallnum.get(), {0, mm6HudFoodGoldY}, colorTable.Yellow,
                            fmt::format("\r{:03}{}", mm6HudFoodRightMargin, pParty->GetFood()), pPrimaryWindow->frameRect, 0, colorTable.Black);
        GUIWindow::DrawText(assets->pFontSmallnum.get(), {0, mm6HudFoodGoldY}, colorTable.Yellow,
                            fmt::format("\r{:03}{}", mm6HudGoldRightMargin, pParty->GetGold()), pPrimaryWindow->frameRect, 0, colorTable.Black);
    } else {
        int text_y = _44100D_should_alter_right_panel() != 0 ? 381 : 322;
        GUIWindow::DrawText(assets->pFontSmallnum.get(), {0, text_y}, uGameUIFontMain, fmt::format("\r087{}", toCompactString(pParty->GetFood())), pPrimaryWindow->frameRect, 0, uGameUIFontShadow);
        GUIWindow::DrawText(assets->pFontSmallnum.get(), {0, text_y}, uGameUIFontMain, fmt::format("\r028{}", toCompactString(pParty->GetGold())), pPrimaryWindow->frameRect, 0, uGameUIFontShadow);
    }
    // force to render all queued text now so it wont be delayed and drawn over things it isn't supposed to, like item in hand or nuklear
    render->EndTextNew();
}

//----- (0041B0C9) --------------------------------------------------------
void GameUI_DrawLifeManaBars() {
    const bool mm6Bars = engine->gameTitle() == GameTitle::MM6;
    const auto mm6Health = mm6HudHealthBarRects();
    const auto mm6Mana = mm6HudManaBarRects();
    for (int i = 0; i < pParty->pCharacters.size(); ++i) {
        if (pParty->pCharacters[i].health > 0 && mm6Bars) {
            const MM6HudHealthBar bar = mm6HudHealthBar((double)pParty->pCharacters[i].health / pParty->pCharacters[i].GetMaxHealth());
            GraphicsImage *image = assets->getIcon(bar.image);
            const int x = mm6Health[i].x;
            render->SetUIClipRect(Recti(x, bar.top + bar.skip, image->width(), image->height() - bar.skip));
            render->DrawQuad2D(image, {x, bar.top});
            render->ResetUIClipRect();
        } else if (pParty->pCharacters[i].health > 0) {
            int v17 = 0;
            if (i == 2 || i == 3) v17 = 2;
            double hpFillRatio = (double)pParty->pCharacters[i].health / (double)pParty->pCharacters[i].GetMaxHealth();

            auto pTextureHealth = game_ui_bar_green;
            if (hpFillRatio > 0.5) {
                if (hpFillRatio > 1.0) {
                    hpFillRatio = 1.0;
                }
            } else if (hpFillRatio > 0.25) {
                pTextureHealth = game_ui_bar_yellow;
            } else if (hpFillRatio > 0.0) {
                pTextureHealth = game_ui_bar_red;
            }
            if (hpFillRatio > 0.0) {
                Pointi barPosition = Pointi(v17 + pHealthBarPos[i], pHealthManaBarYPos);
                int height = pTextureHealth->height() * hpFillRatio;
                render->SetUIClipRect(Recti(
                    barPosition.x,
                    pTextureHealth->height() - height + barPosition.y,
                    pTextureHealth->width(),
                    height));
                render->DrawQuad2D(pTextureHealth, barPosition);
                render->ResetUIClipRect();
            }
        }
        if (pParty->pCharacters[i].mana > 0) {
            double mpFillRatio = (double)pParty->pCharacters[i].mana / (double)pParty->pCharacters[i].GetMaxMana();
            if (mpFillRatio > 1.0) {
                mpFillRatio = 1.0;
            }
            int v17 = 0;
            if (i == 2) v17 = 1;
            Pointi barPosition = mm6Bars ? mm6Mana[i].topLeft() : Pointi(v17 + pManaBarPos[i], pHealthManaBarYPos);
            int height = mpFillRatio * game_ui_bar_blue->height();
            render->SetUIClipRect(Recti(
                barPosition.x,
                game_ui_bar_blue->height() - height + barPosition.y,
                game_ui_bar_blue->width(), height));
            render->DrawQuad2D(game_ui_bar_blue, barPosition);
            render->ResetUIClipRect();
        }
    }
}

//----- (0041B3B6) --------------------------------------------------------
void GameUI_DrawRightPanel() {
    if (game_ui_right_panel_frame)
        render->DrawQuad2D(game_ui_right_panel_frame, {pViewport.x + pViewport.w - 1, 0});
}

//----- (0041B3E2) --------------------------------------------------------
void GameUI_DrawRightPanelFrames() {
    const HudFramePositions positions = hudFramePositions(engine->gameTitle());
    render->DrawQuad2D(game_ui_topframe, positions.top);
    render->DrawQuad2D(game_ui_leftframe, positions.left);
    render->DrawQuad2D(game_ui_rightframe, positions.right);
    render->DrawQuad2D(game_ui_bottomframe, positions.bottom);
    GameUI_DrawRightPanelItems();

    // render->EndScene();
    // render->Present();
}

void GUIWindow_CharacterRecord::writeInspectionStatus(Pointi position) {
    std::string hint;
    if (auto *character = displayedCharacter()) {
        if (_inspectionTab == 2) {
            if (const auto spell = mm8InspectionSpellAt(*character, position); spell != SPELL_NONE)
                hint = pSpellStats->pInfos[spell].name;
        } else if (mm8PaperdollViewport.contains(position)) {
            if (const int index = mm8PaperdollItemAt(*character, position); index >= 0) {
                if (auto entry = character->inventory.entry(index))
                    hint = entry->GetDisplayName();
            }
        } else if (_inspectionTab == 0 && current_character_screen_window == WINDOW_CHARACTER_INVENTORY &&
            characterInventoryGridRect(GameTitle::MM8).contains(position)) {
            if (auto entry = character->inventory.entry(mapToInventoryGrid(position, characterInventoryGridOrigin(GameTitle::MM8))))
                hint = entry->GetDisplayName();
        }
        if (hint.empty()) {
            for (auto *button : vButtons) {
                if (button->Contains(position)) {
                    hint = button->msg == UIMSG_SkillUp ? localization->skillName(static_cast<Skill>(button->msg_param)) : button->label;
                    break;
                }
            }
        }
    }
    if (hint.empty()) {
        engine->_statusBar->clearPermanent();
    } else {
        engine->_statusBar->setPermanent(hint);
    }
    uLastPointedObjectID = hint.empty() ? Pid() : Pid::dummy();
}

/**
 * The status line of the spell under the mouse in the MM8 spellbook. MM8-Rel.exe names the spell when the mouse enters
 * it (0x4D3229), replaces the name at each right press (0x432747) and clears the line when the mouse leaves (0x4D330D).
 */
struct MM8SpellHover {
    SpellId spell = SPELL_NONE;
    std::string offer; // "Select" or "Cast" line of the last right press, empty before one.
    bool rightHeld = false;
    bool hovered = false; // In the frame being written.
    bool hoveredBefore = false; // In the previous frame.
};
static MM8SpellHover mm8SpellHover;

void GameUI_WritePointedObjectStatusString() {
    mm8SpellHover.hoveredBefore = std::exchange(mm8SpellHover.hovered, false);
    if (auto *record = dynamic_cast<GUIWindow_CharacterRecord *>(pGUIWindow_CurrentMenu.get()); record && record->isMM8Inspection()) {
        record->writeInspectionStatus(mouse->position());
        return;
    }
    // GUIWindow *pWindow;                // edi@7
    // GUIButton *pButton;                // ecx@11
    int requiredSkillpoints;           // ecx@19
    UIMessageType pMessageType1;  // esi@24
    int invmatrixindex;                // eax@41
    // int v16;                           // ecx@46
    Vis_PIDAndDepth pickedObject;        // eax@55
    signed int pickedObjectID = 0;     // ecx@63
    BLVFace *pFace;                    // eax@69
    UIMessageType pMessageType2;  // esi@110
    UIMessageType pMessageType3;  // edx@117
    int pX;                   // [sp+D4h] [bp-Ch]@1
    int pY;                   // [sp+D8h] [bp-8h]@1

    // int testing;

    Pointi mousePos = mouse->position();
    pX = mousePos.x;
    pY = mousePos.y;
    Sizei renDims = render->GetRenderDimensions();
    if (pX < 0 || pX > renDims.w - 1 || pY < 0 || pY > renDims.h - 1)
        return;

    auto shouldMirror = [&](GUIWindow *pWindow) -> bool {
        if (pWindow->eWindowType != WINDOW_DIALOGUE) {
            return true;
        }
        if (current_screen_type == SCREEN_NPC_DIALOGUE) {
            return true;
        }
        if (current_screen_type == SCREEN_HOUSE) {
            if (currentHouseNpc != -1 && currentHouseNpc < (int)houseNpcs.size()) {
                return houseNpcs[currentHouseNpc].type == HOUSE_NPC;
            }
        }
        return false;
    };

    if (current_screen_type == SCREEN_GAME) {
        const bool overWorld = engine->gameTitle() == GameTitle::MM8 ? pViewport.contains(mousePos) :
            pX <= (renDims.w - 1) * 0.73125 && pY <= (renDims.h - 1) * 0.73125;
        if (overWorld) {
            if (!pViewport.contains(Pointi(pX, pY))) {
                if (uLastPointedObjectID) {
                    engine->_statusBar->clearPermanent();
                }
                uLastPointedObjectID = Pid();
                return;
            }

            Vis_PIDAndDepth pickedObject = engine->PickMouseForInfo();
            pickedObjectID = (signed)pickedObject.pid.id();
            if (pickedObject.pid.type() == OBJECT_Sprite) {
                if (pObjectTable->pObjects[pSpriteObjects[pickedObjectID].uObjectDescID].uFlags & OBJECT_DESC_UNPICKABLE) {
                    engine->_statusBar->clearPermanent();
                    uLastPointedObjectID = Pid();
                    return;
                }
                if (pickedObject.depth >= engine->config->gameplay.MouseInteractionDepth.value() || pParty->pPickedItem.itemId != ITEM_NULL) {
                    engine->_statusBar->setPermanent(pSpriteObjects[pickedObjectID].containing_item.GetDisplayName());
                } else {
                    engine->_statusBar->setPermanent(LSTR_GET_S, pSpriteObjects[pickedObjectID].containing_item.GetDisplayName());
                }  // intentional fallthrough
            } else if (pickedObject.pid.type() == OBJECT_Decoration) {
                if (!pLevelDecorations[pickedObjectID].uEventID) {
                    std::string pText;                 // ecx@79
                    if (pLevelDecorations[pickedObjectID].IsInteractive())
                        pText = pNPCTopics[decorationGlobalEvent(engine->_persistentVariables.decorVars[pLevelDecorations[pickedObjectID].eventVarId])].pTopic;
                    else
                        pText = pDecorationTable->decoration(pLevelDecorations[pickedObjectID].uDecorationDescID)->hint;
                    engine->_statusBar->setPermanent(pText);
                } else {
                    std::string hintString = getEventHintString(pLevelDecorations[pickedObjectID].uEventID);
                    if (!hintString.empty()) {
                        engine->_statusBar->setPermanent(hintString);
                    }
                }  // intentional fallthrough
            } else if (pickedObject.pid.type() == OBJECT_Face) {
                if (pickedObject.depth < engine->config->gameplay.MouseInteractionDepth.value()) {
                    std::string newString;
                    if (uCurrentlyLoadedLevelType != LEVEL_INDOOR) {
                        const BLVFace &face = pOutdoor->faces[pickedObject.pid.id()];
                        short triggeredId = face.eventId;
                        if (triggeredId != 0) {
                            newString = getEventHintString(face.eventId);
                        }
                    } else {
                        pFace = &pIndoor->faces[pickedObjectID];
                        if (pFace->attributes & FACE_INDICATE) {
                            unsigned short eventId = pFace->eventId;
                            if (eventId != 0) {
                                newString = getEventHintString(eventId);
                            }
                        }
                    }
                    if (!newString.empty()) {
                        engine->_statusBar->setPermanent(newString);
                        uLastPointedObjectID = pickedObject.pid;
                        return;
                    }
                }
                engine->_statusBar->clearPermanent();
                uLastPointedObjectID = Pid();
                return;
            } else if (pickedObject.pid.type() == OBJECT_Actor) {
                engine->_statusBar->setPermanent(pActors[pickedObjectID].GetDisplayName());
            }
            if (!pickedObject.pid && uLastPointedObjectID) {
                engine->_statusBar->clearPermanent();
            }
            uLastPointedObjectID = pickedObject.pid;
            return;
        }
    } else if (current_screen_type == SCREEN_CHEST) {
        if ((engine->gameTitle() == GameTitle::MM8 && mm8ChestItemArea.contains(mousePos)) ||
            (engine->gameTitle() != GameTitle::MM8 && pX <= (renDims.w - 1) * 0.73125 &&
             pY <= (renDims.h - 1) * 0.73125)) {  // if in chest area
            if (Chest::ChestUI_WritePointedObjectStatusString()) {
                return;
            } else if (uLastPointedObjectID) {  // not found so reset
                engine->_statusBar->clearPermanent();
            }
            uLastPointedObjectID = Pid();
            return;
        }
    } else {
        // if (pX <= (window->GetWidth() - 1) * 0.73125 && pY <=
        // (window->GetHeight() - 1) * 0.73125) {
        if (current_screen_type == SCREEN_CHARACTERS) {
            if (current_character_screen_window ==
                WINDOW_CHARACTER_INVENTORY) {
                if (pParty->hasActiveCharacter() && characterInventoryGridRect(engine->gameTitle()).contains(Pointi(pX, pY))) {
                    // inventoryYCoord = (pY - 17) / 32;
                    // inventoryXCoord = (pX - 14) / 32;
                    // invMatrixIndex = inventoryXCoord + (INVETORYSLOTSWIDTH *
                    // inventoryYCoord);
                    Pointi gridPos = mapToInventoryGrid(Pointi(pX, pY), characterInventoryGridOrigin(engine->gameTitle()));

                    // if (mouse.x <= 13 || mouse.x >= 462)
                    // return;
                    // testing =
                    // pParty->activeCharacter().GetItemIDAtInventoryIndex(invmatrixindex);
                    InventoryEntry pItemGen =
                        pParty->activeCharacter().inventory.entry(gridPos);

                    // TODO(captainurist): get rid of this std::to_underlying cast.
                    if (pItemGen) pickedObjectID = std::to_underlying(pItemGen->itemId);
                    // if (!pItemID)
                    // return;
                    // item =
                    // &pParty->activeCharacter().pInventoryItemList[pItemID -
                    // 1];

                    // v14 = render->pActiveZBuffer[pX +
                    // pSRZBufferLineOffsets[pY]];
                    if (pickedObjectID == 0 || pickedObjectID == -65536 ||
                        pickedObjectID >= 5000) {
                        if (uLastPointedObjectID) {
                            engine->_statusBar->clearPermanent();
                        }
                        uLastPointedObjectID = Pid();
                        // return;
                    } else {
                        engine->_statusBar->setPermanent(pItemGen->GetDisplayName());
                        uLastPointedObjectID = Pid::dummy();
                        return;
                    }
                }
            }
        }

        // else if inventory

        for (GUIWindow *pWindow : lWindowList) {
            if (pWindow->Contains(pX, pY)) {
                for (GUIButton *pButton : pWindow->vButtons) {
                    switch (pButton->uButtonType) {
                        case BUTTON_TYPE_NORMAL:  // for dialogue window
                            if (pButton->Contains(pX, pY)) {
                                if (shouldMirror(pWindow)) {
                                    engine->_statusBar->setPermanent(pButton->label);
                                }
                                pMessageType1 = (UIMessageType)pButton->uData;
                                if (pMessageType1)
                                    GameUI_handleHintMessage(pMessageType1, pButton->msg_param);

                                uLastPointedObjectID = Pid::dummy();
                                return;
                            }
                            break;
                        case BUTTON_TYPE_CHARACTER:  // hovering over portraits
                            if (pButton->containsOval(mousePos)) {
                                engine->_statusBar->setPermanent(pButton->label);  // for character name
                                pMessageType2 = (UIMessageType)pButton->uData;
                                if (pMessageType2 != 0)
                                    GameUI_handleHintMessage(pMessageType2, pButton->msg_param);

                                uLastPointedObjectID = Pid::dummy();
                                return;
                            }
                            break;
                        case BUTTON_TYPE_SKILLS:  // hovering over buttons
                            if (pButton->Contains(pX, pY)) {
                                if (engine->gameTitle() == GameTitle::MM8 && !isCurrentMM8SkillScreenRow(pButton->msg_param))
                                    continue;
                                Skill skill = static_cast<Skill>(pButton->msg_param);
                                int skillLevel = pParty->activeCharacter().getSkillValue(skill).level();
                                requiredSkillpoints = skillLevel + 1;

                                const int cap = engine->gameTitle() == GameTitle::MM8 ? mm8SkillPurchaseLimit(skill) : skills_max_level[skill];
                                if (cap <= skillLevel)
                                    engine->_statusBar->setPermanent(LSTR_YOU_HAVE_ALREADY_MASTERED_THIS_SKILL);
                                else if (pParty->activeCharacter().uSkillPoints < requiredSkillpoints)
                                    engine->_statusBar->setPermanent(LSTR_YOU_NEED_D_MORE_SKILL_POINTS_TO_ADVANCE, requiredSkillpoints - pParty->activeCharacter().uSkillPoints);
                                else
                                    engine->_statusBar->setPermanent(LSTR_CLICKING_HERE_WILL_SPEND_D_SKILL_POINTS, requiredSkillpoints);

                                uLastPointedObjectID = Pid::dummy();
                                return;
                            }
                            break;
                    }
                }
            }

            // ?? if we get here nothing is curos over??
            if (uLastPointedObjectID) {  // not found so reset
                engine->_statusBar->clearPermanent();
            }
            uLastPointedObjectID = Pid();

            if (pWindow->frameRect.h == 480) {
                // DebugBreak(); //Why is this condition here (in the original
                // too)? Might check fullscreen windows. Let Silvo know if you
                // find out
                // this is to stop the no windows active code below runnning
                return;
            }
        }
        // The game never gets to this point even in the original. It's also
        // bugged(neither branch displays anything).
        // TODO(_) fix these and move them up before the window check loop.

        // gets here when glitched

        /* if (current_screen_type == SCREEN_HOUSE)  // this is required
        when displaying inventory in a house/shop??
        {
        if (window_SpeakInHouse->currentDialogue() != DIALOGUE_SHOP_BUY_STANDARD
        || (v16 = render->pActiveZBuffer[pX + pSRZBufferLineOffsets[pY]], v16 ==
        0)
        || v16 == -65536)
        {
        if (uLastPointedObjectID != 0)
        {
        engine->_statusBar->clearPermanent();
        }
        uLastPointedObjectID = 0;
        return;
        }
        pItemGen = (ItemGen *)((char *)&pParty->pPickedItem + 36 * (v16 + 12 *
        (unsigned int)window_SpeakInHouse->ptr_1C) + 4);
        engine->_statusBar->setPermanent(pItemGen->GetDisplayName());
        engine->_statusBar->clearPermanent();
        uLastPointedObjectID = 0;
        return;
        }
        */

        //}
    }

    // no windows active -outside of game screen area only
    if (!lWindowList.empty()) {
        GUIWindow *win = lWindowList.back();
        if (win->Contains(pX, pY)) {
            // TODO(pskelton): this looks duplicated extract
            for (GUIButton *pButton : win->vButtons) {
                switch (pButton->uButtonType) {
                    case BUTTON_TYPE_NORMAL:
                        if (pButton->Contains(mousePos)) {
                            pMessageType3 = (UIMessageType)pButton->uData;
                            if (pMessageType3 == 0) {  // For books
                                engine->_statusBar->setPermanent(pButton->label);
                            } else {
                                GameUI_handleHintMessage(pMessageType3, pButton->msg_param);
                            }
                            uLastPointedObjectID = Pid::dummy();
                            return;
                        }
                        break;
                    case BUTTON_TYPE_CHARACTER:  // hovering over portraits
                        if (pButton->containsOval(mousePos)) {
                            engine->_statusBar->setPermanent(pButton->label);  // for character name
                            pMessageType2 = (UIMessageType)pButton->uData;
                            if (pMessageType2 != 0)
                                GameUI_handleHintMessage(pMessageType2, pButton->msg_param);
                            uLastPointedObjectID = Pid::dummy();
                            return;
                        }
                        break;
                    case BUTTON_TYPE_SKILLS:
                        // is this one needed?
                        assert(false);  // how does this work?
                             /*                if (pX >= pButton->uX && pX <=
                             pButton->uZ
                             && pY >= pButton->uY && pY <= pButton->uW)
                             {
                             requiredSkillpoints =
                             (pParty->activeCharacter().pActiveSkills[pButton->msg_param]
                             & 0x3F) + 1;

                             std::string str;
                             if (pParty->activeCharacter().uSkillPoints <
                             requiredSkillpoints)      str =
                             localization->formatString(
                             LSTR_YOU_NEED_D_MORE_SKILL_POINTS_TO_ADVANCE, requiredSkillpoints -
                             pParty->activeCharacter().uSkillPoints);
                             else      str =
                             localization->formatString(
                             LSTR_CLICKING_HERE_WILL_SPEND_D_SKILL_POINTS, requiredSkillpoints);
                             engine->_statusBar->setPermanent(str);
                             uLastPointedObjectID = 1;
                             return;
                             }*/
                        break;
                }
            }
        }
    }

    if (uLastPointedObjectID) {
        engine->_statusBar->clearPermanent();
    }
    uLastPointedObjectID = Pid();
}

//----- (0044158F) --------------------------------------------------------
void GameUI_DrawCharacterSelectionFrame() {
    if (pParty->hasActiveCharacter()) {
        const int index = pParty->activeCharacterIndex();
        GraphicsImage *selection = engine->gameTitle() == GameTitle::MM6 ?
            assets->getMM6SelectionFrame(animTimer->time()) : game_ui_player_selection_frame;
        const Sizei frameSize = engine->gameTitle() == GameTitle::MM6 && selection ? selection->size() : Sizei();
        const Pointi position = hudPortraitSelectionPosition(engine->gameTitle(), index,
            frameSize,
            {pPlayerPortraitsXCoords_For_PlayerBuffAnimsDrawing[index] - 9, 380});
        render->DrawQuad2D(selection, position);
    }
}

//----- (0044162D) --------------------------------------------------------
void GameUI_DrawPartySpells() {
    if (engine->gameTitle() == GameTitle::MM6) {
        for (const MM6HudBuffSprite &buff : mm6HudBuffSprites) {
            if (!pParty->pPartyBuffs[buff.buff].Active())
                continue;
            SpriteFrame *frame = pSpriteFrameTable->GetFrame(pSpriteFrameTable->FastFindSprite(buff.sprite), animTimer->time());
            GraphicsImage *sprite = frame->sprites[0];
            render->DrawImage(sprite, Recti({buff.anchor.x - sprite->width() / 2, buff.anchor.y - sprite->height()}, sprite->size()), frame->paletteId);
        }
    } else {
        for (int i = 0; i < spellBuffsAtRightPanel.size(); ++i) {
            if (pParty->pPartyBuffs[spellBuffsAtRightPanel[i]].Active()) {
                GraphicsImage *icon = party_buff_icons[i];
                AtlasLayout layout({16, 8}, {icon->width() / 16, icon->height() / 8});
                int frame = (animTimer->time().realtimeMilliseconds() / 20 + 20 * pPartySpellbuffsUI_smthns[i]) % 126;
                render->DrawQuad2D(icon, layout[frame], pPartySpellbuffsUI_XYs[i]);
            }
        }
    }

    // MM6's dift.bin has no Fly or Water Walk animation.
    if (engine->gameTitle() != GameTitle::MM6 && (current_screen_type == SCREEN_GAME || current_screen_type == SCREEN_NPC_DIALOGUE)) {
        // Flight / water walk animation is purposefully slowed down compared to what's in the data files.
        Duration frameTime = animTimer->time() * 50 / 128;

        GraphicsImage *spell_texture;  // [sp-4h] [bp-1Ch]@12

        if (pParty->FlyActive()) {
            if (pParty->bFlying)
                spell_texture = pIconsFrameTable->animationFrame(uIconIdx_FlySpell, frameTime);
            else
                spell_texture = pIconsFrameTable->animationFrame(uIconIdx_FlySpell, 0_ticks);
            render->DrawQuad2D(spell_texture, {8, 8});
        }

        if (pParty->WaterWalkActive()) {
            if (pParty->uFlags & PARTY_FLAG_STANDING_ON_WATER)
                spell_texture = pIconsFrameTable->animationFrame(uIconIdx_WaterWalk, frameTime);
            else
                spell_texture = pIconsFrameTable->animationFrame(uIconIdx_WaterWalk, 0_ticks);
            render->DrawQuad2D(spell_texture, {396, 8});
        }
    }

    if (engine->gameTitle() == GameTitle::MM6)
        return; // MM6's icons.lod has no isg character buff icons.
    for (int i = 0; i < pParty->pCharacters.size(); ++i) {
        if (pParty->pCharacters[i].pCharacterBuffs[CHARACTER_BUFF_HAMMERHANDS].Active())
            render->DrawQuad2D(game_ui_playerbuff_hammerhands, {pPlayerPortraitsXCoords_For_PlayerBuffAnimsDrawing[i] + 72, 427});
        if (pParty->pCharacters[i].pCharacterBuffs[CHARACTER_BUFF_BLESS].Active())
            render->DrawQuad2D(game_ui_playerbuff_bless, {pPlayerPortraitsXCoords_For_PlayerBuffAnimsDrawing[i] + 72, 393});
        if (pParty->pCharacters[i].pCharacterBuffs[CHARACTER_BUFF_PRESERVATION].Active())
            render->DrawQuad2D(game_ui_playerbuff_preservation, {pPlayerPortraitsXCoords_For_PlayerBuffAnimsDrawing[i] + 72, 410});
        if (pParty->pCharacters[i].pCharacterBuffs[CHARACTER_BUFF_PAIN_REFLECTION].Active())
            render->DrawQuad2D(game_ui_playerbuff_pain_reflection, {pPlayerPortraitsXCoords_For_PlayerBuffAnimsDrawing[i] + 72, 444});
    }
}

//----- (004921C1) --------------------------------------------------------
void GameUI_DrawPortraits() {
    GraphicsImage *pPortrait;                 // [sp-4h] [bp-1Ch]@27

    pParty->updateDelayedReaction();

    for (int i = 0; i < pParty->pCharacters.size(); ++i) {
        Character *pPlayer = &pParty->pCharacters[i];
        if (pPlayer->IsEradicated()) {
            pPortrait = game_ui_player_face_eradicated;
            bool invisible = pParty->pPartyBuffs[PARTY_BUFF_INVISIBILITY].Active();
            Pointi position = hudPortraitFacePosition(engine->gameTitle(), i,
                {pPlayerPortraitsXCoords_For_PlayerBuffAnimsDrawing[i] + (invisible ? 0 : 1), 387});
            if (GraphicsImage *custom = assets->getCustomPortrait(i, PORTRAIT_ERADICATED, CONDITION_ERADICATED)) {
                render->DrawQuad2D(custom, Recti(Pointi(), custom->size()), Recti(position, pPortrait->size()),
                                   invisible ? colorTable.MediumGrey : colorTable.White);
                continue;
            }
            if (pParty->pPartyBuffs[PARTY_BUFF_INVISIBILITY].Active())
                render->DrawQuad2D(pPortrait, hudPortraitFacePosition(engine->gameTitle(), i,
                    {pPlayerPortraitsXCoords_For_PlayerBuffAnimsDrawing[i], 387}), colorTable.MediumGrey); // was 388
            else
                render->DrawQuad2D(pPortrait, hudPortraitFacePosition(engine->gameTitle(), i,
                    {pPlayerPortraitsXCoords_For_PlayerBuffAnimsDrawing[i] + 1, 387})); // was 388
            continue;
        }
        if (pPlayer->IsDead()) {
            pPortrait = game_ui_player_face_dead;
            bool invisible = pParty->pPartyBuffs[PARTY_BUFF_INVISIBILITY].Active();
            Pointi position = hudPortraitFacePosition(engine->gameTitle(), i,
                {pPlayerPortraitsXCoords_For_PlayerBuffAnimsDrawing[i] + (invisible ? 0 : 1), 388});
            if (GraphicsImage *custom = assets->getCustomPortrait(i, PORTRAIT_DEAD, CONDITION_DEAD)) {
                render->DrawQuad2D(custom, Recti(Pointi(), custom->size()), Recti(position, pPortrait->size()),
                                   invisible ? colorTable.MediumGrey : colorTable.White);
                continue;
            }
            if (pParty->pPartyBuffs[PARTY_BUFF_INVISIBILITY].Active())
                render->DrawQuad2D(pPortrait, hudPortraitFacePosition(engine->gameTitle(), i,
                    {pPlayerPortraitsXCoords_For_PlayerBuffAnimsDrawing[i], 388}), colorTable.MediumGrey);
            else
                render->DrawQuad2D(pPortrait, hudPortraitFacePosition(engine->gameTitle(), i,
                    {pPlayerPortraitsXCoords_For_PlayerBuffAnimsDrawing[i] + 1, 388}));
            continue;
        }

        int faceTextureIndex = 1;
        if (pPlayer->portrait == PORTRAIT_TALK)
            faceTextureIndex = pPlayer->talkAnimation.currentFrameIndex();
        else
            faceTextureIndex = pPortraitFrameTable->animationFrameIndex(pPortraitFrameTable->animationId(pPlayer->portrait),
                                                                        pPlayer->portraitTimePassed);
        if (engine->gameTitle() == GameTitle::MM6 && !mm6::isValidPortraitFrame(faceTextureIndex)) {
            MM_WARNING("Invalid MM6 portrait frame index: {}", faceTextureIndex);
            faceTextureIndex = 1;
        }
        if (true /* || pPlayer->uExpressionImageIndex != pFrame->uTextureID - 1*/) {
            pPlayer->portraitImageIndex = faceTextureIndex - 1;
            pPortrait = game_ui_player_faces[i][pPlayer->portraitImageIndex];  // pFace = (Texture_MM7*)game_ui_player_faces[i][pFrame->uTextureID];
            bool invisible = pParty->pPartyBuffs[PARTY_BUFF_INVISIBILITY].Active();
            Pointi position = hudPortraitFacePosition(engine->gameTitle(), i,
                {pPlayerPortraitsXCoords_For_PlayerBuffAnimsDrawing[i] + (invisible ? 0 : 1), 388});
            PortraitId modPortrait = pPlayer->portrait == PORTRAIT_TALK ? pPlayer->talkAnimation.currentPortrait() : pPlayer->portrait;
            if (GraphicsImage *custom = assets->getCustomPortrait(i, modPortrait, pPlayer->GetMajorConditionIdx()))
                render->DrawQuad2D(custom, Recti(Pointi(), custom->size()), Recti(position, pPortrait->size()),
                                   invisible ? colorTable.MediumGrey : colorTable.White);
            else
                render->DrawQuad2D(pPortrait, position, invisible ? colorTable.MediumGrey : colorTable.White);
            continue;
        }
    }
    if (pParty->bTurnBasedModeOn) {
        if (pTurnEngine->turn_stage != TE_WAIT) {
            if (pTurnEngine->pQueue[0].uPackedID.type() == OBJECT_Character) {
                for (unsigned i = 0; i < pTurnEngine->pQueue.size(); ++i) {
                    if (pTurnEngine->pQueue[i].uPackedID.type() != OBJECT_Character)
                        break;

                    auto alert_texture = hudPortraitAlertForFlags(game_ui_player_alert_green,
                        game_ui_player_alert_yellow, game_ui_player_alert_red,
                        pParty->GetRedAlert(), pParty->GetYellowAlert());
                    const int character = pTurnEngine->pQueue[i].uPackedID.id();
                    const Pointi position = hudPortraitAlertPosition(engine->gameTitle(), character,
                        {pPlayerPortraitsXCoords_For_PlayerBuffAnimsDrawing[character] - 4, 384});
                    render->DrawQuad2D(alert_texture, position);
                }
            }
        }
    } else {
        for (int i = 0; i < pParty->pCharacters.size(); ++i) {
            if (pParty->pCharacters[i].CanAct() && !pParty->pCharacters[i].timeToRecovery) {
                auto alert_texture = hudPortraitAlertForFlags(game_ui_player_alert_green,
                    game_ui_player_alert_yellow, game_ui_player_alert_red,
                    pParty->GetRedAlert(), pParty->GetYellowAlert());
                const Pointi position = hudPortraitAlertPosition(engine->gameTitle(), i,
                    {pPlayerPortraitsXCoords_For_PlayerBuffAnimsDrawing[i] - 4, 384});
                render->DrawQuad2D(alert_texture, position);
            }
        }
    }
    updateFortunesTurnToggles();
}

/**
 * @param showPotential                 Whether unresolved artifact markers appear on the minimap.
 * @return                              Positions and colors of artifact chest dots. Decoration events can locate
 *                                      a chest that has no usable face position.
 */
static std::vector<std::pair<Vec3f, Color>> artifactChestDots(bool showPotential) {
    std::vector<std::pair<Vec3f, Color>> result;
    for (int chestId = 0; chestId < static_cast<int>(vChests.size()); ++chestId) {
        const Chest &chest = vChests[chestId];
        auto isArtifact = [](auto entry) { return isArtifactOrRelicItem(entry->itemId); };
        const ChestArtifactMarkers markers = showPotential ? unresolvedChestArtifactMarkers(chest) : ChestArtifactMarkers{};
        const bool known = std::ranges::any_of(chest.inventory.entries(), isArtifact) || markers.guaranteed;
        if (!known && !markers.possible)
            continue;
        const Color color = known ? ui_game_minimap_artifact_color : colorTable.Lilac;
        if (chest.position) {
            result.emplace_back(*chest.position, color);
            continue;
        }
        for (const LevelDecoration &decoration : pLevelDecorations) {
            if (!decoration.uEventID || !engine->_localEventMap.hasEvent(decoration.uEventID))
                continue;
            const auto &script = engine->_localEventMap.function(decoration.uEventID);
            if (std::ranges::any_of(script, [=](const EvtInstruction &event) {
                    return event.opcode == EVENT_OpenChest && event.data.chest_id == chestId;
                })) {
                result.emplace_back(decoration.vPosition, color);
                break;
            }
        }
    }
    return result;
}

//----- (00441D38) --------------------------------------------------------
void GameUI_DrawMinimap(const Recti &rect, int zoom) {
    // signed int pW;   // ebx@23
    int LineGreyDim;         // eax@23
    //double startx;      // st7@30
    // signed int ypix;  // eax@37
    // uint16_t *v28; // ecx@37
    // signed int xpix;       // edi@40
    int pPoint_X;         // edi@72
    int pPoint_Y;         // ebx@72
    // unsigned int lPitch;  // [sp+20h] [bp-34h]@1
    // signed int pY;        // [sp+20h] [bp-34h]@23
    // signed int pX;        // [sp+24h] [bp-30h]@23
    signed int xpixoffset16;       // [sp+24h] [bp-30h]@37
    signed int ypixoffset16;    // [sp+28h] [bp-2Ch]@37
    // int map_scale;              // [sp+2Ch] [bp-28h]@30
    // signed int pZ;        // [sp+60h] [bp+Ch]@23
    //double starty;            // [sp+60h] [bp+Ch]@30
    Color pColor;

    if (engine->gameTitle() == GameTitle::MM6 && uCurrentlyLoadedLevelType == LEVEL_INDOOR)
        render->DrawQuad2D(assets->getIcon("mapback"), mm6HudMapBackPosition);

    Pointi center = rect.center();
    render->SetUIClipRect(rect);

    bool bWizardEyeActive = pParty->wizardEyeActive();
    Mastery uWizardEyeSkillLevel = pParty->wizardEyeSkillLevel();
    if (CheckHiredNPCSpeciality(NPC_PROFESSION_CARTOGRAPHER)) {
        bWizardEyeActive = true;
        uWizardEyeSkillLevel = uWizardEyeSkillLevel > MASTERY_EXPERT ? uWizardEyeSkillLevel : MASTERY_EXPERT;
    }

    if (engine->config->debug.WizardEye.value()) {
        bWizardEyeActive = true;
        uWizardEyeSkillLevel = MASTERY_MASTER;
    }

    if (uCurrentlyLoadedLevelType == LEVEL_OUTDOOR) {
        // TODO(captainurist): function-local static that owns a texture, make it a member.
        static std::unique_ptr<GraphicsImage> minimaptemp;

        bool partymoved = true;  // TODO(pskelton): actually check for party movement

        if (partymoved) {
            int imageWidth = viewparams->location_minimap->width(); // Assume a square image.

            // Party position in fixpoint image coordinates.
            // Map is 2^16 by 2^16 in in-game coords, but (0, 0) is in the center of the map.
            int partyx16 = static_cast<int>(pParty->pos.x + 32768) * imageWidth;
            int partyy16 = static_cast<int>(32768 - pParty->pos.y) * imageWidth;

            // Top-left corner position in fixpoint image coordinates.
            int startx16 = partyx16 - (rect.w << 16) / (2 * zoom) * imageWidth;
            int starty16 = partyy16 - (rect.h << 16) / (2 * zoom) * imageWidth;

            // TODO(pskelton): could stretch texture rather than rescale
            assert(rect.size() == (engine->gameTitle() == GameTitle::MM6 ? mm6HudMinimapRect.size() :
                                   engine->gameTitle() == GameTitle::MM8 ? mm8HudMinimapRect.size() : Sizei(137, 117)));

            RgbaImage minimapImage = RgbaImage::solid(Color(), rect.size());
            int step16 = (1 << 16) * imageWidth / zoom;
            for (int dstY = 0, srcY16 = starty16; dstY < rect.h; ++dstY, srcY16 += step16) {
                std::span<Color> dstLine = minimapImage[dstY];
                std::span<const Color> srcLine = viewparams->location_minimap->rgba()[srcY16 >> 16];
                for (int dstX = 0, srcX16 = startx16; dstX < rect.w; ++dstX, srcX16 += step16)
                    dstLine[dstX] = srcLine[srcX16 >> 16];
            }

            // draw image
            minimaptemp = GraphicsImage::Create(std::move(minimapImage));
            render->DrawQuad2D(minimaptemp.get(), rect.topLeft());
        } else {
            // no need to update map - just redraw
            render->DrawQuad2D(minimaptemp.get(), rect.topLeft());
        }
        render->BeginLines2D();
    } else if (uCurrentlyLoadedLevelType == LEVEL_INDOOR) {
        if (engine->gameTitle() != GameTitle::MM6)
            render->FillRect(rect, colorTable.NavyBlue);
        uNumBlueFacesInBLVMinimap = 0;
        render->BeginLines2D();
        for (unsigned i = 0; i < (unsigned)pIndoor->mapOutlines.size(); ++i) {
            BLVMapOutline *pOutline = &pIndoor->mapOutlines[i];

            if (pIndoor->faces[pOutline->uFace1ID].Visible() &&
                pIndoor->faces[pOutline->uFace2ID].Visible()) {
                if (pOutline->uFlags & 1 || pIndoor->faces[pOutline->uFace1ID].attributes & FACE_SeenByParty ||
                    pIndoor->faces[pOutline->uFace2ID].attributes & FACE_SeenByParty) {
                    pOutline->uFlags = pOutline->uFlags | 1;
                    pIndoor->_visible_outlines[i >> 3] |= 1 << (7 - i % 8);

                    // Outdoor map size is 65536 x 65536, so we're normalizing the coords the same way it's done for
                    // outdoor maps.
                    Vec2f Vert1 = (pIndoor->vertices[pIndoor->mapOutlines[i].uVertex1ID] - pParty->pos).xy() / 65536.0f;
                    Vec2f Vert2 = (pIndoor->vertices[pIndoor->mapOutlines[i].uVertex2ID] - pParty->pos).xy() / 65536.0f;

                    // In-game VS screen-space Y are flipped.
                    Vert1.y = -Vert1.y;
                    Vert2.y = -Vert2.y;

                    Vec2i linea = center + (zoom * Vert1).toInt();
                    Vec2i lineb = center + (zoom * Vert2).toInt();

                    if (bWizardEyeActive && uWizardEyeSkillLevel >= MASTERY_MASTER &&
                        (pIndoor->faces[pOutline->uFace1ID].Clickable() ||
                            pIndoor->faces[pOutline->uFace2ID].Clickable()) &&
                        (pIndoor->faces[pOutline->uFace1ID].eventId ||
                            pIndoor->faces[pOutline->uFace2ID].eventId)) {
                        if (uNumBlueFacesInBLVMinimap < 49) {
                            pBlueFacesInBLVMinimapIDs[uNumBlueFacesInBLVMinimap++] = i;
                            continue;
                        }
                    }

                    LineGreyDim = std::abs(pOutline->sZ - pParty->pos.z) / 8;
                    if (LineGreyDim > 100) LineGreyDim = 100;
                    render->RasterLine2D(linea, lineb, viewparams->pPalette[-LineGreyDim + 200]);
                }
            }
        }

        for (unsigned i = 0; i < uNumBlueFacesInBLVMinimap; ++i) {
            BLVMapOutline *pOutline = &pIndoor->mapOutlines[pBlueFacesInBLVMinimapIDs[i]];
            int pX = center.x + zoom * (pIndoor->vertices[pOutline->uVertex1ID].x - pParty->pos.x) / 65536.0f;
            int pY = center.y - zoom * (pIndoor->vertices[pOutline->uVertex1ID].y - pParty->pos.y) / 65536.0f;
            int pZ = center.x + zoom * (pIndoor->vertices[pOutline->uVertex2ID].x - pParty->pos.x) / 65536.0f;
            int pW = center.y - zoom * (pIndoor->vertices[pOutline->uVertex2ID].y - pParty->pos.y) / 65536.0f;
            render->RasterLine2D(Pointi(pX, pY), Pointi(pZ, pW), ui_game_minimap_outline_color);
        }
    }

    // opengl needs slightly modified lines to show up properly
    int lineadj = 1;

    // draw objects on the minimap
    if (bWizardEyeActive) {
        const bool showArtifacts = allArtifactsModEnabled();
        const bool showPotential = showArtifacts && engine->config->gameplay.FixPotentialArtifactMinimap.value();
        auto drawTreasureDot = [&](Pointi point, Color color) {
            if (zoom > 512) {
                constexpr int tops[] = {0, -1, -2, -1, 0}; // A diamond five pixels wide.
                for (int dx = -2; dx <= 2; ++dx)
                    render->RasterLine2D(Pointi(point.x + dx, point.y + tops[dx + 2]), Pointi(point.x + dx, point.y + 1 + lineadj), color);
            } else {
                render->RasterLine2D(Pointi(point.x - 1, point.y - 1), Pointi(point.x - 1, point.y + lineadj), color);
                render->RasterLine2D(Pointi(point.x, point.y - 1), Pointi(point.x, point.y + lineadj), color);
            }
        };
        for (unsigned i = 0; i < pSpriteObjects.size(); ++i) {
            if (pSpriteObjects[i].spriteId == SPRITE_NULL || !pSpriteObjects[i].uObjectDescID)
                continue;
            const bool artifact = showArtifacts && !(pSpriteObjects[i].uAttributes & SPRITE_MISSILE) &&
                                  isArtifactOrRelicItem(pSpriteObjects[i].containing_item.itemId);
            if (!artifact && uWizardEyeSkillLevel < MASTERY_EXPERT)
                continue;
            // if (uWizardEyeSkillLevel == 1
            pPoint_X = center.x + (pSpriteObjects[i].vPosition.x - pParty->pos.x) * zoom / 65536.0f;
            pPoint_Y = center.y - (pSpriteObjects[i].vPosition.y - pParty->pos.y) * zoom / 65536.0f;
            // if ( pPoint_X >= render->raster_clip_x && pPoint_X <=
            // render->raster_clip_z &&
            //     pPoint_Y >= render->raster_clip_y && pPoint_Y <=
            //     render->raster_clip_w)
            {
                if (artifact) {
                    drawTreasureDot(Pointi(pPoint_X, pPoint_Y), ui_game_minimap_artifact_color);
                } else if (pObjectTable->pObjects[pSpriteObjects[i].uObjectDescID]
                        .uFlags &
                    OBJECT_DESC_UNPICKABLE) {
                    render->RasterLine2D(Pointi(pPoint_X, pPoint_Y), Pointi(pPoint_X + 1, pPoint_Y + 1),
                                         ui_game_minimap_projectile_color);
                } else {
                    drawTreasureDot(Pointi(pPoint_X, pPoint_Y), ui_game_minimap_treasure_color);
                }
            }
        }
        if (showArtifacts) {
            for (const auto &[position, color] : artifactChestDots(showPotential)) {
                pPoint_X = center.x + (position.x - pParty->pos.x) * zoom / 65536.0f;
                pPoint_Y = center.y - (position.y - pParty->pos.y) * zoom / 65536.0f;
                drawTreasureDot(Pointi(pPoint_X, pPoint_Y), color);
            }
        }
        for (const Actor &actor : pActors) {
            if (actor.aiState != Removed &&
                actor.aiState != Disabled &&
                (actor.aiState == Dead || actor.ActorNearby())) {
                pPoint_X = center.x + (actor.pos.x - pParty->pos.x) * zoom / 65536.0f;
                pPoint_Y = center.y - (actor.pos.y - pParty->pos.y) * zoom / 65536.0f;
                // if ( pPoint_X >= render->raster_clip_x && pPoint_X <=
                // render->raster_clip_z
                //  && pPoint_Y >= render->raster_clip_y && pPoint_Y <=
                //  render->raster_clip_w )
                {
                    pColor = ui_game_minimap_actor_friendly_color;
                    if (actor.attributes & ACTOR_HOSTILE)
                        pColor = ui_game_minimap_actor_hostile_color;
                    if (actor.aiState == Dead) {
                        pColor = ui_game_minimap_actor_corpse_color;
                        if (showArtifacts && actor.carriesArtifact()) {
                            pColor = ui_game_minimap_artifact_color;
                        } else if (showPotential && actor.mayRollArtifactLoot() && !(actor.attributes & ACTOR_CORPSE_LOOT_ROLLED)) {
                            pColor = colorTable.Lilac;
                        }
                    }
                    if (zoom > 1024) {
                        render->RasterLine2D(Pointi(pPoint_X - 2, pPoint_Y - 1), Pointi(pPoint_X - 2, pPoint_Y + 1 + lineadj),
                                             pColor);
                        render->RasterLine2D(Pointi(pPoint_X - 1, pPoint_Y - 2), Pointi(pPoint_X - 1, pPoint_Y + 2 + lineadj),
                                             pColor);
                        render->RasterLine2D(Pointi(pPoint_X, pPoint_Y - 2), Pointi(pPoint_X, pPoint_Y + 2 + lineadj),
                                             pColor);
                        render->RasterLine2D(Pointi(pPoint_X + 1, pPoint_Y - 2), Pointi(pPoint_X + 1, pPoint_Y + 2 + lineadj),
                                             pColor);
                        render->RasterLine2D(Pointi(pPoint_X + 2, pPoint_Y - 1), Pointi(pPoint_X + 2, pPoint_Y + 1 + lineadj),
                                             pColor);
                    } else {
                        render->RasterLine2D(Pointi(pPoint_X - 1, pPoint_Y - 1), Pointi(pPoint_X - 1, pPoint_Y + lineadj),
                                             pColor);
                        render->RasterLine2D(Pointi(pPoint_X, pPoint_Y - 1), Pointi(pPoint_X, pPoint_Y + lineadj),
                                             pColor);
                    }
                }
            }
        }
        for (unsigned i = 0; i < (signed int)pLevelDecorations.size(); ++i) {
            if (pLevelDecorations[i].uFlags & LEVEL_DECORATION_VISIBLE_ON_MAP) {
                pPoint_X = center.x + (pLevelDecorations[i].vPosition.x - pParty->pos.x) * zoom / 65536.0f;
                pPoint_Y = center.y - (pLevelDecorations[i].vPosition.y - pParty->pos.y) * zoom / 65536.0f;

                // if ( pPoint_X >= render->raster_clip_x && pPoint_X <=
                // render->raster_clip_z
                //  && pPoint_Y >= render->raster_clip_y && pPoint_Y <=
                //  render->raster_clip_w )
                {
                    if ((signed int)zoom > 512) {
                        render->RasterLine2D(Pointi(pPoint_X - 1, pPoint_Y - 1), Pointi(pPoint_X - 1, pPoint_Y + 1), ui_game_minimap_decoration_color_1);
                        render->RasterLine2D(Pointi(pPoint_X, pPoint_Y - 1), Pointi(pPoint_X, pPoint_Y + 1), ui_game_minimap_decoration_color_1);
                        render->RasterLine2D(Pointi(pPoint_X + 1, pPoint_Y - 1), Pointi(pPoint_X + 1, pPoint_Y + 1), ui_game_minimap_decoration_color_1);
                    } else {
                        render->RasterLine2D(Pointi(pPoint_X, pPoint_Y), Pointi(pPoint_X, pPoint_Y), ui_game_minimap_decoration_color_1);
                    }
                }
            }
        }
    }

    render->EndLines2D();

    // draw arrow on the minimap(include. Ritor1)
    unsigned arrow_idx;
    int rotate = pParty->_viewYaw & TrigLUT.uDoublePiMask;
    if (engine->gameTitle() == GameTitle::MM6) {
        arrow_idx = mm6HudMinimapArrowIndex(rotate);
    } else {
        if (rotate <= 1920) arrow_idx = 6;
        if (rotate < 1664) arrow_idx = 5;
        if (rotate <= 1408) arrow_idx = 4;
        if (rotate < 1152) arrow_idx = 3;
        if (rotate <= 896) arrow_idx = 2;
        if (rotate < 640) arrow_idx = 1;
        if (rotate <= 384) arrow_idx = 0;
        if (rotate < 128 || rotate > 1920) arrow_idx = 7;
    }
    render->DrawQuad2D(game_ui_minimap_dirs[arrow_idx], {center.x - 3, center.y - 3});
    if (engine->gameTitle() == GameTitle::MM8) {
        render->ResetUIClipRect();
        return; // The MM8 HUD draws its compass and map frame itself.
    }

    if (engine->gameTitle() == GameTitle::MM6) {
        render->SetUIClipRect(mm6HudCompassClipRect);
        render->DrawQuad2D(game_ui_minimap_compass, mm6HudCompassPosition(pParty->_viewYaw & TrigLUT.uDoublePiMask));
    } else {
        render->SetUIClipRect(Recti(541, 0, 26, 480));
        render->DrawQuad2D(game_ui_minimap_compass, {static_cast<int>(floorf((pParty->_viewYaw * 0.1171875) + 0.5f) + 285), 136});
    }
    render->ResetUIClipRect();
    if (engine->gameTitle() == GameTitle::MM6) {
        // MM6 draws its hour-selected panel over the completed automap.
        const std::string_view panel = mm6TopPanelIconForHour(GameTitle::MM6, pParty->uCurrentHour);
        render->DrawQuad2D(assets->getIcon(panel), {468, 0});
    } else {
        render->DrawQuad2D(game_ui_minimap_frame, {468, 0});
    }
}

//----- (00441498) --------------------------------------------------------
void GameUI_DrawTorchlightAndWizardEye() {
    if (engine->gameTitle() == GameTitle::MM6)
        return; // MM6 has no torch light sprite, and draws its wizard eye with the party buffs.

    if (current_screen_type == SCREEN_GAME ||
        current_screen_type == SCREEN_MENU ||
        current_screen_type == SCREEN_OPTIONS ||
        current_screen_type == SCREEN_REST ||
        current_screen_type == SCREEN_SPELL_BOOK ||
        current_screen_type == SCREEN_CHEST ||
        current_screen_type == SCREEN_SAVEGAME ||
        current_screen_type == SCREEN_LOADGAME ||
        current_screen_type == SCREEN_CHEST_INVENTORY ||
        current_screen_type == SCREEN_BOOKS ||
        current_screen_type == SCREEN_BRANCHLESS_NPC_DIALOG ||
        current_screen_type == SCREEN_QUICK_REFERENCE) {
        if (pParty->TorchlightActive()) {
            render->DrawQuad2D(pIconsFrameTable->animationFrame(game_ui_torchLight, animTimer->time()), {468, 0});
        }
        if (pParty->wizardEyeActive()) {
            render->DrawQuad2D(pIconsFrameTable->animationFrame(game_ui_wizardEye, animTimer->time()), {606, 0});
        }
    }
}

//----- (00491F87) --------------------------------------------------------
void GameUI_DrawHiredNPCs() {
    signed int uFrameID;            // [sp+24h] [bp-18h]@19

    if (!isHirelingsBlockedOnMap(engine->gameTitle(), engine->_currentLoadedMapId)) {
        FlatHirelings buf;
        buf.Prepare();

        for (int i = pParty->hirelingScrollPosition, count = 0; i < buf.Size() && count < 2; i++, count++) {
            std::string pContainer = fmt::format("NPC{:03}", buf.Get(i)->portraitId);
            const bool mm6 = engine->gameTitle() == GameTitle::MM6;
            int npcX = mm6 ? mm6HudHirelingPositions[count].x : pHiredNPCsIconsOffsetsX[count];
            int npcY = mm6 ? mm6HudHirelingPositions[count].y : pHiredNPCsIconsOffsetsY[count];
            render->DrawQuad2D(assets->getIcon(pContainer), {npcX, npcY});

            // Dark sacrifice animation.
            if (!buf.IsFollower(i) && buf.GetSacrificeStatus(i)->inProgress) {
                render->DrawQuad2D(
                    pIconsFrameTable->animationFrame(pIconsFrameTable->animationId("spell96"), buf.GetSacrificeStatus(i)->elapsedTime),
                    {npcX, npcY});
            }
        }

        if (engine->gameTitle() == GameTitle::MM6) {
            if (pParty->hirelingScrollPosition > 0)
                render->DrawQuad2D(ui_btn_npc_left, mm6HudNpcLeftArrowPosition);
            if (pParty->hirelingScrollPosition < static_cast<int>(buf.Size()) - 2)
                render->DrawQuad2D(ui_btn_npc_right, mm6HudNpcRightArrowPosition);
        }
    }
}

//----- (004178FE) --------------------------------------------------------
Color UI_GetHealthManaAndOtherQualitiesStringColor(int actual_value,
                                                          int base_value) {
    uint16_t R, G, B;

    if (actual_value == base_value) {
        return colorTable.White; // Default - white.
    } else if (actual_value < base_value) {
        // GrayFace's stat-color hook uses -1 for a zero base and preserves signed division otherwise.
        const int divisor = base_value == 0 ? -1 : base_value;
        if (100LL * actual_value / divisor >= 25)  // Yellow above the quarter-base threshold.
            R = 255, G = 255, B = 100;
        else  // Red( current_pos < 1/4 )
            R = 255, G = 0, B = 0;
    } else {  // Green
        R = 0, G = 255, B = 0;
    }

    return Color(R, G, B);
}

//----- (00417939) --------------------------------------------------------
Color GetConditionDrawColor(Condition uConditionIdx) {
    switch (uConditionIdx) {
        case CONDITION_ZOMBIE:
        case CONDITION_GOOD:
            return ui_character_condition_normal_color;

        case CONDITION_CURSED:
        case CONDITION_WEAK:
        case CONDITION_FEAR:
        case CONDITION_DRUNK:
        case CONDITION_INSANE:
        case CONDITION_POISON_WEAK:
        case CONDITION_DISEASE_WEAK:
            return ui_character_condition_light_color;

        case CONDITION_SLEEP:
        case CONDITION_POISON_MEDIUM:
        case CONDITION_DISEASE_MEDIUM:
        case CONDITION_PARALYZED:
        case CONDITION_UNCONSCIOUS:
            return ui_character_condition_moderate_color;

        case CONDITION_POISON_SEVERE:
        case CONDITION_DISEASE_SEVERE:
        case CONDITION_DEAD:
        case CONDITION_PETRIFIED:
        case CONDITION_ERADICATED:
            return ui_character_condition_severe_color;
        default:
            assert(false);
            return Color();
    }
}

//----- (00495430) --------------------------------------------------------
std::string GetReputationString(int reputation) {
    if (reputation >= 25)
        return localization->str(LSTR_REPUTATION_HATED);
    else if (reputation >= 6)
        return localization->str(LSTR_REPUTATION_UNFRIENDLY);
    else if (reputation >= -5)
        return localization->str(LSTR_REPUTATION_NEUTRAL);
    else if (reputation >= -24)
        return localization->str(LSTR_REPUTATION_FRIENDLY);
    else
        return localization->str(LSTR_REPUTATION_LIKED);
}

void GameUI_handleHintMessage(UIMessageType type, int param) {
    switch (type) {
        case UIMSG_HintSelectRemoveQuickSpellBtn: {
            if (engine->gameTitle() == GameTitle::MM6) {
                hintMM6QuickSpellButton(static_cast<MM6QuickSpellAction>(param));
                break;
            }
            if (spellbookSelectedSpell != SPELL_NONE && spellbookSelectedSpell != pParty->activeCharacter().uQuickSpell) {
                engine->_statusBar->setPermanent(LSTR_SET_S_AS_THE_READY_SPELL, pSpellStats->pInfos[spellbookSelectedSpell].name);
            } else {
                if (pParty->activeCharacter().uQuickSpell != SPELL_NONE)
                    engine->_statusBar->setPermanent(LSTR_CLICK_HERE_TO_REMOVE_YOUR_QUICK_SPELL);
                else
                    engine->_statusBar->setPermanent(LSTR_SELECT_A_SPELL_THEN_CLICK_HERE_TO_SET_A);
            }
            break;
        }

        case UIMSG_Spellbook_ShowHightlightedSpellInfo: {
            if (!pParty->hasActiveCharacter())
                break;
            SpellId selectedSpell = static_cast<SpellId>(param);
            if (engine->gameTitle() == GameTitle::MM6 && !pParty->activeCharacter().bHaveSpell[selectedSpell] && !engine->config->debug.AllMagic.value())
                break; // MM6 has a button on every spell cell, known or not.
            if (isHoldingMouseRightButton()) {
                dword_507B00_spell_info_to_draw_in_popup = selectedSpell;
            }
            if (engine->gameTitle() == GameTitle::MM8) {
                const std::string &name = pSpellStats->pInfos[selectedSpell].name;
                MM8SpellHover &hover = mm8SpellHover;
                if (!hover.hoveredBefore || hover.spell != selectedSpell)
                    hover = {selectedSpell, {}, isHoldingMouseRightButton()}; // A right press made elsewhere offers nothing.
                hover.hovered = true;
                if (isHoldingMouseRightButton() && !hover.rightHeld)
                    hover.offer = localization->format(spellbookSelectedSpell == selectedSpell ? LSTR_CAST_S : LSTR_SELECT_S, name);
                hover.rightHeld = isHoldingMouseRightButton();
                engine->_statusBar->setPermanent(hover.offer.empty() ? name : hover.offer);
            } else if (spellbookSelectedSpell == selectedSpell) {
                engine->_statusBar->setPermanent(LSTR_CAST_S, pSpellStats->pInfos[selectedSpell].name);
            } else {
                engine->_statusBar->setPermanent(LSTR_SELECT_S, pSpellStats->pInfos[selectedSpell].name);
            }
            break;
        }

        case UIMSG_ShowStatus_DateTime: {
            CivilTime time = pParty->GetPlayingTime().toCivilTime();
            std::string status = fmt::format(
                "{}:{:02}{} {} {} {} {}",
                time.hourAmPm,
                time.minute,
                localization->amPm(time.isPm),
                localization->dayName(time.dayOfWeek - 1),
                time.day,
                localization->monthName(time.month - 1),
                time.year);
            engine->_statusBar->setPermanent(status);
            break;
        }

        case UIMSG_ShowStatus_ManaHP: {
            if (param < 1 || param > std::ssize(pParty->pCharacters))
                break;
            Character* character = &pParty->pCharacters[param - 1];
            engine->_statusBar->setPermanent(fmt::format("{} / {} {}    {} / {} {}",
                character->GetHealth(), character->GetMaxHealth(), localization->str(LSTR_HIT_POINTS),
                character->GetMana(), character->GetMaxMana(), localization->str(LSTR_SPELL_POINTS)));
            break;
        }

        case UIMSG_ShowStatus_Player: {
            if (param < 0 || param >= std::ssize(pParty->pCharacters)) {
                engine->_statusBar->clearPermanent(); // An empty party slot, which only MM8 has, names nobody.
                break;
            }
            Character* character = &pParty->pCharacters[param];
            engine->_statusBar->setPermanent(fmt::format("{}: {}", NameAndTitle(*character),
                localization->characterConditionName(character->GetMajorConditionIdx())));
            break;
        }

        case UIMSG_ShowStatus_Food: {
            engine->_statusBar->setPermanent(LSTR_YOU_HAVE_LU_FOOD, pParty->GetFood());
            break;
        }

        case UIMSG_ShowStatus_Funds: {
            if (engine->gameTitle() == GameTitle::MM8) {
                const uint32_t bank = mm8::currencyBits(pParty->uNumGoldInBank);
                const uint32_t total = mm8::totalCurrency(mm8::currencyBits(pParty->uNumGold), bank);
                // Typed printf preserves a wide signed argument for %d, while uint32_t is coerced to signed int.
                engine->_statusBar->setPermanent(LSTR_YOU_HAVE_D_TOTAL_GOLD_D_IN_THE_BANK, int64_t{total}, int64_t{bank});
            } else {
                const int legacyTotal = mm8::currencyStorage(mm8::currencyWord(pParty->GetGold()) + mm8::currencyBits(pParty->uNumGoldInBank));
                engine->_statusBar->setPermanent(LSTR_YOU_HAVE_D_TOTAL_GOLD_D_IN_THE_BANK, legacyTotal, pParty->uNumGoldInBank);
            }
            break;
        }

        case UIMSG_HintBeaconSlot: {
            if (auto *book = dynamic_cast<GUIWindow_MM6LloydsBook *>(pGUIWindow_CurrentMenu.get())) {
                book->hintBeaconSlot(param);
            } else if (pGUIWindow_CurrentMenu) {
                (dynamic_cast<GUIWindow_LloydsBook*>(pGUIWindow_CurrentMenu.get()))->hintBeaconSlot(param);
            }
            break;
        }

        case UIMSG_HintTownPortal: {
            if (auto *mm6Book = dynamic_cast<GUIWindow_MM6TownPortalBook *>(pGUIWindow_CurrentMenu.get())) {
                mm6Book->hintTown(param);
            } else if (pGUIWindow_CurrentMenu) {
                (dynamic_cast<GUIWindow_TownPortalBook*>(pGUIWindow_CurrentMenu.get()))->hintTown(param);
            }
            break;
        }

        case UIMSG_7A: {
            // unknown
            // button msg UIMSG_InventoryLeftClick
            break;
        }

        default: {
            MM_WARNING("GameUI_handleHintMessage - Unhandled message type: {}", static_cast<int>(type));
            break;
        }
    }
}
