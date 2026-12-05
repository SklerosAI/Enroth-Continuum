#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <numbers>
#include <span>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8FirstMapGreetingTestHelpers.h"

#include "Application/GameConfig.h"

#include "Engine/AttackList.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/Camera.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Random/Random.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/Timer.h"

#include "GUI/GUIWindow.h"

#include "Library/Platform/Application/PlatformApplication.h"

#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"

#include "OffscreenCaptureForTest.h"
#include "MM8CannonTestHelpers.h"

static void expectNativeCannonPacket(size_t index, Vec3f source) {
    const auto &object = pSpriteObjects.at(index);
    EXPECT_EQ(object.uSpellID, SPELL_MM8_CANNONBALL);
    EXPECT_FALSE(object.mm8OpaqueSpellId);
    EXPECT_EQ(object.spriteId, static_cast<SpriteId>(560));
    EXPECT_EQ(object.initialPosition, source);
    EXPECT_EQ(object.spell_caster_pid, Pid::sprite(1000));
    EXPECT_EQ(object.spell_target_pid, Pid());
    EXPECT_EQ(object.spell_level, 1);
    EXPECT_EQ(object.spell_skill, MASTERY_EXPERT); // Native raw1 has already been incremented by the EVT decoder.
    EXPECT_TRUE(object.uAttributes & SPRITE_IGNORE_RANGE);
    EXPECT_EQ(object.containing_item.itemId, ITEM_NULL);
    const auto first = std::ranges::find(pObjectTable->pObjects, static_cast<SpriteId>(560), &ObjectData::uObjectID);
    ASSERT_NE(first, pObjectTable->pObjects.end());
    EXPECT_EQ(object.uObjectDescID, first - pObjectTable->pObjects.begin());
    EXPECT_EQ(first->uSpeed, 4000);
    EXPECT_EQ(first->uRadius, 16);
    EXPECT_EQ(first->uHeight, 16);
    EXPECT_EQ(first->uLifetime, 768_ticks);
    EXPECT_FALSE(first->uFlags & OBJECT_DESC_NO_GRAVITY);
    EXPECT_TRUE(first->uFlags & OBJECT_DESC_INTERACTABLE);
    EXPECT_EQ(pObjectTable->ObjectIDByItemID(static_cast<SpriteId>(561)), 0u);
}

GAME_TEST(MM8Cannons, ActualFiveAuthoredFacesLaunchSeparateMuzzleAndSingleCannonball) {
    createNativeCannonHero(game);
    pParty->_questBits.set(static_cast<QuestBit>(6)); // Disable the independent crew timer while testing clicks.
    for (size_t cannon = 0; cannon < nativeCannons.size(); ++cannon) {
        SCOPED_TRACE(cannon);
        const size_t index = clickNativeCannonFace(game, cannon);
        expectNativeCannonPacket(index, nativeCannons[cannon].source);
        EXPECT_EQ(std::ranges::count_if(liveCannonObjects(), [&](size_t i) {
            return pSpriteObjects[i].initialPosition == nativeCannons[cannon].source;
        }), 1);
        const auto &muzzle = engine->_localEventMap.instruction(nativeCannons[cannon].event, 0).data.spell_descr;
        const Vec3f muzzleSource(muzzle.fromx, muzzle.fromy, muzzle.fromz);
        EXPECT_EQ(std::ranges::count_if(pSpriteObjects, [&](const SpriteObject &object) {
            return object.uObjectDescID && object.uSpellID == SPELL_FIRE_FIREBALL &&
                object.initialPosition == muzzleSource;
        }), 1);
        EXPECT_EQ(current_screen_type, SCREEN_GAME);
    }
}

GAME_TEST(MM8Cannons, OriginalEventLaunchConsumesNoGameplayRngAndKeepsExactPacketVelocity) {
    createNativeCannonHero(game);
    pParty->_questBits.set(static_cast<QuestBit>(6));
    game.runGameRoutine([&] {
        // Original program dispatch isolates launch from later AI/physics draws; actual mouse input is tested above.
        const auto random = application->component<EngineRandomComponent>();
        const auto before = random->captureGameplayState();
        runEvent(EvtContext(EVT_SOURCE_MAP, 457));
        EXPECT_EQ(random->captureGameplayState(), before);
        const auto balls = liveCannonObjects();
        ASSERT_EQ(balls.size(), 1u);
        expectNativeCannonPacket(balls.front(), nativeCannons[1].source);
        const auto &ball = pSpriteObjects[balls.front()];
        EXPECT_EQ(ball.vPosition, nativeCannons[1].source);
        EXPECT_NEAR(ball.vVelocity.length(), 4000.0f, 0.1f);
        EXPECT_NEAR(ball.vVelocity.x, 0.0f, 0.1f);
        EXPECT_LT(ball.vVelocity.y, -3999.0f);
        EXPECT_NEAR(ball.vVelocity.z, 0.0f, 0.1f);
        EXPECT_EQ(static_cast<unsigned char>(ball.field_60_distance_related_prolly_lod), 190); // Native low byte of4542.
    });
}

