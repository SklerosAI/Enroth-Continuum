#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "GameTestCommon.h"
#include "SummonTestHelpers.h"

#include "Engine/Engine.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/MapEnums.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Party.h"
#include "Engine/SaveLoad.h"
#include "Engine/Random/Random.h"
#include "Engine/Tables/HostilityTable.h"

#include "GUI/GUIWindow.h"

#include "Utility/Math/TrigLut.h"
#include "Utility/ScopedRollback.h"

namespace {

void prepareFriendlyActors(const Vec3f &origin) {
    clearActorsForTest();
    for (int i = 0; i < 3; ++i) {
        Actor &actor = pActors.emplace_back(Actor(i));
        actor.monsterInfo = pMonsterStats->infos[MONSTER_PEASANT_HUMAN1_MALE_A_A];
        actor.monsterInfo.hostilityType = HOSTILITY_FRIENDLY;
        actor.hostilityGroup = MONSTER_TYPE_PEASANT_HUMAN1_MALE_A;
        actor.aiState = Standing;
        actor.group = i + 1;
        actor.pos = origin + Vec3f(i * 100, 0, 0);
    }
}

// Pick a real flat indoor floor with a valid same-sector destination for the
// next deterministic summon. No map coordinates or private fixtures are baked in.
std::optional<Vec3f> summonPosition(bool rejectedAtLegacyHeight) {
    int angle = grng->peek(2048);
    for (const BLVFace &face : pIndoor->faces) {
        if (face.polygonType != POLYGON_Floor || face.Ethereal())
            continue;
        Vec3f position = face.boundingBox.center() + Vec3f(0, 0, 1);
        // Production truncates after adding the source coordinate, which matters
        // for fractional positions and offsets crossing zero.
        Vec3f destination(static_cast<int64_t>(TrigLUT.cos(angle) * 64 + position.x),
                          static_cast<int64_t>(TrigLUT.sin(angle) * 64 + position.y), position.z);
        int sector = pIndoor->GetSector(position);
        if (!sector || pIndoor->GetSector(destination) != sector)
            continue;
        float floor = BLV_GetFloorLevel(destination, sector);
        if (floor == -30000 || std::abs(floor - position.z) > 2)
            continue;
        // A different floor can be nearest to Z=64 in a multilevel sector.
        // Require an actual admission difference, not merely a distant source Z.
        Vec3f legacyQuery = destination;
        legacyQuery.z = 64;
        float legacyFloor = BLV_GetFloorLevel(legacyQuery, sector);
        bool legacyRejects = legacyFloor == -30000 || std::abs(legacyFloor - 64) > 1024;
        if (legacyRejects == rejectedAtLegacyHeight)
            return position;
    }
    return std::nullopt;
}

void prepareSummoner(const Vec3f &position) {
    clearActorsForTest();
    Actor &actor = pActors.emplace_back(Actor(0));
    actor.monsterInfo = pMonsterStats->infos[MONSTER_RAT_A];
    actor.monsterInfo.specialAbilityDamageDiceRolls = 1;
    actor.monsterInfo.field_3C_some_special_attack = std::to_underlying(MONSTER_RAT_A);
    actor.monsterInfo.specialAbilityDamageDiceBonus = 0;
    actor.pos = position;
    actor.sectorId = pIndoor->GetSector(position);
    actor.hostilityGroup = MONSTER_TYPE_RAT;
    actor.aiState = Standing;
    actor.group = 7;
}

} // namespace

GAME_TEST(MM7ActorAudit, RetaliationUsesAttackerIndexInsteadOfZero) {
    game.startNewGame();
    prepareFriendlyActors(pParty->pos);
    ASSERT_EQ(pActors[1].GetActorsRelation(&pActors[2]), HOSTILITY_FRIENDLY);

    pActors[1].lastCharacterIdToHit = Pid(OBJECT_Actor, 2);
    Pid target;
    Actor::_SelectTarget(1, &target, false);
    EXPECT_EQ(target, Pid(OBJECT_Actor, 2));

    // Actor zero is the real attacker, while actor two is the nearer bystander.
    pActors[0].pos.x -= 300;
    pActors[1].lastCharacterIdToHit = Pid(OBJECT_Actor, 0);
    Actor::_SelectTarget(1, &target, false);
    EXPECT_EQ(target, Pid(OBJECT_Actor, 0));
}

