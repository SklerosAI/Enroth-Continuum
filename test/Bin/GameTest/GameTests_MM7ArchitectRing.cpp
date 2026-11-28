#include <algorithm>
#include <array>
#include <string>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/Mods/ArcomageArtifacts.h"
#include "Engine/Mods/MinotaurCleric.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/ItemEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/NPCTable.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/NPCTopics.h"
#include "GUI/UI/UICharacter.h"
#include "GUI/UI/UIHouses.h"

namespace {

void equipRing(Character &character) {
    Item ring(ITEM_ARTIFACT_ARCHITECTS_RING);
    ring.SetIdentified();
    ASSERT_TRUE(character.inventory.equip(ITEM_SLOT_RING1, ring));
}

void teachAlchemy(Mastery mastery) {
    const int event = 200 + static_cast<int>(SKILL_ALCHEMY) * 3 + static_cast<int>(mastery) - 2;
    for (NPCData &teacher : pNPCStats->pNPCData) {
        const std::array events = {teacher.dialogue_1_evt_id, teacher.dialogue_2_evt_id, teacher.dialogue_3_evt_id,
                                   teacher.dialogue_4_evt_id, teacher.dialogue_5_evt_id, teacher.dialogue_6_evt_id};
        auto found = std::ranges::find(events, event);
        if (found == events.end())
            continue;
        DialogueId line = static_cast<DialogueId>(static_cast<int>(DIALOGUE_SCRIPTED_LINE_1) + (found - events.begin()));
        ASSERT_EQ(handleScriptedNPCTopicSelection(line, &teacher), DIALOGUE_MASTERY_TEACHER_OFFER);
        npcDialogueOptionString(DIALOGUE_MASTERY_TEACHER_LEARN, &teacher);
        selectSpecialNPCTopicSelection(DIALOGUE_MASTERY_TEACHER_LEARN, &teacher);
        return;
    }
    FAIL() << "Native Alchemy teacher not found";
}

void leaveHouse(EngineController &game) {
    for (int n = 0; n < 4 && current_screen_type != SCREEN_GAME; ++n) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
    }
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

} // namespace

GAME_TEST(MM7ArchitectRing, LearnedUtilityBonusesEquipmentAndTransfer) {
    game.startNewGame();
    Character &first = pParty->pCharacters[0];
    Character &second = pParty->pCharacters[1];
    first.inventory.clear();
    second.inventory.clear();
    for (Skill skill : allVisibleSkills()) {
        first.setSkillValue(skill, CombinedSkillValue(3, MASTERY_NOVICE));
        second.setSkillValue(skill, CombinedSkillValue(3, MASTERY_NOVICE));
    }
    std::array<int, 39> before{};
    for (Skill skill : allVisibleSkills())
        before[static_cast<int>(skill)] = first.getActualSkillValue(skill).level();
    equipRing(first);
    constexpr std::array utility = {SKILL_ITEM_ID, SKILL_MONSTER_ID, SKILL_MERCHANT, SKILL_REPAIR,
        SKILL_BODYBUILDING, SKILL_MEDITATION, SKILL_PERCEPTION, SKILL_TRAP_DISARM, SKILL_STEALING, SKILL_ALCHEMY, SKILL_LEARNING};
    for (Skill skill : allVisibleSkills()) {
        SCOPED_TRACE(static_cast<int>(skill));
        const bool applies = std::ranges::find(utility, skill) != utility.end();
        EXPECT_EQ(first.getActualSkillValue(skill).level(), before[static_cast<int>(skill)] + (applies ? 5 : 0));
        EXPECT_EQ(first.getSkillValue(skill), CombinedSkillValue(3, MASTERY_NOVICE));
        EXPECT_EQ(second.getActualSkillValue(skill).level(), 3);
    }
    first.setSkillValue(SKILL_ALCHEMY, CombinedSkillValue::none());
    EXPECT_EQ(first.getActualSkillValue(SKILL_ALCHEMY), CombinedSkillValue::none());
    first.inventory.entry(ITEM_SLOT_RING1)->flags |= ITEM_BROKEN;
    EXPECT_EQ(first.maxSkillMastery(SKILL_ALCHEMY), minotaur::masteryCap(first.classType, SKILL_ALCHEMY));
    EXPECT_EQ(first.getActualSkillValue(SKILL_REPAIR).level(), before[static_cast<int>(SKILL_REPAIR)]);
    first.inventory.entry(ITEM_SLOT_RING1)->flags &= ~ITEM_BROKEN;
    Item transferred = first.inventory.take(first.inventory.entry(ITEM_SLOT_RING1));
    ASSERT_TRUE(second.inventory.equip(ITEM_SLOT_RING1, transferred));
    EXPECT_EQ(first.getActualSkillValue(SKILL_REPAIR).level(), before[static_cast<int>(SKILL_REPAIR)]);
    EXPECT_EQ(second.getActualSkillValue(SKILL_REPAIR).level(), 8);
    EXPECT_EQ(second.maxSkillMastery(SKILL_ALCHEMY), MASTERY_GRANDMASTER);
    EXPECT_EQ(pItemTable->items[ITEM_ARTIFACT_ARCHITECTS_RING].rarity, RARITY_ARTIFACT);
    EXPECT_FALSE(transferred.canSellRepairIdentifyAt(HOUSE_MAGIC_SHOP_EMERALD_ISLAND));
    EXPECT_EQ(engine->resources()->iconSize(arcomage::architectIcon), Sizei(32, 32));
    EXPECT_EQ(engine->resources()->icon(arcomage::architectIcon).size(), Sizei(32, 32));
}

