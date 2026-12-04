#include <array>
#include <cstdlib>
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Engine/Mods/MinotaurCleric.h"

#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/MM8/MM8RosterAdmission.h"
#include "GUI/UI/UIMainMenu.h"
#include "Engine/EngineGlobals.h"
#include "Utility/Exception.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Localization.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/MM6/MM6CreationRules.h"
#include "Engine/MM6/MM6CreationVitals.h"
#include "Engine/MM6/MM6Portraits.h"
#include "Engine/Party.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Random/Random.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/IconFrameTable.h"
#include "Engine/TurnEngine/TurnEngine.h"
#include "Engine/Spells/SpellEnumFunctions.h"
#include "Engine/Timer.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIFont.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/UI/MM6PartyCreationLayout.h"
#include "GUI/UI/MM8PartyCreation.h"
#include "GUI/UI/UIPartyCreation.h"
#include "GUI/UI/UIStatusBar.h"

#include "Io/Mouse.h"
#include "Io/KeyboardInputHandler.h"

#include "Media/Audio/AudioPlayer.h"

#include "Library/Logger/Logger.h"

#include "Utility/ScopeGuard.h"


static int selectableFaceCount() {
    if (engine->gameTitle() != GameTitle::MM6)
        return 20;
    return engine->resources()->hasMinotaurArt() ? mm6::kPortraitFaceCount : mm6::kNativePortraitFaceCount;
}

static int nextCreationFace(const Character &character, bool forward) {
    const int face = character.uCurrentFace;
    if (engine->gameTitle() == GameTitle::MM7 && minotaur::ready(GameTitle::MM7) && engine->resources()->hasMinotaurArt()) {
        if (forward) {
            if (face == 19) return 25;
            if (face == 25) return 26;
            if (face == 26) return 0;
        } else {
            if (face == 0) return 26;
            if (face == 26) return 25;
            if (face == 25) return 19;
        }
    }
    return (face + (forward ? 1 : selectableFaceCount() - 1)) % selectableFaceCount();
}

static int creationVoice(int face) {
    if (engine->gameTitle() == GameTitle::MM6)
        return mm6::portraitVoice(face);
    return minotaur::isMM7Face(face) ? face - 25 : face;
}

static const std::string &creationClassName(Class cls) {
    static const std::string minotaurLabel = "Min.Cleric";
    return cls == CLASS_MINOTAUR_CLERIC ? minotaurLabel : localization->className(cls);
}

GraphicsImage *ui_partycreation_top = nullptr;
GraphicsImage *ui_partycreation_sky_scroller = nullptr;

GraphicsImage *ui_partycreation_left = nullptr;
GraphicsImage *ui_partycreation_right = nullptr;
GraphicsImage *ui_partycreation_minus = nullptr;
GraphicsImage *ui_partycreation_plus = nullptr;
GraphicsImage *ui_partycreation_buttmake2 = nullptr;
GraphicsImage *ui_partycreation_buttmake = nullptr;

GraphicsImage *ui_partycreation_character_frame = nullptr;

std::array<GraphicsImage *, 10> ui_partycreation_class_icons;
std::array<GraphicsImage *, 27> ui_partycreation_portraits;

std::array<GraphicsImage *, 19> ui_partycreation_arrow_r;
std::array<GraphicsImage *, 19> ui_partycreation_arrow_l;


std::array<GUIButton*, 4> pCreationUI_BtnPressRight2;
std::array<GUIButton*, 4> pCreationUI_BtnPressLeft2;
std::array<GUIButton*, 4> pCreationUI_BtnPressLeft;
std::array<GUIButton*, 4> pCreationUI_BtnPressRight;

GUIButton* pPlayerCreationUI_BtnReset;
GUIButton* pPlayerCreationUI_BtnOK;
GUIButton* pPlayerCreationUI_BtnPlus;
GUIButton* pPlayerCreationUI_BtnMinus;



static Duration errorMessageExpireTime; // expiration time (anim timer) of error message

static const int ARROW_SPIN_PERIOD_MS = 475;

bool PartyCreationUI_LoopInternal();

bool PlayerCreation_Choose4Skills() {
    for (const auto& character : pParty->pCharacters) {
        int skills_count = 0;
        for (Skill i : allVisibleSkills()) {
            if (character.pActiveSkills[i])
                ++skills_count;
        }

        if (skills_count != 4) return false;
    }

    return true;
}

