#include "KeyboardInputHandler.h"

#include <algorithm>
#include <cassert>
#include <memory>
#include <utility>
#include <string>

#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Weather.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Spells/CastSpellInfo.h"
#include "Engine/Spells/MM6SpellRules.h"
#include "Engine/Spells/Spells.h"
#include "Engine/TurnEngine/TurnEngine.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"

#include "GUI/GUIWindow.h"
#include "GUI/GUIMessageQueue.h"

#include "Library/Platform/Interface/PlatformWindow.h"

#include "InputEnumFunctions.h"
#include "Mouse.h"

// Delayed keyrepeat registers after 500ms.
static constexpr Duration DELAY_TOGGLE_TIME_FIRST = Duration::fromRealtimeMilliseconds(500);

// Further keyrepeats happen every 1/15th of a second.
static constexpr Duration DELAY_TOGGLE_TIME_PERIOD = Duration::fromRealtimeMilliseconds(67);

std::shared_ptr<Io::KeyboardInputHandler> keyboardInputHandler = nullptr;

extern InputAction currently_selected_action_for_binding;  // 506E68

static bool PartyDoTurnBasedAwareAction(PartyAction action) {
    if (pParty->bTurnBasedModeOn) {
        if (pTurnEngine->turn_stage == TE_WAIT ||
            pTurnEngine->turn_stage == TE_ATTACK ||
            pTurnEngine->uActionPointsLeft <= 0)
            return false;

        pTurnEngine->uActionPointsLeft -= 26;
    }
    pPartyActionQueue->Add(action);
    return true;
}

static bool PartyStrafe(PartyAction direction) {
    if (direction != PARTY_StrafeLeft && direction != PARTY_StrafeRight) {
        return false;
    }

    return PartyDoTurnBasedAwareAction(direction);
}

static bool PartyMove(PartyAction direction) {
    if (direction != PARTY_WalkForward && direction != PARTY_RunForward && direction != PARTY_WalkBackward && direction != PARTY_RunBackward) {
        return false;
    }

    return PartyDoTurnBasedAwareAction(direction);
}


void Io::KeyboardInputHandler::GenerateActions(bool isPaused) {
    bool resettimer = true;
    for (InputAction action : allInputActions()) {
        bool isTriggered = false;
        for (PlatformKey key : {actionMapping->keyFor(action), actionMapping->gamepadKeyFor(action)}) {
            switch (triggerModeForInputAction(action)) {
            default: assert(false); [[fallthrough]];
            case TRIGGER_ONCE:
                isTriggered = controller->isKeyPressedThisFrame(key);
                break;
            case TRIGGER_CONTINUOUSLY:
                isTriggered = controller->isKeyDownThisFrame(key);
                break;
            case TRIGGER_WITH_KEYREPEAT:
                if (controller->isKeyDownThisFrame(key)) {
                    if (controller->isKeyPressedThisFrame(key)) {
                        isTriggered = true;
                    } else {
                        resettimer = false;
                    }
                    // Big delay after first press, then small delay for repeat.
                    if (this->keydelaytimer >= DELAY_TOGGLE_TIME_FIRST) {
                        isTriggered = true;
                        this->keydelaytimer -= DELAY_TOGGLE_TIME_PERIOD;
                    }
                }
                break;
            }

            if (isTriggered) {
                break;
            }
        }

        if (isTriggered) {
            if (isPaused) {
                ProcessPausedAction(action);
            } else {
                ProcessGameplayAction(action);
            }
        }
    }

    if (resettimer) {
        this->keydelaytimer = gameTimer->dt();
    } else if (this->keydelaytimer < DELAY_TOGGLE_TIME_FIRST) {
        this->keydelaytimer += gameTimer->dt();
    }
}

void Io::KeyboardInputHandler::ProcessPausedAction(InputAction action) {
    switch (action) {
    case INPUT_ACTION_NEXT_CHAR:
        if (current_screen_type != SCREEN_SPELL_BOOK) {
            // TODO(Nik-RE-dev): why next frame?
            engine->_messageQueue->addMessageNextFrame(UIMSG_CycleCharacters, 0, 0);
        }
        break;
    case INPUT_ACTION_INTERACT:
        if (current_screen_type == SCREEN_GAME || current_screen_type == SCREEN_CHEST) {
            engine->_messageQueue->addMessageCurrentFrame(UIMSG_Game_Action, 0, 0);
        }
        if (current_screen_type == SCREEN_NPC_DIALOGUE || current_screen_type == SCREEN_BRANCHLESS_NPC_DIALOG) {
            // engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
        }
        break;
    default:
        break;
    }
}