GAME_TEST(MM7ArchitectRing, KnightBuysAlchemyAndPaysOrdinarySkillPoints) {
    engine->config->debug.NoMargaret.setValue(true);
    game.startNewGame();
    pParty->setActiveCharacterIndex(0);
    Character &knight = pParty->pCharacters[0];
    ASSERT_EQ(knight.classType, CLASS_KNIGHT);
    ASSERT_EQ(minotaur::masteryCap(knight.classType, SKILL_ALCHEMY), MASTERY_NONE);
    knight.inventory.clear();
    equipRing(knight);
    pParty->SetGold(10000);
    // Enter the ordinary shop UI and buy the advertised skill at its normal price.
    game.runGameRoutine([&] {
        ASSERT_TRUE(enterHouse(HOUSE_ALCHEMY_SHOP_EMERALD_ISLAND));
        createHouseUI(HOUSE_ALCHEMY_SHOP_EMERALD_ISLAND);
    });
    game.tick();
    ASSERT_TRUE(window_SpeakInHouse);
    game.pressGuiButton("HouseDialogue_Option3");
    game.tick();
    const auto options = window_SpeakInHouse->listDialogueOptions();
    auto alchemy = std::ranges::find(options, DIALOGUE_LEARN_ALCHEMY);
    ASSERT_NE(alchemy, options.end());
    const int gold = pParty->GetGold();
    game.pressGuiButton(fmt::format("HouseDialogue_Option{}", alchemy - options.begin()));
    game.tick();
    EXPECT_EQ(knight.getSkillValue(SKILL_ALCHEMY), CombinedSkillValue::novice());
    EXPECT_LT(pParty->GetGold(), gold);
    EXPECT_TRUE(knight.architectAlchemyTraining);
    leaveHouse(game);
    knight.uSkillPoints = 2;
    game.goToInventory(0);
    game.pressAndReleaseButton(BUTTON_LEFT, pCharacterScreen_SkillsBtn->rect.center());
    game.tick();
    auto buttons = pGUIWindow_CurrentMenu->vButtons;
    auto skill = std::ranges::find_if(buttons, [](GUIButton *button) {
        return button->msg == UIMSG_SkillUp && button->msg_param == static_cast<int>(SKILL_ALCHEMY);
    });
    ASSERT_NE(skill, buttons.end());
    game.pressAndReleaseButton(BUTTON_LEFT, (*skill)->rect.center());
    game.tick();
    EXPECT_EQ(knight.getSkillValue(SKILL_ALCHEMY), CombinedSkillValue::novice(2));
    EXPECT_EQ(knight.getActualSkillValue(SKILL_ALCHEMY), CombinedSkillValue(7, MASTERY_NOVICE));
    EXPECT_EQ(knight.uSkillPoints, 0);
    game.goToGame();
}

