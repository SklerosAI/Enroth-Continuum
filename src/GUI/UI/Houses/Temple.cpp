#include "Temple.h"

#include <algorithm>
#include <string>
#include <vector>

#include "GUI/UI/UIStatusBar.h"
#include "GUI/GUIFont.h"
#include "GUI/GUIMessageQueue.h"

#include "Engine/Localization.h"
#include "Engine/PriceCalculator.h"
#include "Engine/LocationInfo.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/Spells/CastSpellInfo.h"
#include "Engine/Party.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Engine.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/MM8/MM8ServiceFeedback.h"

#include "Media/Audio/AudioPlayer.h"

/**
 * @offset 0x4B8B1D
 */
static int mm8HealingCost(const Character &character, float priceMultiplier) {
    Condition condition = character.GetMajorConditionIdx();
    int days = 0;
    int factor = 1;
    if (condition == CONDITION_DEAD || condition == CONDITION_PETRIFIED || condition == CONDITION_ERADICATED) {
        factor = condition == CONDITION_ERADICATED ? 10 : 5;
        days = character.GetConditionDaysPassed(condition);
    } else {
        for (int i = 0; i <= 13; i++)
            days = std::max(days, character.GetConditionDaysPassed(static_cast<Condition>(i)));
        days = std::max(days, 1);
    }
    return std::max(1, static_cast<int>(static_cast<double>(days) * factor * priceMultiplier) * (100 - PriceCalculator::playerMerchant(&character)) / 100); // MM8-Rel.exe has no upper limit.
}

static int healingCost(const Character &character, float priceMultiplier) {
    if (engine->gameTitle() == GameTitle::MM8)
        return mm8HealingCost(character, priceMultiplier);
    return PriceCalculator::templeHealingCostForPlayer(&character, priceMultiplier);
}

void GUIWindow_Temple::mainDialogue() {
    int price = healingCost(pParty->activeCharacter(), houseTable[houseId()].fPriceMultiplier);
    std::string healString = fmt::format("{} {} {}", localization->str(LSTR_HEAL), price, localization->str(LSTR_GOLD));
    std::vector<std::string> optionsText = {isPlayerHealableByTemple(pParty->activeCharacter()) ? healString : "",
                                            localization->str(LSTR_DONATE), localization->str(LSTR_LEARN_SKILLS)};

    drawOptions(optionsText, colorTable.PaleCanary);
}

void GUIWindow_Temple::healDialogue() {
    Character &character = pParty->activeCharacter();
    if (!isPlayerHealableByTemple(character)) {
        return;
    }

    int price = healingCost(character, houseTable[houseId()].fPriceMultiplier);
    if (pParty->GetGold() < price) {
        engine->_statusBar->setEvent(LSTR_YOU_DONT_HAVE_ENOUGH_GOLD);
        playHouseSound(houseId(), HOUSE_SOUND_GENERAL_NOT_ENOUGH_GOLD);
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 1, 0);
        return;
    }

    bool keepZombie = isEvilTemple() && character.IsZombie();
    bool makeZombie = isEvilTemple() && !keepZombie && character.classType != CLASS_LICH &&
                      character.conditions.hasAny({CONDITION_ERADICATED, CONDITION_PETRIFIED, CONDITION_DEAD});

    for (Condition condition : allConditions())
        if (condition != CONDITION_ZOMBIE || !keepZombie)
            character.ResetCondition(condition);
    if (makeZombie)
        character.SetCondition(CONDITION_ZOMBIE, 0);
    pParty->TakeGold(price);
    character.health = character.GetMaxHealth();
    character.mana = character.GetMaxMana();
    pAudioPlayer->playExclusiveSound(engine->gameTitle() == GameTitle::MM8 ? mm8::kTempleHealingSound : SOUND_heal);
    character.playReaction(SPEECH_TEMPLE_HEAL);
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 1, 0);
}