void Io::KeyboardInputHandler::ProcessGameplayAction(InputAction action) {
    switch (action) {
    case INPUT_ACTION_MOVE_FORWARD:
        if (current_screen_type == SCREEN_GAME) {
            PartyMove(pParty->uFlags2 & PARTY_FLAGS_2_RUNNING ? PARTY_RunForward : PARTY_WalkForward);
        }
        break;

    case INPUT_ACTION_MOVE_BACKWARDS:
        if (current_screen_type == SCREEN_GAME) {
            PartyMove(pParty->uFlags2 & PARTY_FLAGS_2_RUNNING ? PARTY_RunBackward : PARTY_WalkBackward);
        }
        break;

    case INPUT_ACTION_STRAFE_LEFT:
        if (current_screen_type == SCREEN_GAME) {
            PartyStrafe(PARTY_StrafeLeft);
        }
        break;

    case INPUT_ACTION_STRAFE_RIGHT:
        if (current_screen_type == SCREEN_GAME) {
            PartyStrafe(PARTY_StrafeRight);
        }
        break;

    case INPUT_ACTION_TURN_LEFT:
        if (current_screen_type == SCREEN_GAME) {
            if (IsTurnStrafingToggled()) {
                if (!PartyStrafe(PARTY_StrafeLeft)) {
                    break;
                }
            } else {
                pPartyActionQueue->Add(pParty->uFlags2 & PARTY_FLAGS_2_RUNNING ? PARTY_FastTurnLeft : PARTY_TurnLeft);
            }

            if (uCurrentlyLoadedLevelType == LEVEL_OUTDOOR && pWeather->bRenderSnow)
                pWeather->OnPlayerTurn(10);
        }
        break;

    case INPUT_ACTION_TURN_RIGHT:
        if (current_screen_type == SCREEN_GAME) {
            if (IsTurnStrafingToggled()) {
                if (!PartyStrafe(PARTY_StrafeRight)) {
                    break;
                }
            } else {
                pPartyActionQueue->Add(pParty->uFlags2 & PARTY_FLAGS_2_RUNNING ? PARTY_FastTurnRight : PARTY_TurnRight);
            }

            if (uCurrentlyLoadedLevelType == LEVEL_OUTDOOR && pWeather->bRenderSnow)
                pWeather->OnPlayerTurn(-10);
        }
        break;

    case INPUT_ACTION_JUMP:
        if (current_screen_type == SCREEN_GAME && !pParty->bTurnBasedModeOn) {
            pPartyActionQueue->Add(PARTY_Jump);
        }
        break;

    case INPUT_ACTION_YELL:
        if (current_screen_type == SCREEN_GAME && pParty->hasActiveCharacter()) {
            pParty->yell();
            pParty->activeCharacter().playReaction(SPEECH_YELL);
        }
        break;

    case INPUT_ACTION_PASS:
        if (current_screen_type != SCREEN_GAME)
            break;
        if (pParty->bTurnBasedModeOn && pTurnEngine->turn_stage == TE_MOVEMENT) {
            pTurnEngine->flags |= TE_FLAG_8_finished;
            break;
        }
        if (pParty->hasActiveCharacter()) {
            if (!pParty->activeCharacter().timeToRecovery) {
                if (!pParty->bTurnBasedModeOn) {
                    pParty->activeCharacter().SetRecoveryTime(
                        debug_non_combat_recovery_mul * flt_debugrecmod3 * pParty->activeCharacter().GetAttackRecoveryTime(false)
                    );
                }
                CastSpellInfoHelpers::cancelSpellCastInProgress();
                pTurnEngine->ApplyPlayerAction();
            }
        }
        break;

    case INPUT_ACTION_TOGGLE_TURN_BASED:
        if (current_screen_type == SCREEN_GAME) {
            if (pParty->bTurnBasedModeOn) {
                if (pTurnEngine->turn_stage == TE_MOVEMENT ||
                    pTurnEngine->pQueue[0].uPackedID.type() == OBJECT_Character) {
                    pParty->bTurnBasedModeOn = false;
                    pTurnEngine->End(true);
                }
            } else {
                pTurnEngine->Start();
                pParty->bTurnBasedModeOn = true;
            }
        }
        break;

    case INPUT_ACTION_QUICK_CAST: {
        if (current_screen_type != SCREEN_GAME) {
            break;
        }

        if (pParty->bTurnBasedModeOn && pTurnEngine->turn_stage == TE_MOVEMENT) {
            pTurnEngine->flags |= TE_FLAG_8_finished;
            break;
        }

        if (!pParty->hasActiveCharacter()) {
            break;
        }

        SpellId quickSpellNumber = pParty->activeCharacter().uQuickSpell;
        int uRequiredMana = 0;

        if (!engine->config->debug.AllMagic.value()) {
            if (quickSpellNumber != SPELL_NONE &&
                !(engine->gameTitle() == GameTitle::MM8 ? pParty->activeCharacter().knowsSpell(quickSpellNumber)
                                                       : pParty->activeCharacter().bHaveSpell[quickSpellNumber]))
                quickSpellNumber = SPELL_NONE; // Can end up here after setting the quick spell in all magic mode.

            if (quickSpellNumber != SPELL_NONE) {
                Mastery skill_mastery = pParty->activeCharacter().getActualSkillValue(skillForSpell(quickSpellNumber)).mastery();
                if (engine->gameTitle() == GameTitle::MM8 && skill_mastery == MASTERY_NONE) {
                    quickSpellNumber = SPELL_NONE; // Retain the stored choice when a class caps its school at zero.
                } else {
                    uRequiredMana = engine->gameTitle() == GameTitle::MM6
                        ? mm6::spellManaRecovery(quickSpellNumber, skill_mastery).mana
                        : pSpellDatas[quickSpellNumber].mana_per_skill[skill_mastery];
                }
            }
        }

        bool enoughMana = pParty->activeCharacter().mana >= uRequiredMana;

        if (quickSpellNumber == SPELL_NONE || engine->underwaterBlocksCasting() || !enoughMana) {
            engine->_messageQueue->addMessageCurrentFrame(UIMSG_Attack, 0, 0);
        } else {
            // TODO(Nik-RE-dev): why next frame?
            engine->_messageQueue->addMessageNextFrame(UIMSG_CastQuickSpell, 0, 0);
        }

        break;
    }

    case INPUT_ACTION_ATTACK:
        if (current_screen_type != SCREEN_GAME) {
            break;
        }

        if (pParty->bTurnBasedModeOn && pTurnEngine->turn_stage == TE_MOVEMENT) {
            pTurnEngine->flags |= TE_FLAG_8_finished;
        } else {
            engine->_messageQueue->addMessageCurrentFrame(UIMSG_Attack, 0, 0);
        }
        break;

    case INPUT_ACTION_INTERACT:
        if (current_screen_type == SCREEN_GAME) {
            engine->_messageQueue->addMessageCurrentFrame(UIMSG_Game_Action, 0, 0);
            break;
        }

        if (current_screen_type == SCREEN_NPC_DIALOGUE) {
            engine->_messageQueue->clear();
            engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
        }
        break;

    case INPUT_ACTION_NEXT_CHAR:
        if (current_screen_type != SCREEN_SPELL_BOOK) {
            // TODO(Nik-RE-dev): why next frame?
            engine->_messageQueue->addMessageNextFrame(UIMSG_CycleCharacters, 0, 0);
        }
        break;

    case INPUT_ACTION_LOOK_UP:
        pPartyActionQueue->Add(PARTY_LookUp);
        break;

    case INPUT_ACTION_CENTER_VIEW:
        pPartyActionQueue->Add(PARTY_CenterView);
        break;

    case INPUT_ACTION_LOOK_DOWN:
        pPartyActionQueue->Add(PARTY_LookDown);
        break;

    case INPUT_ACTION_FLY_UP:
        if (current_screen_type == SCREEN_GAME) {
            pPartyActionQueue->Add(PARTY_FlyUp);
        }
        break;

    case INPUT_ACTION_FLY_LAND:
        if (current_screen_type == SCREEN_GAME) {
            pPartyActionQueue->Add(PARTY_Land);
        }
        break;

    case INPUT_ACTION_FLY_DOWN:
        if (current_screen_type == SCREEN_GAME) {
            pPartyActionQueue->Add(PARTY_FlyDown);
        }
        break;

    case INPUT_ACTION_ZOOM_IN:
        // engine->_messageQueue->addMessageNextFrame(UIMSG_ClickZoomInBtn, 0, 0);
        break;

    case INPUT_ACTION_ZOOM_OUT:
        // engine->_messageQueue->addMessageNextFrame(UIMSG_ClickZoomOutBtn, 0, 0);
        break;

    case INPUT_ACTION_TOGGLE_ALWAYS_RUN:
        engine->config->settings.AlwaysRun.toggle();
        break;

    case INPUT_ACTION_ESCAPE:
        // engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, window_SpeakInHouse != 0, 0);
        break;

    case INPUT_ACTION_OPEN_INVENTORY:
        if (current_screen_type == SCREEN_GAME) {
            engine->_messageQueue->addMessageNextFrame(UIMSG_OpenInventory, 0, 0);
        }
        break;

    default:
        break;
    }
}

