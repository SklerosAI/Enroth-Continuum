#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8ProfileTestHelpers.h"

#include "Application/GameConfig.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/MM8/MM8MapTimerRules.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Party.h"
#include "Engine/PartyPlacement.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8MapDecode.h"
#include "Engine/Snapshots/MM8SessionHeader.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "Engine/Tables/MapTable.h"
#include "Library/Lod/LodReader.h"
#include "Utility/Exception.h"

namespace map_timer_profile_test {

// Controlled owner/transaction fixtures, deliberately separate from the natural journey. No clock, actor,
// quest, inventory, HP or RNG mutation. Markers are frozen recent low32 values; all four periods exceed their
// age throughout the bounded window, so default-on correction must preserve all24 bytes on every map load.
static mm8::MapTimerTail expected(bool indoor) {
    mm8::MapTimerTail result{};
    for (int byte = 0; byte < 8; ++byte)
        result[byte] = static_cast<uint8_t>((indoor ? 0xA1 : 0xD1) + byte); // Distinct Bits/Ceiling bytes.
    for (int kind = 0; kind < 4; ++kind) {
        const uint32_t word = (indoor ? 100101 : 100001) + kind;
        for (int byte = 0; byte < 4; ++byte)
            result[8 + kind * 4 + byte] = static_cast<uint8_t>(word >> (byte * 8));
    }
    return result;
}

static void recent(int64_t ticks) {
    // Independent native literal day period368640; both maps' newest marker100104 is already in the past.
    // The earliest possible retained-word alarm is100001+368640. Never relax this bound to accept elapsed firing.
    ASSERT_GE(ticks, 100104);
    ASSERT_LT(ticks, 468641);
}

static void phase(std::string_view name) {
    std::printf("MM8 map timer profile: %.*s map=%d ticks=%lld\n", static_cast<int>(name.size()), name.data(),
        std::to_underlying(engine->_currentLoadedMapId), static_cast<long long>(pParty->GetPlayingTime().ticks()));
    std::fflush(stdout);
}

static void policy() {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_TRUE(engine->config->gameplay.FixMapTimers.value()); // Default policy is selected before map registration.
    ASSERT_FALSE(engine->config->debug.NoActors.value());
    ASSERT_FALSE(engine->config->debug.NoDamage.value());
}

static std::unique_ptr<MM8StagedSession> saved(std::string_view name) {
    auto result = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), name,
        engine->_mm8SessionResources->view());
    if (!result || result->fromBackup)
        throw Exception("Map timer profile requires valid primary {}", name);
    return std::move(result->session);
}

template<class Delta>
static void expectRaw(const Delta &delta, bool indoor) {
    const auto want = expected(indoor);
    static_assert(sizeof(delta.weather.field_2F4) == sizeof(want));
    std::array<uint8_t, 24> bytes{};
    std::memcpy(bytes.data(), delta.weather.field_2F4.data(), bytes.size());
    EXPECT_EQ(bytes, want); // Complete native tail, including opaque prefix, never only the four interpreted words.
    ASSERT_NO_FATAL_FAILURE(recent(delta.lastVisitTime));
}

static void expectBlob(const Blob &blob, bool indoor) {
    const auto &resources = engine->_mm8SessionResources->view();
    if (indoor) {
        auto base = std::make_unique<IndoorLocation_MM8>();
        auto delta = std::make_unique<IndoorDelta_MM8>();
        decodeMM8IndoorBase(resources.originalGames.read("d05.blv"), base.get());
        decodeMM8IndoorDelta(blob, *base, delta.get());
        ASSERT_NO_FATAL_FAILURE(expectRaw(*delta, true));
    } else {
        auto base = std::make_unique<OutdoorLocation_MM8>();
        auto delta = std::make_unique<OutdoorDelta_MM8>();
        decodeMM8OutdoorBase(resources.originalGames.read("out01.odm"), base.get());
        decodeMM8OutdoorDelta(blob, *base, delta.get());
        ASSERT_NO_FATAL_FAILURE(expectRaw(*delta, false));
    }
}

