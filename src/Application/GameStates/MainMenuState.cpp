#include "MainMenuState.h"

#include <Media/Audio/AudioPlayer.h>
#include <Engine/Engine.h>
#include <Engine/SaveLoad.h>
#include <Engine/MM8/MM8SessionProfile.h>
#include <Engine/MM8/MM8RosterAdmission.h>
#include <Engine/Resources/EngineFileSystem.h>
#include <GUI/GUIMessageQueue.h>
#include <GUI/GUIWindow.h>
#include <GUI/UI/UIBranchlessDialogue.h>
#include <GUI/UI/MainMenuResources.h>
#include <Library/Logger/Logger.h>
#include <Engine/Graphics/Renderer/Renderer.h>

#include <memory>
#include <string>

#include "Utility/Exception.h"

namespace {
bool mm6AutosaveQuickLoadOverride = false;
}

void mm6::testing::setMainMenuAutosaveQuickLoadOverride(bool enabled) {
    mm6AutosaveQuickLoadOverride = enabled;
}

MainMenuState::MainMenuState() {
}

FsmAction MainMenuState::enter() {
    pAudioPlayer->stopSounds();
    pAudioPlayer->MusicPlayTrack(mainMenuResources(engine->gameTitle()).music, mainMenuResources(engine->gameTitle()).musicStartSeconds);

    current_screen_type = SCREEN_GAME;

    pGUIWindow_BranchlessDialogue = nullptr;

    _mainMenuUI = std::make_unique<GUIWindow_MainMenu>();

    // In the future we won't need a concept of "CurrentMenuID" if all the states are managed inside an Fsm
    SetCurrentMenuID(MENU_MAIN);

    return FsmAction::none();
}

FsmAction MainMenuState::update() {
    std::string_view transition;
    while (engine->_messageQueue->haveMessages()) {
        UIMessageType messageType;
        engine->_messageQueue->popMessage(&messageType, nullptr, nullptr);

        if (messageType == UIMSG_MainMenu_ShowPartyCreationWnd && engine->gameTitle() == GameTitle::MM8) {
            try {
                mm8::validateLiveRecruitNewGame();
            } catch (const Exception &error) {
                _mainMenuUI->showRefusal("New Game unavailable: " + std::string(error.what()) + ". Existing campaigns can still be loaded.");
                continue; // No state transition, clock/music change, overlay reset or Party mutation.
            }
        }
        _mainMenuUI->processMessage(messageType);

        switch (messageType) {
        case UIMSG_MainMenu_ShowPartyCreationWnd:
            SetCurrentMenuID(MENU_NEWGAME);
            transition = "newGame";
            break;
        case UIMSG_MainMenu_ShowLoadWindow:
            if (engine->gameTitle() == GameTitle::MM8 && !mm8::startupSessionProfile()) {
                if (const std::string refusal = mm8::startupSessionProfileRefusal(); !refusal.empty()) {
                    _mainMenuUI->showRefusal(refusal);
                } else {
                    MM_INFO("Loading is unavailable in the MM8 session preview.");
                }
                break;
            }
            SetCurrentMenuID(MENU_SAVELOAD);
            transition = "loadGame";
            break;
        case UIMSG_ShowCredits:
            SetCurrentMenuID(MENU_CREDITS);
            transition = "credits";
            break;
        case UIMSG_ExitToWindows:
            SetCurrentMenuID(MENU_EXIT_GAME);
            transition = "exitGame";
            break;
        case UIMSG_QuickLoad: {
            if (engine->gameTitle() == GameTitle::MM8 && mm8::testing::hasLoadGameOverride()) {
                engine->_pendingLoadFileName = "disposable.mm8";
                SetCurrentMenuID(MENU_LoadingProcInMainMenu);
                transition = "quickLoadGame";
                break;
            }
            if (engine->gameTitle() == GameTitle::MM8 && !mm8::startupSessionProfile()) {
                if (const std::string refusal = mm8::startupSessionProfileRefusal(); !refusal.empty()) {
                    _mainMenuUI->showRefusal(refusal);
                } else {
                    MM_INFO("Loading is unavailable in the MM8 session preview.");
                }
                break;
            }
            if (engine->gameTitle() == GameTitle::MM6) {
                if (mm6AutosaveQuickLoadOverride) {
                    engine->_pendingLoadFileName = "autosave.ec6";
                    SetCurrentMenuID(MENU_LoadingProcInMainMenu);
                    transition = "quickLoadGame";
                } else {
                    // Normal MM6 loading has no publication/rollback route.
                    // Do not probe a present .ec6 quicksave and queue it.
                    MM_DEBUG("MM6 Main Menu QuickLoad refused before EC6 admission");
                    pAudioPlayer->playUISound(SOUND_error);
                }
                break;
            }
            std::string fileName = getCurrentQuickSave();
            if (ufs->exists(fmt::format("saves/{}", fileName)) ||
                (engine->gameTitle() == GameTitle::MM8 && ufs->exists(fmt::format("saves/{}.bak", fileName)))) {
                pAudioPlayer->playUISound(SOUND_StartMainChoice02);
                engine->_pendingLoadFileName = fileName;
                SetCurrentMenuID(MENU_LoadingProcInMainMenu);
                transition = "quickLoadGame";
            } else {
                MM_DEBUG("UIMSG_QuickLoad - No quick save could be found!");
                pAudioPlayer->playUISound(SOUND_error);
            }
            break;
        }
        default:
            break;
        }
    }

    if (!transition.empty()) {
        // TODO(Gerark) Remove this GUI_UpdateWindows once we have a proper Retained Mode UI system.
        // Right now we're forced to call this to cause the proper removal of temporary "buttons"
        GUI_UpdateWindows();
        return FsmAction::transition(std::exchange(transition, ""));
    }

    return FsmAction::none();
}

void MainMenuState::exit() {
    _mainMenuUI = nullptr;
}
