#include <algorithm>
#include <array>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/Localization.h"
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

void leaveHouse(EngineController &game) {
    for (int n = 0; n < 4 && current_screen_type != SCREEN_GAME; ++n) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
    }
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

std::vector<std::vector<std::string>> skillTabScreens(const TestMultiTape<DrawnText> &texts, std::initializer_list<Skill> skills) {
    // Frames that drew a row for any of the skills, each reduced to "<skill> <rank>" rows, with repeats folded.
    std::vector<std::vector<std::string>> result;
    for (const auto &frame : texts) {
        std::vector<std::string> rows;
        for (Skill skill : skills) {
            const std::string name(localization->skillName(skill));
            for (const DrawnText &text : frame) {
                const size_t rank = text.text.rfind('\r'); // The rank follows a carriage return and a 3-digit margin.
                const bool row = text.text.starts_with(name) && text.text.size() > name.size() &&
                                 (text.text[name.size()] == ' ' || text.text[name.size()] == '\r');
                if (row && rank != std::string::npos && rank + 4 <= text.text.size())
                    rows.push_back(fmt::format("{} {}", name, text.text.substr(rank + 4)));
            }
        }
        if (!rows.empty() && (result.empty() || result.back() != rows))
            result.push_back(std::move(rows));
    }
    return result;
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
        EXPECT_EQ(first.getActualSkillValue(skill).level(), skill == SKILL_ALCHEMY ? 15 : before[static_cast<int>(skill)] + (applies ? 5 : 0));
        EXPECT_EQ(first.getSkillValue(skill), CombinedSkillValue(3, MASTERY_NOVICE));
        EXPECT_EQ(second.getActualSkillValue(skill).level(), 3);
    }
    first.setSkillValue(SKILL_ALCHEMY, CombinedSkillValue::none());
    EXPECT_EQ(first.getActualSkillValue(SKILL_ALCHEMY), CombinedSkillValue(15, MASTERY_GRANDMASTER));
    first.inventory.entry(ITEM_SLOT_RING1)->flags |= ITEM_BROKEN;
    EXPECT_EQ(first.maxSkillMastery(SKILL_ALCHEMY), minotaur::masteryCap(first.classType, SKILL_ALCHEMY));
    EXPECT_EQ(first.getActualSkillValue(SKILL_REPAIR).level(), before[static_cast<int>(SKILL_REPAIR)]);
    first.inventory.entry(ITEM_SLOT_RING1)->flags &= ~ITEM_BROKEN;
    Item transferred = first.inventory.take(first.inventory.entry(ITEM_SLOT_RING1));
    ASSERT_TRUE(second.inventory.equip(ITEM_SLOT_RING1, transferred));
    EXPECT_EQ(first.getActualSkillValue(SKILL_REPAIR).level(), before[static_cast<int>(SKILL_REPAIR)]);
    EXPECT_EQ(second.getActualSkillValue(SKILL_REPAIR).level(), 8);
    EXPECT_EQ(second.maxSkillMastery(SKILL_ALCHEMY), minotaur::masteryCap(second.classType, SKILL_ALCHEMY));
    EXPECT_EQ(pItemTable->items[ITEM_ARTIFACT_ARCHITECTS_RING].rarity, RARITY_ARTIFACT);
    EXPECT_FALSE(transferred.canSellRepairIdentifyAt(HOUSE_MAGIC_SHOP_EMERALD_ISLAND));
    EXPECT_EQ(engine->resources()->iconSize(arcomage::architectIcon), Sizei(32, 32));
    EXPECT_EQ(engine->resources()->icon(arcomage::architectIcon).size(), Sizei(32, 32));
}

