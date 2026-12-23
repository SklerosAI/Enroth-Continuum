#include <algorithm>
#include <string>
#include <tuple>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8DungeonFaceTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8ProfileTestHelpers.h"

#include "Application/GameConfig.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtInstruction.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Party.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Tables/MapTable.h"
#include "GUI/UI/UIStatusBar.h"
#include "Utility/ScopeGuard.h"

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
    game.tick();
    walkThroughCaveFace(game, caveWayOut, dragonValley(), nullptr);

    EXPECT_EQ(found.front(), std::tuple(dragonCave(), false, false));
    EXPECT_EQ(found.back(), std::tuple(dragonValley(), true, false));
}

GAME_TEST(MM8TriggerHeaders, TheDragonCaveKeepsItsHiddenHatchlingsAndItsHuntOpen) {
    // The Dragon Cave could summon hidden hatchlings on exit even after the party cleared it.
    auto &huntFix = engine->config->gameplay.FixMM8TwoMapHunts;
    const bool initial = huntFix.value();
    ScopeGuard restore([&] { huntFix.setValue(initial); });
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        huntFix.setValue(fixed);
        ASSERT_NO_FATAL_FAILURE(startInDragonValley(game));
        const DungeonFaceInput door = walkThroughCaveFace(game, caveDoor, dragonCave(), nullptr);
        ASSERT_NO_FATAL_FAILURE(killEveryCountedDragon());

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
        game.tick();
        const DungeonFaceInput wayOut = walkThroughCaveFace(game, caveWayOut, dragonValley(), nullptr);
        walkThroughCaveFace(game, caveDoor, dragonCave(), &door);
        EXPECT_EQ(hatchlings.back(), fixed ? 0 : 223); // The native count is the script's count byte.
        EXPECT_EQ(found.back(), std::tuple(dragonCave(), true, false));
        walkThroughCaveFace(game, caveWayOut, dragonValley(), &wayOut);

        EXPECT_EQ(hatchlings.front(), 0);
        EXPECT_EQ(awakeHatchlings, tape(0, -1, 0, -1));
        EXPECT_EQ(found.back(), std::tuple(dragonValley(), true, false));
        test.stopTaping();
    }

    huntFix.setValue(true);
    for (Actor &actor : pActors) {
        const int monster = std::to_underlying(actor.monsterInfo.id);
        if (monster >= 190 && monster <= 192 && !actor.IsNotAlive())
            Actor::Die(actor.id); // The valley's kills are a fixture for loading the cave's legacy parked actors.
    }
    const auto &gorgeCheck = engine->_localEventMap.instruction(131, 17);
    const std::string message = engine->_levelStrings.at(gorgeCheck.data.text_id);
    auto completed = tapes.questBit(dragonsSecondFound);
    auto shown = tapes.custom([&] { return engine->_statusBar->get() == message; });
    test.startTaping();
    game.tick();
    for (int frame = 0; frame < 240 && !completed.back(); ++frame)
        game.tick(); // Garrote Gorge's next hunt check reads the cave's parked state.
    test.stopTaping();
    EXPECT_EQ(completed, tape(false, true));
    EXPECT_CONTAINS(shown, true);
}