static void expectPacket(const MM8StagedSession &session, bool indoor) {
    ASSERT_NO_FATAL_FAILURE(recent(session.header().playingTimeTicks()));
    EXPECT_EQ(session.indoors(), indoor);
    EXPECT_EQ(session.header().mapName(), indoor ? "d05.blv" : "out01.odm");
    ASSERT_TRUE(session.mapDeltas().contains("out01.ddm"));
    ASSERT_TRUE(session.mapDeltas().contains("d05.dlv"));
    ASSERT_NO_FATAL_FAILURE(expectBlob(session.mapDeltas().at("out01.ddm"), false));
    ASSERT_NO_FATAL_FAILURE(expectBlob(session.mapDeltas().at("d05.dlv"), true));
    if (indoor) {
        ASSERT_NE(session.indoorDelta(), nullptr);
        EXPECT_EQ(session.indoorDelta()->lastVisitTime, session.header().playingTimeTicks());
        ASSERT_NO_FATAL_FAILURE(expectRaw(*session.indoorDelta(), true));
    } else {
        ASSERT_NE(session.outdoorDelta(), nullptr);
        EXPECT_EQ(session.outdoorDelta()->lastVisitTime, session.header().playingTimeTicks());
        ASSERT_NO_FATAL_FAILURE(expectRaw(*session.outdoorDelta(), false));
    }
    EXPECT_EQ(session.party().uNumDeaths, 0);
    EXPECT_EQ(session.party().pCharacters.size(), 1u);
    EXPECT_EQ(session.party().pCharacters.rosterSize(), 50u);
}

static void expectOtherMaps(const MM8StagedSession &actual, const MM8StagedSession &before) {
    ASSERT_EQ(actual.mapDeltas().size(), before.mapDeltas().size());
    for (const auto &[name, bytes] : before.mapDeltas()) {
        if (name == "out01.ddm" || name == "d05.dlv")
            continue;
        ASSERT_TRUE(actual.mapDeltas().contains(name));
        EXPECT_EQ(actual.mapDeltas().at(name).str(), bytes.str());
    }
}

static void expectLive(bool indoor) {
    ASSERT_NO_FATAL_FAILURE(recent(pParty->GetPlayingTime().ticks()));
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo(indoor ? "d05.blv" : "out01.odm"));
    ASSERT_EQ(uCurrentlyLoadedLevelType, indoor ? LEVEL_INDOOR : LEVEL_OUTDOOR);
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_EQ(pParty->uNumDeaths, 0);
    const auto &resources = engine->_mm8SessionResources->view();
    if (indoor) {
        EXPECT_EQ(pIndoor->mm8MapTimerTail, expected(true));
        auto delta = std::make_unique<IndoorDelta_MM8>();
        snapshot(*pIndoor, delta.get(), resources.inventory, resources.chestSizes);
        // Live first visits may still have lastVisit0 until production parking. Check raw snapshot separately.
        EXPECT_EQ(std::memcmp(delta->weather.field_2F4.data(), expected(true).data(), 24), 0);
    } else {
        EXPECT_EQ(pOutdoor->mm8MapTimerTail, expected(false));
        auto delta = std::make_unique<OutdoorDelta_MM8>();
        snapshot(*pOutdoor, delta.get(), resources.inventory, resources.chestSizes);
        EXPECT_EQ(std::memcmp(delta->weather.field_2F4.data(), expected(false).data(), 24), 0);
    }
}