GAME_TEST(MM8Cannons, OriginalPeriodicTimerRechecksQuestAndEachNamedCrewGate) {
    createNativeCannonHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    ASSERT_EQ(engine->_localEventMap.instruction(460, 0).opcode, EVENT_OnTimer);
    const auto crew8 = std::ranges::find(pActors, 8, &Actor::uniqueNameIndex);
    const auto crew9 = std::ranges::find(pActors, 9, &Actor::uniqueNameIndex);
    ASSERT_NE(crew8, pActors.end());
    ASSERT_NE(crew9, pActors.end());
    const int crew8Id = crew8->id, crew9Id = crew9->id;
    struct Scenario { bool disabled; AIState first; AIState second; size_t count; };
    for (const auto scenario : std::array{
            Scenario{false, Standing, Standing, 2}, Scenario{true, Standing, Standing, 0},
            Scenario{false, Dead, Standing, 1}, Scenario{false, Standing, Disabled, 1}, Scenario{false, Dead, Disabled, 0}}) {
        game.runGameRoutine([&] {
            for (size_t object : liveCannonObjects())
                SpriteObject::Remove(object);
            pActors[crew8Id].aiState = scenario.first;
            pActors[crew9Id].aiState = scenario.second;
            pParty->_questBits.set(static_cast<QuestBit>(6), scenario.disabled);
            pParty->playing_time += Duration::fromSeconds(901); // Clock fixture; dispatch uses the native registered timer.
            gameTimer->setPaused(false);
            onTimer();
            const auto balls = liveCannonObjects();
            EXPECT_EQ(balls.size(), scenario.count);
            for (size_t object : balls) {
                const Vec3f source = pSpriteObjects[object].initialPosition;
                EXPECT_TRUE(source == nativeCannons[0].source || source == nativeCannons[3].source);
                if (source == nativeCannons[0].source)
                    EXPECT_EQ(scenario.first, Standing);
                if (source == nativeCannons[3].source)
                    EXPECT_EQ(scenario.second, Standing);
                expectNativeCannonPacket(object, source);
            }
        });
    }
}

GAME_TEST(MM8Cannons, ActualClickedBallMovesUnderGravityBeforeItsWorldLifecycleEnds) {
    createNativeCannonHero(game);
    const bool noDamage = engine->config->debug.NoDamage.value();
    ScopeGuard restore([&] { engine->config->debug.NoDamage.setValue(noDamage); });
    engine->config->debug.NoDamage.setValue(true); // Physics-only control; actual damage is enabled in the cases below.
    pParty->_questBits.set(static_cast<QuestBit>(6));
    const size_t index = clickNativeCannonFace(game, 1);
    const auto initial = pSpriteObjects.at(index);
    bool moved = false, fell = false;
    for (int frame = 0; frame < 600; ++frame) {
        game.tick();
        const auto &ball = pSpriteObjects.at(index);
        if (!ball.uObjectDescID || ball.uSpellID != SPELL_MM8_CANNONBALL || ball.spriteId != static_cast<SpriteId>(560)) {
            EXPECT_TRUE(moved);
            EXPECT_TRUE(fell);
            return;
        }
        moved |= (ball.vPosition - initial.vPosition).length() > 64;
        fell |= ball.vVelocity.z < initial.vVelocity.z && ball.vPosition.z < initial.vPosition.z;
    }
    FAIL() << "Clicked cannonball did not finish its actual world collision/lifetime within the bounded flight";
}

