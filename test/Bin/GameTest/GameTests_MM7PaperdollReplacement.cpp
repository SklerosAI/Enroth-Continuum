#include <array>
#include <utility>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/ItemEnums.h"
#include "Engine/Party.h"

#include "GUI/GUIWindow.h"

#include "Utility/String/Format.h"

namespace {

int levelForMastery(Mastery mastery) {
    return mastery == MASTERY_MASTER ? 7 : mastery == MASTERY_EXPERT ? 4 : 1;
}

void prepareSpearSwap(EngineController &game, Mastery spearMastery, ItemId incoming,
                      Skill incomingSkill, Mastery incomingMastery) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM7);
    game.startNewGame();
    Character &character = pParty->pCharacters[0];
    character.classType = CLASS_KNIGHT; // Every tested mastery is legal for this class.
    character.inventory.clear();
    character.setSkillValue(SKILL_SPEAR, CombinedSkillValue(levelForMastery(spearMastery), spearMastery));
    character.setSkillValue(incomingSkill, CombinedSkillValue(levelForMastery(incomingMastery), incomingMastery));
    ASSERT_TRUE(character.inventory.equip(ITEM_SLOT_MAIN_HAND, Item(ITEM_CRUDE_SPEAR)));
    ASSERT_FALSE(character.inventory.entry(ITEM_SLOT_OFF_HAND));
    game.goToInventory(0);
    ASSERT_EQ(current_screen_type, SCREEN_CHARACTERS);
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    pParty->setHoldingItem(Item(incoming));
}

void expectConservedPair(ItemId incoming) {
    const Character &character = pParty->pCharacters[0];
    for (ItemId item : {ITEM_CRUDE_SPEAR, incoming}) {
        int count = pParty->pPickedItem.itemId == item;
        for (InventoryConstEntry entry : character.inventory.entries())
            count += entry->itemId == item;
        EXPECT_EQ(count, 1);
    }
    EXPECT_EQ(character.inventory.size() + (pParty->pPickedItem.itemId != ITEM_NULL), 2u);
}

void expectMainHandSwap(ItemId incoming) {
    const Character &character = pParty->pCharacters[0];
    ASSERT_TRUE(character.inventory.entry(ITEM_SLOT_MAIN_HAND));
    EXPECT_EQ(character.inventory.entry(ITEM_SLOT_MAIN_HAND)->itemId, incoming);
    EXPECT_FALSE(character.inventory.entry(ITEM_SLOT_OFF_HAND));
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_CRUDE_SPEAR);
    expectConservedPair(incoming);
}

}  // namespace

GAME_TEST(MM7PaperdollReplacement, LowSpearMasteryAllowsMainHandSwordAndDagger) {
    for (Mastery spearMastery : {MASTERY_NOVICE, MASTERY_EXPERT}) {
        for (const auto &[skill, item] : std::array{std::pair{SKILL_SWORD, ITEM_CRUDE_LONGSWORD},
                                                  std::pair{SKILL_DAGGER, ITEM_DAGGER}}) {
            for (Mastery incomingMastery : {MASTERY_NOVICE, skill == SKILL_SWORD ? MASTERY_MASTER : MASTERY_EXPERT}) {
                SCOPED_TRACE(fmt::format("spear={} incoming={} mastery={}", std::to_underlying(spearMastery),
                                         std::to_underlying(item), std::to_underlying(incomingMastery)));
                test.prepareForNextTest();
                prepareSpearSwap(game, spearMastery, item, skill, incomingMastery);
                ASSERT_FALSE(::testing::Test::HasFatalFailure());
                game.pressAndReleaseButton(BUTTON_LEFT, {520, 200}); // Main-hand side of the real paperdoll.
                game.tick();
                expectMainHandSwap(item);
            }
        }
    }
}

GAME_TEST(MM7PaperdollReplacement, IneligibleOffhandClickFallsBackToMainHand) {
    for (const auto &[skill, item] : std::array{std::pair{SKILL_SWORD, ITEM_CRUDE_LONGSWORD},
                                              std::pair{SKILL_DAGGER, ITEM_DAGGER}}) {
        for (Mastery mastery : {MASTERY_NOVICE, MASTERY_EXPERT}) {
            if (skill == SKILL_DAGGER && mastery == MASTERY_EXPERT)
                continue; // Expert daggers qualify for offhand use and are covered by the refusal control below.
            SCOPED_TRACE(fmt::format("item={} mastery={}", std::to_underlying(item), std::to_underlying(mastery)));
            test.prepareForNextTest();
            prepareSpearSwap(game, MASTERY_NOVICE, item, skill, mastery);
            ASSERT_FALSE(::testing::Test::HasFatalFailure());
            game.pressAndReleaseButton(BUTTON_LEFT, {600, 200}); // This skill cannot route the item to the offhand.
            game.tick();
            expectMainHandSwap(item);
        }
    }
}

