#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8BankTempleTestHelpers.h"
#include "MM8ChestTestHelpers.h"
#include "MM8JourneyTestHelpers.h"
#include "MM8QuestRepairsTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Application/GameConfig.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/FaceEnums.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Overlays.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8SessionRestore.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/PartyPlacement.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/Timer.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UIStatusBar.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"
#include "Utility/ScopeGuard.h"

namespace qr = quest_repairs_test;

void MM7_LoadLods(); // Reopens the game resources with the current gameplay config, as startup does.

static void clickDecorationEvent(EngineController &game, int eventId) {
    const auto found = std::ranges::find(pLevelDecorations, eventId, &LevelDecoration::uEventID);
    ASSERT_NE(found, pLevelDecorations.end());
    const int decoration = std::distance(pLevelDecorations.begin(), found);
    for (const auto &[offset, yaw] : std::array{
             std::pair{Vec3f(300, 0, 0), 180}, std::pair{Vec3f(-300, 0, 0), 0},
             std::pair{Vec3f(0, 300, 0), 270}, std::pair{Vec3f(0, -300, 0), 90}}) {
        game.teleportTo(engine->_currentLoadedMapId, found->vPosition + offset, yaw);
        try {
            game.pointMouseAtDecoration(decoration);
        } catch (const Exception &) {
            continue;
        }
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick();
        return;
    }
    FAIL() << "Cannot point at the decoration with event " << eventId;
}

static void beginSecretPerception(EngineController &game, AnyConfigEntry *secret, bool fixed) {
    if (secret)
        secret->setString(fixed ? "true" : "false");
    MM7_LoadLods(); // Map scripts are patched as each map loads.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    engine->config->gameplay.MM8OtherLootRerollInGame.setValue(false);
}

static void reloadGlobalEvents() {
    MM7_LoadLods();
    engine->_globalEventMap = EvtProgram::load(engine->resources()->eventsData("global.evt"), GameTitle::MM8);
}

static void enterSmugglersCove(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(qr::enterCove(game));
    game.pressGuiButton("Transition_Yes");
    game.tick();
    game.skipLoadingScreen();
    game.goToGame();
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("d07.blv"));
}

static bool hostileCoveGuard() {
    // The Cove's map reload turns groups 8, 10 and 11 hostile or calm.
    return std::ranges::any_of(pActors, [](const Actor &actor) {
        return (actor.group == 8 || actor.group == 10 || actor.group == 11) && actor.aiState != Removed &&
            actor.aiState != Disabled && actor.hp > 0 && (actor.attributes & ACTOR_AGGRESSOR);
    });
}

static void enterAtStart(EngineController &game, std::string_view map) {
    const MapId id = pMapTable->GetMapInfo(map);
    game.teleportTo(id, {0, 0, 1000}, 0); // A start point names a decoration of the loaded map.
    const auto placement = MapDestination(id, MAP_START_POINT_PARTY).resolvePlacement();
    ASSERT_TRUE(placement);
    game.teleportTo(id, placement->pos, 0);
    ASSERT_EQ(engine->_currentLoadedMapId, id);
}

static void waitTwoMonths(EngineController &game) {
    // 57 dawns are at least 56 whole days, the 1344 hours that the guard and pirate counters wait for.
    for (int dawn = 0; dawn < 57; ++dawn) {
        const ScreenType screen = current_screen_type;
        qr::isolate(); // Hostile monsters come back to a map within days, and the rest key refuses with them near.
        game.pressAndReleaseKey(PlatformKey::KEY_R);
        game.tick();
        ASSERT_EQ(current_screen_type, SCREEN_REST) << "dawn " << dawn << ", screen before " << std::to_underlying(screen)
            << ", airborne " << !!(pParty->uFlags & PARTY_FLAG_AIRBORNE) << ", on water " << !!(pParty->uFlags & PARTY_FLAG_STANDING_ON_WATER)
            << ", turn based " << pParty->bTurnBasedModeOn << ", hostiles near " << CheckActors_proximity()
            << ", status \"" << engine->_statusBar->get() << "\", map " << std::to_underlying(engine->_currentLoadedMapId)
            << ", position " << pParty->pos.x << " " << pParty->pos.y << " " << pParty->pos.z;
        game.pressGuiButton("Rest_WaitTillDawn");
        game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE); // Leaving the rest screen completes the planned wait.
        game.tick(2);
        ASSERT_EQ(current_screen_type, SCREEN_GAME);
    }
}