void CreateParty_EventLoop() {
    auto &pPlayer = pParty->pCharacters;
    while (engine->_messageQueue->haveMessages()) {
        UIMessageType msg;
        int param, param2;
        engine->_messageQueue->popMessage(&msg, &param, &param2);

        switch (msg) {
        case UIMSG_PlayerCreation_SelectAttribute:
        {
            pGUIWindow_CurrentMenu->pCurrentPosActiveItem =
                (pGUIWindow_CurrentMenu->pCurrentPosActiveItem -
                    pGUIWindow_CurrentMenu->pStartingPosActiveItem) %
                7 +
                pGUIWindow_CurrentMenu->pStartingPosActiveItem + 7 * param;
            uPlayerCreationUI_SelectedCharacter = param;
            pAudioPlayer->playUISound(SOUND_SelectingANewCharacter);
            break;
        }
        case UIMSG_PlayerCreation_VoicePrev:
        {
            const int voiceCount = engine->gameTitle() == GameTitle::MM6 ? mm6::kNativePortraitFaceCount : 20;
            Sex sex = pParty->pCharacters[param].GetSexByVoice();
            do {
                if (pParty->pCharacters[param].uVoiceID == 0) {
                    pParty->pCharacters[param].uVoiceID = voiceCount - 1;
                } else {
                    --pParty->pCharacters[param].uVoiceID;
                }
            } while (pParty->pCharacters[param].GetSexByVoice() != sex);
            auto pButton = pCreationUI_BtnPressLeft2[param];

            new OnButtonClick(pButton->rect.topLeft(), {0, 0}, pButton, std::string(), false);
            pAudioPlayer->playUISound(SOUND_SelectingANewCharacter);
            pAudioPlayer->stopVoiceSounds();
            pParty->pCharacters[param].playReaction(SPEECH_PICK_ME);
            break;
        }
        case UIMSG_PlayerCreation_VoiceNext:
        {
            const int voiceCount = engine->gameTitle() == GameTitle::MM6 ? mm6::kNativePortraitFaceCount : 20;
            Sex sex = pParty->pCharacters[param].GetSexByVoice();
            do {
                pParty->pCharacters[param].uVoiceID =
                    (pParty->pCharacters[param].uVoiceID + 1) % voiceCount;
            } while (pParty->pCharacters[param].GetSexByVoice() != sex);
            auto pButton = pCreationUI_BtnPressRight2[param];
            new OnButtonClick(pButton->rect.topLeft(), {0, 0}, pButton, std::string(), false);
            pAudioPlayer->playUISound(SOUND_SelectingANewCharacter);
            pAudioPlayer->stopVoiceSounds();
            pParty->pCharacters[param].playReaction(SPEECH_PICK_ME);
            break;
        }
        case UIMSG_PlayerCreation_FacePrev:
            // pPlayer = &pParty->pCharacters[pParam];
            pParty->pCharacters[param].uCurrentFace = nextCreationFace(pParty->pCharacters[param], false);
            pParty->pCharacters[param].uVoiceID = creationVoice(pParty->pCharacters[param].uCurrentFace);
            pParty->pCharacters[param].SetInitialStats();
            pParty->pCharacters[param].SetSexByVoice();
            pParty->pCharacters[param].RandomizeName();
            pGUIWindow_CurrentMenu->pCurrentPosActiveItem =
                (pGUIWindow_CurrentMenu->pCurrentPosActiveItem -
                    pGUIWindow_CurrentMenu->pStartingPosActiveItem) %
                7 +
                pGUIWindow_CurrentMenu->pStartingPosActiveItem + 7 * param;
            uPlayerCreationUI_SelectedCharacter = param;
            if (!pCreationUI_BtnPressLeft[param]->vTextures.empty())
                new OnButtonClick(pCreationUI_BtnPressLeft[param]->rect.topLeft(), {0, 0},
                    pCreationUI_BtnPressLeft[param], std::string(), false);
            pAudioPlayer->playUISound(SOUND_SelectingANewCharacter);
            pAudioPlayer->stopVoiceSounds();
            pParty->pCharacters[param].playReaction(SPEECH_PICK_ME);
            break;
        case UIMSG_PlayerCreation_FaceNext:
            // pPlayer = &pParty->pCharacters[pParam];
            int v20;
            v20 = nextCreationFace(pParty->pCharacters[param], true);
            pParty->pCharacters[param].uCurrentFace = v20;
            pParty->pCharacters[param].uVoiceID = creationVoice(v20);
            pParty->pCharacters[param].SetInitialStats();
            pParty->pCharacters[param].SetSexByVoice();
            pParty->pCharacters[param].RandomizeName();
            pGUIWindow_CurrentMenu->pCurrentPosActiveItem =
                (pGUIWindow_CurrentMenu->pCurrentPosActiveItem -
                    pGUIWindow_CurrentMenu->pStartingPosActiveItem) %
                7 +
                pGUIWindow_CurrentMenu->pStartingPosActiveItem + 7 * param;
            uPlayerCreationUI_SelectedCharacter = param;
            if (!pCreationUI_BtnPressRight[param]->vTextures.empty())
                new OnButtonClick(pCreationUI_BtnPressRight[param]->rect.topLeft(), {0, 0},
                    pCreationUI_BtnPressRight[param], std::string(), false);
            pAudioPlayer->playUISound(SOUND_SelectingANewCharacter);
            pAudioPlayer->stopVoiceSounds();
            pParty->pCharacters[param].playReaction(SPEECH_PICK_ME);
            break;
        case UIMSG_PlayerCreationClickPlus:
            new OnButtonClick(engine->gameTitle() == GameTitle::MM6 ? mm6::party_creation::kPlusPressed : Pointi(613, 393),
                              {0, 0}, pPlayerCreationUI_BtnPlus, std::string(), false);
            pPlayer[uPlayerCreationUI_SelectedCharacter].IncreaseAttribute(
                static_cast<Attribute>((pGUIWindow_CurrentMenu->pCurrentPosActiveItem - pGUIWindow_CurrentMenu->pStartingPosActiveItem) % 7));
            pAudioPlayer->playUISound(SOUND_ClickMinus);
            break;
        case UIMSG_PlayerCreationClickMinus:
            new OnButtonClick(engine->gameTitle() == GameTitle::MM6 ? mm6::party_creation::kMinusPressed : Pointi(523, 393),
                              {0, 0}, pPlayerCreationUI_BtnMinus, std::string(), false);
            pPlayer[uPlayerCreationUI_SelectedCharacter].DecreaseAttribute(
                static_cast<Attribute>((pGUIWindow_CurrentMenu->pCurrentPosActiveItem - pGUIWindow_CurrentMenu->pStartingPosActiveItem) % 7));
            pAudioPlayer->playUISound(SOUND_ClickPlus);
            break;
        case UIMSG_PlayerCreationSelectActiveSkill: {
            Skill skill = pPlayer[uPlayerCreationUI_SelectedCharacter].GetSkillIdxByOrder(param + 4);
            if (skill != SKILL_INVALID && pPlayer[uPlayerCreationUI_SelectedCharacter].GetSkillIdxByOrder(3) == SKILL_INVALID)
                pParty->pCharacters[uPlayerCreationUI_SelectedCharacter].pActiveSkills[skill] = CombinedSkillValue::novice();
            pAudioPlayer->playUISound(SOUND_ClickSkill);
            break;
        }
        case UIMSG_PlayerCreationSelectClass:
            if (engine->gameTitle() == GameTitle::MM6 && !mm6::isStartingClass(param))
                break;
            if (engine->gameTitle() == GameTitle::MM7 && param == std::to_underlying(CLASS_DRAGOON) &&
                !mm7::mods::dragoonClassEnabled(engine->gameTitle()))
                break;
            if ((engine->gameTitle() == GameTitle::MM6 && param >= 18 ||
                 engine->gameTitle() == GameTitle::MM7 && minotaur::isMM7Class(static_cast<Class>(param))) &&
                (!minotaur::ready(engine->gameTitle()) || !engine->resources()->hasMinotaurArt()))
                break;
            pPlayer[uPlayerCreationUI_SelectedCharacter].ChangeClass((Class)param);
            pAudioPlayer->playUISound(SOUND_SelectingANewCharacter);
            break;
        case UIMSG_PlayerCreationClickOK:
            new OnButtonClick(engine->gameTitle() == GameTitle::MM6 ? mm6::party_creation::kOkPressed : Pointi(580, 431),
                              {0, 0}, pPlayerCreationUI_BtnOK);
            if (CharacterCreation_GetUnspentAttributePointCount() || !PlayerCreation_Choose4Skills()) {
                errorMessageExpireTime = animTimer->time() + Duration::fromRealtimeSeconds(4); // show message for 4 seconds
            } else {
                uGameState = GAME_STATE_STARTING_NEW_GAME;
            }
            break;
        case UIMSG_PlayerCreationClickReset:
            new OnButtonClick({527, 431}, {0, 0}, pPlayerCreationUI_BtnReset);
            try {
                pParty->Reset();
            } catch (const Exception &error) {
                if (engine->gameTitle() != GameTitle::MM8)
                    throw;
                engine->_statusBar->setEvent("New Game unavailable: " + std::string(error.what()));
            }
            break;
        case UIMSG_PlayerCreationRemoveUpSkill:
        {
            int v4;
            v4 = pGUIWindow_CurrentMenu->pCurrentPosActiveItem - pGUIWindow_CurrentMenu->pStartingPosActiveItem;
            pGUIWindow_CurrentMenu->pCurrentPosActiveItem = v4 % 7 + pGUIWindow_CurrentMenu->pStartingPosActiveItem + 7 * param;
            if (pPlayer[param].GetSkillIdxByOrder(2) != SKILL_INVALID) {
                pParty->pCharacters[param].pActiveSkills[pPlayer[param].GetSkillIdxByOrder(2)] = CombinedSkillValue::none();
            }
            break;
        }
        case UIMSG_PlayerCreationRemoveDownSkill:
        {
            int v4;
            v4 = pGUIWindow_CurrentMenu->pCurrentPosActiveItem - pGUIWindow_CurrentMenu->pStartingPosActiveItem;
            pGUIWindow_CurrentMenu->pCurrentPosActiveItem = v4 % 7 + pGUIWindow_CurrentMenu->pStartingPosActiveItem + 7 * param;
            if (pPlayer[param].GetSkillIdxByOrder(3) != SKILL_INVALID)
                pParty->pCharacters[param].pActiveSkills[pPlayer[param].GetSkillIdxByOrder(3)] = CombinedSkillValue::none();
        } break;
        case UIMSG_PlayerCreationChangeName:
            pAudioPlayer->playUISound(SOUND_ClickSkill);
            uPlayerCreationUI_NameEditCharacter = param;
            keyboardInputHandler->StartTextInput(TEXT_INPUT_TEXT, 15, pGUIWindow_CurrentMenu.get());
            break;
        case UIMSG_Escape:
            if (!(engineFlags & ENGINE_ESCAPE_ENABLED)) break;
            if (GetCurrentMenuID() == MENU_MAIN ||
                GetCurrentMenuID() == MENU_MMT_MAIN_MENU ||
                GetCurrentMenuID() == MENU_CREATEPARTY ||
                GetCurrentMenuID() == MENU_NAMEPANELESC) {
                // if ( current_screen_type == SCREEN_VIDEO )
                // pVideoPlayer->FastForwardToFrame(pVideoPlayer->pResetflag);
                engine->_messageQueue->addMessageCurrentFrame(UIMSG_ChangeGameState,
                    0, 0);
            }
            break;
        case UIMSG_ChangeGameState:
            uGameState = GAME_FINISHED;
            break;
        default:
            break;
        }
    }
}

bool PartyCreationUI_Loop() {
    if (engine->gameTitle() == GameTitle::MM8) {
        try {
            mm8::validateLiveRecruitNewGame();
        } catch (const Exception &error) {
            GUIWindow_MainMenu::queueRefusal("New Game unavailable: " + std::string(error.what()) + ". Existing campaigns can still be loaded.");
            SetCurrentMenuID(MENU_MAIN);
            return false;
        }
    }
    pAudioPlayer->MusicStop();
    gameTimer->setPaused(true);

    // This call is here b/c otherwise Character::timeToRecovery will be overwritten in the main loop from the
    // turn-based queue if we're currently in turn-based combat.
    pTurnEngine->End(false);

    pParty->Reset();
    if (engine->gameTitle() != GameTitle::MM8)
        pParty->createDefaultParty();

    pNPCStats->pNPCData = pNPCStats->pOriginalNPCData;
    pNPCStats->pGroups = pNPCStats->pOriginalGroups;
    if (engine->gameTitle() == GameTitle::MM7)
        pNPCStats->pNPCData[3].flags |= NPC_HIRED; // Lady Margaret. MM6's NPC 3 is Frank Fairchild in the Town Hall.
    if (engine->gameTitle() == GameTitle::MM6)
        pNPCStats->pAdditionalNPC.fill(NPCData()); // Street NPC generation keeps each slot's news topic, as MM6's 0x469210 does.

    // Native MM8 creation artwork and controls share one canvas, including with unfiltered/high-resolution video.
    const bool nativeCanvas = engine->gameTitle() == GameTitle::MM8;
    const auto previousCanvas = nativeCanvas ? render->setRenderDimensionsOverride(Sizei(640, 480)) : std::nullopt;
    ScopeGuard restoreCanvas([&] {
        if (nativeCanvas)
            render->setRenderDimensionsOverride(previousCanvas);
    });
    if (nativeCanvas)
        pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_MM8PartyCreation>();
    else
        pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_PartyCreation>();
    return !PartyCreationUI_LoopInternal();
}

