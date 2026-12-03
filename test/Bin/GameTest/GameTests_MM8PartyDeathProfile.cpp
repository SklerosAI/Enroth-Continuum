#include <cstdint>
#include <cstdlib>
#include <string_view>

#include "Testing/Game/GameTest.h"
#include "MM8PartyDeathTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Resources/LOD.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8SessionHeader.h"
#include "Engine/Snapshots/MM8StagedSession.h"

#include "Library/LodFormats/LodFormats.h"
#include "Library/Snapshots/SnapshotSerialization.h"

#include "Utility/Exception.h"

enum class DefeatRoute { ISLAND, DUNGEON };
using enum DefeatRoute;

struct DefeatDestination {
    std::string_view map;
    Vec2f position;
    int yaw;
};

static DefeatRoute defeatRoute() {
    const char *value = std::getenv("MM8_PARTY_DEATH_PROFILE_ROUTE"); // The private runner gives each disposable profile one route.
    const std::string_view route = value ? value : "";
    if (route == "island")
        return ISLAND;
    if (route == "dungeon")
        return DUNGEON;
    throw Exception("MM8_PARTY_DEATH_PROFILE_ROUTE must be island or dungeon, got '{}'", route);
}

static DefeatDestination defeatDestination(DefeatRoute route) {
    return route == ISLAND ? DefeatDestination{"out01.odm", Vec2f(3766, 7649), 1248} : DefeatDestination{"out02.odm", Vec2f(8315, -15562), 0};
}

class DefeatProfileEnvironment {
 public:
    explicit DefeatProfileEnvironment(EngineController &game) : _game(game) {
        game.goToMainMenu();
        ASSERT_TRUE(mm8::startupSessionProfile());
        ASSERT_FALSE(engine->config->debug.NoDamage.value());
    }
    ~DefeatProfileEnvironment() {
        _game.goToMainMenu();
    }

 private:
    EngineController &_game;
};

static Time savedPlayingTime(std::string_view file) {
    const MM8StagedSession staged(ufs->read(fmt::format("saves/{}", file)), engine->_mm8SessionResources->view());
    return Time::fromTicks(staged.header().playingTimeTicks());
}

static void expectParkedDungeon(const Blob &parked, Time preDeath, Time now) {
    IndoorLocation_MM8 base;
    deserialize(lod::decodeMaybeCompressed(pGames_LOD->read("d05.blv")), &base);
    IndoorDelta_MM8 delta;
    deserialize(lod::decodeMaybeCompressed(parked), &delta, tags::context(static_cast<const IndoorLocation_MM7 &>(base)));
    EXPECT_GE(delta.lastVisitTime, preDeath.ticks());
    EXPECT_LT(delta.lastVisitTime, (now - Duration::fromDays(6)).ticks()); // Parked before the week passed.
}

static void expectOneWeekLater(Time now, Time preDeath) {
    EXPECT_GE(now, preDeath + Duration::fromDays(7));
    EXPECT_LT(now, preDeath + Duration::fromDays(7) + Duration::fromHours(3)); // The fight and the walk take minutes, a second week would not fit.
}

static void expectLiveDefeat(DefeatRoute route, Time preDeath, bool atDestination) {
    const DefeatDestination destination = defeatDestination(route);
    EXPECT_EQ(pParty->uNumDeaths, 1);
    EXPECT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo(destination.map));
    if (atDestination) {
        EXPECT_EQ(pParty->pos.xy(), destination.position);
        EXPECT_EQ(pParty->_viewYaw, destination.yaw);
    }
    EXPECT_EQ(pParty->_questBits[static_cast<QuestBit>(93)], route == DUNGEON);
    expectOneWeekLater(pParty->playing_time, preDeath);
    expectRevivedOccupied();
    if (route == DUNGEON) {
        ASSERT_TRUE(pMapDeltas.contains("d05.dlv"));
        expectParkedDungeon(pMapDeltas.at("d05.dlv"), preDeath, pParty->playing_time);
    }
}

