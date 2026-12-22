#include "Game.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <memory>

#include "Arcomage/Arcomage.h"
#include "GUI/UI/Houses/MM6Arcomage.h"
#include "GUI/UI/Houses/MM8AdventurersInn.h"

#include "Engine/AssetsManager.h"
#include "Engine/CrashAutosave.h"
#include "Engine/Engine.h"
#include "Engine/MM8/MM8SessionRestore.h"
#include "Engine/MM8/MM8SessionPersistence.h"
#include "Engine/MM8/MM8RosterAdmission.h"
#include "Engine/MM8/MM8TravelDeparture.h"
#include "Engine/EngineCallObserver.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Interaction.h"
#include "Engine/Data/AwardEnums.h"
#include "Engine/Data/HouseEnumFunctions.h"
#include "Engine/Data/InterfaceSound.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/DecalBuilder.h"
#include "Engine/Graphics/ParticleEngine.h"
#include "Engine/Graphics/LightsStack.h"
#include "Engine/Graphics/Lighting.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Overlays.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/TurnBasedOverlay.h"
#include "Engine/Localization.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/PartyPlacement.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/MM6ItemUse.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Objects/NPC.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/ItemEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/SaveLoad.h"
#include "Engine/Random/Random.h"
#include "Engine/Spells/CastSpellInfo.h"
#include "Engine/Spells/SpellEnumFunctions.h"
#include "Engine/Timer.h"
#include "Engine/TurnEngine/TurnEngine.h"
#include "Engine/MapEnumFunctions.h"
#include "Engine/MM6/MM6FirstMapManualSave.h"
#include "Engine/MM6/MM6MapTransition.h"
#include "Engine/MM6/MM6NewGameSession.h"
#include "Engine/MM6/MM6Finale.h"
#include "Engine/MM6/MM6PartyDeath.h"
#include "Engine/MM8/MM8PartyDeath.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/MM8/MM8ServiceRules.h"
#include "Engine/MM8/MM8ServiceFeedback.h"
#include "Engine/MM6/MM6PartyRest.h"
#include "Engine/MM6/MM6RawCursorShopProcessOwner.h"
#include "Engine/MM6/MM6PostWorldAdmissionForTest.h"
#include "Engine/MM6/MM6PreEventCheckpointForTest.h"
#include "Engine/MM6/MM6V5FirstMapLoadAttempt.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/MM6HudLayout.h"
#include "GUI/UI/Books/AutonotesBook.h"
#include "GUI/UI/Books/CalendarBook.h"
#include "GUI/UI/Books/JournalBook.h"
#include "GUI/UI/Books/LloydsBook.h"
#include "GUI/UI/Books/MM6TownPortalBook.h"
#include "GUI/UI/Books/MM6LloydsBook.h"
#include "GUI/UI/Books/MapBook.h"
#include "GUI/UI/Books/QuestBook.h"
#include "GUI/UI/Books/TownPortalBook.h"
#include "GUI/UI/Houses/MM6House.h"
#include "GUI/UI/Houses/MM6Tavern.h"
#include "GUI/UI/UISpellbook.h"
#include "GUI/UI/MM6Spellbook.h"
#include "GUI/UI/MM8Spellbook.h"
#include "GUI/UI/MM6CharacterScreen.h"
#include "GUI/UI/UIBooks.h"
#include "GUI/UI/UICharacter.h"
#include "GUI/UI/MM8SkillScreen.h"
#include "GUI/UI/UIDialogue.h"
#include "GUI/UI/UIBranchlessDialogue.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UITransition.h"
#include "GUI/UI/UIMainMenu.h"
#include "GUI/UI/UIGameOver.h"
#include "GUI/UI/UIPartyCreation.h"
#include "GUI/UI/UIQuickReference.h"
#include "GUI/UI/UIRest.h"
#include "GUI/UI/UISaveLoad.h"
#include "GUI/UI/UIStatusBar.h"
#include "GUI/UI/UISpell.h"
#include "GUI/UI/UIChest.h"
#include "GUI/UI/UIMonsterLoot.h"

#include "Io/Mouse.h"
#include "Io/KeyboardInputHandler.h"

#include "Media/Audio/AudioPlayer.h"
#include "Media/MediaPlayer.h"

#include "Library/Platform/Application/PlatformApplication.h"
#include "Library/Logger/Logger.h"
#include "Library/Fsm/Fsm.h"
#include "Library/Serialization/Serialization.h"

#include "Utility/Exception.h"
#include "Utility/String/Format.h"
#include "Utility/String/Split.h"
#include "Utility/ScopeGuard.h"

#include "Application/GameStates/GameFsmBuilder.h"

#include "GameWindowHandler.h"
#include "GameMenu.h"

/**
 * Sets the minimap zoom. An outdoor zoom is also stored in the config, an indoor one lasts until the next map load.
 *
 * @param zoom                          New zoom, gets clamped to the limits of the current level type.
 */
static void setMinimapZoom(int zoom) {
    if (uCurrentlyLoadedLevelType == LEVEL_INDOOR) {
        zoom = std::clamp(zoom, 256, 4096);
    } else {
        zoom = std::clamp(zoom, 512, 2048);
        engine->config->settings.MinimapZoomOutdoor.setValue(zoom);
    }
    viewparams->uMinimapZoom = zoom;
}

Game::Game(PlatformApplication *application, std::shared_ptr<GameConfig> config) {
    _application = application;
    _config = config;
    _menu = std::make_unique<Menu>();
    _decalBuilder = EngineIocContainer::ResolveDecalBuilder();
}

Game::~Game() = default;

int Game::run() {
    window->activate();
    ::eventLoop->processMessages(eventHandler);

    std::string_view startingState = "Start";
    // Need to have this do/while external loop till we remove entirely all the states
    do {
        {
            Fsm *fsm = application->installComponent(GameFsmBuilder::buildFsm(startingState));
            MM_AT_SCOPE_EXIT(application->removeComponent<Fsm>());
            while (!fsm->hasReachedExitState()) {
                render->ClearTarget(colorTable.Black);
                render->BeginScene2D();

                fsm->update();

                // This method should be interpreted as a future RetainedUISystem::update()
                // It does update all the GUIWindow alive + it does various hacks
                GUI_UpdateWindows();
                render->flushAndScale();
                engine->drawOverlay();
                render->swapBuffers();

                MessageLoopWithWait();
            }
        }

        // Here we're still running the rest of the loops as usual.
        uGameState = GAME_STATE_PLAYING;
        if (!callWithCrashAutosave([this] { return loop(); })) {
            break;
        } else {
            startingState = "MainMenu";
        }
    } while (true);

    // Clean up primary window should be the only one left now
    assert(lWindowList.size() == 1);
    pPrimaryWindow = nullptr;

    return 0;
}

bool Game::loop() {
    while (true) {
        if (uGameState == GAME_FINISHED ||
            GetCurrentMenuID() == MENU_EXIT_GAME) {
            return false;
        } else if (GetCurrentMenuID() == MENU_LoadingProcInMainMenu) {
            uGameState = GAME_STATE_PLAYING;
            gameLoop();
            if (uGameState == GAME_STATE_NEWGAME_OUT_GAMEMENU) {
                SetCurrentMenuID(MENU_NEWGAME);
                uGameState = GAME_STATE_PLAYING;
                continue;
            }
            break;
        } else if (GetCurrentMenuID() == MENU_NEWGAME) {
            if (engine->gameTitle() == GameTitle::MM8) {
                try {
                    mm8::validateLiveRecruitNewGame();
                } catch (const Exception &error) {
                    GUIWindow_MainMenu::queueRefusal("New Game unavailable: " + std::string(error.what()) + ". Existing campaigns can still be loaded.");
                    SetCurrentMenuID(MENU_MAIN);
                    break;
                }
            }
            if (engine->gameTitle() == GameTitle::MM6)
                mm6::resetRawCursorShopProcessOwners(GameTitle::MM6);
            pActiveOverlayList->Reset();
            if (!PartyCreationUI_Loop()) {
                break;
            }

            pParty->pPickedItem.itemId = ITEM_NULL;

            if (engine->gameTitle() == GameTitle::MM6) {
                mm6::publishShopTitleState(&mm6::shopTitleState(), mm6::emptyNewGameShopTitleState(GameTitle::MM6), GameTitle::MM6);
                engine->_pendingTransition = MapDestination(pMapTable->GetMapInfo("oute3.odm"), MAP_START_POINT_PARTY);
                bFlashQuestBook = false;
            } else if (engine->gameTitle() == GameTitle::MM8) {
                engine->_pendingTransition = MapDestination(pMapTable->GetMapInfo("out01.odm"), MAP_START_POINT_PARTY);
                bFlashQuestBook = false;
            } else {
                engine->_pendingTransition = MapDestination(MAP_EMERALD_ISLAND, MAP_START_POINT_PARTY);
                bFlashQuestBook = true;
                pMediaPlayer->PlayFullscreenMovie("Intro Post");
            }
            saveNewGame();
            if (engine->gameTitle() == GameTitle::MM7 && engine->config->debug.NoMargaret.value()) {
                pParty->_questBits.set(QBIT_EMERALD_ISLAND_MARGARET_TOUR_OFF);
            }

            gameLoop();
            if (uGameState == GAME_STATE_NEWGAME_OUT_GAMEMENU) {
                SetCurrentMenuID(MENU_NEWGAME);
                uGameState = GAME_STATE_PLAYING;
                continue;
            } else if (uGameState == GAME_STATE_GAME_QUITTING_TO_MAIN_MENU) {
                break;
            }
            assert(false && "Invalid game state");
        } else if (GetCurrentMenuID() == MENU_5 || GetCurrentMenuID() == MENU_LoadingProcInMainMenu) {
            uGameState = GAME_STATE_PLAYING;
            gameLoop();
        }
        if (uGameState == GAME_STATE_LOADING_GAME) {
            SetCurrentMenuID(MENU_5);
            uGameState = GAME_STATE_PLAYING;
            continue;
        }
        if (uGameState == GAME_STATE_NEWGAME_OUT_GAMEMENU) {
            SetCurrentMenuID(MENU_NEWGAME);
            uGameState = GAME_STATE_PLAYING;
            continue;
        }
        if (uGameState == GAME_STATE_GAME_QUITTING_TO_MAIN_MENU) {  // from the loaded game
            uGameState = GAME_STATE_PLAYING;
            break;
        }
    }

    return true;
}

std::unique_ptr<GraphicsImage> gamma_preview_image;  // 506E40

void Game_StartDialogue(int actor_id) {
    if (pParty->hasActiveCharacter()) {
        engine->_messageQueue->clear();

        initializeNPCDialogue(pActors[actor_id].npcId, true, &pActors[actor_id]);
    }
}

void Game_StartHirelingDialogue(int hireling_id) {
    assert(hireling_id == 0 || hireling_id == 1);

    if (isHirelingsBlockedOnMap(engine->gameTitle(), engine->_currentLoadedMapId) || current_screen_type != SCREEN_GAME)
        return;

    engine->_messageQueue->clear();

    FlatHirelings buf;
    buf.Prepare();

    int index = hireling_id + pParty->hirelingScrollPosition;
    if (index < buf.Size()) {
        if (buf.GetSacrificeStatus(index) && buf.GetSacrificeStatus(index)->inProgress)
            return; // Hireling is being dark sacrificed.

        initializeNPCDialogue(-1 - pParty->hirelingScrollPosition - hireling_id, true);
    }
}

