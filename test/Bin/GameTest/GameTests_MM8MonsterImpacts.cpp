#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Application/GameConfig.h"
#include "Engine/Engine.h"
#include "Engine/Graphics/ParticleEngine.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/MM8/MM8WorldSource.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Objects/SpriteEnumFunctions.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Random/Random.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"
#include "GUI/UI/UIGame.h"
#include "Utility/Math/TrigLut.h"
#include "Utility/ScopedRollback.h"

namespace {
constexpr int initialHealth = 10000;
constexpr int spraySpan = TrigTableLookup::uIntegerPi / 3;
constexpr MonsterId rat = static_cast<MonsterId>(40); // Native Bestial Animalist: Rat Form A, height/radius60.
constexpr MonsterId tallControl = static_cast<MonsterId>(128); // Native Fire Lizard, height160.
constexpr MonsterId casterModel = static_cast<MonsterId>(12); // Native Regnan Brigadier; supplied spell choices below.

Vec3f ahead(float distance) {
    return pParty->pos + Vec3f(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0) * distance;
}

void prepare(EngineController &game, const std::vector<size_t> &occupied) {
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    // A known native outdoor arrival supplies the real floor. Suppress authored encounters only during map setup.
    engine->config->debug.NoActors.setValue(true);
    game.teleportTo(pMapTable->GetMapInfo("pbp.odm"), Vec3f(13858, -19595, 1), 90);
    engine->config->debug.NoActors.setValue(false);
    engine->config->debug.NoDamage.setValue(false);
    ASSERT_FALSE(engine->config->debug.AllMagic.value());
    ASSERT_GE(pParty->pCharacters.rosterSize(), 50u);
    // Declared survivable native-compatible bodies, not a recruitment or natural progression claim. Remove all
    // mitigation, regeneration and preexisting spells so a single real AI effect has an independently bounded delta.
    for (Character &body : pParty->pCharacters.roster()) {
        body.classType = CLASS_MM8_KNIGHT;
        body.mm8ClassForm.reset();
        body.inventory.clear();
        body.conditions.resetAll();
        body.pCharacterBuffs.fill(SpellBuff{});
        body.mm8CharacterBuffs.fill(SpellBuff{});
        for (Attribute stat : allStatAttributes()) {
            body._stats[stat] = 13;
            body._statBonuses[stat] = 0;
        }
        // Luck participates in every incoming-damage resistance roll, including Physical. Declare a nonpositive
        // bonus independently of the cleared resistance words. Native Knights retain +5 Spirit resistance, so
        // Luck1's -6 offsets that class bonus and keeps these projectile/ownership cases unmitigated.
        body._stats[ATTRIBUTE_LUCK] = 1;
        body.sResFireBase = body.sResFireBonus = 0;
        body.sResAirBase = body.sResAirBonus = 0;
        body.sResWaterBase = body.sResWaterBonus = 0;
        body.sResEarthBase = body.sResEarthBonus = 0;
        body.sResSpiritBase = body.sResSpiritBonus = 0;
        body.sResMindBase = body.sResMindBonus = 0;
        body.sResBodyBase = body.sResBodyBonus = 0;
        body.sResLightBase = body.sResLightBonus = 0;
        body.sResDarkBase = body.sResDarkBonus = 0;
        body.sResPhysicalBase = body.sResPhysicalBonus = 0;
        body.sResMagicBase = body.sResMagicBonus = 0;
        body.uBirthYear = 1160;
        body.sAgeModifier = 0;
        body.setSkillValue(SKILL_REGENERATION, CombinedSkillValue::none());
        body.health = initialHealth;
        body.mana = 17;
        body.timeToRecovery = 0_ticks;
    }
    pParty->pPartyBuffs.fill(SpellBuff{});
    pParty->pCharacters.setActiveRosterIds(occupied); // Explicit noncontiguous occupancy prerequisite.
    pParty->setActiveCharacterIndex(0);
    for (size_t slot = 0; slot < occupied.size(); ++slot)
        GameUI_ReloadPlayerPortraits(slot, pParty->pCharacters[slot].uCurrentFace);
    game.tick(2);
    for (const Character &body : pParty->pCharacters.roster()) {
        ASSERT_EQ(body.health, initialHealth);
        ASSERT_EQ(body.GetActualLuck(), 1);
        ASSERT_EQ(body.GetParameterBonus(body.GetActualLuck()), -6);
        for (Attribute resistance : {ATTRIBUTE_RESIST_FIRE, ATTRIBUTE_RESIST_AIR, ATTRIBUTE_RESIST_WATER,
                                     ATTRIBUTE_RESIST_EARTH, ATTRIBUTE_RESIST_SPIRIT, ATTRIBUTE_RESIST_MIND, ATTRIBUTE_RESIST_BODY}) {
            ASSERT_EQ(body.GetActualResistance(resistance), resistance == ATTRIBUTE_RESIST_SPIRIT ? 5 : 0);
            ASSERT_LE(body.GetParameterBonus(body.GetActualLuck()) + body.GetActualResistance(resistance), 0);
        }
    }
}

std::vector<int> healths() {
    std::vector<int> result;
    for (const Character &body : pParty->pCharacters.roster())
        result.push_back(body.health);
    return result;
}

void assertInactiveUnchanged(const std::vector<int> &before) {
    for (size_t roster = 0; roster < before.size(); ++roster) {
        SCOPED_TRACE(roster);
        const Character &body = pParty->pCharacters.rosterAt(roster);
        if (!pParty->pCharacters.activeIndexForRoster(roster))
            EXPECT_EQ(body.health, before[roster]);
        EXPECT_EQ(body.mana, 17);
        EXPECT_TRUE(body.conditions.hasNone({CONDITION_DEAD, CONDITION_ERADICATED, CONDITION_UNCONSCIOUS}));
    }
}

int spawnCaster(EngineController &game, SpellId spell, CombinedSkillValue skill, float distance) {
    const int id = game.spawnMonster(ahead(distance), casterModel, SPAWN_STATIONARY)->id;
    Actor &actor = pActors[id];
    // Explicit spell-selection fixture on a genuine native model. Spell1 is a deliberately disjoint high-damage
    // decoy (Inferno63=138); it must never be selected or used to calculate the supplied spell2's incoming damage.
    actor.monsterInfo.spell1Id = SPELL_FIRE_INFERNO;
    actor.monsterInfo.spell1SkillMastery = CombinedSkillValue(63, MASTERY_GRANDMASTER);
    actor.monsterInfo.spell1UseChance = 0;
    actor.monsterInfo.spell2Id = spell;
    actor.monsterInfo.spell2SkillMastery = skill;
    actor.monsterInfo.spell2UseChance = 100;
    actor.monsterInfo.attack1DamageDiceRolls = 0;
    actor.monsterInfo.attack1DamageDiceSides = 0;
    actor.monsterInfo.attack1DamageBonus = 0;
    actor.monsterInfo.attack1MissileType = MONSTER_PROJECTILE_NONE;
    actor.monsterInfo.attack2Chance = 0;
    actor.monsterInfo.specialAttackType = SPECIAL_ATTACK_NONE;
    actor.aiState = Standing; // Discard the setup tick's possible native windup before the supplied fixture begins.
    actor.currentActionTime = 0_ticks;
    actor.currentActionLength = 0_ticks;
    return id;
}

std::vector<SpriteObject> projectiles(int actor, SpellId spell) {
    std::vector<SpriteObject> result;
    for (const SpriteObject &sprite : pSpriteObjects)
        if (sprite.uObjectDescID && sprite.spell_caster_pid == Pid(OBJECT_Actor, actor) && sprite.uSpellID == spell &&
            sprite.spriteId == SpellSpriteMapping[spell])
            result.push_back(sprite);
    return result;
}

void stopFurtherAttacks(int actor) {
    // Quiesce only AFTER observing the first genuine AI launch/effect. Its already-launched projectiles retain the
    // original source and spell rows for collision damage. No direct spell, AI attack or damage call substitutes input.
    pActors[actor].aiState = Disabled;
}

void dragonAttack(EngineController &game, TestController &test, CharacterTapeRecorder &charTapes,
                  ActorTapeRecorder &actorTapes, CommonTapeRecorder &tapes, bool fix, MonsterId model, int configuredHeight) {
    engine->config->gameplay.PartyHeight.setValue(configuredHeight);
    engine->config->gameplay.FixHalfHeightSpellAim.setValue(fix);
    prepare(game, {7, 28, 49});
    Character &dragon = pParty->pCharacters[2];
    dragon.classType = CLASS_MM8_DRAGON; // Native class/learned ability fixture, not a creation/promotion claim.
    dragon.setSkillValue(SKILL_DRAGON_ABILITY, CombinedSkillValue(1, MASTERY_NOVICE));
    ASSERT_FALSE(dragon.mm8ClassForm);
    engine->config->debug.NoDamage.setValue(true); // Isolate this party-to-monster attack from retaliation.
    const int target = game.spawnMonster(ahead(1200), model, SPAWN_DUMMY)->id;
    ASSERT_EQ(pActors[target].height, model == rat ? 60 : 160);
    ASSERT_EQ(pActors[target].radius, model == rat ? 60 : 120);
    const int initialTargetHp = pActors[target].hp;
    const int height = pParty->height;
    ASSERT_EQ(height, configuredHeight);
    game.goToGame();
    if (!pParty->hasActiveCharacter() || pParty->activeCharacterIndex() != 2) {
        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_3); // Ordinary third-portrait selection, native retained49 source.
        game.tick();
    }
    ASSERT_TRUE(pParty->hasActiveCharacter());
    ASSERT_EQ(pParty->activeCharacterIndex(), 2);
    game.pointMouseAtActor(target); // Must pick the real native billboard, not inject a target PID.
    const auto before = healths();
    auto hp = actorTapes.hp(target);
    auto mana = charTapes.mp(2);
    auto recovery = charTapes.isRecovering(2);
    const Pid source = mm8::worldCharacterSource(pParty->pCharacters, 2);
    auto bolts = tapes.custom([source] {
        AccessibleVector<Pid> result;
        for (const SpriteObject &sprite : pSpriteObjects)
            if (sprite.uObjectDescID && sprite.uSpellID == SPELL_DRAGON_RANGED_ATTACK)
                result.push_back(sprite.spell_caster_pid);
        return result;
    });
    test.startTaping();
    game.tick(); // Record the pre-input state.
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick(100); // Actual launch and full flight. Configured-height native-off flight clears the small cylinder.
    EXPECT_CONTAINS(bolts.flatten(), source);
    EXPECT_EQ(mana, tape(17));
    EXPECT_CONTAINS(recovery, true);
    EXPECT_EQ(pParty->height, height); // Temporary aim-height correction must not publish altered party geometry.
    if (fix || configuredHeight == 192 || model == tallControl) {
        EXPECT_GE(initialTargetHp - hp.back(), 11);
        EXPECT_LE(initialTargetHp - hp.back(), 20);
    } else {
        EXPECT_EQ(hp, tape(initialTargetHp));
    }
    for (size_t roster = 0; roster < before.size(); ++roster)
        EXPECT_EQ(pParty->pCharacters.rosterAt(roster).health, before[roster]);
    assertInactiveUnchanged(before);
}
} // namespace