static void expectSavedDefeat(std::string_view file, DefeatRoute route, Time preDeath) {
    const MM8StagedSession staged(ufs->read(fmt::format("saves/{}", file)), engine->_mm8SessionResources->view());
    const Time saved = Time::fromTicks(staged.header().playingTimeTicks());
    EXPECT_EQ(staged.party().uNumDeaths, 1);
    EXPECT_EQ(staged.party().GetGold(), 0);
    EXPECT_EQ(staged.header().mapName(), defeatDestination(route).map);
    expectOneWeekLater(saved, preDeath);
    if (route == DUNGEON) {
        ASSERT_TRUE(staged.mapDeltas().contains("d05.dlv"));
        expectParkedDungeon(staged.mapDeltas().at("d05.dlv"), preDeath, saved);
    }
}

static void quicksave(EngineController &game) {
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    for (int frame = 0; frame < 16 && !ufs->exists("saves/quicksave0.mm8"); ++frame)
        game.tick();
    ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8PartyDeathProfile, DISABLED_WriteProfile) {
    // Party defeat state must survive an ordinary Save menu save, for both native revival destinations.
    const DefeatRoute route = defeatRoute();
    DefeatProfileEnvironment environment(game);
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    createDeathHero(game);
    if (route == DUNGEON)
        enterDeathDungeon(game);
    deathStateFixture();
    if (route == DUNGEON)
        pParty->_questBits.set(static_cast<QuestBit>(93));
    else
        pParty->_questBits.reset(static_cast<QuestBit>(93));
    saveClassProfile(game, true);
    const auto preDeathSave = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto autosave = Blob::copy(ufs->read("saves/autosave.mm8"));
    const Time preDeath = savedPlayingTime("save000.mm8");
    auto deaths = tapes.deaths();
    auto maps = tapes.map();
    test.startTaping();
    combatDefeat(game);
    game.tick(); // The first regeneration pass after the revival covers the whole skipped week.
    EXPECT_EQ(deaths, tape(0, 1));
    if (route == DUNGEON)
        EXPECT_EQ(maps, tape(pMapTable->GetMapInfo("d05.blv"), pMapTable->GetMapInfo("out02.odm")));
    else
        EXPECT_EQ(maps, tape(pMapTable->GetMapInfo("out01.odm")));
    expectLiveDefeat(route, preDeath, true);
    saveClassProfile(game, false);
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), preDeathSave.str());
    EXPECT_EQ(ufs->read("saves/autosave.mm8").str(), autosave.str()); // The revival writes no autosave.
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8"));
    expectSavedDefeat("save000.mm8", route, preDeath);
}

GAME_TEST(MM8PartyDeathProfile, DISABLED_ContinueProfile) {
    // A reloaded defeat continues without a second penalty and quicksaves the same timeline.
    const DefeatRoute route = defeatRoute();
    DefeatProfileEnvironment environment(game);
    const auto source = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto backup = Blob::copy(ufs->read("saves/save000.mm8.bak"));
    const auto autosave = Blob::copy(ufs->read("saves/autosave.mm8"));
    loadClassProfile(game, "save000.mm8");
    const Time preDeath = savedPlayingTime("save000.mm8.bak");
    expectLiveDefeat(route, preDeath, true);
    auto deaths = tapes.deaths();
    test.startTaping();
    const Vec2f initial = pParty->pos.xy();
    game.pressKey(PlatformKey::KEY_UP);
    game.tick(3);
    game.releaseKey(PlatformKey::KEY_UP);
    EXPECT_NE(pParty->pos.xy(), initial);
    quicksave(game);
    EXPECT_EQ(deaths, tape(1));
    expectLiveDefeat(route, preDeath, false);
    expectSavedDefeat("quicksave0.mm8", route, preDeath);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), source.str());
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), backup.str());
    EXPECT_EQ(ufs->read("saves/autosave.mm8").str(), autosave.str());
}