void Game::closeTargetedSpellWindow() {
    if (pGUIWindow_CastTargetedSpell) {
        if (current_screen_type == SCREEN_CHARACTERS) {
            mouse->SetCursorImage("MICON2");
        } else {
            CastSpellInfo *spellInfo = pGUIWindow_CastTargetedSpell->spellInfo();
            if (spellInfo->flags & ON_CAST_CastingInProgress) {
                if (spellInfo->scroll.itemId != ITEM_NULL)
                    pParty->setHoldingItem(std::exchange(spellInfo->scroll, Item()));
                if (engine->gameTitle() == GameTitle::MM7 || engine->gameTitle() == GameTitle::MM8)
                    spellInfo->uSpellID = SPELL_NONE; // Closing canceled targeting must also release its queued cast.
            }
            pGUIWindow_CastTargetedSpell = nullptr;
            mouse->SetCursorImage("MICON1");
            engine->_statusBar->clearEvent();
            IsEnchantingInProgress = false;
            back_to_game();
        }
    }
}

void Game::onEscape() {
    if (engine->gameTitle() == GameTitle::MM6)
        CastSpellInfoHelpers::cancelSpellCastInProgress();
    closeTargetedSpellWindow();

    if (!isMM6HousePresentationScreen(engine->gameTitle(), current_screen_type))
        pParty->switchToNextActiveCharacter();

    window_SpeakInHouse = nullptr;
    pGUIWindow_CurrentMenu = nullptr;

    gameTimer->setPaused(false);
    current_screen_type = SCREEN_GAME;
}

bool IsWindowSwitchable() {
    if (current_screen_type == SCREEN_NPC_DIALOGUE || current_screen_type == SCREEN_HOUSE
        || current_screen_type == SCREEN_INPUT_BLV || current_screen_type == SCREEN_CHANGE_LOCATION) {
        return false;
    }
    return true;
}

