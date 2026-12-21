#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8FortuneTestHelpers.h"
#include "MM8GrayFaceOwnerTestHelpers.h"
#include "MM8OreTestHelpers.h"

#include "Engine/MM8/MM8Classes.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Random/Random.h"
#include "Engine/Tables/MapTable.h"
#include "Utility/ScopeGuard.h"
#include "Utility/Math/TrigLut.h"

namespace parser_consumers {
constexpr MonsterId model = static_cast<MonsterId>(12); // Native Regnan Brigadier model, declared parsed program below.
constexpr int health = 100000;
class UpperRolls final : public RandomEngine {
 public:
    float randomFloat() override { return 0.5f; }
    int random(int hi) override { return hi - 1; }
    int peek(int hi) const override { return hi - 1; }
    void seed(int) override {}
};

MonsterInfo parsed(std::string_view spell, bool second, std::string_view damage = "Phys", bool melee = false) {
    // Native39-column input to the production parser. These are declared program/choice fixtures, not original
    // authored monster rows. Both slots retain disjoint, independently asserted cells rather than copied live output.
    std::array<std::string_view, 39> cells;
    cells.fill("0");
    cells[0] = "12";
    cells[1] = "Parser consumer";
    cells[2] = "Parser consumer";
    cells[3] = "100";
    cells[4] = "10000";
    cells[9] = "N";
    cells[10] = "Stationary";
    cells[11] = "Normal";
    cells[12] = "4";
    cells[14] = "5000";
    cells[17] = second ? "Phys" : damage;
    cells[18] = "1D1+63";
    cells[20] = melee && second ? "100" : "0";
    cells[21] = second ? damage : "Phys";
    cells[22] = "1D1+63";
    cells[24] = !melee && !second ? "100" : "0";
    cells[25] = second || melee ? "0" : spell;
    cells[26] = !melee && second ? "100" : "0";
    cells[27] = !second || melee ? "0" : spell;
    std::string table = "header\r\nheader\r\nheader\r\nheader\r\n";
    for (size_t column = 0; column < cells.size(); ++column) {
        if (column)
            table += '\t';
        table += cells[column];
    }
    table += "\r\n";
    MonsterStats stats;
    stats.Initialize(Blob::fromString(std::move(table)), GameTitle::MM8, MONSTER_MISSILE_NAMES_VANILLA);
    return stats.infos[model];
}

void begin(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    engine->config->debug.NoActors.setValue(true);
    game.teleportTo(pMapTable->GetMapInfo("pbp.odm"), {13858, -19595, 1}, 90);
    engine->config->debug.NoActors.setValue(false);
    engine->config->debug.NoDamage.setValue(false);
    pParty->pPartyBuffs.fill(SpellBuff{});
    auto &hero = pParty->pCharacters[0];
    hero.classType = CLASS_MM8_KNIGHT;
    hero.mm8ClassForm.reset();
    hero.inventory.clear();
    hero.pCharacterBuffs.fill(SpellBuff{});
    hero.mm8CharacterBuffs.fill(SpellBuff{});
    hero.setSkillValue(SKILL_REGENERATION, CombinedSkillValue::none());
    hero._stats[ATTRIBUTE_LUCK] = 13; // Zero Luck parameter bonus; no unrelated resistance rolls.
}

int row(EngineController &game, const MonsterInfo &info, float distance) {
    for (auto &actor : pActors)
        actor.aiState = Removed;
    for (auto &sprite : pSpriteObjects)
        sprite.uObjectDescID = 0; // Retire only previous row's effects before setting up this independent fixture.
    auto &hero = pParty->pCharacters[0];
    hero.conditions.resetAll();
    mm8_owner_test::clearBaseResistanceFixture(hero);
    hero.health = health;
    hero.mana = 17;
    hero.timeToRecovery = 0_ticks;
    const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    const int id = game.spawnMonster(pParty->pos + ahead * distance, model, SPAWN_STATIONARY)->id;
    pActors[id].monsterInfo = info; // Exact parsed fields; never overwrite spell/skill/channel after parsing.
    pActors[id].monsterInfo.movementType = MONSTER_MOVEMENT_TYPE_STATIONARY;
    pActors[id].monsterInfo.hostilityType = HOSTILITY_LONG;
    pActors[id].monsterInfo.aiType = MONSTER_AI_AGGRESSIVE;
    pActors[id].hp = info.hp;
    return id;
}

bool winding(AIState state, bool second) {
    return state == (second ? AttackingRanged4 : AttackingRanged3);
}
} // namespace parser_consumers

