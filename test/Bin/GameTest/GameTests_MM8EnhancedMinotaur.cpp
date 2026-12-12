#include <algorithm>
#include <optional>

#include "Testing/Game/GameTest.h"
#include "MM8EnhancedMinotaurTestHelpers.h"
#include "Engine/MM8/MM8ClassRules.h"
#include "Utility/Exception.h"

GAME_TEST(MM8EnhancedMinotaur, StartupOptionFeedsOrdinaryCreationWithoutReplacingTheNativeMinotaur) {
    const bool enabled = mm8::mods::enhancedMinotaurEnabled(GameTitle::MM8);
    // Independent original class tables remain the native baseline even with built-ins selected.
    EXPECT_EQ(engine->_mm8SessionResources->view().classForms->resolve(8).rules.hpBase, mm8::classRules().hpBase[8]);
    EXPECT_EQ(engine->_mm8SessionResources->view().classForms->resolve(8).rules.spPerLevel, mm8::classRules().spPerLevel[8]);
    for (const auto path : {mm8::EnhancedMinotaurPath::MINOTAUR_PATH_LIGHT, mm8::EnhancedMinotaurPath::MINOTAUR_PATH_DARK}) {
        const auto &catalog = *engine->_mm8SessionResources->view().classForms;
        const auto base = mm8::enhancedMinotaurClass(path, false);
        const auto lord = mm8::enhancedMinotaurClass(path, true);
        if (!enabled) {
            EXPECT_THROW(catalog.resolve(8, base.form), Exception);
            EXPECT_THROW(catalog.resolve(9, lord.form), Exception);
            continue;
        }
        EXPECT_TRUE(catalog.resolve(8, base.form).playerCreation);
        EXPECT_FALSE(catalog.resolve(9, lord.form).playerCreation);
        const auto choices = catalog.playerCreationForms();
        EXPECT_NE(std::ranges::find(choices, base), choices.end());
        EXPECT_EQ(std::ranges::find(choices, lord), choices.end());
        enhanced_minotaur_test::begin(game, path);
        const auto &hero = pParty->pCharacters[0];
        const auto &rules = mm8::characterClassForm(hero).rules;
        EXPECT_EQ(rules.hpBase, mm8::classRules().hpBase[8]);
        EXPECT_EQ(rules.hpPerLevel, mm8::classRules().hpPerLevel[8]);
        EXPECT_EQ(rules.spBase, mm8::classRules().spBase[2]);
        EXPECT_EQ(rules.spPerLevel, mm8::classRules().spPerLevel[2]);
        EXPECT_EQ(rules.manaAttribute, mm8::classRules().manaAttribute[2]);
        EXPECT_EQ(hero.mana, hero.GetMaxMana());
        EXPECT_GT(hero.GetMaxMana(), 0);
        enhanced_minotaur_test::finish(game);
        EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters[0]), base);
        EXPECT_EQ(pParty->pCharacters[0].classType, CLASS_MM8_MINOTAUR);
    }
    if (!enabled) {
        enhanced_minotaur_test::begin(game, std::nullopt);
        EXPECT_FALSE(pParty->pCharacters[0].mm8ClassForm);
        enhanced_minotaur_test::finish(game);
        EXPECT_FALSE(pParty->pCharacters[0].mm8ClassForm);
    }
}