GAME_TEST(MM8MonsterImpacts, DragonAttackCorrectionHitsNativeSmallRatWithoutChangingTallTarget) {
    // GOG4269D1 obtains direction from height/3, but native Dragon137 launches at height/2 (426D8D).
    // GF1.1 hook426145 includes137. Shared collision cylinders extend through height+radius, so both default-height
    // shots may hit the native rat. The supported PartyHeight960 setting gives a discriminating real miss/hit without
    // shrinking its native bounds or rewriting collision. Default192 remains a separate positive regression control.
    for (auto [model, height] : {std::pair(rat, 192), std::pair(tallControl, 192), std::pair(rat, 960)}) {
        for (bool fix : {false, true}) {
            SCOPED_TRACE(fmt::format("monster={} height={} fix={}", std::to_underlying(model), height, fix));
            test.prepareForNextTest();
            dragonAttack(game, test, charTapes, actorTapes, tapes, fix, model, height);
        }
    }
}

GAME_TEST(MM8MonsterImpacts, DragonKillThatGrowsTheSpriteListStopsTheBreathAtTheCorpse) {
    // A Dragon's breath that killed a monster whose death dropped an item into a full sprite list aborted the game, or
    // flew on through the corpse.
    class DropRolls final : public RandomEngine {
     public:
        float randomFloat() override { return 0.5f; }
        int random(int hi) override { return hi == 100 ? 0 : hi - 1; } // The Ogre's death reagent always drops.
        int peek(int hi) const override { return hi == 100 ? 0 : hi - 1; }
        void seed(int) override {}
    } rolls;
    prepare(game, {7, 28, 49});
    Character &dragon = pParty->pCharacters[2];
    dragon.classType = CLASS_MM8_DRAGON;
    dragon.setSkillValue(SKILL_DRAGON_ABILITY, CombinedSkillValue(1, MASTERY_NOVICE));
    engine->config->debug.NoDamage.setValue(true);
    const MonsterId ogre = static_cast<MonsterId>(31);
    const int target = game.spawnMonster(ahead(600), ogre, SPAWN_DUMMY)->id;
    const int behind = game.spawnMonster(ahead(900), ogre, SPAWN_DUMMY)->id;
    pActors[target].hp = 1;
    game.goToGame();
    if (!pParty->hasActiveCharacter() || pParty->activeCharacterIndex() != 2) {
        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_3);
        game.tick();
    }
    ASSERT_EQ(pParty->activeCharacterIndex(), 2);
    game.pointMouseAtActor(target);
    pSpriteObjects.clear();
    pSpriteObjects.shrink_to_fit(); // The breath takes the only slot, so the reagent drop has to grow the list.
    ScopedRollback<RandomEngine *> random(&grng, &rolls);
    const SpriteId breath = spriteForSpell(SPELL_DRAGON_RANGED_ATTACK);
    const SpriteId impact = static_cast<SpriteId>(std::to_underlying(breath) + 1);
    const SpriteId reagent = pItemTable->items[static_cast<ItemId>(653)].spriteId;
    auto targetState = actorTapes.aiState(target);
    auto behindHp = actorTapes.hp(behind);
    auto sprites = tapes.custom([] {
        AccessibleVector<SpriteId> result;
        for (const SpriteObject &sprite : pSpriteObjects)
            if (sprite.uObjectDescID)
                result.push_back(sprite.spriteId);
        return result;
    });
    test.startTaping();
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick(3); // The breath launches and crosses the 600 units to the Ogre, and would cross the 300 behind it.
    EXPECT_CONTAINS(targetState, Dying);
    EXPECT_CONTAINS(sprites, AccessibleVector<SpriteId>({impact, reagent}));
    EXPECT_MISSES(sprites, AccessibleVector<SpriteId>({breath, reagent}));
    EXPECT_EQ(behindHp.size(), 1u);
}