GAME_TEST(MM7ArchitectRing, TemporaryUnlearnedSkillDoesNotChangePurchaseOrInvestmentRules) {
    engine->config->debug.NoMargaret.setValue(true);
    game.startNewGame();
    pParty->setActiveCharacterIndex(0);
    Character &knight = pParty->pCharacters[0];
    ASSERT_EQ(knight.classType, CLASS_KNIGHT);
    knight.inventory.clear();
    knight.setSkillValue(SKILL_ALCHEMY, CombinedSkillValue::none());
    equipRing(knight);
    EXPECT_EQ(knight.maxSkillMastery(SKILL_ALCHEMY), MASTERY_NONE);
    EXPECT_EQ(knight.getActualSkillValue(SKILL_ALCHEMY), CombinedSkillValue(15, MASTERY_GRANDMASTER));
    pParty->SetGold(10000);
    game.runGameRoutine([&] {
        ASSERT_TRUE(enterHouse(HOUSE_ALCHEMY_SHOP_EMERALD_ISLAND));
        createHouseUI(HOUSE_ALCHEMY_SHOP_EMERALD_ISLAND);
    });
    game.tick();
    game.pressGuiButton("HouseDialogue_Option3");
    game.tick();
    const auto options = window_SpeakInHouse->listDialogueOptions();
    const auto alchemy = std::ranges::find(options, DIALOGUE_LEARN_ALCHEMY);
    if (alchemy != options.end()) {
        game.pressGuiButton(fmt::format("HouseDialogue_Option{}", alchemy - options.begin()));
        game.tick();
    }
    EXPECT_EQ(knight.getSkillValue(SKILL_ALCHEMY), CombinedSkillValue::none());
    EXPECT_EQ(pParty->GetGold(), 10000);
    leaveHouse(game);
    knight.uSkillPoints = 20;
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
    EXPECT_EQ(knight.getSkillValue(SKILL_ALCHEMY), CombinedSkillValue::none());
    EXPECT_EQ(knight.uSkillPoints, 20);
    game.goToGame();
    knight.inventory.take(knight.inventory.entry(ITEM_SLOT_RING1));
    EXPECT_EQ(knight.getActualSkillValue(SKILL_ALCHEMY), CombinedSkillValue::none());
}

GAME_TEST(MM7ArchitectRing, EveryClassReceivesTemporaryMasteryWithoutChangingTrainedState) {
    game.startNewGame();
    pParty->setActiveCharacterIndex(0);
    Character &learner = pParty->pCharacters[0];
    learner.inventory.clear();
    std::vector<Class> classes = {CLASS_KNIGHT, CLASS_THIEF, CLASS_MONK, CLASS_PALADIN, CLASS_ARCHER, CLASS_RANGER,
                                  CLASS_CLERIC, CLASS_DRUID, CLASS_SORCERER};
    if (mm7::mods::dragoonClassEnabled(engine->gameTitle()))
        classes.push_back(CLASS_DRAGOON);
    if (minotaur::ready(engine->gameTitle()))
        classes.push_back(CLASS_MINOTAUR_CLERIC);
    for (Class cls : classes) {
        SCOPED_TRACE(static_cast<int>(cls));
        learner.classType = cls;
        const Mastery native = learner.maxSkillMastery(SKILL_ALCHEMY);
        for (CombinedSkillValue raw : {CombinedSkillValue::none(), CombinedSkillValue(4, MASTERY_EXPERT),
                                       CombinedSkillValue(21, MASTERY_MASTER), CombinedSkillValue(61, MASTERY_GRANDMASTER)}) {
            learner.setSkillValue(SKILL_ALCHEMY, raw);
            const CombinedSkillValue before = learner.getActualSkillValue(SKILL_ALCHEMY);
            equipRing(learner);
            const int expected = std::max(std::max(before.level(), 10), std::min(std::max(before.level(), 10) + 5, 60));
            EXPECT_EQ(learner.getActualSkillValue(SKILL_ALCHEMY), CombinedSkillValue(expected, MASTERY_GRANDMASTER));
            EXPECT_EQ(learner.getSkillValue(SKILL_ALCHEMY), raw);
            EXPECT_EQ(learner.maxSkillMastery(SKILL_ALCHEMY), native);
            learner.inventory.take(learner.inventory.entry(ITEM_SLOT_RING1));
            EXPECT_EQ(learner.getActualSkillValue(SKILL_ALCHEMY), before);
            EXPECT_EQ(learner.getSkillValue(SKILL_ALCHEMY), raw);
        }
    }
    learner.classType = CLASS_KNIGHT;
    learner.setSkillValue(SKILL_ALCHEMY, CombinedSkillValue::none());
    equipRing(learner);
    pParty->architectRingClaimed = true;
    const Blob saved = game.saveGame();
    game.loadGame(saved);
    EXPECT_TRUE(pParty->architectRingClaimed);
    EXPECT_EQ(learner.getSkillValue(SKILL_ALCHEMY), CombinedSkillValue::none());
    EXPECT_EQ(learner.getActualSkillValue(SKILL_ALCHEMY), CombinedSkillValue(15, MASTERY_GRANDMASTER));
    learner.inventory.take(learner.inventory.entry(ITEM_SLOT_RING1));
    EXPECT_EQ(learner.getActualSkillValue(SKILL_ALCHEMY), CombinedSkillValue::none());
}