GAME_TEST(MM7PaperdollReplacement, TwoHandedSwordReplacesSpearOnEitherSide) {
    for (Mastery swordMastery : {MASTERY_NOVICE, MASTERY_MASTER}) {
        for (int x : {520, 600}) {
            SCOPED_TRACE(fmt::format("sword={} x={}", std::to_underlying(swordMastery), x));
            test.prepareForNextTest();
            prepareSpearSwap(game, MASTERY_NOVICE, ITEM_TWO_HANDED_SWORD, SKILL_SWORD, swordMastery);
            ASSERT_FALSE(::testing::Test::HasFatalFailure());
            game.pressAndReleaseButton(BUTTON_LEFT, {x, 200});
            game.tick();
            expectMainHandSwap(ITEM_TWO_HANDED_SWORD);
        }
    }
}

GAME_TEST(MM7PaperdollReplacement, OffhandAndShieldStillRequireMasterSpear) {
    for (Mastery spearMastery : {MASTERY_NOVICE, MASTERY_EXPERT}) {
        for (const auto &[skill, item] : std::array{std::pair{SKILL_SWORD, ITEM_CRUDE_LONGSWORD},
                                                  std::pair{SKILL_DAGGER, ITEM_DAGGER},
                                                  std::pair{SKILL_SHIELD, ITEM_GOBLIN_SHIELD}}) {
            SCOPED_TRACE(fmt::format("spear={} incoming={}", std::to_underlying(spearMastery), std::to_underlying(item)));
            test.prepareForNextTest();
            Mastery mastery = skill == SKILL_SWORD ? MASTERY_MASTER : skill == SKILL_DAGGER ? MASTERY_EXPERT : MASTERY_NOVICE;
            prepareSpearSwap(game, spearMastery, item, skill, mastery);
            ASSERT_FALSE(::testing::Test::HasFatalFailure());
            game.pressAndReleaseButton(BUTTON_LEFT, {600, 200});
            game.tick();
            const Character &character = pParty->pCharacters[0];
            ASSERT_TRUE(character.inventory.entry(ITEM_SLOT_MAIN_HAND));
            EXPECT_EQ(character.inventory.entry(ITEM_SLOT_MAIN_HAND)->itemId, ITEM_CRUDE_SPEAR);
            EXPECT_FALSE(character.inventory.entry(ITEM_SLOT_OFF_HAND));
            EXPECT_EQ(pParty->pPickedItem.itemId, item);
            expectConservedPair(item);
        }
    }
}

GAME_TEST(MM7PaperdollReplacement, MasterSpearAllowsQualifiedOffhandAndShield) {
    for (const auto &[skill, item] : std::array{std::pair{SKILL_SWORD, ITEM_CRUDE_LONGSWORD},
                                              std::pair{SKILL_DAGGER, ITEM_DAGGER},
                                              std::pair{SKILL_SHIELD, ITEM_GOBLIN_SHIELD}}) {
        SCOPED_TRACE(std::to_underlying(item));
        test.prepareForNextTest();
        Mastery mastery = skill == SKILL_SWORD ? MASTERY_MASTER : skill == SKILL_DAGGER ? MASTERY_EXPERT : MASTERY_NOVICE;
        prepareSpearSwap(game, MASTERY_MASTER, item, skill, mastery);
        ASSERT_FALSE(::testing::Test::HasFatalFailure());
        game.pressAndReleaseButton(BUTTON_LEFT, {600, 200});
        game.tick();
        const Character &character = pParty->pCharacters[0];
        ASSERT_TRUE(character.inventory.entry(ITEM_SLOT_MAIN_HAND));
        ASSERT_TRUE(character.inventory.entry(ITEM_SLOT_OFF_HAND));
        EXPECT_EQ(character.inventory.entry(ITEM_SLOT_MAIN_HAND)->itemId, ITEM_CRUDE_SPEAR);
        EXPECT_EQ(character.inventory.entry(ITEM_SLOT_OFF_HAND)->itemId, item);
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        expectConservedPair(item);
    }
}

GAME_TEST(MM7PaperdollReplacement, OtherMainHandWeaponReplacementRemainsAvailable) {
    test.prepareForNextTest();
    prepareSpearSwap(game, MASTERY_NOVICE, ITEM_CRUDE_AXE, SKILL_AXE, MASTERY_NOVICE);
    ASSERT_FALSE(::testing::Test::HasFatalFailure());
    game.pressAndReleaseButton(BUTTON_LEFT, {520, 200});
    game.tick();
    expectMainHandSwap(ITEM_CRUDE_AXE);
}
