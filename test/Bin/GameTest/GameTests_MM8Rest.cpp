#include <array>
#include <cstdlib>
#include <functional>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8BountyTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/MM8/MM8PersonalBuffs.h"
#include "Engine/Spells/MM8RacialSpells.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UIRest.h"
#include "Utility/ScopeGuard.h"

static void prepareRest(EngineController &game, int count) {
    game.goToMainMenu();
    createClassProfileHero(game);
    if (count >= 2)
        bounty_test::recruitDeliveryCleric(game);
    if (count == 5) {
        // Native roster membership fixture isolates occupied iteration; acquisition of these three recruits is not claimed.
        const std::array<size_t, 5> members = {0, 2, 3, 4, 5};
        pParty->pCharacters.setActiveRosterIds(members);
        for (int slot = 2; slot < 5; ++slot)
            GameUI_ReloadPlayerPortraits(slot, pParty->pCharacters[slot].uCurrentFace);
    }
    ASSERT_EQ(pParty->pCharacters.size(), count);
    pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(107));
    game.goToGame();
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_REST);
    ASSERT_EQ(currentRestType, REST_NONE);
}

static void seedLongBuffs(Character &character, Time expiry) {
    // Long-lived buff fixtures prevent natural expiry from hiding an omitted rest reset.
    ASSERT_TRUE(character.pCharacterBuffs[CHARACTER_BUFF_BLESS].Apply(expiry, MASTERY_MASTER, 7, 0, 0));
    for (auto &buff : character.mm8CharacterBuffs) {
        ASSERT_TRUE(mm8::applyPersonalBuff(&buff, expiry, MASTERY_MASTER, 7));
        buff.isGM = true;
    }
}

static void expectNativeBuffs(const Character &character, bool active) {
    for (const auto &buff : character.mm8CharacterBuffs) {
        EXPECT_EQ(buff.Active(), active);
        EXPECT_EQ(buff.power, active ? 7 : 0);
        EXPECT_EQ(buff.skillMastery, active ? MASTERY_MASTER : MASTERY_NONE);
        EXPECT_EQ(buff.isGM, active);
    }
}

static void finishRest(EngineController &game) {
    for (int frame = 0; frame < 200 && remainingRestTime; ++frame)
        game.tick();
    ASSERT_EQ(remainingRestTime, 0_ticks);
}

static void checkOrdinaryRest(EngineController &game, int count, const std::function<void(const char *)> &capture = {}) {
    prepareRest(game, count);
    const bool noActors = engine->config->debug.NoActors.value();
    ScopeGuard restore([&] { engine->config->debug.NoActors.setValue(noActors); });
    engine->config->debug.NoActors.setValue(true); // Explicit encounter suppression isolates rest transactions.
    const Time before = pParty->GetPlayingTime();
    const Time expiry = before + Duration::fromDays(20);
    for (auto &member : pParty->pCharacters) {
        member.health = 1;
        member.mana = 0;
        seedLongBuffs(member, expiry);
    }
    auto &inactive = pParty->pCharacters.rosterAt(6);
    seedLongBuffs(inactive, expiry);
    inactive.health = 7;
    ASSERT_TRUE(mm8::partyLevitates());
    ASSERT_GT(foodRequiredToRest, 0);
    pParty->SetFood(foodRequiredToRest - 1); // Exact refusal/payment fixtures, with ordinary button input.
    game.pressAndReleaseButton(BUTTON_LEFT, {190, 177});
    game.tick();
    EXPECT_EQ(currentRestType, REST_NONE);
    EXPECT_EQ(pParty->GetPlayingTime(), before);
    for (const auto &member : pParty->pCharacters) {
        EXPECT_EQ(member.health, 1);
        EXPECT_EQ(member.mana, 0);
        expectNativeBuffs(member, true);
    }
    if (capture)
        capture("refused");
    pParty->SetFood(foodRequiredToRest);
    game.pressAndReleaseButton(BUTTON_LEFT, {190, 177});
    game.tick();
    ASSERT_EQ(currentRestType, REST_HEAL);
    EXPECT_EQ(pParty->GetFood(), 0);
    EXPECT_EQ(pParty->GetPlayingTime() + remainingRestTime, before + Duration::fromHours(8));
    for (const auto &member : pParty->pCharacters) {
        EXPECT_FALSE(member.pCharacterBuffs[CHARACTER_BUFF_BLESS].Active());
        expectNativeBuffs(member, false);
        EXPECT_EQ(member.health, member.GetMaxHealth());
        EXPECT_EQ(member.mana, member.GetMaxMana());
    }
    expectNativeBuffs(inactive, true);
    EXPECT_FALSE(mm8::partyLevitates()); // An inactive recruit's retained Levitate cannot keep the party airborne.
    EXPECT_TRUE(inactive.pCharacterBuffs[CHARACTER_BUFF_BLESS].Active());
    EXPECT_EQ(inactive.health, 7);
    if (capture)
        capture("resting");
    const Time planned = pParty->GetPlayingTime() + remainingRestTime;
    game.pressAndReleaseButton(BUTTON_LEFT, {190, 177}); // A second Heal cannot spend another meal.
    game.tick();
    EXPECT_EQ(pParty->GetFood(), 0);
    EXPECT_EQ(pParty->GetPlayingTime() + remainingRestTime, planned);
    finishRest(game);
    if (capture && current_screen_type == SCREEN_REST)
        capture("finished");
    game.goToGame();
    EXPECT_EQ(pParty->pCharacters.size(), count);
    for (const auto &member : pParty->pCharacters) {
        EXPECT_TRUE(member.CanAct());
        expectNativeBuffs(member, false);
    }
    expectNativeBuffs(inactive, true);
    EXPECT_EQ(pParty->uNumDeaths, 0);
}

