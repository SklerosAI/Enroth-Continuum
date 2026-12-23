#include <algorithm>
#include <array>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "MM8BountyTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/MM6/MM6FirstMapManualSave.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/SaveLoad.h"

#include "GUI/UI/MM6PartyCreationLayout.h"

#include "Library/Environment/Interface/Environment.h"

#include "Utility/ScopeGuard.h"

static constexpr auto budgetVariable = "ENROTH_CREATION_POINT_POOL";

static void enterCreation(EngineController &game) {
    game.pressGuiButton("MainMenu_NewGame");
    game.tick();
    if (current_screen_type != SCREEN_PARTY_CREATION)
        game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_PARTY_CREATION);
}

static void expectShownBudget(const TestMultiTape<DrawnText> &text, int points) {
    ASSERT_GT(text.size(), 0u);
    const GameTitle title = engine->gameTitle();
    const Recti field = title == GameTitle::MM8 ? Recti(152, 261, 40, 1) :
        Recti(title == GameTitle::MM6 ? mm6::party_creation::kBonusValue : Pointi(530, 410), Sizei(84, 1));
    EXPECT_EQ(std::ranges::count_if(text.back(), [&](const DrawnText &line) {
        return field.contains(line.position) && line.text == std::to_string(points);
    }), 1);
}

static void clickMight(EngineController &game, bool increase) {
    if (engine->gameTitle() == GameTitle::MM8)
        game.pressGuiButton(increase ? "PartyCreation_Plus0" : "PartyCreation_Minus0");
    else
        game.pressAndReleaseKey(increase ? PlatformKey::KEY_ADD : PlatformKey::KEY_SUBTRACT);
    game.tick();
}

static void resetCreation(EngineController &game) {
    if (engine->gameTitle() == GameTitle::MM6) {
        game.goToMainMenu();
        ASSERT_NO_FATAL_FAILURE(enterCreation(game));
    } else {
        game.pressGuiButton("PartyCreation_Clear");
        game.tick();
    }
}

static void checkBudgets(EngineController &game, TestController &test, CommonTapeRecorder &tapes) {
    const GameTitle title = engine->gameTitle();
    const bool mm8 = title == GameTitle::MM8;
    const bool mm6 = title == GameTitle::MM6;
    const int native = mm8 ? 15 : 50;
    const auto environment = Environment::createStandardEnvironment();
    const std::string original = environment->getenv(budgetVariable);
    const bool flag = engine->config->gameplay.FixCreationPointBudget.value();
    ScopeGuard restore([&] {
        environment->setenv(budgetVariable, original);
        engine->config->gameplay.FixCreationPointBudget.setValue(flag);
    });
    for (int choice : {0, 50, 10, 200, -1}) {
        SCOPED_TRACE(choice);
        const int selected = choice == 50 ? native : choice > 0 ? choice * (mm8 ? 1 : 4) : 0;
        const int pool = selected ? selected : native;
        environment->setenv(budgetVariable, choice > 0 ? std::to_string(selected) : choice == -1 ? "200points" : "");
        ASSERT_NO_FATAL_FAILURE(enterCreation(game));
        auto text = tapes.drawnTexts();
        auto allocation = tapes.custom([] {
            return std::pair{pParty->pCharacters[0]._stats[ATTRIBUTE_MIGHT], CharacterCreation_GetUnspentAttributePointCount()};
        });
        test.startTaping();
        ScopeGuard stop([&] { test.stopTaping(); });
        game.tick();
        const int openingPool = !mm8 && !mm6 && !selected ? 0 : pool;
        ASSERT_EQ(allocation.back().second, openingPool);
        ASSERT_NO_FATAL_FAILURE(expectShownBudget(text, openingPool));
        if (choice <= 0) {
            ASSERT_NO_FATAL_FAILURE(resetCreation(game));
            EXPECT_EQ(allocation.back().second, native);
            ASSERT_NO_FATAL_FAILURE(expectShownBudget(text, native));
        } else if (choice != 50) {
            if (mm8) {
                for (int face = 0; face < 24 && pParty->pCharacters[0].classType != CLASS_MM8_TROLL; ++face) {
                    game.pressGuiButton("PartyCreation_FaceNext");
                    game.tick();
                }
                ASSERT_EQ(pParty->pCharacters[0].classType, CLASS_MM8_TROLL);
            }
            ASSERT_EQ(allocation.back(), (std::pair{14, pool}));
            if (!mm8) {
                game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_2);
                game.tick();
                clickMight(game, true);
                EXPECT_EQ(allocation.back(), (std::pair{14, pool - 1}));
                clickMight(game, false);
                EXPECT_EQ(allocation.back(), (std::pair{14, pool}));
                game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
                game.tick();
            }
            clickMight(game, true);
            EXPECT_EQ(allocation.back(), (std::pair{mm6 ? 15 : 16, pool - 1}));
            ASSERT_NO_FATAL_FAILURE(expectShownBudget(text, pool - 1));
            clickMight(game, false);
            EXPECT_EQ(allocation.back(), (std::pair{14, pool}));
            clickMight(game, false);
            clickMight(game, false);
            clickMight(game, false);
            EXPECT_EQ(allocation.back(), (std::pair{12, pool + (mm6 ? 2 : 4)}));
            ASSERT_NO_FATAL_FAILURE(resetCreation(game));
            ASSERT_EQ(allocation.back(), (std::pair{14, pool}));
            ASSERT_NO_FATAL_FAILURE(expectShownBudget(text, pool));
            const int capCost = mm6 ? 11 : mm8 ? 10 : 8;
            for (int raise = 0; raise <= capCost; ++raise)
                clickMight(game, true);
            EXPECT_EQ(allocation.back(), (std::pair{mm6 ? 25 : mm8 ? 34 : 30, pool - capCost}));
            ASSERT_NO_FATAL_FAILURE(expectShownBudget(text, pool - capCost));
        }
        game.goToMainMenu();
    }
    environment->setenv(budgetVariable, mm8 ? "200" : "800");
    engine->config->gameplay.FixCreationPointBudget.setValue(false);
    ASSERT_NO_FATAL_FAILURE(enterCreation(game));
    auto text = tapes.drawnTexts();
    test.startTaping();
    game.tick();
    EXPECT_NO_FATAL_FAILURE(expectShownBudget(text, mm8 || mm6 ? native : 0));
}

