#include <memory>
#include <unordered_set>
#include <unordered_map>
#include <string>

#include "GameMenu.h"

#include "Game.h"

#include "Engine/AssetsManager.h"
#include "Engine/Data/InterfaceSound.h"
#include "Engine/Engine.h"
#include "Engine/MM8/MM8RosterAdmission.h"
#include "Engine/MM8/MM8Sounds.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Localization.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/Party.h"
#include "Engine/SaveLoad.h"
#include "Engine/MM8/MM8SessionPersistence.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/Timer.h"
#include "Engine/EngineIocContainer.h"

#include "Library/Platform/Interface/PlatformEnums.h"
#include "Io/InputEnums.h"
#include "Io/KeyboardInputHandler.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/UI/MM6GameMenuLayout.h"
#include "GUI/UI/MM6SaveLoadMenu.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/MM7SessionMods.h"
#include "GUI/UI/MM8Storage.h"
#include "GUI/UI/UISaveLoad.h"
#include "GUI/UI/UIStatusBar.h"

#include "Media/Audio/AudioPlayer.h"
#include "Utility/MapAccess.h"
#include "Utility/Exception.h"

enum class CurrentConfirmationState {
    CONFIRM_NONE,
    CONFIRM_NEW_GAME,
    CONFIRM_QUIT
};
using enum CurrentConfirmationState;

CurrentConfirmationState confirmationState = CONFIRM_NONE;

InputAction currently_selected_action_for_binding = INPUT_ACTION_INVALID;  // 506E68
std::unordered_set<InputAction> key_map_conflicted;  // 506E6C
std::unordered_map<InputAction, PlatformKey> curr_key_map;

void Game_StartNewGameWhilePlaying(bool force_start) {
    if (engine->gameTitle() == GameTitle::MM8) {
        try {
            mm8::validateLiveRecruitNewGame();
        } catch (const Exception &error) {
            engine->_statusBar->setEvent("New Game unavailable: " + std::string(error.what()));
            confirmationState = CONFIRM_NONE;
            return;
        }
    }
    if (confirmationState == CONFIRM_NEW_GAME || force_start) {
        engine->_messageQueue->clear();
        // pGUIWindow_CurrentMenu->Release();
        uGameState = GAME_STATE_NEWGAME_OUT_GAMEMENU;
        current_screen_type = SCREEN_GAME;
        engine->_statusBar->clearAll();
    } else {
        engine->_statusBar->setEvent(LSTR_ARE_YOU_SURE_CLICK_AGAIN_TO_START_A_NEW);
        pAudioPlayer->playUISound(INTERFACE_SOUND_QUEST);
        confirmationState = CONFIRM_NEW_GAME;
    }
}

void Game_QuitGameWhilePlaying(bool force_quit) {
    if (confirmationState == CONFIRM_QUIT || force_quit) {
        engine->_messageQueue->clear();
        // pGUIWindow_CurrentMenu->Release();
        current_screen_type = SCREEN_GAME;
        pAudioPlayer->stopSounds();
        pAudioPlayer->playUISound(SOUND_WoodDoorClosing);
        uGameState = GAME_STATE_GAME_QUITTING_TO_MAIN_MENU;
        engine->_statusBar->clearAll();
    } else {
        engine->_statusBar->setEvent(LSTR_ARE_YOU_SURE_CLICK_AGAIN_TO_QUIT);
        pAudioPlayer->playUISound(INTERFACE_SOUND_QUEST);
        confirmationState = CONFIRM_QUIT;
    }
}

void Game_OpenLoadGameDialog() {
    if (engine->gameTitle() == GameTitle::MM8 && !mm8::startupSessionProfile()) {
        const std::string refusal = mm8::startupSessionProfileRefusal();
        engine->_statusBar->setEvent(refusal.empty() ? "Loading is unavailable in the MM8 session preview." : refusal);
        return;
    }
    engine->_messageQueue->clear();
    engine->_statusBar->clearEvent();
    // LoadUI_Load(1);
    current_screen_type = SCREEN_LOADGAME;
    pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_Load>(true);
}

struct VolumeSliderLayout {
    Pointi leftArrow;
    Pointi rightArrow;
    int barX = 0;
    int notchWidth = 0;
};

