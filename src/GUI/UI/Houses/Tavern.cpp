#include "Tavern.h"

#include <algorithm>
#include <string>
#include <vector>

#include "GUI/UI/UIStatusBar.h"
#include "GUI/GUIFont.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIMessageQueue.h"

#include "Engine/Data/HouseEnumFunctions.h"
#include "Engine/AssetsManager.h"
#include "Engine/Localization.h"
#include "Engine/PriceCalculator.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Party.h"
#include "Engine/mm7_data.h"
#include "Engine/Engine.h"
#include "Engine/MM8/MM8ArcomageRules.h"

#include "Arcomage/Arcomage.h"
#include "Engine/Graphics/Viewport.h"

#include "Media/MediaPlayer.h"

/**
 * @param character                     Character whose Merchant skill supplies the discount.
 * @param base                          Price before the merchant discount, as MM8-Rel.exe truncates it.
 * @return                              What MM8-Rel.exe charges for it.
 */
static int mm8TavernPrice(const Character &character, int base) {
    return std::max(1, std::max(PriceCalculator::applyMerchantDiscount(&character, base), base / 3));
}

static float mm8Square(const HouseData &house) {
    return house.fPriceMultiplier * house.fPriceMultiplier;
}

static bool offersArcomage(HouseId house) {
    return engine->gameTitle() == GameTitle::MM8 ? mm8::isArcomageTavern(house) : house != HOUSE_TAVERN_EMERALD_ISLAND;
}

static bool hasArcomageDeck() {
    // MM8's tavern supplies the house deck; it has no deck quest item.
    return engine->gameTitle() == GameTitle::MM8 || pParty->hasItem(ITEM_QUEST_ARCOMAGE_DECK);
}

/**
 * @offset 0x4B8D57
 */
static int roomCost(const Character &character, const HouseData &house) {
    if (engine->gameTitle() == GameTitle::MM8)
        return mm8TavernPrice(character, static_cast<int>(static_cast<double>(mm8Square(house)) * 0.1f));
    return PriceCalculator::tavernRoomCostForPlayer(&character, house);
}

static int foodCost(const Character &character, const HouseData &house) {
    if (engine->gameTitle() == GameTitle::MM8)
        return mm8TavernPrice(character, static_cast<int>(static_cast<double>(mm8Square(house)) * house.fPriceMultiplier * 0.01f));
    return PriceCalculator::tavernFoodCostForPlayer(&character, house);
}

void GUIWindow_Tavern::mainDialogue() {
    if (!checkIfPlayerCanInteract()) {
        return;
    }

    int pPriceRoom = roomCost(pParty->activeCharacter(), houseTable[houseId()]);
    int pPriceFood = foodCost(pParty->activeCharacter(), houseTable[houseId()]);
    int foodNum = houseTable[houseId()].fPriceMultiplier;

    std::vector<std::string> optionsText = {localization->format(LSTR_RENT_ROOM_FOR_D_GOLD, pPriceRoom),
                                            localization->format(LSTR_FILL_PACKS_TO_D_DAYS_FOR_D_GOLD, foodNum, pPriceFood),
                                            localization->str(LSTR_LEARN_SKILLS)};

    if (offersArcomage(houseId())) {
        optionsText.push_back(localization->str(LSTR_PLAY_ARCOMAGE));
    }

    drawOptions(optionsText, colorTable.PaleCanary);
}

void GUIWindow_Tavern::arcomageMainDialogue() {
    if (!checkIfPlayerCanInteract()) {
        return;
    }

    std::vector<std::string> optionsText = {localization->str(LSTR_RULES), localization->str(LSTR_VICTORY_CONDITIONS)};
    if (hasArcomageDeck())
        optionsText.push_back(localization->str(LSTR_PLAY));
    if (engine->gameTitle() == GameTitle::MM7 || engine->gameTitle() == GameTitle::MM8)
        optionsText.push_back("Championship progress");

    drawOptions(optionsText, colorTable.PaleCanary);
}

