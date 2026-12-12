#include <array>
#include <cstdlib>
#include <functional>
#include <string>

#include "Testing/Game/GameTest.h"
#include "MM8ReadyPortalTestHelpers.h"
#include "OffscreenCaptureForTest.h"
#include "Engine/Objects/SpriteObject.h"

namespace rt = ready_portal_test;
namespace {
struct Case { SpellId spell; bool second; const char *name; };
constexpr Case fireSpike = {SPELL_FIRE_FIRE_SPIKE, false, "fire-spike"};
constexpr Case deadlySwarm = {SPELL_EARTH_DEADLY_SWARM, true, "deadly-swarm"};
constexpr Case flyingFist = {SPELL_BODY_FLYING_FIST, false, "flying-fist"};
constexpr std::array cases = {fireSpike, deadlySwarm, flyingFist};
constexpr MonsterId planeGuardian = static_cast<MonsterId>(145); // Existing independently verified MM8 guardian fixture.
bool winding(AIState state, bool second) { return state == (second ? AttackingRanged4 : AttackingRanged3); }
void scene(EngineController &game, const Case &sample, bool fixed, const std::function<void()> &capture = {}, Duration *preparedRecovery = nullptr) {
    ASSERT_NO_FATAL_FAILURE(rt::create(game));
    engine->config->gameplay.FixMM8AdditionalMonsterProjectiles.setValue(fixed);
    // Capture-only downward view puts the small native bouncing Fire Spike above the foreground HUD.
    // Its actor, party position, casting direction, velocity and regular impact witness remain unchanged.
    const int pitch = capture && sample.spell == SPELL_FIRE_FIRE_SPIKE ? -15 : 0;
    game.teleportTo(pMapTable->GetMapInfo("pbp.odm"), Vec3f(13858, -19595, 1), 90, pitch); // Known open native site, not campaign access.
    for (Actor &actor : pActors) actor.aiState = Removed;
    auto &hero = pParty->pCharacters[0];
    hero.uLevel = 50; // Declared legal survival reserve; actual spell damage remains enabled.
    hero.health = hero.GetMaxHealth();
    engine->config->debug.NoDamage.setValue(false);
    const int health = hero.health;
    const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    const int caster = game.spawnMonster(pParty->pos + ahead * 1000, planeGuardian, SPAWN_STATIONARY)->id;
    auto &info = pActors[caster].monsterInfo;
    // Explicit supported spell-slot fixture. No original MM8 monster row naturally offers these three spells.
    info.spell1Id = sample.second ? SPELL_NONE : sample.spell;
    info.spell2Id = sample.second ? sample.spell : SPELL_NONE;
    info.spell1UseChance = sample.second ? 0 : 100;
    info.spell2UseChance = sample.second ? 100 : 0;
    info.spell1SkillMastery = info.spell2SkillMastery = CombinedSkillValue(10, MASTERY_MASTER);
    info.attack1DamageDiceRolls = info.attack1DamageDiceSides = info.attack1DamageBonus = 0;
    const auto items = ore_test::ownedItems(*pParty);
    const int gold = pParty->GetGold(), mana = hero.mana;
    bool woundUp = false, completed = false, launched = false, captured = false;
    Duration recoveryAtWindup;
    for (int frame = 0; frame < 1200; ++frame) {
        game.tick(); // Real AI preparation, animation completion, projectile physics and impact; never AI_SpellAttack injection.
        const auto &actor = pActors[caster];
        if (winding(actor.aiState, sample.second)) {
            if (!woundUp) recoveryAtWindup = actor.monsterInfo.recoveryTime;
            woundUp = true;
        } else if (woundUp) {
            completed = true;
        }
        for (const auto &sprite : pSpriteObjects) {
            if (sprite.spell_caster_pid != Pid(OBJECT_Actor, caster) || sprite.uSpellID != sample.spell) continue;
            launched = true;
            EXPECT_EQ(sprite.spell_level, 10);
            EXPECT_EQ(sprite.spellCasterAbility, sample.second ? ABILITY_SPELL2 : ABILITY_SPELL1);
            EXPECT_EQ(sprite.spell_skill, MASTERY_NONE); // Literal shared native/GF projectile producer metadata.
            // Native Fire Spike is visible, but its initial caster-half-height origin is inside the guardian's
            // billboard. Wait for real flight/bounce to separate it, before it passes beneath first-person feet.
            const bool separatedFireSpike = sample.spell != SPELL_FIRE_FIRE_SPIKE ||
                (sprite.spriteId == SPRITE_SPELL_FIRE_FIRE_SPIKE && sprite.timeSinceCreated > 0_ticks &&
                 (sprite.vPosition - sprite.initialPosition).xy().length() >= 350 &&
                 (sprite.vPosition - pParty->pos).xy().length() >= 250);
            if (capture && !captured && sprite.uObjectDescID && separatedFireSpike) {
                capture();
                captured = true;
            }
        }
        if (completed && (!fixed || hero.health < health)) break;
    }
    EXPECT_TRUE(woundUp);
    EXPECT_TRUE(completed);
    EXPECT_GT(recoveryAtWindup, 0_ticks); // The unchanged caller owns action/recovery in both modes; no new numerical cooldown invented.
    if (preparedRecovery) *preparedRecovery = recoveryAtWindup;
    EXPECT_EQ(launched, fixed);
    if (fixed) EXPECT_LT(hero.health, health);
    else EXPECT_EQ(hero.health, health); // Native bare return: no spell effect; its already-started windup is not refunded.
    if (capture) EXPECT_TRUE(captured);
    EXPECT_EQ(hero.mana, mana);
    EXPECT_EQ(pParty->GetGold(), gold);
    EXPECT_EQ(ore_test::ownedItems(*pParty), items);
    EXPECT_EQ(pActors[caster].monsterInfo.spell1SkillMastery, CombinedSkillValue(10, MASTERY_MASTER));
    EXPECT_EQ(pActors[caster].monsterInfo.spell2SkillMastery, CombinedSkillValue(10, MASTERY_MASTER));
}
} // namespace

