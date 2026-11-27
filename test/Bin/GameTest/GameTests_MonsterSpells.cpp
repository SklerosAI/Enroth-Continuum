#include <algorithm>

#include "Testing/Game/GameTest.h"

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Spells/Spells.h"

#include "GameTestCommon.h"

static Actor *spawnCaster(EngineController &game, TestController &test, float distance, SpellId spell, CombinedSkillValue skill) {
    // A Raider stands in front of the party on Emerald Island and casts its first spell whenever it may.
    engine->config->debug.NoActors.setValue(true);
    game.startNewGame();
    test.startTaping();
    prepareForBattleTest();
    engine->config->debug.NoActors.setValue(false);

    Actor *caster = game.spawnMonster(pParty->pos + Vec3f(0, distance, 0), MONSTER_FIGHTER_LEATHER_B, SPAWN_STATIONARY);
    caster->monsterInfo.spell1Id = spell;
    caster->monsterInfo.spell1SkillMastery = skill;
    caster->monsterInfo.spell1UseChance = 100;
    caster->monsterInfo.spell2Id = SPELL_NONE;
    caster->monsterInfo.spell2SkillMastery = CombinedSkillValue::none();
    caster->monsterInfo.spell2UseChance = 0;
    return caster;
}

static bool castEnded(const TestTape<AIState> &stateTape) {
    // The spell takes effect when the cast animation ends.
    return stateTape.contains(AttackingRanged3) && stateTape.back() != AttackingRanged3;
}

GAME_TEST(MonsterSpells, PoisonSprayHitsParty) {
    // A monster casting Poison Spray hit an assert, and seven MM8 monsters have that spell. At Expert it throws three
    // drops at the party.
    Actor *caster = spawnCaster(game, test, 1000, SPELL_WATER_POISON_SPRAY, CombinedSkillValue(4, MASTERY_EXPERT));
    auto stateTape = actorTapes.aiState(caster->id);
    auto hpTape = tapes.totalHp();
    auto dropsTape = tapes.custom([] {
        return static_cast<int>(std::ranges::count_if(pSpriteObjects, [](const SpriteObject &sprite) {
            return sprite.uObjectDescID != 0 && sprite.spriteId == SPRITE_SPELL_WATER_POISON_SPRAY;
        }));
    });

    game.tick();
    for (int frame = 0; frame < 150 && hpTape.delta() == 0; frame++)
        game.tick(); // The Raider turns to the party and casts, and the drops fly over.

    EXPECT_CONTAINS(stateTape, AttackingRanged3);
    EXPECT_EQ(dropsTape.max(), 3);
    EXPECT_LT(hpTape.delta(), 0);
}

GAME_TEST(MonsterSpells, SpiritLashHitsEveryCharacter) {
    // A monster casting Spirit Lash hit an assert, and MM8's Greater Vampire has that spell. A monster picks it only
    // within 384 units of the party, and then it hurts every character.
    for (float distance : {300.0f, 1000.0f}) {
        SCOPED_TRACE(distance);
        test.prepareForNextTest();
        Actor *caster = spawnCaster(game, test, distance, SPELL_SPIRIT_SPIRIT_LASH, CombinedSkillValue(7, MASTERY_MASTER));
        auto stateTape = actorTapes.aiState(caster->id);
        auto hpsTape = charTapes.hps();

        game.tick();
        for (int frame = 0; frame < 150 && hpsTape.size() == 1; frame++)
            game.tick(); // The Raider turns to the party and casts when it may.

        bool close = distance < 384;
        EXPECT_EQ(stateTape.contains(AttackingRanged3), close);
        for (int i = 0; i < 4; i++)
            EXPECT_EQ(hpsTape.back()[i] < hpsTape.front()[i], close) << i;
    }
}

