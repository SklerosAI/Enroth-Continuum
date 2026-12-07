#include "UIDialogue.h"

#include <algorithm>
#include <memory>
#include <vector>
#include <string>
#include <utility>

#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Localization.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/NPC.h"
#include "Engine/Party.h"
#include "Engine/Pid.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/mm7_data.h"
#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/Evt/MM6ReputationEvent.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIFont.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/UI/MM6NpcDialogue.h"
#include "GUI/UI/MM6StreetNpcTalk.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/NPCTopics.h"
#include "GUI/UI/UIBranchlessDialogue.h"

#include "Io/KeyboardInputHandler.h"

#include "Media/Audio/AudioPlayer.h"

#include "Utility/String/Ascii.h"

int speakingNpcId;
Actor *currentSpeakingActor = nullptr;

static const IndexedArray<std::string, PartyAlignment_Good, PartyAlignment_Evil> dialogueBackgroundResourceByAlignment = {
    {PartyAlignment_Good, "evt02-b"},
    {PartyAlignment_Neutral, "evt02"},
    {PartyAlignment_Evil, "evt02-c"}
};

GraphicsImage *dialogueBackground(PartyAlignment alignment) {
    if (engine->gameTitle() == GameTitle::MM8)
        return nullptr;
    return assets->getIcon(dialogueBackgroundResourceByAlignment[alignment]);
}

GraphicsImage *npcDialoguePortrait(int portraitId) {
    const bool mm8 = engine->gameTitle() == GameTitle::MM8;
    const std::string name = fmt::format("npc{:0{}}", portraitId, mm8 ? 4 : 3);
    if (mm8 && engine->config->gameplay.FixMM8MissingPortraitFallbacks.value() && portraitId <= 1 &&
        !engine->resources()->hasArchiveIcon(name))
        return assets->getIcon("pending");
    return assets->getIcon(name);
}

static bool isMm6StreetNpc(int npcId) {
    return npcId >= 0 && getNPCType(npcId) == NPC_TYPE_HIREABLE && !getNPCData(npcId)->Hired();
}

static int mm6PartyReputation() {
    return mm6::effectiveReputation(pParty->mm6Reputation, &CheckHiredNPCSpeciality);
}

static mm6::StreetNpcTalkMode mm6StreetNpcTalkMode(const NPCData &npc) {
    return mm6::streetNpcTalkMode(npc, pParty->fame(), mm6PartyReputation());
}

static int mm6TalkerIndex() {
    return pParty->hasActiveCharacter() ? pParty->activeCharacterIndex() : 0;
}

