#include <algorithm>
#include <array>
#include <cstdlib>
#include <functional>
#include <memory>
#include <tuple>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "GameTestCommon.h"
#include "MM8BountyTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Localization.h"
#include "Engine/Tables/TileTable.h"
#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8ServiceFeedback.h"
#include "Engine/MM8/MM8PersonalBuffs.h"
#include "Engine/Spells/MM8RacialSpells.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UIRest.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Media/Audio/SoundList.h"
#include "Utility/ScopeGuard.h"

static void prepareRest(EngineController &game, int count) {
    game.goToMainMenu();
    createClassProfileHero(game);
    // The rest transaction starts after the authored opening greeting, before any later clock advance.
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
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

static void removePeriodicRecoverySources(Character &character) {
    // Native five-minute recovery is independent of rest: skill, Body buff and functional gear can restore HP/SP.
    // Exact no-healing fixtures declare all three absent; active extension buffs are seeded separately below.
    character.inventory.clear();
    character.setSkillValue(SKILL_REGENERATION, CombinedSkillValue::none());
    character.pCharacterBuffs[CHARACTER_BUFF_REGENERATION].Reset();
    ASSERT_FALSE(character.getActualSkillValue(SKILL_REGENERATION));
    ASSERT_FALSE(character.pCharacterBuffs[CHARACTER_BUFF_REGENERATION].Active());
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
        ASSERT_NO_FATAL_FAILURE(removePeriodicRecoverySources(member));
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
        expectNativeBuffs(member, true);
        EXPECT_EQ(member.health, member.GetMaxHealth());
        EXPECT_EQ(member.mana, member.GetMaxMana());
    }
    expectNativeBuffs(inactive, true);
    EXPECT_TRUE(mm8::partyLevitates());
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
        expectNativeBuffs(member, true);
    }
    expectNativeBuffs(inactive, true);
    EXPECT_EQ(pParty->uNumDeaths, 0);
}

GAME_TEST(MM8Rest, FoodRefusalAndExactMealHealEveryOccupiedMemberAndEndTheirRestedBuffs) {
    for (int count : {1, 2, 5}) {
        SCOPED_TRACE(count);
        game.goToMainMenu();
        test.prepareForNextTest();
        checkOrdinaryRest(game, count);
    }
}

GAME_TEST(MM8Rest, TerminalMembersLoseRestedBuffsWithoutBeingRevivedOrHealingInactiveRecords) {
    prepareRest(game, 5);
    const bool noActors = engine->config->debug.NoActors.value();
    ScopeGuard restore([&] { engine->config->debug.NoActors.setValue(noActors); });
    engine->config->debug.NoActors.setValue(true);
    const Time expiry = pParty->GetPlayingTime() + Duration::fromDays(20);
    const std::array conditions = {CONDITION_DEAD, CONDITION_PETRIFIED, CONDITION_ERADICATED};
    for (int slot = 2; slot < 5; ++slot) {
        auto &member = pParty->pCharacters[slot];
        // Petrified bodies still receive native periodic recovery. Declare no item/skill contribution and an
        // active zero-power Body buff, so a periodic tick cannot hide the rest transaction's terminal HP policy.
        ASSERT_NO_FATAL_FAILURE(removePeriodicRecoverySources(member));
        auto &regeneration = member.pCharacterBuffs[CHARACTER_BUFF_REGENERATION];
        ASSERT_TRUE(regeneration.Apply(expiry, MASTERY_MASTER, 0, 0, 0));
        member.conditions.set(conditions[slot - 2], pParty->GetPlayingTime());
        member.health = 0;
        member.mana = 3;
        seedLongBuffs(member, expiry);
        ASSERT_FALSE(member.getActualSkillValue(SKILL_REGENERATION));
        ASSERT_TRUE(regeneration.Active());
        EXPECT_EQ(regeneration.power, 0);
        ASSERT_TRUE(member.pCharacterBuffs[CHARACTER_BUFF_BLESS].Active());
        expectNativeBuffs(member, true);
    }
    pParty->SetFood(foodRequiredToRest);
    game.pressAndReleaseButton(BUTTON_LEFT, {190, 177});
    game.tick();
    for (int slot = 2; slot < 5; ++slot) {
        const auto &member = pParty->pCharacters[slot];
        EXPECT_TRUE(member.conditions.has(conditions[slot - 2]));
        EXPECT_EQ(member.health, 0);
        EXPECT_EQ(member.mana, 3);
        EXPECT_FALSE(member.pCharacterBuffs[CHARACTER_BUFF_REGENERATION].Active());
        EXPECT_FALSE(member.pCharacterBuffs[CHARACTER_BUFF_BLESS].Active());
        expectNativeBuffs(member, true);
    }
}

