#include <array>
#include <cmath>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "GameTestCommon.h"

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/MonsterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Tables/HostilityTable.h"
#include "Engine/TurnEngine/TurnEngine.h"
#include "Engine/mm7_data.h"

#include "Library/Serialization/Serialization.h"

#include "Utility/String/Format.h"
#include "Utility/String/Split.h"

namespace {

void enterIsolatedMM7Map(EngineController &game) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM7);
    game.startNewGame();
    engine->config->debug.NoDamage.setValue(true);
    game.runGameRoutine([] {
        for (Actor &actor : pActors)
            actor.aiState = Disabled;
    });
}

void leaveTurnBased(EngineController &game) {
    for (int frame = 0; frame < 256 && !(pTurnEngine->turn_stage == TE_ATTACK && pTurnEngine->flags & TE_PLAYER_TURN); ++frame)
        game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    EXPECT_FALSE(pParty->bTurnBasedModeOn);
}

void auditNativeMM7Morale(EngineController &game, TestController &test, CommonTapeRecorder &tapes, bool turnBased) {
    enterIsolatedMM7Map(game);
    if (turnBased) {
        game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
        game.tick();
        ASSERT_TRUE(pParty->bTurnBasedModeOn);
    }
    int activeActor = -1;
    auto state = tapes.custom([&] { return activeActor < 0 ? Standing : pActors[activeActor].aiState; });
    auto target = tapes.custom([&] { return activeActor < 0 ? Pid() : ai_near_actors_targets_pid[activeActor]; });
    std::array<int, 4> categories{};
    test.startTaping();
    // MM7-Rel.exe 0x456354 stops after row 264. The final twelve animal rows in the text file are an engine
    // extension, not native executable-loaded variants. Every native row retains its own AI, HP and movement.
    for (int nativeId = 1; nativeId <= 264; ++nativeId) {
        SCOPED_TRACE(fmt::format("nativeId={} turnBased={}", nativeId, turnBased));
        const MonsterId id = static_cast<MonsterId>(nativeId);
        const MonsterInfo &row = pMonsterStats->infos[id];
        ASSERT_EQ(row.id, id);
        ASSERT_GT(row.hp, 0u);
        ++categories[static_cast<int>(row.aiType)];
        const Vec3f position = pParty->pos + Vec3f(1000, 0, 0);
        // This is an explicitly provoked-hostile morale fixture. Natural friendliness is tested separately.
        activeActor = game.spawnMonster(position, id)->id;
        const int percent = row.aiType == MONSTER_AI_NORMAL ? 20 : row.aiType == MONSTER_AI_AGGRESSIVE ? 10 : 0;
        const int safeHp = percent ? row.hp * percent / 100 + 1 : 1;
        struct Case { int hp; bool hitWhileFleeing; bool fear; bool flees; };
        const bool wimp = row.aiType == MONSTER_AI_WIMP;
        std::vector<Case> cases = {
            {static_cast<int>(row.hp), false, false, wimp},
            {safeHp, false, false, wimp},
            {safeHp, true, false, wimp},
            {static_cast<int>(row.hp), true, true, true},
        };
        if (percent) {
            const int woundedHp = std::ceil(row.hp * percent / 100.0) - 1;
            if (woundedHp > 0) {
                cases.push_back({woundedHp, false, false, true});
                cases.push_back({woundedHp, true, false, false});
            }
            // The native turn-based decision uses double constants. Real-time uses single constants, whose
            // exact percentage boundary also depends on the original process's floating-point precision.
            if (turnBased)
                cases.push_back({static_cast<int>(std::ceil(row.hp * percent / 100.0)), false, false, false});
        }
        for (const Case &c : cases) {
            SCOPED_TRACE(fmt::format("hp={} hitWhileFleeing={} fear={}", c.hp, c.hitWhileFleeing, c.fear));
            AIState decisionState = Standing;
            Pid decisionTarget;
            game.runGameRoutine([&] {
                for (Actor &other : pActors)
                    if (other.id != activeActor) other.aiState = Disabled;
                Actor &actor = pActors[activeActor];
                actor.pos = actor.initialPosition = position;
                actor.hp = c.hp;
                actor.aiState = Standing;
                actor.currentActionTime = actor.currentActionLength = 0_ticks;
                actor.monsterInfo.recoveryTime = 0_ticks;
                actor.monsterInfo.hostilityType = HOSTILITY_LONG;
                actor.attributes &= ~ACTOR_FLEEING;
                if (c.hitWhileFleeing)
                    actor.attributes |= ACTOR_FLEEING;
                actor.buffs[ACTOR_BUFF_AFRAID].Reset();
                if (c.fear)
                    actor.buffs[ACTOR_BUFF_AFRAID].Apply(pParty->GetPlayingTime() + Duration::fromMinutes(1), MASTERY_NOVICE, 1, 0, 0);
                if (turnBased) {
                    auto previousQueue = std::move(pTurnEngine->pQueue);
                    TurnBased_QueueElem entry;
                    entry.uPackedID = Pid(OBJECT_Actor, activeActor);
                    pTurnEngine->pQueue = {entry};
                    pTurnEngine->ActorMove(0);
                    decisionState = actor.aiState;
                    decisionTarget = ai_near_actors_targets_pid[activeActor];
                    pTurnEngine->pQueue = std::move(previousQueue);
                }
            });
            if (!turnBased)
                game.tick();
            const bool treant = supertypeForMonsterId(id) == MONSTER_SUPERTYPE_TREANT;
            EXPECT_EQ((turnBased ? decisionState : state.back()) == Fleeing, c.flees && !treant);
            EXPECT_EQ(pActors[activeActor].hp, c.hp);
            EXPECT_EQ(turnBased ? decisionTarget : target.back(), Pid::character(0));
        }
        game.runGameRoutine([&] { pActors[activeActor].aiState = Disabled; });
    }
    test.stopTaping();
    EXPECT_EQ(categories, (std::array<int, 4>{55, 90, 38, 81}));
    if (turnBased)
        leaveTurnBased(game);
}

} // namespace

