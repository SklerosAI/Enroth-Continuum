#include <array>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8FortuneTestHelpers.h"

#include "Engine/Objects/Actor.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Tables/MapTable.h"
#include "GUI/UI/UIRest.h"

namespace daily_test {
static constexpr std::array<size_t, 5> order = {0, 7, 11, 28, 49};

static void expect(int days, int food, bool used) {
    EXPECT_EQ(pParty->days_played_without_rest, days);
    EXPECT_EQ(pParty->GetFood(), food);
    ASSERT_EQ(pParty->pCharacters.size(), order.size());
    for (size_t slot = 0; slot < order.size(); ++slot)
        EXPECT_EQ(pParty->pCharacters.rosterIdAt(slot), order[slot]);
    for (const auto &body : pParty->pCharacters) {
        EXPECT_EQ(body.uNumDivineInterventionCastsThisDay, used ? 2 : 0);
        EXPECT_EQ(body.uNumArmageddonCasts, used ? 2 : 0);
        EXPECT_EQ(body.conditions.has(CONDITION_WEAK), days > 1);
    }
    const auto &inactive = pParty->pCharacters.rosterAt(8);
    EXPECT_EQ(inactive.uNumDivineInterventionCastsThisDay, 2);
    EXPECT_EQ(inactive.uNumArmageddonCasts, 2);
    EXPECT_FALSE(inactive.conditions.has(CONDITION_WEAK));
}

static void quiesceLoadedActors() {
    ASSERT_FALSE(engine->config->debug.NoActors.value());
    for (auto &actor : pActors)
        actor.aiState = Removed; // Declared encounter isolation after complete native actor loading.
}

static void create(EngineController &game, bool monthEnd) {
    engine->config->debug.NoActors.setValue(false); // Preserve full original actors from the first creation map onward.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    ASSERT_FALSE(engine->config->debug.NoActors.value());
    game.teleportTo(pMapTable->GetMapInfo("pbp.odm"), {13858, -19595, 1}, 90);
    ASSERT_NO_FATAL_FAILURE(quiesceLoadedActors());
    pack_test::setOrder(order, 4);
    for (auto &body : pParty->pCharacters) {
        body.conditions.resetAll();
        body.inventory.clear();
        body.health = body.GetMaxHealth();
        body.timeToRecovery = 0_ticks;
    }
    pParty->playing_time = Time::fromDays(monthEnd ? 27 : 0) + Duration::fromHours(23) + Duration::fromMinutes(50);
    game.tick(); // Publish the explicit late-night clock prerequisite through the ordinary loop before seeding day state.
    ASSERT_EQ(pParty->uCurrentDayOfMonth, monthEnd ? 27 : 0);
    ASSERT_EQ(pParty->uCurrentHour, 23);
    pParty->days_played_without_rest = 1;
    pParty->SetFood(10);
    for (auto &body : pParty->pCharacters) {
        body.conditions.reset(CONDITION_WEAK);
        body.uNumDivineInterventionCastsThisDay = 2;
        body.uNumArmageddonCasts = 2;
    }
    auto &inactive = pParty->pCharacters.rosterAt(8);
    inactive.conditions.reset(CONDITION_WEAK);
    inactive.uNumDivineInterventionCastsThisDay = 2;
    inactive.uNumArmageddonCasts = 2;
    ASSERT_NO_FATAL_FAILURE(expect(1, 10, true));
}

static void dawnAndEscape(EngineController &game, int days, int food, int month, int day) {
    const auto items = ore_test::ownedItems(*pParty);
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_REST);
    game.pressGuiButton("Rest_WaitTillDawn");
    game.tick();
    ASSERT_GT(remainingRestTime, 0_ticks);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE); // Ordinary cancellation completes the planned remaining wait.
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_EQ(pParty->uCurrentMonth, month);
    EXPECT_EQ(pParty->uCurrentDayOfMonth, day);
    EXPECT_EQ(pParty->uCurrentHour, 5);
    EXPECT_EQ(pParty->uCurrentMinute, 0);
    ASSERT_NO_FATAL_FAILURE(expect(days, food, false));
    EXPECT_EQ(ore_test::ownedItems(*pParty), items);
    game.tick(10);
    ASSERT_NO_FATAL_FAILURE(expect(days, food, false)); // Later frames cannot repeat the same 3 AM transaction.
}