GAME_TEST(MM8Rest, RestEndsOnlyTheFirstTwentyPersonalBuffs) {
    // A rest ended every personal buff, where MM8 keeps Personality, Speed, Resist Water, Water Walk, Glamour, Levitate
    // and Mist Form.
    prepareRest(game, 1);
    const bool noActors = engine->config->debug.NoActors.value();
    ScopeGuard restore([&] { engine->config->debug.NoActors.setValue(noActors); });
    engine->config->debug.NoActors.setValue(true);
    Character &hero = pParty->pCharacters[0];
    const Time expiry = pParty->GetPlayingTime() + Duration::fromDays(20);
    for (CharacterBuff buff : {CHARACTER_BUFF_STRENGTH, CHARACTER_BUFF_PERSONALITY})
        ASSERT_TRUE(hero.pCharacterBuffs[buff].Apply(expiry, MASTERY_MASTER, 7, 0, 0));
    ASSERT_TRUE(mm8::applyPersonalBuff(&hero.mm8CharacterBuffs[CHARACTER_BUFF_MM8_GLAMOUR], expiry, MASTERY_MASTER, 7));
    pParty->SetFood(foodRequiredToRest);
    auto food = tapes.food();
    auto buffs = tapes.custom([&hero] {
        return std::tuple(hero.pCharacterBuffs[CHARACTER_BUFF_STRENGTH].Active(), hero.pCharacterBuffs[CHARACTER_BUFF_PERSONALITY].Active(),
                          hero.mm8CharacterBuffs[CHARACTER_BUFF_MM8_GLAMOUR].Active());
    });
    test.startTaping();
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, {190, 177}); // Rest & Heal.
    game.tick();
    EXPECT_EQ(food.delta(), -foodRequiredToRest);
    EXPECT_EQ(buffs, tape(std::tuple(true, true, true), std::tuple(false, true, true)));
}

GAME_TEST(MM8Rest, RestShowsItsClockAndWaitControlChangesOnHover) {
    // The resting clock stays visible while the five-minute wait control responds to the mouse.
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(107)));
    game.goToGame();
    game.moveMouse(0, 0);
    auto screens = tapes.screen();
    auto quads = tapes.hudQuads();
    auto text = tapes.drawnTexts();
    auto time = tapes.custom([] { return pParty->GetPlayingTime(); });
    test.startTaping();
    game.tick();
    game.pressGuiButton("Game_Rest");
    game.tick();
    ASSERT_EQ(screens.back(), SCREEN_REST);
    EXPECT_CONTAINS(quads.back(), (DrawnQuad{"restmain", {0, 0}}));
    EXPECT_CONTAINS(quads.back(), [&](const DrawnQuad &quad) { return quad.texture == "r5mu"; });
    for (LstrId label : {LSTR_DAY_CAPITALIZED, LSTR_MONTH, LSTR_YEAR})
        EXPECT_TRUE(text.back().contains([&](const DrawnText &line) { return line.text.starts_with(localization->str(label)); }));
    game.hoverGuiButton("Rest_Wait5Minutes");
    game.tick();
    EXPECT_CONTAINS(quads.back(), [&](const DrawnQuad &quad) { return quad.texture == "r5mh"; });
    const Time beforeWait = time.back();
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    ASSERT_NO_FATAL_FAILURE(finishRest(game));
    EXPECT_EQ(time.back() - beforeWait, Duration::fromMinutes(5));
    EXPECT_EQ(screens, tape(SCREEN_GAME, SCREEN_REST));
    game.tick(); // The clock draws the completed wait's time on the next frame.
    const CivilTime now = time.back().toCivilTime();
    const auto clock = fmt::format("{}:{:02} {}", now.hourAmPm, now.minute, localization->amPm(now.isPm));
    EXPECT_TRUE(text.back().contains([&](const DrawnText &line) { return line.text == clock; }));
}