GAME_TEST(MM7ArchitectRing, AllClassesTrainWithInvestmentAndKeepTrainingOnReload) {
    game.startNewGame();
    pParty->setActiveCharacterIndex(0);
    Character &learner = pParty->pCharacters[0];
    learner.inventory.clear();
    pParty->SetGold(10000000);
    std::vector<Class> classes = {CLASS_KNIGHT, CLASS_THIEF, CLASS_MONK, CLASS_PALADIN, CLASS_ARCHER, CLASS_RANGER,
                                  CLASS_CLERIC, CLASS_DRUID, CLASS_SORCERER};
    if (mm7::mods::dragoonClassEnabled(engine->gameTitle()))
        classes.push_back(CLASS_DRAGOON);
    if (minotaur::ready(engine->gameTitle()))
        classes.push_back(CLASS_MINOTAUR_CLERIC);
    for (Class cls : classes) {
        SCOPED_TRACE(static_cast<int>(cls));
        learner.classType = cls;
        equipRing(learner);
        for (Mastery mastery : {MASTERY_EXPERT, MASTERY_MASTER, MASTERY_GRANDMASTER}) {
            const int required = mastery == MASTERY_EXPERT ? 4 : mastery == MASTERY_MASTER ? 7 : 10;
            const Mastery previous = static_cast<Mastery>(static_cast<int>(mastery) - 1);
            learner.setSkillValue(SKILL_ALCHEMY, CombinedSkillValue(required - 1, previous));
            const int gold = pParty->GetGold();
            teachAlchemy(mastery);
            EXPECT_EQ(learner.getSkillValue(SKILL_ALCHEMY), CombinedSkillValue(required - 1, previous));
            EXPECT_EQ(pParty->GetGold(), gold);
            if (mastery != MASTERY_EXPERT) {
                learner.setSkillValue(SKILL_ALCHEMY, CombinedSkillValue(required, MASTERY_NOVICE));
                teachAlchemy(mastery);
                EXPECT_EQ(learner.getSkillValue(SKILL_ALCHEMY), CombinedSkillValue(required, MASTERY_NOVICE));
                EXPECT_EQ(pParty->GetGold(), gold);
            }
            learner.setSkillValue(SKILL_ALCHEMY, CombinedSkillValue(required, previous));
            teachAlchemy(mastery);
            EXPECT_EQ(learner.getSkillValue(SKILL_ALCHEMY), CombinedSkillValue(required, mastery));
            EXPECT_LT(pParty->GetGold(), gold);
        }
        learner.inventory.take(learner.inventory.entry(ITEM_SLOT_RING1));
        EXPECT_EQ(learner.getSkillValue(SKILL_ALCHEMY), CombinedSkillValue(10, MASTERY_GRANDMASTER));
        const Mastery native = minotaur::masteryCap(cls, SKILL_ALCHEMY);
        EXPECT_EQ(learner.getActualSkillValue(SKILL_ALCHEMY), native == MASTERY_NONE ? CombinedSkillValue::none() : CombinedSkillValue(10, native));
    }
    learner.classType = CLASS_KNIGHT;
    equipRing(learner);
    pParty->architectRingClaimed = true;
    const Blob saved = game.saveGame();
    learner.architectAlchemyTraining = false;
    learner.setSkillValue(SKILL_ALCHEMY, CombinedSkillValue::none());
    pParty->architectRingClaimed = false;
    game.loadGame(saved);
    EXPECT_TRUE(pParty->architectRingClaimed);
    EXPECT_TRUE(learner.architectAlchemyTraining);
    EXPECT_EQ(learner.getActualSkillValue(SKILL_ALCHEMY), CombinedSkillValue(15, MASTERY_GRANDMASTER));
    Item ring = learner.inventory.take(learner.inventory.entry(ITEM_SLOT_RING1));
    EXPECT_EQ(learner.getActualSkillValue(SKILL_ALCHEMY), CombinedSkillValue::none());
    EXPECT_EQ(learner.getSkillValue(SKILL_ALCHEMY), CombinedSkillValue(10, MASTERY_GRANDMASTER));
    const Blob unequipped = game.saveGame();
    game.loadGame(unequipped);
    EXPECT_TRUE(learner.architectAlchemyTraining);
    EXPECT_EQ(learner.getActualSkillValue(SKILL_ALCHEMY), CombinedSkillValue::none());
    ASSERT_TRUE(learner.inventory.equip(ITEM_SLOT_RING1, ring));
    EXPECT_EQ(learner.getActualSkillValue(SKILL_ALCHEMY), CombinedSkillValue(15, MASTERY_GRANDMASTER));
}