GAME_TEST(MM7EnemyAI, NativeVariantMoraleInRealTime) {
    auditNativeMM7Morale(game, test, tapes, false);
}

GAME_TEST(MM7EnemyAI, NativeVariantMoraleInTurnBased) {
    auditNativeMM7Morale(game, test, tapes, true);
}

GAME_TEST(MM7EnemyAI, NativeFactionTableAndUnprovokedPartyAcquisition) {
    enterIsolatedMM7Map(game);
    ASSERT_FALSE(pParty->Invisible());
    const Blob table = engine->resources()->eventsData("hostile.txt");
    std::array<std::array<int, 89>, 89> fileCells{};
    int row = 0;
    for (std::string_view line : split(table.str()).by("\r\n").drop(1)) {
        if (row == 89)
            break;
        const std::vector<std::string_view> cells = split(line).by('\t').drop(1);
        ASSERT_GE(cells.size(), 89u);
        for (int col = 0; col < 89; ++col) {
            const int value = fromString<int>(cells[col]);
            ASSERT_GE(value, 0);
            ASSERT_LE(value, 4);
            fileCells[row][col] = value;
        }
        ++row;
    }
    ASSERT_EQ(row, 89);
    // Original loader 0x454810 and consumer 0x4011DC index file[target][source]. These asymmetric native
    // anchors reject accidental transposition without publishing the original table as a test fixture.
    for (int target : {4, 6, 8}) {
        EXPECT_EQ(fileCells[target][1], 4);
        EXPECT_EQ(fileCells[1][target], 3);
    }
    for (int source = 0; source < 89; ++source)
        for (int target = 0; target < 89; ++target)
            EXPECT_EQ(static_cast<int>(pHostilityTable->relations[static_cast<MonsterType>(source)][static_cast<MonsterType>(target)]), fileCells[target][source]);

    std::array<int, 5> affinities{};
    int acquired = 0;
    game.runGameRoutine([&] {
        clearActorsForTest();
        pActors.emplace_back(Actor(0));
        for (int nativeId = 1; nativeId <= 264; ++nativeId) {
            SCOPED_TRACE(nativeId);
            const MonsterId id = static_cast<MonsterId>(nativeId);
            const MonsterType group = monsterTypeForMonsterId(id);
            const int expected = fileCells[0][static_cast<int>(group)];
            ++affinities[expected];
            Actor &actor = pActors[0];
            actor = Actor(0);
            actor.monsterInfo = pMonsterStats->infos[id];
            actor.monsterId = id;
            actor.hp = actor.monsterInfo.hp;
            actor.radius = pMonsterList->monsters[id].monsterRadius;
            actor.height = pMonsterList->monsters[id].monsterHeight;
            actor.moveSpeed = pMonsterList->monsters[id].movementSpeed;
            actor.hostilityGroup = group;
            actor.pos = actor.initialPosition = pParty->pos + Vec3f(128, 0, 0);
            actor.aiState = Standing;
            // No helper-added aggression, no enemy candidates and no changes to authored hostility or AI.
            EXPECT_EQ(static_cast<int>(actor.GetActorsRelation(nullptr)), expected);
            Pid target;
            Actor::_SelectTarget(0, &target, true);
            EXPECT_EQ(target, expected ? Pid::character(0) : Pid());
            acquired += static_cast<bool>(target);
        }
        pActors[0].aiState = Disabled;
    });
    EXPECT_EQ(affinities, (std::array<int, 5>{168, 3, 30, 33, 30}));
    EXPECT_EQ(acquired, 96);
}