GAME_TEST(MM8Rest, WaitButtonsKeepBuffsAndUseNativeMinuteDawnWithoutRestHealing) {
    prepareRest(game, 2);
    const bool noActors = engine->config->debug.NoActors.value();
    ScopeGuard restore([&] { engine->config->debug.NoActors.setValue(noActors); });
    engine->config->debug.NoActors.setValue(true);
    auto &hero = pParty->pCharacters[0];
    ASSERT_NO_FATAL_FAILURE(removePeriodicRecoverySources(hero));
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

GAME_TEST(MM8Rest, WaitingShortensRecoveryByTheTimeWaited) {
    // Waiting in the Rest dialog with the run toggle on shortened recovery by only half the time waited.
    const bool noActors = engine->config->debug.NoActors.value();
    const bool alwaysRun = engine->config->settings.AlwaysRun.value();
    ScopeGuard restore([&] {
        engine->config->debug.NoActors.setValue(noActors);
        engine->config->settings.AlwaysRun.setValue(alwaysRun);
    });
    for (bool run : {true, false}) {
        SCOPED_TRACE(run);
        engine->config->settings.AlwaysRun.setValue(run);
        prepareRest(game, 1);
        engine->config->debug.NoActors.setValue(true);
        auto &hero = pParty->pCharacters[0];
        ASSERT_NO_FATAL_FAILURE(removePeriodicRecoverySources(hero));
        hero.timeToRecovery = Duration::fromMinutes(10); // Declared recovery fixture, longer than the wait.
        pParty->_roundingDt = 0_ticks; // Halved recovery on the walk in carries an odd tick into the next pass.
        auto time = tapes.time();
        auto recovery = charTapes.custom(0, [](const Character &character) { return character.timeToRecovery; });
        test.startTaping();
        game.tick(); // Record the initial state before input.
        game.pressAndReleaseButton(BUTTON_LEFT, {190, 319}); // Wait 5 minutes.
        game.tick();
        finishRest(game);
        test.stopTaping();
        EXPECT_EQ(time.delta(), Duration::fromMinutes(5));
        EXPECT_EQ(recovery, tape(Duration::fromMinutes(10), Duration::fromMinutes(5)));
        EXPECT_EQ(current_screen_type, SCREEN_REST);
    }
}

static void checkRestEncounter(EngineController &game, TestController &test, CommonTapeRecorder &tapes, int count,
                               const std::function<void()> &capture = {}) {
    prepareRest(game, count);
    auto &map = pMapTable->pInfos[engine->_currentLoadedMapId];
    const int chance = map.encounterChance;
    const bool noDamage = engine->config->debug.NoDamage.value();
    ScopeGuard restore([&] {
        map.encounterChance = chance;
        engine->config->debug.NoDamage.setValue(noDamage);
    });
    // Force only the encounter roll and protect the wounded test party from attacks after the window closes.
    map.encounterChance = 100;
    engine->config->debug.NoDamage.setValue(true);
    ASSERT_FALSE(engine->config->debug.NoActors.value());
    const auto before = pParty->GetPlayingTime();
    const auto expiry = before + Duration::fromDays(20);
    for (auto &member : pParty->pCharacters) {
        ASSERT_NO_FATAL_FAILURE(removePeriodicRecoverySources(member));
        member.health = 1;
        member.mana = 0;
        seedLongBuffs(member, expiry);
    }
    pParty->SetFood(foodRequiredToRest);
    const auto food = pParty->GetFood();
    const auto oldCount = pActors.size();
    auto sounds = tapes.sounds();
    auto status = tapes.statusBar();
    test.startTaping();
    game.pressAndReleaseButton(BUTTON_LEFT, {190, 177});
    game.tick();
    game.tick(); // Process the encounter's queued Escape.
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_EQ(currentRestType, REST_NONE);
    EXPECT_EQ(pParty->GetFood(), food);
    EXPECT_CONTAINS(status, "Encounter!");
    EXPECT_CONTAINS(sounds.flatten(), mm8::kRestEncounterSound);
    EXPECT_MISSES(sounds.flatten(), SOUND_encounter);
    EXPECT_GE(pParty->GetPlayingTime() - before, Duration::fromMinutes(60));
    EXPECT_LT(pParty->GetPlayingTime() - before, Duration::fromMinutes(66));
    EXPECT_EQ(std::ranges::count_if(pParty->pCharacters, [](const Character &member) {
        return member.conditions.has(CONDITION_SLEEP);
    }), count - 1);
    for (const auto &member : pParty->pCharacters) {
        EXPECT_EQ(member.health, 1);
        EXPECT_EQ(member.mana, 0);
        expectNativeBuffs(member, true);
    }
    ASSERT_GT(pActors.size(), oldCount);
    for (size_t index = oldCount; index < pActors.size(); ++index) {
        const auto &actor = pActors[index];
        bool water = false;
        int face = -1;
        ODM_GetFloorLevel(actor.initialPosition, &water, &face);
        EXPECT_FALSE(water);
        for (const auto &model : pOutdoor->pBModels)
            EXPECT_GE((actor.initialPosition.xy() - model.boundingCenter.xy()).length(), model.boundingRadius);
    }
    if (capture)
        capture();
}

GAME_TEST(MM8Rest, NativeEncounterCueAndActorGateMatchOriginalExecutable) {
    const auto &exe = mm8::executable();
    ASSERT_EQ(exe.u8(0x432538), 0x68);
    EXPECT_EQ(exe.i32(0x432539), std::to_underlying(mm8::kRestEncounterSound));
    const auto *sound = pSoundList->soundInfo(mm8::kRestEncounterSound);
    ASSERT_NE(sound, nullptr);
    EXPECT_EQ(sound->name, "encounter");
    ASSERT_EQ(exe.u8(0x44F118), 0x83);
    EXPECT_EQ(exe.u8(0x44F11A), 40);
    EXPECT_EQ(exe.u8(0x44F11F), 41);
    EXPECT_EQ(exe.u8(0x44F124), 44);
    ASSERT_EQ(exe.u8(0x44F129), 0xE8);
    EXPECT_EQ(0x44F129 + 5 + exe.i32(0x44F12A), 0x4093F1); // Native CanAct gate before placement RNG.
    ASSERT_EQ(exe.u8(0x44F26A), 0xE8);
    EXPECT_EQ(0x44F26A + 5 + exe.i32(0x44F26B), 0x46155D); // Original integer distance approximation.
    EXPECT_EQ(exe.i32(0x44F281), 256);
    EXPECT_EQ(exe.u8(0x44F287), 0x7C); // Reject a point inside the model radius plus margin.
}

GAME_TEST(MM8Rest, EncounterWakesOneMemberWithoutFoodOrHealingAndSpawnsOutsideModels) {
    for (int count : {1, 2, 5}) {
        SCOPED_TRACE(count);
        game.goToMainMenu();
        test.prepareForNextTest();
        checkRestEncounter(game, test, tapes, count);
    }
}

GAME_TEST(MM8Rest, NoEncounterWithoutAnEligibleMapActor) {
    // Actor state, buff and native-family fixtures isolate the original eligibility gate.
    for (int mode = 0; mode < 11; ++mode) {
        SCOPED_TRACE(mode);
        game.goToMainMenu();
        test.prepareForNextTest();
        prepareRest(game, 5);
        auto &map = pMapTable->pInfos[engine->_currentLoadedMapId];
        const int chance = map.encounterChance;
        ScopeGuard restore([&] { map.encounterChance = chance; });
        map.encounterChance = 100;
        if (mode == 0) {
            clearActorsForTest();
        } else {
            const std::array states = {Dead, Dying, Removed, Summoned, Disabled};
            for (auto &actor : pActors) {
                if (mode <= 5) {
                    actor.aiState = states[mode - 1];
                } else if (mode <= 7) {
                    const auto buff = mode == 6 ? ACTOR_BUFF_STONED : ACTOR_BUFF_PARALYZED;
                    ASSERT_TRUE(actor.buffs[buff].Apply(pParty->GetPlayingTime() + Duration::fromDays(20), MASTERY_MASTER, 1, 0, -1));
                } else {
                    actor.monsterInfo.id = static_cast<MonsterId>(mode == 8 ? 121 : mode == 9 ? 124 : 133);
                }
            }
        }
        const auto count = pActors.size();
        auto sounds = tapes.sounds();
        auto status = tapes.statusBar();
        test.startTaping();
        pParty->SetFood(foodRequiredToRest);
        game.pressAndReleaseButton(BUTTON_LEFT, {190, 177});
        game.tick();
        EXPECT_EQ(currentRestType, REST_HEAL);
        EXPECT_EQ(pParty->GetFood(), 0);
        EXPECT_EQ(pActors.size(), count);
        finishRest(game);
        game.goToGame();
        EXPECT_MISSES(status, "Encounter!");
        EXPECT_MISSES(sounds.flatten(), mm8::kRestEncounterSound);
        // Authored map timers may add actors during the eight-hour rest, independently of the encounter gate.
    }
}

GAME_TEST(MM8Rest, CtrlShiftRLeavesTheGameRunning) {
    // Ctrl+Shift+R started an MM7 trace recording, which threw out of the game loop because MM8 can't encode that save.
    game.goToMainMenu();
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    game.goToGame();
    auto screen = tapes.screen();
    test.startTaping();
    for (PlatformEventType type : {EVENT_KEY_PRESS, EVENT_KEY_RELEASE}) {
        auto event = std::make_unique<PlatformKeyEvent>();
        event->type = type;
        event->window = application->window();
        event->key = PlatformKey::KEY_R;
        event->mods = MOD_CTRL | MOD_SHIFT;
        game.postEvent(std::move(event));
    }
    game.tick();
    EXPECT_EQ(screen, tape(SCREEN_GAME)); // A modified R isn't the rest key.
}

GAME_TEST(MM8Rest, NoEncounterWhenEveryPlacementCandidateIsBlocked) {
    prepareRest(game, 2);
    auto &map = pMapTable->pInfos[engine->_currentLoadedMapId];
    const int chance = map.encounterChance;
    ASSERT_FALSE(pOutdoor->pBModels.empty());
    auto &model = pOutdoor->pBModels.front();
    const auto radius = model.boundingRadius;
    ScopeGuard restore([&] {
        map.encounterChance = chance;
        model.boundingRadius = radius;
    });
    map.encounterChance = 100;
    model.boundingRadius = 1000000; // Explicit geometry fixture blocks the entire native encounter search ring.
    const auto before = pParty->GetPlayingTime();
    const auto count = pActors.size();
    pParty->SetFood(foodRequiredToRest);
    auto sounds = tapes.sounds();
    test.startTaping();
    game.pressAndReleaseButton(BUTTON_LEFT, {190, 177});
    game.tick();
    EXPECT_EQ(currentRestType, REST_HEAL);
    EXPECT_EQ(pParty->GetFood(), 0);
    EXPECT_EQ(pParty->GetPlayingTime() + remainingRestTime, before + Duration::fromHours(8));
    EXPECT_EQ(pActors.size(), count);
    EXPECT_MISSES(sounds.flatten(), mm8::kRestEncounterSound);
    // Restore the obstacle before resuming the world. This case tests placement refusal, not map collision changes.
    model.boundingRadius = radius;
    finishRest(game);
    game.goToGame();
}

static void checkNativeTerrainFood(EngineController &game, const std::function<void()> &capture = {}) {
    prepareRest(game, 1);
    game.goToGame();
    const bool noActors = engine->config->debug.NoActors.value();
    const bool noDamage = engine->config->debug.NoDamage.value();
    ScopeGuard restore([&] {
        engine->config->debug.NoActors.setValue(noActors);
        engine->config->debug.NoDamage.setValue(noDamage);
    });
    // Native-map placement and protection fixtures isolate terrain pricing, not campaign travel or combat.
    engine->config->debug.NoActors.setValue(true);
    engine->config->debug.NoDamage.setValue(true);
    bool found = false;
    for (MapId map : pMapTable->pInfos.indices()) {
        if (!pMapTable->pInfos[map].fileName.ends_with(".odm"))
            continue;
        game.teleportTo(map, Vec3f(0, 0, 1000), 0);
        for (int y = 1; y < 127 && !found; ++y) {
            for (int x = 1; x < 127; ++x) {
                const auto &tile = pOutdoor->pTerrain.tileDataByGrid({x, y});
                if (tile.sourceTileset != 3)
                    continue;
                Vec3f point((x - 64) * 512 + 256, (63 - y) * 512 + 256, 0);
                point.z = pOutdoor->pTerrain.heightByPos(point);
                bool water = false;
                int face = -1;
                point.z = ODM_GetFloorLevel(point, &water, &face);
                if (water || face != -1)
                    continue;
                game.teleportTo(map, point, 0);
                game.tick(2);
                found = true;
                break;
            }
        }
        if (found)
            break;
    }
    ASSERT_TRUE(found);
    ASSERT_EQ(pOutdoor->pTerrain.tileDataByGrid(worldToGrid(pParty->pos)).sourceTileset, 3);
    // The first matching terrain may be on the already-loaded map, whose actors predate NoActors.
    for (auto &actor : pActors)
        actor.aiState = Removed;
    ASSERT_FALSE(pParty->uFlags & (PARTY_FLAG_AIRBORNE | PARTY_FLAG_STANDING_ON_WATER));
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_REST);
    EXPECT_EQ(foodRequiredToRest, 4);
    pParty->pCharacters[0].health = 1;
    pParty->SetFood(4);
    if (capture)
        capture();
    const auto before = pParty->GetPlayingTime();
    pParty->SetFood(3);
    game.pressAndReleaseButton(BUTTON_LEFT, {190, 177});
    game.tick();
    EXPECT_EQ(currentRestType, REST_NONE);
    EXPECT_EQ(pParty->GetFood(), 3);
    EXPECT_EQ(pParty->GetPlayingTime(), before);
    pParty->SetFood(4);
    game.pressAndReleaseButton(BUTTON_LEFT, {190, 177});
    game.tick();
    EXPECT_EQ(currentRestType, REST_HEAL);
    EXPECT_EQ(pParty->GetFood(), 0);
    EXPECT_EQ(pParty->GetPlayingTime() + remainingRestTime, before + Duration::fromHours(8));
    finishRest(game);
    game.goToGame();
    EXPECT_EQ(pParty->pCharacters[0].health, pParty->pCharacters[0].GetMaxHealth());
}