using CreationStats = std::array<int, 7>;

static CreationStats savedStats(const Character &character) {
    return {character._stats[ATTRIBUTE_MIGHT], character._stats[ATTRIBUTE_INTELLIGENCE], character._stats[ATTRIBUTE_PERSONALITY],
            character._stats[ATTRIBUTE_ENDURANCE], character._stats[ATTRIBUTE_ACCURACY], character._stats[ATTRIBUTE_SPEED],
            character._stats[ATTRIBUTE_LUCK]};
}

static void startMM6Party(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(enterCreation(game));
    for (PlatformKey key : {PlatformKey::KEY_DIGIT_1, PlatformKey::KEY_DIGIT_2, PlatformKey::KEY_DIGIT_3, PlatformKey::KEY_DIGIT_4}) {
        game.pressAndReleaseKey(key);
        game.tick();
        for (int skill = 0; skill < 3; ++skill) {
            game.pressGuiButton(fmt::format("PartyCreation_Skill{}", skill));
            game.tick();
        }
        for (int stat = 0; stat < 7; ++stat) {
            for (int point = 0; point < 3; ++point)
                clickMight(game, true);
            game.pressAndReleaseKey(PlatformKey::KEY_DOWN);
            game.tick();
        }
    }
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick();
}

static void checkReload(EngineController &game, TestController &test, CommonTapeRecorder &tapes) {
    const auto environment = Environment::createStandardEnvironment();
    const std::string original = environment->getenv(budgetVariable);
    ScopeGuard restore([&] { environment->setenv(budgetVariable, original); });
    environment->setenv(budgetVariable, "");
    if (engine->gameTitle() == GameTitle::MM6) {
        ASSERT_NO_FATAL_FAILURE(startMM6Party(game));
    } else {
        game.startNewGame();
    }
    auto saved = tapes.custom([] {
        std::vector<CreationStats> members;
        for (const Character &character : pParty->pCharacters)
            members.push_back(savedStats(character));
        return members;
    });
    auto lastLoaded = tapes.custom([] { return engine->_lastLoadedSaveFileName; });
    test.startTaping();
    game.tick();
    const auto native = saved.back();
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick();
    const std::string slot = getCurrentQuickSave();
    environment->setenv(budgetVariable, "800");
    game.pressAndReleaseKey(PlatformKey::KEY_F9);
    game.skipLoadingScreen();
    game.tick();
    EXPECT_CONTAINS(lastLoaded, slot);
    EXPECT_EQ(saved.back(), native);
}

GAME_TEST(MM6CreationPointBudget, NativeAndCustomPoolsRespectExchangeAndRestart) {
    // A new MM6 party uses one shared pool and each stat keeps its native bounds.
    checkBudgets(game, test, tapes);
}