GAME_TEST(MM8MonsterImpacts, DragonBreathLeavesAFireTrail) {
    // A Dragon's breath flew invisible, with no fire trail.
    prepare(game, {7, 28, 49});
    Character &dragon = pParty->pCharacters[2];
    dragon.classType = CLASS_MM8_DRAGON;
    dragon.setSkillValue(SKILL_DRAGON_ABILITY, CombinedSkillValue(1, MASTERY_NOVICE));
    engine->config->debug.NoDamage.setValue(true);
    const int target = game.spawnMonster(ahead(2400), static_cast<MonsterId>(31), SPAWN_DUMMY)->id;
    pActors[target].hp = initialHealth;
    game.goToGame();
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_3);
    game.tick();
    ASSERT_EQ(pParty->activeCharacterIndex(), 2);
    game.pointMouseAtActor(target);
    const SpriteId breath = spriteForSpell(SPELL_DRAGON_RANGED_ATTACK);
    auto sprites = tapes.sprites();
    auto particles = tapes.custom([] { return std::ranges::count_if(engine->particle_engine->pParticles,
                                                                    [](const Particle &particle) { return particle.type != ParticleType_Invalid; }); });
    test.startTaping();
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick(3); // The breath is in flight, halfway to the Ogre.
    EXPECT_CONTAINS(sprites.flatten(), breath);
    EXPECT_MISSES(sprites.flatten(), impactSprite(breath));
    EXPECT_GT(particles.max(), 0);
}