void GUIWindow_Temple::donateDialogue() {
    int price = houseTable[houseId()].fPriceMultiplier;
    if (pParty->GetGold() >= price) {
        pParty->TakeGold(price);
        LocationInfo *ddm = &currentLocationInfo();

        if (ddm->reputation > -5) {
            ddm->reputation -= 1;
        }
        int day = pParty->uCurrentDayOfMonth % 7;
        if (engine->gameTitle() == GameTitle::MM8) {
            int &donations = _templeSpellCounter[pParty->activeCharacterIndex()];
            if (donations >= day) {
                pushTempleSpell(*mm8::engineSpell(86)); // Hour of Power, whatever the reputation.
                donations = 0;
            } else {
                donations++;
            }
        } else {
            int counter = _templeSpellCounter[pParty->activeCharacterIndex()] % 7;
            if (counter == day) {
                if (ddm->reputation <= -5) {
                    pushTempleSpell(SPELL_AIR_WIZARD_EYE);
                }
                if (ddm->reputation <= -10) {
                    pushTempleSpell(SPELL_SPIRIT_PRESERVATION);
                }
                if (ddm->reputation <= -15) {
                    pushTempleSpell(SPELL_BODY_PROTECTION_FROM_MAGIC);
                }
                if (ddm->reputation <= -20) {
                    pushTempleSpell(SPELL_LIGHT_HOUR_OF_POWER);
                }
                if (ddm->reputation <= -25) {
                    pushTempleSpell(SPELL_LIGHT_DAY_OF_PROTECTION);
                }
            }
            _templeSpellCounter[pParty->activeCharacterIndex()]++;
        }
        pParty->activeCharacter().playReaction(SPEECH_TEMPLE_DONATE);
        engine->_statusBar->setEvent(LSTR_THANK_YOU);
    } else {
        engine->_statusBar->setEvent(LSTR_YOU_DONT_HAVE_ENOUGH_GOLD);
        if (engine->gameTitle() == GameTitle::MM8)
            playHouseSound(houseId(), HOUSE_SOUND_GENERAL_NOT_ENOUGH_GOLD); // MM8-Rel.exe 0x4B80E3.
    }
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 1, 0);
}

GUIWindow_Temple::GUIWindow_Temple(HouseId houseId) : GUIWindow_House(houseId) {
    _templeSpellCounter.resize(pParty->pCharacters.size());
    std::fill(_templeSpellCounter.begin(), _templeSpellCounter.end(), 0);
}

void GUIWindow_Temple::houseDialogueOptionSelected(DialogueId option) {
    // A second queued MM8 Heal can outlive its visible option after the first transaction restores the member.
    if (engine->gameTitle() == GameTitle::MM8 && option == DIALOGUE_TEMPLE_HEAL &&
        (!pParty->hasActiveCharacter() || !isPlayerHealableByTemple(pParty->activeCharacter())))
        return;
    _currentDialogue = option;
    if (IsSkillLearningDialogue(option)) {
        learnSelectedSkill(GetLearningDialogueSkill(option));
    }
}

void GUIWindow_Temple::houseSpecificDialogue() {
    // TODO(pskelton): check this behaviour
    if (!pParty->hasActiveCharacter()) {  // avoid nzi
        pParty->setActiveToFirstCanAct();
    }

    switch (_currentDialogue) {
      case DIALOGUE_MAIN:
        mainDialogue();
        break;
      case DIALOGUE_TEMPLE_HEAL:
        healDialogue();
        break;
      case DIALOGUE_TEMPLE_DONATE:
        donateDialogue();
        break;
      case DIALOGUE_LEARN_SKILLS:
        learnSkillsDialogue(colorTable.PaleCanary);
        break;
      default:
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 1, 0);
        break;
    }
}

std::vector<DialogueId> GUIWindow_Temple::listDialogueOptions() {
    switch (_currentDialogue) {
      case DIALOGUE_MAIN:
        return {DIALOGUE_TEMPLE_HEAL, DIALOGUE_TEMPLE_DONATE, DIALOGUE_LEARN_SKILLS};
      case DIALOGUE_LEARN_SKILLS:
        if (engine->gameTitle() == GameTitle::MM8)
            return mm8TaughtSkillDialogues();
        return {DIALOGUE_LEARN_UNARMED, DIALOGUE_LEARN_DODGE, DIALOGUE_LEARN_MERCHANT};
      default:
        return {};
    }
}

void GUIWindow_Temple::updateDialogueOnEscape() {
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

void GUIWindow_Temple::playHouseGoodbyeSpeech() {
    playHouseSound(houseId(), HOUSE_SOUND_TEMPLE_GOODBYE);
}

bool GUIWindow_Temple::isPlayerHealableByTemple(const Character &player) const {
    if (player.health >= player.GetMaxHealth() && player.mana >= player.GetMaxMana() && player.GetMajorConditionIdx() == CONDITION_GOOD) {
        // fully healthy
        return false;
    } else if (player.GetMajorConditionIdx() == CONDITION_ZOMBIE) {
        // zombie cant be healed at these tmeples
        return !isEvilTemple();
    }

    return true;
}

bool GUIWindow_Temple::isEvilTemple() const {
    if (engine->gameTitle() == GameTitle::MM8)
        return false; // MM8-Rel.exe's temples clear every condition, zombie included.
    return houseId() == HOUSE_TEMPLE_DEYJA || houseId() == HOUSE_TEMPLE_PIT || houseId() == HOUSE_TEMPLE_MOUNT_NIGHON;
}
