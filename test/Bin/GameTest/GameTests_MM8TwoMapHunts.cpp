#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>

#include "Testing/Game/GameTest.h"
#include "MM8DungeonFaceTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8MeleeTestHelpers.h"
#include "MM8ProfileTestHelpers.h"

#include "Application/GameConfig.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Resources/ResourceManager.h"
#include "GUI/UI/UIStatusBar.h"
#include "Utility/ScopeGuard.h"

struct HuntJourney {
    const char *dungeon;
    const char *outdoors;
    int entrance;
    int indoorEvent;
    int indoorTextStep;
    int outdoorEvent;
    int outdoorTextStep;
    int indoorMonster;
    int outdoorMonster;
    int doneBit;
    int firstBit;
    std::optional<Vec2f> indoorFightStand = std::nullopt;
};

enum class FirstHuntMap { INDOORS, OUTDOORS };

static int spawnLastHuntMonster(EngineController &game, MonsterId monster, std::optional<Vec3f> fightStand = std::nullopt) {
    if (fightStand) {
        Vec3f target = *fightStand - Vec3f(480, 0, 0);
        int sector = 0;
        int face = -1;
        target.z = GetIndoorFloorZ(target + Vec3f(0, 0, pParty->radius), &sector, &face);
        ASSERT_GE(face, 0);
        ASSERT_NE(sector, 0);
        ASSERT_NEAR(target.z, fightStand->z, 2);
        Actor *actor = game.spawnMonster(target, monster, SPAWN_DUMMY);
        actor->pos = target;
        actor->velocity = {};
        actor->sectorId = sector;
        actor->monsterInfo.flying = false;
        actor->monsterInfo.movementType = MONSTER_MOVEMENT_TYPE_STATIONARY;
        actor->hp = actor->monsterInfo.hp = 1;
        actor->monsterInfo.ac = 0;
        return actor->id;
    }
    const Vec3f stand = pParty->pos;
    const Vec3f eyes = stand + Vec3f(0, 0, pParty->eyeLevel);
    for (float distance : {240.0f, 160.0f}) {
        for (int yaw = 0; yaw < 360; yaw += 45) {
            Vec3f target = stand + Vec3f::fromPolar(distance, yaw * 512 / 90, 0);
            if (uCurrentlyLoadedLevelType == LEVEL_INDOOR) {
                const int sector = pIndoor->GetSector(target);
                if (!sector)
                    continue;
                target.z = BLV_GetFloorLevel(target, sector);
            } else {
                bool water;
                int face;
                target.z = ODM_GetFloorLevel(target, &water, &face);
                if (water)
                    continue;
            }
            if (std::abs(target.z - stand.z) > 32 || !Check_LineOfSight(target + Vec3f(0, 0, 60), eyes))
                continue;
            Actor *actor = game.spawnMonster(target, monster, SPAWN_DUMMY);
            actor->hp = actor->monsterInfo.hp = 1;
            actor->monsterInfo.ac = 0;
            return actor->id;
        }
    }
    throw Exception("No walkable melee target position near the authored hunt arrival");
}

static bool aimAtHuntMonster(EngineController &game, int id, Vec3f stand) {
    const Vec3f eyes = stand + Vec3f(0, 0, pParty->eyeLevel);
    const Vec3f center = pActors[id].pos + Vec3f(0, 0, pActors[id].height / 2.0f);
    if (!Check_LineOfSight(center, eyes))
        return false;
    const Vec3f delta = center - eyes;
    const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
    const int pitch = std::clamp<int>(std::lround(std::atan2(delta.z, delta.xy().length()) * 180 / std::numbers::pi), -40, 40);
    pParty->velocity = Vec3f();
    game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch);
    if (current_screen_type != SCREEN_GAME) {
        game.goToGame();
        return false;
    }
    return pointAtMeleeActor(game, id);
}

static bool findHuntMonsterApproach(EngineController &game, int id) {
    const Vec3f target = pActors[id].pos;
    if ((target - pParty->pos).length() <= 380 && aimAtHuntMonster(game, id, pParty->pos))
        return true;
    for (int yaw = 0; yaw < 2048; yaw += 256) {
        Vec3f stand = target + Vec3f::fromPolar(256, yaw, 0);
        if (uCurrentlyLoadedLevelType == LEVEL_INDOOR) {
            int sector = 0;
            int face = -1;
            stand.z = GetIndoorFloorZ(stand + Vec3f(0, 0, pParty->radius), &sector, &face) + 1;
            if (face < 0 || !hasIndoorFloor(stand) || (pIndoor->faces[face].attributes & FACE_PRESSURE_PLATE))
                continue;
        } else {
            bool water;
            int face;
            stand.z = ODM_GetFloorLevel(stand, &water, &face) + 1;
            if (water)
                continue;
        }
        if (std::abs(stand.z - target.z) <= 128 && aimAtHuntMonster(game, id, stand))
            return true;
    }
    return false;
}