GAME_TEST(MM8Rest, OriginalTerrainIdentityChargesFourFoodAndRefusesThree) {
    checkNativeTerrainFood(game);
}

GAME_TEST(MM8Rest, MM7DragonFollowerFlagCannotIncreaseNativeRestFood) {
    prepareRest(game, 2);
    const int expected = foodRequiredToRest;
    ASSERT_GT(expected, 0);
    game.goToGame();
    auto &npc = pNPCStats->pNPCData[57];
    const auto flags = npc.flags;
    const bool noActors = engine->config->debug.NoActors.value();
    ScopeGuard restore([&] { npc.flags = flags; engine->config->debug.NoActors.setValue(noActors); });
    npc.flags |= NPC_HIRED; // MM8 registration metadata cannot act as MM7's specific Dragon follower.
    engine->config->debug.NoActors.setValue(true);
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_REST);
    EXPECT_EQ(foodRequiredToRest, expected);
    pParty->SetFood(expected);
    game.pressAndReleaseButton(BUTTON_LEFT, {190, 177});
    game.tick();
    EXPECT_EQ(currentRestType, REST_HEAL);
    EXPECT_EQ(pParty->GetFood(), 0);
    finishRest(game);
    game.goToGame();
}

GAME_TEST(MM8Rest, EveryRaceRestsOnTheSameMealAndWakesFullyHealed) {
    // MM8 rests every race alike. The party's races don't change the meal, and every member wakes with full hit and
    // spell points, a Lich with no soul jar included.
    prepareRest(game, 1);
    const int meal = foodRequiredToRest;
    ASSERT_GT(meal, 0);
    game.goToGame();
    const bool noActors = engine->config->debug.NoActors.value();
    ScopeGuard restore([&] { engine->config->debug.NoActors.setValue(noActors); });
    engine->config->debug.NoActors.setValue(true); // Explicit encounter suppression isolates the rest transaction.
    pParty->pCharacters.setActiveRosterIds(std::array<size_t, 5>{0, 2, 3, 4, 5}); // Roster membership fixture.
    for (int slot = 1; slot < 5; ++slot)
        GameUI_ReloadPlayerPortraits(slot, pParty->pCharacters[slot].uCurrentFace);
    auto food = tapes.food();
    auto hps = charTapes.hps();
    auto mps = charTapes.mps();
    test.startTaping();
    for (const auto &classes : {std::array{CLASS_MM8_LICH, CLASS_MM8_VAMPIRE, CLASS_MM8_DRAGON, CLASS_MM8_DARK_ELF},
                                std::array{CLASS_MM8_NECROMANCER, CLASS_MM8_CLERIC, CLASS_MM8_TROLL, CLASS_MM8_MINOTAUR}}) {
        SCOPED_TRACE(std::to_underlying(classes[0]));
        for (int slot = 1; slot < 5; ++slot)
            pParty->pCharacters[slot].classType = classes[slot - 1]; // Class fixtures, one race per member.
        game.pressAndReleaseKey(PlatformKey::KEY_R);
        game.tick();
        ASSERT_EQ(current_screen_type, SCREEN_REST);
        EXPECT_EQ(foodRequiredToRest, meal);
        for (auto &member : pParty->pCharacters) {
            ASSERT_NO_FATAL_FAILURE(removePeriodicRecoverySources(member));
            member.health = 1;
            member.mana = 0;
        }
        pParty->SetFood(meal); // Exact meal fixture.
        game.tick(); // The wounded party on the rest screen, before the click.
        game.pressAndReleaseButton(BUTTON_LEFT, {190, 177});
        game.tick();
        ASSERT_EQ(currentRestType, REST_HEAL);
        ASSERT_NO_FATAL_FAILURE(finishRest(game));
        game.goToGame();
        EXPECT_CONTAINS(hps, tape(1, 1, 1, 1, 1));
        EXPECT_CONTAINS(mps, tape(0, 0, 0, 0, 0));
        EXPECT_EQ(food.back(), 0);
        for (int slot = 0; slot < 5; ++slot) {
            SCOPED_TRACE(slot);
            const Character &member = pParty->pCharacters[slot];
            EXPECT_TRUE(member.CanAct());
            EXPECT_EQ(hps.back()[slot], member.GetMaxHealth());
            EXPECT_EQ(mps.back()[slot], member.GetMaxMana());
        }
    }
    EXPECT_EQ(food, tape(7, meal, 0, meal, 0)); // A new party carries seven food.
}