//----- (00495B39) --------------------------------------------------------
// void PlayerCreationUI_Draw()
void GUIWindow_PartyCreation::Update() {
    int pTextCenter;                // eax@3
    int pX;                         // ecx@7
    GUIButton *uPosActiveItem;      // edi@12
    int v17;                        // eax@33
    Color pStatColor;        // eax@44
    Skill pSkillsType;  // eax@44
    Class uClassType;   // edi@53
    Color pColorText;                 // eax@53
    Skill pSkillId;     // edi@72
    size_t pLenText;                // eax@72
    signed int v104;                // ecx@72
    signed int pBonusNum;           // edi@82
    std::string pText;                // [sp+10h] [bp-160h]@14
    int v126;                       // [sp+148h] [bp-28h]@25
    int pIntervalY;                 // [sp+150h] [bp-20h]@14
    int pX_Numbers;                 // [sp+154h] [bp-1Ch]@18
    int uX;                         // [sp+160h] [bp-10h]@18
    int pIntervalX;
    int pCorrective;

    const bool isMM6 = engine->gameTitle() == GameTitle::MM6;

    // move sky
    render->BeginScene2D();
    render->DrawQuad2D(main_menu_background, {0, isMM6 ? mm6::party_creation::kBackgroundY : 0});
    int sky_slider_anim_timer = static_cast<int>(std::fmod(animTimer->time().realtimeMillisecondsFloat() * 640.0 / 20, 640.0));
    render->DrawQuad2D(ui_partycreation_sky_scroller, {sky_slider_anim_timer, 2});
    render->DrawQuad2D(ui_partycreation_sky_scroller, {sky_slider_anim_timer - 640, 2});
    render->DrawQuad2D(ui_partycreation_top, {0, 0});

    uPlayerCreationUI_SelectedCharacter = (pGUIWindow_CurrentMenu->pCurrentPosActiveItem - pGUIWindow_CurrentMenu->pStartingPosActiveItem) / 7;
    switch (uPlayerCreationUI_SelectedCharacter) {
        case 0:
            pX = 12;
            break;
        case 1:
            pX = 171;
            break;
        case 2:
            pX = 329;
            break;
        case 3:
            pX = 488;
            break;
        default:
            assert(false);
            pX = 0;
            break;
    }

    pTextCenter = ui_partycreation_font->AlignText_Center(
        640, localization->str(LSTR_C_R_E_A_T_E_P_A_R_T_Y));
    DrawText(ui_partycreation_font.get(), {pTextCenter + 1, 0}, colorTable.White,
        localization->str(LSTR_C_R_E_A_T_E_P_A_R_T_Y), pGUIWindow_CurrentMenu->frameRect);

    for (int i = 0; i < 4; ++i) {
        GraphicsImage *original = ui_partycreation_portraits[pParty->pCharacters[i].uCurrentFace];
        Pointi position(17 + 159 * i, 35);
        if (GraphicsImage *custom = assets->getCustomPortrait(i, PORTRAIT_NORMAL, CONDITION_GOOD))
            render->DrawQuad2D(custom, Recti(Pointi(), custom->size()), Recti(position, original->size()));
        else
            render->DrawQuad2D(original, position);
    }

    // arrows
    render->DrawQuad2D(ui_partycreation_character_frame, {pX, 29});
    uPosActiveItem = pGUIWindow_CurrentMenu->GetControl(pGUIWindow_CurrentMenu->pCurrentPosActiveItem);
    // cycle arrows backwards
    int arrowAnimTextureNum = ui_partycreation_arrow_l.size() - 1 - (animTimer->time().realtimeMilliseconds() % ARROW_SPIN_PERIOD_MS) / (ARROW_SPIN_PERIOD_MS / ui_partycreation_arrow_l.size());
    if (isMM6) {
        render->DrawQuad2D(ui_partycreation_arrow_l[arrowAnimTextureNum],
                           {uPosActiveItem->rect.x - mm6::party_creation::kFocusArrowLeftGap, uPosActiveItem->rect.y});
        render->DrawQuad2D(ui_partycreation_arrow_r[arrowAnimTextureNum],
                           {uPosActiveItem->rect.x + uPosActiveItem->rect.w - mm6::party_creation::kFocusArrowRightGap,
                            uPosActiveItem->rect.y});
    } else {
        render->DrawQuad2D(ui_partycreation_arrow_l[arrowAnimTextureNum], {uPosActiveItem->rect.x + uPosActiveItem->rect.w - 4, uPosActiveItem->rect.y});
        render->DrawQuad2D(ui_partycreation_arrow_r[arrowAnimTextureNum], {uPosActiveItem->rect.x - 12, uPosActiveItem->rect.y});
    }

    pText = localization->str(LSTR_SKILLS);
    for (int i = pText.size() - 1; i >= 0; i--)
        pText[i] = toupper(pText[i]); // TODO(captainurist): #unicode this won't work with a Russian localization.

    pIntervalX = 18;
    pIntervalY = assets->pFontCreate->GetHeight() - 2;
    uX = 32;
    pX_Numbers = 640 - 147;  // 493;

    for (int i = 0; i < 4; ++i) {
        const Pointi classNamePos = isMM6 ? mm6::party_creation::kClassName + Pointi(159 * i, 0) : Pointi(pIntervalX + 73, 100);
        DrawText(assets->pFontCreate.get(), classNamePos, colorTable.White,
            localization->expand(creationClassName(pParty->pCharacters[i].classType)), pGUIWindow_CurrentMenu->frameRect);
        GraphicsImage *classIcon = minotaur::isMM7Class(pParty->pCharacters[i].classType) ? ui_partycreation_class_icons[6] :
            ui_partycreation_class_icons[std::to_underlying(pParty->pCharacters[i].classType) /
            (engine->gameTitle() == GameTitle::MM6 ? mm6::kClassTiers : 4)];
        if (!isMM6 && pParty->pCharacters[i].classType == CLASS_DRAGOON)
            render->DrawQuad2D(classIcon, Recti(Pointi(), classIcon->size()), Recti(Pointi(pIntervalX + 77, 50), Sizei(48, 48)));
        else
            render->DrawQuad2D(classIcon, {pIntervalX + 77, 50});

        if (pGUIWindow_CurrentMenu->keyboard_input_status != WINDOW_INPUT_NONE && uPlayerCreationUI_NameEditCharacter == i) {
            switch (pGUIWindow_CurrentMenu->keyboard_input_status) {
            case WINDOW_INPUT_IN_PROGRESS:  // press name panel
                v17 = pGUIWindow_CurrentMenu->DrawTextInRect(assets->pFontCreate.get(), {159 * uPlayerCreationUI_NameEditCharacter + 18, 124}, colorTable.White,
                    keyboardInputHandler->GetTextInput(), 120, 1);
                DrawFlashingInputCursor(159 * uPlayerCreationUI_NameEditCharacter + v17 + 20, 124, assets->pFontCreate.get(), pGUIWindow_CurrentMenu->frameRect);
                break;
            case WINDOW_INPUT_CONFIRMED:  // press enter
                pGUIWindow_CurrentMenu->keyboard_input_status = WINDOW_INPUT_NONE;
                v126 = 0;
                for (int j = 0; j < keyboardInputHandler->GetTextInput().size(); ++j) {  // edit name
                    if (keyboardInputHandler->GetTextInput()[j] == ' ')
                        ++v126;
                }
                if (keyboardInputHandler->GetTextInput().size() > 0 && v126 != keyboardInputHandler->GetTextInput().size())
                    pParty->pCharacters[i].name = keyboardInputHandler->GetTextInput();
                pGUIWindow_CurrentMenu->DrawTextInRect(assets->pFontCreate.get(), {pIntervalX, 124}, colorTable.White, pParty->pCharacters[i].name, 130, 0);
                break;
            default:
                break;
            }
        } else {
            pGUIWindow_CurrentMenu->DrawTextInRect(assets->pFontCreate.get(), {pIntervalX, 124}, colorTable.White, pParty->pCharacters[i].name, 130, 0);
        }

        if (!isMM6) { // MM6 has no races.
            std::string pRaceName = pParty->pCharacters[i].GetRaceName();
            pGUIWindow_CurrentMenu->DrawTextInRect(assets->pFontCreate.get(), {pIntervalX + 72, pIntervalY + 12}, colorTable.White, pRaceName, 130, 0);
        }

        pTextCenter = assets->pFontCreate->AlignText_Center(150, pText);
        DrawText(assets->pFontCreate.get(), {pTextCenter + uX - 24, isMM6 ? mm6::party_creation::kSkillsHeadingY : 291},
                 colorTable.Tacha, pText, pGUIWindow_CurrentMenu->frameRect);  // Skills

        int posY = isMM6 ? mm6::party_creation::kStatY : 169;

        auto str1 = fmt::format("{}\r{:03}{}", localization->str(LSTR_MIGHT), pX_Numbers, pParty->pCharacters[i].GetActualMight());
        pStatColor = pParty->pCharacters[i].GetStatColor(ATTRIBUTE_MIGHT);
        DrawText(assets->pFontCreate.get(), {uX, posY}, pStatColor, str1, pGUIWindow_CurrentMenu->frameRect);

        auto str2 = fmt::format("{}\r{:03}{}", localization->str(LSTR_INTELLECT), pX_Numbers, pParty->pCharacters[i].GetActualIntelligence());
        pStatColor = pParty->pCharacters[i].GetStatColor(ATTRIBUTE_INTELLIGENCE);
        DrawText(assets->pFontCreate.get(), {uX, pIntervalY + posY}, pStatColor, str2, pGUIWindow_CurrentMenu->frameRect);
        auto str3 = fmt::format("{}\r{:03}{}", localization->str(LSTR_PERSONALITY), pX_Numbers, pParty->pCharacters[i].GetActualPersonality());
        pStatColor = pParty->pCharacters[i].GetStatColor(ATTRIBUTE_PERSONALITY);
        DrawText(assets->pFontCreate.get(), {uX, 2 * pIntervalY + posY}, pStatColor, str3, pGUIWindow_CurrentMenu->frameRect);

        auto str4 = fmt::format("{}\r{:03}{}", localization->str(LSTR_ENDURANCE), pX_Numbers, pParty->pCharacters[i].GetActualEndurance());
        pStatColor = pParty->pCharacters[i].GetStatColor(ATTRIBUTE_ENDURANCE);
        DrawText(assets->pFontCreate.get(), {uX, 3 * pIntervalY + posY}, pStatColor, str4, pGUIWindow_CurrentMenu->frameRect);
        auto str5 = fmt::format("{}\r{:03}{}", localization->str(LSTR_ACCURACY), pX_Numbers, pParty->pCharacters[i].GetActualAccuracy());
        pStatColor = pParty->pCharacters[i].GetStatColor(ATTRIBUTE_ACCURACY);
        DrawText(assets->pFontCreate.get(), {uX, 4 * pIntervalY + posY}, pStatColor, str5, pGUIWindow_CurrentMenu->frameRect);

        auto str6 = fmt::format("{}\r{:03}{}", localization->str(LSTR_SPEED), pX_Numbers, pParty->pCharacters[i].GetActualSpeed());
        pStatColor = pParty->pCharacters[i].GetStatColor(ATTRIBUTE_SPEED);
        DrawText(assets->pFontCreate.get(), {uX, 5 * pIntervalY + posY}, pStatColor, str6, pGUIWindow_CurrentMenu->frameRect);
        auto str7 = fmt::format("{}\r{:03}{}", localization->str(LSTR_LUCK), pX_Numbers, pParty->pCharacters[i].GetActualLuck());
        pStatColor = pParty->pCharacters[i].GetStatColor(ATTRIBUTE_LUCK);
        DrawText(assets->pFontCreate.get(), {uX, 6 * pIntervalY + posY}, pStatColor, str7, pGUIWindow_CurrentMenu->frameRect);

        posY = isMM6 ? mm6::party_creation::kSkillY : 311;

        pSkillsType = pParty->pCharacters[i].GetSkillIdxByOrder(0);
        pTextCenter = assets->pFontCreate->AlignText_Center(150, localization->skillName(pSkillsType));
        auto str8 = fmt::format("\t{:03}{}", pTextCenter, localization->skillName(pSkillsType));
        DrawText(assets->pFontCreate.get(), {uX - 24, posY}, colorTable.White, str8, pGUIWindow_CurrentMenu->frameRect);

        pSkillsType = pParty->pCharacters[i].GetSkillIdxByOrder(1);
        pTextCenter = assets->pFontCreate->AlignText_Center(150, localization->skillName(pSkillsType));
        auto str9 = fmt::format("\t{:03}{}", pTextCenter, localization->skillName(pSkillsType));
        DrawText(assets->pFontCreate.get(), {uX - 24, pIntervalY + posY}, colorTable.White, str9, pGUIWindow_CurrentMenu->frameRect);

        pSkillsType = pParty->pCharacters[i].GetSkillIdxByOrder(2);
        pTextCenter = assets->pFontCreate->AlignText_Center(150, localization->skillName(pSkillsType));
        auto str10 = fmt::format("\t{:03}{}", pTextCenter, localization->skillName(pSkillsType));
        pColorText = colorTable.Green;
        if (pSkillsType == SKILL_INVALID)
            pColorText = colorTable.Aqua;
        DrawText(assets->pFontCreate.get(), {uX - 24, 2 * pIntervalY + posY}, pColorText, str10, pGUIWindow_CurrentMenu->frameRect);

        pSkillsType = pParty->pCharacters[i].GetSkillIdxByOrder(3);
        pTextCenter = assets->pFontCreate->AlignText_Center(150, localization->skillName(pSkillsType));
        auto str11 = fmt::format("\t{:03}{}", pTextCenter, localization->skillName(pSkillsType));
        pColorText = colorTable.Green;
        if (pSkillsType == SKILL_INVALID)
            pColorText = colorTable.Aqua;
        DrawText(assets->pFontCreate.get(), {uX - 24, 3 * pIntervalY + posY}, pColorText, str11, pGUIWindow_CurrentMenu->frameRect);

        pIntervalX += 159;
        pX_Numbers -= 158;
        uX += 158;
    }

    pText = localization->str(LSTR_CLASS);
    for (int i = pText.size() - 1; i >= 0; i--)
        pText[i] = toupper(pText[i]); // TODO(captainurist): #unicode this won't work for Russian localization.

    uClassType = pParty->pCharacters[uPlayerCreationUI_SelectedCharacter].classType;
    pTextCenter = assets->pFontCreate->AlignText_Center(193, pText);
    const Pointi classHeading = isMM6 ? mm6::party_creation::kClassHeading : Pointi(324, 395);
    DrawText(assets->pFontCreate.get(), classHeading + Pointi(pTextCenter, 0), colorTable.Tacha, pText, pGUIWindow_CurrentMenu->frameRect);  // Classes

    if (isMM6) {
        namespace layout = mm6::party_creation;
        constexpr std::array<int, 6> baseClasses = {0, 3, 6, 9, 12, 15};
        for (std::size_t i = 0; i < baseClasses.size(); ++i) {
            const Class classId = static_cast<Class>(baseClasses[i]);
            const std::string &name = localization->className(classId);
            const int x = layout::kClassColumnX[i / 3];
            const int y = layout::kListY + (i % 3) * (minotaur::ready(GameTitle::MM6) ? 14 : pIntervalY);
            pColorText = uClassType == classId ? colorTable.Aqua : colorTable.White;
            pTextCenter = assets->pFontCreate->AlignText_Center(layout::kClassColumnWidth, name);
            DrawText(assets->pFontCreate.get(), {pTextCenter + x, y}, pColorText, name, pGUIWindow_CurrentMenu->frameRect);
        }
        if (minotaur::ready(GameTitle::MM6) && engine->resources()->hasMinotaurArt()) {
            const std::string &name = localization->className(static_cast<Class>(18));
            DrawText(assets->pFontCreate.get(), {layout::kClassColumnX[0], layout::kListY + 3 * 14},
                     uClassType == static_cast<Class>(18) ? colorTable.Aqua : colorTable.White,
                     name, pGUIWindow_CurrentMenu->frameRect);
        }
    } else {
        if (!mm7::mods::dragoonClassEnabled(engine->gameTitle()) && !minotaur::ready(engine->gameTitle())) {
        pColorText = colorTable.Aqua;
        if (uClassType != CLASS_KNIGHT)
            pColorText = colorTable.White;
        pTextCenter = assets->pFontCreate->AlignText_Center(65, localization->className(CLASS_KNIGHT));
        DrawText(assets->pFontCreate.get(), {pTextCenter + 323, 417}, pColorText, localization->className(CLASS_KNIGHT), pGUIWindow_CurrentMenu->frameRect);

        pColorText = colorTable.Aqua;
        if (uClassType != CLASS_PALADIN)
            pColorText = colorTable.White;
        pTextCenter =
            assets->pFontCreate->AlignText_Center(65, localization->className(CLASS_PALADIN));
        DrawText(assets->pFontCreate.get(), {pTextCenter + 323, pIntervalY + 417}, pColorText, localization->className(CLASS_PALADIN), pGUIWindow_CurrentMenu->frameRect);

        pColorText = colorTable.Aqua;
        if (uClassType != CLASS_RANGER)
            pColorText = colorTable.White;
        pTextCenter =
            assets->pFontCreate->AlignText_Center(65, localization->className(CLASS_RANGER));
        DrawText(assets->pFontCreate.get(), {pTextCenter + 323, 2 * pIntervalY + 417}, pColorText, localization->className(CLASS_RANGER), pGUIWindow_CurrentMenu->frameRect);

        pColorText = colorTable.Aqua;
        if (uClassType != CLASS_CLERIC)
            pColorText = colorTable.White;
        pTextCenter =
            assets->pFontCreate->AlignText_Center(65, localization->className(CLASS_CLERIC));
        DrawText(assets->pFontCreate.get(), {pTextCenter + 388, 417}, pColorText, localization->className(CLASS_CLERIC), pGUIWindow_CurrentMenu->frameRect);

        pColorText = colorTable.Aqua;
        if (uClassType != CLASS_DRUID)
            pColorText = colorTable.White;
        pTextCenter =
            assets->pFontCreate->AlignText_Center(65, localization->className(CLASS_DRUID));
        DrawText(assets->pFontCreate.get(), {pTextCenter + 388, pIntervalY + 417}, pColorText, localization->className(CLASS_DRUID), pGUIWindow_CurrentMenu->frameRect);

        pColorText = colorTable.Aqua;
        if (uClassType != CLASS_SORCERER)
            pColorText = colorTable.White;
        pTextCenter =
            assets->pFontCreate->AlignText_Center(65, localization->className(CLASS_SORCERER));
        DrawText(assets->pFontCreate.get(), {pTextCenter + 388, 2 * pIntervalY + 417}, pColorText, localization->className(CLASS_SORCERER), pGUIWindow_CurrentMenu->frameRect);

        pColorText = colorTable.Aqua;
        if (uClassType != CLASS_ARCHER)
            pColorText = colorTable.White;
        pTextCenter =
            assets->pFontCreate->AlignText_Center(65, localization->className(CLASS_ARCHER));
        DrawText(assets->pFontCreate.get(), {pTextCenter + 453, 417}, pColorText, localization->className(CLASS_ARCHER), pGUIWindow_CurrentMenu->frameRect);

        pColorText = colorTable.Aqua;
        if (uClassType != CLASS_MONK)
            pColorText = colorTable.White;
        pTextCenter =
            assets->pFontCreate->AlignText_Center(65, localization->className(CLASS_MONK));
        DrawText(assets->pFontCreate.get(), {pTextCenter + 453, pIntervalY + 417}, pColorText, localization->className(CLASS_MONK), pGUIWindow_CurrentMenu->frameRect);

        pColorText = colorTable.Aqua;
        if (uClassType != CLASS_THIEF)
            pColorText = colorTable.White;
        pTextCenter = assets->pFontCreate->AlignText_Center(65, localization->className(CLASS_THIEF));
        DrawText(assets->pFontCreate.get(), {pTextCenter + 453, 2 * pIntervalY + 417}, pColorText, localization->className(CLASS_THIEF), pGUIWindow_CurrentMenu->frameRect);

        } else {
            // The vanilla layout is a 3x3 grid that consumes the whole class panel.
            // Keep its column widths, but compact the lines to make a fourth row for
            // Dragoon rather than drawing over the adjacent bonus controls.
            std::vector<Class> classes = {CLASS_KNIGHT, CLASS_PALADIN, CLASS_RANGER};
            if (mm7::mods::dragoonClassEnabled(engine->gameTitle()))
                classes.push_back(CLASS_DRAGOON);
            classes.insert(classes.end(), {CLASS_CLERIC, CLASS_DRUID, CLASS_SORCERER});
            if (minotaur::ready(engine->gameTitle()) && engine->resources()->hasMinotaurArt())
                classes.push_back(CLASS_MINOTAUR_CLERIC);
            classes.insert(classes.end(), {CLASS_ARCHER, CLASS_MONK, CLASS_THIEF});
            constexpr int classX = 323;
            constexpr int classY = 413;
            const int classLineHeight = pIntervalY;
            for (std::size_t i = 0; i < classes.size(); ++i) {
                const Class classId = classes[i];
                const int x = classX + 65 * static_cast<int>(i / 4);
                const int y = classY + classLineHeight * static_cast<int>(i % 4);
                pColorText = uClassType == classId ? colorTable.Aqua : colorTable.White;
                pTextCenter = assets->pFontCreate->AlignText_Center(65, creationClassName(classId));
                DrawText(assets->pFontCreate.get(), {pTextCenter + x, y}, pColorText,
                         creationClassName(classId), pGUIWindow_CurrentMenu->frameRect);
            }
        }
    }

    pTextCenter = assets->pFontCreate->AlignText_Center(
        236, localization->str(LSTR_AVAILABLE_SKILLS));
    const Pointi availableSkillsHeading = isMM6 ? mm6::party_creation::kAvailableSkillsHeading : Pointi(37, 395);
    DrawText(assets->pFontCreate.get(), availableSkillsHeading + Pointi(pTextCenter, 0), colorTable.Tacha,
             localization->str(LSTR_AVAILABLE_SKILLS), pGUIWindow_CurrentMenu->frameRect);
    for (int i = 0; isMM6 && i < 9; ++i) {
        namespace layout = mm6::party_creation;
        pSkillId = pParty->pCharacters[uPlayerCreationUI_SelectedCharacter].GetSkillIdxByOrder(i + 4);
        pText = localization->skillName(pSkillId);
        pText = pText.substr(0, pText.find(' ')); // MM6 shows only the first word.
        pColorText = pParty->pCharacters[uPlayerCreationUI_SelectedCharacter].pActiveSkills[pSkillId] ? colorTable.Aqua : colorTable.White;
        pTextCenter = assets->pFontCreate->AlignText_Center(layout::kAvailableSkillsColumnWidth, pText);
        DrawText(assets->pFontCreate.get(),
                 {layout::kAvailableSkillsX + layout::kAvailableSkillsColumnWidth * (i / 3) + pTextCenter, layout::kListY + pIntervalY * (i % 3)},
                 pColorText, pText, pGUIWindow_CurrentMenu->frameRect);
    }
    for (int i = 0; !isMM6 && i < 9; ++i) {
        pSkillId = pParty->pCharacters[uPlayerCreationUI_SelectedCharacter].GetSkillIdxByOrder(i + 4);
        if (pSkillId == SKILL_INVALID)
            continue;
        pText = localization->skillName(pSkillId);
        // trim skills that are too long
        if (pText.size() > 13)
            pText.resize(12);
        if (pText == "Body Building")
            pText = "Body Build";
        if (pText.starts_with(' '))
            pText.clear();

        pCorrective = -10;             // -5
        //if ((signed int)pLenText < 8)  // if ( (signed int)v124 > 2 )
        //    pCorrective = 0;
        pColorText = colorTable.Aqua;
        if (!pParty->pCharacters[uPlayerCreationUI_SelectedCharacter].pActiveSkills[pSkillId])
            pColorText = colorTable.White;

        pTextCenter = assets->pFontCreate->AlignText_Center(100, pText);
        DrawText(assets->pFontCreate.get(), {100 * (i / 3) + pTextCenter + pCorrective + 17, pIntervalY * (i % 3) + 417}, pColorText, pText, pGUIWindow_CurrentMenu->frameRect);
    }

    pTextCenter = assets->pFontCreate->AlignText_Center(
                0x5C, localization->str(LSTR_BONUS_1));
        DrawText(assets->pFontCreate.get(), (isMM6 ? mm6::party_creation::kBonusHeading : Pointi(533, 394)) + Pointi(pTextCenter, 0),
                 colorTable.Tacha, localization->str(LSTR_BONUS_1), pGUIWindow_CurrentMenu->frameRect);

    // force draw so overlays dont get muddled
    render->DrawTwodVerts();
    render->EndTextNew();

    pBonusNum = CharacterCreation_GetUnspentAttributePointCount();

    auto unspent_attribute_bonus_label = fmt::format("{}", pBonusNum);
    pTextCenter = assets->pFontCreate->AlignText_Center(84, unspent_attribute_bonus_label);
    DrawText(assets->pFontCreate.get(), (isMM6 ? mm6::party_creation::kBonusValue : Pointi(530, 410)) + Pointi(pTextCenter, 0),
             colorTable.White, unspent_attribute_bonus_label, pGUIWindow_CurrentMenu->frameRect);

    if (errorMessageExpireTime > animTimer->time()) {
        auto& sHint = pBonusNum < 0 ? localization->str(LSTR_YOU_CANT_SPEND_MORE_THAN_50_POINTS) : localization->str(LSTR_CREATE_PARTY_CANNOT_BE_COMPLETED_UNLESS);
        Recti popupRect(170, 140, 300, 100);
        DrawMessageBox(popupRect, sHint);
    }

    // force draw so overlays dont get muddled
    render->DrawTwodVerts();
    render->EndTextNew();
}