GAME_TEST(MM8MonsterImpacts, FireBoltLeavesAFireTrail) {
    // MM8's Fire Bolt flew invisible, with no fire trail.
    prepare(game, {7, 28, 49});
    Character &caster = pParty->pCharacters[0];
    caster.setSkillValue(SKILL_FIRE, CombinedSkillValue(1, MASTERY_NOVICE));
    caster.setSpellKnown(SPELL_FIRE_FIRE_BOLT);
    caster.mana = 100;
    engine->config->debug.NoDamage.setValue(true);
    const int target = game.spawnMonster(ahead(2400), static_cast<MonsterId>(31), SPAWN_DUMMY)->id;
    pActors[target].hp = initialHealth;
    game.goToGame();
    game.tick();
    auto sprites = tapes.sprites();
    auto particles = tapes.custom([] { return std::ranges::count_if(engine->particle_engine->pParticles,
                                                                    [](const Particle &particle) { return particle.type != ParticleType_Invalid; }); });
    test.startTaping();
    game.castQuickSpellAtActor(0, SPELL_FIRE_FIRE_BOLT, target);
    game.tick(); // The bolt is in flight, short of the Ogre.
    EXPECT_CONTAINS(sprites.flatten(), SPRITE_SPELL_FIRE_FIRE_BOLT);
    EXPECT_MISSES(sprites.flatten(), SPRITE_SPELL_FIRE_FIRE_BOLT_IMPACT);
    EXPECT_GT(particles.max(), 0);
}