GAME_TEST(MM8ParserConsumers, ParsedGrandmasterWordsReachActualHasteDurationAndBothCastingSlotsFromOneGame) {
    const bool oldActors = engine->config->debug.NoActors.value();
    const bool oldDamage = engine->config->debug.NoDamage.value();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoActors.setValue(oldActors); engine->config->debug.NoDamage.setValue(oldDamage));
    ASSERT_NO_FATAL_FAILURE(parser_consumers::begin(game));
    int rows = 0;
    for (bool second : {false, true}) {
        for (std::string_view mastery : {"G", "GM", "M"}) {
            SCOPED_TRACE(fmt::format("second{} mastery{}", second, mastery));
            const int rank = mastery == "G" ? 7 : 11;
            const Mastery expectedMastery = mastery == "M" ? MASTERY_MASTER : MASTERY_GRANDMASTER;
            const auto info = parser_consumers::parsed(fmt::format("Haste,{},{}", mastery, rank), second);
            ASSERT_EQ(second ? info.spell2Id : info.spell1Id, SPELL_FIRE_HASTE);
            ASSERT_EQ(second ? info.spell2SkillMastery : info.spell1SkillMastery, CombinedSkillValue(rank, expectedMastery));
            const int id = parser_consumers::row(game, info, 900);
            const auto items = ore_test::ownedItems(*pParty);
            const int gold = pParty->GetGold();
            bool woundUp = false, applied = false;
            const Duration expectedDuration = Duration::fromHours(1) + Duration::fromMinutes((mastery == "M" ? 3 : 4) * rank);
            for (int frame = 0; frame < 1200 && !applied; ++frame) {
                const Time before = pParty->GetPlayingTime();
                game.tick(); // Only ordinary AI can prepare and finish this supplied parsed spell.
                woundUp |= parser_consumers::winding(pActors[id].aiState, second);
                const auto &buff = pActors[id].buffs[ACTOR_BUFF_HASTE];
                if (buff.Active()) {
                    EXPECT_GE(buff.expireTime, before + expectedDuration);
                    EXPECT_LE(buff.expireTime, pParty->GetPlayingTime() + expectedDuration);
                    EXPECT_EQ(buff.skillMastery, expectedMastery);
                    applied = true;
                    pActors[id].aiState = Disabled; // After the first actual effect, prevent repeated casts.
                }
            }
            EXPECT_TRUE(woundUp);
            EXPECT_TRUE(applied);
            EXPECT_EQ(pParty->pCharacters[0].health, parser_consumers::health);
            EXPECT_EQ(pParty->pCharacters[0].mana, 17);
            EXPECT_EQ(pParty->GetGold(), gold);
            EXPECT_EQ(ore_test::ownedItems(*pParty), items);
            ++rows;
        }
    }
    EXPECT_EQ(rows, 6);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_parsed_mastery_haste_rows", rows);
}