static void killLastHuntMonster(EngineController &game, int id, std::optional<Vec3f> fightStand = std::nullopt) {
    ASSERT_LT(id, std::ssize(pActors));
    ASSERT_EQ(pActors[id].hp, 1);
    ASSERT_TRUE(fightStand ? aimAtHuntMonster(game, id, *fightStand) : findHuntMonsterApproach(game, id))
        << "No melee approach to hunt actor " << id;
    for (int frame = 0; frame < 160 && pActors[id].hp > 0; ++frame) {
        if (!pParty->pCharacters[0].timeToRecovery)
            game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
    }
    for (int frame = 0; frame < 100 && pActors[id].hp == 0 && pParty->pCharacters[0].timeToRecovery; ++frame)
        game.tick(); // An MM8 party with nobody ready cannot use the exit.
}

static void crossHuntDoor(EngineController &game, int event, MapId destination) {
    useDungeonFace(game, event);
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
    finishDungeonTransition(game, destination);
}

static void waitForHuntCheck(EngineController &game, const TestTape<bool> &bit) {
    for (int frame = 0; frame < 240 && !bit.back(); ++frame)
        game.tick(); // The outdoor map checks the hunt every ten game minutes.
}

static void checkTwoMapHunt(EngineController &game, TestController &test, CommonTapeRecorder &tapes, HuntJourney hunt, FirstHuntMap first) {
    ASSERT_TRUE(engine->config->gameplay.FixMM8TwoMapHunts.value());
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    auto &debug = engine->config->debug;
    const bool oldNoDamage = debug.NoDamage.value();
    const bool oldNoActors = debug.NoActors.value();
    const bool oldNoCollisions = debug.NoPartyActorCollisions.value();
    ScopeGuard restore([&] {
        debug.NoDamage.setValue(oldNoDamage);
        debug.NoActors.setValue(oldNoActors);
        debug.NoPartyActorCollisions.setValue(oldNoCollisions);
    });
    debug.NoDamage.setValue(true);
    debug.NoPartyActorCollisions.setValue(true);
    const MapId indoors = pMapTable->GetMapInfo(hunt.dungeon);
    const MapId outdoors = pMapTable->GetMapInfo(hunt.outdoors);
    constexpr int wayOut = 501;
    const auto loadProgram = [](std::string_view map) {
        return EvtProgram::load(engine->resources()->eventsData(std::string(map.substr(0, map.size() - 4)) + ".evt"), GameTitle::MM8);
    };
    const EvtProgram dungeon = loadProgram(hunt.dungeon);
    const auto &arrival = dungeon.instruction(wayOut, 0).data.move_map_descr;
    debug.NoActors.setValue(true); // The first load of each map uses a single last-monster fixture.
    game.teleportTo(outdoors, Vec3f(arrival.x, arrival.y, arrival.z), 0);
    game.goToGame();
    debug.NoActors.setValue(false);
    const int outdoorId = spawnLastHuntMonster(game, static_cast<MonsterId>(hunt.outdoorMonster));
    const bool outdoorsFirst = first == FirstHuntMap::OUTDOORS;
    const EvtProgram outdoor = loadProgram(hunt.outdoors);
    const int indoorText = dungeon.instruction(hunt.indoorEvent, hunt.indoorTextStep).data.text_id;
    const int outdoorText = outdoor.instruction(hunt.outdoorEvent, hunt.outdoorTextStep).data.text_id;
    const std::string outdoorMessage = engine->_levelStrings.at(outdoorText);
    std::string indoorMessage;
    int indoorId = -1;
    auto done = tapes.questBit(static_cast<QuestBit>(hunt.doneBit));
    auto firstClear = tapes.questBit(static_cast<QuestBit>(hunt.firstBit));
    auto map = tapes.map();
    auto shown = tapes.custom([&] {
        const auto &message = outdoorsFirst ? indoorMessage : outdoorMessage;
        return !message.empty() && engine->_statusBar->get() == message;
    });
    auto actorCount = tapes.custom([] { return pActors.size(); });
    auto outdoorHp = tapes.custom([&] {
        return engine->_currentLoadedMapId == outdoors && outdoorId < std::ssize(pActors) ? pActors[outdoorId].hp : -1;
    });
    auto indoorHp = tapes.custom([&] {
        return engine->_currentLoadedMapId == indoors && indoorId >= 0 && indoorId < std::ssize(pActors) ? pActors[indoorId].hp : -1;
    });
    test.startTaping();
    ScopeGuard stop([&] { test.stopTaping(); });
    game.tick();

    if (outdoorsFirst) {
        ASSERT_NO_FATAL_FAILURE(killLastHuntMonster(game, outdoorId));
        ASSERT_EQ(outdoorHp.back(), 0);
        waitForHuntCheck(game, firstClear);
        ASSERT_EQ(firstClear, tape(false, true));
        ASSERT_EQ(done, tape(false));
        ASSERT_EQ(actorCount.back(), 1);
    }

    debug.NoActors.setValue(true);
    crossHuntDoor(game, hunt.entrance, indoors);
    debug.NoActors.setValue(false);
    indoorMessage = engine->_levelStrings.at(indoorText);
    std::optional<Vec3f> indoorFightStand;
    if (hunt.indoorFightStand) {
        Vec3f stand(hunt.indoorFightStand->x, hunt.indoorFightStand->y, 0);
        int sector = 0;
        int face = -1;
        stand.z = GetIndoorFloorZ(stand + Vec3f(0, 0, pParty->radius), &sector, &face) + 1;
        ASSERT_NE(sector, 0);
        ASSERT_GE(face, 0);
        ASSERT_TRUE(hasIndoorFloor(stand));
        indoorFightStand = stand;
    }
    indoorId = spawnLastHuntMonster(game, static_cast<MonsterId>(hunt.indoorMonster), indoorFightStand);
    if (!outdoorsFirst) {
        ASSERT_NO_FATAL_FAILURE(killLastHuntMonster(game, indoorId, indoorFightStand));
        ASSERT_EQ(indoorHp.back(), 0);
    }
    crossHuntDoor(game, wayOut, outdoors);
    ASSERT_EQ(firstClear, tape(false, true));
    ASSERT_EQ(done, tape(false));
    EXPECT_EQ(outdoorHp.back(), outdoorsFirst ? 0 : 1);

    crossHuntDoor(game, hunt.entrance, indoors);
    ASSERT_EQ(actorCount.back(), 1);
    ASSERT_EQ(indoorHp.back(), outdoorsFirst ? 1 : 0);
    if (outdoorsFirst)
        ASSERT_NO_FATAL_FAILURE(killLastHuntMonster(game, indoorId, indoorFightStand));
    ASSERT_EQ(indoorHp.back(), 0);
    crossHuntDoor(game, wayOut, outdoors);
    if (!outdoorsFirst) {
        ASSERT_EQ(done, tape(false));
        ASSERT_NO_FATAL_FAILURE(killLastHuntMonster(game, outdoorId));
        ASSERT_EQ(outdoorHp.back(), 0);
        waitForHuntCheck(game, done);
    }
    EXPECT_EQ(map, tape(outdoors, indoors, outdoors, indoors, outdoors));
    EXPECT_EQ(done, tape(false, true));
    EXPECT_EQ(firstClear, tape(false, true));
    EXPECT_CONTAINS(shown, true);
    EXPECT_EQ(actorCount.back(), 1);
}