GAME_TEST(MM6CreationPointBudget, LoadingKeepsSavedCharacterStats) {
    // A saved party keeps its allocation when the creation option changes.
#ifdef _WIN32
    GTEST_SKIP() << "The MM6 save control requires an owner-only temporary profile";
#else
    const auto temporary = std::filesystem::canonical(std::filesystem::temp_directory_path());
    std::string profile = (temporary / "mm6-restart-creation-budget-XXXXXX").string();
    ASSERT_NE(::mkdtemp(profile.data()), nullptr);
    ScopeGuard clean([&] {
        game.runGameRoutine([] {
            mm6::disarmFirstMapManualSave();
            mm6::testing::setNativeProfileRootForTest({});
        });
        std::filesystem::remove_all(profile);
    });
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });
    checkReload(game, test, tapes);
#endif
}

GAME_TEST(MM7CreationPointBudget, NativeAndCustomPoolsRespectExchangeAndClear) {
    // The preallocated MM7 party stays native when off. Custom creation starts with the full shared pool.
    checkBudgets(game, test, tapes);
}

GAME_TEST(MM7CreationPointBudget, LoadingKeepsSavedCharacterStats) {
    // A saved party keeps its allocation when the creation option changes.
    checkReload(game, test, tapes);
}

GAME_TEST(MM8CreationPointBudget, NativeAndCustomPoolsRespectExchangeAndClear) {
    // The protagonist gets one pool and Troll Might retains its asymmetric exchange and reachable cap.
    checkBudgets(game, test, tapes);
}

GAME_TEST(MM8CreationPointBudget, DISABLED_SurplusCanStartAndRecruitAndReloadKeepStats) {
    // A high budget can finish at the native caps and leaves recruited and loaded attributes intact.
    const auto environment = Environment::createStandardEnvironment();
    const std::string original = environment->getenv(budgetVariable);
    ScopeGuard restore([&] { environment->setenv(budgetVariable, original); });
    environment->setenv(budgetVariable, "200");
    ASSERT_NO_FATAL_FAILURE(enterCreation(game));
    auto text = tapes.drawnTexts();
    auto screen = tapes.screen();
    auto remaining = tapes.custom([] { return CharacterCreation_GetUnspentAttributePointCount(); });
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(expectShownBudget(text, 200));
    for (int skill = 0; skill < 2; ++skill) {
        game.pressGuiButton(fmt::format("PartyCreation_Skill{}", skill));
        game.tick();
    }
    game.pressGuiButton("PartyCreation_OK");
    game.tick();
    ASSERT_EQ(screen.back(), SCREEN_PARTY_CREATION);
    for (int stat = 0; stat < 7; ++stat) {
        for (int press = 0; press < 40; ++press) {
            const int previous = remaining.back();
            game.pressGuiButton(fmt::format("PartyCreation_Plus{}", stat));
            game.tick();
            if (remaining.back() == previous)
                break;
        }
    }
    ASSERT_GT(remaining.back(), 0);
    ASSERT_NO_FATAL_FAILURE(expectShownBudget(text, remaining.back()));
    test.stopTaping();

    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));

    auto hero = tapes.custom([] { return savedStats(pParty->pCharacters.rosterAt(0)); });
    auto recruit = tapes.custom([] { return savedStats(pParty->pCharacters.rosterAt(2)); });
    auto slots = tapes.custom([] { return pParty->pCharacters.size(); });
    auto lastLoaded = tapes.custom([] { return engine->_lastLoadedSaveFileName; });
    test.startTaping();
    game.tick();
    const auto created = hero.back();
    const auto waiting = recruit.back();
    ASSERT_NO_FATAL_FAILURE(bounty_test::recruitDeliveryCleric(game));
    EXPECT_EQ(slots.back(), 2u);
    EXPECT_EQ(hero.back(), created);
    EXPECT_EQ(recruit.back(), waiting);
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick();
    const std::string slot = getCurrentQuickSave();
    ASSERT_TRUE(ufs->exists("saves/" + slot));
    environment->setenv(budgetVariable, "10");
    game.pressAndReleaseKey(PlatformKey::KEY_F9);
    game.skipLoadingScreen();
    game.tick();
    EXPECT_CONTAINS(lastLoaded, slot);
    EXPECT_EQ(slots.back(), 2u);
    EXPECT_EQ(hero.back(), created);
    EXPECT_EQ(recruit.back(), waiting);
}
