#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string>
#include <vector>

#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8FortuneArtifactTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/Graphics/Camera.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Random/Random.h"
#include "GUI/UI/UIStatusBar.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Utility/Math/TrigLut.h"
#include "Utility/ScopedRollback.h"
#include "Utility/ScopeGuard.h"

namespace stolen_test {

inline constexpr MonsterId theftFixtureBody = static_cast<MonsterId>(12); // Original MM8 Regnan Brigadier melee model.

inline Item physical(int number) {
    Item result;
    mm8::setItemIdIntoNull(&result, static_cast<ItemId>(number), std::to_underlying(ITEM_IDENTIFIED));
    result.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 200 + number);
    return result;
}

inline void expectFixtureRecord(const Item &item) {
    const auto raw = ore_test::nativeItem(item);
    const int padding = raw.rawByte(MM8ItemByte::PADDING);
    ASSERT_GE(padding, 201);
    ASSERT_LE(padding, 204);
    EXPECT_EQ(raw, ore_test::nativeItem(physical(padding - 200)));
}

inline int create(EngineController &game) {
    engine->config->debug.NoActors.setValue(false); // Load the complete original world before isolating combat.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    game.teleportTo(pMapTable->GetMapInfo("pbp.odm"), {13858, -19595, 1}, 90);
    engine->config->debug.NoActors.setValue(false);
    engine->config->debug.NoDamage.setValue(false); // The ordinary hit path must actually deliver SPECIAL_ATTACK_STEAL.
    ASSERT_FALSE(pActors.empty());
    const int originalActors = pActors.size();
    game.runGameRoutine([] {
        for (Actor &actor : pActors)
            actor.aiState = Removed; // Declared combat isolation retains every original map record.
    });
    Character &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    hero.health = 30000;
    hero._stats[ATTRIBUTE_LUCK] = 13;
    hero._stats[ATTRIBUTE_ACCURACY] = 13;
    hero._statBonuses.fill(0);
    for (int number = 1; number <= 4; ++number) {
        const Item item = physical(number); // Declared physical prerequisites, not natural item acquisition.
        const auto position = hero.inventory.findSpace(item);
        ASSERT_TRUE(position);
        ASSERT_TRUE(hero.inventory.add(*position, item));
    }
    // The owned original MM8 monster table has no Steal special-attack row. Exercise its supported special-attack
    // program on an original melee body as an explicit fixture, not as a naturally occurring native thief encounter.
    for (MonsterId id : pMonsterStats->infos.indices())
        ASSERT_NE(pMonsterStats->infos[id].specialAttackType, SPECIAL_ATTACK_STEAL);
    ASSERT_EQ(pMonsterStats->infos[theftFixtureBody].name, "Regnan Brigadier");
    ASSERT_EQ(pMonsterStats->infos[theftFixtureBody].specialAttackType, SPECIAL_ATTACK_BREAK_WEAPON);
    ASSERT_EQ(pMonsterStats->infos[theftFixtureBody].attack1Type, DAMAGE_PHYSICAL);
    ASSERT_EQ(pMonsterStats->infos[theftFixtureBody].attack1MissileType, MONSTER_PROJECTILE_NONE);
    Actor *actor = game.spawnMonster(pParty->pos + Vec3f(0, 150, 0), theftFixtureBody, SPAWN_STATIONARY);
    ASSERT_EQ(actor->id, originalActors);
    ASSERT_EQ(actor->monsterInfo.id, theftFixtureBody);
    // Original body/geometry and actual AI supply the action. Declared theft program, strength and proc fixtures
    // make a real hit observable without killing the hero. No stolen slot, health delta, receipt or death is seeded.
    actor->monsterInfo.specialAttackType = SPECIAL_ATTACK_STEAL;
    actor->monsterInfo.level = 255;
    actor->monsterInfo.specialAttackLevel = 255;
    actor->monsterInfo.attack1DamageDiceRolls = 1;
    actor->monsterInfo.attack1DamageDiceSides = 1;
    actor->monsterInfo.attack1DamageBonus = 0;
    actor->monsterInfo.attack1Type = DAMAGE_PHYSICAL;
    actor->monsterInfo.attack1MissileType = MONSTER_PROJECTILE_NONE;
    actor->monsterInfo.attack2Chance = 0;
    actor->monsterInfo.spell1UseChance = actor->monsterInfo.spell2UseChance = 0;
    actor->monsterInfo.aiType = MONSTER_AI_NORMAL;
    actor->monsterInfo.recoveryTime = 16_ticks;
    actor->hp = actor->monsterInfo.hp = 5;
    actor->monsterInfo.ac = 0;
    actor->monsterInfo.goldDiceRolls = actor->monsterInfo.goldDiceSides = 0;
    actor->monsterInfo.treasureDropChance = 0;
    actor->attributes &= ~ACTOR_HAS_ITEM;
    return actor->id;
}

