#include "Testing/Game/GameTest.h"
#include "MM8AgeTestHelpers.h"

namespace at = age_mm8_test;

GAME_TEST(MM8Age, NativeBirthdayAndSequentialTruncationReachVitalsAndRejuvenationInputWithoutHealing) {
    ASSERT_NO_FATAL_FAILURE(at::seed(game));
    auto &hero = pParty->pCharacters.rosterAt(0);
    for (const auto &[age, might] : std::array{std::pair{49, 212}, std::pair{50, 160}, std::pair{100, 90}, std::pair{150, 30}}) {
        at::setAge(hero, age, 0);
        EXPECT_EQ(hero.GetActualMight(), might + hero.GetItemsBonus(ATTRIBUTE_MIGHT));
    }
    at::setAge(hero, 50, 50);
    ASSERT_NO_FATAL_FAILURE(at::expectBodies(*pParty, false, false));
    const int health = hero.GetMaxHealth(), mana = hero.GetMaxMana(), attack = hero.GetActualAttack(false);
    ASSERT_NO_FATAL_FAILURE(at::drink(game, 0));
    ASSERT_NO_FATAL_FAILURE(at::expectBodies(*pParty, true, false));
    EXPECT_GT(hero.GetMaxHealth(), health);
    EXPECT_GT(hero.GetMaxMana(), mana);
    EXPECT_GT(hero.GetActualAttack(false), attack);
    pack_test::setOrder(std::array<size_t, 3>{11, 0, 7}, 1);
    ASSERT_NO_FATAL_FAILURE(at::drink(game, 7));
    ASSERT_NO_FATAL_FAILURE(at::expectBodies(*pParty, true, true));
}

GAME_TEST(MM8AgeProfile, DISABLED_WriteProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_NO_FATAL_FAILURE(at::seed(game));
    ASSERT_NO_FATAL_FAILURE(at::drink(game, 0));
    const auto owned = ore_test::ownedItems(*pParty);
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
    const auto saved = fortune_test::saved("save000.mm8");
    EXPECT_EQ(ore_test::ownedItems(saved->party()), owned);
    ASSERT_NO_FATAL_FAILURE(at::expectBodies(saved->party(), true, false));
}

GAME_TEST(MM8AgeProfile, DISABLED_ContinueProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    engine->config->debug.NoDamage.setValue(true);
    const auto saved = fortune_test::saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "save000.mm8", *saved));
    ASSERT_NO_FATAL_FAILURE(at::expectBodies(*pParty, true, false));
    pack_test::setOrder(std::array<size_t, 3>{11, 0, 7}, 1);
    ASSERT_NO_FATAL_FAILURE(at::drink(game, 7));
    const auto owned = ore_test::ownedItems(*pParty);
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, false));
    const auto next = fortune_test::saved("save000.mm8");
    EXPECT_EQ(ore_test::ownedItems(next->party()), owned);
    ASSERT_NO_FATAL_FAILURE(at::expectBodies(next->party(), true, true));
}

GAME_TEST(MM8AgeProfile, DISABLED_VerifyRetainedProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    engine->config->debug.NoDamage.setValue(true);
    const auto saved = fortune_test::saved("save000.mm8");
    const auto bytes = Blob::copy(ufs->read("saves/save000.mm8"));
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "save000.mm8", *saved));
    pack_test::setOrder(std::array<size_t, 2>{0, 11}, 0); // Rejuvenated7 and untouched49 remain retained but inactive.
    ASSERT_NO_FATAL_FAILURE(at::expectBodies(*pParty, true, true));
    EXPECT_EQ(ore_test::ownedItems(*pParty), ore_test::ownedItems(saved->party()));
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), bytes.str());
}