static void hop(EngineController &game, bool destinationIndoor) {
    const bool sourceIndoor = !destinationIndoor;
    ASSERT_NO_FATAL_FAILURE(expectLive(sourceIndoor));
    const MapId sourceMap = engine->_currentLoadedMapId;
    const MapId targetMap = pMapTable->GetMapInfo(destinationIndoor ? "d05.blv" : "out01.odm");
    const std::string source = sourceIndoor ? "d05.dlv" : "out01.ddm";
    const int64_t before = pParty->GetPlayingTime().ticks();
    ASSERT_TRUE(ufs->exists("saves/autosave.mm8"));
    const Blob priorAuto = Blob::copy(ufs->read("saves/autosave.mm8"));
    // Explicit transaction fixture, never the player's starting placement. The public gateway performs the real
    // autosave and parking on the game thread, where screenshot capture owns its rendering context.
    game.runGameRoutine([&] {
        const int64_t departureTicks = pParty->GetPlayingTime().ticks();
        const Vec3f position = destinationIndoor ? Vec3f(-3008, -1696, 2464) : Vec3f(10123, 4488, 736);
        startMapTransition(MapDestination(targetMap, PartyPlacement(position, 0, 0, 0)));
        onMapLeave();
        // Inspect the actual parked owner before allowing the world loader to release the source location.
        ASSERT_EQ(engine->_currentLoadedMapId, sourceMap);
        ASSERT_EQ(uGameState, GAME_STATE_CHANGE_LOCATION);
        ASSERT_TRUE(pMapDeltas.contains(source));
        ASSERT_NO_FATAL_FAILURE(expectBlob(pMapDeltas.at(source), sourceIndoor));
        ASSERT_TRUE(ufs->exists("saves/autosave.mm8.bak"));
        EXPECT_EQ(ufs->read("saves/autosave.mm8.bak").str(), priorAuto.str());
        const auto departure = saved("autosave.mm8");
        EXPECT_EQ(departure->header().mapName(), sourceIndoor ? "d05.blv" : "out01.odm");
        EXPECT_EQ(departure->indoors(), sourceIndoor);
        EXPECT_EQ(departure->header().playingTimeTicks(), departureTicks);
        EXPECT_GE(departureTicks, before);
        ASSERT_NO_FATAL_FAILURE(recent(departureTicks));
        ASSERT_TRUE(departure->mapDeltas().contains(source));
        ASSERT_NO_FATAL_FAILURE(expectBlob(departure->mapDeltas().at(source), sourceIndoor));
        if (sourceIndoor) {
            ASSERT_NE(departure->indoorDelta(), nullptr);
            ASSERT_NO_FATAL_FAILURE(expectRaw(*departure->indoorDelta(), true));
        } else {
            ASSERT_NE(departure->outdoorDelta(), nullptr);
            ASSERT_NO_FATAL_FAILURE(expectRaw(*departure->outdoorDelta(), false));
        }
    });
    game.skipLoadingScreen(); // Advances the normal game loop through the gateway's real pending transition.
    game.tick(2);
    if (current_screen_type == SCREEN_NPC_DIALOGUE) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE); // Acknowledge actual arrival dialogue, never Join.
        game.tick(2);
    }
    ASSERT_EQ(engine->_currentLoadedMapId, targetMap);
    ASSERT_EQ(uCurrentlyLoadedLevelType, destinationIndoor ? LEVEL_INDOOR : LEVEL_OUTDOOR);
    EXPECT_GE(pParty->GetPlayingTime().ticks(), before);
    ASSERT_NO_FATAL_FAILURE(recent(pParty->GetPlayingTime().ticks()));
    EXPECT_EQ(sourceIndoor ? pIndoor->mm8MapTimerTail : pOutdoor->mm8MapTimerTail, mm8::MapTimerTail{});
    ASSERT_TRUE(pMapDeltas.contains(source));
    ASSERT_NO_FATAL_FAILURE(expectBlob(pMapDeltas.at(source), sourceIndoor));
    phase(destinationIndoor ? "autosaved-parked-outdoor-loaded-indoor" : "autosaved-parked-indoor-loaded-outdoor");
}

} // namespace map_timer_profile_test