void Io::KeyboardInputHandler::consumeInteractionKeyPress() {
    controller->consumeKeyUntilRelease(actionMapping->keyFor(INPUT_ACTION_INTERACT));
    controller->consumeKeyUntilRelease(actionMapping->gamepadKeyFor(INPUT_ACTION_INTERACT));
}

//----- (0042FC4E) --------------------------------------------------------
void Io::KeyboardInputHandler::GenerateInputActions() {
    if (!engine->config->settings.AlwaysRun.value()) {
        if (IsRunKeyToggled()) {
            pParty->uFlags2 |= PARTY_FLAGS_2_RUNNING;
        } else {
            pParty->uFlags2 &= ~PARTY_FLAGS_2_RUNNING;
        }
    } else {
        if (IsRunKeyToggled()) {
            pParty->uFlags2 &= ~PARTY_FLAGS_2_RUNNING;
        } else {
            pParty->uFlags2 |= PARTY_FLAGS_2_RUNNING;
        }
    }

    GenerateActions(gameTimer->isPaused());
}

//----- (00459E5A) --------------------------------------------------------
void Io::KeyboardInputHandler::StartTextInput(TextInputType type, int max_string_len, GUIWindow *window,
                                            TextInputMode mode, std::function<int(std::string_view)> measure, int fieldWidth) {
    // A previous legacy owner can already be gone: compare identity but never dereference it here.
    const bool resumeNative = mode == TextInputMode::NATIVE_ASCII && textInputMode == mode && this->window == window;
    restoreNativeTextInput();
    textInputMode = mode;
    if (!resumeNative) {
        textInputCursor = 0;
        textInputViewStart = 0;
        textInputInsertMode = true;
        pPressedKeysBuffer.clear();
    }
    textInputMeasure = std::move(measure);
    textInputFieldWidth = fieldWidth;
    inputType = type;

    this->max_input_string_len = max_string_len;
    this->window = window;

    if (window != nullptr) {
        window->keyboard_input_status = WINDOW_INPUT_IN_PROGRESS;
    }
    if (mode == TextInputMode::NATIVE_ASCII) {
        assert(type == TEXT_INPUT_TEXT);
        textInputPlatformWindow = ::window;
        previousPlatformTextInputActive = textInputPlatformWindow && textInputPlatformWindow->isTextInputActive();
        if (!textInputPlatformWindow ||
            (!previousPlatformTextInputActive && !textInputPlatformWindow->setTextInputActive(true))) {
            restoreNativeTextInput();
            inputType = TEXT_INPUT_NONE;
            if (window)
                window->keyboard_input_status = WINDOW_INPUT_NONE;
        }
    }
}