GAME_TEST(MM8MonsterProjectiles, ThreeExplicitSpellSourcesCompleteActualAIWindupAndImpactWhileNativeOffReturnsWithoutEffect) {
    const bool old = engine->config->gameplay.FixMM8AdditionalMonsterProjectiles.value();
    const bool damage = engine->config->debug.NoDamage.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8AdditionalMonsterProjectiles.setValue(old);
        engine->config->debug.NoDamage.setValue(damage));
    for (const auto &sample : cases) {
        std::array<Duration, 2> prepared;
        for (bool fixed : {false, true}) {
            SCOPED_TRACE(sample.name);
            SCOPED_TRACE(fixed);
            test.prepareForNextTest();
            ASSERT_NO_FATAL_FAILURE(scene(game, sample, fixed, {}, &prepared[fixed]));
        }
        EXPECT_EQ(prepared[0], prepared[1]); // The policy changes the effect, never the existing caller's prepared action cost.
    }
}

GAME_TEST(MM8MonsterProjectiles, DISABLED_ProjectileCapture) {
    const char *capture = std::getenv("ENROTH_MM8_MONSTER_PROJECTILE_CAPTURE");
    ASSERT_NE(capture, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(capture));
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    ASSERT_FALSE(application->window()->isVisible());
    const bool old = engine->config->gameplay.FixMM8AdditionalMonsterProjectiles.value();
    const bool damage = engine->config->debug.NoDamage.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8AdditionalMonsterProjectiles.setValue(old);
        engine->config->debug.NoDamage.setValue(damage));
    for (const auto &sample : cases) {
        SCOPED_TRACE(sample.name);
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(scene(game, sample, true, [&] {
            const auto frame = drawOffscreenGameFrame(game, true);
            EXPECT_EQ(frame.size(), Sizei(640, 480));
            const Path path = Path(capture).parent() / (std::string(Path(capture).stem()) + "-" + sample.name + ".png");
            ASSERT_TRUE(isOffscreenCapturePath(path.str().c_str()));
            writeOffscreenCapture(path.str().c_str(), frame);
        }));
    }
}