void Game::processQueuedMessages() {
    bool playButtonSoundOnEscape = true;

    if (bDialogueUI_InitializeActor_NPC_ID) {
        initializeNPCDialogue(bDialogueUI_InitializeActor_NPC_ID, false);
        bDialogueUI_InitializeActor_NPC_ID = 0;
    }

    UIMessageType uMessage = UIMSG_0;
    int uMessageParam = 0;
    int uMessageParam2 = 0;
    while (engine->_messageQueue->haveMessages()) {
        engine->_messageQueue->popMessage(&uMessage, &uMessageParam, &uMessageParam2);
        if (engine->callObserver) {
            engine->callObserver->notify(CALL_PROCESS_UIMSG, uMessage);
        }
        if (handleMM8InspectionMessage(uMessage, uMessageParam))
            continue;
        switch (uMessage) {
            case UIMSG_ChangeGameState:
                uGameState = GAME_FINISHED;
                continue;
            case UIMSG_PlayArcomage:
                BackToHouseMenu();
                pArcomageGame->_gameInProgress = true;
                ArcomageGame::PrepareArcomage();
                continue;

            case UIMSG_StartNPCDialogue:
                Game_StartDialogue(uMessageParam);
                continue;
            case UIMSG_StartHireling1Dialogue:
            case UIMSG_StartHireling2Dialogue:
                Game_StartHirelingDialogue(uMessage == UIMSG_StartHireling1Dialogue ? 0 : 1);
                continue;
            case UIMSG_HouseScreenClick:
                if (window_SpeakInHouse) {
                    window_SpeakInHouse->houseScreenClick();
                }
                continue;
            case UIMSG_SelectHouseNPCDialogueOption:
                selectHouseNPCDialogueOption((DialogueId)uMessageParam);
                continue;
            case UIMSG_SelectProprietorDialogueOption:
                if (auto *inn = dynamic_cast<GUIWindow_MM8AdventurersInn *>(window_SpeakInHouse.get());
                    engine->gameTitle() == GameTitle::MM8 && inn && GUIWindow_MM8AdventurersInn::isAction(static_cast<DialogueId>(uMessageParam))) {
                    inn->selectOption(static_cast<DialogueId>(uMessageParam), uMessageParam2 != 0);
                } else {
                    selectProprietorDialogueOption((DialogueId)uMessageParam);
                }
                continue;
            case UIMSG_SelectNPCDialogueOption:
                selectNPCDialogueOption((DialogueId)uMessageParam);
                continue;
            case UIMSG_CloseDialogueWindow:
                pDialogueWindow = nullptr;
                continue;
            case UIMSG_ClickHouseNPCPortrait:
                updateHouseNPCTopics(uMessageParam);
                continue;
                // case UIMSG_StartNewGame:
                // Game_StartNewGameWhilePlaying(uMessageParam); continue;
                // case UIMSG_Game_OpenLoadGameDialog:
                // Game_OpenLoadGameDialog(); continue; case UIMSG_Quit:
                // Game_QuitGameWhilePlaying(uMessageParam); continue;
            case UIMSG_Cancel:
                new OnCancel({350, 302}, {106, 42}, pBtnCancel);
                continue;
            case UIMSG_OpenQuestBook:
                engine->_messageQueue->clear();
                // toggle
                if (current_screen_type == SCREEN_BOOKS && pGUIWindow_CurrentMenu->eWindowType == WINDOW_QUEST_BOOK) {
                    if (engine->gameTitle() == GameTitle::MM8 && engine->config->gameplay.FixMM8BookTabs.value() &&
                        uMessageParam == MM8_BOOK_TAB_MESSAGE_PARAM)
                        continue;
                    engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
                    continue;
                }
                // cant open screen - talking or in shop or map transition
                if (!IsWindowSwitchable()) {
                    continue;
                } else {
                    // close out current window
                    back_to_game();
                    onEscape();
                    engine->_statusBar->clearAll();
                }
                // open window
                pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_QuestBook>();
                continue;
            case UIMSG_OpenAutonotes:
                engine->_messageQueue->clear();
                // toggle
                if (current_screen_type == SCREEN_BOOKS && pGUIWindow_CurrentMenu->eWindowType == WINDOW_AUTONOTES_BOOK) {
                    if (engine->gameTitle() == GameTitle::MM8 && engine->config->gameplay.FixMM8BookTabs.value() &&
                        uMessageParam == MM8_BOOK_TAB_MESSAGE_PARAM)
                        continue;
                    engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
                    continue;
                }
                // cant open screen - talking or in shop or map transition
                if (!IsWindowSwitchable()) {
                    continue;
                } else {
                    // close out current window
                    back_to_game();
                    onEscape();
                    engine->_statusBar->clearAll();
                }
                // open window
                pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_AutonotesBook>();
                continue;
            case UIMSG_OpenMapBook:
                engine->_messageQueue->clear();
                // toggle
                if (current_screen_type == SCREEN_BOOKS && pGUIWindow_CurrentMenu->eWindowType == WINDOW_MAPS_BOOK) {
                    if (engine->gameTitle() == GameTitle::MM8 && engine->config->gameplay.FixMM8BookTabs.value() &&
                        uMessageParam == MM8_BOOK_TAB_MESSAGE_PARAM)
                        continue;
                    engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
                    continue;
                }
                // cant open screen - talking or in shop or map transition
                if (!IsWindowSwitchable()) {
                    continue;
                } else {
                    // close out current window
                    back_to_game();
                    onEscape();
                    engine->_statusBar->clearAll();
                }
                // open window;
                pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_MapBook>();
                continue;
            case UIMSG_OpenCalendar:
                engine->_messageQueue->clear();
                // toggle
                if (current_screen_type == SCREEN_BOOKS && pGUIWindow_CurrentMenu->eWindowType == WINDOW_CALENDAR_BOOK) {
                    engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
                    continue;
                }
                // cant open screen - talking or in shop or map transition
                if (!IsWindowSwitchable()) {
                    continue;
                } else {
                    // close out current window
                    back_to_game();
                    onEscape();
                    engine->_statusBar->clearAll();
                }
                // open window
                pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_CalendarBook>();
                continue;
            case UIMSG_OpenHistoryBook:
                engine->_messageQueue->clear();
                // toggle
                if (current_screen_type == SCREEN_BOOKS && pGUIWindow_CurrentMenu->eWindowType == WINDOW_JOURNAL_BOOK) {
                    if (engine->gameTitle() == GameTitle::MM8 && engine->config->gameplay.FixMM8BookTabs.value() &&
                        uMessageParam == MM8_BOOK_TAB_MESSAGE_PARAM)
                        continue;
                    engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
                    continue;
                }
                // cant open screen - talking or in shop or map transition
                if (!IsWindowSwitchable()) {
                    continue;
                } else {
                    // close out current window
                    back_to_game();
                    onEscape();
                    engine->_statusBar->clearAll();
                }
                // open window
                pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_JournalBook>();
                continue;
            case UIMSG_Game_OpenSaveGameDialog:
                if (engine->gameTitle() == GameTitle::MM8 && mm8::takeRosterAdmissionCheckpointHandoff(uMessageParam)) {
                    engine->_messageQueue->clear();
                    pDialogueWindow = nullptr;
                    onEscape(); // Retire the Inn only after its selectOption callback has returned.
                    _menu->MenuLoop(true);
                }
                continue; // Canceled/stale Inn requests never open a later menu or fall through legacy routing.
            case UIMSG_Escape:
                back_to_game();
                engine->_messageQueue->clear();
                switch (current_screen_type) {
                    case SCREEN_SHOP_INVENTORY:
                    case SCREEN_NPC_DIALOGUE:
                    case SCREEN_CHEST:
                    case SCREEN_MONSTER_LOOT:
                    case SCREEN_CHEST_INVENTORY:
                    case SCREEN_CHANGE_LOCATION:
                    case SCREEN_INPUT_BLV:
                    case SCREEN_QUICK_REFERENCE:
                        if (playButtonSoundOnEscape) {
                            PlayButtonClickSound();
                            uMessageParam = 1;
                        }
                        break;
                    case SCREEN_HOUSE:
                        if (playButtonSoundOnEscape) {
                            PlayButtonClickSound();
                            uMessageParam = 1;
                            break;
                        }
                        break;
                    default:
                        break;
                }

                if (pGameOverWindow) {
                    if (pGameOverWindow->toggleAndTestFinished()) {
                        finishGameOverWindow();
                    }
                    continue;
                }

                if (current_screen_type == SCREEN_GAME) {
                    if (!pGUIWindow_CastTargetedSpell) {  // Draw Menu
                        new OnButtonClick(engine->gameTitle() == GameTitle::MM8 ? pBtn_GameSettings->rect.topLeft() : Pointi(602, 450), {0, 0}, pBtn_GameSettings, std::string(), false);

                        engine->_messageQueue->clear();
                        _menu->MenuLoop();
                    } else {
                        closeTargetedSpellWindow();
                    }
                    continue;
                } else if (current_screen_type == SCREEN_MENU) {
                    break;
                } else if (
                    current_screen_type == SCREEN_SAVEGAME ||
                    current_screen_type == SCREEN_LOADGAME) {
                    break;
                } else if (current_screen_type == SCREEN_OPTIONS) {
                    break;
                } else if (current_screen_type == SCREEN_VIDEO_OPTIONS) {
                    break;
                } else if (current_screen_type == SCREEN_KEYBOARD_OPTIONS) {
                    break;
                } else {
                    if (current_screen_type > SCREEN_67) {
                        if (current_screen_type == SCREEN_QUICK_REFERENCE) {
                            onEscape();
                            continue;
                        }
                    } else {
                        if (current_screen_type < SCREEN_64) {
                            switch (current_screen_type) {
                                case SCREEN_CASTING:
                                    if (enchantingActiveCharacter != -1) {
                                        pParty->setActiveCharacterIndex(enchantingActiveCharacter);
                                        pParty->switchToNextActiveCharacter();
                                        enchantingActiveCharacter = -1;
                                        if (pParty->bTurnBasedModeOn) {
                                            pTurnEngine->ApplyPlayerAction();
                                        }
                                        AfterEnchClickEventId = UIMSG_0;
                                        AfterEnchClickEventSecondParam = 0;
                                        AfterEnchClickEventTimeout = 0_ticks;
                                    }
                                    if (ptr_50C9A4_ItemToEnchant) {
                                        if (ptr_50C9A4_ItemToEnchant->itemId != ITEM_NULL)
                                            ptr_50C9A4_ItemToEnchant->flags &= ~ITEM_ENCHANT_ANIMATION_MASK;
                                        ItemEnchantmentTimer = 0_ticks;
                                        ptr_50C9A4_ItemToEnchant = nullptr;
                                    }
                                    onEscape();
                                    openPendingWeaponEnchantRerollPopup();
                                    continue;
                                case SCREEN_BOOKS:
                                    if (auto *map = dynamic_cast<GUIWindow_MapBook *>(pGUIWindow_CurrentMenu.get()); map && map->cancelMM8Note())
                                        continue;
                                    gameTimer->setPaused(false);
                                    onEscape();
                                    continue;
                                case SCREEN_CHEST_INVENTORY:
                                    current_screen_type = SCREEN_CHEST;
                                    continue;
                                case SCREEN_CHEST:
                                    if (mm6::closeArcomageRewardChest())
                                        continue;
                                    pGUIWindow_CurrentChest = nullptr;
                                    current_screen_type = SCREEN_GAME;
                                    gameTimer->setPaused(false);
                                    continue;
                                case SCREEN_MONSTER_LOOT:
                                    closeMonsterLootPopup();
                                    continue;
                                case SCREEN_REST:  // close rest screen
                                    if (currentRestType != REST_NONE) {
                                        Rest(remainingRestTime);
                                        for (Character &character : pParty->pCharacters) {
                                            character.conditions.reset(CONDITION_SLEEP);
                                        }
                                    }
                                    if (rest_ui_sky_frame_current) {
                                        assets->releaseImage(rest_ui_sky_frame_current);
                                        rest_ui_sky_frame_current = nullptr;
                                    }

                                    if (uCurrentlyLoadedLevelType == LEVEL_OUTDOOR) {
                                        pOutdoor->UpdateSunlightVectors();
                                        pOutdoor->UpdateFog();
                                    }
                                    remainingRestTime = Duration();
                                    currentRestType = REST_NONE;
                                    if (engine->gameTitle() == GameTitle::MM6)
                                        mm6::notePartyRested(); // Also when the screen closes without a rest.
                                    onEscape();
                                    continue;
                                case SCREEN_SHOP_INVENTORY:
                                    pGUIWindow_CurrentMenu = nullptr;
                                    current_screen_type = SCREEN_HOUSE;
                                    continue;
                                case SCREEN_HOUSE:
                                    if (isMM6HousePresentationScreen(engine->gameTitle(), current_screen_type)) {
                                        if (uGameState != GAME_STATE_CHANGE_LOCATION && mm6HouseWindow()->goBack())
                                            continue;
                                        window_SpeakInHouse->playHouseGoodbyeSpeech();
                                        pAudioPlayer->playHouseSound(SOUND_WoodDoorClosing, false);
                                        pMediaPlayer->Unload();
                                        onEscape();
                                        continue;
                                    }
                                    if (uGameState == GAME_STATE_CHANGE_LOCATION) {
                                        houseDialogueGoBackToTop();
                                    } else {
                                        if (houseDialogueGoBack())
                                            continue;
                                    }
                                    window_SpeakInHouse->playHouseGoodbyeSpeech();
                                    pAudioPlayer->playHouseSound(SOUND_WoodDoorClosing, false);
                                    pMediaPlayer->Unload();

                                    onEscape();
                                    continue;
                                case SCREEN_INPUT_BLV:  // click escape
                                    if (uCurrentHouse_Animation == 153) // TODO(Nik-RE-dev): what is this? Btw, 153 == HOUSE_EARTH_GUILD_STONE_CITY.
                                        playHouseSound(HOUSE_EARTH_GUILD_STONE_CITY, HOUSE_SOUND_MAGIC_GUILD_MEMBERS_ONLY);
                                    pMediaPlayer->Unload();
                                    if (npcIdToDismissAfterDialogue) {
                                        pParty->hirelingScrollPosition = 0;
                                        pNPCStats->pNPCData[npcIdToDismissAfterDialogue].flags &= ~NPC_HIRED;
                                        pParty->CountHirelings();
                                        npcIdToDismissAfterDialogue = 0;
                                    }
                                    DialogueEnding();
                                    current_screen_type = SCREEN_GAME;
                                    continue;
                                case SCREEN_NPC_DIALOGUE:  // click escape
                                    if (npcIdToDismissAfterDialogue) {
                                        pParty->hirelingScrollPosition = 0;
                                        pNPCStats->pNPCData[npcIdToDismissAfterDialogue].flags &= ~NPC_HIRED;
                                        pParty->CountHirelings();
                                        npcIdToDismissAfterDialogue = 0;
                                    }
                                    // goto LABEL_317;
                                    DialogueEnding();
                                    current_screen_type = SCREEN_GAME;
                                    continue;
                                case SCREEN_BRANCHLESS_NPC_DIALOG:  // click escape
                                    engine->_statusBar->clearEvent();

                                    releaseBranchlessDialogue();
                                    continue;
                                case SCREEN_CHANGE_LOCATION: // escape
                                    pParty->pos.x = std::clamp(pParty->pos.x, -maxPartyAxisDistance, maxPartyAxisDistance);
                                    pParty->pos.y = std::clamp(pParty->pos.y, -maxPartyAxisDistance, maxPartyAxisDistance);
                                    pMediaPlayer->Unload();
                                    DialogueEnding();
                                    onEscape();
                                    continue;
                                case SCREEN_VIDEO:
                                    pMediaPlayer->Unload();
                                    continue;
                                case SCREEN_CHARACTERS:
                                    CharacterUI_ReleaseButtons();
                                    (dynamic_cast<GUIWindow_CharacterRecord*>(pGUIWindow_CurrentMenu.get()))->releaseAwardsScrollBar();
                                    onEscape();
                                    continue;
                                case SCREEN_SPELL_BOOK:
                                    onEscape();
                                    continue;

                                default:
                                    assert(false);  // which GAME_MENU is this?
                                    onEscape();
                                    continue;
                            }
                            assert(false);  // which GAME_MENU is this?
                            onEscape();
                            continue;
                        }
                        assert(false);  // which GAME_MENU is this?
                        CharacterUI_ReleaseButtons();
                        //ReleaseAwardsScrollBar();
                    }
                    // assert(false);  // which GAME_MENU is this? debug / fallback
                    onEscape();
                    continue;
                }
                continue;

            case UIMSG_ScrollNPCPanel:  // Right and Left button for NPCPanel
                if (uMessageParam) {
                    new OnButtonClick(engine->gameTitle() == GameTitle::MM6 ? mm6HudNpcRightArrowPosition :
                                      Pointi(626, 179 + 2 * (pParty->alignment == PartyAlignment::PartyAlignment_Evil)), {0, 0}, pBtn_NPCRight);
                    int maxScrollPosition = (!pParty->pHirelings[0].name.empty()) +
                                            (!pParty->pHirelings[1].name.empty()) +
                                            (uint8_t)pParty->cNonHireFollowers - 2;
                    if (pParty->hirelingScrollPosition < maxScrollPosition) {
                        ++pParty->hirelingScrollPosition;
                    }
                } else {
                    new OnButtonClick(engine->gameTitle() == GameTitle::MM6 ? mm6HudNpcLeftArrowPosition : Pointi(469, 179), {0, 0}, pBtn_NPCLeft);
                    if (pParty->hirelingScrollPosition > 0) {
                        --pParty->hirelingScrollPosition;
                    }
                }
                GameUI_DrawHiredNPCs();
                continue;

            case UIMSG_OnIndoorEntryExit: {
                assert(pDialogueWindow && pDialogueWindow->eWindowType == WINDOW_INDOOR_ENTRY_EXIT);
                GUIWindow_IndoorEntryExit *window = static_cast<GUIWindow_IndoorEntryExit *>(pDialogueWindow.get());
                EvtContinuation continuation = window->continuation();
                const bool npcContinuation = continuation.context.mm8NpcTopic.has_value();
                if (!npcContinuation && !isMM8ClassEventAdmitted(continuation.context)) {
                    engine->_statusBar->setEvent("This event is unavailable for the current party.");
                    continue;
                }
                auto npcOwner = window->takeNpcContinuationOwner();
                if (npcContinuation && (!npcOwner || !npcOwner->consume(continuation))) {
                    engine->_statusBar->setEvent("This conversation is no longer available.");
                    continue;
                }
                MapDestination destination = window->destination();

                engine->_messageQueue->clear();
                playButtonSoundOnEscape = false;
                // PID_INVALID was used (exclusive sound)
                pAudioPlayer->playUISound(SOUND_StartMainChoice02);

                // PlayHouseSound(  // this is wrong - what is it meant to do??
                //    uCurrentHouse_Animation,
                //    HouseSound_NotEnoughMoney);

                if (pMovie_Track)
                    pMediaPlayer->Unload();
                DialogueEnding();

                bool stayingPut = false;
                if (destination.map() != MAP_INVALID) {
                    //pGameLoadingUI_ProgressBar->Initialize(GUIProgressBar::TYPE_Box);
                    bool leavingArena = engine->gameTitle() != GameTitle::MM8 && isCurrentMapArena();
                    onMapLeave();
                    startMapTransition(destination);
                    if (leavingArena)
                        pParty->GetPlayingTime() += Duration::fromDays(4);
                } else if (std::optional<PartyPlacement> placement = destination.resolvePlacement()) {
                    placeParty(*placement);
                } else {
                    stayingPut = true;
                }

                PlayButtonClickSound();
                DialogueEnding();
                back_to_game();
                onEscape();
                if (stayingPut) {
                    if (npcContinuation) {
                        npcOwner->resume();
                    } else {
                        runEvent(continuation.context, continuation.step);
                    }
                } // Either path can open another dialogue, so nothing may run after it.
                continue;
            }
            case UIMSG_CancelIndoorEntryExit:
                PlayButtonClickSound();
                pMediaPlayer->Unload();
                DialogueEnding();
                back_to_game();
                onEscape();
                continue;
            case UIMSG_CycleCharacters:
                if (pParty->hasActiveCharacter()) {
                    const bool backwards = keyboardInputHandler->IsAdventurerBackcycleToggled();
                    if (auto target = mm6InventoryCycleTarget(backwards)) {
                        pParty->setActiveCharacterIndex(*target);
                    } else {
                        pParty->setActiveCharacterIndex(cycleCharacter(backwards));
                    }
                }
                continue;
            case UIMSG_OnTravelByFoot: {
                engine->_messageQueue->clear();
                playButtonSoundOnEscape = false;

                pAudioPlayer->playUISound(SOUND_StartMainChoice02);
                // encounter_index = (NPCData *)getTravelTime();
                MapDestination travelDestination = pOutdoor->getTravelDestination(pParty->pos.x, pParty->pos.y);
                if (engine->gameTitle() == GameTitle::MM6 && travelDestination.map() != MAP_INVALID &&
                    mm6::confirmBorderTravel(travelDestination)) {
                    DialogueEnding();
                } else if (engine->gameTitle() == GameTitle::MM6 || !engine->IsUnderwater() && pParty->bFlying ||
                           travelDestination.map() == MAP_INVALID) {
                    PlayButtonClickSound();
                    pParty->pos.x = std::clamp(pParty->pos.x, -maxPartyAxisDistance, maxPartyAxisDistance);
                    pParty->pos.y = std::clamp(pParty->pos.y, -maxPartyAxisDistance, maxPartyAxisDistance);;
                    DialogueEnding();
                    current_screen_type = SCREEN_GAME;
                } else {
                    if (engine->gameTitle() == GameTitle::MM8) {
                        // Native 0x43108F..0x431095 stops horizontal motion before the departure autosave.
                        pParty->velocity.x = 0;
                        pParty->velocity.y = 0;
                    }
                    DialogueEnding();
                    pAudioPlayer->stopSounds();
                    gameTimer->setPaused(true);
                    autoSave();
                    uGameState = GAME_STATE_CHANGE_LOCATION;
                    engine->_pendingTransition = travelDestination;
                    travelOnFoot(getTravelTime());
                }
                continue;
            }
            case UIMSG_CancelTravelByFoot:
                PlayButtonClickSound();
                pParty->pos.x = std::clamp(pParty->pos.x, -maxPartyAxisDistance, maxPartyAxisDistance);
                pParty->pos.y = std::clamp(pParty->pos.y, -maxPartyAxisDistance, maxPartyAxisDistance);
                DialogueEnding();
                current_screen_type = SCREEN_GAME;
                continue;
            case UIMSG_CastSpell_Telekinesis: {
                engine->_messageQueue->clear();
                Pid pid = engine->PickMouseForTargeting().pid;
                ObjectType type = pid.type();
                int id = pid.id();
                bool interactionPossible = false;
                if (type == OBJECT_Actor) {
                    interactionPossible = pActors[id].aiState == Dead;
                }
                if (type == OBJECT_Sprite) {
                    interactionPossible = !(pObjectTable->pObjects[pSpriteObjects[id].uObjectDescID].uFlags & OBJECT_DESC_UNPICKABLE);
                }
                if (type == OBJECT_Decoration) {
                    interactionPossible = pLevelDecorations[id].uEventID != 0 || pLevelDecorations[id].IsInteractive();
                }
                if (type == OBJECT_Face) {
                    if (uCurrentlyLoadedLevelType == LEVEL_OUTDOOR) {
                        BLVFace *pBLVFace = &pOutdoor->faces[id];
                        interactionPossible = (pBLVFace->Clickable() && pBLVFace->eventId);
                    } else { // Indoor
                        BLVFace *pBLVFace = &pIndoor->faces[id];
                        interactionPossible = pBLVFace->Clickable() && pBLVFace->eventId;
                    }
                }
                if (interactionPossible) {
                    spellTargetPicked(pid, -1);
                    closeTargetedSpellWindow();
                }
                continue;
            }
            case UIMSG_CastSpell_Hireling: {
                FlatHirelings buf;
                buf.Prepare();
                int flatHirelingId = pParty->hirelingScrollPosition + uMessageParam;
                if (flatHirelingId >= buf.Size())
                    continue; // Can't cast sacrifice on an empty slot.

                engine->_messageQueue->clear();
                spellTargetPicked(Pid(), uMessageParam);
                closeTargetedSpellWindow();
                continue;
            }
            case UIMSG_CastSpell_TargetCharacter:
                engine->_messageQueue->clear();
                if (engine->gameTitle() == GameTitle::MM8 &&
                    (!pGUIWindow_CastTargetedSpell || uMessageParam >= pParty->pCharacters.size()))
                    continue; // Closing targeting or removing a slot invalidates a delayed target message.
                if (IsEnchantingInProgress) {
                    // Change character while enchanting is active
                    // TODO(Nik-RE-dev): need separate message type
                    pParty->setActiveCharacterIndex(uMessageParam);
                } else {
                    spellTargetPicked(Pid(), uMessageParam);
                    closeTargetedSpellWindow();
                }
                continue;

            case UIMSG_HouseTransitionConfirmation: {
                if (engine->gameTitle() == GameTitle::MM6) {
                    if (GUIWindow_MM6House *house = mm6HouseWindow())
                        house->confirmExit();
                    continue;
                }
                assert(false);
                playButtonSoundOnEscape = false;
                pAudioPlayer->playUISound(SOUND_StartMainChoice02);
                autoSave();
                MapDestination destination(houseNpcs[currentHouseNpc].targetMapID, MAP_START_POINT_PARTY);
                engineFlags |= ENGINE_SKIP_NEXT_WORLD_UPDATE;
                uGameState = GAME_STATE_CHANGE_LOCATION;
                // v53 = buildingTable_minus1_::30[26 * (unsigned
                // int)ptr_507BC0->ptr_1C];
                uint16_t v53 = std::to_underlying(houseTable[window_SpeakInHouse->houseId()]._quest_bit); // TODO(captainurist): what's going on here?
                if (v53 < 0) {
                    int v54 = std::abs(v53) - 1;
                    destination = MapDestination(houseNpcs[currentHouseNpc].targetMapID,
                                                 PartyPlacement(Vec3f(teleportX[v54], teleportY[v54], teleportZ[v54]), teleportYaw[v54], 0, 0));
                }
                engine->_pendingTransition = destination;
                houseDialogueGoBack();
                engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 1, 0);
                continue;
            }
            case UIMSG_OnCastTownPortal:
                if (engine->gameTitle() == GameTitle::MM6) {
                    pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_MM6TownPortalBook>(Pid::fromPacked(uMessageParam));
                    continue;
                }
                pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_TownPortalBook>(Pid::fromPacked(uMessageParam), static_cast<SpellCastFlags>(uMessageParam2));
                continue;

            case UIMSG_OnCastLloydsBeacon:
                if (engine->gameTitle() == GameTitle::MM6) {
                    pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_MM6LloydsBook>(Pid::fromPacked(uMessageParam));
                    continue;
                }
                pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_LloydsBook>(Pid::fromPacked(uMessageParam), static_cast<SpellCastFlags>(uMessageParam2));
                continue;

            case UIMSG_LloydBookFlipButton:
                if (auto *book = dynamic_cast<GUIWindow_MM6LloydsBook *>(pGUIWindow_CurrentMenu.get())) {
                    book->flipButtonClicked(uMessageParam != 0);
                } else if (pGUIWindow_CurrentMenu) {
                    (dynamic_cast<GUIWindow_LloydsBook*>(pGUIWindow_CurrentMenu.get()))->flipButtonClicked(uMessageParam != 0);
                }
                continue;

            case UIMSG_CloseAfterInstallBeacon:
                playButtonSoundOnEscape = false;
                engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
                continue;

            case UIMSG_InstallOrRecallBeacon:
                if (auto *book = dynamic_cast<GUIWindow_MM6LloydsBook *>(pGUIWindow_CurrentMenu.get())) {
                    book->installOrRecallBeacon(uMessageParam);
                } else if (pGUIWindow_CurrentMenu) {
                    (dynamic_cast<GUIWindow_LloydsBook*>(pGUIWindow_CurrentMenu.get()))->installOrRecallBeacon(uMessageParam);
                }
                continue;

            case UIMSG_ClickTownInTP:
                if (auto *mm6Book = dynamic_cast<GUIWindow_MM6TownPortalBook *>(pGUIWindow_CurrentMenu.get())) {
                    mm6Book->clickTown(uMessageParam);
                } else if (pGUIWindow_CurrentMenu) {
                    (dynamic_cast<GUIWindow_TownPortalBook*>(pGUIWindow_CurrentMenu.get()))->clickTown(uMessageParam);
                }
                continue;

            case UIMSG_ShowGameOverWindow: {
                if (engine->gameTitle() == GameTitle::MM8) {
                    if (uMessageParam == 1) {
                        pGameOverWindow = std::make_unique<GUIWindow_MM8GameOver>();
                        uGameState = GAME_STATE_FINAL_WINDOW;
                    }
                    continue;
                }
                if (engine->gameTitle() == GameTitle::MM6) {
                    mm6::playFinaleEnding(static_cast<mm6::FinaleEnding>(uMessageParam));
                    continue;
                }
                pGameOverWindow = std::make_unique<GUIWindow_GameOver>();
                uGameState = GAME_STATE_FINAL_WINDOW;
                continue;
            }
            case UIMSG_OnGameOverWindowClose:
                if (engine->gameTitle() == GameTitle::MM8) {
                    const MapId ravenshore = pMapTable->GetMapInfo("out02.odm");
                    onMapLeave();
                    engine->_pendingTransition = MapDestination(ravenshore, MAP_START_POINT_PARTY);
                    uGameState = GAME_STATE_CHANGE_LOCATION;
                    continue;
                }
                if (engine->gameTitle() == GameTitle::MM6) {
                    mm6::closeFinaleEnding();
                    continue;
                }
                pAudioPlayer->stopSounds();
                autoSave();

                pParty->pos = Vec3f(-17331, 12547, 465); // respawn point in Harmondale
                pParty->velocity = Vec3f();
                pParty->_viewYaw = 0;
                pParty->uFallStartZ = pParty->pos.z;
                pParty->_viewPitch = 0;

                // change map to Harmondale
                engine->_pendingTransition = MapDestination(MAP_HARMONDALE, PartyPlacement(pParty->pos, pParty->_viewYaw, pParty->_viewPitch, 0));
                PrepareWorld(1);
                Actor::InitializeActors();

                uGameState = GAME_STATE_PLAYING;

                for (Character &character : pParty->pCharacters) {
                    character.playEmotion(PORTRAIT_WIDE_SMILE, 0_ticks);
                }

                // strcpy((char *)userInputHandler->pPressedKeysBuffer, "2");
                // assert(false);  // missed break/continue?
                continue;

            case UIMSG_DD: {
                assert(false);
                std::array<std::string_view, 3> tokens = split(keyboardInputHandler->GetTextInput()).by(' ').skip("");
                std::string status_string;
                if (tokens[1].empty()) {
                    // 1-token form: map index.
                    if (tokens[0].empty()) continue;
                    MapId map_index = static_cast<MapId>(fromString<int>(tokens[0]));
                    if (!allMaps().contains(map_index))
                        continue;
                    engine->_pendingTransition = MapDestination(map_index, MAP_START_POINT_PARTY);
                    engineFlags |= ENGINE_SKIP_NEXT_WORLD_UPDATE;
                    uGameState = GAME_STATE_CHANGE_LOCATION;
                    onMapLeave();
                    continue;
                } else {
                    // 3-token form: x y z. 2-token input is malformed.
                    if (tokens[2].empty()) continue;
                    int x = fromString<int>(tokens[0]);
                    int y = fromString<int>(tokens[1]);
                    int z = fromString<int>(tokens[2]);
                    if (uCurrentlyLoadedLevelType == LEVEL_INDOOR) {
                        if (pIndoor->GetSector(x, y, z)) {
                            pParty->pos = Vec3f(x, y, z);
                            pParty->uFallStartZ = z;
                            continue;
                        }
                    } else {
                        if ((x > -32768) && (x < 32768) && (y > -32768) && (y < 32768) && (z >= 0) && (z < 10000)) {
                            pParty->pos = Vec3f(x, y, z);
                            pParty->uFallStartZ = z;
                            continue;
                        }
                    }
                    pAudioPlayer->playUISound(SOUND_error);
                    status_string = "Can't jump to that location!";
                }
                engine->_statusBar->setEvent(status_string);
                continue;
            }
            case UIMSG_CastQuickSpell:
            case UIMSG_CastQuickSpellAtActor: {
                if (engine->underwaterBlocksCasting()) {
                    engine->_statusBar->setEvent(LSTR_YOU_CAN_NOT_DO_THAT_WHILE_YOU_ARE);
                    pAudioPlayer->playUISound(SOUND_error);
                    continue;
                }
                if (!pParty->hasActiveCharacter() || pParty->activeCharacter().timeToRecovery) {
                    continue;
                }
                Pid target = uMessage == UIMSG_CastQuickSpellAtActor ? Pid(OBJECT_Actor, uMessageParam) : Pid();
                pushSpellOrRangedAttack(pParty->activeCharacter().uQuickSpell, pParty->activeCharacterIndex(),
                                        CombinedSkillValue::none(), ON_CAST_CastViaQuickSpell, target);
                continue;
            }

            case UIMSG_CastSpell_TargetActorBuff:
            case UIMSG_CastSpell_TargetActor: {
                Pid pid = engine->PickMouseForTargeting().pid;
                if (pid.type() == OBJECT_Actor) {
                    spellTargetPicked(pid, -1);
                    closeTargetedSpellWindow();
                }
                continue;
            }
            case UIMSG_1C:
                assert(false);
                if (!pParty->hasActiveCharacter() || current_screen_type != SCREEN_GAME)
                    continue;
                assert(false);  // ptr_507BC8 = GUIWindow::Create(0, 0,
                                // window->GetWidth(), window->GetHeight(),
                                // WINDOW_68, uMessageParam, 0);
                current_screen_type = SCREEN_19;
                gameTimer->setPaused(true);
                continue;
            case UIMSG_STEALFROMACTOR:
                if (!pParty->hasActiveCharacter()) continue;
                if (!pParty->bTurnBasedModeOn) {
                    if (pActors[uMessageParam].aiState == AIState::Dead) {
                        pActors[uMessageParam].LootActor();
                    } else {
                        Actor::StealFrom(uMessageParam);
                    }
                    continue;
                }
                if (pTurnEngine->turn_stage == TE_WAIT ||
                    pTurnEngine->turn_stage == TE_MOVEMENT)
                    continue;
                if (!(pTurnEngine->flags & TE_HAVE_PENDING_ACTIONS)) {
                    if (pActors[uMessageParam].aiState == AIState::Dead) {
                        pActors[uMessageParam].LootActor();
                    } else {
                        Actor::StealFrom(uMessageParam);
                    }
                }
                continue;

            case UIMSG_Attack:
                if (engine->gameTitle() == GameTitle::MM8 && engine->config->gameplay.FixMM8InactivePlayersActing.value() &&
                    (!pParty->hasActiveCharacter() || pParty->activeCharacter().timeToRecovery > 0_ticks))
                    pParty->switchToNextActiveCharacter(); // GrayFace's action boundary chooses a ready member, not the inspected recovering one.
                if (!pParty->hasActiveCharacter()) continue;
                if (!pParty->bTurnBasedModeOn) {
                    Character::_42ECB5_CharacterAttacksActor();
                    continue;
                }
                if (pTurnEngine->turn_stage == TE_WAIT ||
                    pTurnEngine->turn_stage == TE_MOVEMENT)
                    continue;
                if (!(pTurnEngine->flags & TE_HAVE_PENDING_ACTIONS))
                    Character::_42ECB5_CharacterAttacksActor();
                continue;
            case UIMSG_ExitRest:
                new OnCancel(pButton_RestUI_Exit->rect.topLeft(), {0, 0}, pButton_RestUI_Exit, localization->str(LSTR_EXIT_REST));
                continue;
            case UIMSG_Wait5Minutes:
                if (currentRestType == REST_HEAL) {
                    engine->_statusBar->setEvent(LSTR_YOU_ARE_ALREADY_RESTING);
                    pAudioPlayer->playUISound(SOUND_error);
                    continue;
                }
                new OnButtonClick(pButton_RestUI_Wait5Minutes->rect.topLeft(), {0, 0}, pButton_RestUI_Wait5Minutes,
                    localization->str(LSTR_WAIT_5_MINUTES));
                currentRestType = REST_WAIT;
                remainingRestTime = Duration::fromMinutes(5);
                continue;
            case UIMSG_Wait1Hour:
                if (currentRestType == REST_HEAL) {
                    engine->_statusBar->setEvent(LSTR_YOU_ARE_ALREADY_RESTING);
                    pAudioPlayer->playUISound(SOUND_error);
                    continue;
                }
                new OnButtonClick(pButton_RestUI_Wait1Hour->rect.topLeft(), {0, 0}, pButton_RestUI_Wait1Hour,
                    localization->str(LSTR_WAIT_1_HOUR));
                currentRestType = REST_WAIT;
                remainingRestTime = Duration::fromHours(1);
                continue;
            case UIMSG_RentRoom: {
                HouseId tavern = static_cast<HouseId>(uMessageParam);
                pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_Rest>();

                if (engine->gameTitle() == GameTitle::MM6) {
                    const CivilTime time = pParty->GetPlayingTime().toCivilTime();
                    remainingRestTime = Duration::fromMinutes(mm6::tavernRoomRestMinutes(time.hour, time.minute));
                } else if (engine->gameTitle() == GameTitle::MM8) {
                    foodRequiredToRest = 0; // The native paid-room window supplies the meal, including its display.
                    const CivilTime time = pParty->GetPlayingTime().toCivilTime();
                    remainingRestTime = Duration::fromMinutes(mm8::tavernRoomRestMinutes(time.hour, time.minute));
                } else {
                    assert(isTavern(tavern));
                    remainingRestTime = timeUntilDawn() + Duration::fromHours(1);
                    if (tavern == HOUSE_TAVERN_DEYJA || tavern == HOUSE_TAVERN_PIT || tavern == HOUSE_TAVERN_MOUNT_NIGHON) {
                        remainingRestTime = remainingRestTime + Duration::fromHours(12);
                    }
                }
                currentRestType = REST_HEAL;
                pParty->restAndHeal();
                pParty->days_played_without_rest = 0;
                for (Character &character : pParty->pCharacters) {
                    character.conditions.set(CONDITION_SLEEP, Time::fromTicks(1));
                }
                continue;
            }
            case UIMSG_RestWindow:
                engine->_messageQueue->clear();
                // toggle
                //if (current_screen_type == SCREEN_REST) {
                //    engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
                //    continue;
                //}
                if (current_screen_type != SCREEN_GAME) continue;
                closeTargetedSpellWindow();

                if (engine->gameTitle() == GameTitle::MM6 ? mm6::hostileMonstersNearParty() : CheckActors_proximity()) {
                    if (pParty->bTurnBasedModeOn) {
                        engine->_statusBar->setEvent(LSTR_YOU_CANT_REST_IN_TURN_BASED_MODE);
                        continue;
                    }

                    if (pParty->uFlags & (PARTY_FLAG_AIRBORNE | PARTY_FLAG_STANDING_ON_WATER)) { // airbourne or on water
                        engine->_statusBar->setEvent(LSTR_YOU_CANT_REST_HERE);
                    } else {
                        engine->_statusBar->setEvent(LSTR_THERE_ARE_HOSTILE_ENEMIES_NEAR);
                    }

                    if (!pParty->hasActiveCharacter()) continue;
                    pParty->activeCharacter().playReaction(SPEECH_CANT_REST_HERE);
                    continue;
                }
                if (pParty->bTurnBasedModeOn) {
                    engine->_statusBar->setEvent(LSTR_YOU_CANT_REST_IN_TURN_BASED_MODE);
                    continue;
                }

                if (!(pParty->uFlags & (PARTY_FLAG_AIRBORNE | PARTY_FLAG_STANDING_ON_WATER))) {
                    pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_Rest>();
                    continue;
                } else {
                    if (pParty->uFlags & PARTY_FLAG_AIRBORNE)
                        MM_TRACE("Party is airborne");
                    if (pParty->uFlags & PARTY_FLAG_STANDING_ON_WATER)
                        MM_TRACE("Party on water");
                }

                if (pParty->bTurnBasedModeOn) {
                    engine->_statusBar->setEvent(LSTR_YOU_CANT_REST_IN_TURN_BASED_MODE);
                    continue;
                }

                if (pParty->uFlags & (PARTY_FLAG_AIRBORNE | PARTY_FLAG_STANDING_ON_WATER)) {
                    engine->_statusBar->setEvent(LSTR_YOU_CANT_REST_HERE);
                } else {
                    engine->_statusBar->setEvent(LSTR_THERE_ARE_HOSTILE_ENEMIES_NEAR);
                }

                if (!pParty->hasActiveCharacter()) continue;
                pParty->activeCharacter().playReaction(SPEECH_CANT_REST_HERE);
                continue;
            case UIMSG_Rest8Hour:
                if (currentRestType != REST_NONE) {
                    engine->_statusBar->setEvent(LSTR_YOU_ARE_ALREADY_RESTING);
                    pAudioPlayer->playUISound(SOUND_error);
                    continue;
                }
                if (pParty->GetFood() < foodRequiredToRest) {
                    engine->_statusBar->setEvent(LSTR_YOU_DONT_HAVE_ENOUGH_FOOD_TO_REST);
                    if (engine->gameTitle() == GameTitle::MM6) {
                        pAudioPlayer->playUISound(SOUND_error);
                    } else if (pParty->hasActiveCharacter() && pParty->activeCharacter().CanAct()) {
                        pParty->activeCharacter().playReaction(SPEECH_NOT_ENOUGH_FOOD);
                    }
                } else {
                    for (Character &character : pParty->pCharacters) {
                        character.conditions.set(CONDITION_SLEEP, pParty->GetPlayingTime());
                    }
                    MapId mapIdx = engine->_currentLoadedMapId;
                    assert(mapIdx != MAP_INVALID);
                    // Was this, which made exactly zero sense:
                    // if (mapIdx == MAP_INVALID)
                    //    mapIdx = static_cast<MAP_TYPE>(grng->random(pMapStats->uNumMaps + 1));
                    MapData *mapData = &pMapTable->pInfos[mapIdx];

                    // Encounters when resting
                    if ((grng->random(100) + 1) <= mapData->encounterChance && !engine->config->debug.NoActors.value()) {
                        int encRand = grng->random(100) + 1;
                        int encIndex = 0; // 1-3 index for which monster to spawn

                        if (encRand <= mapData->encounter1Chance) {
                            encIndex = 1;
                        } else if (encRand <= (mapData->encounter1Chance + mapData->encounter2Chance)) {
                            encIndex = 2;
                        } else {
                            encIndex = 3;
                        }

                        if (!SpawnEncounterMonsters(mapData, encIndex))
                            encIndex = 0;

                        if (encIndex) {
                            pParty->pCharacters[grng->random(pParty->pCharacters.size())].conditions.reset(CONDITION_SLEEP);
                            Rest(Duration::fromHours(1) + Duration::fromMinutes(grng->random(6)));
                            remainingRestTime = Duration();
                            currentRestType = REST_NONE;

                            if (engine->gameTitle() == GameTitle::MM8 && engine->config->gameplay.FixMM8RestEncounterInput.value())
                                engine->_messageQueue->clear(); // GF4324D9: accepted encounter, current native input queue only.
                            engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
                            engine->_statusBar->setEvent(LSTR_ENCOUNTER);
                            pAudioPlayer->playUISound(engine->gameTitle() == GameTitle::MM8 ? mm8::kRestEncounterSound : SOUND_encounter);
                            continue;
                        }
                    }

                    pParty->TakeFood(foodRequiredToRest);
                    remainingRestTime = Duration::fromHours(8);
                    currentRestType = REST_HEAL;
                    pParty->restAndHeal();
                    pParty->days_played_without_rest = 0;
                    for (Character &character : pParty->pCharacters) {
                        character.conditions.set(CONDITION_SLEEP, Time::fromTicks(1));
                    }
                }
                continue;
            case UIMSG_WaitTillDawn:
                if (currentRestType == REST_HEAL) {
                    engine->_statusBar->setEvent(LSTR_YOU_ARE_ALREADY_RESTING);
                    pAudioPlayer->playUISound(SOUND_error);
                    continue;
                }
                new OnButtonClick(pButton_RestUI_WaitUntilDawn->rect.topLeft(), {0, 0}, pButton_RestUI_WaitUntilDawn,
                                   localization->str(LSTR_WAIT_UNTIL_DAWN));
                currentRestType = REST_WAIT;
                if (engine->gameTitle() == GameTitle::MM8) {
                    const CivilTime time = pParty->GetPlayingTime().toCivilTime();
                    remainingRestTime = Duration::fromMinutes(mm8::restMinutesUntilDawn(time.hour, time.minute));
                } else {
                    remainingRestTime = timeUntilDawn();
                }
                continue;

            case UIMSG_ClickInstallRemoveQuickSpellBtn: {
                if (engine->gameTitle() == GameTitle::MM6) {
                    clickMM6QuickSpellButton(static_cast<MM6QuickSpellAction>(uMessageParam));
                    continue;
                }
                new OnButtonClick(pBtn_InstallRemoveSpell->rect.topLeft(), {0, 0}, pBtn_InstallRemoveSpell);
                if (!pParty->hasActiveCharacter())
                    continue;
                Character *character = &pParty->activeCharacter();
                if (spellbookSelectedSpell == SPELL_NONE || spellbookSelectedSpell == character->uQuickSpell) {
                    character->uQuickSpell = SPELL_NONE;
                    spellbookSelectedSpell = SPELL_NONE;
                    pAudioPlayer->playUISound(INTERFACE_SOUND_FIZZLE);
                    continue;
                }
                pParty->activeCharacter().uQuickSpell = spellbookSelectedSpell;
                if (pParty->hasActiveCharacter()) {
                    character->playReaction(SPEECH_SET_QUICK_SPELL);
                }
                continue;
            }

            case UIMSG_SpellBook_PressTab: {
                if (!pParty->hasActiveCharacter()) continue;
                if (engine->gameTitle() == GameTitle::MM8) {
                    if (current_screen_type != SCREEN_SPELL_BOOK || !dynamic_cast<GUIWindow_Spellbook *>(pGUIWindow_CurrentMenu.get()))
                        continue;
                    pressMM8SpellbookTab();
                    continue;
                }
                std::array<MagicSchool, 9> spellbookPages = {};
                int skill_count = 0;
                int uAction = 0;
                for (MagicSchool page : allMagicSchools()) {
                    Skill skill = skillForMagicSchool(page);
                    if (pParty->activeCharacter().pActiveSkills[skill] || engine->config->debug.AllMagic.value()) {
                        if (pParty->activeCharacter().lastOpenedSpellbookPage == page)
                            uAction = skill_count;
                        spellbookPages[skill_count++] = page;
                    }
                }
                if (!skill_count) {
                    pAudioPlayer->playUISound(vrng->randomBool() ? INTERFACE_SOUND_TURN_PAGE_DOWN : INTERFACE_SOUND_TURN_PAGE_UP);
                } else {
                    if (keyboardInputHandler->IsSpellBackcycleToggled()) {
                        --uAction;
                        if (uAction < 0)
                            uAction = skill_count - 1;
                    } else {
                        ++uAction;
                        if (uAction >= skill_count)
                            uAction = 0;
                    }
                    (dynamic_cast<GUIWindow_Spellbook*>(pGUIWindow_CurrentMenu.get()))->openSpellbookPage(spellbookPages[uAction]);
                }
                continue;
            }
            case UIMSG_OpenSpellbookPage:
                if (pTurnEngine->turn_stage == TE_MOVEMENT || !pParty->hasActiveCharacter())
                    continue;
                if (engine->gameTitle() == GameTitle::MM8) {
                    auto *book = dynamic_cast<GUIWindow_Spellbook *>(pGUIWindow_CurrentMenu.get());
                    if (current_screen_type != SCREEN_SPELL_BOOK || !book)
                        continue;
                    if (uMessageParam != pParty->activeCharacter().mm8SpellbookPage)
                        book->openMM8SpellbookPage(uMessageParam);
                    continue;
                }
                if (static_cast<MagicSchool>(uMessageParam) == pParty->activeCharacter().lastOpenedSpellbookPage)
                    continue;
                (dynamic_cast<GUIWindow_Spellbook*>(pGUIWindow_CurrentMenu.get()))->openSpellbookPage(static_cast<MagicSchool>(uMessageParam));
                continue;
            case UIMSG_SelectSpell: {
                if (pTurnEngine->turn_stage == TE_MOVEMENT) {
                    continue;
                }
                if (!pParty->hasActiveCharacter()) {
                    continue;
                }

                Character *character = &pParty->activeCharacter();
                SpellId selectedSpell = static_cast<SpellId>(uMessageParam);
                if (character->knowsSpell(selectedSpell) || engine->config->debug.AllMagic.value()) {
                    if (spellbookSelectedSpell == selectedSpell) {
                        pGUIWindow_CurrentMenu = nullptr;  // spellbook close
                        gameTimer->setPaused(false);
                        current_screen_type = SCREEN_GAME;
                        // Processing must happen on next frame because need to close spell book and update
                        // drawing object list which is used to count actors for some spells
                        engine->_messageQueue->addMessageNextFrame(UIMSG_CastSpellFromBook, std::to_underlying(selectedSpell), pParty->activeCharacterIndex());
                    } else {
                        spellbookSelectedSpell = selectedSpell;
                    }
                }
                continue;
            }

            case UIMSG_CastSpellFromBook:
                if (pTurnEngine->turn_stage != TE_MOVEMENT) {
                    pushSpellOrRangedAttack(static_cast<SpellId>(uMessageParam), uMessageParam2, CombinedSkillValue::none(), 0);
                }
                continue;

            case UIMSG_SpellScrollUse: {
                ItemId scrollId = static_cast<ItemId>(uMessageParam);
                if (pTurnEngine->turn_stage != TE_MOVEMENT && pParty->pPickedItem.itemId == scrollId) { // The scroll stays on the cursor until here.
                    if (engine->gameTitle() == GameTitle::MM6) {
                        mm6::castHeldScroll(scrollId, uMessageParam2);
                    } else if (engine->gameTitle() == GameTitle::MM8) {
                        pushScrollSpell(mm8::spellForScroll(scrollId), uMessageParam2, pParty->takeHoldingItem());
                    } else {
                        pushScrollSpell(spellForScroll(scrollId), uMessageParam2, pParty->takeHoldingItem());
                    }
                }
                continue;
            }

            case UIMSG_SpellBookWindow:
                if (pTurnEngine->turn_stage == TE_MOVEMENT) {
                    continue;
                }
                if (engine->underwaterBlocksCasting()) {
                    engine->_statusBar->setEvent(LSTR_YOU_CAN_NOT_DO_THAT_WHILE_YOU_ARE);
                    pAudioPlayer->playUISound(SOUND_error);
                } else {
                    engine->_messageQueue->clear();
                    if (pParty->hasActiveCharacter()) {
                        if (!pParty->activeCharacter().timeToRecovery) {
                            // toggle
                            if (current_screen_type == SCREEN_SPELL_BOOK) {
                                engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
                                continue;
                            }
                            // cant open screen - talking or in shop or map transition
                            if (!IsWindowSwitchable()) {
                                continue;
                            } else {
                                // close out current window
                                back_to_game();
                                onEscape();
                                engine->_statusBar->clearAll();
                            }
                            // open window
                            new OnButtonClick({ 476, 450 }, { 0, 0 }, pBtn_CastSpell);
                            pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_Spellbook>();
                            continue;
                        }
                    }
                }
                continue;
            case UIMSG_QuickReference:
                engine->_messageQueue->clear();
                // toggle
                if (current_screen_type == SCREEN_QUICK_REFERENCE) {
                    engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
                    continue;
                }
                // cant open screen - talking or in shop or map transition
                if (!IsWindowSwitchable()) {
                    continue;
                } else {
                    // close out current window
                    back_to_game();
                    onEscape();
                    engine->_statusBar->clearAll();
                }
                // open window
                new OnButtonClick(engine->gameTitle() == GameTitle::MM8 ? pBtn_QuickReference->rect.topLeft() : Pointi(560, 450), {0, 0}, pBtn_QuickReference);
                pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_QuickReference>();
                continue;
            case UIMSG_GameMenuButton:
                if (current_screen_type != SCREEN_GAME) {
                    pGUIWindow_CurrentMenu = nullptr;
                    gameTimer->setPaused(false);
                    current_screen_type = SCREEN_GAME;
                }

                gamma_preview_image = GraphicsImage::Create(render->MakeViewportScreenshot(155, 117));

                new OnButtonClick(engine->gameTitle() == GameTitle::MM8 ? pBtn_GameSettings->rect.topLeft() : Pointi(602, 450), {0, 0}, pBtn_GameSettings);
                engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
                continue;
            case UIMSG_ClickAwardScrollBar:
                ((GUIWindow_CharacterRecord *)pGUIWindow_CurrentMenu.get())->clickAwardsScroll(mouse->position().y);
                pAudioPlayer->playUISound(SOUND_StartMainChoice02);
                continue;
            case UIMSG_ClickAwardsUpBtn:
                new OnButtonClick3(WINDOW_CHARACTER_AWARDS, pBtn_Up->rect.topLeft(), {0, 0}, pBtn_Up);
                ((GUIWindow_CharacterRecord *)pGUIWindow_CurrentMenu.get())->clickAwardsUp();
                continue;
            case UIMSG_ClickAwardsDownBtn:
                new OnButtonClick3(WINDOW_CHARACTER_AWARDS, pBtn_Down->rect.topLeft(), {0, 0}, pBtn_Down);
                ((GUIWindow_CharacterRecord *)pGUIWindow_CurrentMenu.get())->clickAwardsDown();
                continue;
            case UIMSG_ChangeDetaliz:
                ((GUIWindow_CharacterRecord *)pGUIWindow_CurrentMenu.get())->ToggleRingsOverlay();
                continue;
            case UIMSG_ClickPaperdoll:
                OnPaperdollLeftClick();
                continue;
            case UIMSG_SkillUp:
            {
                const bool isMM8 = engine->gameTitle() == GameTitle::MM8;
                if (isMM8 && !isCurrentMM8SkillScreenRow(uMessageParam))
                    continue;
                Skill skill = static_cast<Skill>(uMessageParam);
                Character *character = &pParty->activeCharacter();
                CombinedSkillValue skillValue = character->getSkillValue(skill);
                if (!skillValue)
                    continue; // Equipment can grant an effective skill without teaching it.
                int cost = skillValue.level() + 1;
                const int rankLimit = isMM8 ? mm8SkillPurchaseLimit(skill) : skills_max_level[skill];

                if (character->uSkillPoints < cost) {
                    engine->_statusBar->setEvent(LSTR_YOU_DONT_HAVE_ENOUGH_SKILL_POINTS);
                } else if (skillValue.level() < rankLimit) {
                    character->setSkillValue(skill, CombinedSkillValue::increaseLevel(skillValue));
                    character->uSkillPoints -= cost;
                    character->playReaction(SPEECH_SKILL_INCREASE);
                    pAudioPlayer->playUISound(INTERFACE_SOUND_QUEST);
                } else {
                    engine->_statusBar->setEvent(LSTR_YOU_HAVE_ALREADY_MASTERED_THIS_SKILL);
                }
                continue;
            }
            case UIMSG_ClickStatsBtn:
                ((GUIWindow_CharacterRecord *)pGUIWindow_CurrentMenu.get())->ShowStatsTab();
                continue;
            case UIMSG_ClickSkillsBtn:
                ((GUIWindow_CharacterRecord *)pGUIWindow_CurrentMenu.get())->ShowSkillsTab();
                continue;
            case UIMSG_ClickInventoryBtn:
                ((GUIWindow_CharacterRecord *)pGUIWindow_CurrentMenu.get())->ShowInventoryTab();
                continue;
            case UIMSG_ClickAwardsBtn:
                ((GUIWindow_CharacterRecord *)pGUIWindow_CurrentMenu.get())->ShowAwardsTab();
                continue;
            case UIMSG_MM8DismissCharacter:
                if (auto *window = dynamic_cast<GUIWindow_CharacterRecord *>(pGUIWindow_CurrentMenu.get()))
                    window->clickMM8Dismiss(uMessageParam);
                continue;
            case UIMSG_ClickExitCharacterWindowBtn:
                new OnCancel2(pCharacterScreen_ExitBtn->rect.topLeft(), {0, 0}, pCharacterScreen_ExitBtn);
                continue;
            case UIMSG_MinimapHint:
                engine->_statusBar->setEvent(GameUI_GetMinimapHintText()); // MM8-Rel.exe 0x4335B1.
                continue;
            case UIMSG_MM8MapNoteEdit:
                if (auto *map = dynamic_cast<GUIWindow_MapBook *>(pGUIWindow_CurrentMenu.get()); map && current_screen_type == SCREEN_BOOKS)
                    map->beginMM8Note();
                continue;
            case UIMSG_MM8MapNoteControl:
                if (auto *map = dynamic_cast<GUIWindow_MapBook *>(pGUIWindow_CurrentMenu.get()); map && current_screen_type == SCREEN_BOOKS)
                    map->controlMM8Note(uMessageParam);
                continue;
            case UIMSG_ClickBooksBtn:
                assert(uMessageParam >= std::to_underlying(BOOK_BUTTON_FIRST) && uMessageParam <= std::to_underlying(BOOK_BUTTON_LAST) && "Invalid book button action");
                ((GUIWindow_Book *)pGUIWindow_CurrentMenu.get())->bookButtonClicked(BookButtonAction(uMessageParam));
                continue;
            case UIMSG_SelectCharacter:
                engine->_messageQueue->clear();
                GameUI_OnPlayerPortraitLeftClick(uMessageParam);
                continue;
            case UIMSG_CHEST_ClickItem:
                if (current_screen_type == SCREEN_CHEST_INVENTORY) {
                    pParty->activeCharacter().OnInventoryLeftClick();
                    continue;
                }
                Chest::OnChestLeftClick();
                continue;
            case UIMSG_CHEST_NextPage:
                pGUIWindow_CurrentChest->showNextPage();
                continue;
            case UIMSG_CHEST_Reroll:
                if (current_screen_type == SCREEN_CHEST && pGUIWindow_CurrentChest)
                    Chest::reroll(pGUIWindow_CurrentChest->chestId());
                continue;
            case UIMSG_MONSTER_LOOT_Reroll:
                rerollMonsterLootPopup();
                continue;
            case UIMSG_HORSESHOE_ChooseSkillPoints:
                chooseMM8HorseshoeSkillPoints(uMessageParam);
                continue;
            case UIMSG_MONSTER_LOOT_Take:
                takeMonsterLootPopup();
                continue;
            case UIMSG_MONSTER_LOOT_Toggle:
                if (current_screen_type != SCREEN_GAME || (uMessageParam != 0 && uMessageParam != 1))
                    continue;
                if (engine->gameTitle() == GameTitle::MM7) {
                    if (uMessageParam == 0 && mm7::mods::monsterLootRerollEnabled(engine->gameTitle()))
                        engine->config->gameplay.MonsterLootRerollInGame.toggle();
                    if (uMessageParam == 1 && mm7::mods::chestRerollEnabled(engine->gameTitle()))
                        engine->config->gameplay.OtherLootRerollInGame.toggle();
                } else if (engine->gameTitle() == GameTitle::MM6) {
                    if (uMessageParam == 0 && mm6::mods::monsterLootRerollEnabled(engine->gameTitle()))
                        engine->config->gameplay.MM6MonsterLootRerollInGame.toggle();
                    if (uMessageParam == 1 && mm6::mods::chestRerollEnabled(engine->gameTitle()))
                        engine->config->gameplay.MM6OtherLootRerollInGame.toggle();
                } else if (engine->gameTitle() == GameTitle::MM8) {
                    if (uMessageParam == 0 && mm8::mods::monsterLootRerollEnabled(engine->gameTitle()))
                        engine->config->gameplay.MM8MonsterLootRerollInGame.toggle();
                    if (uMessageParam == 1 && mm8::mods::chestRerollEnabled(engine->gameTitle()))
                        engine->config->gameplay.MM8OtherLootRerollInGame.toggle();
                }
                continue;
            case UIMSG_InventoryLeftClick:
                pParty->activeCharacter().OnInventoryLeftClick();
                continue;
            case UIMSG_MouseLeftClickInGame:
                engine->_messageQueue->clear();
                engine->_messageQueue->addMessageCurrentFrame(UIMSG_MouseLeftClickInScreen, 0, 0);
                continue;
            case UIMSG_MouseLeftClickInScreen:
                engine->_messageQueue->clear();
                engine->onGameViewportClick();
                continue;
            case UIMSG_Game_Action:
                engine->_messageQueue->clear();
                // if currently in a chest
                if (current_screen_type == SCREEN_CHEST) {
                    Chest::GrabItem(keyboardInputHandler->IsTakeAllToggled());
                } else {
                    onPressSpace();
                }
                continue;
            case UIMSG_ClickZoomInBtn:
                if (!(current_screen_type == SCREEN_GAME)) continue;
                if (engine->gameTitle() != GameTitle::MM8) // MM8-Rel.exe gives the map buttons no pressed image.
                    new OnButtonClick(engine->gameTitle() == GameTitle::MM6 ? mm6HudZoomInPressed : Pointi(519, 136), {0, 0}, pBtn_ZoomIn);

                setMinimapZoom(viewparams->uMinimapZoom * 2);

                break;
            case UIMSG_ClickZoomOutBtn:
                if (!(current_screen_type == SCREEN_GAME)) continue;
                if (engine->gameTitle() != GameTitle::MM8)
                    new OnButtonClick(engine->gameTitle() == GameTitle::MM6 ? mm6HudZoomOutPressed : Pointi(574, 136), {0, 0}, pBtn_ZoomOut);

                setMinimapZoom(viewparams->uMinimapZoom / 2);

                break;

            case UIMSG_OpenInventory: {
                if (pParty->hasActiveCharacter()) {
                    pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_CharacterRecord>(SCREEN_CHARACTERS);
                    ((GUIWindow_CharacterRecord *)pGUIWindow_CurrentMenu.get())->ShowInventoryTab();
                }
                break;
            }
            case UIMSG_QuickSave:
                if (isCurrentMapArena()) {
                    engine->_statusBar->setEvent(LSTR_NO_SAVING_IN_THE_ARENA);
                    pAudioPlayer->playUISound(SOUND_error);
                } else {
                    quickSaveGame();
                }
                continue;
            case UIMSG_QuickLoad:
                quickLoadGame();
                continue;
            default:
                MM_WARNING("Game::processQueuedMessages - Unhandled message type: {}", static_cast<int>(uMessage));
                continue;
        }
    }

    engine->_messageQueue->swapFrames();

    if (engine->gameTitle() == GameTitle::MM6 && current_screen_type == SCREEN_GAME && uGameState == GAME_STATE_PLAYING)
        mm6::runPartyRestedEvent();

    if (AfterEnchClickEventId != UIMSG_0) {
        AfterEnchClickEventTimeout = std::max(0_ticks, AfterEnchClickEventTimeout - gameTimer->dt());
        if (!AfterEnchClickEventTimeout) {
            engine->_messageQueue->addMessageCurrentFrame(AfterEnchClickEventId, AfterEnchClickEventSecondParam, 0);
            AfterEnchClickEventId = UIMSG_0;
            AfterEnchClickEventSecondParam = 0;
        }
    }
    CastSpellInfoHelpers::castSpell();
}