GAME_TEST(MM8Cannons, ActualClickedBallReachesEligibleImpactWithControlledPartyInterception) {
    createNativeCannonHero(game);
    const bool noDamage = engine->config->debug.NoDamage.value();
    ScopeGuard restore([&] { engine->config->debug.NoDamage.setValue(noDamage); });
    engine->config->debug.NoDamage.setValue(true);
    pParty->_questBits.set(static_cast<QuestBit>(6));
    const size_t index = clickNativeCannonFace(game, 1);
    const auto launched = pSpriteObjects.at(index);
    ASSERT_EQ(launched.spriteId, static_cast<SpriteId>(560));
    ASSERT_GT(launched.vVelocity.xy().length(), 0);
    const Vec2f direction = launched.vVelocity.xy() / launched.vVelocity.xy().length();
    Vec3f intercept = launched.vPosition + Vec3f(direction.x * 600, direction.y * 600, 0);
    intercept.z = 544;
    // Controlled Party placement after genuine face input. The ball, world geometry, descriptor, actors and EVT
    // remain untouched. This is real physics/contact evidence, not a claim about ordinary walking combat.
    auto soundTape = tapes.sounds();
    test.startTaping();
    game.teleportTo(engine->_currentLoadedMapId, intercept, 90);
    bool impacted = false;
    for (int frame = 0; frame < 30; ++frame) {
        const auto &ball = pSpriteObjects.at(index);
        if (!ball.uObjectDescID || ball.spriteId != static_cast<SpriteId>(560)) {
            EXPECT_EQ(ball.uSpellID, SPELL_MM8_CANNONBALL);
            EXPECT_EQ(ball.spriteId, static_cast<SpriteId>(561)); // Water/lifetime-only removal would retain560.
            EXPECT_EQ(ball.uObjectDescID, 0);
            EXPECT_GT((ball.vPosition - launched.vPosition).length(), 64);
            EXPECT_LT((ball.vPosition - (pParty->pos + Vec3f(0, 0, pParty->height / 2))).length(), 200);
            impacted = true;
            break;
        }
        game.tick();
    }
    test.stopTaping();
    ASSERT_TRUE(impacted) << "Actual native cannon flight did not reach the controlled Party interception";
    EXPECT_CONTAINS(soundTape.flatten(), static_cast<SoundId>(4));
    EXPECT_TRUE(attackList.empty()); // The normal world frame consumed the deferred damage queue.
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
}