static void sleepTwoMonths(EngineController &game, std::string_view map, HouseId tavern) {
    // 57 nights are at least 56 whole days, the 1344 hours that the guard and pirate counters wait for.
    pParty->SetGold(1000); // Enough for 57 rooms.
    for (int night = 0; night < 57; ++night) {
        SCOPED_TRACE(night);
        ASSERT_NO_FATAL_FAILURE(enterVenue(game, map, tavern));
        const auto day = pParty->GetPlayingTime().toDays();
        game.pressGuiButton("HouseDialogue_Option0"); // Rent a room.
        game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE); // Leaving the rest screen completes the night.
        game.tick();
        game.goToGame();
        ASSERT_EQ(pParty->GetPlayingTime().toDays(), day + 1);
    }
}

static Blob saveSession() {
    const auto rng = application->component<EngineRandomComponent>()->captureGameplayState();
    const auto maps = captureMM8MapDeltas(pParty->GetPlayingTime());
    const auto dates = snapshotMM8DateSchedule();
    const MM8FreshSessionSource source{*pParty, *gameTimer, *pActiveOverlayList, *pNPCStats, rng, maps,
        engine->_globalEventMap, engine->_localEventMap, pMapTable->pInfos[engine->_currentLoadedMapId].fileName, "Quest", dates};
    Blob result;
    serialize(captureMM8FreshSession(source, engine->_mm8SessionResources->view()), &result);
    return result;
}

static void loadSession(EngineController &game, const Blob &bytes) {
    bool completed = false;
    game.runGameRoutine([&] {
        gameTimer->setPaused(true);
        mm8::beginSessionRestore(bytes, engine->_mm8SessionResources->view());
        GameUI_LoadPlayerPortraitsAndVoices();
        DoPrepareWorld(true, 1);
        mm8::completeSessionRestore();
        completed = true;
    });
    for (int tick = 0; tick < 256 && !completed; ++tick)
        game.tick(); // The loading screen hands control back on every frame it draws.
    ASSERT_TRUE(completed);
}

static bool hostileTempleGuard() {
    // The Temple of the Sun scripts turn groups 39 and 40 hostile or calm.
    return engine->_currentLoadedMapId == pMapTable->GetMapInfo("d22.blv") &&
        std::ranges::any_of(pActors, [](const Actor &actor) {
            return (actor.group == 39 || actor.group == 40) && (actor.attributes & ACTOR_AGGRESSOR);
        });
}

static bool ravenshorePirates() {
    // Ravenshore's map reload shows or hides the pirates of group 10.
    return engine->_currentLoadedMapId == pMapTable->GetMapInfo("out02.odm") &&
        std::ranges::any_of(pActors, [](const Actor &actor) {
            return actor.group == 10 && !(actor.attributes & ACTOR_UNKNOW11);
        });
}

static bool vaultOfTimeHidden() {
    return engine->_currentLoadedMapId == pMapTable->GetMapInfo("out02.odm") &&
        std::ranges::any_of(pOutdoor->faces, [](const BLVFace &face) {
            return face.eventId == 100 && (face.attributes & FACE_IsInvisible);
        });
}

static void clickVaultOfTime(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(qr::selectReadyHero(game)); // MM8 refuses face events without a ready active body.
    for (size_t i = 0; i < pOutdoor->faces.size(); ++i) {
        const BLVFace &face = pOutdoor->faces[i];
        if (face.eventId != 100 || !face.Clickable())
            continue;
        const Vec3f center = face.boundingBox.center();
        for (int distance : {96, 160, 256}) {
            for (int angle = 0; angle < 360; angle += 45) {
                const float radians = angle * std::numbers::pi_v<float> / 180;
                Vec3f stand(center.x + std::cos(radians) * distance, center.y + std::sin(radians) * distance, center.z);
                bool water = false;
                int floorFace = -1;
                stand.z = ODM_GetFloorLevel(stand, &water, &floorFace) + 1;
                if (water)
                    continue;
                const int yaw = (angle + 180) % 360;
                const int pitch = std::clamp<int>(std::lround(std::atan2(center.z - stand.z - pParty->eyeLevel, distance) *
                    180 / std::numbers::pi), -40, 40);
                game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch);
                pParty->velocity = {};
                try {
                    game.pointMouseAtFace(i);
                } catch (const Exception &) {
                    continue;
                }
                if (engine->PickMouseForInteraction().pid != Pid::face(i))
                    continue; // The face is in view but out of reach.
                game.pressAndReleaseButton(BUTTON_LEFT);
                game.tick();
                return;
            }
        }
    }
    FAIL() << "Cannot reach the Vault of Time";
}