GAME_TEST(MM7ArchitectRing, FullSetGivesThreeGrandmastersAndOneBonusToAllLearnedSkills) {
    game.startNewGame();
    Character &wearer = pParty->pCharacters[0];
    wearer.inventory.clear();
    for (Skill skill : allVisibleSkills())
        wearer.setSkillValue(skill, CombinedSkillValue::novice(3));
    for (Skill special : {SKILL_MEDITATION, SKILL_ALCHEMY, SKILL_ARMSMASTER})
        wearer.setSkillValue(special, CombinedSkillValue::none());
    equipRing(wearer);
    ASSERT_TRUE(wearer.inventory.equip(ITEM_SLOT_RING2, Item(static_cast<ItemId>(798))));
    ASSERT_TRUE(wearer.inventory.equip(ITEM_SLOT_RING3, Item(static_cast<ItemId>(797))));
    for (Skill skill : allVisibleSkills()) {
        if (skill == SKILL_DIPLOMACY || skill == SKILL_THIEVERY)
            continue;
        SCOPED_TRACE(static_cast<int>(skill));
        const bool special = skill == SKILL_MEDITATION || skill == SKILL_ALCHEMY || skill == SKILL_ARMSMASTER;
        EXPECT_EQ(wearer.getActualSkillValue(skill), special ? CombinedSkillValue(15, MASTERY_GRANDMASTER) : CombinedSkillValue::novice(8));
        EXPECT_EQ(wearer.getSkillValue(skill), special ? CombinedSkillValue::none() : CombinedSkillValue::novice(3));
    }
    const Item emerald = wearer.inventory.take(wearer.inventory.entry(ITEM_SLOT_RING1));
    EXPECT_EQ(wearer.getActualSkillValue(SKILL_MEDITATION), CombinedSkillValue(10, MASTERY_MASTER));
    EXPECT_EQ(wearer.getActualSkillValue(SKILL_ALCHEMY), CombinedSkillValue::none());
    EXPECT_EQ(wearer.getActualSkillValue(SKILL_ARMSMASTER), CombinedSkillValue(15, MASTERY_GRANDMASTER));
    ASSERT_TRUE(wearer.inventory.equip(ITEM_SLOT_RING1, emerald));
    wearer.inventory.take(wearer.inventory.entry(ITEM_SLOT_RING2));
    EXPECT_EQ(wearer.getActualSkillValue(SKILL_BODYBUILDING), CombinedSkillValue::novice(8));
    EXPECT_EQ(wearer.getActualSkillValue(SKILL_MEDITATION), CombinedSkillValue::none());
    EXPECT_EQ(wearer.getActualSkillValue(SKILL_ALCHEMY), CombinedSkillValue(15, MASTERY_GRANDMASTER));
    EXPECT_EQ(wearer.getActualSkillValue(SKILL_ARMSMASTER), CombinedSkillValue(15, MASTERY_GRANDMASTER));
    wearer.inventory.take(wearer.inventory.entry(ITEM_SLOT_RING3));
    wearer.inventory.take(wearer.inventory.entry(ITEM_SLOT_RING1));
    EXPECT_EQ(wearer.getActualSkillValue(SKILL_ALCHEMY), CombinedSkillValue::none());
    const Blob saved = game.saveGame();
    game.loadGame(saved);
    EXPECT_EQ(wearer.getActualSkillValue(SKILL_ARMSMASTER), CombinedSkillValue::none());
}

GAME_TEST(MM7ArchitectRing, BlackPotionMixAndPermanentStatUseRemainNative) {
    game.startNewGame();
    pParty->setActiveCharacterIndex(0);
    Character &knight = pParty->pCharacters[0];
    knight.inventory.clear();
    equipRing(knight);
    pParty->SetGold(100000);
    knight.setSkillValue(SKILL_ALCHEMY, CombinedSkillValue::none());
    ASSERT_EQ(knight.getActualSkillValue(SKILL_ALCHEMY), CombinedSkillValue(15, MASTERY_GRANDMASTER));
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
            equipRing(knight);
            EXPECT_EQ(knight.getActualSkillValue(SKILL_ALCHEMY), CombinedSkillValue(std::max(10, bonus) + 5, MASTERY_GRANDMASTER));
            knight.inventory.take(knight.inventory.entry(ITEM_SLOT_RING1));
            EXPECT_EQ(knight.getActualSkillValue(SKILL_ALCHEMY), nativeHelp);
            EXPECT_EQ(knight.getSkillValue(SKILL_ALCHEMY), CombinedSkillValue::none());
        }
    }
}

