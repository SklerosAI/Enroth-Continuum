#include <algorithm>
#include <limits>
#include <string>
#include <utility>
#include <vector>

#include "GUI/UI/Houses/Training.h"

#include "GUI/UI/UIStatusBar.h"
#include "GUI/GUIFont.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIMessageQueue.h"

#include "Engine/Localization.h"
#include "Engine/PriceCalculator.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Party.h"
#include "Engine/Engine.h"
#include "Engine/MM8/MM8CharacterClass.h"
#include "Engine/MM8/MM8ServiceRules.h"

static constexpr IndexedArray<int, HOUSE_FIRST_TRAINING_HALL, HOUSE_LAST_TRAINING_HALL> trainingHallMaxLevels = {
    {HOUSE_TRAINING_HALL_EMERALD_ISLAND, 5},
    {HOUSE_TRAINING_HALL_HARMONDALE, 15},
    {HOUSE_TRAINING_HALL_ERATHIA, 25},
    {HOUSE_TRAINING_HALL_TULAREAN_FOREST, 25},
    {HOUSE_TRAINING_HALL_CELESTE, 200},
    {HOUSE_TRAINING_HALL_PIT, 200},
    {HOUSE_TRAINING_HALL_MOUNT_NIGHON, std::numeric_limits<int>::max()}, // no limit
    {HOUSE_TRAINING_HALL_TATALIA, 50},
    {HOUSE_TRAINING_HALL_AVLEE, 50},
    {HOUSE_TRAINING_HALL_STONE_CITY, 100},
};

static int trainingMaxLevel(HouseId houseId) {
    if (engine->gameTitle() == GameTitle::MM8)
        return mm8::serviceRules().trainingMaxLevels.at(std::to_underlying(houseId));
    return trainingHallMaxLevels[houseId];
}

/**
 * @offset 0x4B5573
 */
static int mm8TrainingCost(const Character &character, const HouseData &house) {
    if (character.experience < 1000ull * character.uLevel * (character.uLevel + 1) / 2)
        return 0;
    const int classFactor = mm8::characterClassForm(character).rules.trainingFactor;
    const int price = character.uLevel * house.fPriceMultiplier * classFactor;
    return std::max(PriceCalculator::applyMerchantDiscount(&character, price), price / 3);
}

static int trainingCost(const Character &character, const HouseData &house) {
    if (engine->gameTitle() == GameTitle::MM8)
        return mm8TrainingCost(character, house);
    return PriceCalculator::trainingCostForPlayer(&character, house);
}

void GUIWindow_Training::mainDialogue() {
    if (!checkIfPlayerCanInteract()) {
        return;
    }

    int pPrice = trainingCost(pParty->activeCharacter(), houseTable[houseId()]);
    uint64_t expForNextLevel = 1000ull * pParty->activeCharacter().uLevel * (pParty->activeCharacter().uLevel + 1) / 2;
    std::string trainText = "";

    if (pParty->activeCharacter().uLevel >= trainingMaxLevel(houseId())) {
        trainText = fmt::format("{}\n \n{}", localization->str(LSTR_WITH_YOUR_SKILLS_YOU_SHOULD_BE_WORKING), localization->str(LSTR_SORRY_BUT_WE_ARE_UNABLE_TO_TRAIN_YOU));
    } else if (pParty->activeCharacter().experience < expForNextLevel) {
        uint64_t expDelta = expForNextLevel - pParty->activeCharacter().experience;
        trainText = localization->format(LSTR_YOU_NEED_D_MORE_EXPERIENCE_TO_TRAIN_TO, expDelta, pParty->activeCharacter().uLevel + 1);
    } else {
        trainText = localization->format(LSTR_TRAIN_TO_LEVEL_D_FOR_D_GOLD, pParty->activeCharacter().uLevel + 1, pPrice);
    }

    std::vector<std::string> optionsText = {trainText, localization->str(LSTR_LEARN_SKILLS)};

    drawOptions(optionsText, colorTable.Sunflower);
}