void Io::KeyboardInputHandler::restoreNativeTextInput() {
    if (textInputPlatformWindow) {
        if (textInputPlatformWindow->isTextInputActive() != previousPlatformTextInputActive)
            textInputPlatformWindow->setTextInputActive(previousPlatformTextInputActive);
        textInputPlatformWindow = nullptr;
    }
    textInputMeasure = {};
    textInputFieldWidth = 0;
}

bool Io::KeyboardInputHandler::UsesTextInputEvents() const {
    // Logical state only: synthetic controls run on their control thread and must not call SDL here.
    return textInputMode == TextInputMode::NATIVE_ASCII && inputType == TEXT_INPUT_TEXT &&
        window && window == pGUIWindow_CurrentMenu.get() && window->keyboard_input_status == WINDOW_INPUT_IN_PROGRESS;
}

void Io::KeyboardInputHandler::nativeTextEnd() {
    if (textInputMeasure && textInputFieldWidth > 0) {
        while (textInputViewStart < pPressedKeysBuffer.size() &&
               textInputMeasure(std::string_view(pPressedKeysBuffer).substr(textInputViewStart)) >= textInputFieldWidth)
            ++textInputViewStart;
    }
    textInputCursor = pPressedKeysBuffer.size();
}

void Io::KeyboardInputHandler::nativeTextLeftEdge() {
    if (textInputCursor == textInputViewStart && textInputViewStart)
        textInputViewStart -= std::min<size_t>(5, textInputViewStart);
}