GAME_TEST(MM7ActorAudit, RetaliationRejectsSameGroupAndInactiveAttackers) {
    game.startNewGame();
    prepareFriendlyActors(pParty->pos);
    pActors[1].lastCharacterIdToHit = Pid(OBJECT_Actor, 2);
    pActors[2].group = pActors[1].group;
    Pid target;
    Actor::_SelectTarget(1, &target, false);
    EXPECT_EQ(target, Pid());

    pActors[2].group = 3;
    for (AIState state : {Dead, Dying, Removed, Summoned, Disabled}) {
        pActors[2].aiState = state;
        Actor::_SelectTarget(1, &target, false);
        EXPECT_EQ(target, Pid());
    }
}

GAME_TEST(MM7ActorAudit, RetaliationClearsStonedAttackerAndReevaluatesFaction) {
    game.startNewGame();
    prepareFriendlyActors(pParty->pos);
    for (int attacker : {0, 2}) {
        SCOPED_TRACE(attacker);
        pActors[1].lastCharacterIdToHit = Pid(OBJECT_Actor, attacker);
        pActors[attacker].buffs[ACTOR_BUFF_STONED].Apply(
            pParty->GetPlayingTime() + Duration::fromMinutes(1), MASTERY_MASTER, 1, 0, 0);
        Pid target;
        Actor::_SelectTarget(1, &target, false);
        EXPECT_EQ(target, Pid());
        EXPECT_EQ(pActors[1].lastCharacterIdToHit, Pid());

        pActors[attacker].buffs[ACTOR_BUFF_STONED].Reset();
        pActors[1].lastCharacterIdToHit = Pid(OBJECT_Actor, attacker);
        Actor::_SelectTarget(1, &target, false);
        EXPECT_EQ(target, Pid(OBJECT_Actor, attacker));
    }
}

GAME_TEST(MM7ActorAudit, BerserkOverridesSharedGroupFriendliness) {
    game.startNewGame();
    prepareFriendlyActors(pParty->pos);
    pActors[0].aiState = Disabled;
    pActors[2].group = pActors[1].group;
    EXPECT_EQ(pActors[1].GetActorsRelation(&pActors[2]), HOSTILITY_FRIENDLY);
    for (int berserk : {1, 2}) {
        SCOPED_TRACE(berserk);
        pActors[berserk].buffs[ACTOR_BUFF_BERSERK].Apply(
            pParty->GetPlayingTime() + Duration::fromMinutes(1), MASTERY_MASTER, 1, 0, 0);
        EXPECT_EQ(pActors[1].GetActorsRelation(&pActors[2]), HOSTILITY_LONG);
        EXPECT_EQ(pActors[2].GetActorsRelation(&pActors[1]), HOSTILITY_LONG);
        Pid target;
        Actor::_SelectTarget(1, &target, false);
        EXPECT_EQ(target, Pid(OBJECT_Actor, 2));
        pActors[berserk].buffs[ACTOR_BUFF_BERSERK].Reset();
        EXPECT_EQ(pActors[1].GetActorsRelation(&pActors[2]), HOSTILITY_FRIENDLY);
    }
}

GAME_TEST(MM7ActorAudit, PartyFactionUsesOtherActorsEnslavementAndAggressorState) {
    game.startNewGame();
    prepareFriendlyActors(pParty->pos);
    Actor &ally = pActors[1];
    Actor &other = pActors[2];
    ally.hostilityGroup = MONSTER_TYPE_INVALID;
    ASSERT_EQ(pHostilityTable->relations[other.hostilityGroup][MONSTER_TYPE_INVALID], HOSTILITY_FRIENDLY);
    ASSERT_EQ(pHostilityTable->relations[MONSTER_TYPE_INVALID][other.hostilityGroup], HOSTILITY_FRIENDLY);
    for (bool enslavedAlly : {false, true}) {
        for (bool enslavedOther : {false, true}) {
            for (bool aggressor : {false, true}) {
                SCOPED_TRACE(enslavedAlly);
                SCOPED_TRACE(enslavedOther);
                SCOPED_TRACE(aggressor);
                ally.buffs[ACTOR_BUFF_ENSLAVED].Reset();
                other.buffs[ACTOR_BUFF_ENSLAVED].Reset();
                if (enslavedAlly)
                    ally.buffs[ACTOR_BUFF_ENSLAVED].Apply(pParty->GetPlayingTime() + Duration::fromMinutes(1), MASTERY_MASTER, 1, 0, 0);
                if (enslavedOther)
                    other.buffs[ACTOR_BUFF_ENSLAVED].Apply(pParty->GetPlayingTime() + Duration::fromMinutes(1), MASTERY_MASTER, 1, 0, 0);
                other.attributes &= ~ACTOR_AGGRESSOR;
                if (aggressor)
                    other.attributes |= ACTOR_AGGRESSOR;
                // Native 0x4011ED checks the other actor's Enslave buff OR its non-aggressor state.
                EXPECT_EQ(ally.GetActorsRelation(&other), enslavedOther || !aggressor ? HOSTILITY_FRIENDLY : HOSTILITY_LONG);
            }
        }
    }
    other.buffs[ACTOR_BUFF_ENSLAVED].Reset();
    other.attributes &= ~ACTOR_AGGRESSOR;
    other.hostilityGroup = MONSTER_TYPE_GOBLIN;
    ASSERT_NE(pHostilityTable->relations[other.hostilityGroup][MONSTER_TYPE_INVALID], HOSTILITY_FRIENDLY);
    EXPECT_EQ(ally.GetActorsRelation(&other), HOSTILITY_LONG);
    EXPECT_EQ(ally.GetActorsRelation(nullptr), HOSTILITY_FRIENDLY);
}