static VolumeSliderLayout volumeSliderLayout(int mm7Y, int mm6Y) {
    if (engine->gameTitle() == GameTitle::MM6)
        return {{mm6ControlsLeftArrowX, mm6Y}, {mm6ControlsRightArrowX, mm6Y}, mm6ControlsSliderX, mm6ControlsSliderNotch};
    if (engine->gameTitle() == GameTitle::MM8) {
        const int y = mm7Y == 162 ? 203 : mm7Y == 216 ? 274 : 344;
        // Bar clicks are a port convenience: ten cells over the native track. Native arrows remain exact.
        return {{337, y}, {551, y}, 356, 20};
    }
    return {{243, mm7Y}, {435, mm7Y}, 263, 17};
}

/**
 * @param level                         Current volume level.
 * @param param                         4 for the left arrow, 5 for the right arrow, anything else for the bar.
 * @param layout                        Where the slider is.
 * @return                              New volume level, unclamped.
 */
static int clickVolumeSlider(int level, int param, const VolumeSliderLayout &layout) {
    if (param == 4) {
        new OnButtonClick(layout.leftArrow, {0, 0}, pBtn_SliderLeft, std::string(), false);
        return level - 1;
    }
    if (param == 5) {
        new OnButtonClick(layout.rightArrow, {0, 0}, pBtn_SliderRight, std::string(), false);
        return level + 1;
    }
    return (EngineIocContainer::ResolveMouse()->position().x - layout.barX) / layout.notchWidth;
}

Menu::Menu() {
    mouse = EngineIocContainer::ResolveMouse();
}

Menu::~Menu() = default;

