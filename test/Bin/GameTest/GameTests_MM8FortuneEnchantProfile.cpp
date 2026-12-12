#include <algorithm>
#include <string>

#include "Testing/Game/GameTest.h"
#include "MM8FortuneTestHelpers.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/Spells/Spells.h"
#include "GUI/GUIMessageQueue.h"
#include "Library/Platform/Application/PlatformApplication.h"

GAME_TEST(MM8FortuneEnchantProfile, DISABLED_WriteProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_TRUE(mm8::mods::monsterLootRerollEnabled(GameTitle::MM8));
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, CLASS_MM8_NECROMANCER));
    const int record = fortune_test::prepareEnchantFixture(game);
    ASSERT_NO_FATAL_FAILURE(fortune_test::castEnchant(game));
    const int paidMana = pParty->pCharacters[0].mana;
    const auto paidRecovery = pParty->pCharacters[0].timeToRecovery;
    const auto originalId = pParty->pCharacters[0].inventory.entry(record)->itemId;
    for (int roll = 0; roll < 3; ++roll) {
        game.pressGuiButton("MonsterLoot_Reroll");
        game.tick();
        EXPECT_EQ(pParty->pCharacters[0].mana, paidMana);
        EXPECT_EQ(pParty->pCharacters[0].timeToRecovery, paidRecovery);
    }
    const auto enchantment = pParty->pCharacters[0].inventory.entry(record)->specialEnchantment;
    ASSERT_NE(enchantment, ITEM_ENCHANTMENT_NULL);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE); // Cancel keeps the native already-applied result and original cost.
    game.tick();
    ASSERT_FALSE(monsterLootPopupOpen());
    EXPECT_EQ(pParty->pCharacters[0].inventory.entry(record)->specialEnchantment, enchantment);
    EXPECT_EQ(pParty->pCharacters[0].mana, paidMana);
    game.goToGame();
    game.tick(80); // Let the native temporary aura and ordinary recovery settle before the clean save boundary.
    EXPECT_EQ(pParty->pCharacters[0].mana, paidMana);
    EXPECT_LE(pParty->pCharacters[0].timeToRecovery, paidRecovery);
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
    const auto saved = fortune_test::saved("save000.mm8");
    const auto entry = saved->party().pCharacters[0].inventory.entry(record);
    ASSERT_TRUE(entry);
    EXPECT_EQ(entry->itemId, originalId);
    EXPECT_EQ(entry->specialEnchantment, enchantment);
    EXPECT_EQ(saved->party().pCharacters[0].mana, paidMana);
    EXPECT_TRUE(saved->party().mm8Fortune.offers.empty()); // Enchantment uses its native item owner, no pending receipt.
}

GAME_TEST(MM8FortuneEnchantProfile, DISABLED_ContinueProfile) {
    const auto primaryBytes = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto primary = fortune_test::saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "save000.mm8", *primary));
    const auto items = ore_test::ownedItems(*pParty);
    ASSERT_EQ(items.at(0).size(), 1u);
    const int mana = pParty->pCharacters[0].mana;
    EXPECT_EQ(mana, primary->party().pCharacters[0].mana);
    EXPECT_FALSE(monsterLootPopupOpen());
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_MONSTER_LOOT_Take, 0, 0);
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_MONSTER_LOOT_Reroll, 0, 0);
    game.tick();
    EXPECT_EQ(ore_test::ownedItems(*pParty), items);
    EXPECT_EQ(pParty->pCharacters[0].mana, mana);
    ASSERT_NO_FATAL_FAILURE(fortune_test::quicksave(game));
    const auto quick = fortune_test::saved("quicksave0.mm8");
    EXPECT_EQ(ore_test::ownedItems(quick->party()), items);
    EXPECT_EQ(quick->party().pCharacters[0].mana, mana);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primaryBytes.str());
}

GAME_TEST(MM8FortuneEnchantProfile, DISABLED_VerifyRetainedProfile) {
    const auto primaryBytes = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto quickBytes = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    const auto primary = fortune_test::saved("save000.mm8");
    const auto quick = fortune_test::saved("quicksave0.mm8");
    EXPECT_EQ(ore_test::ownedItems(quick->party()), ore_test::ownedItems(primary->party()));
    EXPECT_EQ(quick->party().pCharacters[0].mana, primary->party().pCharacters[0].mana);
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "quicksave0.mm8", *quick));
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_TRUE(pParty->mm8Fortune.offers.empty());
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primaryBytes.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quickBytes.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}