void initializeNPCDialogue(int npcId, int bPlayerSaysHello, Actor *actor) {
    cancelMM8RecruitmentOffer();
    pNPCStats->dword_AE336C_LastMispronouncedNameFirstLetter = -1;
    gameTimer->setPaused(true);
    animTimer->setPaused(true);
    speakingNpcId = npcId;
    currentSpeakingActor = actor;
    NPCData *pNPCInfo = getNPCData(npcId);
    if (engine->gameTitle() == GameTitle::MM6) {
        mm6::forgetAddressingAwardChoice();
        if (isMm6StreetNpc(npcId))
            mm6::pickStreetNpcNews(pNPCInfo, pMapTable->pInfos[engine->_currentLoadedMapId].fileName);
    } else if (!(pNPCInfo->flags & NPC_GREETED_SECOND)) {
        if (pNPCInfo->flags & NPC_GREETED_FIRST) {
            pNPCInfo->flags &= ~NPC_GREETED_FIRST;
            pNPCInfo->flags |= NPC_GREETED_SECOND;
        } else {
            pNPCInfo->flags |= NPC_GREETED_FIRST;
        }
    }

    currentHouseNpc = 0;

    HouseNpcDesc desc;
    desc.type = HOUSE_NPC;
    desc.label = localization->format(LSTR_CONVERSE_WITH_S, pNPCInfo->name);
    desc.icon = npcDialoguePortrait(pNPCInfo->portraitId);
    desc.npc = pNPCInfo;

    if (engine->gameTitle() == GameTitle::MM8)
        houseNpcs.clear(); // Publish exactly the new street subject before an older window's destructor can run.
    houseNpcs.push_back(desc);

    // TODO(Nik-RE-dev): this looks like checks for NPC that only talk if party has enough fame
    //                   which is a thing only for MM8 if I remember correctly
#if 0
    int pNumberContacts = 0;
    int v9 = 0;
    if (!pNPCInfo->Hired() && pNPCInfo->house >= 0) {
        if (pParty->fame() <= pNPCInfo->fame ||
            (pNumberContacts = pNPCInfo->flags & 0xFFFFFF7F,
             (pNumberContacts & 0x80000000u) != 0)) {
            v9 = 1;
        } else if (pNumberContacts > 1) {
            if (pNumberContacts == 2) {
                v9 = 3;
            } else if (pNumberContacts != 3) {
                if (pNumberContacts != 4) v9 = 1;
            } else {
                v9 = 2;
            }
        } else if (pNPCInfo->rep) {
            v9 = 2;
        }
    }
    if (speakingNpcId < 0) v9 = 4;
#endif

    pDialogueWindow = std::make_unique<GUIWindow_Dialogue>(DIALOG_WINDOW_FULL);

    if (engine->gameTitle() == GameTitle::MM6) {
        if (pParty->hasActiveCharacter() && !pNPCInfo->Hired())
            pParty->activeCharacter().playReaction(mm6::npcGreetingSpeech(mm6PartyReputation())); // MM6 greets in every conversation, a SpeakNPC event's too.
    } else if (bPlayerSaysHello && pParty->hasActiveCharacter() && !pNPCInfo->Hired()) {
        if (pParty->uCurrentHour < 5 || pParty->uCurrentHour > 21) {
            pParty->activeCharacter().playReaction(SPEECH_GOOD_EVENING);
        } else {
            pParty->activeCharacter().playReaction(SPEECH_GOOD_DAY);
        }
    }
}

GUIWindow_Dialogue::GUIWindow_Dialogue(DialogWindowType type) : GUIWindow(WINDOW_DIALOGUE, {0, 0}, render->GetRenderDimensions()) {
    _mm8ConversationGeneration = beginMM8NpcConversation();
    prev_screen_type = current_screen_type;
    current_screen_type = SCREEN_NPC_DIALOGUE;
    if (engine->gameTitle() != GameTitle::MM6)
        _dialogueBackground = dialogueBackground(pParty->alignment);

    NPCData *speakingNPC = getNPCData(speakingNpcId);
    std::vector<DialogueId> optionList;

    if (type == DIALOG_WINDOW_FULL && engine->gameTitle() == GameTitle::MM6 && isMm6StreetNpc(speakingNpcId)) {
        optionList = mm6::streetNpcTopics(mm6StreetNpcTalkMode(*speakingNPC));
    } else if (type == DIALOG_WINDOW_FULL) {
        if (getNPCType(speakingNpcId) == NPC_TYPE_QUEST) {
            optionList = prepareScriptedNPCDialogueTopics(speakingNPC);
        } else if (speakingNPC->canJoin) {
            optionList = {DIALOGUE_PROFESSION_DETAILS, DIALOGUE_HIRE_FIRE};
        }
        if (speakingNPC->Hired() && !speakingNPC->hasUsedAbility) {
            if (speakingNPC->profession == NPC_PROFESSION_HEALER || speakingNPC->profession == NPC_PROFESSION_EXPERT_HEALER ||
                speakingNPC->profession == NPC_PROFESSION_MASTER_HEALER || speakingNPC->profession == NPC_PROFESSION_COOK ||
                speakingNPC->profession == NPC_PROFESSION_CHEF || speakingNPC->profession == NPC_PROFESSION_WIND_MASTER ||
                speakingNPC->profession == NPC_PROFESSION_WATER_MASTER || speakingNPC->profession == NPC_PROFESSION_GATE_MASTER ||
                speakingNPC->profession == NPC_PROFESSION_CHAPLAIN ||
                speakingNPC->profession == NPC_PROFESSION_PIPER || speakingNPC->profession == NPC_PROFESSION_FALLEN_WIZARD) {
                optionList.push_back(DIALOGUE_USE_HIRED_NPC_ABILITY);
                // TODO(Nik-RE-dev): this is for compatability. Previously when NPC can use ability, dialogue allocated 4 buttons unconditionally.
                //                   Without it many test will fail because of changed buttons positions.
                optionList.push_back(DIALOGUE_NULL);
            }
        }
    } else {
        assert(type == DIALOG_WINDOW_HIRE_FIRE_SHORT);
        if (!pNPCStats->pProfessions[speakingNPC->profession].pBenefits.empty()) {
            optionList.push_back(DIALOGUE_PROFESSION_DETAILS);
        }
        optionList.push_back(DIALOGUE_HIRE_FIRE);
    }
    initializeTopicButtons(optionList);
}