GAME_TEST(MonsterSpells, HealRestoresHurtCaster) {
    // A monster casting Heal hit an assert, and MM8's Sun clerics have that spell. A hurt monster heals itself, an
    // unhurt one doesn't pick it.
    for (bool hurt : {true, false}) {
        SCOPED_TRACE(hurt);
        test.prepareForNextTest();
        Actor *caster = spawnCaster(game, test, 1000, SPELL_BODY_FIRST_AID, CombinedSkillValue(7, MASTERY_MASTER));
        const int maxHp = caster->monsterInfo.hp;
        if (hurt)
            caster->hp = maxHp / 2;
        auto stateTape = actorTapes.aiState(caster->id);
        auto hpTape = actorTapes.hp(caster->id);

        game.tick();
        for (int frame = 0; frame < 150 && hpTape.size() == 1; frame++)
            game.tick(); // The Raider turns to the party and casts when it may.

        EXPECT_EQ(stateTape.contains(AttackingRanged3), hurt);
        if (hurt) {
            EXPECT_GT(hpTape.back(), maxHp / 2);
            EXPECT_LE(hpTape.back(), maxHp);
        } else {
            EXPECT_EQ(hpTape, tape(maxHp));
        }
    }
}

GAME_TEST(MonsterSpells, UnimplementedSpellsAreNotPicked) {
    // A monster casting Implosion or Mass Distortion hit an assert, and MM8's greater air and earth elementals have
    // them. With fix_unimplemented_monster_spells a monster never picks them, without it the monster casts and nothing
    // happens, as in MM7 and MM8.
    for (SpellId spell : {SPELL_AIR_IMPLOSION, SPELL_EARTH_MASS_DISTORTION}) {
        for (bool fix : {true, false}) {
            SCOPED_TRACE(fmt::format("spell={} fix={}", std::to_underlying(spell), fix));
            test.prepareForNextTest();
            engine->config->gameplay.FixUnimplementedMonsterSpells.setValue(fix);
            Actor *caster = spawnCaster(game, test, 1000, spell, CombinedSkillValue(10, MASTERY_GRANDMASTER));
            auto stateTape = actorTapes.aiState(caster->id);
            auto hpTape = tapes.totalHp();
            auto spritesTape = tapes.sprites();

            game.tick();
            for (int frame = 0; frame < 150 && !castEnded(stateTape); frame++)
                game.tick(); // The Raider turns to the party and casts, or stands out of reach of its sword.

            EXPECT_EQ(stateTape.contains(AttackingRanged3), !fix);
            EXPECT_EQ(hpTape.size(), 1);
            EXPECT_MISSES(spritesTape.flatten(), SpellSpriteMapping[spell]);
        }
    }
}

GAME_TEST(MonsterSpells, DayOfTheGodsDoesNothing) {
    // A monster casting Day of the Gods hit an assert, and MM8's Cleric of the Sun has that spell. Neither MM7 nor MM8
    // has a monster version of it, so the cast does nothing.
    Actor *caster = spawnCaster(game, test, 1000, SPELL_LIGHT_DAY_OF_THE_GODS, CombinedSkillValue(7, MASTERY_EXPERT));
    auto stateTape = actorTapes.aiState(caster->id);
    auto hpTape = tapes.totalHp();
    auto buffTape = actorTapes.hasBuff(caster->id, ACTOR_BUFF_DAY_OF_PROTECTION);

    game.tick();
    for (int frame = 0; frame < 150 && !castEnded(stateTape); frame++)
        game.tick(); // The Raider turns to the party and casts.

    EXPECT_TRUE(castEnded(stateTape));
    EXPECT_EQ(hpTape.size(), 1);
    EXPECT_EQ(buffTape, tape(false));
}

GAME_TEST(MonsterSpells, SpellWithoutSkillCastsAtNovice) {
    // MM8's Clerics of the Sun in out07.odm cast Day of Protection at skill 0, which hit an assert. The original reads
    // that skill as Novice, so the cleric protects itself.
    Actor *caster = spawnCaster(game, test, 1000, SPELL_LIGHT_DAY_OF_PROTECTION, CombinedSkillValue::none());
    auto buffTape = actorTapes.hasBuff(caster->id, ACTOR_BUFF_DAY_OF_PROTECTION);

    game.tick();
    for (int frame = 0; frame < 150 && buffTape.size() == 1; frame++)
        game.tick(); // The Raider turns to the party and casts.

    EXPECT_EQ(buffTape, tape(false, true));
}
