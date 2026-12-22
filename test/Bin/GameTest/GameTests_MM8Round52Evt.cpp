#include <algorithm>
#include <tuple>

#include "Testing/Game/GameTest.h"
#include "MM8DungeonFaceTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8ProfileTestHelpers.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtInstruction.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Party.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Tables/MapTable.h"

static const QuestBit dragonsFirstFound = static_cast<QuestBit>(156); // Set the first time a hunt map is found clear.
static const QuestBit dragonsSecondFound = static_cast<QuestBit>(155); // Set when the other hunt map is found clear.
static constexpr int caveDoor = 502; // The out05 door into the Dragon Cave.
static constexpr int caveWayOut = 501;
static constexpr int slainDragonsCheck = 9; // Runs on leaving the cave and every ten minutes inside.
static constexpr unsigned hiddenSummonGroup = 1; // The group the check summons into and then disables.

static MapId dragonCave() {
    return pMapTable->GetMapInfo("d17.blv");
}

static MapId dragonValley() {
    return pMapTable->GetMapInfo("out05.odm");
}

static void startInDragonValley(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    engine->config->debug.NoDamage.setValue(true); // The valley's dragons would otherwise fight the party at the door.
    const EvtProgram cave = EvtProgram::load(engine->resources()->eventsData("d17.evt"), GameTitle::MM8);
    const auto &way = cave.instruction(caveWayOut, 0).data.move_map_descr;
    game.teleportTo(dragonValley(), Vec3f(way.x, way.y, way.z), 0); // Where the cave's way out puts the party.
    game.goToGame();
}

static DungeonFaceInput walkThroughCaveFace(EngineController &game, int event, MapId target, const DungeonFaceInput *known) {
    DungeonFaceInput used = known ? *known : useDungeonFace(game, event);
    if (known)
        repeatDungeonFaceInput(game, *known);
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
    finishDungeonTransition(game, target);
    return used;
}

static void killEveryCountedDragon() {
    for (const EvtInstruction &check : engine->_localEventMap.function(slainDragonsCheck)) {
        if (check.opcode != EVENT_IsActorKilled)
            continue;
        ASSERT_EQ(check.data.actor_descr.policy, KILL_CHECK_MONSTERID);
        for (Actor &actor : pActors) {
            if (actor.monsterInfo.id != static_cast<MonsterId>(check.data.actor_descr.param) || actor.IsNotAlive())
                continue;
            actor.hp = 0;
            Actor::Die(actor.id); // Kill fixture, the tests are about the way out.
        }
    }
}

GAME_TEST(MM8TriggerHeaders, LeavingTheDragonCaveRunsItsSlainDragonsCheck) {
    // Leaving the Dragon Cave never ran the cave's slain dragons check, because the check's second trigger, a timer,
    // stopped the script at its header.
    startInDragonValley(game);
    walkThroughCaveFace(game, caveDoor, dragonCave(), nullptr);
    killEveryCountedDragon();

    auto found = tapes.custom([&] {
        return std::tuple(engine->_currentLoadedMapId, !!pParty->_questBits[dragonsFirstFound], !!pParty->_questBits[dragonsSecondFound]);
    });
    test.startTaping();
    walkThroughCaveFace(game, caveWayOut, dragonValley(), nullptr);

    EXPECT_EQ(found.front(), std::tuple(dragonCave(), false, false));
    EXPECT_EQ(found.back(), std::tuple(dragonValley(), true, false));
}

GAME_TEST(MM8TriggerHeaders, TheDragonCaveKeepsItsHiddenHatchlingsAndItsHuntOpen) {
    // Leaving the Dragon Cave with its dragons slain summons hatchlings and disables them. Back in the cave the party
    // sees none of them, and they keep the cave's own check from finishing the hunt.
    startInDragonValley(game);
    const DungeonFaceInput door = walkThroughCaveFace(game, caveDoor, dragonCave(), nullptr);
    killEveryCountedDragon();

    auto found = tapes.custom([&] {
        return std::tuple(engine->_currentLoadedMapId, !!pParty->_questBits[dragonsFirstFound], !!pParty->_questBits[dragonsSecondFound]);
    });
    auto hatchlings = tapes.custom([&] {
        if (engine->_currentLoadedMapId != dragonCave())
            return -1;
        return static_cast<int>(std::ranges::count(pActors, hiddenSummonGroup, &Actor::group));
    });
    auto awakeHatchlings = tapes.custom([&] {
        if (engine->_currentLoadedMapId != dragonCave())
            return -1;
        return static_cast<int>(std::ranges::count_if(pActors, [](const Actor &actor) {
            return actor.group == hiddenSummonGroup && actor.aiState != Disabled;
        }));
    });
    test.startTaping();
    const DungeonFaceInput wayOut = walkThroughCaveFace(game, caveWayOut, dragonValley(), nullptr);
    walkThroughCaveFace(game, caveDoor, dragonCave(), &door);
    EXPECT_EQ(hatchlings.back(), 223); // MM8-Rel.exe spawns as many, the script's count byte.
    EXPECT_EQ(found.back(), std::tuple(dragonCave(), true, false));
    walkThroughCaveFace(game, caveWayOut, dragonValley(), &wayOut);

    EXPECT_EQ(hatchlings.front(), 0);
    EXPECT_EQ(awakeHatchlings, tape(0, -1, 0, -1));
    EXPECT_EQ(found.back(), std::tuple(dragonValley(), true, false));
}