GAME_TEST(MM8Rest, DISABLED_TerrainFoodCapture) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *path = std::getenv("MM8_REST_TERRAIN_CAPTURE_PATH");
    ASSERT_TRUE(isOffscreenCapturePath(path));
    checkNativeTerrainFood(game, [&] { writeOffscreenCapture(path, drawOffscreenGameFrame(game, true)); });
}

GAME_TEST(MM8Rest, DISABLED_EncounterCapture) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *path = std::getenv("MM8_REST_ENCOUNTER_CAPTURE_PATH");
    ASSERT_TRUE(isOffscreenCapturePath(path));
    checkRestEncounter(game, test, tapes, 5, [&] { writeOffscreenCapture(path, drawOffscreenGameFrame(game, true)); });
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


GAME_TEST(MM8Rest, RapidRestThenEscapeDropsOldInputOnlyAfterAnAcceptedEncounter) {
    const bool oldFix = engine->config->gameplay.FixMM8RestEncounterInput.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8RestEncounterInput.setValue(oldFix));
    for (bool fixed : {false, true}) {
        SCOPED_TRACE(fixed);
        game.goToMainMenu();
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(prepareRest(game, 5)); // Actual R opens the native rest window.
        engine->config->gameplay.FixMM8RestEncounterInput.setValue(fixed);
        auto &map = pMapTable->pInfos[engine->_currentLoadedMapId];
        const int oldChance = map.encounterChance;
        const bool oldDamage = engine->config->debug.NoDamage.value();
        ScopeGuard restore([&] { map.encounterChance = oldChance; engine->config->debug.NoDamage.setValue(oldDamage); });
        map.encounterChance = 100; // Declared encounter-roll prerequisite; native eligibility and placement still run.
        engine->config->debug.NoDamage.setValue(true);
        ASSERT_FALSE(engine->config->debug.NoActors.value());
        for (Character &member : pParty->pCharacters) {
            ASSERT_NO_FATAL_FAILURE(removePeriodicRecoverySources(member));
            member.health = 1;
            member.mana = 0;
            seedLongBuffs(member, pParty->playing_time + Duration::fromDays(20));
        }
        pParty->SetFood(foodRequiredToRest);
        const auto food = pParty->GetFood();
        const auto before = pParty->playing_time;
        const size_t actors = pActors.size();
        auto sounds = tapes.sounds();
        test.startTaping();
        // All physical keys enter one frame after the first R opens the window. R/Escape alone cannot distinguish
        // the policies: Escape itself clears the queue. Stale H executes a real extra hour only in native-off mode.
        game.pressAndReleaseKey(PlatformKey::KEY_R);
        game.pressAndReleaseKey(PlatformKey::KEY_H);
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick(2);
        EXPECT_EQ(current_screen_type, SCREEN_GAME);
        EXPECT_EQ(currentRestType, REST_NONE);
        EXPECT_EQ(pParty->GetFood(), food);
        const auto encounterAndQueuedWait = Duration::fromMinutes(fixed ? 60 : 120);
        EXPECT_GE(pParty->playing_time - before, encounterAndQueuedWait);
        EXPECT_LT(pParty->playing_time - before, encounterAndQueuedWait + Duration::fromMinutes(6));
        EXPECT_GT(pActors.size(), actors);
        EXPECT_EQ(std::ranges::count(sounds.flatten(), mm8::kRestEncounterSound), 1);
        EXPECT_EQ(std::ranges::count_if(pParty->pCharacters, [](const Character &member) {
            return member.conditions.has(CONDITION_SLEEP);
        }), fixed ? 4 : 0); // Finishing native-off's stale Wait also clears Sleep through ordinary Escape.
        for (const Character &member : pParty->pCharacters) {
            EXPECT_EQ(member.health, 1);
            EXPECT_EQ(member.mana, 0);
            expectNativeBuffs(member, true);
        }
        test.stopTaping();
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE); // A later ordinary input remains usable in both settings.
        game.tick();
        EXPECT_EQ(current_screen_type, SCREEN_MENU);
    }
}

