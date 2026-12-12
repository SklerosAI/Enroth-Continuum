#include "Testing/Game/GameTest.h"
#include "MM8MinotaurConsumerTestHelpers.h"

using MinotaurPath = mm8::EnhancedMinotaurPath;
using minotaur_consumer_test::paths;
using minotaur_consumer_test::pathSkill;
using minotaur_consumer_test::create;
using minotaur_consumer_test::acquire;
using minotaur_consumer_test::cast;
using minotaur_consumer_test::askTeacher;
using minotaur_consumer_test::learnLabel;
using minotaur_consumer_test::promoteFixture;

GAME_TEST(MM8MinotaurConsumers, BothPathsAcquireSelfAndChosenMagicThroughNativeGuildInput) {
    if (!mm8::mods::enhancedMinotaurEnabled(GameTitle::MM8)) {
        EXPECT_THROW(engine->_mm8SessionResources->view().classForms->resolve(8,
            mm8::enhancedMinotaurClass(MinotaurPath::MINOTAUR_PATH_LIGHT, false).form), Exception);
        return;
    }
    for (MinotaurPath path : paths) {
        SCOPED_TRACE(std::to_underlying(path));
        ASSERT_NO_FATAL_FAILURE(create(game, path));
        ASSERT_NO_FATAL_FAILURE(acquire(game, path));
        auto &hero = pParty->pCharacters[0];
        // Explicit mana reserve isolates the learned-state consumer; it is not a rest/level/training claim.
        hero.mana = 200;
        for (int native : {45, 58, 69, path == MinotaurPath::MINOTAUR_PATH_LIGHT ? 78 : 90})
            ASSERT_NO_FATAL_FAILURE(cast(game, *mm8::engineSpell(native)));
        EXPECT_EQ(mm8::characterClassIdentity(hero), mm8::enhancedMinotaurClass(path, false));
        EXPECT_EQ(hero.maxSkillMastery(pathSkill(path)), MASTERY_MASTER);
    }
}

GAME_TEST(MM8MinotaurConsumers, GrandmastersRequireMatchingLordAndRequoteTheRetainedRecipient) {
    if (!mm8::mods::enhancedMinotaurEnabled(GameTitle::MM8)) {
        EXPECT_FALSE(mm8::mods::enhancedMinotaurEnabled(GameTitle::MM8));
        return;
    }
    for (MinotaurPath path : paths) {
        SCOPED_TRACE(std::to_underlying(path));
        ASSERT_NO_FATAL_FAILURE(create(game, path));
        ASSERT_NO_FATAL_FAILURE(acquire(game, path));
        std::array skills = {SKILL_SPIRIT, SKILL_MIND, SKILL_BODY, pathSkill(path)};
        // Rank and prior Master training are declared prerequisites. Actual GM teaching below is not granted.
        for (Skill skill : skills)
            pParty->pCharacters[0].setSkillValue(skill, CombinedSkillValue(10, MASTERY_MASTER));
        pParty->SetGold(100000);
        for (Skill skill : skills) {
            const int gold = pParty->GetGold();
            ASSERT_NO_FATAL_FAILURE(askTeacher(game, skill));
            const auto &lord = engine->_mm8SessionResources->view().classForms->resolve(9, mm8::enhancedMinotaurClass(path, true).form);
            EXPECT_EQ(learnLabel(), localization->format(LSTR_YOU_HAVE_TO_BE_PROMOTED_TO_S_TO_LEARN, lord.rules.name));
            pack_test::pressHouseDialogue(game, DIALOGUE_MASTERY_TEACHER_LEARN);
            EXPECT_EQ(pParty->GetGold(), gold);
            EXPECT_EQ(pParty->pCharacters[0].getSkillValue(skill), CombinedSkillValue(10, MASTERY_MASTER));
            game.goToGame();
        }
        ASSERT_NO_FATAL_FAILURE(promoteFixture(game, path));
        EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters[0]), mm8::enhancedMinotaurClass(path, true));
        for (Skill skill : skills) {
            const int fee = mm8::masteryTrainingRules().fees[*mm8::nativeSkill(skill)][2];
            ASSERT_GT(fee, 0);
            pParty->SetGold(fee - 1);
            ASSERT_NO_FATAL_FAILURE(askTeacher(game, skill));
            pack_test::pressHouseDialogue(game, DIALOGUE_MASTERY_TEACHER_LEARN);
            EXPECT_EQ(pParty->GetGold(), fee - 1);
            EXPECT_EQ(pParty->pCharacters[0].getSkillValue(skill), CombinedSkillValue(10, MASTERY_MASTER));
            game.goToGame();
            pParty->SetGold(fee);
            ASSERT_NO_FATAL_FAILURE(askTeacher(game, skill));
            const auto identity = mm8::characterClassIdentity(pParty->pCharacters[0]);
            // Occupancy is a declared fixture. A native retained character replaces the quoted Lord in slot zero.
            pack_test::setOrder(std::array<size_t, 1>{2}, 0);
            const auto replacementSkill = pParty->pCharacters[0].getSkillValue(skill);
            pack_test::pressHouseDialogue(game, DIALOGUE_MASTERY_TEACHER_LEARN);
            EXPECT_EQ(pParty->GetGold(), fee);
            EXPECT_EQ(pParty->pCharacters[0].getSkillValue(skill), replacementSkill);
            EXPECT_EQ(pParty->pCharacters.rosterAt(0).getSkillValue(skill), CombinedSkillValue(10, MASTERY_MASTER));
            game.goToGame();
            pack_test::setOrder(std::array<size_t, 1>{0}, 0);
            ASSERT_NO_FATAL_FAILURE(askTeacher(game, skill));
            pack_test::pressHouseDialogue(game, DIALOGUE_MASTERY_TEACHER_LEARN);
            EXPECT_EQ(pParty->GetGold(), 0);
            EXPECT_EQ(pParty->pCharacters[0].getSkillValue(skill), CombinedSkillValue(10, MASTERY_GRANDMASTER));
            EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters[0]), identity);
            game.goToGame();
        }
    }
}