//----- (0046A14B) --------------------------------------------------------
void Game::onPressSpace() {
    Pid pid = engine->PickKeyboard(engine->config->gameplay.KeyboardInteractionDepth.value(),
                                    &vis_decoration_noevent_filter, &vis_door_filter).pid;
    if (pid) {
        DoInteractionWithTopmostZObject(pid);
    }
}

void Game::gameLoop() {
    bool bLoading;
    MapId mapid;

    bLoading = sCurrentMenuID == MENU_LoadingProcInMainMenu;
    SetCurrentMenuID(MENU_NONE);
    if (engine->gameTitle() == GameTitle::MM6) {
        mm6::disarmFirstMapManualSave(); // Only an admitted load re-arms manual saves for the new session.
        mm6::forgetParkedMaps();
    }
    if (bLoading) {
        uGameState = GAME_STATE_PLAYING;
        assert(!engine->_pendingLoadFileName.empty());
        try {
            if (!loadGame(std::exchange(engine->_pendingLoadFileName, {}))) {
                mm8::abandonSessionRestore(/* allowUnpublished = */ true);
                uGameState = GAME_STATE_GAME_QUITTING_TO_MAIN_MENU;
                return;
            }
        } catch (...) {
            if (mm8::abandonSessionRestore() || mm6::abandonMainMenuLoad())
                return;
            throw;
        }
    }

    extern bool use_music_folder;
    try {
        GameUI_LoadPlayerPortraitsAndVoices();
    } catch (...) {
        if (mm8::abandonSessionRestore())
            return;
        throw;
    }
    // pAudioPlayer->SetMusicVolume(engine->config->music_level);

    while (true) {
        engine->_messageQueue->clear();

        pPartyActionQueue->uNumActions = 0;

        pTurnEngine->End(false);
        pParty->bTurnBasedModeOn = false;  // Make sure turn engine and party turn based mode flag are in sync.

        try {
            DoPrepareWorld(bLoading, 1);
            if (bLoading)
                mm8::completeSessionRestore();
        } catch (const mm6::testing::PreEventCheckpointAbortForTest &) {
            mm6::abandonV5FirstMapLoadAttempt();
            uGameState = GAME_STATE_GAME_QUITTING_TO_MAIN_MENU;
            return;
        } catch (...) {
            if (bLoading && (mm8::abandonSessionRestore() || mm6::abandonMainMenuLoad()))
                return;
            throw;
        }
        if (bLoading && engine->_mm6FirstMapLoadAttempt && !mm6::releaseV5FirstMapLoadAttempt())
            return;
        if (!bLoading && engine->gameTitle() == GameTitle::MM6)
            mm6::armNewGameSessionAtFirstMap();
        if (bLoading && engine->gameTitle() == GameTitle::MM6 &&
            mm6::testing::runArmedPostWorldAdmissionForTest(GameTitle::MM6) ==
                mm6::testing::PostWorldAdmissionResult::AbortToMainMenu) {
            uGameState = GAME_STATE_GAME_QUITTING_TO_MAIN_MENU;
            return;
        }
        gameTimer->setPaused(false);
        if (!bLoading && (engine->gameTitle() == GameTitle::MM6 || engine->gameTitle() == GameTitle::MM8))
            autoSave(); // Autosave a new party only after world preparation finishes.
        engineFlags |= ENGINE_SKIP_NEXT_USER_INPUT;
        // uGame_if_0_else_ui_id__11_save__else_load__8_drawSpellInfoPopup__22_final_window__26_keymapOptions__2_options__28_videoOptions
        // = 0;
        current_screen_type = SCREEN_GAME;

        bool game_finished = false;
        do {
            if (bLoading && engine->gameTitle() == GameTitle::MM6)
                mm6::testing::notePreEventInputForTest(GameTitle::MM6);
            MessageLoopWithWait();

            engine->particle_engine->UpdateParticles();
            engine->decal_builder->bloodsplat_container->uNumBloodsplats = 0;
            if (engine->uNumStationaryLights_in_pStationaryLightsStack != pStationaryLightsStack->uNumLightsActive) {
                engine->uNumStationaryLights_in_pStationaryLightsStack = pStationaryLightsStack->uNumLightsActive;
            }

            keyboardInputHandler->GenerateInputActions();
            processQueuedMessages();
            if (auto *ending = dynamic_cast<GUIWindow_MM8GameOver *>(pGameOverWindow.get()))
                ending->playEndingMovie(); // The certificate opens during a map load, its movie waits for the loop.
            if (pArcomageGame->_gameInProgress) {
                ArcomageGame::Loop();
                render->Present();
                continue;
            }

            pMediaPlayer->HouseMovieLoop();
            if (engine->gameTitle() == GameTitle::MM6)
                mm6UpdateHouseRoom();

            gameTimer->tick();
            animTimer->tick();

            if (animTimer->isPaused() && !gameTimer->isPaused())
                animTimer->setPaused(false);
            if (gameTimer->isTurnBased() && !pParty->bTurnBasedModeOn)
                gameTimer->setTurnBased(false);
            if (!gameTimer->isPaused() && uGameState == GAME_STATE_PLAYING) {
                onTimer();

                if (!gameTimer->isTurnBased()) {
                    _494035_timed_effects__water_walking_damage__etc(gameTimer->dt());
                } else {
                    // Need to process party death in turn-based mode.
                    maybeWakeSoloSurvivor();
                    updatePartyDeathState();
                    if (engine->config->gameplay.TurnBasedFocusSkipsIncapacitated.value())
                        dropFocusFromIncapacitatedCharacter();
                }

                if (engineFlags & ENGINE_SKIP_NEXT_WORLD_UPDATE) {
                    engineFlags &= ~ENGINE_SKIP_NEXT_WORLD_UPDATE;
                } else {
                    Actor::UpdateActorAI();
                    UpdateUserInput_and_MapSpecificStuff();
                }
            }

            pAudioPlayer->UpdateSounds();

            GameUI_WritePointedObjectStatusString();
            engine->_statusBar->update();
            turnBasedOverlay.update(animTimer->dt(), pTurnEngine->turn_stage);

            if (uGameState == GAME_STATE_PLAYING) {
                mm8::forgetTravelDeparture(); // A frame that ends in play started no travel.
                engine->Draw();
                continue;
            }

            if (uGameState == GAME_STATE_CHANGE_LOCATION) {
                if (engine->gameTitle() == GameTitle::MM6 && mm6::loseOnLeavingHive())
                    continue;
                pAudioPlayer->stopSounds();
                const MapId departureMap = engine->_currentLoadedMapId;
                try {
                    PrepareWorld(0);
                } catch (const mm6::testing::PreEventCheckpointAbortForTest &) {
                    // Only an explicitly armed MM6 test probe uses this exit.
                    // Never resume input in the partially prepared target.
                    uGameState = GAME_STATE_GAME_QUITTING_TO_MAIN_MENU;
                    game_finished = true;
                    continue;
                } catch (const std::exception &e) {
                    if (engine->gameTitle() != GameTitle::MM8)
                        throw;
                    MM_WARNING("Travel from {} failed to load its destination: {}", pMapTable->pInfos[departureMap].fileName, e.what());
                    if (!mm8::recoverFromFailedTravel(departureMap)) {
                        game_finished = true;
                        continue;
                    }
                }
                uGameState = GAME_STATE_PLAYING;
                continue;
            }

            // if ((signed int)uGameState <= GAME_STATE_5 || uGameState ==
            // GAME_STATE_GAME_QUITTING_TO_MAIN_MENU)//GAME_STATE_NEWGAME_OUT_GAMEMENU,
            // GAME_STATE_LOADING_GAME
            if (uGameState == GAME_STATE_LOADING_GAME ||
                uGameState == GAME_STATE_NEWGAME_OUT_GAMEMENU ||
                uGameState == GAME_STATE_5 ||
                uGameState == GAME_STATE_GAME_QUITTING_TO_MAIN_MENU ||
                uGameState == GAME_FINISHED) {
                game_finished = true;
                continue;
            }
            if (uGameState == GAME_STATE_FINAL_WINDOW) {
                render->BeginScene2D();
                GUI_UpdateWindows();
                render->Present();
                continue;
            }
            if (uGameState != GAME_STATE_PARTY_DIED) {
                engine->Draw();  // when could this occur - can it be dropped?
                continue;
            }
            if (engine->gameTitle() == GameTitle::MM6) {
                mm6::respawnDeadParty();
                continue;
            }
            if (engine->gameTitle() == GameTitle::MM8) {
                try {
                    mm8::respawnDeadParty();
                } catch (const std::exception &e) {
                    MM_WARNING("The party could not be revived: {}", e.what());
                    mm8::abandonFailedTravel();
                    game_finished = true;
                }
                continue;
            }
            if (uGameState == GAME_STATE_PARTY_DIED) {
                pAudioPlayer->stopSounds();
                pParty->pHirelings[0] = NPCData();
                pParty->pHirelings[1] = NPCData();
                for (int i = 0; i < (signed int)pNPCStats->uNumNewNPCs; ++i) {
                    if (pNPCStats->pNPCData[i].field_24)
                        pNPCStats->pNPCData[i].flags &= ~NPC_HIRED;
                }
                pMediaPlayer->PlayFullscreenMovie("losegame");
                if (pMovie_Track)
                    pMediaPlayer->Unload();
                ++pParty->uNumDeaths;
                for (Character &character : pParty->pCharacters) {
                    character.giveAward(AWARD_DEATHS);
                }
                pParty->days_played_without_rest = 0;
                pParty->GetPlayingTime() += Duration::fromDays(7);  // += 2580480
                pParty->last_regenerated = pParty->GetPlayingTime(); // No regeneration over the skipped week.
                pParty->uFlags &= ~(PARTY_FLAG_WATER_DAMAGE | PARTY_FLAG_BURNING);
                pParty->SetGold(0);
                pActiveOverlayList->Reset();
                pParty->pPartyBuffs.fill(SpellBuff());

                if (pParty->bTurnBasedModeOn) {
                    pTurnEngine->End(true);
                    pParty->bTurnBasedModeOn = false;
                }
                for (Character &character : pParty->pCharacters) {
                    character.ResetAllConditions();
                    character.mm8CharacterBuffs.fill(SpellBuff());
                    character.pCharacterBuffs.fill(
                        SpellBuff());  // ???
                                       // memset(pParty->pCharacters[i].conditions_times.data(),
                                       // 0, 0xA0u);//(pConditions, 0, 160)
                                       // memset(pParty->pCharacters[i].pCharacterBuffs.data(),
                                       // 0, 0x180u);//(pCharacterBuffs[0], 0, 384)
                    character.health = 1; // TODO(captainurist): MM8 respawns with full HP and SP, implement that for MM8.
                }
                pParty->setActiveCharacterIndex(0);

                if (pParty->_questBits[QBIT_ESCAPED_EMERALD_ISLE]) {
                    pParty->pos = Vec3f(-17331, 12547, 465); // respawn in harmondale
                    pParty->_viewYaw = 0;
                    mapid = MAP_HARMONDALE;
                } else {
                    pParty->pos = Vec3f(12552, 1816, 193); // respawn on emerald isle
                    pParty->_viewYaw = 512;
                    mapid = MAP_EMERALD_ISLAND;
                }
                pParty->uFallStartZ = pParty->pos.z;
                pParty->_viewPitch = 0;
                pParty->velocity = Vec3f();
                // change map
                if (engine->_currentLoadedMapId != mapid) {
                    engine->_pendingTransition = MapDestination(mapid, PartyPlacement(pParty->pos, pParty->_viewYaw, pParty->_viewPitch, 0));
                    PrepareWorld(1);
                }
                animTimer->setPaused(false);
                gameTimer->setPaused(false);

                Actor::InitializeActors();

                int playerId = pParty->getRandomActiveCharacterId(vrng);

                if (playerId != -1) {
                    pParty->pCharacters[playerId].playReaction(SPEECH_CHEATED_DEATH);
                }

                engine->_statusBar->setEvent(LSTR_ONCE_AGAIN_YOUVE_CHEATED_DEATH);
                uGameState = GAME_STATE_PLAYING;

                // need to clear messages here??
            }
        } while (!game_finished);

        gameTimer->setPaused(true);
        engine->ResetCursor_Palettes_LODs_Level_Audio_SFT_Windows();
        if (uGameState == GAME_STATE_LOADING_GAME) {
            GameUI_LoadPlayerPortraitsAndVoices();
            uGameState = GAME_STATE_PLAYING;
            bLoading = true;
            continue;
        }
        break;
    }
    current_screen_type = SCREEN_VIDEO;
}