GAME_TEST(MM8PartyDeathProfile, DISABLED_VerifyRetainedProfile) {
    // The quicksaved continuation reloads as one defeat and leaves every retained save untouched.
    const DefeatRoute route = defeatRoute();
    DefeatProfileEnvironment environment(game);
    const auto source = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto backup = Blob::copy(ufs->read("saves/save000.mm8.bak"));
    const auto autosave = Blob::copy(ufs->read("saves/autosave.mm8"));
    const auto quick = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    loadClassProfile(game, "quicksave0.mm8");
    const Time preDeath = savedPlayingTime("save000.mm8.bak");
    auto deaths = tapes.deaths();
    test.startTaping();
    game.tick();
    EXPECT_EQ(deaths, tape(1));
    expectLiveDefeat(route, preDeath, false);
    expectSavedDefeat("quicksave0.mm8", route, preDeath);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), source.str());
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), backup.str());
    EXPECT_EQ(ufs->read("saves/autosave.mm8").str(), autosave.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quick.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}

GAME_TEST(MM8PartyDeathProfile, DISABLED_CaptureRetainedProfile) {
    // Draw the ordinary quicksaved revival without changing the retained timeline or any save slot.
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *path = std::getenv("MM8_PARTY_DEATH_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));
    const DefeatRoute route = defeatRoute();
    DefeatProfileEnvironment environment(game);
    const auto source = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto backup = Blob::copy(ufs->read("saves/save000.mm8.bak"));
    const auto autosave = Blob::copy(ufs->read("saves/autosave.mm8"));
    const auto quick = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    loadClassProfile(game, "quicksave0.mm8");
    const Time preDeath = savedPlayingTime("save000.mm8.bak");
    auto deaths = tapes.deaths();
    test.startTaping();
    game.tick();
    EXPECT_EQ(deaths, tape(1));
    expectLiveDefeat(route, preDeath, false);
    expectSavedDefeat("quicksave0.mm8", route, preDeath);
    writeOffscreenCapture(path, drawOffscreenGameFrame(game));
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), source.str());
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), backup.str());
    EXPECT_EQ(ufs->read("saves/autosave.mm8").str(), autosave.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quick.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}

GAME_TEST(MM8PartyDeathProfile, DISABLED_LethalFrameQuicksave) {
    // A quicksave pressed after the last member falls, before the frame that processes the defeat, reloads into one defeat.
    DefeatProfileEnvironment environment(game);
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    createDeathHero(game);
    deathStateFixture();
    pParty->_questBits.reset(static_cast<QuestBit>(93));
    auto deaths = tapes.deaths();
    test.startTaping();
    spawnDeathKillers(game);
    for (int frame = 0; frame < 1800 && pParty->canActCount() > 0; ++frame) {
        if (current_screen_type == SCREEN_NPC_DIALOGUE)
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick(); // Monster hits land after this frame's defeat check, so the defeat waits for the next frame.
    }
    ASSERT_EQ(pParty->canActCount(), 0);
    ASSERT_EQ(pParty->uNumDeaths, 0);
    ASSERT_EQ(uGameState, GAME_STATE_PLAYING);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    const Character &fallen = pParty->pCharacters[0];
    SCOPED_TRACE(fmt::format("Lethal portrait={} elapsed={} duration={} texture={} talkElapsed={}",
                            std::to_underlying(fallen.portrait), fallen.portraitTimePassed.ticks(),
                            fallen.portraitTimeLength.ticks(), fallen.portraitImageIndex,
                            fallen.talkAnimation.captureState().elapsed.ticks()));
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick(); // Queued messages run before the defeat check, so this frame saves first and then revives.
    ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
    const MM8StagedSession staged(ufs->read("saves/quicksave0.mm8"), engine->_mm8SessionResources->view());
    EXPECT_EQ(staged.party().uNumDeaths, 0);
    EXPECT_EQ(staged.party().canActCount(), 0);
    loadClassProfile(game, "quicksave0.mm8");
    EXPECT_EQ(deaths, tape(0, 1, 0, 1));
    expectLiveDefeat(ISLAND, Time::fromTicks(staged.header().playingTimeTicks()), true);
}