bool Io::KeyboardInputHandler::processNativeTextKey(PlatformKey key) {
    switch (key) {
    case PlatformKey::KEY_HOME:
        textInputCursor = textInputViewStart = 0;
        break;
    case PlatformKey::KEY_END:
        nativeTextEnd();
        break;
    case PlatformKey::KEY_UP:
    case PlatformKey::KEY_LEFT:
        if (textInputCursor > textInputViewStart) {
            --textInputCursor;
            nativeTextLeftEdge();
        }
        break;
    case PlatformKey::KEY_DOWN:
    case PlatformKey::KEY_RIGHT:
        if (textInputCursor < pPressedKeysBuffer.size()) {
            ++textInputCursor;
            if (textInputMeasure && textInputFieldWidth > 0 &&
                textInputMeasure(std::string_view(pPressedKeysBuffer).substr(textInputViewStart,
                    textInputCursor - textInputViewStart + 1)) >= textInputFieldWidth)
                textInputViewStart = std::min(textInputCursor, textInputViewStart + 5);
        }
        break;
    case PlatformKey::KEY_BACKSPACE:
        if (textInputCursor > textInputViewStart)
            pPressedKeysBuffer.erase(--textInputCursor, 1);
        nativeTextLeftEdge();
        break;
    case PlatformKey::KEY_DELETE:
        if (textInputCursor < pPressedKeysBuffer.size())
            pPressedKeysBuffer.erase(textInputCursor, 1);
        break;
    case PlatformKey::KEY_INSERT:
        textInputInsertMode = !textInputInsertMode;
        break;
    case PlatformKey::KEY_RETURN:
        SetWindowInputStatus(WINDOW_INPUT_CONFIRMED);
        break;
    case PlatformKey::KEY_ESCAPE:
        SetWindowInputStatus(WINDOW_INPUT_NONE);
        break;
    default:
        break; // Printable characters arrive exclusively as committed platform text events.
    }
    return true;
}

void Io::KeyboardInputHandler::ProcessNativeTextInput(std::string_view text) {
    if (!UsesTextInputEvents())
        return;
    for (unsigned char byte : text) {
        if (byte < 32 || byte > 126)
            continue; // Pinned original MM8 default printable-byte table, not a Unicode editor.
        if (!textInputInsertMode && textInputCursor < pPressedKeysBuffer.size()) {
            pPressedKeysBuffer[textInputCursor++] = byte;
        } else if (max_input_string_len < 0 || pPressedKeysBuffer.size() < static_cast<size_t>(max_input_string_len)) {
            const bool overWidth = textInputMeasure && textInputFieldWidth > 0 &&
                textInputMeasure(std::string_view(pPressedKeysBuffer).substr(textInputViewStart)) +
                    textInputMeasure(std::string_view(reinterpret_cast<const char *>(&byte), 1)) >= textInputFieldWidth;
            pPressedKeysBuffer.insert(textInputCursor, 1, byte);
            ++textInputCursor;
            if (overWidth)
                nativeTextEnd(); // Native insertion scrolls the suffix and moves the caret to its end.
        }
    }
}

void Io::KeyboardInputHandler::EndTextInput() {
    restoreNativeTextInput();
    if (window != nullptr) {
        window->keyboard_input_status = WINDOW_INPUT_NONE;
        window = nullptr;
    }

    pPressedKeysBuffer.clear();
    inputType = TEXT_INPUT_NONE;
    textInputMode = TextInputMode::LEGACY;
    textInputCursor = textInputViewStart = 0;
    textInputInsertMode = true;
}