static bool silverDustOffered() {
    // Journey's first topic sells Silver Dust of the Sea.
    return pDialogueWindow && std::ranges::any_of(pDialogueWindow->vButtons, [](const GUIButton *button) {
        return button->msg == UIMSG_SelectHouseNPCDialogueOption && button->msg_param == std::to_underlying(DIALOGUE_SCRIPTED_LINE_1);
    });
}

GAME_TEST(MM8HeartDeparture, ActualNativeHeartPickupAndPortalExitGrantTheSameOnceOnlyRewardWithoutConsumingTheHeart) {
    MM_AT_SCOPE_EXIT(qr::policies(true, true, true));
    for (const auto &heart : qr::hearts) {
        for (bool fixed : {false, true}) {
            SCOPED_TRACE(heart.dungeon);
            SCOPED_TRACE(fixed);
            test.prepareForNextTest();
            ASSERT_NO_FATAL_FAILURE(qr::begin(game, fixed));
            ASSERT_NO_FATAL_FAILURE(qr::recipientFixture());
            const auto initialXp = qr::experience(*pParty);
            const auto inactiveXp = pParty->pCharacters.rosterAt(3).experience;
            ASSERT_NO_FATAL_FAILURE(qr::heartMap(game, heart));
            ASSERT_NO_FATAL_FAILURE(qr::portalOut(game)); // No Heart: the new leave callback must award nothing.
            ASSERT_NO_FATAL_FAILURE(qr::expectExperience(initialXp, 0));
            EXPECT_FALSE(pParty->_questBits[static_cast<QuestBit>(heart.claimed)]);
            ASSERT_NO_FATAL_FAILURE(qr::takeHeart(game, heart));
            ASSERT_NO_FATAL_FAILURE(qr::portalOut(game));
            ASSERT_NO_FATAL_FAILURE(qr::expectExperience(initialXp, fixed ? 100000 : 0));
            ASSERT_NO_FATAL_FAILURE(qr::expectHeart(heart, fixed));
            // The ordinary Castle doorway reaches the outer Plane; its original leave reward remains authoritative.
            ASSERT_NO_FATAL_FAILURE(qr::heartMap(game, heart));
            ASSERT_NO_FATAL_FAILURE(qr::ordinaryHeartExit(game, heart));
            ASSERT_NO_FATAL_FAILURE(qr::portalOut(game));
            ASSERT_NO_FATAL_FAILURE(qr::expectExperience(initialXp, 100000));
            ASSERT_NO_FATAL_FAILURE(qr::expectHeart(heart, true));
            // Already-claimed control: revisit the same native Castle with the retained Heart and leave through magic.
            ASSERT_NO_FATAL_FAILURE(qr::heartMap(game, heart));
            ASSERT_NO_FATAL_FAILURE(qr::portalOut(game));
            ASSERT_NO_FATAL_FAILURE(qr::expectExperience(initialXp, 100000));
            ASSERT_NO_FATAL_FAILURE(qr::expectHeart(heart, true));
            EXPECT_EQ(pParty->pCharacters.rosterAt(3).experience, inactiveXp);
        }
    }
}

GAME_TEST(MM8HeartDeparture, EarthAndWaterPlanesPayTheHeartRewardOnceOnLeaving) {
    // Leaving the Plane of Earth or Water carrying its Heart pays every member once. Leaving without the Heart, or
    // leaving again after the reward, pays nothing.
    MM_AT_SCOPE_EXIT(qr::policies(true, true, true));
    struct Plane {
        std::string_view map;
        Vec3f arrival; // Where the shipped entrance event puts the party.
        int heart;
        int claimed;
        int complete;
    };
    const std::array<Plane, 2> planes = {{
        {"eleme.blv", Vec3f(0, 0, 49), 609, 244, 208}, // out01.evt event 505.
        {"elemw.odm", Vec3f(-6144, -20528, 1), 607, 241, 206}, // out08.evt event 508.
    }};
    const auto enterPlane = [&game](const Plane &plane) {
        game.teleportTo(pMapTable->GetMapInfo(plane.map), plane.arrival, 0);
        game.goToGame();
        qr::isolate();
    };
    for (const Plane &plane : planes) {
        SCOPED_TRACE(plane.map);
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(qr::begin(game));
        ASSERT_NO_FATAL_FAILURE(qr::recipientFixture());
        auto experience = tapes.totalExperience();
        auto claimed = tapes.questBit(static_cast<QuestBit>(plane.claimed));
        auto complete = tapes.questBit(static_cast<QuestBit>(plane.complete));
        auto hearts = tapes.custom([&plane] { return ore_test::countItem(*pParty, static_cast<ItemId>(plane.heart)); });
        test.startTaping();
        game.tick();

        enterPlane(plane);
        ASSERT_NO_FATAL_FAILURE(qr::portalOut(game));
        enterPlane(plane);
        ASSERT_TRUE(mm8::addItemById(&pParty->pCharacters.rosterAt(0).inventory, static_cast<ItemId>(plane.heart)));
        ASSERT_NO_FATAL_FAILURE(qr::portalOut(game));
        enterPlane(plane);
        ASSERT_NO_FATAL_FAILURE(qr::portalOut(game));
        test.stopTaping();

        EXPECT_EQ(experience.adjacentDeltas(), tape(int64_t{500000})); // 100000 for each of the five members.
        EXPECT_EQ(claimed, tape(false, true));
        EXPECT_EQ(complete, tape(false, true));
        EXPECT_EQ(hearts, tape(0, 1));
    }
}