inline void stealTwo(EngineController &game, int id) {
    for (int frame = 0; frame < 1800 && pActors[id].items[1].itemId == ITEM_NULL; ++frame)
        game.tick();
    ASSERT_NE(pActors[id].items[0].itemId, ITEM_NULL);
    ASSERT_NE(pActors[id].items[1].itemId, ITEM_NULL);
    expectFixtureRecord(pActors[id].items[0]);
    expectFixtureRecord(pActors[id].items[1]);
    EXPECT_EQ(std::ranges::distance(pParty->pCharacters[0].inventory.entries()), 2);
}

inline std::string pickingState(int id) {
    const auto &actor = pActors.at(id);
    const auto pick = engine->PickMouseForTargeting();
    return fmt::format("actor={} state={} hp={} pos={},{},{} radius={} height={} party={},{},{} eye={} yaw={} pitch={} picked={}/{} depth={}",
        id, std::to_underlying(actor.aiState), actor.hp, actor.pos.x, actor.pos.y, actor.pos.z, actor.radius, actor.height,
        pParty->pos.x, pParty->pos.y, pParty->pos.z, pParty->eyeLevel, pParty->_viewYaw, pParty->_viewPitch,
        std::to_underlying(pick.pid.type()), pick.pid.id(), pick.depth);
}

inline void kill(EngineController &game, int id) {
    // Declared combat prerequisite only, after genuine theft. Actual unarmed attack input earns the corpse.
    pParty->pCharacters[0]._stats[ATTRIBUTE_MIGHT] = 255;
    pParty->pCharacters[0]._stats[ATTRIBUTE_ACCURACY] = 255;
    // The saved body is only 150 units away. Its native center is below the restored level camera, so aim downward
    // before asking the ordinary picker for an opaque native billboard pixel. Actor pose and bounds stay unchanged.
    game.goToGame();
    const Vec3f center = pActors[id].pos + Vec3f(0, 0, pActors[id].height / 2);
    const Vec2f delta = center.xy() - pParty->pos.xy();
    const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
    const int pitch = std::clamp<int>(std::lround(std::atan2(center.z - pParty->pos.z - pParty->eyeLevel, delta.length()) *
        180 / std::numbers::pi), -40, 40);
    game.teleportTo(engine->_currentLoadedMapId, pParty->pos, yaw, pitch);
    try {
        game.pointMouseAtActor(id);
    } catch (const Exception &error) {
        throw Exception("Live theft fixture attack pick failed: {} ({})", error.what(), pickingState(id));
    }
    ASSERT_EQ(engine->PickMouseForTargeting().pid, Pid::actor(id));
    for (int frame = 0; frame < 2400 && pActors[id].aiState != Dead; ++frame) {
        if (pParty->hasActiveCharacter() && !pParty->activeCharacter().timeToRecovery)
            game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
    }
    ASSERT_EQ(pActors[id].aiState, Dead);
    ASSERT_LE(pActors[id].hp, 0);
}

inline void fillBag() {
    Item filler;
    for (ItemId id : pItemTable->items.indices())
        if (pItemTable->items[id].type == ITEM_TYPE_REAGENT && pItemTable->itemSizes[id] == Sizei(1, 1)) {
            mm8::setItemIdIntoNull(&filler, id, std::to_underlying(ITEM_IDENTIFIED));
            break;
        }
    ASSERT_NE(filler.itemId, ITEM_NULL);
    auto &bag = pParty->pCharacters[0].inventory;
    while (const auto position = bag.findSpace(filler))
        ASSERT_TRUE(bag.add(*position, filler));
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
}

inline int owned(const MM8ItemRecord &wanted) {
    int result = pParty->pPickedItem.itemId != ITEM_NULL && ore_test::nativeItem(pParty->pPickedItem) == wanted;
    for (const auto &bag : ore_test::ownedItems(*pParty))
        result += std::ranges::count(bag, wanted);
    for (const auto &sprite : pSpriteObjects)
        result += sprite.uObjectDescID && sprite.containing_item.itemId != ITEM_NULL && ore_test::nativeItem(sprite.containing_item) == wanted;
    return result;
}