GAME_TEST(MM7ActorAudit, IndoorSummonUsesSummonerHeight) {
    game.startNewGame();
    std::optional<Vec3f> position;
    // Existing campaign/endings anchors keep the party inside a
    // valid sector while the floor search selects a separate summoner position.
    for (const auto &[map, anchor] : std::array{
             std::pair{MAP_CASTLE_GLOAMING, Vec3f(-10300, -18432, -2861)},
             std::pair{MAP_CASTLE_LAMBENT, Vec3f(-3456, 12700, 1115)},
             std::pair{MAP_COLONY_ZOD, Vec3f(-1849, 6726, 934)}}) {
        game.teleportTo(map, anchor, 0);
        position = summonPosition(true);
        if (position)
            break;
    }
    ASSERT_TRUE(position.has_value()) << "Need a valid indoor summon destination rejected by the legacy Z=64 query";
    prepareSummoner(*position);
    int sector = pActors[0].sectorId;
    pActors[0].SummonMinion(0);

    ASSERT_EQ(pActors.size(), 2u);
    EXPECT_EQ(pActors[0].monsterInfo.specialAbilityDamageDiceBonus, 1);
    EXPECT_EQ(pActors[1].aiState, Summoned);
    EXPECT_EQ(pActors[1].monsterInfo.id, MONSTER_RAT_A);
    EXPECT_EQ(pActors[1].sectorId, sector);
    EXPECT_EQ(pIndoor->GetSector(pActors[1].pos), sector);
    EXPECT_EQ(pActors[1].pos.z, position->z);
    EXPECT_EQ(pActors[1].summonerId, Pid(OBJECT_Actor, 0));
    EXPECT_EQ(pActors[1].group, 7u);
}

GAME_TEST(MM7ActorAudit, IndoorSummonKeepsOrdinaryFloorAndRejectsOutsideSector) {
    game.startNewGame();
    game.teleportTo(MAP_CASTLE_HARMONDALE, Vec3f(-3770, 1664, 0), 0); // Existing throne-room-door test anchor.
    auto position = summonPosition(false);
    ASSERT_TRUE(position.has_value());
    prepareSummoner(*position);
    pActors[0].SummonMinion(0);
    ASSERT_EQ(pActors.size(), 2u);

    prepareSummoner(Vec3f(1000000, 1000000, 1000000));
    ASSERT_EQ(pActors[0].sectorId, 0);
    pActors[0].SummonMinion(0);
    EXPECT_EQ(pActors.size(), 1u);
    EXPECT_EQ(pActors[0].monsterInfo.specialAbilityDamageDiceBonus, 0);
}