GAME_TEST(MM8MapTimersProfile, DISABLED_WriteProfile) {
    ASSERT_NO_FATAL_FAILURE(map_timer_profile_test::policy());
    createClassProfileHero(game);
    ASSERT_TRUE(ufs->exists("saves/autosave.mm8")); // Native new-party autosave before either sentinel is installed.
    const auto initial = map_timer_profile_test::saved("autosave.mm8");
    const Blob autoBytes = Blob::copy(ufs->read("saves/autosave.mm8"));
    pOutdoor->mm8MapTimerTail = map_timer_profile_test::expected(false); // Explicit controlled native-owner fixtures.
    ASSERT_NO_FATAL_FAILURE(map_timer_profile_test::hop(game, true));
    pIndoor->mm8MapTimerTail = map_timer_profile_test::expected(true);
    ASSERT_NO_FATAL_FAILURE(map_timer_profile_test::expectLive(true));
    saveClassProfile(game, true); // Only writer creates manual primary; no selected-slot assumption after quickload.
    const auto primary = map_timer_profile_test::saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(map_timer_profile_test::expectPacket(*primary, true));
    ASSERT_NO_FATAL_FAILURE(map_timer_profile_test::expectOtherMaps(*primary, *initial));
    EXPECT_EQ(ufs->read("saves/autosave.mm8.bak").str(), autoBytes.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8"));
    map_timer_profile_test::phase("writer-current-indoor-parked-outdoor");
}

GAME_TEST(MM8MapTimersProfile, DISABLED_ContinueProfile) {
    ASSERT_NO_FATAL_FAILURE(map_timer_profile_test::policy());
    const Blob primaryBytes = Blob::copy(ufs->read("saves/save000.mm8"));
    const Blob autoBytes = Blob::copy(ufs->read("saves/autosave.mm8"));
    const auto primary = map_timer_profile_test::saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(map_timer_profile_test::expectPacket(*primary, true));
    loadClassProfile(game, "save000.mm8");
    ASSERT_NO_FATAL_FAILURE(map_timer_profile_test::expectLive(true));
    ASSERT_NO_FATAL_FAILURE(map_timer_profile_test::hop(game, false));
    ASSERT_NO_FATAL_FAILURE(map_timer_profile_test::expectLive(false));
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    for (int frame = 0; frame < 24 && !ufs->exists("saves/quicksave0.mm8"); ++frame)
        game.tick();
    ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
    const auto quick = map_timer_profile_test::saved("quicksave0.mm8");
    ASSERT_NO_FATAL_FAILURE(map_timer_profile_test::expectPacket(*quick, false));
    ASSERT_NO_FATAL_FAILURE(map_timer_profile_test::expectOtherMaps(*quick, *primary));
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primaryBytes.str());
    EXPECT_EQ(ufs->read("saves/autosave.mm8.bak").str(), autoBytes.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
    map_timer_profile_test::phase("reader-current-outdoor-parked-indoor-quicksaved");
}

GAME_TEST(MM8MapTimersProfile, DISABLED_VerifyRetainedProfile) {
    ASSERT_NO_FATAL_FAILURE(map_timer_profile_test::policy());
    const Blob primaryBytes = Blob::copy(ufs->read("saves/save000.mm8"));
    const Blob quickBytes = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    const auto primary = map_timer_profile_test::saved("save000.mm8");
    const auto quick = map_timer_profile_test::saved("quicksave0.mm8");
    ASSERT_NO_FATAL_FAILURE(map_timer_profile_test::expectPacket(*primary, true));
    ASSERT_NO_FATAL_FAILURE(map_timer_profile_test::expectPacket(*quick, false));
    ASSERT_NO_FATAL_FAILURE(map_timer_profile_test::expectOtherMaps(*quick, *primary));
    loadClassProfile(game, "save000.mm8");
    ASSERT_NO_FATAL_FAILURE(map_timer_profile_test::expectLive(true));
    loadClassProfile(game, "quicksave0.mm8");
    ASSERT_NO_FATAL_FAILURE(map_timer_profile_test::expectLive(false));
    ASSERT_NO_FATAL_FAILURE(map_timer_profile_test::hop(game, true));
    ASSERT_NO_FATAL_FAILURE(map_timer_profile_test::expectLive(true));
    ASSERT_NO_FATAL_FAILURE(map_timer_profile_test::hop(game, false));
    ASSERT_NO_FATAL_FAILURE(map_timer_profile_test::expectLive(false));
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primaryBytes.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quickBytes.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
    map_timer_profile_test::phase("both-retained-packets-and-live-roundtrip-verified");
}
