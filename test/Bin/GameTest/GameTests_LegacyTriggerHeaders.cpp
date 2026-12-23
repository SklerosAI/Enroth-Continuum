#include <optional>
#include <utility>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/Evt/EvtEnums.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Evt/MM6MapByteState.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Party.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"

#include "Utility/ScopedRollback.h"

#include "MM6MapEntranceForTest.h"
#include "MM6SideQuests.h"
#include "MM8DungeonFaceTestHelpers.h"

GAME_TEST(MM6TriggerHeaders, SewerFountainRefillsPastItsTimerHeader) {
    // Using the dry sewer fountain stopped at its timer header and left it dry.
    startMM6SideQuestGame(game);
    engine->config->debug.NoActors.setValue(true);
    const MapId sewer = pMapTable->GetMapInfo("sewer.blv");
    const std::optional<MM6ShippedEntrance> entrance = findShippedMM6Entrance("sewer.blv");
    ASSERT_TRUE(entrance);
    game.teleportTo(sewer, entrance->placement.pos, 0);
    constexpr int drinksVariable = 107;
    constexpr int fountainNote = 96;
    const auto full = [] { return MM6MapByteState(pIndoor->mm6DeltaBytes).compare(drinksVariable, 20); };
    MM6MapByteState(pIndoor->mm6DeltaBytes).set(drinksVariable, 0);
    for (int frame = 0; frame < 30 && !full(); ++frame)
        game.tick(); // The initial daily alarm runs the same refill step as using the fountain.
    ASSERT_TRUE(full());

    MM6MapByteState(pIndoor->mm6DeltaBytes).set(drinksVariable, 0);
    auto fullTape = tapes.custom(full);
    auto noteTape = tapes.custom([] { return pParty->hasAutonote(fountainNote); });
    test.startTaping();
    game.tick();
    ASSERT_EQ(fullTape, tape(false));

    useEventFace(game, 19, [&] { return noteTape.back(); });

    EXPECT_EQ(noteTape, tape(false, true));
    EXPECT_EQ(fullTape, tape(false, true));
}

GAME_TEST(MM7TriggerHeaders, MazeFountainReleasesItsLatchPastTheTimerHeader) {
    // Using the Maze fountain stopped at its timer header and left its latch set.
    engine->config->debug.NoActors.setValue(true);
    game.startNewGame();
    game.teleportTo(MAP_MAZE, Vec3f(1536, -8614, 1), 90); // The shipped entrance from Mount Nighon.
    game.tick(10); // The initial map timer poll clears the fountain latch.
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
    game.tick();

    constexpr int latch = 137 - std::to_underlying(VAR_MapPersistentVariable_0);
    auto latchTape = tapes.custom([] { return static_cast<int>(engine->_persistentVariables.mapVars[latch]); });
    auto bonusTape = charTapes.custom([](const Character &character) { return static_cast<int>(character.sResBodyBonus); });
    test.startTaping();
    game.tick();

    const DungeonFaceInput input = useEventFace(game, 451, [&] { return bonusTape.back().front() == 25; });
    if (input.click)
        game.pressAndReleaseButton(BUTTON_LEFT);
    else
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();

    EXPECT_EQ(latchTape, tape(0));
    EXPECT_EQ(bonusTape, tape({0, 0, 0, 0}, {25, 0, 0, 0}, {50, 0, 0, 0}));
}

GAME_TEST(MM7TriggerHeaders, FirstSchoolTimerExpiresMembershipAcrossTheSecondHeader) {
    // The School of Sorcery's first annual callback stopped at the second timer header before expiring membership.
    engine->config->debug.NoActors.setValue(true);
    game.startNewGame();
    game.teleportTo(MAP_SCHOOL_OF_SORCERY, Vec3f(2, -1341, -159), 90); // The shipped entrance from Bracada.

    constexpr int membershipEvent = 196;
    constexpr int membershipNpc = 281;
    game.runGameRoutine([] {
        EvtProgram firstTimer;
        firstTimer.add(membershipEvent, engine->_localEventMap.instruction(membershipEvent, 25));
        ScopedRollback program(&engine->_localEventMap, std::move(firstTimer));
        ScopedRollback lastVisit(&pIndoor->lastVisitTime, Time());
        onMapLoad(); // Register only the first annual alarm. The second alarm can also expire the membership on its own.
    });
    pParty->_questBits.set(QBIT_SORCERY_SCHOOL_MEMBERSHIP_BOUGHT);
    pNPCStats->pNPCData[membershipNpc].dialogue_2_evt_id = 0;
    auto membershipTape = tapes.questBit(QBIT_SORCERY_SCHOOL_MEMBERSHIP_BOUGHT);
    auto topicTape = tapes.custom([] { return pNPCStats->pNPCData[membershipNpc].dialogue_2_evt_id; });
    test.startTaping();
    game.tick();
    game.tick(10); // Thirty game seconds reach the ordinary map timer poll.

    EXPECT_EQ(membershipTape, tape(true, false));
    EXPECT_EQ(topicTape, tape(0u, 176u));
}
