#include <memory>
#include <optional>
#include <ostream>
#include <string_view>

#include "Testing/Game/GameTest.h"
#include "MM8ChestTestHelpers.h"
#include "MM8LatchTestHelpers.h"
#include "MM8ProfileTestHelpers.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Snapshots/MM8MapDecode.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "Engine/Tables/MapTable.h"

#include "Library/Lod/LodReader.h"

#include "Utility/Exception.h"

static constexpr int fountain = 104; // Ravenshore's fountain keeps its count in map variable 29.

struct UseCounts {
    int fountainCount = 0;
    int crystalCount = 0; // The d10 crystal puzzle's progress, map variable 10.
    bool operator==(const UseCounts &) const = default;
};

static void PrintTo(const UseCounts &counts, std::ostream *stream) {
    *stream << "{" << counts.fountainCount << ", " << counts.crystalCount << "}";
}

static UseCounts savedUseCounts(std::string_view name) {
    // The counts in a save made in Ravenshore, with d10 parked inside it.
    const auto &resources = engine->_mm8SessionResources->view();
    auto candidate = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), name, resources);
    if (!candidate || candidate->fromBackup)
        throw Exception("Use count proof requires its valid primary slot, not backup fallback");
    if (candidate->session->indoors())
        throw Exception("Use count proof expects a save made in Ravenshore");
    auto base = std::make_unique<IndoorLocation_MM8>();
    auto delta = std::make_unique<IndoorDelta_MM8>();
    decodeMM8IndoorBase(resources.originalGames.read("d10.blv"), base.get());
    decodeMM8IndoorDelta(candidate->session->mapDeltas().at("d10.dlv"), *base, delta.get());
    return UseCounts{candidate->session->outdoorDelta()->eventVariables.mapVars[29], delta->eventVariables.mapVars[10]};
}

static void makePartyPoor() {
    pParty->SetGold(0, true); // The party has spent what it had.
    pParty->SetBankGold(0);
}

static void quicksave(EngineController &game) {
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    for (int frame = 0; frame < 16 && !ufs->exists("saves/quicksave0.mm8"); ++frame)
        game.tick();
    ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8UseCountProfile, DISABLED_WriteProfile) {
    // A fountain count in the map the party saves in, and a puzzle count in a dungeon parked inside the save, must
    // both reach an ordinary Save menu save.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    createClassProfileHero(game);
    ASSERT_FALSE(engine->config->debug.NoActors.value()); // An MM8 save refuses a world without its actors.
    const MapId town = pMapTable->GetMapInfo("out02.odm");
    const MapId dungeon = pMapTable->GetMapInfo("d10.blv");
    game.teleportTo(town, Vec3f(), 0);
    game.goToGame();
    ASSERT_EQ(engine->_currentLoadedMapId, town);
    ASSERT_TRUE(mm8::addItemById(&pParty->pCharacters[0].inventory, static_cast<ItemId>(610))); // The key the d10 door asks for.
    makePartyPoor();
    auto fountainCount = tapes.custom([=] { return mapVariable(town, 29); });
    auto crystalCount = tapes.custom([=] { return mapVariable(dungeon, 10); });
    auto gold = tapes.gold();
    test.startTaping();
    game.tick();
    clickEvent(game, fountain);
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 504, dungeon)); // The d10 door in Ravenshore.
    clickEvent(game, 152); // Starts the puzzle.
    clickEvent(game, 153);
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, town)); // The dungeon's exit.
    test.stopTaping();
    EXPECT_EQ(fountainCount, tape<std::optional<int>>(0, 1, std::nullopt, 1));
    EXPECT_EQ(crystalCount, tape<std::optional<int>>(std::nullopt, 0, 1, 2, std::nullopt));
    EXPECT_EQ(gold, tape(0, 200));
    saveClassProfile(game, true);
    EXPECT_EQ(savedUseCounts("save000.mm8"), (UseCounts{1, 2}));
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8UseCountProfile, DISABLED_ContinueProfile) {
    // A fresh process loads the save in Ravenshore. The fountain pays its second and last time, the puzzle goes on
    // from where it was left, and both new counts quicksave on the same timeline.
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    ASSERT_EQ(savedUseCounts("save000.mm8"), (UseCounts{1, 2}));
    loadClassProfile(game, "save000.mm8");
    const MapId town = pMapTable->GetMapInfo("out02.odm");
    const MapId dungeon = pMapTable->GetMapInfo("d10.blv");
    ASSERT_EQ(engine->_currentLoadedMapId, town);
    makePartyPoor();
    auto fountainCount = tapes.custom([=] { return mapVariable(town, 29); });
    auto crystalCount = tapes.custom([=] { return mapVariable(dungeon, 10); });
    auto gold = tapes.gold();
    test.startTaping();
    game.tick();
    clickEvent(game, fountain);
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 504, dungeon));
    clickEvent(game, 154); // The puzzle's third crystal.
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, town));
    test.stopTaping();
    EXPECT_EQ(fountainCount, tape<std::optional<int>>(1, 2, std::nullopt, 2));
    EXPECT_EQ(crystalCount, tape<std::optional<int>>(std::nullopt, 2, 3, std::nullopt));
    EXPECT_EQ(gold, tape(0, 200));
    quicksave(game);
    EXPECT_EQ(savedUseCounts("quicksave0.mm8"), (UseCounts{2, 3}));
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
}

GAME_TEST(MM8UseCountProfile, DISABLED_VerifyRetainedProfile) {
    // Another fresh process loads the quicksave. The fountain refuses a poor party because it has paid twice, the
    // puzzle keeps its progress, and neither save is rewritten.
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto quick = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    ASSERT_EQ(savedUseCounts("quicksave0.mm8"), (UseCounts{2, 3}));
    loadClassProfile(game, "quicksave0.mm8");
    const MapId town = pMapTable->GetMapInfo("out02.odm");
    const MapId dungeon = pMapTable->GetMapInfo("d10.blv");
    ASSERT_EQ(engine->_currentLoadedMapId, town);
    makePartyPoor();
    auto fountainCount = tapes.custom([=] { return mapVariable(town, 29); });
    auto crystalCount = tapes.custom([=] { return mapVariable(dungeon, 10); });
    auto gold = tapes.gold();
    test.startTaping();
    game.tick();
    clickEvent(game, fountain);
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 504, dungeon));
    test.stopTaping();
    EXPECT_EQ(fountainCount, tape<std::optional<int>>(2, std::nullopt));
    EXPECT_EQ(crystalCount, tape<std::optional<int>>(std::nullopt, 3));
    EXPECT_EQ(gold, tape(0));
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quick.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}
