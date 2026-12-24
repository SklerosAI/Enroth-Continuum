#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8MinotaurConsumerTestHelpers.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"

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
        GTEST_SKIP() << "Requires ENROTH_MM8_ENHANCED_MINOTAUR=1 at startup";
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
        GTEST_SKIP() << "Requires ENROTH_MM8_ENHANCED_MINOTAUR=1 at startup";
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

GAME_TEST(MM8MinotaurConsumers, SkillHelpMarksEverySchoolGrandmasterAsALordStepUntilPromotion) {
    // Character screen skill help shows Self magic and the chosen school learnable to Master by a Minotaur, with
    // Grandmaster marked as a promotion step, and every rank learnable by its Lord.
    if (!mm8::mods::enhancedMinotaurEnabled(GameTitle::MM8)) {
        EXPECT_FALSE(engine->_mm8SessionResources->view().enhancedMinotaurDefaultPath);
        GTEST_SKIP() << "Requires ENROTH_MM8_ENHANCED_MINOTAUR=1 at startup";
    }
    for (MinotaurPath path : paths) {
        SCOPED_TRACE(std::to_underlying(path));
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(create(game, path));
        const std::array<Skill, 4> schools = {SKILL_SPIRIT, SKILL_MIND, SKILL_BODY, pathSkill(path)};
        for (Skill skill : schools)
            pParty->pCharacters[0].setSkillValue(skill, CombinedSkillValue::novice());
        auto texts = tapes.drawnTexts();
        auto identityTape = tapes.custom([] { return mm8::characterClassIdentity(pParty->pCharacters[0]); });
        const auto shown = [&](Color color, Mastery mastery) {
            const std::string line = fmt::format("{::}{}", color.tag(), localization->masteryName(mastery));
            return std::ranges::any_of(texts.back(), [&](const DrawnText &text) { return text.text.find(line) != std::string::npos; });
        };
        test.startTaping();
        game.tick(); // Record the initial state.
        for (bool promoted : {false, true}) {
            SCOPED_TRACE(promoted);
            if (promoted)
                ASSERT_NO_FATAL_FAILURE(promoteFixture(game, path));
            game.goToInventory(0);
            game.pressGuiButton("CharacterWindow_Skills");
            game.tick();
            for (Skill skill : schools) {
                SCOPED_TRACE(std::to_underlying(skill));
                const auto button = std::ranges::find(pGUIWindow_CurrentMenu->vButtons,
                    fmt::format("CharacterSkill_{}", *mm8::nativeSkill(skill)), &GUIButton::id);
                ASSERT_NE(button, pGUIWindow_CurrentMenu->vButtons.end());
                const auto point = (*button)->rect.center();
                game.pressButton(BUTTON_RIGHT, point);
                game.tick();
                for (Mastery mastery : {MASTERY_NOVICE, MASTERY_EXPERT, MASTERY_MASTER})
                    EXPECT_TRUE(shown(ui_character_skillinfo_can_learn, mastery));
                EXPECT_EQ(shown(ui_character_skillinfo_can_learn, MASTERY_GRANDMASTER), promoted);
                EXPECT_EQ(shown(ui_character_skillinfo_can_learn_gm, MASTERY_GRANDMASTER), !promoted);
                game.releaseButton(BUTTON_RIGHT, point);
                game.tick();
            }
            game.goToGame();
        }
        test.stopTaping();
        EXPECT_EQ(identityTape, tape(mm8::enhancedMinotaurClass(path, false), mm8::enhancedMinotaurClass(path, true)));
    }
}

GAME_TEST(MM8MinotaurConsumers, CreationNamesTheChosenPathAndPlayShowsThePlainClassName) {
    // The stats page named an enhanced Minotaur "Minotaur (Light)" during play, while creation cut the path off its
    // class label.
    if (!mm8::mods::enhancedMinotaurEnabled(GameTitle::MM8)) {
        EXPECT_FALSE(engine->_mm8SessionResources->view().enhancedMinotaurDefaultPath);
        GTEST_SKIP() << "Requires ENROTH_MM8_ENHANCED_MINOTAUR=1 at startup";
    }
    const Pointi classLabel(130, 128);
    for (MinotaurPath path : paths) {
        SCOPED_TRACE(std::to_underlying(path));
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(enhanced_minotaur_test::begin(game, path));
        auto texts = tapes.drawnTexts();
        auto titles = tapes.titleLines();
        auto bounds = tapes.textBounds();
        const std::string label = path == MinotaurPath::MINOTAUR_PATH_LIGHT ? "Light Minotaur" : "Dark Minotaur";
        test.startTaping();
        game.tick();
        EXPECT_TRUE(std::ranges::any_of(texts.back(), [&](const DrawnText &text) { return text.text == label; }));
        const auto drawn = std::ranges::find(bounds.back(), label, &DrawnTextBounds::text);
        EXPECT_NE(drawn, bounds.back().end()); // A label wider than its field is drawn cut short.
        for (const DrawnTextBounds &arrow : bounds.back())
            if (arrow.text == ">" && drawn != bounds.back().end())
                EXPECT_FALSE(arrow.bounds.intersects(drawn->bounds));
        game.pressButton(BUTTON_RIGHT, classLabel);
        game.tick();
        EXPECT_TRUE(std::ranges::any_of(titles.back(), [&](const DrawnLine &line) { return line.text == label; }));
        game.releaseButton(BUTTON_RIGHT, classLabel);
        game.tick();
        test.stopTaping();
        ASSERT_NO_FATAL_FAILURE(enhanced_minotaur_test::finish(game));
        const std::string name = pParty->pCharacters[0].name;
        const auto header = [&](std::string_view className) {
            return std::ranges::any_of(texts.back(), [&](const DrawnText &text) {
                return text.text.contains(NameAndTitle(name, className) + "\f");
            });
        };
        const auto namesPath = [&] {
            return std::ranges::any_of(texts.back(), [](const DrawnText &text) {
                return text.text.contains("(Light)") || text.text.contains("(Dark)");
            });
        };
        test.startTaping();
        game.pressAndReleaseKey(PlatformKey::KEY_I);
        game.tick(2); // The world key queues the inventory message for the next frame.
        game.pressAndReleaseKey(PlatformKey::KEY_C);
        game.tick();
        ASSERT_EQ(current_character_screen_window, WINDOW_CHARACTER_STATS);
        EXPECT_TRUE(header("Minotaur"));
        EXPECT_FALSE(namesPath());
        ASSERT_NO_FATAL_FAILURE(promoteFixture(game, path));
        game.tick();
        ASSERT_EQ(mm8::characterClassIdentity(pParty->pCharacters[0]), mm8::enhancedMinotaurClass(path, true));
        EXPECT_TRUE(header("Minotaur Lord"));
        EXPECT_FALSE(namesPath());
        test.stopTaping();
    }
}