static void waitFiveMinutes(EngineController &game) {
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_REST);
    game.pressGuiButton("Rest_Wait5Minutes");
    game.tick();
    for (int frame = 0; frame < 100 && remainingRestTime > 0_ticks; ++frame)
        game.tick();
    ASSERT_EQ(remainingRestTime, 0_ticks);
    game.goToGame();
}
} // namespace daily_test

GAME_TEST(MM8NewDay, MonthStartAndOrdinaryDawnCancellationApplyOneOccupiedDayTransactionAndRetainInactiveOwners) {
    for (bool monthEnd : {false, true}) {
        SCOPED_TRACE(monthEnd);
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(daily_test::create(game, monthEnd));
        ASSERT_NO_FATAL_FAILURE(daily_test::dawnAndEscape(game, 2, 9, monthEnd ? 1 : 0, monthEnd ? 0 : 1));
        ASSERT_NO_FATAL_FAILURE(daily_test::waitFiveMinutes(game));
        ASSERT_NO_FATAL_FAILURE(daily_test::expect(2, 9, false));
    }
}

GAME_TEST(MM8NewDayProfile, DISABLED_WriteProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_NO_FATAL_FAILURE(daily_test::create(game, true));
    ASSERT_FALSE(engine->config->debug.NoActors.value());
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
}

GAME_TEST(MM8NewDayProfile, DISABLED_ContinueProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    engine->config->debug.NoDamage.setValue(true);
    engine->config->debug.NoActors.setValue(false); // Ordinary load must retain the complete saved actor material.
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "save000.mm8"));
    ASSERT_NO_FATAL_FAILURE(daily_test::quiesceLoadedActors());
    ASSERT_NO_FATAL_FAILURE(daily_test::expect(1, 10, true));
    ASSERT_NO_FATAL_FAILURE(daily_test::dawnAndEscape(game, 2, 9, 1, 0));
    ASSERT_FALSE(engine->config->debug.NoActors.value());
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, false));
}

GAME_TEST(MM8NewDayProfile, DISABLED_VerifyRetainedProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    engine->config->debug.NoDamage.setValue(true);
    engine->config->debug.NoActors.setValue(false); // Ordinary load must retain the complete saved actor material.
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "save000.mm8"));
    ASSERT_NO_FATAL_FAILURE(daily_test::quiesceLoadedActors());
    ASSERT_NO_FATAL_FAILURE(daily_test::expect(2, 9, false));
    ASSERT_NO_FATAL_FAILURE(daily_test::waitFiveMinutes(game));
    ASSERT_NO_FATAL_FAILURE(daily_test::expect(2, 9, false));
    for (auto &body : pParty->pCharacters) {
        body.uNumDivineInterventionCastsThisDay = 2;
        body.uNumArmageddonCasts = 2; // Declared exhausted daily resources for the next real day, not earned casts.
    }
    ASSERT_NO_FATAL_FAILURE(daily_test::dawnAndEscape(game, 3, 8, 1, 1));
}

GAME_TEST(MM8NewDay, SleeplessDawnKillsOrMaddensButNeverBoth) {
    // A character who died of sleeplessness at dawn was driven insane as well.
    ASSERT_NO_FATAL_FAILURE(daily_test::create(game, false));
    pParty->days_played_without_rest = 10; // Every character who lives through the next dawn goes insane.
    auto fates = charTapes.custom([](const Character &character) {
        return std::pair(character.conditions.has(CONDITION_DEAD), character.conditions.has(CONDITION_INSANE));
    });
    test.startTaping();
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_REST);
    game.pressGuiButton("Rest_WaitTillDawn");
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE); // Cancelling finishes the wait at once.
    game.tick();
    test.stopTaping();
    ASSERT_EQ(pParty->days_played_without_rest, 11);
    EXPECT_EQ(fates.front(), tape(std::pair(false, false), std::pair(false, false), std::pair(false, false), std::pair(false, false),
                                  std::pair(false, false)));
    EXPECT_TRUE(fates.back().contains(std::pair(true, false)));
    EXPECT_FALSE(fates.back().contains(std::pair(true, true)));
    EXPECT_FALSE(fates.back().contains(std::pair(false, false)));
}