void Menu::EventLoop() {
    while (engine->_messageQueue->haveMessages()) {
        UIMessageType msg;
        int param, param2;
        engine->_messageQueue->popMessage(&msg, &param, &param2);

        switch (msg) {
            case UIMSG_StartNewGame:
                Game_StartNewGameWhilePlaying(param);
                continue;
            case UIMSG_Quit:
                Game_QuitGameWhilePlaying(param);
                continue;
            case UIMSG_Game_OpenLoadGameDialog:
                Game_OpenLoadGameDialog();
                continue;

            case UIMSG_ArrowUp:
                saveLoadMenu()->scrollUp();
                new OnButtonClick(saveLoadPressedPosition(pBtnArrowUp, {215, 199}), {17, 17}, pBtnArrowUp);
                continue;

            case UIMSG_DownArrow:
                saveLoadMenu()->scrollDown();
                new OnButtonClick(saveLoadPressedPosition(pBtnDownArrow, {215, 323}), {17, 17}, pBtnDownArrow);
                continue;

            case UIMSG_Cancel:
                new OnCancel(saveLoadPressedPosition(pBtnCancel, {350, 302}), {106, 42}, pBtnCancel);
                continue;

            case UIMSG_SaveLoadBtn:
                new OnSaveLoad(saveLoadPressedPosition(pBtnLoadSlot, {241, 302}), {106, 42}, pBtnLoadSlot);
                continue;
            case UIMSG_SelectLoadSlot:
                saveLoadMenu()->slotClicked(param, param2);
                continue;
            case UIMSG_LoadGame:
                if (!saveLoadMenu()->hasSelectedSlot())
                    continue;
                if (!saveLoadMenu()->hasLoadableSelectedSlot()) {
                    pAudioPlayer->playUISound(SOUND_error);
                    continue;
                }
                if (engine->gameTitle() == GameTitle::MM6 ? mm6LoadOverGame(saveLoadMenu()->selectedSlot().fileName) :
                                                             loadGame(saveLoadMenu()->selectedSlot().fileName))
                    uGameState = GAME_STATE_LOADING_GAME;
                continue;
            case UIMSG_SaveGame: {
                pAudioPlayer->playUISound(SOUND_StartMainChoice02);
                GUIWindow_SaveLoad *menu = saveLoadMenu();
                if (pGUIWindow_CurrentMenu->keyboard_input_status == WINDOW_INPUT_IN_PROGRESS) {
                    if (keyboardInputHandler->GetTextInput().empty())
                        continue; // Saves need a name, keep the input open.
                    menu->setSelectedSlotName(keyboardInputHandler->GetTextInput());
                    keyboardInputHandler->EndTextInput();
                } else if (menu->selectedSlot().fileName.empty() && menu->selectedSlot().header.name.empty()) {
                    // Don't just save into the new save slot, ask for the save name first.
                    keyboardInputHandler->StartTextInput(TEXT_INPUT_TEXT, 19, pGUIWindow_CurrentMenu.get());
                    continue;
                }
                doSavegame(menu->selectedSlot().fileName, menu->selectedSlot().header.name);
                continue;
            }
            case UIMSG_Game_OpenSaveGameDialog: {
                if (engine->gameTitle() == GameTitle::MM8 && !mm8::startupSessionProfile()) {
                    const std::string refusal = mm8::startupSessionProfileRefusal();
                    engine->_statusBar->setEvent(refusal.empty() ? "Saving is unavailable in the MM8 session preview." : refusal);
                    continue;
                }
                if (isCurrentMapArena()) {
                    engine->_statusBar->setEvent(LSTR_NO_SAVING_IN_THE_ARENA);
                    pAudioPlayer->playUISound(SOUND_error);
                } else if (engine->gameTitle() == GameTitle::MM8 && pParty->bTurnBasedModeOn) {
                    engine->_statusBar->setEvent(mm8::turnBasedSaveRefusal);
                    pAudioPlayer->playUISound(SOUND_error);
                } else {
                    engine->_statusBar->clearEvent();
                    current_screen_type = SCREEN_SAVEGAME;
                    pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_Save>();
                }
                continue;
            }
            case UIMSG_SaveLoadScroll:
                saveLoadMenu()->scrollWithMouse(mouse->position());
                continue;
            case UIMSG_Game_OpenOptionsDialog:  // Open
            {
                if (current_screen_type == SCREEN_KEYBOARD_OPTIONS) {
                    if (!key_map_conflicted.empty()) {
                        pAudioPlayer->playUISound(SOUND_error);
                        break;
                    }
                    keyboardActionMapping->applyKeybindings(curr_key_map);
                    keyboardInputHandler->EndTextInput();
                    currently_selected_action_for_binding = INPUT_ACTION_INVALID;
                }
                engine->_messageQueue->clear();

                pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_GameOptions>();
                current_screen_type = SCREEN_OPTIONS;

                continue;
            }

            case UIMSG_OpenMM7SessionMods:
                if (engine->gameTitle() == GameTitle::MM8 && current_screen_type == SCREEN_MENU && engine->_statusBar->showsEvent())
                    continue; // The message covers the MM8 menu's Session mods button, which GUIWindow_GameMenu::Update leaves undrawn.
                if (engine->gameTitle() == GameTitle::MM7 || engine->gameTitle() == GameTitle::MM8) {
                    engine->_messageQueue->clear();
                    pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_MM7SessionMods>();
                    current_screen_type = SCREEN_OPTIONS;
                }
                continue;

            case UIMSG_OpenMM8Storage:
                if (current_screen_type == SCREEN_OPTIONS && engine->gameTitle() == GameTitle::MM8 && mm8::mods::storageEnabled(GameTitle::MM8)) {
                    engine->_messageQueue->clear();
                    pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_MM8Storage>();
                }
                continue;

            case UIMSG_MM8StorageControl:
                if (auto *storage = dynamic_cast<GUIWindow_MM8Storage *>(pGUIWindow_CurrentMenu.get()))
                    storage->handleInput(param);
                continue;

            case UIMSG_OpenKeyMappingOptions:  // Open
            {
                engine->_messageQueue->clear();

                pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_GameKeyBindings>();  // GameMenuUI_OptionsKeymapping_Load();
                current_screen_type = SCREEN_KEYBOARD_OPTIONS;

                continue;
            }

            case UIMSG_ChangeKeyButton: {
                if (currently_selected_action_for_binding != INPUT_ACTION_INVALID) {
                    pAudioPlayer->playUISound(SOUND_error);
                } else {
                    currently_selected_action_for_binding = (InputAction)param;
                    if (KeyboardPageNum != 1)
                        currently_selected_action_for_binding = (InputAction)(param + 14);
                    keyboardInputHandler->StartTextInput(TEXT_INPUT_TEXT, 1, pGUIWindow_CurrentMenu.get());
                }
                continue;
            }

            case UIMSG_ResetKeyMapping: {
                curr_key_map = keyboardActionMapping->defaultKeybindings(KEYBINDINGS_CONFIGURABLE);
                keyboardActionMapping->applyKeybindings(curr_key_map);
                key_map_conflicted.clear();
                pAudioPlayer->playUISound(SOUND_chimes);
                continue;
            }

            case UIMSG_SelectKeyPage1:
                KeyboardPageNum = 1;
                continue;
            case UIMSG_SelectKeyPage2:
                KeyboardPageNum = 2;
                continue;

            case UIMSG_OpenVideoOptions: {
                engine->_messageQueue->clear();

                pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_GameVideoOptions>();
                current_screen_type = SCREEN_VIDEO_OPTIONS;

                continue;
            }

            case UIMSG_ChangeGammaLevel: {
                const bool mm8 = engine->gameTitle() == GameTitle::MM8;
                int gammalevel = engine->config->graphics.Gamma.value();
                if (param == 4) {
                    gammalevel--;
                    new OnButtonClick(mm8 ? pBtn_SliderLeft->rect.topLeft() : Pointi(21, 161), {0, 0}, pBtn_SliderLeft, std::string(), false);
                } else if (param == 5) {
                    gammalevel++;
                    new OnButtonClick(mm8 ? pBtn_SliderRight->rect.topLeft() : Pointi(213, 161), {0, 0}, pBtn_SliderRight, std::string(), false);
                } else {
                    Pointi pt = mouse->position();
                    gammalevel = mm8 ? (pt.x - 84) / 20 : (pt.x - 42) / 17;
                }

                engine->config->graphics.Gamma.setValue(gammalevel);
                pAudioPlayer->playUISound(SOUND_ClickMovingSelector);

                gamma_preview_image = GraphicsImage::Create(render->MakeViewportScreenshot(mm8 ? 276 : 155, mm8 ? 174 : 117));
                continue;
            }
            case UIMSG_ToggleBloodsplats:
                engine->config->graphics.BloodSplats.toggle();
                continue;
            case UIMSG_ToggleColoredLights:
                engine->config->graphics.ColoredLights.toggle();
                continue;
            case UIMSG_ToggleTint:
                engine->config->graphics.Tinting.toggle();
                continue;

            case UIMSG_ChangeMusicVolume: {
                const bool nativePreview = engine->gameTitle() == GameTitle::MM8 && engine->config->gameplay.FixMM8VolumePreviewSounds.value();
                int new_level = clickVolumeSlider(engine->config->settings.MusicLevel.value(), param, volumeSliderLayout(216, mm6ControlsMusicY));
                engine->config->settings.MusicLevel.setValue(new_level);
                pAudioPlayer->SetMusicVolume(engine->config->settings.MusicLevel.value());
                if (!nativePreview || new_level > 0)
                    pAudioPlayer->playSound(nativePreview ? mm8::kMusicVolumePreviewSound : SOUND_hurp, SOUND_MODE_MUSIC);
                continue;
            }

            case UIMSG_ChangeSoundVolume: {
                const bool nativePreview = engine->gameTitle() == GameTitle::MM8 && engine->config->gameplay.FixMM8VolumePreviewSounds.value();
                int new_level = clickVolumeSlider(engine->config->settings.SoundLevel.value(), param, volumeSliderLayout(162, mm6ControlsSoundY));
                engine->config->settings.SoundLevel.setValue(new_level);

                pAudioPlayer->SetMasterVolume(engine->config->settings.SoundLevel.value());
                pAudioPlayer->playExclusiveSound(nativePreview ? mm8::kEffectsVolumePreviewSound : SOUND_church);
                continue;
            }
            case UIMSG_ToggleFlipOnExit:
                engine->config->settings.FlipOnExit.toggle();
                continue;
            case UIMSG_ToggleAlwaysRun:
                engine->config->settings.AlwaysRun.toggle();
                continue;
            case UIMSG_ToggleWalkSound:
                engine->config->settings.WalkSound.toggle();
                continue;
            case UIMSG_ToggleShowDamage:
                engine->config->settings.ShowHits.toggle();
                continue;
            case UIMSG_ChangeVoiceVolume: {
                int new_level = clickVolumeSlider(engine->config->settings.VoiceLevel.value(), param, volumeSliderLayout(270, mm6ControlsVoiceY));
                engine->config->settings.VoiceLevel.setValue(new_level);
                pAudioPlayer->SetVoiceVolume(engine->config->settings.VoiceLevel.value());
                if (engine->config->settings.VoiceLevel.value() > 0) {
                    SoundId previewSound = SOUND_hf445a;
                    if (engine->gameTitle() == GameTitle::MM6)
                        previewSound = static_cast<SoundId>(5044); // MM6.exe 0x42E90C, MaleA22a.
                    else if (engine->gameTitle() == GameTitle::MM8 && engine->config->gameplay.FixMM8VolumePreviewSounds.value())
                        previewSound = mm8::kVoiceVolumePreviewSound;
                    pAudioPlayer->playSound(previewSound, SOUND_MODE_SPEECH);
                }
                continue;
            }
            case UIMSG_SetTurnSpeed:
                if (param)
                    pParty->_viewYaw = param * pParty->_viewYaw / param;
                engine->config->settings.TurnSpeed.setValue(param);
                continue;

            case UIMSG_SetGraphicsMode:
                assert(false);  // Nomad: graphicsmode as it was now removed
                continue;

            case UIMSG_GameMenu_ReturnToGame:
                // pGUIWindow_CurrentMenu->Release();
                gameTimer->setPaused(false);
                current_screen_type = SCREEN_GAME;
                continue;

            case UIMSG_Escape:
                confirmationState = CONFIRM_NONE;

                if (current_screen_type == SCREEN_KEYBOARD_OPTIONS) {
                    if (!key_map_conflicted.empty()) {
                        pAudioPlayer->playUISound(SOUND_error);
                        break;
                    }
                    keyboardActionMapping->applyKeybindings(curr_key_map);
                    keyboardInputHandler->EndTextInput();
                    currently_selected_action_for_binding = INPUT_ACTION_INVALID;
                    if (engine->gameTitle() == GameTitle::MM6) {
                        gameTimer->setPaused(false);
                        current_screen_type = SCREEN_GAME;
                    } else {
                        current_screen_type = SCREEN_MENU;
                        pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_GameMenu>();
                    }
                } else if (current_screen_type == SCREEN_MENU || engine->gameTitle() == GameTitle::MM6) { // MM6 leaves every menu screen straight to the game.
                    gameTimer->setPaused(false);
                    current_screen_type = SCREEN_GAME;
                } else if (current_screen_type == SCREEN_SAVEGAME ||
                           current_screen_type == SCREEN_LOADGAME) {
                    current_screen_type = SCREEN_MENU;
                    pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_GameMenu>();
                } else if (current_screen_type == SCREEN_OPTIONS) {
                    current_screen_type = SCREEN_MENU;
                    pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_GameMenu>();
                } else if (current_screen_type == SCREEN_VIDEO_OPTIONS) {
                    current_screen_type = SCREEN_MENU;
                    pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_GameMenu>();
                }
                continue;
            case UIMSG_QuickLoad:
                quickLoadGame();
                break;
            default:
                break;
        }
    }
}