GAME_TEST(MM8ParserConsumers, ParsedIceBoltAndIceBlastReachRealWindupFlightAndImpactForBothSlotsFromOneGame) {
    const bool oldActors = engine->config->debug.NoActors.value();
    const bool oldDamage = engine->config->debug.NoDamage.value();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoActors.setValue(oldActors); engine->config->debug.NoDamage.setValue(oldDamage));
    ASSERT_NO_FATAL_FAILURE(parser_consumers::begin(game));
    int rows = 0;
    for (bool second : {false, true}) {
        for (bool blast : {false, true}) {
            for (bool gm : {false, true}) {
                SCOPED_TRACE(fmt::format("second{} blast{} gm{}", second, blast, gm));
                const int rank = gm ? 11 : 7;
                const SpellId spell = blast ? SPELL_WATER_ICE_BLAST : SPELL_WATER_ICE_BOLT;
                const auto info = parser_consumers::parsed(fmt::format("{},{},{}", blast ? "Ice Blast" : "Ice Bolt", gm ? "GM" : "G", rank), second);
                ASSERT_EQ(second ? info.spell2Id : info.spell1Id, spell);
                ASSERT_EQ(second ? info.spell2SkillMastery : info.spell1SkillMastery, CombinedSkillValue(rank, MASTERY_GRANDMASTER));
                const int id = parser_consumers::row(game, info, 900);
                auto states = actorTapes.aiState(id);
                auto hp = charTapes.hp(0);
                const auto items = ore_test::ownedItems(*pParty);
                const int gold = pParty->GetGold();
                bool launched = false;
                test.startTaping();
                game.tick(); // Seed the observer before querying delta; ordinary AI still owns action timing.
                ASSERT_EQ(hp, tape(parser_consumers::health));
                for (int frame = 0; frame < 1200 && hp.delta() == 0; ++frame) {
                    game.tick();
                    if (hp.delta() < 0)
                        break; // The impact is observed below; do not classify stationary explosion frames as flight.
                    for (const auto &sprite : pSpriteObjects) {
                        if (!sprite.uObjectDescID || sprite.spell_caster_pid != Pid::actor(id))
                            continue;
                        EXPECT_EQ(sprite.uSpellID, spell);
                        EXPECT_EQ(sprite.spell_level, rank);
                        EXPECT_EQ(sprite.spellCasterAbility, second ? ABILITY_SPELL2 : ABILITY_SPELL1);
                        // This native NPC projectile stores NONE, not the parsed mastery. Haste above observes GM.
                        EXPECT_EQ(sprite.spell_skill, MASTERY_NONE);
                        EXPECT_GT(sprite.vVelocity.length(), 0);
                        launched = true;
                    }
                    if (launched)
                        pActors[id].aiState = Disabled; // Preserve the launched source row for actual collision damage.
                }
                test.stopTaping();
                EXPECT_CONTAINS(states, second ? AttackingRanged4 : AttackingRanged3);
                EXPECT_TRUE(launched);
                EXPECT_LT(hp.delta(), 0);
                EXPECT_GT(pParty->pCharacters[0].health, 0);
                EXPECT_EQ(pParty->pCharacters[0].mana, 17);
                EXPECT_EQ(pParty->GetGold(), gold);
                EXPECT_EQ(ore_test::ownedItems(*pParty), items);
                ++rows;
            }
        }
    }
    EXPECT_EQ(rows, 8);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_parsed_ice_projectile_rows", rows);
}

GAME_TEST(MM8ParserConsumers, ParsedEnergyEarthBodyAndPhysicalChannelsReachBothRealEnemyAttacksFromOneGame) {
    const bool oldActors = engine->config->debug.NoActors.value();
    const bool oldDamage = engine->config->debug.NoDamage.value();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoActors.setValue(oldActors); engine->config->debug.NoDamage.setValue(oldDamage));
    ASSERT_NO_FATAL_FAILURE(parser_consumers::begin(game));
    int rows = 0;
    for (bool second : {false, true}) {
        for (std::string_view token : {"Ener", "Earth", "Body", "Phys"}) {
            for (bool resistant : {false, true}) {
                SCOPED_TRACE(fmt::format("second{} token{} resistant{}", second, token, resistant));
                const DamageType channel = token == "Ener" ? DAMAGE_ENERGY : token == "Earth" ? DAMAGE_EARTH : token == "Body" ? DAMAGE_BODY : DAMAGE_PHYSICAL;
                const auto info = parser_consumers::parsed("0", second, token, true);
                ASSERT_EQ(second ? info.attack2Type : info.attack1Type, channel);
                const int id = parser_consumers::row(game, info, 200);
                auto &hero = pParty->pCharacters[0];
                if (resistant)
                    hero.sResEarthBase = hero.sResBodyBase = mm8::resistanceStorage(65000);
                const auto items = ore_test::ownedItems(*pParty);
                const int gold = pParty->GetGold();
                auto states = actorTapes.aiState(id);
                auto hp = charTapes.hp(0);
                parser_consumers::UpperRolls upper;
                RandomEngine *previous = grng;
                ScopeGuard restore([&] { grng = previous; });
                grng = &upper; // Declared hit and four-halving endpoints; no direct damage/attack routine.
                test.startTaping();
                game.tick(); // Seed the observer before querying delta; ordinary AI still owns action timing.
                ASSERT_EQ(hp, tape(parser_consumers::health));
                for (int frame = 0; frame < 1200 && hp.delta() == 0; ++frame)
                    game.tick();
                pActors[id].aiState = Disabled;
                test.stopTaping();
                EXPECT_CONTAINS(states, AttackingMelee);
                const int expected = resistant && (channel == DAMAGE_EARTH || channel == DAMAGE_BODY) ? 4 : 64;
                EXPECT_EQ(hp.delta(), -expected);
                EXPECT_EQ(hero.mana, 17);
                EXPECT_EQ(pParty->GetGold(), gold);
                EXPECT_EQ(ore_test::ownedItems(*pParty), items);
                ++rows;
            }
        }
    }
    EXPECT_EQ(rows, 16);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_parsed_attack_channel_rows", rows);
}