GAME_TEST(MM8Rest, FoodRefusalAndExactMealHealEveryOccupiedMemberAndClearAllPersonalBuffs) {
    for (int count : {1, 2, 5}) {
        SCOPED_TRACE(count);
        game.goToMainMenu();
        test.prepareForNextTest();
        checkOrdinaryRest(game, count);
    }
}

GAME_TEST(MM8Rest, TerminalMembersLoseBuffsWithoutBeingRevivedOrHealingInactiveRecords) {
    prepareRest(game, 5);
    const bool noActors = engine->config->debug.NoActors.value();
    ScopeGuard restore([&] { engine->config->debug.NoActors.setValue(noActors); });
    engine->config->debug.NoActors.setValue(true);
    const Time expiry = pParty->GetPlayingTime() + Duration::fromDays(20);
    const std::array conditions = {CONDITION_DEAD, CONDITION_PETRIFIED, CONDITION_ERADICATED};
    for (int slot = 2; slot < 5; ++slot) {
        auto &member = pParty->pCharacters[slot];
        member.conditions.set(conditions[slot - 2], pParty->GetPlayingTime());
        member.health = 0;
        member.mana = 3;
        seedLongBuffs(member, expiry);
    }
    pParty->SetFood(foodRequiredToRest);
    game.pressAndReleaseButton(BUTTON_LEFT, {190, 177});
    game.tick();
    for (int slot = 2; slot < 5; ++slot) {
        const auto &member = pParty->pCharacters[slot];
        EXPECT_TRUE(member.conditions.has(conditions[slot - 2]));
        EXPECT_EQ(member.health, 0);
        EXPECT_EQ(member.mana, 3);
        expectNativeBuffs(member, false);
    }
}

GAME_TEST(MM8Rest, WaitButtonsKeepBuffsAndUseNativeMinuteDawnWithoutRestHealing) {
    prepareRest(game, 2);
    const bool noActors = engine->config->debug.NoActors.value();
    ScopeGuard restore([&] { engine->config->debug.NoActors.setValue(noActors); });
    engine->config->debug.NoActors.setValue(true);
    auto &hero = pParty->pCharacters[0];
    hero.health = 1;
    seedLongBuffs(hero, pParty->GetPlayingTime() + Duration::fromDays(20));
    for (const auto &[point, duration] : std::array{std::pair{Pointi(190, 319), Duration::fromMinutes(5)},
                                                  std::pair{Pointi(190, 287), Duration::fromHours(1)}}) {
        const auto before = pParty->GetPlayingTime();
        const auto food = pParty->GetFood();
        game.pressAndReleaseButton(BUTTON_LEFT, point);
        game.tick();
        EXPECT_EQ(pParty->GetPlayingTime() + remainingRestTime, before + duration);
        finishRest(game);
        EXPECT_EQ(current_screen_type, SCREEN_REST);
        EXPECT_EQ(hero.health, 1);
        EXPECT_EQ(pParty->GetFood(), food);
        expectNativeBuffs(hero, true);
    }
    const auto before = pParty->GetPlayingTime();
    game.pressAndReleaseButton(BUTTON_LEFT, {190, 255});
    game.tick();
    const auto planned = pParty->GetPlayingTime() + remainingRestTime;
    EXPECT_EQ(planned.toCivilTime().hour, 5);
    EXPECT_EQ(planned.toCivilTime().minute, 0);
    EXPECT_EQ((planned - before).ticks() % Duration::fromMinutes(1).ticks(), 0);
    finishRest(game);
    EXPECT_EQ(current_screen_type, SCREEN_REST);
    EXPECT_EQ(hero.health, 1);
    expectNativeBuffs(hero, true);
}

GAME_TEST(MM8Rest, DISABLED_OrdinaryRestCapture) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *stem = std::getenv("MM8_REST_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    checkOrdinaryRest(game, 5, [&](const char *name) {
        const auto path = fmt::format("{}-{}.png", stem, name);
        ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
        writeOffscreenCapture(path.c_str(), drawOffscreenGameFrame(game, true));
    });
}