GAME_TEST(MM7ActorAudit, NecromancerOnAFullMapSummonsNothing) {
    // A summon on a full map leaves the actor count and the summoner's quota unchanged.
    engine->config->debug.NoDamage.setValue(true);
    engine->config->debug.NoMargaret.setValue(true);
    engine->config->debug.NoActors.setValue(true);
    game.startNewGame();
    engine->config->debug.NoActors.setValue(false);
    Vec3f stand = pParty->pos + Vec3f(0, 400, 0);
    Vec3f spawn = stand + Vec3f(0, 320, 0);
    for (Vec3f *position : {&stand, &spawn}) {
        bool onWater = false;
        int face = -1;
        position->z = ODM_GetFloorLevel(*position, &onWater, &face) + 1;
        ASSERT_FALSE(onWater);
        ASSERT_FALSE(pOutdoor->pTerrain.isSlopeTooHighByPos(*position));
    }
    game.teleportTo(MAP_EMERALD_ISLAND, stand, 90);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    const int limit = engine->config->gameplay.MaxActors.value();
    enum class Capacity { Append, Reuse, Full };
    std::optional<SummonAttemptCounter> summons; // Tapes from earlier iterations keep reading it.
    for (Capacity capacity : {Capacity::Append, Capacity::Reuse, Capacity::Full}) {
        SCOPED_TRACE(static_cast<int>(capacity));
        clearActorsForTest();
        auto &ability = pMonsterStats->infos[MONSTER_NECROMANCER_A].specialAbilityType;
        ASSERT_EQ(ability, MONSTER_SPECIAL_ABILITY_SUMMON);
        int necromancer;
        {
            ScopedRollback abilityGuard(&ability, MONSTER_SPECIAL_ABILITY_NONE);
            necromancer = game.spawnMonster(spawn, MONSTER_NECROMANCER_A, SPAWN_STATIONARY)->id;
        }
        const int initialSlots = capacity == Capacity::Append ? limit - 1 : limit;
        fillActorSlots(limit - initialSlots);
        if (capacity == Capacity::Reuse)
            pActors.back().aiState = Removed;

        constexpr int passingSummonRoll = 0;
        summons.emplace(grng, passingSummonRoll);
        auto attempts = tapes.custom([&] { return summons->attempts(); });
        auto slots = tapes.custom([] { return static_cast<int>(pActors.size()); });
        auto onField = actorTapes.totalCount();
        auto screen = tapes.screen();
        auto minions = tapes.custom([necromancer] {
            return static_cast<int>(std::ranges::count_if(pActors, [necromancer](const Actor &actor) {
                return actor.aiState != Removed && actor.summonerId == Pid::actor(necromancer);
            }));
        });
        auto quota = tapes.custom([necromancer] { return pActors[necromancer].monsterInfo.specialAbilityDamageDiceBonus; });
        test.startTaping();
        game.tick();
        ASSERT_EQ(screen.back(), SCREEN_GAME);
        Actor &actor = pActors[necromancer];
        ASSERT_TRUE(actor.CanAct());
        ASSERT_TRUE(actor.attributes & ACTOR_FULL_AI_STATE);
        actor.aiState = Standing;
        actor.currentActionTime = actor.currentActionLength = 0_ticks;
        actor.monsterInfo.recoveryTime = 0_ticks;
        actor.monsterInfo.specialAbilityType = ability;
        ScopedRollback<RandomEngine *> summonsGuard(&grng, &*summons);
        game.tick();
        test.stopTaping();
        ASSERT_EQ(attempts, tape(0, 1));
        EXPECT_EQ(screen, tape(SCREEN_GAME));
        EXPECT_EQ(slots, capacity == Capacity::Append ? tape(limit - 1, limit) : tape(limit));
        if (capacity == Capacity::Full) {
            EXPECT_EQ(onField, tape(limit));
            EXPECT_EQ(minions, tape(0));
            EXPECT_EQ(quota, tape(0));
        } else {
            EXPECT_EQ(onField, tape(limit - 1, limit));
            EXPECT_EQ(minions, tape(0, 1));
            EXPECT_EQ(quota, tape(0, 1));
        }
    }
}

GAME_TEST(MM7ActorAudit, LoadedDragonCorpseOnThePartyStaysDead) {
    // After a load, a dragon corpse lying on the party stood up, fidgeted and died again and again, each time with a
    // death cry and a reagent roll.
    engine->config->debug.NoDamage.setValue(true); // The lair's own dragon breathes on the party.
    game.startNewGame();
    game.teleportTo(MAP_DRAGONS_LAIR, Vec3f(-3375, 2124, -49), 270);
    const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    Actor *dragon = game.spawnMonster(pParty->pos + ahead * 300, MONSTER_DRAGON_C, SPAWN_DUMMY);
    dragon->hp = 1;
    const int dragonId = dragon->id;
    const SoundId deathCry = dragon->soundSampleIds[ACTOR_DEATH_SOUND];
    for (int frame = 0; frame < 300 && pActors[dragonId].aiState != Dead; frame++) { // Blows can miss, then the dragon falls.
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
    }
    ASSERT_EQ(pActors[dragonId].aiState, Dead);
    ASSERT_LT((pActors[dragonId].pos - pParty->pos).xy().length(), pActors[dragonId].radius);
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick();
    const std::string save = getCurrentQuickSave();
    game.pressAndReleaseKey(PlatformKey::KEY_F9);
    game.skipLoadingScreen();
    ASSERT_EQ(engine->_lastLoadedSaveFileName, save);
    test.startTaping();
    auto stateTape = actorTapes.aiStates({dragonId});
    auto soundsTape = tapes.sounds();
    auto itemsTape = tapes.mapItemCount();

    game.tick(100); // Ten seconds with the corpse on the party, time for its AI to wake up a few times.

    EXPECT_EQ(stateTape, tape({Dead}));
    EXPECT_EQ(soundsTape.flatten().count(deathCry), 0);
    EXPECT_EQ(itemsTape.size(), 1);
}
