#include "Testing/Game/GameTest.h"
#include "MM8ChestTestHelpers.h"
#include "MM8ProfileTestHelpers.h"

#include "Application/GameConfig.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/MapTable.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIDialogue.h"
#include "Utility/Memory/Blob.h"

constexpr int kTemplePriest = 452; // The Abandoned Temple priest, whom d05 reload event 1 has speak unless quest bit 403 is set.

static int speaker() {
    // The NPC whose dialogue is open, 0 for none.
    return current_screen_type == SCREEN_NPC_DIALOGUE ? speakingNpcId : 0;
}

static void quicksave(EngineController &game) {
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    for (int frame = 0; frame < 16 && !ufs->exists("saves/quicksave0.mm8"); ++frame)
        game.tick();
    ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8MapEventsProfile, DISABLED_WriteProfile) {
    // A quick-load in the Abandoned Temple runs the temple's arrival scripts again and none of its leave scripts. The
    // temple's door runs the leave scripts, and the party saves on the island.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists("saves/quicksave0.mm8"));
    const MapId island = pMapTable->GetMapInfo("out01.odm");
    const MapId temple = pMapTable->GetMapInfo("d05.blv");
    const QuestBit templeLeft = static_cast<QuestBit>(218); // The temple's leave script sets it for the Prophecies of the Sun.
    createClassProfileHero(game);
    ASSERT_FALSE(engine->config->debug.NoActors.value()); // An MM8 save refuses a world without its actors.
    engine->config->debug.NoDamage.setValue(true); // Explicit protection while placing the party at authored doors.
    ASSERT_TRUE(mm8::addItemById(&pParty->pCharacters[0].inventory, static_cast<ItemId>(626))); // Declared Prophecies of the Sun fixture.
    ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(403)]); // Without it, the temple's priest greets every arrival.

    auto entryMap = tapes.map();
    auto entrySpeaker = tapes.custom(speaker);
    test.startTaping();
    travel(game, 501); // The temple entrance on the island.
    test.stopTaping();
    EXPECT_EQ(entryMap, tape(island, temple));
    EXPECT_EQ(entrySpeaker, tape(0, kTemplePriest, 0));

    quicksave(game);
    auto loadSpeaker = tapes.custom(speaker);
    auto loadBit = tapes.questBit(templeLeft);
    test.startTaping();
    game.pressAndReleaseKey(PlatformKey::KEY_F9);
    finishClassProfileLoad(game); // Closes the priest's greeting.
    test.stopTaping();
    ASSERT_EQ(engine->_lastLoadedSaveFileName, "quicksave0.mm8");
    ASSERT_EQ(engine->_currentLoadedMapId, temple);
    EXPECT_EQ(loadSpeaker, tape(0, kTemplePriest, 0));
    EXPECT_EQ(loadBit, tape(false));

    auto exitMap = tapes.map();
    auto exitBit = tapes.questBit(templeLeft);
    test.startTaping();
    travel(game, 501); // The temple's exit back to the island.
    test.stopTaping();
    EXPECT_EQ(exitMap, tape(temple, island));
    EXPECT_EQ(exitBit, tape(false, true));
    saveClassProfile(game, true);
}

GAME_TEST(MM8MapEventsProfile, DISABLED_VerifyProfile) {
    // A fresh process loads the quicksave made in the Abandoned Temple. The temple's priest greets the party as the save
    // loads, the leave script doesn't run, and the temple's door runs it. Loading rewrites no save.
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto quick = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const MapId island = pMapTable->GetMapInfo("out01.odm");
    const MapId temple = pMapTable->GetMapInfo("d05.blv");
    const QuestBit templeLeft = static_cast<QuestBit>(218);
    engine->config->debug.NoDamage.setValue(true); // Explicit protection at the temple's arrival point.

    auto loadSpeaker = tapes.custom(speaker);
    auto loadBit = tapes.questBit(templeLeft);
    test.startTaping();
    loadClassProfile(game, "quicksave0.mm8");
    test.stopTaping();
    ASSERT_EQ(engine->_currentLoadedMapId, temple);
    EXPECT_EQ(loadSpeaker, tape(0, kTemplePriest, 0));
    EXPECT_EQ(loadBit, tape(false));
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quick.str());

    auto exitMap = tapes.map();
    auto exitBit = tapes.questBit(templeLeft);
    test.startTaping();
    travel(game, 501); // The temple's exit back to the island.
    test.stopTaping();
    EXPECT_EQ(exitMap, tape(temple, island));
    EXPECT_EQ(exitBit, tape(false, true));
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quick.str());
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
}