GAME_TEST(MM8GuardReload, EarnedAggressionSurvivesActualCoveDepartureAndReentryWhileNativeReloadClearsIt) {
    MM_AT_SCOPE_EXIT(qr::policies(true, true, true));
    for (bool fixed : {false, true}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(qr::begin(game, true, fixed));
        ASSERT_NO_FATAL_FAILURE(qr::guardMap(game));
        ASSERT_NO_FATAL_FAILURE(qr::expectGuard(false));
        const auto timer = pParty->PartyTimes.CounterEventValues[5];
        const auto owned = ore_test::ownedItems(*pParty);
        const auto xp = pParty->pCharacters.rosterAt(0).experience;
        const int gold = pParty->GetGold();
        ASSERT_NO_FATAL_FAILURE(qr::portalOut(game)); // Already-calm control, no invented elapsed-month or crime receipt.
        ASSERT_NO_FATAL_FAILURE(qr::guardMap(game));
        ASSERT_NO_FATAL_FAILURE(qr::expectGuard(false));
        EXPECT_EQ(engine->_persistentVariables.mapVars[9], 0);
        EXPECT_EQ(pParty->PartyTimes.CounterEventValues[5], timer);
        const int victim = qr::guard();
        const MonsterId nativeId = pActors[victim].monsterInfo.id;
        const int nativeGroup = pActors[victim].group;
        const int nativeMaxHp = pActors[victim].monsterInfo.hp;
        ASSERT_NO_FATAL_FAILURE(qr::hitGuard(game));
        ASSERT_LT(pActors[victim].hp, nativeMaxHp);
        ASSERT_NO_FATAL_FAILURE(qr::portalOut(game));
        ASSERT_NO_FATAL_FAILURE(qr::guardMap(game));
        EXPECT_EQ(qr::guard(), victim);
        EXPECT_EQ(pActors[victim].monsterInfo.id, nativeId);
        EXPECT_EQ(pActors[victim].group, nativeGroup);
        EXPECT_EQ(pActors[victim].monsterInfo.hp, nativeMaxHp);
        EXPECT_EQ(pActors[victim].hp, nativeMaxHp); // Ordinary entry initializes living native actors at full HP.
        ASSERT_NO_FATAL_FAILURE(qr::expectGuard(fixed));
        ASSERT_NO_FATAL_FAILURE(qr::observeGuardAI(game, fixed));
        EXPECT_EQ(pParty->PartyTimes.CounterEventValues[5], timer);
        EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
        EXPECT_EQ(pParty->pCharacters.rosterAt(0).experience, xp);
        EXPECT_EQ(pParty->GetGold(), gold);
    }
}

GAME_TEST(MM8GuardReload, NecromancersGuildStaysHostileAfterASaveAndReload) {
    // Necromancers' Guild guards that the party had angered calmed down when the party saved and reloaded in the guild.
    MM_AT_SCOPE_EXIT(qr::policies(true, true, true));
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(qr::begin(game, true, fixed));
        ASSERT_NO_FATAL_FAILURE(enterAtStart(game, "d19.blv"));
        const auto found = std::ranges::find_if(pActors, [](const Actor &actor) {
            return (actor.group == 41 || actor.group == 42) && actor.aiState != Removed && actor.aiState != Disabled &&
                actor.hp > 0;
        });
        ASSERT_NE(found, pActors.end());
        const int victim = found->id;
        for (Actor &actor : pActors)
            if (actor.id != victim)
                actor.aiState = Removed;
        ASSERT_NO_FATAL_FAILURE(qr::hitActor(game, victim));
        const Blob saved = saveSession();
        ASSERT_NO_FATAL_FAILURE(loadSession(game, saved));
        auto hostile = tapes.custom([victim] { return static_cast<bool>(pActors[victim].attributes & ACTOR_AGGRESSOR); });
        auto grudge = tapes.questBit(static_cast<QuestBit>(229));
        test.startTaping();
        game.tick();
        test.stopTaping();
        EXPECT_EQ(hostile, tape(fixed));
        EXPECT_EQ(grudge, tape(false)); // The grudge only starts when the party leaves the guild.
    }
}