GAME_TEST(MM8TwoMapHunts, DireWolfDenAndRavenshore) {
    // Clearing Ravenshore alone cannot finish the wolf hunt. Leaving the cleared den finishes it.
    checkTwoMapHunt(game, test, tapes, {"d08.blv", "out02.odm", 502, 6, 14, 132, 14, 85, 85, 140, 141}, FirstHuntMap::OUTDOORS);
}

GAME_TEST(MM8TwoMapHunts, OgreFortressAndAlvar) {
    // Leaving the cleared fort twice cannot finish the hunt while an Alvar ogre lives.
    checkTwoMapHunt(game, test, tapes, {"d12.blv", "out03.odm", 502, 6, 22, 131, 16, 106, 31, 130, 131}, FirstHuntMap::INDOORS);
}

GAME_TEST(MM8TwoMapHunts, DragonHuntersCampAndGarroteGorge) {
    // A cleared camp plants no actors and the hunters in the gorge still have to die.
    checkTwoMapHunt(game, test, tapes, {"d16.blv", "out05.odm", 501, 9, 17, 131, 34, 43, 43, 158, 159}, FirstHuntMap::INDOORS);
}

GAME_TEST(MM8TwoMapHunts, DragonCaveAndGarroteGorge) {
    // The cleared gorge plants no hatchlings and the cave's last dragon still has to die.
    checkTwoMapHunt(game, test, tapes, {"d17.blv", "out05.odm", 502, 9, 24, 131, 17, 70, 190, 155, 156, Vec2f(-2300, 0)},
        FirstHuntMap::OUTDOORS);
}
