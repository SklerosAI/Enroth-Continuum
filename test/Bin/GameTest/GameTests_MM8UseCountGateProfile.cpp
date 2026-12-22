#include <memory>
#include <optional>
#include <ostream>
#include <string_view>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8ChestTestHelpers.h"
#include "MM8LatchTestHelpers.h"
#include "MM8ProfileTestHelpers.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/FaceEnums.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8MapDecode.h"
#include "Engine/Snapshots/MM8SessionHeader.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "Engine/Tables/MapTable.h"

#include "Library/Lod/LodReader.h"

#include "Utility/Exception.h"

/** The d24 gate puzzle as the party sees it: which wall groups it can walk through, and whether a gate was opened. */
struct GateState {
    bool wall2 = false;
    bool wall3 = false;
    bool wall4 = false;
    int started = 0;                    // Map variable 10, which makes the first gate reset every gate.
    bool operator==(const GateState &) const = default;
};

static void PrintTo(const GateState &state, std::ostream *stream) {
    *stream << "{" << state.wall2 << ", " << state.wall3 << ", " << state.wall4 << ", " << state.started << "}";
}

static std::optional<GateState> liveGateState(MapId dungeon) {
    const std::optional<bool> wall2 = wallPassable(dungeon, 2);
    if (!wall2)
        return std::nullopt;
    return GateState{*wall2, *wallPassable(dungeon, 3), *wallPassable(dungeon, 4), *mapVariable(dungeon, 10)};
}

static std::optional<int> gateDoorsOpened(MapId dungeon) {
    int result = 0;
    for (int doorId : {2, 3, 4}) {
        const std::optional<bool> opened = doorOpened(dungeon, doorId);
        if (!opened)
            return std::nullopt;
        result += *opened;
    }
    return result;
}

static GateState gateState(const IndoorLocation_MM8 &base, const IndoorDelta_MM8 &delta) {
    const auto passable = [&](int cog) {
        for (size_t face = 0; face < base.faces.size(); ++face)
            if (base.faceExtras[base.faces[face].faceExtraId].sCogNumber == cog &&
                !(delta.faceAttributes[face] & std::to_underlying(FACE_ETHEREAL)))
                return false;
        return true;
    };
    return GateState{passable(2), passable(3), passable(4), delta.eventVariables.mapVars[10]};
}

static GateState savedGateState(std::string_view name) {
    // The gates in a save made in d24, or in one made outside with d24 parked inside it.
    const auto &resources = engine->_mm8SessionResources->view();
    auto candidate = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), name, resources);
    if (!candidate || candidate->fromBackup)
        throw Exception("Gate proof requires its valid primary slot, not backup fallback");
    const MM8StagedSession &session = *candidate->session;
    auto base = std::make_unique<IndoorLocation_MM8>();
    decodeMM8IndoorBase(resources.originalGames.read("d24.blv"), base.get());
    if (session.indoors()) {
        if (!session.indoorDelta() || pMapTable->GetMapInfo(session.header().mapName()) != pMapTable->GetMapInfo("d24.blv"))
            throw Exception("Gate proof expects a save made in d24 or outside it");
        return gateState(*base, *session.indoorDelta());
    }
    auto delta = std::make_unique<IndoorDelta_MM8>();
    decodeMM8IndoorDelta(session.mapDeltas().at("d24.dlv"), *base, delta.get());
    return gateState(*base, *delta);
}

static void quicksave(EngineController &game) {
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    for (int frame = 0; frame < 16 && !ufs->exists("saves/quicksave0.mm8"); ++frame)
        game.tick();
    ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8UseCountGateProfile, DISABLED_WriteProfile) {
    // Wall groups that d24 gates made passable must reach an ordinary Save menu save made inside d24.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    createClassProfileHero(game);
    ASSERT_FALSE(engine->config->debug.NoActors.value()); // An MM8 save refuses a world without its actors.
    ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(23)]); // With it, d24's reload opens every wall.
    const MapId dungeon = pMapTable->GetMapInfo("d24.blv");
    game.teleportTo(dungeon, Vec3f(1, -100, -85), 271); // Where the out08 door puts the party.
    game.goToGame();
    ASSERT_EQ(engine->_currentLoadedMapId, dungeon);
    auto gates = tapes.custom([=] { return liveGateState(dungeon); });
    auto doors = tapes.custom([=] { return gateDoorsOpened(dungeon); });
    test.startTaping();
    game.tick();
    clickEvent(game, 12);
    clickEvent(game, 13);
    test.stopTaping();
    EXPECT_EQ(gates, tape<std::optional<GateState>>(GateState{false, false, false, 0}, GateState{true, false, false, 1},
                                                    GateState{true, true, false, 1}));
    EXPECT_EQ(doors, tape<std::optional<int>>(0, 1, 2));
    saveClassProfile(game, true);
    EXPECT_EQ(savedGateState("save000.mm8"), (GateState{true, true, false, 1}));
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8UseCountGateProfile, DISABLED_ContinueProfile) {
    // A fresh process loads the save in d24 with both walls open. A rival gate swaps one of them, and the party leaves
    // and quicksaves outside with d24 parked.
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    ASSERT_EQ(savedGateState("save000.mm8"), (GateState{true, true, false, 1}));
    loadClassProfile(game, "save000.mm8");
    const MapId dungeon = pMapTable->GetMapInfo("d24.blv");
    const MapId outside = pMapTable->GetMapInfo("out08.odm");
    ASSERT_EQ(engine->_currentLoadedMapId, dungeon);
    auto gates = tapes.custom([=] { return liveGateState(dungeon); });
    auto doors = tapes.custom([=] { return gateDoorsOpened(dungeon); });
    test.startTaping();
    game.tick();
    clickEvent(game, 14); // Closes the gate that 13 opened and opens its own.
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, outside)); // The dungeon's exit.
    test.stopTaping();
    EXPECT_EQ(gates, tape<std::optional<GateState>>(GateState{true, true, false, 1}, GateState{true, false, true, 1}, std::nullopt));
    EXPECT_EQ(doors, tape<std::optional<int>>(2, std::nullopt));
    quicksave(game);
    EXPECT_EQ(savedGateState("quicksave0.mm8"), (GateState{true, false, true, 1}));
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
}

GAME_TEST(MM8UseCountGateProfile, DISABLED_VerifyRetainedProfile) {
    // Another fresh process loads the quicksave outside. The party walks into d24 and finds the walls as it left them,
    // and the first gate still resets every gate, and neither save is rewritten.
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto quick = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    ASSERT_EQ(savedGateState("quicksave0.mm8"), (GateState{true, false, true, 1}));
    loadClassProfile(game, "quicksave0.mm8");
    const MapId dungeon = pMapTable->GetMapInfo("d24.blv");
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out08.odm"));
    auto gates = tapes.custom([=] { return liveGateState(dungeon); });
    auto doors = tapes.custom([=] { return gateDoorsOpened(dungeon); });
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(enterFromOutside(game, 501, dungeon)); // Its entrance on the outside, a face lying flat.
    clickEvent(game, 11);
    test.stopTaping();
    EXPECT_EQ(gates, tape<std::optional<GateState>>(std::nullopt, GateState{true, false, true, 1}, GateState{false, false, false, 0}));
    EXPECT_EQ(doors, tape<std::optional<int>>(std::nullopt, 2, 0));
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quick.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}