GAME_TEST(MM8GuardCalmDown, TempleOfTheSunForgivesThePartyTwoMonthsAfterTheBrazierLeft) {
    // Temple of the Sun clerics stayed hostile for good once the party had left the temple with the Nightshade Brazier.
    constexpr ItemId brazier = static_cast<ItemId>(604);
    auto &config = engine->config->gameplay;
    MM_AT_SCOPE_EXIT({
        config.FixMM8GuardCalmDown.setValue(true);
        qr::policies(true, true, true);
    });
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        config.FixMM8GuardCalmDown.setValue(fixed);
        ASSERT_NO_FATAL_FAILURE(qr::begin(game));
        ASSERT_NO_FATAL_FAILURE(enterAtStart(game, "d22.blv"));
        ASSERT_TRUE(std::ranges::any_of(pActors, [](const Actor &actor) { return actor.group == 39 || actor.group == 40; }));
        qr::isolate();
        auto &inventory = pParty->pCharacters.rosterAt(0).inventory;
        ASSERT_TRUE(mm8::addItemById(&inventory, brazier)); // The brazier the party takes from the temple.
        auto grudge = tapes.questBit(static_cast<QuestBit>(230));
        test.startTaping();
        game.tick();
        ASSERT_NO_FATAL_FAILURE(qr::portalOut(game));
        test.stopTaping();
        EXPECT_EQ(grudge, tape(false, true));
        const auto carried = inventory.find(brazier);
        ASSERT_TRUE(carried);
        inventory.take(carried); // The party hands the brazier over.
        ASSERT_NO_FATAL_FAILURE(enterAtStart(game, "d22.blv"));
        auto hostile = tapes.custom([] { return hostileTempleGuard(); });
        test.startTaping();
        game.tick();
        test.stopTaping();
        EXPECT_EQ(hostile, tape(true));
        qr::isolate();
        ASSERT_NO_FATAL_FAILURE(qr::portalOut(game));
        ASSERT_NO_FATAL_FAILURE(waitTwoMonths(game));
        auto laterGrudge = tapes.questBit(static_cast<QuestBit>(230));
        test.startTaping();
        game.tick();
        ASSERT_NO_FATAL_FAILURE(enterAtStart(game, "d22.blv"));
        test.stopTaping();
        EXPECT_EQ(laterGrudge, fixed ? tape(true, false) : tape(true));
        auto laterHostile = tapes.custom([] { return hostileTempleGuard(); });
        test.startTaping();
        game.tick();
        test.stopTaping();
        EXPECT_EQ(laterHostile, tape(!fixed));
    }
}

GAME_TEST(MM8BlackmailWererats, HandingInTheLetterCalmsTheCove) {
    // Smuggler's Cove guards stayed hostile after the Blackmail hand-in if the party had once left them hostile.
    constexpr ItemId letter = static_cast<ItemId>(742);
    auto &config = engine->config->gameplay;
    MM_AT_SCOPE_EXIT({
        config.FixMM8BlackmailWererats.setValue(true);
        reloadGlobalEvents();
    });
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        config.FixMM8BlackmailWererats.setValue(fixed);
        reloadGlobalEvents();
        ASSERT_NO_FATAL_FAILURE(qr::begin(game));
        ASSERT_NO_FATAL_FAILURE(qr::portalOut(game));
        ASSERT_NO_FATAL_FAILURE(enterSmugglersCove(game));
        ASSERT_NO_FATAL_FAILURE(qr::portalOut(game)); // Leaving while the guards are hostile is what they hold against the party.
        ASSERT_TRUE(mm8::addItemById(&pParty->pCharacters.rosterAt(0).inventory, letter));
        ASSERT_NO_FATAL_FAILURE(enterSmugglersCove(game));
        ASSERT_NO_FATAL_FAILURE(standAtEventFace(game, 201));
        pressSpace(game);
        ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
        ASSERT_NO_FATAL_FAILURE(journey_test::resident(game, 4));
        auto letters = tapes.totalItemCount(letter);
        auto handedIn = tapes.questBit(static_cast<QuestBit>(10));
        auto grudge = tapes.questBit(static_cast<QuestBit>(231));
        test.startTaping();
        game.tick(); // Record the initial state.
        ASSERT_NO_FATAL_FAILURE(journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_1));
        test.stopTaping();
        EXPECT_EQ(letters, tape(1, 0));
        EXPECT_EQ(handedIn, tape(false, true));
        EXPECT_EQ(grudge, fixed ? tape(true, false) : tape(true));
        ASSERT_NO_FATAL_FAILURE(journey_test::closeToGame(game));
        ASSERT_NO_FATAL_FAILURE(qr::portalOut(game));
        ASSERT_NO_FATAL_FAILURE(enterSmugglersCove(game));
        auto hostile = tapes.custom([] { return hostileCoveGuard(); });
        test.startTaping();
        game.tick();
        test.stopTaping();
        EXPECT_EQ(hostile, tape(!fixed));
    }
}