GAME_TEST(MM7ArchitectRing, BlackPotionMixAndPermanentStatUseRemainNative) {
    game.startNewGame();
    pParty->setActiveCharacterIndex(0);
    Character &knight = pParty->pCharacters[0];
    knight.inventory.clear();
    equipRing(knight);
    pParty->SetGold(100000);
    knight.setSkillValue(SKILL_ALCHEMY, CombinedSkillValue(10, MASTERY_MASTER));
    EXPECT_EQ(knight.getActualSkillValue(SKILL_ALCHEMY).mastery(), MASTERY_MASTER);
    teachAlchemy(MASTERY_GRANDMASTER);
    game.tick(2); // The ordinary trainer queues an Escape after purchase.
    game.goToGame();
    ASSERT_EQ(knight.getActualSkillValue(SKILL_ALCHEMY).mastery(), MASTERY_GRANDMASTER);
    ItemId first = ITEM_NULL;
    ItemId second = ITEM_NULL;
    for (ItemId a : Segment(ITEM_FIRST_REAL_POTION, ITEM_LAST_REAL_POTION))
        for (ItemId b : Segment(ITEM_FIRST_REAL_POTION, ITEM_LAST_REAL_POTION))
            if (pItemTable->potionCombination[a][b] == ITEM_POTION_PURE_MIGHT) {
                first = a;
                second = b;
            }
    ASSERT_NE(first, ITEM_NULL);
    Item one(first);
    one.potionPower = 20;
    one.SetIdentified();
    InventoryEntry target = knight.inventory.add(Pointi(0, 0), one);
    ASSERT_TRUE(target);
    Item two(second);
    two.potionPower = 30;
    two.SetIdentified();
    game.goToInventory(0);
    pParty->setHoldingItem(two);
    game.pressButton(BUTTON_RIGHT, Pointi(30, 33));
    game.tick();
    game.releaseButton(BUTTON_RIGHT);
    game.tick();
    ASSERT_TRUE(knight.inventory.entry(Pointi(0, 0)));
    EXPECT_EQ(knight.inventory.entry(Pointi(0, 0))->itemId, ITEM_POTION_PURE_MIGHT);
    EXPECT_EQ(knight.inventory.entry(Pointi(0, 0))->potionPower, 25);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_FALSE(knight.inventory.entries(ITEM_POTION_BOTTLE).empty());
    game.goToGame();
    constexpr std::array statPotions = {ITEM_POTION_PURE_MIGHT, ITEM_POTION_PURE_INTELLECT, ITEM_POTION_PURE_PERSONALITY,
        ITEM_POTION_PURE_ENDURANCE, ITEM_POTION_PURE_ACCURACY, ITEM_POTION_PURE_SPEED, ITEM_POTION_PURE_LUCK};
    std::array<int, 7> initial{};
    for (Attribute stat : allStatAttributes())
        initial[static_cast<int>(stat)] = knight._stats[stat];
    for (ItemId potion : statPotions) {
        const Attribute stat = statForPureStatPotion(potion);
        for (int attempt = 0; attempt < 2; ++attempt) {
            pParty->setHoldingItem(Item(potion));
            game.runGameRoutine([&] { knight.useItem(0, true); });
            game.tick();
            EXPECT_EQ(knight._stats[stat], initial[static_cast<int>(stat)] + 50);
        }
    }
    const int otherMight = pParty->pCharacters[1]._stats[ATTRIBUTE_MIGHT];
    pParty->setHoldingItem(Item(ITEM_POTION_PURE_MIGHT));
    game.runGameRoutine([&] { knight.useItem(1, true); });
    game.tick();
    EXPECT_EQ(pParty->pCharacters[1]._stats[ATTRIBUTE_MIGHT], otherMight + 50);
    const Blob saved = game.saveGame();
    game.loadGame(saved);
    for (ItemId potion : statPotions) {
        const Attribute stat = statForPureStatPotion(potion);
        pParty->setHoldingItem(Item(potion));
        game.runGameRoutine([&] { knight.useItem(0, true); });
        game.tick();
        EXPECT_EQ(knight._stats[stat], initial[static_cast<int>(stat)] + 50);
    }
}

GAME_TEST(MM7ArchitectRing, RemovingRingKeepsNativeHiredAlchemyHelp) {
    game.startNewGame();
    Character &knight = pParty->pCharacters[0];
    knight.inventory.clear();
    for (bool herbalist : {false, true}) {
        for (bool apothecary : {false, true}) {
            SCOPED_TRACE(fmt::format("herbalist={} apothecary={}", herbalist, apothecary));
            pParty->pHirelings[0].profession = herbalist ? NPC_PROFESSION_HERBALIST : NPC_PROFESSION_NONE;
            pParty->pHirelings[1].profession = apothecary ? NPC_PROFESSION_APOTHECARY : NPC_PROFESSION_NONE;
            knight.setSkillValue(SKILL_ALCHEMY, CombinedSkillValue::none());
            knight.architectAlchemyTraining = false;
            const int bonus = (herbalist ? 4 : 0) + (apothecary ? 8 : 0);
            const CombinedSkillValue nativeHelp = bonus ? CombinedSkillValue::novice(bonus) : CombinedSkillValue::none();
            ASSERT_EQ(knight.getActualSkillValue(SKILL_ALCHEMY), nativeHelp);
            knight.setSkillValue(SKILL_ALCHEMY, CombinedSkillValue(10, MASTERY_GRANDMASTER));
            knight.architectAlchemyTraining = true;
            equipRing(knight);
            EXPECT_EQ(knight.getActualSkillValue(SKILL_ALCHEMY), CombinedSkillValue(15 + bonus, MASTERY_GRANDMASTER));
            knight.inventory.take(knight.inventory.entry(ITEM_SLOT_RING1));
            EXPECT_EQ(knight.getActualSkillValue(SKILL_ALCHEMY), nativeHelp);
            EXPECT_EQ(knight.getSkillValue(SKILL_ALCHEMY), CombinedSkillValue(10, MASTERY_GRANDMASTER));
        }
    }
}