GUIWindow_Dialogue::~GUIWindow_Dialogue() {
    const bool superseded = isMM8NpcConversationSuperseded(_mm8ConversationGeneration);
    endMM8NpcConversation(_mm8ConversationGeneration);
    if (superseded)
        return; // A newer concrete MM8 owner already published its speaker, portraits, screen and selection.
    cancelMM8RecruitmentOffer();
    houseNpcs.clear();

    current_screen_type = prev_screen_type;
    currentSpeakingActor = nullptr;
    pParty->switchToNextActiveCharacter();
}

void GUIWindow_Dialogue::Update() {
    if (!pDialogueWindow) {
        return;
    }

    // Window title
    NPCData *pNPC = getNPCData(speakingNpcId);
    NpcType npcType = getNPCType(speakingNpcId);
    if (engine->gameTitle() == GameTitle::MM6) {
        mm6::drawNpcDialoguePanel(houseNpcs[0].icon, NameAndTitle(pNPC));
    } else {
        if (_dialogueBackground)
            render->DrawQuad2D(_dialogueBackground, {477, 0});
        if (game_ui_right_panel_frame)
            render->DrawQuad2D(game_ui_right_panel_frame, {468, 0});
        render->DrawQuad2D(game_ui_evtnpc, {pNPCPortraits_x[0][0] - 4, pNPCPortraits_y[0][0] - 4});
        render->DrawQuad2D(houseNpcs[0].icon, {pNPCPortraits_x[0][0], pNPCPortraits_y[0][0]});

        Recti titleWindow = pDialogueWindow->frameRect;
        titleWindow.w -= 10;
        DrawTitleText(assets->pFontArrus.get(), SIDE_TEXT_BOX_POS_X, SIDE_TEXT_BOX_POS_Y, ui_game_dialogue_npc_name_color, NameAndTitle(pNPC), 3, titleWindow);
    }

    std::string dialogue_string;
    switch (_displayedDialogue) {
        case DIALOGUE_WEEKDAY_TOPIC:
            dialogue_string = mm6::streetNpcWeekdayText(*pNPC, pParty->uCurrentDayOfMonth);
            break;

        case DIALOGUE_NEWS:
            dialogue_string = mm6::streetNpcNewsText(*pNPC);
            break;

        case DIALOGUE_BEG:
        case DIALOGUE_THREAT:
        case DIALOGUE_BRIBE:
            dialogue_string = BuildDialogueString(mm6::streetNpcActionText(*pNPC, _displayedDialogue), mm6TalkerIndex(), pNPC);
            break;

        case DIALOGUE_13_hiring_related:
            dialogue_string = BuildDialogueString(pNPCStats->pProfessions[pNPC->profession].pJoinText, 0, pNPC);
            break;

        case DIALOGUE_MM8_RECRUIT_OFFER:
        case DIALOGUE_83_bounty_hunting:
            dialogue_string = current_npc_text;
            break;

        case DIALOGUE_PROFESSION_DETAILS: {
            if (dialogue_show_profession_details) {
                dialogue_string = BuildDialogueString(pNPCStats->pProfessions[pNPC->profession].pBenefits, 0, pNPC);
            } else if (pNPC->Hired()) {
                dialogue_string = BuildDialogueString(pNPCStats->pProfessions[pNPC->profession].pDismissText, 0, pNPC);
            } else {
                dialogue_string = BuildDialogueString(pNPCStats->pProfessions[pNPC->profession].pJoinText, 0, pNPC);
            }
            break;
        }

        case DIALOGUE_ARENA_WELCOME:
            dialogue_string = localization->str(LSTR_WELCOME_TO_THE_ARENA_OF_LIFE_AND_DEATH);
            break;

        case DIALOGUE_ARENA_FIGHT_NOT_OVER_YET:
            dialogue_string = localization->str(LSTR_GET_BACK_IN_THERE_YOU_WIMPS);
            break;

        case DIALOGUE_ARENA_REWARD:
            dialogue_string = localization->format(LSTR_CONGRATULATIONS_ON_YOUR_WIN_HERES_YOUR, gold_transaction_amount);
            break;

        case DIALOGUE_ARENA_ALREADY_WON:
            dialogue_string = localization->str(LSTR_YOU_ALREADY_WON_THIS_TRIP_TO_THE_ARENA);
            break;

        default:
            if (_displayedDialogue >= DIALOGUE_SCRIPTED_LINE_1 &&
                (_displayedDialogue < DIALOGUE_SCRIPTED_LINE_6 ||
                 (engine->gameTitle() == GameTitle::MM8 && _displayedDialogue == DIALOGUE_SCRIPTED_LINE_6)) &&
                branchless_dialogue_str.empty()) {
                dialogue_string = current_npc_text;
            } else if (engine->gameTitle() == GameTitle::MM6 && isMm6StreetNpc(speakingNpcId)) {
                mm6::StreetNpcTalkMode mode = mm6StreetNpcTalkMode(*pNPC);
                std::string greeting = BuildDialogueString(mm6::streetNpcGreeting(*pNPC, mode, mm6PartyReputation()), mm6TalkerIndex(), pNPC);
                if (mode == mm6::STREET_NPC_TALK_FAME_TOO_LOW) {
                    DrawTitleText(assets->pFontCreate.get(), 483, 150, colorTable.White, greeting, 3, Recti(0, 0, 630, 480)); // On the right panel.
                } else {
                    dialogue_string = greeting;
                }
            } else if (npcType == NPC_TYPE_QUEST) {
                if (pNPC->greetingIndex) {
                    if (pNPC->flags & NPC_GREETED_SECOND) {
                        dialogue_string = pNPCStats->pNPCGreetings[pNPC->greetingIndex].pGreeting2;
                    } else {
                        dialogue_string = pNPCStats->pNPCGreetings[pNPC->greetingIndex].pGreeting1;
                    }
                }
            } else if (npcType == NPC_TYPE_HIREABLE) {
                NPCProfession *prof = &pNPCStats->pProfessions[pNPC->profession];

                if (pNPC->Hired()) {
                    dialogue_string = BuildDialogueString(prof->pDismissText, 0, pNPC);
                } else {
                    dialogue_string = BuildDialogueString(prof->pJoinText, 0, pNPC);
                }
            }
            break;
    }

    // The owned MM8 question supplies the body while this actual NPC's portrait and topics remain visible.
    if (!pGUIWindow_BranchlessDialogue || !pGUIWindow_BranchlessDialogue->ownsMM8NpcBody(*pNPC))
        pDialogueWindow->DrawDialoguePanel(dialogue_string);

    // Right panel
    for (int i = pDialogueWindow->pStartingPosActiveItem; i < pDialogueWindow->pStartingPosActiveItem + pDialogueWindow->pNumPresenceButton; ++i) {
        GUIButton *pButton = pDialogueWindow->GetControl(i);
        if (!pButton) {
            break;
        }

        DialogueId topic = (DialogueId)pButton->msg_param;
        pButton->label = npcDialogueOptionString(topic, pNPC);
        if (pButton->label.empty() && topic >= DIALOGUE_SCRIPTED_LINE_1 && topic <= DIALOGUE_SCRIPTED_LINE_6) {
            pButton->msg_param = 0;
        }

        if (pParty->arenaState == ARENA_STATE_FIGHTING && engine->gameTitle() != GameTitle::MM6) {
            int num_dead_actors = 0;
            for (const Actor &actor : pActors) {
                if (actor.aiState == Dead ||
                    actor.aiState == Removed ||
                    actor.aiState == Disabled) {
                    ++num_dead_actors;
                } else if (actor.summonerId.type() == OBJECT_Character) {
                    ++num_dead_actors;
                }
            }
            if (num_dead_actors == pActors.size()) {
                pButton->label = localization->str(LSTR_COLLECT_PRIZE);
            }
        }
    }

    if (engine->gameTitle() == GameTitle::MM6) {
        mm6::drawNpcDialogueOptions(pDialogueWindow.get());
        return;
    }

    // Button layout
    Recti window = pDialogueWindow->frameRect;
    window.x = SIDE_TEXT_BOX_POS_X;
    window.w = SIDE_TEXT_BOX_WIDTH;
    GUIFont *font = assets->pFontArrus.get();
    if (engine->gameTitle() == GameTitle::MM8) {
        int height = 0;
        for (int i = pDialogueWindow->pStartingPosActiveItem; i < pDialogueWindow->pStartingPosActiveItem + pDialogueWindow->pNumPresenceButton; ++i) {
            const GUIButton *button = pDialogueWindow->GetControl(i);
            if (!button)
                break;
            height += font->CalcTextHeight(button->label, window.w, 0);
        }
        if (height > SIDE_TEXT_BOX_BODY_TEXT_HEIGHT)
            font = assets->pFontCreate.get();
    }
    int index = 0;
    int all_text_height = 0;
    for (int i = pDialogueWindow->pStartingPosActiveItem; i < pDialogueWindow->pStartingPosActiveItem + pDialogueWindow->pNumPresenceButton; ++i) {
        GUIButton *pButton = pDialogueWindow->GetControl(i);
        if (!pButton)
            break;
        all_text_height += font->CalcTextHeight(pButton->label, window.w, 0);
        index++;
    }

    if (index) {
        int v45 = (SIDE_TEXT_BOX_BODY_TEXT_HEIGHT - all_text_height) / index;
        if (engine->gameTitle() == GameTitle::MM8)
            v45 = std::max(0, v45);
        if (v45 > SIDE_TEXT_BOX_MAX_SPACING)
            v45 = SIDE_TEXT_BOX_MAX_SPACING;
        int v42 = (SIDE_TEXT_BOX_BODY_TEXT_HEIGHT - v45 * index - all_text_height) / 2 - v45 / 2 + SIDE_TEXT_BOX_BODY_TEXT_OFFSET;
        for (int i = pDialogueWindow->pStartingPosActiveItem; i < pDialogueWindow->pNumPresenceButton + pDialogueWindow->pStartingPosActiveItem; ++i) {
            GUIButton *pButton = pDialogueWindow->GetControl(i);
            if (!pButton)
                break;
            pButton->rect.y = v45 + v42;
            int pTextHeight = font->CalcTextHeight(pButton->label, window.w, 0);
            pButton->rect.h = pTextHeight + 1;
            v42 = pButton->rect.y + pTextHeight - 1;
            Color pTextColor = ui_game_dialogue_option_normal_color;
            if (pDialogueWindow->pCurrentPosActiveItem == i) {
                pTextColor = ui_game_dialogue_option_highlight_color;
            }
            DrawTitleText(font, 0, pButton->rect.y, pTextColor, pButton->label, 3, window);
        }
    }
    if (engine->gameTitle() == GameTitle::MM8)
        drawMM8DialogueExitButton();
    else
        render->DrawQuad2D(ui_exit_cancel_button_background, {471, 445});
}