GAME_TEST(MM8DragonHuntingTopic, NativeCampDepartureBindsOnlyTheEligibleRelocatedNpcAndHisActualDialogueRemainsInformational) {
    MM_AT_SCOPE_EXIT(qr::policies(true, true, true));
    for (bool fixed : {false, true}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(qr::begin(game, true, true, fixed));
        ASSERT_NO_FATAL_FAILURE(qr::topicDeparture(game, fixed));
        ASSERT_NO_FATAL_FAILURE(qr::talkTopic(game, fixed));
        game.goToGame();
        ASSERT_NO_FATAL_FAILURE(qr::topicDeparture(game, fixed));
        ASSERT_NO_FATAL_FAILURE(qr::talkTopic(game, fixed));
    }
    test.prepareForNextTest();
    ASSERT_NO_FATAL_FAILURE(qr::begin(game));
    ASSERT_NO_FATAL_FAILURE(qr::topicDeparture(game, true, false)); // Native unmet prerequisite keeps the NPC/topic unchanged.
}

GAME_TEST(MM8SecretPerception, IslandStashChecksPerceptionRatherThanRepair) {
    // Outdoor secret stashes checked Repair instead of Perception.
    AnyConfigEntry *secret = engine->config->gameplay.entry("fix_mm8_secret_perception");
    const std::string initial = secret ? secret->string() : "";
    MM_AT_SCOPE_EXIT({
        if (secret)
            secret->setString(initial);
        MM7_LoadLods();
    });
    for (bool fixed : {true, false}) {
        for (const auto &[skill, other] : {std::pair{SKILL_PERCEPTION, SKILL_REPAIR}, std::pair{SKILL_REPAIR, SKILL_PERCEPTION}}) {
            SCOPED_TRACE(fixed);
            SCOPED_TRACE(skill == SKILL_PERCEPTION);
            test.prepareForNextTest();
            ASSERT_NO_FATAL_FAILURE(beginSecretPerception(game, secret, fixed));
            ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
            auto &hero = pParty->pCharacters.rosterAt(0);
            hero.setSkillValue(skill, CombinedSkillValue(3, MASTERY_NOVICE)); // The stash asks for rank 3.
            hero.setSkillValue(other, CombinedSkillValue::none());
            auto items = tapes.mapItemCount();
            auto found = tapes.questBit(static_cast<QuestBit>(270));
            test.startTaping();
            game.tick(); // Record the initial state.
            ASSERT_NO_FATAL_FAILURE(clickDecorationEvent(game, 494));
            test.stopTaping();
            const bool expected = fixed ? skill == SKILL_PERCEPTION : skill == SKILL_REPAIR;
            EXPECT_EQ(items.size(), expected ? 2 : 1);
            EXPECT_EQ(found, expected ? tape(false, true) : tape(false));
        }
    }
}

GAME_TEST(MM8SecretPerception, StashMarksItselfFoundRatherThanItsNeighbour) {
    // A secret stash marked a different stash as found, so it could be looted again and the other one never.
    AnyConfigEntry *secret = engine->config->gameplay.entry("fix_mm8_secret_perception");
    const std::string initial = secret ? secret->string() : "";
    MM_AT_SCOPE_EXIT({
        if (secret)
            secret->setString(initial);
        MM7_LoadLods();
    });
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(beginSecretPerception(game, secret, fixed));
        game.teleportTo(pMapTable->GetMapInfo("out03.odm"), Vec3f(), 0);
        for (Skill skill : {SKILL_PERCEPTION, SKILL_REPAIR}) // The stash asks for rank 7 of Perception, or of Repair before the fix.
            pParty->pCharacters.rosterAt(0).setSkillValue(skill, CombinedSkillValue(7, MASTERY_NOVICE));
        auto items = tapes.mapItemCount();
        auto own = tapes.questBit(static_cast<QuestBit>(275));
        auto neighbour = tapes.questBit(static_cast<QuestBit>(276));
        test.startTaping();
        game.tick(); // Record the initial state.
        ASSERT_NO_FATAL_FAILURE(clickDecorationEvent(game, 496));
        ASSERT_NO_FATAL_FAILURE(clickDecorationEvent(game, 496));
        test.stopTaping();
        EXPECT_EQ(items.size(), fixed ? 2 : 3);
        EXPECT_EQ(own, fixed ? tape(false, true) : tape(false));
        EXPECT_EQ(neighbour, fixed ? tape(false) : tape(false, true));
    }
}