GAME_TEST(MM8MonsterImpacts, SpellTwoSpraysRetainFanAbilityAndIncomingDamage) {
    // Existing-correct behavior under GF-S4, not a new native bug comparator. Original Poison Spray uses1/3/5/7,
    // Shrapmetal3/5/7/9. Declare spell choices because MM8 has no authored monster Shrapmetal row.
    for (SpellId spell : {SPELL_WATER_POISON_SPRAY, SPELL_DARK_SHARPMETAL}) {
        for (Mastery mastery : {MASTERY_NOVICE, MASTERY_GRANDMASTER}) {
            SCOPED_TRACE(fmt::format("spell={} mastery={}", std::to_underlying(spell), std::to_underlying(mastery)));
            test.prepareForNextTest();
            prepare(game, {49}); // Native retained49 in occupied slot0; all other bodies are inactive controls.
            const auto before = healths();
            const int caster = spawnCaster(game, spell, CombinedSkillValue(1, mastery), 1400);
            auto states = actorTapes.aiState(caster);
            test.startTaping();
            game.tick(); // Record the first real AI windup before inspecting flight.
            std::vector<SpriteObject> fan;
            for (int frame = 0; frame < 600 && fan.empty(); ++frame) {
                game.tick();
                fan = projectiles(caster, spell);
            }
            ASSERT_TRUE(states.contains(AttackingRanged4));
            EXPECT_MISSES(states, AttackingRanged3);
            const int pieces = spell == SPELL_WATER_POISON_SPRAY ? (mastery == MASTERY_NOVICE ? 1 : 7) :
                (mastery == MASTERY_NOVICE ? 3 : 9);
            ASSERT_EQ(fan.size(), pieces);
            std::set<int> facings;
            for (const SpriteObject &sprite : fan) {
                EXPECT_EQ(sprite.spellCasterAbility, ABILITY_SPELL2);
                EXPECT_EQ(sprite.spell_caster_pid, Pid(OBJECT_Actor, caster));
                EXPECT_EQ(sprite.spell_level, 1);
                facings.insert(sprite.uFacing);
            }
            EXPECT_EQ(facings.size(), pieces);
            if (pieces > 1) {
                EXPECT_GE(*facings.rbegin() - *facings.begin(), spraySpan - 8);
                EXPECT_LE(*facings.rbegin() - *facings.begin(), spraySpan);
            }
            ASSERT_EQ(pParty->pCharacters[0].health, initialHealth); // Observe flight before contact.
            stopFurtherAttacks(caster);
            game.tick(120); // Real sprite/party collision resolves every surviving bolt; no damage call injection.
            const int lost = initialHealth - pParty->pCharacters[0].health;
            // Owned MM8 spell table 0x4F6860: Poison Spray24 is base2 plus rank*d2, Shrapmetal93 is base0 plus rank*d6.
            // MM7's Shrapmetal 6+d6 is not an MM8 oracle. Keep these literals independent of the damage calculator.
            EXPECT_EQ(pSpellDatas[spell].baseDamage, spell == SPELL_WATER_POISON_SPRAY ? 2 : 0);
            EXPECT_EQ(pSpellDatas[spell].bonusSkillDamage, spell == SPELL_WATER_POISON_SPRAY ? 2 : 6);
            const int minimum = spell == SPELL_WATER_POISON_SPRAY ? 3 : 1;
            const int maximum = spell == SPELL_WATER_POISON_SPRAY ? 4 : 6;
            EXPECT_GE(lost, minimum);
            EXPECT_LE(lost, maximum * pieces); // Wrong spell1 Inferno63=138 is outside either fan's complete bound.
            EXPECT_LT(lost, 138);
            assertInactiveUnchanged(before);
        }
    }
}