void GUIWindow_Dialogue::refreshMM8ScriptedTopics(const EvtContext &context) {
    const auto sameOwner = [&] {
        return engine->gameTitle() == GameTitle::MM8 && pDialogueWindow.get() == this && context.mm8NpcTopic &&
            context.mm8NpcTopic->surface == MM8NpcTopicSurface::STREET &&
            context.mm8NpcTopic->conversationGeneration == _mm8ConversationGeneration && isCurrentMM8NpcTopicContext(context);
    };
    if (!sameOwner())
        return;
    const auto topics = prepareScriptedNPCDialogueTopics(getNPCData(speakingNpcId));
    if (sameOwner())
        initializeTopicButtons(topics); // Keep the current reply, selected line and concrete conversation epoch.
}

void GUIWindow_Dialogue::initializeTopicButtons(std::span<const DialogueId> optionList) {
    DeleteButtons();
    if (engine->gameTitle() == GameTitle::MM6) {
        pBtn_ExitCancel = mm6::createNpcDialogueExitButton(this);
    } else if (engine->gameTitle() == GameTitle::MM8) {
        pBtn_ExitCancel = createMM8DialogueExitButton(this, "NpcDialogue_Exit", localization->str(LSTR_EXIT_DIALOGUE));
    } else {
        pBtn_ExitCancel = CreateButton("NpcDialogue_Exit", {0x1D7u, 0x1BDu}, {0xA9u, 0x23u}, BUTTON_TYPE_NORMAL, 0, UIMSG_Escape, 0, INPUT_ACTION_INVALID,
                                       localization->str(LSTR_EXIT_DIALOGUE), {ui_exit_cancel_button_background});
    }

    int text_line_height = assets->pFontArrus->GetHeight() - 3;
    for (int i = 0; i < optionList.size(); i++) {
        if (engine->gameTitle() == GameTitle::MM6) {
            mm6::createNpcDialogueOptionButton(this, i, optionList[i], 130 + i * text_line_height, text_line_height);
        } else {
            CreateButton(fmt::format("NpcDialogue_Option{}", i), {480, 130 + i * text_line_height}, {140, text_line_height}, BUTTON_TYPE_NORMAL, 0,
                         UIMSG_SelectNPCDialogueOption, std::to_underlying(optionList[i]), INPUT_ACTION_INVALID, "");
        }
    }
    setKeyboardControlGroup(optionList.size(), false, 0, 1);

    CreateCharacterButtons();
}