GAME_TEST(MM8Rest, RefusedRapidRestKeepsItsQueuedEscapeAndDoesNotClaimAnEncounter) {
    const bool oldFix = engine->config->gameplay.FixMM8RestEncounterInput.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8RestEncounterInput.setValue(oldFix));
    for (bool eligible : {false, true}) {
        SCOPED_TRACE(eligible);
        game.goToMainMenu();
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(prepareRest(game, 5));
        engine->config->gameplay.FixMM8RestEncounterInput.setValue(true);
        auto &map = pMapTable->pInfos[engine->_currentLoadedMapId];
        const int oldChance = map.encounterChance;
        ScopeGuard restore([&] { map.encounterChance = oldChance; });
        map.encounterChance = 100;
        // Two independent non-acceptance predicates: native spawning has no eligible actor, or food refuses first.
        if (!eligible)
            for (Actor &actor : pActors)
                actor.aiState = Removed; // Complete original records remain. Removed bodies fail native CanAct.
        std::vector<MonsterId> originalActors;
        for (const Actor &actor : pActors)
            originalActors.push_back(actor.monsterInfo.id);
        pParty->SetFood(eligible ? foodRequiredToRest - 1 : foodRequiredToRest);
        const auto food = pParty->GetFood();
        const auto before = pParty->playing_time;
        auto sounds = tapes.sounds();
        test.startTaping();
        game.pressAndReleaseKey(PlatformKey::KEY_R);
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick(2);
        EXPECT_EQ(current_screen_type, SCREEN_GAME); // Its pending Escape was not dropped by the enabled cleanup.
        EXPECT_EQ(currentRestType, REST_NONE);
        // Long ordinary rest may run authored map timers. Preserve the original bank rather than clearing it or
        // treating unrelated timer actors as an accepted encounter. Food refusal advances no such world time.
        ASSERT_GE(pActors.size(), originalActors.size());
        for (size_t index = 0; index < originalActors.size(); ++index)
            EXPECT_EQ(pActors[index].monsterInfo.id, originalActors[index]);
        if (eligible)
            EXPECT_EQ(pActors.size(), originalActors.size());
        EXPECT_MISSES(sounds.flatten(), mm8::kRestEncounterSound);
        if (eligible) {
            EXPECT_EQ(pParty->GetFood(), food);
            EXPECT_LT(pParty->playing_time - before, Duration::fromMinutes(1));
        } else {
            // No eligible encounter proceeds through ordinary paid full healing; Escape finishes its remaining time.
            EXPECT_EQ(pParty->GetFood(), 0);
            EXPECT_GE(pParty->playing_time - before, Duration::fromHours(8));
            EXPECT_LT(pParty->playing_time - before, Duration::fromHours(8) + Duration::fromMinutes(1));
        }
        test.stopTaping();
    }
}