GAME_TEST(MM8MonsterImpacts, AreaSpellsHitEachOccupiedSlotOnceAcrossTwoAndFiveRetainedBodies) {
    // Existing-correct GF-E5 acceptance. GOG405EE0 passes retained IDs; GF1.1 40546F passes loop slots instead.
    // Never reinsert the unsafe original indexing as a native-off path for noncontiguous retained bodies.
    for (const auto &order : {std::vector<size_t>{49, 7}, std::vector<size_t>{28, 49, 7, 3, 11}}) {
        for (SpellId spell : {SPELL_SPIRIT_SPIRIT_LASH, SPELL_FIRE_INFERNO, SPELL_LIGHT_PRISMATIC_LIGHT}) {
            SCOPED_TRACE(fmt::format("count={} spell={}", order.size(), std::to_underlying(spell)));
            test.prepareForNextTest();
            prepare(game, order);
            const auto before = healths();
            const int caster = spawnCaster(game, spell, CombinedSkillValue(7, MASTERY_MASTER), 300);
            auto states = actorTapes.aiState(caster);
            auto hp = charTapes.hps();
            test.startTaping();
            game.tick(); // Initialize tapes during the genuine windup, before the area effect.
            for (int frame = 0; frame < 600 && hp.back() == hp.front(); ++frame)
                game.tick(); // Actual spell2 AI windup finishes and invokes the area consumer once.
            ASSERT_TRUE(states.contains(AttackingRanged4));
            EXPECT_MISSES(states, AttackingRanged3);
            ASSERT_NE(hp.front(), hp.back());
            EXPECT_EQ(pActors[caster].monsterInfo.spell2Id, spell);
            EXPECT_EQ(pActors[caster].monsterInfo.spell2SkillMastery, CombinedSkillValue(7, MASTERY_MASTER));
            EXPECT_FALSE(pActors[caster].buffs[ACTOR_BUFF_SHRINK].Active());
            stopFurtherAttacks(caster);
            for (size_t slot = 0; slot < order.size(); ++slot) {
                SCOPED_TRACE(slot);
                EXPECT_EQ(pParty->pCharacters.rosterIdAt(slot), order[slot]);
                const Character &body = pParty->pCharacters[slot];
                EXPECT_EQ(body.GetParameterBonus(body.GetActualLuck()), -6);
                EXPECT_EQ(body.GetActualResistance(ATTRIBUTE_RESIST_SPIRIT), 5);
                EXPECT_LE(body.GetParameterBonus(body.GetActualLuck()) + body.GetActualResistance(ATTRIBUTE_RESIST_SPIRIT), 0);
                const int lost = initialHealth - body.health;
                if (spell == SPELL_FIRE_INFERNO) {
                    EXPECT_EQ(lost, 26); // Native12+2*rank; exact delta rejects repeated first-member hits.
                } else if (spell == SPELL_LIGHT_PRISMATIC_LIGHT) {
                    EXPECT_EQ(lost, 32); // Native25+rank.
                } else {
                    EXPECT_EQ(pSpellDatas[spell].baseDamage, 10);
                    EXPECT_EQ(pSpellDatas[spell].bonusSkillDamage, 8);
                    EXPECT_GE(lost, 24); // Native10+rank*d(2..8), without resistance/Luck halving.
                    EXPECT_LE(lost, 66);
                }
            }
            const auto after = healths();
            game.tick(20);
            EXPECT_EQ(healths(), after); // No delayed duplicate area application.
            assertInactiveUnchanged(before);
        }
    }
}

GAME_TEST(MM8MonsterImpacts, MonsterSpiritLashRetainsNativeCloseRangeAdmission) {
    prepare(game, {49, 7});
    const auto before = healths();
    const int caster = spawnCaster(game, SPELL_SPIRIT_SPIRIT_LASH, CombinedSkillValue(7, MASTERY_MASTER), 1400);
    auto states = actorTapes.aiState(caster);
    test.startTaping();
    game.tick(300);
    EXPECT_MISSES(states, AttackingRanged4);
    EXPECT_EQ(healths(), before);
    assertInactiveUnchanged(before);
}