GAME_TEST(MM8Cannons, ForcedImpactPinsRemovedSourceUntilItsDeferredPartyAndActorDamageCompletes) {
    createNativeCannonHero(game);
    const bool noDamage = engine->config->debug.NoDamage.value();
    ScopeGuard restore([&] { engine->config->debug.NoDamage.setValue(noDamage); });
    engine->config->debug.NoDamage.setValue(false);
    pParty->_questBits.set(static_cast<QuestBit>(6));
    // Controlled collision/damage fixture, not evidence of ballistic flight or an authored actor encounter.
    // Retire unrelated targets so the exact AoE draw sequence has one occupied hero and one eligible actor.
    for (auto &actor : pActors)
        actor.aiState = Removed;
    game.teleportTo(engine->_currentLoadedMapId, Vec3f(8704, 3300, 544), 0);
    const int near = game.spawnMonster(pParty->pos + Vec3f(200, 0, 0), static_cast<MonsterId>(4), SPAWN_DUMMY | SPAWN_FRIENDLY)->id;
    const int far = game.spawnMonster(pParty->pos + Vec3f(700, 0, 0), static_cast<MonsterId>(4), SPAWN_DUMMY | SPAWN_FRIENDLY)->id;
    auto &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    hero.conditions.resetAll();
    hero.pCharacterBuffs.fill(SpellBuff{});
    hero.mm8CharacterBuffs.fill(SpellBuff{});
    hero._stats[ATTRIBUTE_LUCK] = 13;
    hero._statBonuses[ATTRIBUTE_LUCK] = 0;
    hero.sResFireBase = hero.sResFireBonus = 0;
    hero.health = 500;
    for (int actor : {near, far}) {
        pActors[actor].hp = 500;
        pActors[actor].monsterInfo.hp = 500;
        pActors[actor].monsterInfo.resFire = 0;
        pActors[actor].monsterInfo.resPhysical = 200; // A physical/Bow alias would incorrectly be immune.
        pActors[actor].buffs.fill(SpellBuff{});
        pActors[actor].mm8Buffs.fill(SpellBuff{});
    }
    ASSERT_EQ(hero.GetActualLuck(), 13);
    ASSERT_EQ(hero.GetActualResistance(ATTRIBUTE_RESIST_FIRE), 0);
    game.runGameRoutine([&] {
        attackList.clear();
        runEvent(EvtContext(EVT_SOURCE_MAP, 457)); // Original native launch creates the packet used by this forced seam.
        const auto balls = liveCannonObjects();
        ASSERT_EQ(balls.size(), 1u);
        const size_t index = balls.front();
        const SpriteObject original = pSpriteObjects[index];
        EXPECT_TRUE(processSpellImpact(index, Pid::actor(near)));
        EXPECT_TRUE(attackList.empty());
        EXPECT_EQ(pSpriteObjects[index].spriteId, original.spriteId);
        EXPECT_EQ(pSpriteObjects[index].vVelocity, original.vVelocity);
        EXPECT_EQ(pActors[near].hp, 500); // Direct actor contact passes without a direct hit or dice roll.
        pSpriteObjects[index].vPosition = pParty->pos + Vec3f(0, 0, pParty->height / 2);
        EXPECT_FALSE(processSpellImpact(index, Pid::face(pOutdoor->pBModels.at(89).faces.at(6))));
        ASSERT_EQ(attackList.size(), 1u);
        EXPECT_EQ(attackList.front().pid, Pid::sprite(index));
        EXPECT_EQ(attackList.front().attackRange, 512);
        EXPECT_FALSE(attackList.front().isMelee);
        EXPECT_EQ(pSpriteObjects[index].uObjectDescID, 0); // Selected native data has no561 impact descriptor.
        EXPECT_EQ(pSpriteObjects[index].vVelocity, Vec3f());
        EXPECT_EQ(pSpriteObjects[index].timeSinceCreated, 0_ticks);
        EXPECT_FALSE(processSpellImpact(index, Pid::face(pOutdoor->pBModels.at(89).faces.at(6))));
        EXPECT_EQ(attackList.size(), 1u); // Repeated contact on a removed561 cannot enqueue its explosion twice.

        SpriteObject replacement = original;
        replacement.spriteId = SPRITE_SPELL_FIRE_FIRE_BOLT;
        replacement.uObjectDescID = pObjectTable->ObjectIDByItemID(replacement.spriteId);
        replacement.uSpellID = SPELL_FIRE_FIRE_BOLT;
        replacement.spell_level = 90;
        const int other = replacement.Create(0, 0, 0, 0);
        ASSERT_GE(other, 0);
        EXPECT_NE(other, index); // A descriptor-zero source is still pinned by its pending AoE packet.
        EXPECT_EQ(pSpriteObjects[index].uSpellID, SPELL_MM8_CANNONBALL);
        EXPECT_EQ(pSpriteObjects[index].spell_level, 1);
        EXPECT_EQ(pSpriteObjects[index].spell_skill, MASTERY_EXPERT);
        const auto random = application->component<EngineRandomComponent>();
        const auto before = random->captureGameplayState();
        const int partyDamage = grng->random(6) + 1;
        const int actorDamage = grng->random(6) + 1;
        (void)grng->random(30); // Zero actor resistance still makes one successful native resistance draw.
        const auto after = random->captureGameplayState();
        random->restoreGameplayState(before);
        evaluateAoeDamage();
        EXPECT_TRUE(attackList.empty());
        EXPECT_EQ(hero.health, 500 - partyDamage);
        EXPECT_EQ(pActors[near].hp, 500 - actorDamage);
        EXPECT_EQ(pActors[far].hp, 500); // Outside512 plus the actor's own radius.
        EXPECT_EQ(random->captureGameplayState(), after);
        EXPECT_EQ(replacement.Create(0, 0, 0, 0), index); // Queue clear releases the otherwise free source slot.
    });
}

GAME_TEST(MM8Cannons, ExplicitPartyTargetUsesCannonDiceAndFireResistanceWithoutATargetSelectionDraw) {
    createNativeCannonHero(game);
    const bool noDamage = engine->config->debug.NoDamage.value();
    ScopeGuard restore([&] { engine->config->debug.NoDamage.setValue(noDamage); });
    engine->config->debug.NoDamage.setValue(false);
    pParty->_questBits.set(static_cast<QuestBit>(6));
    auto &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    hero.conditions.resetAll();
    hero.pCharacterBuffs.fill(SpellBuff{});
    hero.mm8CharacterBuffs.fill(SpellBuff{});
    hero._stats[ATTRIBUTE_LUCK] = 13;
    hero._statBonuses[ATTRIBUTE_LUCK] = 0;
    hero.sResFireBonus = 0;
    game.runGameRoutine([&] {
        runEvent(EvtContext(EVT_SOURCE_MAP, 457));
        const auto balls = liveCannonObjects();
        ASSERT_EQ(balls.size(), 1u);
        for (int resistance : {0, 60}) {
            SCOPED_TRACE(resistance);
            hero.sResFireBase = resistance;
            hero.health = 500;
            ASSERT_EQ(hero.GetActualResistance(ATTRIBUTE_RESIST_FIRE), resistance);
            ASSERT_EQ(hero.GetActualLuck(), 13);
            const auto random = application->component<EngineRandomComponent>();
            const auto before = random->captureGameplayState();
            int damage = grng->random(6) + 1;
            if (resistance) {
                for (int attempt = 0; attempt < 4; ++attempt) {
                    if (grng->random(resistance + 30) < 30)
                        break;
                    damage /= 2;
                }
            }
            const auto after = random->captureGameplayState();
            random->restoreGameplayState(before);
            DamageCharacterFromMonster(Pid::sprite(balls.front()), ABILITY_ATTACK1, 0);
            EXPECT_EQ(hero.health, 500 - damage);
            EXPECT_EQ(random->captureGameplayState(), after);
        }
    });
}