//----- (0049695A) --------------------------------------------------------
GUIWindow_PartyCreation::GUIWindow_PartyCreation() :
    GUIWindow(WINDOW_PARTY_CREATION, {0, 0}, render->GetRenderDimensions()) {
    engine->_messageQueue->clear();
    errorMessageExpireTime = Duration(); // Clear any lingering error popup from previous session.

    main_menu_background = assets->getIcon("makeme.pcx");

    current_screen_type = SCREEN_PARTY_CREATION;
    uPlayerCreationUI_SelectedCharacter = 0;
    int v0 = assets->pFontCreate->GetHeight() - 2;

    if (engine->gameTitle() == GameTitle::MM6) {
        constexpr std::array<std::string_view, 6> classIcons = {
            "ic_knig", "ic_cler", "ic_sorc", "ic_palad", "ic_arch", "ic_druid"};
        for (std::size_t i = 0; i < classIcons.size(); ++i)
            ui_partycreation_class_icons[i] = assets->getIcon(classIcons[i]);
    } else {
        ui_partycreation_class_icons[0] = assets->getIcon("IC_KNIGHT");
        ui_partycreation_class_icons[1] = assets->getIcon("IC_THIEF");
        ui_partycreation_class_icons[2] = assets->getIcon("IC_MONK");
        ui_partycreation_class_icons[3] = assets->getIcon("IC_PALAD");
        ui_partycreation_class_icons[4] = assets->getIcon("IC_ARCH");
        ui_partycreation_class_icons[5] = assets->getIcon("IC_RANGER");
        ui_partycreation_class_icons[6] = assets->getIcon("IC_CLER");
        ui_partycreation_class_icons[7] = assets->getIcon("IC_DRUID");
        ui_partycreation_class_icons[8] = assets->getIcon("IC_SORC");
        // Retain a vanilla fallback when the private asset was not staged.
        ui_partycreation_class_icons[9] = assets->getDragoonClassIcon();
        if (!ui_partycreation_class_icons[9])
            ui_partycreation_class_icons[9] = assets->getIcon("IC_KNIGHT");
    }

    if (engine->gameTitle() == GameTitle::MM6)
        ui_partycreation_class_icons[6] = ui_partycreation_class_icons[1];

    ui_partycreation_top = assets->getIcon("MAKETOP");
    ui_partycreation_sky_scroller = assets->getIcon("MAKESKY");

    ui_partycreation_character_frame = engine->gameTitle() == GameTitle::MM6 ?
        assets->getMM6SelectionFrame() : assets->getIcon("aframe1");

    const bool isMM6 = engine->gameTitle() == GameTitle::MM6;
    const int portraitCount = isMM6 ?
        (engine->resources()->hasMinotaurArt() ? mm6::kPortraitFaceCount : mm6::kNativePortraitFaceCount) : 22;
    for (int uX = 0; uX < portraitCount; ++uX) {
        const std::string stem = isMM6 ? *mm6::portraitStem(uX) : pPlayerPortraitsNames[uX];
        ui_partycreation_portraits[uX] = assets->getIcon(fmt::format("{}01", stem));
    }

    if (!isMM6 && minotaur::ready(GameTitle::MM7) && engine->resources()->hasMinotaurArt()) {
        for (int face = 25; face < 27; ++face)
            ui_partycreation_portraits[face] = assets->getIcon(fmt::format("{}01", pPlayerPortraitsNames[face]));
    }

    ui_partycreation_minus = assets->getIcon(isMM6 ? "makeminu" : "buttminu");
    ui_partycreation_plus = assets->getIcon(isMM6 ? "makeplus" : "buttplus");
    ui_partycreation_right = assets->getIcon("presrigh");
    ui_partycreation_left = assets->getIcon("presleft");

    // sprites number go from (1 to 19)
    assert(ui_partycreation_arrow_l.size() == 19);
    assert(ui_partycreation_arrow_r.size() == 19);
    for (int i = 0; i < ui_partycreation_arrow_l.size(); ++i) {
        ui_partycreation_arrow_l[i] = assets->getIcon(fmt::format("arrowl{}", i + 1));
        ui_partycreation_arrow_r[i] = assets->getIcon(fmt::format("arrowr{}", i + 1));
    }

    int uX = 8;
    for (int characterIndex = 0; characterIndex < 4; characterIndex++) {
        CreateButton({uX, 120}, {145, 25}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreationChangeName, characterIndex);
        uX += 158;
    }

    if (isMM6) {
        namespace layout = mm6::party_creation;
        for (int i = 0; i < 4; ++i)
            pCreationUI_BtnPressLeft[i] = CreateButton({layout::kFacePrevX[i], layout::kFaceButtonY}, layout::kFaceButtonSize,
                                                       BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreation_FacePrev, i);
        for (int i = 0; i < 4; ++i)
            pCreationUI_BtnPressRight[i] = CreateButton({layout::kFaceNextX[i], layout::kFaceButtonY}, layout::kFaceButtonSize,
                                                        BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreation_FaceNext, i);
    } else {
        pCreationUI_BtnPressLeft[0] = CreateButton({10, 32}, {11, 13}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreation_FacePrev, 0, INPUT_ACTION_INVALID, "", {ui_partycreation_left});
        pCreationUI_BtnPressLeft[1] = CreateButton({169, 32}, {11, 13}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreation_FacePrev, 1, INPUT_ACTION_INVALID, "", {ui_partycreation_left});
        pCreationUI_BtnPressLeft[2] = CreateButton({327, 32}, {11, 13}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreation_FacePrev, 2, INPUT_ACTION_INVALID, "", {ui_partycreation_left});
        pCreationUI_BtnPressLeft[3] = CreateButton({486, 32}, {11, 13}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreation_FacePrev, 3, INPUT_ACTION_INVALID, "", {ui_partycreation_left});

        pCreationUI_BtnPressRight[0] = CreateButton({74, 32}, {11, 13}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreation_FaceNext, 0, INPUT_ACTION_INVALID, "", {ui_partycreation_right});
        pCreationUI_BtnPressRight[1] = CreateButton({233, 32}, {11, 13}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreation_FaceNext, 1, INPUT_ACTION_INVALID, "", {ui_partycreation_right});
        pCreationUI_BtnPressRight[2] = CreateButton({391, 32}, {11, 13}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreation_FaceNext, 2, INPUT_ACTION_INVALID, "", {ui_partycreation_right});
        pCreationUI_BtnPressRight[3] = CreateButton({549, 32}, {11, 13}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreation_FaceNext, 3, INPUT_ACTION_INVALID, "", {ui_partycreation_right});

        pCreationUI_BtnPressLeft2[0] = CreateButton({10, 103}, {11, 13}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreation_VoicePrev, 0, INPUT_ACTION_INVALID, "", {ui_partycreation_left});
        pCreationUI_BtnPressLeft2[1] = CreateButton({169, 103}, {11, 13}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreation_VoicePrev, 1, INPUT_ACTION_INVALID, "", {ui_partycreation_left});
        pCreationUI_BtnPressLeft2[2] = CreateButton({327, 103}, {11, 13}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreation_VoicePrev, 2, INPUT_ACTION_INVALID, "", {ui_partycreation_left});
        pCreationUI_BtnPressLeft2[3] = CreateButton({486, 103}, {11, 13}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreation_VoicePrev, 3, INPUT_ACTION_INVALID, "", {ui_partycreation_left});

        pCreationUI_BtnPressRight2[0] = CreateButton({74, 103}, {11, 13}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreation_VoiceNext, 0, INPUT_ACTION_INVALID, "", {ui_partycreation_right});
        pCreationUI_BtnPressRight2[1] = CreateButton({233, 103}, {11, 13}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreation_VoiceNext, 1, INPUT_ACTION_INVALID, "", {ui_partycreation_right});
        pCreationUI_BtnPressRight2[2] = CreateButton({391, 103}, {11, 13}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreation_VoiceNext, 2, INPUT_ACTION_INVALID, "", {ui_partycreation_right});
        pCreationUI_BtnPressRight2[3] = CreateButton({549, 103}, {11, 13}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreation_VoiceNext, 3, INPUT_ACTION_INVALID, "", {ui_partycreation_right});
    }

    uX = 8;
    for (int characterIndex = 0 ; characterIndex < 4; characterIndex++) {
        CreateButton({uX, 308}, {150, v0}, BUTTON_TYPE_NORMAL, 0, UIMSG_48, characterIndex);
        CreateButton({uX, v0 + 308}, {150, v0}, BUTTON_TYPE_NORMAL, 0, UIMSG_49, characterIndex);
        CreateButton(fmt::format("PartyCreation_RemoveSkill3_{}", characterIndex), {uX, 2 * v0 + 308}, {150, v0}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreationRemoveUpSkill, characterIndex);
        CreateButton(fmt::format("PartyCreation_RemoveSkill4_{}", characterIndex), {uX, 3 * v0 + 308}, {150, v0}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreationRemoveDownSkill, characterIndex);
        uX += 158;
    }

    CreateButton({5, 21}, {153, 365}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreation_SelectAttribute, 0, INPUT_ACTION_SELECT_CHAR_1);
    CreateButton({163, 21}, {153, 365}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreation_SelectAttribute, 1, INPUT_ACTION_SELECT_CHAR_2);
    CreateButton({321, 21}, {153, 365}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreation_SelectAttribute, 2, INPUT_ACTION_SELECT_CHAR_3);
    CreateButton({479, 21}, {153, 365}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreation_SelectAttribute, 3, INPUT_ACTION_SELECT_CHAR_4);

    const int firstStatButton = static_cast<int>(vButtons.size());
    const int statY = isMM6 ? mm6::party_creation::kStatButtonY : 169;
    uX = 23;
    int uControlParam = 2;
    do {
        CreateButton({uX, statY}, {120, 20}, BUTTON_TYPE_NORMAL, 0, UIMSG_0, uControlParam - 2);
        CreateButton({uX, v0 + statY}, {120, 20}, BUTTON_TYPE_NORMAL, 0, UIMSG_0, uControlParam - 1);
        CreateButton({uX, 2 * v0 + statY}, {120, 20}, BUTTON_TYPE_NORMAL, 0, UIMSG_0, uControlParam);
        CreateButton({uX, 3 * v0 + statY}, {120, 20}, BUTTON_TYPE_NORMAL, 0, UIMSG_0, uControlParam + 1);
        CreateButton({uX, 4 * v0 + statY}, {120, 20}, BUTTON_TYPE_NORMAL, 0, UIMSG_0, uControlParam + 2);
        CreateButton({uX, 5 * v0 + statY}, {120, 20}, BUTTON_TYPE_NORMAL, 0, UIMSG_0, uControlParam + 3);
        CreateButton({uX, 6 * v0 + statY}, {120, 20}, BUTTON_TYPE_NORMAL, 0, UIMSG_0, uControlParam + 4);

        uControlParam += 7;
        uX += 158;
    } while ((signed int)uControlParam < 30);

    setKeyboardControlGroup(28, !isMM6, 7, firstStatButton);

    if (isMM6) {
        namespace layout = mm6::party_creation;
        constexpr std::array<int, 6> baseClasses = {0, 3, 6, 9, 12, 15};
        for (std::size_t i = 0; i < baseClasses.size(); ++i) {
            const int row = static_cast<int>(i % 3);
            CreateButton({layout::kClassColumnX[i / 3], layout::kListY + row * (minotaur::ready(GameTitle::MM6) ? 14 : v0)}, {layout::kClassColumnWidth, minotaur::ready(GameTitle::MM6) ? 14 : v0},
                         BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreationSelectClass, baseClasses[i]);
        }
        if (minotaur::ready(GameTitle::MM6) && engine->resources()->hasMinotaurArt())
            CreateButton("PartyCreation_Class18", {layout::kClassColumnX[0], layout::kListY + 3 * 14}, {layout::kClassColumnWidth, minotaur::ready(GameTitle::MM6) ? 14 : v0},
                         BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreationSelectClass, 18);
    } else {
        if (!mm7::mods::dragoonClassEnabled(engine->gameTitle()) && !minotaur::ready(engine->gameTitle())) {
        CreateButton({323, 417}, {65, v0}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreationSelectClass, 0);
        CreateButton({323, v0 + 417}, {65, v0}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreationSelectClass, 0xC);
        CreateButton({323, 2 * v0 + 417}, {65, v0}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreationSelectClass, 0x14);
        CreateButton({388, 417}, {65, v0}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreationSelectClass, 0x18);
        CreateButton({388, v0 + 417}, {65, v0}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreationSelectClass, 0x1C);
        CreateButton({388, 2 * v0 + 417}, {65, v0}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreationSelectClass, 0x20);
        CreateButton({453, 417}, {65, v0}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreationSelectClass, 0x10);
        CreateButton({453, v0 + 417}, {65, v0}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreationSelectClass, 8);
        CreateButton({453, 2 * v0 + 417}, {65, v0}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreationSelectClass, 4);
        } else {
            std::vector<Class> classes = {CLASS_KNIGHT, CLASS_PALADIN, CLASS_RANGER};
            if (mm7::mods::dragoonClassEnabled(engine->gameTitle()))
                classes.push_back(CLASS_DRAGOON);
            classes.insert(classes.end(), {CLASS_CLERIC, CLASS_DRUID, CLASS_SORCERER});
            if (minotaur::ready(engine->gameTitle()) && engine->resources()->hasMinotaurArt())
                classes.push_back(CLASS_MINOTAUR_CLERIC);
            classes.insert(classes.end(), {CLASS_ARCHER, CLASS_MONK, CLASS_THIEF});
            constexpr int classX = 323;
            constexpr int classY = 413;
            const int classLineHeight = v0;
            for (std::size_t i = 0; i < classes.size(); ++i) {
                CreateButton(fmt::format("PartyCreation_Class{}", std::to_underlying(classes[i])),
                             {classX + 65 * static_cast<int>(i / 4), classY + classLineHeight * static_cast<int>(i % 4)},
                             {65, classLineHeight}, BUTTON_TYPE_NORMAL, 0,
                             UIMSG_PlayerCreationSelectClass, std::to_underlying(classes[i]));
            }
        }
    }

    if (isMM6) {
        namespace layout = mm6::party_creation;
        for (int i = 0; i < 9; ++i)
            CreateButton(fmt::format("PartyCreation_Skill{}", i),
                         {layout::kAvailableSkillsX + layout::kAvailableSkillsColumnWidth * (i / 3), layout::kListY + v0 * (i % 3)},
                         {layout::kAvailableSkillsColumnWidth, v0}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreationSelectActiveSkill, i);

        ui_partycreation_buttmake = assets->getIcon("buttyes2");
        pPlayerCreationUI_BtnOK = CreateButton("PartyCreation_OK", layout::kOkButton.topLeft(), layout::kOkButton.size(),
                                               BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreationClickOK, 0,
                                               INPUT_ACTION_PARTY_CREATION_DONE, "", {ui_partycreation_buttmake});
        pPlayerCreationUI_BtnReset = nullptr; // MM6 has no Clear button.
        pPlayerCreationUI_BtnMinus = CreateButton(layout::kMinusButton.topLeft(), layout::kMinusButton.size(), BUTTON_TYPE_NORMAL, 0,
                                                  UIMSG_PlayerCreationClickMinus, 0, INPUT_ACTION_PARTY_CREATION_DEC, "",
                                                  {ui_partycreation_minus});
        pPlayerCreationUI_BtnPlus = CreateButton(layout::kPlusButton.topLeft(), layout::kPlusButton.size(), BUTTON_TYPE_NORMAL, 0,
                                                 UIMSG_PlayerCreationClickPlus, 1, INPUT_ACTION_PARTY_CREATION_INC, "",
                                                 {ui_partycreation_plus});
    } else {
        uControlParam = 0;
        do {
            uX = -5;
            if (uControlParam <= 3)
                uX = 0;
            CreateButton(fmt::format("PartyCreation_Skill{}", uControlParam), {100 * (uControlParam / 3) + uX + 17, v0 * (uControlParam % 3) + 417}, {100, v0},
                         BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreationSelectActiveSkill, uControlParam);
            ++uControlParam;
        } while (uControlParam < 9);

        ui_partycreation_buttmake = assets->getIcon("BUTTMAKE");
        ui_partycreation_buttmake2 = assets->getIcon("BUTTMAKE2");

        pPlayerCreationUI_BtnOK = CreateButton("PartyCreation_OK", {580, 431}, {51, 39}, BUTTON_TYPE_NORMAL, 0,
                                               UIMSG_PlayerCreationClickOK, 0, INPUT_ACTION_PARTY_CREATION_DONE, "",
                                               {ui_partycreation_buttmake});
        pPlayerCreationUI_BtnReset = CreateButton("PartyCreation_Clear", {527, 431}, {51, 39}, BUTTON_TYPE_NORMAL, 0,
                                                  UIMSG_PlayerCreationClickReset, 0, INPUT_ACTION_PARTY_CREATION_CLEAR, "",
                                                  {ui_partycreation_buttmake2});
        pPlayerCreationUI_BtnMinus = CreateButton({523, 393}, {20, 35}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreationClickMinus, 0, INPUT_ACTION_PARTY_CREATION_DEC, "", {ui_partycreation_minus});
        pPlayerCreationUI_BtnPlus = CreateButton({613, 393}, {20, 35}, BUTTON_TYPE_NORMAL, 0, UIMSG_PlayerCreationClickPlus, 1, INPUT_ACTION_PARTY_CREATION_INC, "", {ui_partycreation_plus});
    }

    ui_partycreation_font = GUIFont::LoadFont("cchar.fnt");
}