GAME_TEST(MM8EventSkills, IslandStashComparesPerception) {
    // Event scripts couldn't read the Perception skill, so a stash that asks for Perception never opened.
    auto &config = engine->config->gameplay;
    MM_AT_SCOPE_EXIT(config.FixMM8EventSkills.setValue(true));
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(beginSecretPerception(game, nullptr, true));
        config.FixMM8EventSkills.setValue(fixed);
        ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
        pParty->pCharacters.rosterAt(0).setSkillValue(SKILL_PERCEPTION, CombinedSkillValue(3, MASTERY_NOVICE)); // The stash asks for rank 3.
        auto items = tapes.mapItemCount();
        auto found = tapes.questBit(static_cast<QuestBit>(270));
        test.startTaping();
        game.tick(); // Record the initial state.
        ASSERT_NO_FATAL_FAILURE(clickDecorationEvent(game, 494));
        test.stopTaping();
        EXPECT_EQ(items.size(), fixed ? 2 : 1);
        EXPECT_EQ(found, fixed ? tape(false, true) : tape(false));
    }
}

GAME_TEST(MM8RavenshoreEvents, PiratesInvadeTwoMonthsAfterTheOutpostFalls) {
    // Pirates invaded Ravenshore as soon as the party came back from the Pirate Outpost.
    auto &config = engine->config->gameplay;
    MM_AT_SCOPE_EXIT({
        config.FixMM8RavenshoreEvents.setValue(true);
        qr::policies(true, true, true);
    });
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        config.FixMM8RavenshoreEvents.setValue(fixed);
        ASSERT_NO_FATAL_FAILURE(qr::begin(game));
        pParty->_questBits.set(static_cast<QuestBit>(6)); // What the Pirate Outpost's map leave records once its pirates are dead.
        pParty->PartyTimes.CounterEventValues[0] = pParty->GetPlayingTime();
        auto invaded = tapes.questBit(static_cast<QuestBit>(57));
        test.startTaping();
        game.tick();
        ASSERT_NO_FATAL_FAILURE(qr::portalOut(game));
        test.stopTaping();
        ASSERT_TRUE(std::ranges::any_of(pActors, [](const Actor &actor) { return actor.group == 10; }));
        EXPECT_EQ(invaded, fixed ? tape(false) : tape(false, true));
        auto pirates = tapes.custom([] { return ravenshorePirates(); });
        test.startTaping();
        game.tick();
        test.stopTaping();
        EXPECT_EQ(pirates, tape(!fixed));
        ASSERT_NO_FATAL_FAILURE(sleepTwoMonths(game, "out01.odm", static_cast<HouseId>(107))); // Ravenshore's timer ends the invasion once its pirates count as dead, and qr::portalOut removed them.
        auto laterInvaded = tapes.questBit(static_cast<QuestBit>(57));
        test.startTaping();
        game.tick();
        ASSERT_NO_FATAL_FAILURE(qr::portalOut(game));
        test.stopTaping();
        EXPECT_EQ(laterInvaded, fixed ? tape(false, true) : tape(true));
        auto laterPirates = tapes.custom([] { return ravenshorePirates(); });
        test.startTaping();
        game.tick();
        test.stopTaping();
        EXPECT_EQ(laterPirates, tape(true));
    }
}