inline void pointAtEarnedCorpse(EngineController &game, int id) {
    ASSERT_EQ(pActors.at(id).aiState, Dead);
    // Outdoor corpse knockback decays in ordinary physics. Observe three stable frames instead of pinning its pose.
    int stable = 0;
    for (int frame = 0; frame < 120 && stable < 3; ++frame) {
        const Vec3f before = pActors[id].pos;
        game.tick();
        ASSERT_EQ(pActors[id].aiState, Dead);
        stable = pActors[id].velocity.xy().lengthSqr() == 0 && (pActors[id].pos - before).lengthSqr() < 0.0001f ? stable + 1 : 0;
    }
    ASSERT_EQ(stable, 3) << pickingState(id);
    gameTimer->setPaused(true); // Pause only after native motion settles, before camera/picker setup can advance it.
    Vec3f target = pActors[id].pos + Vec3f(0, 0, pActors[id].height / 8);
    const Vec3f stand = pActors[id].pos - Vec3f(300, 0, 0);
    const int pitch = std::clamp<int>(std::lround(std::atan2(target.z - stand.z - pParty->eyeLevel, 300) *
        180 / std::numbers::pi), -40, 40);
    game.teleportTo(engine->_currentLoadedMapId, stand, 0, pitch);
    // A collapsed human's opaque pixels need not intersect the generic standing-height/2 picker's narrow cross.
    // Sample the actual projected lower-body area, accepting only the real native sprite PID within interaction depth.
    const Pointi center = pCamera3D->Project(pCamera3D->ViewTransform(&target)).toInt();
    const int depth = engine->config->gameplay.MouseInteractionDepth.value();
    for (int radius = 0; radius <= 128; radius += 4) {
        for (int offset = -radius; offset <= radius; offset += 4) {
            for (Pointi point : {center + Pointi(offset, radius), center + Pointi(offset, -radius),
                                 center + Pointi(radius, offset), center + Pointi(-radius, offset)}) {
                if (!pViewport.contains(point))
                    continue;
                const auto pick = engine->PickMouse(depth, point.x, point.y, &vis_anything_filter, &vis_face_filter);
                if (pick.pid != Pid::actor(id) || pick.depth >= depth)
                    continue;
                game.moveMouse(point);
                game.tick();
                const auto actual = engine->PickMouseForTargeting();
                if (actual.pid == Pid::actor(id) && actual.depth < depth)
                    return;
            }
        }
    }
    throw Exception("Earned theft corpse has no reachable opaque pick near projected lower body {},{} ({})",
        center.x, center.y, pickingState(id));
}

inline void take(EngineController &game, int id) {
    game.goToGame();
    const bool paused = gameTimer->isPaused();
    MM_AT_SCOPE_EXIT(gameTimer->setPaused(paused));
    gameTimer->setPaused(false);
    ASSERT_NO_FATAL_FAILURE(pointAtEarnedCorpse(game, id));
    auto *random = application->component<EngineRandomComponent>();
    random->setType(RANDOM_ENGINE_SEQUENTIAL);
    random->restoreGameplayState({RANDOM_ENGINE_SEQUENTIAL, {}, 97});
    // Independent oracle: one failed drop-chance draw98; cursor/drop creation uses no gameplay RNG.
    // Only the native-off itemFound path draws99 for corpse retention. Keep this real endpoint for file capture.
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(2);
    ASSERT_FALSE(monsterLootPopupOpen()); // Stolen physical slots retain their ordinary path with Fortune enabled too.
}

inline MM8StagedSession staged(std::string_view file) {
    return MM8StagedSession(ufs->read(fmt::format("saves/{}", file)), engine->_mm8SessionResources->view());
}

inline int fixtureThief() {
    ASSERT_GT(pActors.size(), 1);
    const int id = pActors.size() - 1;
    for (int i = 0; i < id; ++i)
        EXPECT_EQ(pActors[i].aiState, Removed);
    EXPECT_EQ(pActors[id].monsterInfo.id, theftFixtureBody);
    EXPECT_EQ(pActors[id].monsterInfo.specialAttackType, SPECIAL_ATTACK_STEAL);
    return id;
}

inline void quicksave(EngineController &game) {
    ASSERT_FALSE(engine->config->debug.NoActors.value());
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    for (int frame = 0; frame < 32 && !ufs->exists("saves/quicksave0.mm8"); ++frame)
        game.tick();
    ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
}

} // namespace stolen_test