void GUIWindow_Tavern::arcomageRulesDialogue() {
    DrawDialoguePanel(pNPCTopics[engine->gameTitle() == GameTitle::MM8 ? 135 : 354].pText);
}

void GUIWindow_Tavern::arcomageVictoryCondDialogue() {
    const int topic = engine->gameTitle() == GameTitle::MM8 ?
        136 + static_cast<int>(houseId()) - mm8::kFirstArcomageTavern : arcomageTopicForTavern(houseId());
    DrawDialoguePanel(pNPCTopics[topic].pText);
}

void GUIWindow_Tavern::arcomageResultDialogue() {
    Recti dialog_window = this->frameRect;
    dialog_window.x = SIDE_TEXT_BOX_POS_X;
    dialog_window.w = SIDE_TEXT_BOX_WIDTH;

    if (!hasArcomageDeck()) {
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 1, 0);
        return;
    }

    if (pArcomageGame->_gameInProgress == true) {
        return;
    }
    std::string pText;
    if (pArcomageGame->_gameWinner) {
        if (pArcomageGame->_gameWinner == 1) {
            pText = localization->str(LSTR_YOU_WON);
        } else {
            pText = localization->str(LSTR_YOU_LOST);
        }
    } else {
        pText = localization->str(LSTR_A_TIE);
    }
    int vertMargin = (SIDE_TEXT_BOX_BODY_TEXT_HEIGHT - assets->pFontArrus->CalcTextHeight(pText, dialog_window.w, 0)) / 2 + SIDE_TEXT_BOX_BODY_TEXT_OFFSET;
    DrawTitleText(assets->pFontArrus.get(), 0, vertMargin, colorTable.PaleCanary, pText, 3, dialog_window);
}

void GUIWindow_Tavern::restDialogue() {
    int pPriceRoom = roomCost(pParty->activeCharacter(), houseTable[houseId()]);

    if (pParty->GetGold() >= pPriceRoom) {
        pParty->TakeGold(pPriceRoom);
        playHouseSound(houseId(), HOUSE_SOUND_TAVERN_RENT_ROOM);
        _currentDialogue = DIALOGUE_NULL;
        houseDialogueGoBack();
        playHouseGoodbyeSpeech();
        pMediaPlayer->Unload();

        engine->_messageQueue->addMessageCurrentFrame(UIMSG_RentRoom, std::to_underlying(houseId()), 1);
        window_SpeakInHouse = nullptr;
        return;
    }
    engine->_statusBar->setEvent(LSTR_YOU_DONT_HAVE_ENOUGH_GOLD);
    playHouseSound(houseId(), HOUSE_SOUND_TAVERN_NOT_ENOUGH_GOLD);
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 1, 0);
}

void GUIWindow_Tavern::buyFoodDialogue() {
    int pPriceFood = foodCost(pParty->activeCharacter(), houseTable[houseId()]);

    if ((double)pParty->GetFood() >= houseTable[houseId()].fPriceMultiplier) {
        engine->_statusBar->setEvent(LSTR_YOUR_PACKS_ARE_ALREADY_FULL);
        if (pParty->hasActiveCharacter()) {
            pParty->activeCharacter().playReaction(SPEECH_PACKS_FULL);
        }
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 1, 0);
        return;
    }
    if (pParty->GetGold() >= pPriceFood) {
        pParty->TakeGold(pPriceFood);
        pParty->SetFood(houseTable[houseId()].fPriceMultiplier);
        playHouseSound(houseId(), HOUSE_SOUND_TAVERN_BUY_FOOD);
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 1, 0);
        return;
    }
    engine->_statusBar->setEvent(LSTR_YOU_DONT_HAVE_ENOUGH_GOLD);
    playHouseSound(houseId(), HOUSE_SOUND_TAVERN_NOT_ENOUGH_GOLD);
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 1, 0);
}

void GUIWindow_Tavern::houseDialogueOptionSelected(DialogueId option) {
    _currentDialogue = option;
    if (option == DIALOGUE_TAVERN_ARCOMAGE_RESULT) {
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_PlayArcomage, 0, 0);
    } else if (IsSkillLearningDialogue(option)) {
        learnSelectedSkill(GetLearningDialogueSkill(option));
    }
}