GUIWindow_PartyCreation::~GUIWindow_PartyCreation() {
    keyboardInputHandler->EndTextInput(this); // Creation name input must not outlive its owning window.
    assets->releaseImage(main_menu_background);
    main_menu_background = nullptr;
}

//----- (00497526) --------------------------------------------------------
namespace {

void grantMM6StartingSkillItem(Character *character, Skill skill) {
    if (skill == SKILL_CLUB || skill == SKILL_MISC)
        return;
    const int sourceSkill = skill == SKILL_LEARNING ? 30 : std::to_underlying(skill);
    if (sourceSkill < 0 || sourceSkill > 30 ||
        (skill >= SKILL_DODGE && skill != SKILL_LEARNING))
        throw std::runtime_error("MM6 creation has a non-MM6 skill");
    const auto add = [character](int id) {
        if (!character->inventory.add(Item(static_cast<ItemId>(id))))
            throw std::runtime_error("MM6 creation inventory cannot hold a starter item");
    };
    constexpr std::array<int, 12> equipment = {61, 1, 15, 23, 31, 47, 50, 0, 84, 66, 71, 76};
    if (sourceSkill < static_cast<int>(equipment.size())) {
        if (equipment[sourceSkill])
            add(equipment[sourceSkill]);
    } else if (sourceSkill >= 12 && sourceSkill <= 18) {
        const int firstSpell = 1 + (sourceSkill - 12) * 11;
        character->bHaveSpell[static_cast<SpellId>(firstSpell)] = true;
        add(300 + firstSpell); // The source grants the next spell's book.
    } else if (sourceSkill == 21 || sourceSkill == 23 || sourceSkill == 25 ||
               sourceSkill == 26 || sourceSkill == 27 || sourceSkill == 29 ||
               sourceSkill == 30) {
        add(163);
        add(160 + grng->random(3));
    }
}

void grantMM6OpeningLetter(Character *character) {
    Item letter(static_cast<ItemId>(505)); // The Letter, which Andover Potbello and Wilbur Humphrey ask for.
    letter.SetIdentified();
    if (!character->inventory.add(letter))
        throw std::runtime_error("MM6 creation inventory cannot hold the opening letter");
}

} // namespace