GAME_TEST(MM7EnemyAI, FleeDurationUsesIntegerHorizontalDistance) {
    enterIsolatedMM7Map(game);
    const int actorId = game.spawnMonster(pParty->pos + Vec3f(100, 50, 0), MONSTER_OOZE_A)->id;
    ASSERT_EQ(pActors[actorId].moveSpeed, 120);
    game.runGameRoutine([&] {
        for (Duration requested : {0_ticks, 32_ticks}) {
            Actor &actor = pActors[actorId];
            actor.aiState = Standing;
            actor.pos = pParty->pos + Vec3f(100, 50, 0);
            Actor::AI_Flee(actorId, Pid::character(0), requested, nullptr);
            EXPECT_EQ(actor.aiState, Fleeing);
            EXPECT_EQ(actor.currentActionLength, 118_ticks);
        }
    });
    struct Case { float distance; int speed; int ticks; };
    // Native 0x402A4C multiplies the already-integer direction distance by 128 before integer division.
    const Case cases[] = {{10.9f, 100, 12}, {63.9f, 120, 67}, {10000.9f, 100, 256}, {10.9f, 0, 0}};
    for (const Case &c : cases) {
        SCOPED_TRACE(fmt::format("distance={} speed={}", c.distance, c.speed));
        game.runGameRoutine([&] {
            Actor &actor = pActors[actorId];
            actor.aiState = Standing;
            actor.moveSpeed = c.speed;
            AIDirection direction;
            Actor::GetDirectionInfo(Pid(OBJECT_Actor, actorId), Pid::character(0), &direction, 0);
            direction.uDistanceXZ = c.distance;
            Actor::AI_Flee(actorId, Pid::character(0), 0_ticks, &direction);
            EXPECT_EQ(actor.aiState, Fleeing);
            EXPECT_EQ(actor.currentActionLength, Duration::fromTicks(c.ticks));
        });
    }
}

GAME_TEST(MM7EnemyAI, FleeFromOtherActorUsesIntegerPartyDistanceForNearGuard) {
    enterIsolatedMM7Map(game);
    const int actorId = game.spawnMonster(pParty->pos + Vec3f(1000, 0, 0), MONSTER_OOZE_A)->id;
    const int targetId = game.spawnMonster(pParty->pos + Vec3f(2000, 0, 0), MONSTER_GOBLIN_A)->id;
    for (int x : {300, 301}) {
        SCOPED_TRACE(x);
        game.runGameRoutine([&] {
            Actor &actor = pActors[actorId];
            actor.aiState = Standing;
            // Align Actor::GetDirectionInfo's actor and party-eye anchors. The native guard deliberately
            // measures the party rather than the other actor, even when the other actor is the escape target.
            actor.pos = pParty->pos + Vec3f(x, 67, pParty->eyeLevel - actor.height * 0.75f);
            AIDirection partyDirection;
            Actor::GetDirectionInfo(Pid(OBJECT_Actor, actorId), Pid::character(0), &partyDirection, 0);
            EXPECT_GT(partyDirection.uDistance, 307.2f);
            EXPECT_LT(partyDirection.uDistance, x == 300 ? 308.0f : 309.0f);
            Actor::AI_Flee(actorId, Pid(OBJECT_Actor, targetId), 32_ticks, nullptr);
            EXPECT_EQ(actor.aiState == Fleeing, x != 300);
        });
    }
}

GAME_TEST(MM7EnemyAI, TurnAttackKeepsPrimaryAndSecondaryMissilesExclusive) {
    enterIsolatedMM7Map(game);
    const int actorId = game.spawnMonster(pParty->pos + Vec3f(1000, 0, 0), MONSTER_ARCHER_A)->id;
    ASSERT_EQ(pActors[actorId].monsterInfo.attack1MissileType, MONSTER_PROJECTILE_ARROW);
    // Keep the existing MM7 flaming-arrow repair. Native dispatch still chooses exactly one attack slot.
    ASSERT_EQ(pActors[actorId].monsterInfo.attack2MissileType, MONSTER_PROJECTILE_FLAMING_ARROW);
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    ASSERT_TRUE(pParty->bTurnBasedModeOn);
    game.runGameRoutine([&] {
        auto previousQueue = std::move(pTurnEngine->pQueue);
        for (int scenario : {0, 1, 2}) {
            SCOPED_TRACE(scenario);
            const bool secondary = scenario == 1;
            Actor &actor = pActors[actorId];
            actor.pos = actor.initialPosition = pParty->pos + Vec3f(1000, 0, 0);
            actor.aiState = Standing;
            actor.monsterInfo.recoveryTime = 0_ticks;
            actor.monsterInfo.spell1UseChance = actor.monsterInfo.spell2UseChance = 0;
            actor.monsterInfo.attack2Chance = secondary ? 100 : 0;
            actor.monsterInfo.attack1MissileType = scenario == 2 ? MONSTER_PROJECTILE_NONE : MONSTER_PROJECTILE_ARROW;
            TurnBased_QueueElem entry;
            entry.uPackedID = Pid(OBJECT_Actor, actorId);
            pTurnEngine->pQueue = {entry};
            pTurnEngine->AI_Action_(0);
            EXPECT_EQ(actor.aiState, scenario == 2 ? Standing : secondary ? AttackingRanged2 : AttackingRanged1);
            EXPECT_EQ(pTurnEngine->pQueue[0].AI_action_type, scenario == 2 ? TE_AI_STAND : TE_AI_RANGED_ATTACK);
        }
        pActors[actorId].aiState = Disabled;
        pTurnEngine->pQueue = std::move(previousQueue);
    });
    leaveTurnBased(game);
}