GAME_TEST(MM8Cannons, DISABLED_ActualNativeCannonInFlightCapture) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *path = std::getenv("MM8_OFFSCREEN_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));
    createNativeCannonHero(game);
    const bool noDamage = engine->config->debug.NoDamage.value();
    ScopeGuard restore([&] { engine->config->debug.NoDamage.setValue(noDamage); });
    engine->config->debug.NoDamage.setValue(true); // Capture the actual flight without a death-menu interruption.
    pParty->_questBits.set(static_cast<QuestBit>(6));
    const size_t index = clickNativeCannonFace(game, 1);
    game.tick(); // One additional actual flight frame; subsequent capture-only positioning advances no physics.
    ASSERT_LT(index, pSpriteObjects.size());
    ASSERT_NE(pSpriteObjects[index].uObjectDescID, 0);
    ASSERT_EQ(pSpriteObjects[index].uSpellID, SPELL_MM8_CANNONBALL);
    const SpriteObject flight = pSpriteObjects[index];
    ASSERT_GT(flight.vVelocity.xy().length(), 0);
    const Vec2f direction = flight.vVelocity.xy() / flight.vVelocity.xy().length();
    const Vec3f target = (flight.initialPosition + flight.vPosition) / 2.0f + Vec3f(0, 0, 8);
    const Vec3f eye = target + Vec3f(-direction.y * 800, direction.x * 800, 200);
    const Vec3f previousPosition = pParty->pos;
    const int previousYaw = pParty->_viewYaw, previousPitch = pParty->_viewPitch;
    ScopeGuard restoreView([&] {
        pParty->pos = previousPosition;
        pParty->_viewYaw = previousYaw;
        pParty->_viewPitch = previousPitch;
    });
    // Camera fixture only: an elevated side view keeps the real ball and its barrel in view, away from the crew
    // standing at the breech. No world tick, ball movement, actor/geometry/script edit or synthetic projectile.
    pParty->pos = eye - Vec3f(0, 0, pParty->eyeLevel);
    const Vec3f aim = target - eye;
    pParty->_viewYaw = std::lround(std::atan2(aim.y, aim.x) * 1024 / std::numbers::pi);
    pParty->_viewPitch = std::lround(std::atan2(aim.z, aim.xy().length()) * 1024 / std::numbers::pi);
    const auto frame = drawOffscreenGameFrame(game, true); // This actual render establishes the camera matrices.
    const Vec3f ballCenter = flight.vPosition + Vec3f(0, 0, pObjectTable->pObjects[flight.uObjectDescID].uHeight / 2);
    Vec3f view;
    ASSERT_TRUE(pCamera3D->ViewClip(ballCenter, &view));
    const Vec2f projected = pCamera3D->Project(view);
    EXPECT_GT(projected.x, pViewport.x + 24);
    EXPECT_LT(projected.x, pViewport.x + pViewport.w - 24);
    EXPECT_GT(projected.y, pViewport.y + 24);
    EXPECT_LT(projected.y, pViewport.y + pViewport.h - 24);
    const auto billboards = std::span(pBillboardRenderList).first(uNumBillboardsToDraw);
    const auto emitted = std::ranges::find(billboards, Pid::sprite(index), &RenderBillboard::object_pid);
    ASSERT_NE(emitted, billboards.end()); // The real ball reached the render list, not merely a mathematically valid view.
    EXPECT_NE(emitted->sprite, nullptr);
    EXPECT_EQ(pSpriteObjects[index].vPosition, flight.vPosition);
    EXPECT_EQ(pSpriteObjects[index].vVelocity, flight.vVelocity);
    EXPECT_EQ(pSpriteObjects[index].timeSinceCreated, flight.timeSinceCreated);
    writeOffscreenCapture(path, frame);
    EXPECT_FALSE(window->isVisible());
    EXPECT_FALSE(window->grabsMouse());
}
