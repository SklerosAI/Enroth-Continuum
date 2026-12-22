#include <tuple>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8DungeonFaceTestHelpers.h"
#include "MM8PartyDeathTestHelpers.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtInstruction.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Party.h"
#include "Engine/Tables/MapTable.h"

GAME_TEST(MM8TriggerHeaders, LeavingTheDragonCaveRunsItsSlainDragonsCheck) {
    // Leaving the Dragon Cave never ran the cave's slain dragons check, because the check's second trigger, a timer,
    // stopped the script at its header.
    const QuestBit firstFound = static_cast<QuestBit>(156); // Set the first time the check finds every dragon dead.
    const QuestBit secondFound = static_cast<QuestBit>(155); // Set by the next run.
    constexpr int slainDragonsCheck = 9; // Runs on leaving the cave and every ten minutes inside.
    constexpr int wayOut = 501;
    createDeathHero(game);
    const MapId cave = pMapTable->GetMapInfo("d17.blv");
    const MapId valley = pMapTable->GetMapInfo("out05.odm");
    game.teleportTo(cave, Vec3f(223, -8, 170), 0); // Where the out05 door puts the party.
    for (const EvtInstruction &check : engine->_localEventMap.function(slainDragonsCheck)) {
        if (check.opcode != EVENT_IsActorKilled)
            continue;
        ASSERT_EQ(check.data.actor_descr.policy, KILL_CHECK_MONSTERID);
        for (Actor &actor : pActors) {
            if (actor.monsterInfo.id != static_cast<MonsterId>(check.data.actor_descr.param) || actor.IsNotAlive())
                continue;
            actor.hp = 0;
            Actor::Die(actor.id); // Kill fixture, the test is about the way out.
        }
    }

    auto found = tapes.custom([&] {
        return std::tuple(engine->_currentLoadedMapId, !!pParty->_questBits[firstFound], !!pParty->_questBits[secondFound]);
    });
    test.startTaping();
    useDungeonFace(game, wayOut);
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
    finishDungeonTransition(game, valley);

    EXPECT_EQ(found.front(), std::tuple(cave, false, false));
    EXPECT_EQ(found.back(), std::tuple(valley, true, false));
}