void Io::KeyboardInputHandler::EndTextInput(GUIWindow *window) {
    if (this->window == window)
        EndTextInput();
}

//----- (00459ED1) --------------------------------------------------------
void Io::KeyboardInputHandler::SetWindowInputStatus(WindowInputStatus status) {
    restoreNativeTextInput();
    inputType = TEXT_INPUT_NONE;
    if (window) {
        window->keyboard_input_status = status;
    }
}

//----- (00459F10) --------------------------------------------------------
bool Io::KeyboardInputHandler::ProcessTextInput(PlatformKey key, int c) {
    if (UsesTextInputEvents() && currently_selected_action_for_binding == INPUT_ACTION_INVALID)
        return processNativeTextKey(key);
    if (currently_selected_action_for_binding == INPUT_ACTION_INVALID) {
        if (inputType != TEXT_INPUT_TEXT && inputType != TEXT_INPUT_NUMBER) {
            return false;
        }

        if (key == PlatformKey::KEY_BACKSPACE) {
            if (!pPressedKeysBuffer.empty()) {
                pPressedKeysBuffer.pop_back();
            }
        } else if (key == PlatformKey::KEY_RETURN) {
            SetWindowInputStatus(WINDOW_INPUT_CONFIRMED);
        } else if (key == PlatformKey::KEY_ESCAPE) {
            SetWindowInputStatus(WINDOW_INPUT_NONE);
        } else if (key == PlatformKey::KEY_SPACE && pPressedKeysBuffer.size() < this->max_input_string_len) {
            if (inputType == TEXT_INPUT_TEXT) {
                pPressedKeysBuffer.push_back(' ');
            }
        } else if (key == PlatformKey::KEY_CHAR && pPressedKeysBuffer.size() < this->max_input_string_len) {
            if (inputType == TEXT_INPUT_TEXT) {
                pPressedKeysBuffer.push_back(c);
            } else if (inputType == TEXT_INPUT_NUMBER && isdigit(c)) {
                pPressedKeysBuffer.push_back(c);
            }
        }
    } else {
        if (key != PlatformKey::KEY_CHAR) {
            // we're setting key binding in options
            // pPressedKeysBuffer[uNumKeysPressed++] = c;
            // pPressedKeysBuffer[uNumKeysPressed] = 0;
            lastKeyPressed = key;
            SetWindowInputStatus(WINDOW_INPUT_CONFIRMED);
        }
    }
    return true;
}


const std::string &Io::KeyboardInputHandler::GetTextInput() const {
    return pPressedKeysBuffer;
}

void Io::KeyboardInputHandler::SetTextInput(std::string_view text) {
    if (textInputMode == TextInputMode::NATIVE_ASCII && pPressedKeysBuffer == text)
        return; // The same native edit widget retains caret, viewport and overwrite mode on refocus.
    pPressedKeysBuffer = text;
    if (textInputMode == TextInputMode::NATIVE_ASCII) {
        // The native setter leaves the bounded creation text at its beginning; End is a separate scroll action.
        textInputViewStart = 0;
        textInputCursor = pPressedKeysBuffer.size();
    }
}

bool Io::KeyboardInputHandler::IsRunKeyToggled() const {
    return controller->isKeyDownThisFrame(PlatformKey::KEY_SHIFT);
}

bool Io::KeyboardInputHandler::IsTurnStrafingToggled() const {
    return controller->isKeyDownThisFrame(PlatformKey::KEY_CONTROL) || mouse->_mouseLook == Io::Mouse::MouseLookState::Enabled;
}

bool Io::KeyboardInputHandler::IsStealingToggled() const {
    return controller->isKeyDownThisFrame(PlatformKey::KEY_CONTROL);
}

bool Io::KeyboardInputHandler::IsTakeAllToggled() const {
    return controller->isKeyDownThisFrame(PlatformKey::KEY_CONTROL);
}

bool Io::KeyboardInputHandler::IsAdventurerBackcycleToggled() const {
    return controller->isKeyDownThisFrame(PlatformKey::KEY_SHIFT);
}

bool Io::KeyboardInputHandler::IsSpellBackcycleToggled() const {
    return controller->isKeyDownThisFrame(PlatformKey::KEY_SHIFT);
}

bool Io::KeyboardInputHandler::IsCastOnClickToggled() const {
    return controller->isKeyDownThisFrame(PlatformKey::KEY_SHIFT);
}