GAME_TEST(MM8RavenshoreEvents, VaultOfTimeStaysOpenAfterItsKeyIsUsed) {
    // The Vault of Time vanished once the party had opened it with Emperor Thorn's key.
    constexpr ItemId key = static_cast<ItemId>(661);
    auto &config = engine->config->gameplay;
    MM_AT_SCOPE_EXIT({
        config.FixMM8RavenshoreEvents.setValue(true);
        qr::policies(true, true, true);
    });
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        config.FixMM8RavenshoreEvents.setValue(fixed);
        ASSERT_NO_FATAL_FAILURE(qr::begin(game));
        ASSERT_NO_FATAL_FAILURE(qr::portalOut(game));
        ASSERT_TRUE(mm8::addItemById(&pParty->pCharacters.rosterAt(0).inventory, key));
        auto keys = tapes.totalItemCount(key);
        auto chest = tapes.custom([] { return chestWindow(); });
        auto hidden = tapes.custom([] { return vaultOfTimeHidden(); });
        test.startTaping();
        game.tick();
        ASSERT_NO_FATAL_FAILURE(clickVaultOfTime(game));
        game.goToGame();
        if (fixed) {
            ASSERT_NO_FATAL_FAILURE(clickVaultOfTime(game));
            game.goToGame();
        }
        test.stopTaping();
        EXPECT_EQ(keys, tape(1, 0));
        EXPECT_EQ(chest, fixed ? tape(-1, 19, -1, 19, -1) : tape(-1, 19, -1));
        EXPECT_EQ(hidden, fixed ? tape(false) : tape(false, true));
    }
}

GAME_TEST(MM8SilverDustCargo, BoughtSilverDustIsNotOfferedAgain) {
    // Journey kept offering Silver Dust of the Sea after the party bought it, and sold it again at full price.
    constexpr ItemId silverDust = static_cast<ItemId>(649);
    auto &config = engine->config->gameplay;
    MM_AT_SCOPE_EXIT({
        config.FixMM8SilverDustCargo.setValue(true);
        reloadGlobalEvents();
    });
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        config.FixMM8SilverDustCargo.setValue(fixed);
        reloadGlobalEvents();
        ASSERT_NO_FATAL_FAILURE(qr::begin(game));
        pParty->SetGold(10000, true); // The price of two loads.
        ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, "out06.odm", static_cast<HouseId>(369)));
        ASSERT_NO_FATAL_FAILURE(journey_test::resident(game, 292));
        auto dust = tapes.totalItemCount(silverDust);
        auto gold = tapes.gold();
        auto offered = tapes.custom([] { return silverDustOffered(); });
        auto dustBought = tapes.questBit(static_cast<QuestBit>(256));
        auto dustCarried = tapes.questBit(static_cast<QuestBit>(265));
        auto heartwoodBought = tapes.questBit(static_cast<QuestBit>(253));
        auto heartwoodCarried = tapes.questBit(static_cast<QuestBit>(262));
        test.startTaping();
        game.tick();
        pack_test::pressHouseDialogue(game, DIALOGUE_SCRIPTED_LINE_1);
        if (silverDustOffered()) // The party buys again if Journey still offers the dust.
            pack_test::pressHouseDialogue(game, DIALOGUE_SCRIPTED_LINE_1);
        test.stopTaping();
        EXPECT_EQ(dust, fixed ? tape(0, 1) : tape(0, 1, 2));
        EXPECT_EQ(gold, fixed ? tape(10000, 5000) : tape(10000, 5000, 0));
        EXPECT_EQ(offered, fixed ? tape(true, false) : tape(true));
        EXPECT_EQ(dustBought, fixed ? tape(false, true) : tape(false));
        EXPECT_EQ(dustCarried, fixed ? tape(false, true) : tape(false));
        EXPECT_EQ(heartwoodBought, fixed ? tape(false) : tape(false, true));
        EXPECT_EQ(heartwoodCarried, fixed ? tape(false) : tape(false, true));
    }
}

GAME_TEST(MM8QuestRepairs, DISABLED_NativeQuestCapture) {
    const char *path = std::getenv("ENROTH_MM8_QUEST_REPAIRS_CAPTURE");
    if (!path)
        GTEST_SKIP() << "ENROTH_MM8_QUEST_REPAIRS_CAPTURE is not set";
    ASSERT_TRUE(isOffscreenCapturePath(path));
    ASSERT_EQ(render->GetRenderDimensions(), Sizei(640, 480));
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const std::string stem = std::string(path).substr(0, std::string(path).size() - 4);
    ASSERT_NO_FATAL_FAILURE(qr::begin(game));
    ASSERT_NO_FATAL_FAILURE(qr::topicDeparture(game, true));
    ASSERT_NO_FATAL_FAILURE(qr::talkTopic(game, true, false));
    writeOffscreenCapture((stem + "-topic.png").c_str(), drawOffscreenGameFrame(game, true));
    game.goToGame();
    ASSERT_NO_FATAL_FAILURE(qr::guardMap(game));
    ASSERT_NO_FATAL_FAILURE(qr::hitGuard(game));
    writeOffscreenCapture((stem + "-guard.png").c_str(), drawOffscreenGameFrame(game));
}