void GUIWindow_Tavern::houseSpecificDialogue() {
    // TODO(pskelton): check this behaviour
    if (!pParty->hasActiveCharacter()) {  // avoid nzi
        pParty->setActiveToFirstCanAct();
    }

    switch (_currentDialogue) {
      case DIALOGUE_MAIN:
        mainDialogue();
        break;
      case DIALOGUE_TAVERN_ARCOMAGE_MAIN:
        arcomageMainDialogue();
        break;
      case DIALOGUE_TAVERN_ARCOMAGE_RULES:
        arcomageRulesDialogue();
        break;
      case DIALOGUE_TAVERN_ARCOMAGE_VICTORY_CONDITIONS:
        arcomageVictoryCondDialogue();
        break;
      case DIALOGUE_TAVERN_ARCOMAGE_RESULT:
        arcomageResultDialogue();
        break;
      case DIALOGUE_TAVERN_ARCOMAGE_PROGRESS:
        DrawDialoguePanel(arcomageChampionshipText());
        break;
      case DIALOGUE_TAVERN_REST:
        restDialogue();
        break;
      case DIALOGUE_TAVERN_BUY_FOOD:
        buyFoodDialogue();
        break;
      case DIALOGUE_LEARN_SKILLS:
        learnSkillsDialogue(colorTable.PaleCanary);
        break;
      default:
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 1, 0);
        break;
    }
}

std::vector<DialogueId> GUIWindow_Tavern::listDialogueOptions() {
    switch (_currentDialogue) {
      case DIALOGUE_MAIN:
        if (!offersArcomage(houseId())) {
            return {DIALOGUE_TAVERN_REST, DIALOGUE_TAVERN_BUY_FOOD, DIALOGUE_LEARN_SKILLS};
        } else {
            return {DIALOGUE_TAVERN_REST, DIALOGUE_TAVERN_BUY_FOOD, DIALOGUE_LEARN_SKILLS, DIALOGUE_TAVERN_ARCOMAGE_MAIN};
        }
      case DIALOGUE_LEARN_SKILLS:
        if (engine->gameTitle() == GameTitle::MM8)
            return mm8TaughtSkillDialogues();
        return {DIALOGUE_LEARN_STEALING, DIALOGUE_LEARN_TRAP_DISARM, DIALOGUE_LEARN_PERCEPTION};
      case DIALOGUE_TAVERN_ARCOMAGE_MAIN: {
        std::vector<DialogueId> options = {DIALOGUE_TAVERN_ARCOMAGE_RULES, DIALOGUE_TAVERN_ARCOMAGE_VICTORY_CONDITIONS};
        if (hasArcomageDeck())
            options.push_back(DIALOGUE_TAVERN_ARCOMAGE_RESULT);
        if (engine->gameTitle() == GameTitle::MM7 || engine->gameTitle() == GameTitle::MM8)
            options.push_back(DIALOGUE_TAVERN_ARCOMAGE_PROGRESS);
        return options;
      }
      default:
        return {};
    }
}

void GUIWindow_Tavern::updateDialogueOnEscape() {
    if (IsSkillLearningDialogue(_currentDialogue)) {
        _currentDialogue = DIALOGUE_LEARN_SKILLS;
        return;
    }
    if (_currentDialogue == DIALOGUE_TAVERN_ARCOMAGE_RULES ||
        _currentDialogue == DIALOGUE_TAVERN_ARCOMAGE_VICTORY_CONDITIONS ||
        _currentDialogue == DIALOGUE_TAVERN_ARCOMAGE_RESULT ||
        _currentDialogue == DIALOGUE_TAVERN_ARCOMAGE_PROGRESS) {
        _currentDialogue = DIALOGUE_TAVERN_ARCOMAGE_MAIN;
        return;
    }
    if (_currentDialogue == DIALOGUE_MAIN) {
        _currentDialogue = DIALOGUE_NULL;
        return;
    }
    _currentDialogue = DIALOGUE_MAIN;
}