bool PartyCreationUI_LoopInternal() {
    Item item;
    bool party_not_creation_flag;

    party_not_creation_flag = false;

    pGUIWindow_CurrentMenu->keyboard_input_status = WINDOW_INPUT_NONE;
    SetCurrentMenuID(MENU_CREATEPARTY);
    while (GetCurrentMenuID() == MENU_CREATEPARTY) {
        MessageLoopWithWait();

        animTimer->tick(); // This one is used for animations.

        // PlayerCreationUI_Draw();
        // MainMenu_EventLoop();
        if (engine->gameTitle() == GameTitle::MM8)
            static_cast<GUIWindow_MM8PartyCreation *>(pGUIWindow_CurrentMenu.get())->processMessages();
        else
            CreateParty_EventLoop();
        render->BeginScene2D();
        GUI_UpdateWindows();
        render->Present();
        if (uGameState ==
            GAME_FINISHED) {  // if click Esc in PlayerCreation Window
            party_not_creation_flag = true;
            SetCurrentMenuID(MENU_MAIN);
            continue;
        }
        if (uGameState ==
            GAME_STATE_STARTING_NEW_GAME) {  // if click OK in PlayerCreation
                                             // Window
            uGameState = GAME_STATE_PLAYING;
            SetCurrentMenuID(MENU_NEWGAME);
            continue;
        }
    }

    if (engine->gameTitle() == GameTitle::MM8) {
        if (!party_not_creation_flag && !static_cast<GUIWindow_MM8PartyCreation *>(pGUIWindow_CurrentMenu.get())->completeCreation()) {
            party_not_creation_flag = true;
            SetCurrentMenuID(MENU_MAIN);
            uGameState = GAME_FINISHED;
        }
        pGUIWindow_CurrentMenu = nullptr;
        pAudioPlayer->stopSounds();
        return party_not_creation_flag;
    }

    pGUIWindow_CurrentMenu = nullptr;

    item.Reset();
    for (unsigned i = 0; i < 4; ++i) {
        if (pParty->pCharacters[i].classType == CLASS_KNIGHT)
            pParty->pCharacters[i].sResMagicBase = 10;
        // TODO(pskelton): why just CHARACTER_BUFF_RESIST_WATER?
        pParty->pCharacters[i].pCharacterBuffs[CHARACTER_BUFF_RESIST_WATER].Reset();
        for (MagicSchool page : allMagicSchools()) {
            if (pParty->pCharacters[i].pActiveSkills[skillForMagicSchool(page)]) {
                pParty->pCharacters[i].lastOpenedSpellbookPage = page;
                break;
            }
        }
        pItemTable->generateItem(ITEM_TREASURE_LEVEL_2, RANDOM_ITEM_RING, &item);
        pParty->pCharacters[i].inventory.add(item);

        mm6::refillCreationVitalsAtStage(engine->gameTitle(), mm6::CreationVitalStage::BeforeStartingItems,
                                          &pParty->pCharacters[i]);
        for (Skill j : allSkills()) {
            if (!pParty->pCharacters[i].pActiveSkills[j]) continue;

            if (engine->gameTitle() == GameTitle::MM6) {
                grantMM6StartingSkillItem(&pParty->pCharacters[i], j);
            } else {
                switch (j) {
                case SKILL_STAFF:
                    pParty->pCharacters[i].inventory.add(Item(ITEM_STAFF));
                    break;
                case SKILL_SWORD:
                    pParty->pCharacters[i].inventory.add(Item(ITEM_CRUDE_LONGSWORD));
                    break;
                case SKILL_DAGGER:
                    pParty->pCharacters[i].inventory.add(Item(ITEM_DAGGER));
                    break;
                case SKILL_AXE:
                    pParty->pCharacters[i].inventory.add(Item(ITEM_CRUDE_AXE));
                    break;
                case SKILL_SPEAR:
                    pParty->pCharacters[i].inventory.add(Item(ITEM_CRUDE_SPEAR));
                    break;
                case SKILL_BOW:
                    pParty->pCharacters[i].inventory.add(Item(ITEM_CROSSBOW));
                    break;
                case SKILL_MACE:
                    pParty->pCharacters[i].inventory.add(Item(ITEM_MACE));
                    break;
                case SKILL_BLASTER:
                    MM_ERROR("No blasters at startup :p");
                    break;
                case SKILL_SHIELD:
                    pParty->pCharacters[i].inventory.add(Item(ITEM_WOODEN_BUCKLER));
                    break;
                case SKILL_LEATHER:
                    pParty->pCharacters[i].inventory.add(Item(ITEM_LEATHER_ARMOR));
                    break;
                case SKILL_CHAIN:
                    pParty->pCharacters[i].inventory.add(Item(ITEM_CHAIN_MAIL));
                    break;
                case SKILL_PLATE:
                    pParty->pCharacters[i].inventory.add(Item(ITEM_PLATE_ARMOR));
                    break;
                case SKILL_FIRE:
                    pParty->pCharacters[i].inventory.add(Item(ITEM_SPELLBOOK_FIRE_BOLT));
                    pParty->pCharacters[i].bHaveSpell[SPELL_FIRE_TORCH_LIGHT] = true;
                    break;
                case SKILL_AIR:
                    pParty->pCharacters[i].inventory.add(Item(ITEM_SPELLBOOK_FEATHER_FALL));
                    pParty->pCharacters[i].bHaveSpell[SPELL_AIR_WIZARD_EYE] = true;
                    break;
                case SKILL_WATER:
                    pParty->pCharacters[i].inventory.add(Item(ITEM_SPELLBOOK_POISON_SPRAY));
                    pParty->pCharacters[i].bHaveSpell[SPELL_WATER_AWAKEN] = true;
                    break;
                case SKILL_EARTH:
                    pParty->pCharacters[i].inventory.add(Item(ITEM_SPELLBOOK_SLOW));
                    pParty->pCharacters[i].bHaveSpell[SPELL_EARTH_STUN] = true;
                    break;
                case SKILL_SPIRIT:
                    pParty->pCharacters[i].inventory.add(Item(ITEM_SPELLBOOK_BLESS));
                    pParty->pCharacters[i].bHaveSpell[SPELL_SPIRIT_DETECT_LIFE] = true;
                    break;
                case SKILL_MIND:
                    pParty->pCharacters[i].inventory.add(Item(ITEM_SPELLBOOK_MIND_BLAST));
                    pParty->pCharacters[i].bHaveSpell[SPELL_MIND_REMOVE_FEAR] = true;
                    break;
                case SKILL_BODY:
                    pParty->pCharacters[i].inventory.add(Item(ITEM_SPELLBOOK_HEAL));
                    pParty->pCharacters[i].bHaveSpell[SPELL_BODY_CURE_WEAKNESS] = true;
                    break;
                case SKILL_LIGHT:
                case SKILL_DARK:
                    MM_ERROR("No light/dark magic at startup");
                    break;
                case SKILL_DIPLOMACY:
                    MM_ERROR("No diplomacy in mm7 (yet)");
                    break;
                case SKILL_ITEM_ID:
                case SKILL_REPAIR:
                case SKILL_MEDITATION:
                case SKILL_PERCEPTION:
                case SKILL_TRAP_DISARM:
                case SKILL_LEARNING:
                    pParty->pCharacters[i].inventory.add(Item(ITEM_POTION_BOTTLE));
                    pParty->pCharacters[i].inventory.add(Item(grng->randomSample(allLevel1Reagents())));
                    break;
                case SKILL_DODGE:
                    pParty->pCharacters[i].inventory.add(Item(ITEM_LEATHER_BOOTS));
                    break;
                case SKILL_UNARMED:
                    pParty->pCharacters[i].inventory.add(Item(ITEM_GAUNTLETS));
                    break;
                case SKILL_CLUB:
                    // pParty->pCharacters[i].inventory.add(Item(ITEM_CLUB));
                    break;
                default:
                    break;
                }
            }

            for (InventoryEntry entry : pParty->pCharacters[i].inventory.entries())
                entry->SetIdentified();
        }
        if (engine->gameTitle() == GameTitle::MM6 && i == 0)
            grantMM6OpeningLetter(&pParty->pCharacters[i]);
        mm6::refillCreationVitalsAtStage(engine->gameTitle(), mm6::CreationVitalStage::AfterStartingItems,
                                          &pParty->pCharacters[i]);
    }

    pAudioPlayer->stopSounds();
    return party_not_creation_flag;
}
