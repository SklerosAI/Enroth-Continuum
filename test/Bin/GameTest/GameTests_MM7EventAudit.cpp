#include <algorithm>
#include <array>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "GameTestCommon.h"

#include "Engine/Engine.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/Objects/Actor.h"

namespace {

void collectMonsterChecks(const EvtProgram &program, int event, std::array<MonsterId, 3> expected,
                          std::vector<EvtInstruction> &checks) {
    ASSERT_TRUE(program.hasEvent(event));
    std::vector<int> actual;
    for (const EvtInstruction &instruction : program.function(event)) {
        if (instruction.opcode != EVENT_IsActorKilled || instruction.data.actor_descr.policy != KILL_CHECK_MONSTERID)
            continue;
        actual.push_back(instruction.data.actor_descr.param);
        EXPECT_EQ(instruction.data.actor_descr.num, 0);
        checks.push_back(instruction);
    }
    std::ranges::sort(actual);
    ASSERT_EQ(actual.size(), expected.size());
    for (size_t i = 0; i < expected.size(); ++i)
        EXPECT_EQ(actual[i], std::to_underlying(expected[i]));
}

}  // namespace

GAME_TEST(MM7EventAudit, AuthoredMonsterKillChecksDistinguishEverySubtypeAndNeighbor) {
    game.startNewGame();
    std::vector<EvtInstruction> checks;
    collectMonsterChecks(engine->_globalEventMap, 195,
                         {MONSTER_TROGLODYTE_A, MONSTER_TROGLODYTE_B, MONSTER_TROGLODYTE_C}, checks);
    for (MapId map : {MAP_ERATHIA, MAP_BRACADA_DESERT}) {
        game.teleportTo(map, Vec3f(), 0);
        collectMonsterChecks(engine->_localEventMap, 2, {MONSTER_GRIFFIN_A, MONSTER_GRIFFIN_B, MONSTER_GRIFFIN_C}, checks);
    }
    ASSERT_EQ(checks.size(), 9u);

    for (const EvtInstruction &instruction : checks) {
        const auto &check = instruction.data.actor_descr;
        SCOPED_TRACE(check.param);
        clearActorsForTest();
        pActors.emplace_back(Actor(0));
        pActors.emplace_back(Actor(1));
        for (Actor &actor : pActors) {
            if (GetAlertStatus())
                actor.attributes |= ACTOR_UNKNOW7;
        }
        pActors[0].monsterInfo.id = static_cast<MonsterId>(check.param);
        pActors[1].monsterInfo.id = static_cast<MonsterId>(check.param + 1);

        pActors[0].aiState = Standing;
        pActors[1].aiState = Dead;
        EXPECT_FALSE(Actor::isActorKilled(check.policy, check.param, check.num));

        pActors[0].aiState = Dead;
        pActors[1].aiState = Standing;
        EXPECT_TRUE(Actor::isActorKilled(check.policy, check.param, check.num));

        pActors.erase(pActors.begin());
        EXPECT_TRUE(Actor::isActorKilled(check.policy, check.param, check.num));
    }
}