GAME_TEST(MM8MonsterImpacts, DISABLED_CaptureDragonBreathKill) {
    // Frames for review, one per tick: a Dragon's breath flying at an Ogre, the burst and the Ogre falling.
    ASSERT_FALSE(window->isVisible());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *path = std::getenv("MM8_SYSTEMS_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));
    const std::string base = std::string(path).substr(0, std::string_view(path).size() - 4);
    prepare(game, {7, 28, 49});
    Character &dragon = pParty->pCharacters[2];
    dragon.classType = CLASS_MM8_DRAGON;
    dragon.setSkillValue(SKILL_DRAGON_ABILITY, CombinedSkillValue(1, MASTERY_NOVICE));
    engine->config->debug.NoDamage.setValue(true);
    const int target = game.spawnMonster(ahead(2400), static_cast<MonsterId>(31), SPAWN_DUMMY)->id;
    pActors[target].hp = 1;
    game.goToGame();
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_3);
    game.tick();
    ASSERT_EQ(pParty->activeCharacterIndex(), 2);
    game.pointMouseAtActor(target);
    const SpriteId breath = spriteForSpell(SPELL_DRAGON_RANGED_ATTACK);
    std::string log;
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    for (int frame = 0; frame < 12; ++frame) {
        for (const SpriteObject &sprite : pSpriteObjects)
            if (sprite.uObjectDescID && (sprite.spriteId == breath || sprite.spriteId == impactSprite(breath)))
                log += fmt::format("frame {} sprite {} desc {} pos {} {} {}\n", frame, std::to_underlying(sprite.spriteId), sprite.uObjectDescID,
                                   sprite.vPosition.x, sprite.vPosition.y, sprite.vPosition.z);
        writeOffscreenCapture(fmt::format("{}-{:02}.png", base, frame).c_str(), drawOffscreenGameFrame(game));
        game.tick();
    }
    std::FILE *file = std::fopen((base + "-sprites.txt").c_str(), "w");
    ASSERT_NE(file, nullptr);
    std::fputs(log.c_str(), file);
    std::fclose(file);
    EXPECT_EQ(pActors[target].aiState, Dying);
}

GAME_TEST(MM8MonsterImpacts, DISABLED_CaptureFireBoltControl) {
    // Frames for review, one per tick: an ordinary Fire Bolt at the same Ogre, to compare with the Dragon breath.
    ASSERT_FALSE(window->isVisible());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *path = std::getenv("MM8_SYSTEMS_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));
    const std::string base = std::string(path).substr(0, std::string_view(path).size() - 4);
    prepare(game, {7, 28, 49});
    Character &caster = pParty->pCharacters[0];
    caster.setSkillValue(SKILL_FIRE, CombinedSkillValue(1, MASTERY_NOVICE));
    caster.setSpellKnown(SPELL_FIRE_FIRE_BOLT);
    caster.mana = 100;
    engine->config->debug.NoDamage.setValue(true);
    const int target = game.spawnMonster(ahead(2400), static_cast<MonsterId>(31), SPAWN_DUMMY)->id;
    pActors[target].hp = 1;
    game.goToGame();
    game.tick();
    std::string log;
    game.castQuickSpellAtActor(0, SPELL_FIRE_FIRE_BOLT, target);
    for (int frame = 0; frame < 12; ++frame) {
        for (const SpriteObject &sprite : pSpriteObjects)
            if (sprite.uObjectDescID && sprite.uSpellID == SPELL_FIRE_FIRE_BOLT)
                log += fmt::format("frame {} sprite {} desc {} pos {} {} {}\n", frame, std::to_underlying(sprite.spriteId), sprite.uObjectDescID,
                                   sprite.vPosition.x, sprite.vPosition.y, sprite.vPosition.z);
        writeOffscreenCapture(fmt::format("{}-{:02}.png", base, frame).c_str(), drawOffscreenGameFrame(game));
        game.tick();
    }
    std::FILE *file = std::fopen((base + "-sprites.txt").c_str(), "w");
    ASSERT_NE(file, nullptr);
    std::fputs(log.c_str(), file);
    std::fclose(file);
}