void Menu::MenuLoop(bool beginSave) {
    gameTimer->setPaused(true);
    current_screen_type = beginSave ? SCREEN_SAVEGAME : SCREEN_MENU;

    if (beginSave)
        pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_Save>();
    else
        pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_GameMenu>();
    confirmationState = CONFIRM_NONE;

    gamma_preview_image = GraphicsImage::Create(render->MakeViewportScreenshot(155, 117));

    pParty->resetCharacterEmotions();

    while (uGameState == GAME_STATE_PLAYING &&
           (current_screen_type == SCREEN_MENU ||
            current_screen_type == SCREEN_SAVEGAME ||
            current_screen_type == SCREEN_LOADGAME ||
            current_screen_type == SCREEN_OPTIONS ||
            current_screen_type == SCREEN_VIDEO_OPTIONS ||
            current_screen_type == SCREEN_KEYBOARD_OPTIONS)) {
        MessageLoopWithWait();

        GameUI_WritePointedObjectStatusString();
        if (engine->gameTitle() == GameTitle::MM8)
            engine->_statusBar->update(); // MM8-Rel.exe runs its menus in the game loop, which expires status messages (0x462904).
        render->BeginScene2D();
        engine->DrawGUI();
        GUI_UpdateWindows();
        engine->_statusBar->draw();
        mouse->DrawCursor();
        render->Present();

        EventLoop();
    }

    pGUIWindow_CurrentMenu = nullptr;

    gamma_preview_image.reset();
}