GAME_TEST(MM8MinotaurConsumers, SkillHelpShowsTheClericCeilingsForAuxiliarySkills) {
    // Skill help capped an enhanced Minotaur's Merchant at Expert, and its Repair Item, Alchemy and Learning below the
    // Cleric's.
    if (!mm8::mods::enhancedMinotaurEnabled(GameTitle::MM8)) {
        EXPECT_FALSE(engine->_mm8SessionResources->view().enhancedMinotaurDefaultPath);
        GTEST_SKIP() << "Requires ENROTH_MM8_ENHANCED_MINOTAUR=1 at startup";
    }
    const std::array<Skill, 4> skills = {SKILL_MERCHANT, SKILL_REPAIR, SKILL_ALCHEMY, SKILL_LEARNING};
    // The highest rank drawn as learnable now and the highest drawn as learnable after promotion, per skill.
    using Ceilings = std::array<std::pair<Mastery, Mastery>, 4>;
    for (MinotaurPath path : paths) {
        SCOPED_TRACE(std::to_underlying(path));
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(create(game, path));
        auto texts = tapes.drawnTexts();
        const auto ceiling = [&](Color color) {
            Mastery result = MASTERY_NONE;
            for (Mastery mastery : allSkillMasteries()) {
                const std::string line = fmt::format("{::}{}", color.tag(), localization->masteryName(mastery));
                const auto drawsLine = [&](const DrawnText &text) { return text.text.contains(line); };
                if (std::ranges::any_of(texts.back(), drawsLine))
                    result = mastery;
            }
            return result;
        };
        for (Skill skill : skills)
            pParty->pCharacters[0].setSkillValue(skill, CombinedSkillValue::novice());
        std::vector<Ceilings> shown;
        std::vector<std::string> shieldLabels;
        std::vector<std::string> shieldRefusals;
        test.startTaping();
        for (bool promoted : {false, true}) {
            SCOPED_TRACE(promoted);
            if (promoted)
                ASSERT_NO_FATAL_FAILURE(promoteFixture(game, path));
            game.goToInventory(0);
            game.pressGuiButton("CharacterWindow_Skills");
            game.tick();
            Ceilings ceilings;
            for (size_t i = 0; i < skills.size(); ++i) {
                SCOPED_TRACE(std::to_underlying(skills[i]));
                const auto button = std::ranges::find(pGUIWindow_CurrentMenu->vButtons,
                    fmt::format("CharacterSkill_{}", *mm8::nativeSkill(skills[i])), &GUIButton::id);
                ASSERT_NE(button, pGUIWindow_CurrentMenu->vButtons.end());
                const auto point = (*button)->rect.center();
                game.pressButton(BUTTON_RIGHT, point);
                game.tick();
                ceilings[i] = {ceiling(ui_character_skillinfo_can_learn), ceiling(ui_character_skillinfo_can_learn_gm)};
                game.releaseButton(BUTTON_RIGHT, point);
                game.tick();
            }
            shown.push_back(ceilings);
            game.goToGame();
            ASSERT_NO_FATAL_FAILURE(askTeacher(game, SKILL_SHIELD));
            shieldLabels.push_back(learnLabel());
            shieldRefusals.push_back(localization->format(LSTR_THIS_SKILL_LEVEL_CAN_NOT_BE_LEARNED_BY,
                localization->className(pParty->pCharacters[0])));
            game.goToGame();
        }
        test.stopTaping();
        EXPECT_EQ(shown, (std::vector<Ceilings>{
            {{{MASTERY_MASTER, MASTERY_NONE}, {MASTERY_EXPERT, MASTERY_NONE}, {MASTERY_EXPERT, MASTERY_NONE}, {MASTERY_EXPERT, MASTERY_NONE}}},
            {{{MASTERY_MASTER, MASTERY_NONE}, {MASTERY_EXPERT, MASTERY_NONE}, {MASTERY_EXPERT, MASTERY_NONE}, {MASTERY_EXPERT, MASTERY_NONE}}}}));
        EXPECT_EQ(shieldLabels, shieldRefusals);
    }
}