GAME_TEST(MM7ArchitectRing, LegacyTrainingFlagDoesNotChangeNaturalSkillsOrCaps) {
    game.startNewGame();
    Character &knight = pParty->pCharacters[0];
    knight.inventory.clear();
    knight.architectAlchemyTraining = true; // Compatibility with an older ring save, not a current permission.
    knight.setSkillValue(SKILL_ALCHEMY, CombinedSkillValue(12, MASTERY_EXPERT));
    EXPECT_EQ(knight.maxSkillMastery(SKILL_ALCHEMY), MASTERY_NONE);
    EXPECT_EQ(knight.getActualSkillValue(SKILL_ALCHEMY), CombinedSkillValue(12, MASTERY_EXPERT));
    equipRing(knight);
    const Blob saved = game.saveGame();
    game.loadGame(saved);
    EXPECT_TRUE(knight.architectAlchemyTraining);
    EXPECT_EQ(knight.getActualSkillValue(SKILL_ALCHEMY), CombinedSkillValue(17, MASTERY_GRANDMASTER));
    knight.inventory.take(knight.inventory.entry(ITEM_SLOT_RING1));
    EXPECT_EQ(knight.getSkillValue(SKILL_ALCHEMY), CombinedSkillValue(12, MASTERY_EXPERT));
    EXPECT_EQ(knight.getActualSkillValue(SKILL_ALCHEMY), CombinedSkillValue(12, MASTERY_EXPERT));
    EXPECT_EQ(knight.maxSkillMastery(SKILL_ALCHEMY), MASTERY_NONE);
}

GAME_TEST(MM7ArchitectRing, EffectiveSkillRowIncludesNativeHirelingHelp) {
    game.startNewGame();
    Character &knight = pParty->pCharacters[0];
    knight.inventory.clear();
    knight.setSkillValue(SKILL_ALCHEMY, CombinedSkillValue::none());
    pParty->pHirelings[0].profession = NPC_PROFESSION_HERBALIST;
    pParty->pHirelings[1].profession = NPC_PROFESSION_APOTHECARY;
    equipRing(knight);
    ASSERT_EQ(knight.getActualSkillValue(SKILL_ALCHEMY), CombinedSkillValue(17, MASTERY_GRANDMASTER));
    auto textTape = tapes.drawnTexts();
    test.startTaping();
    game.goToInventory(0);
    game.pressAndReleaseButton(BUTTON_LEFT, pCharacterScreen_SkillsBtn->rect.center());
    game.tick();
    EXPECT_TRUE(std::ranges::any_of(textTape.back(), [](const auto &text) {
        return text.text.starts_with("Alchemy ") && text.text.ends_with("17");
    }));
    EXPECT_EQ(knight.getSkillValue(SKILL_ALCHEMY), CombinedSkillValue::none());
}

GAME_TEST(MM7ArchitectRing, SkillsTabListsAlchemyOnlyWhileTheRingIsWorn) {
    // The skills tab kept the rows it was opened with. A ring put on there didn't list the Alchemy it grants, and
    // taking off a ring that was worn when the tab opened crashed the game.
    game.startNewGame();
    Character &knight = pParty->pCharacters[0];
    knight.inventory.clear();
    knight.setSkillValue(SKILL_SWORD, CombinedSkillValue::novice(3));
    knight.setSkillValue(SKILL_ALCHEMY, CombinedSkillValue::none());
    Item ring(ITEM_ARTIFACT_ARCHITECTS_RING);
    ring.SetIdentified();
    ASSERT_TRUE(knight.inventory.tryAdd(Pointi(0, 0), ring));
    const Pointi firstInventoryCell(30, 33);
    const Pointi paperdollBody(540, 180);
    const Pointi firstRingSlot(506, 218);
    const std::string sword = fmt::format("{} 3", localization->skillName(SKILL_SWORD));
    const std::string alchemy = fmt::format("{} 15", localization->skillName(SKILL_ALCHEMY));
    game.goToInventory(0);
    auto textTape = tapes.drawnTexts();
    auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto trainedTape = charTapes.custom(0, [](const Character &character) { return character.getSkillValue(SKILL_ALCHEMY); });
    test.startTaping();
    game.pressAndReleaseButton(BUTTON_LEFT, pCharacterScreen_SkillsBtn->rect.center());
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, pCharacterScreen_InventoryBtn->rect.center());
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, firstInventoryCell);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, pCharacterScreen_SkillsBtn->rect.center());
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, paperdollBody);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, pCharacterScreen_DetalizBtn->rect.center());
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, firstRingSlot);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, pCharacterScreen_InventoryBtn->rect.center());
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, firstRingSlot);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, pCharacterScreen_SkillsBtn->rect.center());
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, firstRingSlot);
    game.tick();
    test.stopTaping();
    EXPECT_EQ(skillTabScreens(textTape, {SKILL_SWORD, SKILL_ALCHEMY}),
              (std::vector<std::vector<std::string>>{{sword}, {sword, alchemy}, {sword}, {sword, alchemy}, {sword}}));
    EXPECT_EQ(heldTape, tape(ITEM_NULL, ITEM_ARTIFACT_ARCHITECTS_RING, ITEM_NULL, ITEM_ARTIFACT_ARCHITECTS_RING, ITEM_NULL,
                             ITEM_ARTIFACT_ARCHITECTS_RING));
    EXPECT_EQ(trainedTape, tape(CombinedSkillValue::none()));
}
