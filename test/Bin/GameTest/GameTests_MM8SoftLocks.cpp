#include <limits>

#include "Testing/Game/GameTest.h"

#include "MM8ProfileTestHelpers.h"

#include "Engine/Engine.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Party.h"

#include "Utility/Math/TrigLut.h"

static constexpr ItemId kPowerStone = static_cast<ItemId>(618); // MM8's Power Stone, a quest item.

static Vec3f nearestShoreWater() {
    // Center of the water tile nearest to the party that has land on the next two tiles to the north.
    Vec3f result;
    float bestDistance = std::numeric_limits<float>::max();
    for (int y = 2; y < 128; y++) {
        for (int x = 0; x < 128; x++) {
            if (!pOutdoor->pTerrain.isWaterByGrid({x, y}) || pOutdoor->pTerrain.isWaterByGrid({x, y - 1}) ||
                pOutdoor->pTerrain.isWaterByGrid({x, y - 2}))
                continue;
            const Vec3f center((x - 64) * 512 + 256, (63 - y) * 512 + 256, 0);
            const float distance = (center - pParty->pos).xy().length();
            if (distance < bestDistance) {
                bestDistance = distance;
                result = center;
            }
        }
    }
    result.z = pOutdoor->pTerrain.heightByPos(result);
    return result;
}

static void killByInput(EngineController &game, int actorId) {
    // The party swings at the monster until it falls, and follows it when it gets out of reach.
    for (int attack = 0; attack < 300 && !pActors[actorId].IsNotAlive(); attack++) {
        Vec3f toActor = pActors[actorId].pos - pParty->pos;
        toActor.z = 0;
        if (toActor.length() > 380) {
            const int yawDegrees = TrigLUT.atan2(toActor.x, toActor.y) * 90 / 512;
            toActor.normalize();
            game.teleportTo(engine->_currentLoadedMapId, pActors[actorId].pos - toActor * 300, yawDegrees);
        }
        game.pointMouseAtActor(actorId);
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
    }
    for (int frame = 0; frame < 100 && pActors[actorId].aiState != Dead; frame++) // The monster falls.
        game.tick();
}

GAME_TEST(MM8SoftLocks, CorpseOnWaterKeepsItsItem) {
    // A monster that died on water vanished with the item it carried, so a quest item it held was lost for good. Its
    // corpse stays on the water until the party loots it.
    createClassProfileHero(game);
    const Vec3f water = nearestShoreWater();
    game.teleportTo(engine->_currentLoadedMapId, water + Vec3f(0, 1024, 0), 270); // Two tiles inland, facing the water.
    Actor *carrier = game.spawnMonster(water, static_cast<MonsterId>(4), SPAWN_DUMMY);
    carrier->hp = 1;
    carrier->monsterInfo.ac = 0;
    carrier->carriedItemId = kPowerStone;
    const int id = carrier->id;
    auto stateTape = actorTapes.aiState(id);
    auto stoneTape = tapes.totalItemCount(kPowerStone);
    test.startTaping();

    killByInput(game, id);
    game.tick(); // A frame passes with the corpse on the water.
    Vec3f toCorpse = pActors[id].pos - pParty->pos;
    toCorpse.z = 0;
    const int yawDegrees = TrigLUT.atan2(toCorpse.x, toCorpse.y) * 90 / 512;
    toCorpse.normalize();
    game.teleportTo(engine->_currentLoadedMapId, pActors[id].pos - toCorpse * 300, yawDegrees); // The corpse drifted out of reach.
    game.pointMouseAtActor(id);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();

    EXPECT_CONTAINS(stateTape, Dead);
    EXPECT_EQ(stateTape.back(), Removed);
    EXPECT_EQ(stoneTape, tape(0, 1));
}