void GUIWindow_Training::trainDialogue() {
    int pPrice = trainingCost(pParty->activeCharacter(), houseTable[houseId()]);
    uint64_t expForNextLevel = 1000ull * pParty->activeCharacter().uLevel * (pParty->activeCharacter().uLevel + 1) / 2;

    if (!checkIfPlayerCanInteract()) {
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 1, 0);
        return;
    }

    if (pParty->activeCharacter().uLevel < trainingMaxLevel(houseId())) {
        if (pParty->activeCharacter().experience >= expForNextLevel) {
            if (pParty->GetGold() >= pPrice) {
                pParty->TakeGold(pPrice);
                playHouseSound(houseId(), HOUSE_SOUND_TRAINING_TRAIN);
                pParty->activeCharacter().uLevel++;
                pParty->activeCharacter().uSkillPoints += pParty->activeCharacter().uLevel / 10 + 5;
                pParty->activeCharacter().health = pParty->activeCharacter().GetMaxHealth();
                pParty->activeCharacter().mana = pParty->activeCharacter().GetMaxMana();
                int maxLevelStepsBefore = *std::max_element(_charactersTrainedLevels.begin(), _charactersTrainedLevels.end());
                _charactersTrainedLevels[pParty->activeCharacterIndex()]++;
                int maxLevelStepsAfter = *std::max_element(_charactersTrainedLevels.begin(), _charactersTrainedLevels.end());
                if (maxLevelStepsAfter > maxLevelStepsBefore) {
                    Duration trainingTime;
                    if (engine->gameTitle() == GameTitle::MM8) {
                        const CivilTime now = pParty->GetPlayingTime().toCivilTime();
                        trainingTime = Duration::fromMinutes(mm8::restMinutesUntilDawn(now.hour, now.minute)) + Duration::fromHours(4);
                    } else {
                        trainingTime = timeUntilDawn() + Duration::fromHours(4);
                        if (houseId() == HOUSE_TRAINING_HALL_PIT || houseId() == HOUSE_TRAINING_HALL_MOUNT_NIGHON)
                            trainingTime += Duration::fromHours(12);
                    }
                    restAndHeal(trainingTime + Duration::fromDays(7));
                    if (uCurrentlyLoadedLevelType == LEVEL_OUTDOOR) {
                        pOutdoor->SetFog();
                    }
                }
                pParty->activeCharacter().playReaction(SPEECH_LEVEL_UP);

                engine->_statusBar->setEvent(LSTR_S_IS_NOW_LEVEL_LU_AND_HAS_EARNED_LU, pParty->activeCharacter().name,
                                    pParty->activeCharacter().uLevel, pParty->activeCharacter().uLevel / 10 + 5);

                engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 1, 0);
                return;
            }

            engine->_statusBar->setEvent(LSTR_YOU_DONT_HAVE_ENOUGH_GOLD);
            playHouseSound(houseId(), HOUSE_SOUND_TRAINING_NOT_ENOUGH_GOLD);
            engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 1, 0);
            return;
        }
    }

    playHouseSound(houseId(), HOUSE_SOUND_TRAINING_CANT_TRAIN);
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 1, 0);
    return;
}

GUIWindow_Training::GUIWindow_Training(HouseId houseId) : GUIWindow_House(houseId) {
    _charactersTrainedLevels.resize(pParty->pCharacters.size());
    std::fill(_charactersTrainedLevels.begin(), _charactersTrainedLevels.end(), 0);
}

void GUIWindow_Training::houseDialogueOptionSelected(DialogueId option) {
    _currentDialogue = option;
    if (IsSkillLearningDialogue(option)) {
        learnSelectedSkill(GetLearningDialogueSkill(option));
    }
}

void GUIWindow_Training::houseSpecificDialogue() {
    // TODO(pskelton): check this behaviour
    if (!pParty->hasActiveCharacter()) {  // avoid nzi
        pParty->setActiveToFirstCanAct();
    }

    switch (_currentDialogue) {
      case DIALOGUE_MAIN:
        mainDialogue();
        break;
      case DIALOGUE_TRAINING_HALL_TRAIN:
        trainDialogue();
        break;
      case DIALOGUE_LEARN_SKILLS:
        learnSkillsDialogue(colorTable.Sunflower);
        break;
      default:
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 1, 0);
        break;
    }
}

std::vector<DialogueId> GUIWindow_Training::listDialogueOptions() {
    switch (_currentDialogue) {
      case DIALOGUE_MAIN:
        return {DIALOGUE_TRAINING_HALL_TRAIN, DIALOGUE_LEARN_SKILLS};
      case DIALOGUE_LEARN_SKILLS:
        if (engine->gameTitle() == GameTitle::MM8)
            return mm8TaughtSkillDialogues();
        return {DIALOGUE_LEARN_ARMSMASTER, DIALOGUE_LEARN_BODYBUILDING};
      default:
        return {};
    }
}

void GUIWindow_Training::updateDialogueOnEscape() {
    if (IsSkillLearningDialogue(_currentDialogue)) {
        _currentDialogue = DIALOGUE_LEARN_SKILLS;
        return;
    }
    if (_currentDialogue == DIALOGUE_MAIN) {
        _currentDialogue = DIALOGUE_NULL;
        return;
    }
    _currentDialogue = DIALOGUE_MAIN;
}