void BuildHireableNpcDialogue() {
    pDialogueWindow = std::make_unique<GUIWindow_Dialogue>(DIALOG_WINDOW_HIRE_FIRE_SHORT);
}

void selectNPCDialogueOption(DialogueId option) {
    if (pGUIWindow_BranchlessDialogue && speakingNpcId > 0 && std::cmp_less(speakingNpcId, pNPCStats->pNPCData.size()) &&
        pGUIWindow_BranchlessDialogue->ownsMM8NpcBody(pNPCStats->pNPCData[speakingNpcId]))
        return; // The retained topics are visible behind the owned question, but cannot replace its dialogue/input.
    if (!pDialogueWindow)
        return;
    if (engine->gameTitle() == GameTitle::MM8 && option >= DIALOGUE_ARENA_SELECT_PAGE && option <= DIALOGUE_ARENA_SELECT_LORD) {
        if (current_screen_type == SCREEN_NPC_DIALOGUE && pDialogueWindow->eWindowType == WINDOW_DIALOGUE &&
            speakingNpcId >= 0 && std::cmp_less(speakingNpcId, pNPCStats->pNPCData.size()))
            completeMM8ArenaSelection(option, &pNPCStats->pNPCData[speakingNpcId]);
        return;
    }
    if (engine->gameTitle() == GameTitle::MM8 && option == DIALOGUE_MASTERY_TEACHER_LEARN) {
        // A delayed street confirmation must not downcast a new house/menu window or resolve an obsolete NPC.
        if (current_screen_type == SCREEN_NPC_DIALOGUE && pDialogueWindow->eWindowType == WINDOW_DIALOGUE &&
            speakingNpcId >= 0 && std::cmp_less(speakingNpcId, pNPCStats->pNPCData.size()))
            completeMM8MasteryTraining(&pNPCStats->pNPCData[speakingNpcId]);
        return;
    }
    if (engine->gameTitle() == GameTitle::MM8 &&
        (option == DIALOGUE_MM8_RECRUIT_JOIN || option == DIALOGUE_MM8_RECRUIT_DECLINE) &&
        (current_screen_type != SCREEN_NPC_DIALOGUE ||
         static_cast<GUIWindow_Dialogue *>(pDialogueWindow.get())->displayedDialogueType() != DIALOGUE_MM8_RECRUIT_OFFER))
        return;
    NPCData *speakingNPC = getNPCData(speakingNpcId);

    ((GUIWindow_Dialogue*)pDialogueWindow.get())->setDisplayedDialogueType(option);

    if (!speakingNPC->flags) {
        speakingNPC->flags = NPC_GREETED_FIRST;
    }

    if (option == DIALOGUE_BEG || option == DIALOGUE_THREAT || option == DIALOGUE_BRIBE) {
        ((GUIWindow_Dialogue *)pDialogueWindow.get())->setDisplayedDialogueType(mm6::takeStreetNpcAction(speakingNPC, option, pDialogueWindow.get()));
        return;
    }

    if (option >= DIALOGUE_SCRIPTED_LINE_1 && option <= DIALOGUE_SCRIPTED_LINE_6) {
        MM8NpcTopicEventResult result;
        DialogueId newTopic = handleScriptedNPCTopicSelection(option, speakingNPC, result);
        if (result.scopedPromotionHandled) {
            if (result.postContext && isCurrentMM8NpcTopicContext(*result.postContext))
                static_cast<GUIWindow_Dialogue *>(pDialogueWindow.get())->refreshMM8ScriptedTopics(*result.postContext);
            return;
        }

        if (newTopic != DIALOGUE_MAIN) {
            std::vector<DialogueId> topics = listNPCDialogueOptions(newTopic);
            ((GUIWindow_Dialogue*)pDialogueWindow.get())->setDisplayedDialogueType(newTopic);
            pDialogueWindow->DeleteButtons();
            if (engine->gameTitle() == GameTitle::MM6) {
                pBtn_ExitCancel = mm6::createNpcDialogueExitButton(pDialogueWindow.get());
            } else if (engine->gameTitle() == GameTitle::MM8) {
                pBtn_ExitCancel = createMM8DialogueExitButton(pDialogueWindow.get(), "NpcDialogue_Exit", localization->str(LSTR_EXIT_DIALOGUE));
            } else {
                pBtn_ExitCancel = pDialogueWindow->CreateButton("NpcDialogue_Exit", {471, 445}, {0xA9u, 0x23u}, BUTTON_TYPE_NORMAL, 0, UIMSG_Escape, 0,
                                                                INPUT_ACTION_INVALID, localization->str(LSTR_EXIT_DIALOGUE), {ui_exit_cancel_button_background});
            }

            for (int i = 0; i < topics.size(); i++) {
                if (engine->gameTitle() == GameTitle::MM6) {
                    mm6::createNpcDialogueOptionButton(pDialogueWindow.get(), i, topics[i], 160 + i * 30, 30);
                } else {
                    pDialogueWindow->CreateButton(fmt::format("NpcDialogue_Option{}", i), {480, 160 + i * 30}, {140, 30}, BUTTON_TYPE_NORMAL, 0,
                                                  UIMSG_SelectNPCDialogueOption, std::to_underlying(topics[i]), INPUT_ACTION_INVALID, "");
                }
            }
            pDialogueWindow->setKeyboardControlGroup(topics.size(), false, 0, 1);

            pDialogueWindow->CreateCharacterButtons();
        }
        return;
    }

    if (option == DIALOGUE_13_hiring_related) {
        if (!speakingNPC->Hired() && engine->gameTitle() == GameTitle::MM6) {
            mm6::showStreetNpcJoinTopics(pDialogueWindow.get(), *speakingNPC);
            dialogue_show_profession_details = false;
        } else if (!speakingNPC->Hired()) {
            BuildHireableNpcDialogue();
            dialogue_show_profession_details = false;
        } else {
            for (unsigned i = 0; i < (signed int)pNPCStats->uNumNewNPCs; ++i) {
                if (pNPCStats->pNPCData[i].Hired() && speakingNPC->name == pNPCStats->pNPCData[i].name)
                    pNPCStats->pNPCData[i].flags &= ~NPC_HIRED;
            }
            if (ascii::noCaseEquals(pParty->pHirelings[0].name, speakingNPC->name)) { // TODO(captainurist): #unicode this is not ascii
                pParty->pHirelings[0] = NPCData();
            } else if (ascii::noCaseEquals(pParty->pHirelings[1].name, speakingNPC->name)) { // TODO(captainurist): #unicode this is not ascii
                pParty->pHirelings[1] = NPCData();
            }
            pParty->hirelingScrollPosition = 0;
            pParty->CountHirelings();
            engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 1, 0);
        }
        return;
    }

    selectSpecialNPCTopicSelection(option, speakingNPC);

    if (option == DIALOGUE_HIRE_FIRE) {
        if (speakingNPC->Hired()) {
            if (currentSpeakingActor && currentSpeakingActor->npcId >= 0) {
                currentSpeakingActor->aiState = Removed;
            }
        }
    }
}
