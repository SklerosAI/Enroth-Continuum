#include <charconv>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8FortuneTestHelpers.h"

#include "Engine/Graphics/Indoor.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Objects/MonsterEnumFunctions.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/ObjectTable.h"
#include "Utility/ScopeGuard.h"
#include "Utility/String/Ascii.h"
#include "Utility/Math/TrigLut.h"

namespace {
struct AliasSource {
    MonsterId id = MONSTER_INVALID;
    Blob canonical;
};

static AliasSource aliasSource(const Blob &source, std::string_view alias, std::string_view canonical) {
    const std::string raw(source.str());
    for (size_t start = 0; start < raw.size();) {
        const size_t newline = raw.find('\n', start);
        const size_t end = newline == std::string::npos ? raw.size() : newline;
        std::vector<std::pair<size_t, size_t>> cells;
        for (size_t cell = start; cell <= end;) {
            const size_t tab = raw.find('\t', cell);
            const size_t stop = tab == std::string::npos || tab > end ? end : tab;
            cells.emplace_back(cell, stop - cell);
            if (stop == end)
                break;
            cell = stop + 1;
        }
        if (cells.size() > 23) {
            const auto [offset, length] = cells[23];
            if (ascii::noCaseEquals(std::string_view(raw).substr(offset, length), alias)) {
                int nativeId = 0;
                const auto [idStart, idLength] = cells[0];
                const auto parsed = std::from_chars(raw.data() + idStart, raw.data() + idStart + idLength, nativeId);
                if (parsed.ec == std::errc() && parsed.ptr == raw.data() + idStart + idLength) {
                    std::string control = raw;
                    control.replace(offset, length, canonical);
                    return {static_cast<MonsterId>(nativeId), Blob::fromString(std::move(control))};
                }
            }
        }
        if (newline == std::string::npos)
            break;
        start = newline + 1;
    }
    return {};
}
} // namespace

GAME_TEST(MM8MissileAliases, StartupParsedOriginalAttackTwoAliasesReachRealWindupFlightAndContact) {
    const bool previous = engine->config->gameplay.FixMonsterMissiles.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMonsterMissiles.setValue(previous));
    struct Alias { const char *token; const char *canonical; int code; };
    for (const auto &alias : {Alias{"FireAr", "ARROWF", 2}, Alias{"Rock", "EARTH", 6}}) {
        for (bool fixed : {true, false}) {
            for (bool canonical : {false, true}) {
                SCOPED_TRACE(fmt::format("alias={} fixed={} canonical={}", alias.token, fixed, canonical));
                test.prepareForNextTest();
                ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
                engine->config->debug.NoActors.setValue(true);
                game.teleportTo(pMapTable->GetMapInfo("pbp.odm"), {13858, -19595, 1}, 90);
                engine->config->debug.NoActors.setValue(false);
                engine->config->debug.NoDamage.setValue(false);
                engine->config->gameplay.FixMonsterMissiles.setValue(fixed);
                const Blob original = engine->resources()->eventsData("monsters.txt");
                const auto source = aliasSource(original, alias.token, alias.canonical);
                ASSERT_NE(source.id, MONSTER_INVALID);
                MonsterStats parsed;
                parsed.Initialize(canonical ? source.canonical : original, GameTitle::MM8); // Exact startup wrapper and option.
                MonsterStats control;
                control.Initialize(source.canonical, GameTitle::MM8);
                const auto &row = parsed.infos[source.id];
                const bool launches = fixed || canonical;
                ASSERT_GT(row.attack2Chance, 0);
                EXPECT_EQ(std::to_underlying(control.infos[source.id].attack2MissileType), alias.code);
                EXPECT_EQ(row.attack2MissileType, launches ? control.infos[source.id].attack2MissileType : MONSTER_PROJECTILE_NONE);
                EXPECT_EQ(row.attack2Type, control.infos[source.id].attack2Type); // Visual alias does not select the damage school.
                const Vec3f facing(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
                const int actor = game.spawnMonster(pParty->pos + facing * 900, source.id, SPAWN_STATIONARY)->id;
                auto &attacker = pActors[actor];
                attacker.monsterInfo = row; // All projectile fields come from parsing the original row or one-cell control.
                attacker.monsterInfo.attack2Chance = 100; // Declared attack-2 choice, stationary placement and durable target.
                attacker.monsterInfo.spell1UseChance = 0;
                attacker.monsterInfo.spell2UseChance = 0;
                attacker.monsterInfo.movementType = MONSTER_MOVEMENT_TYPE_STATIONARY;
                attacker.monsterInfo.hostilityType = HOSTILITY_LONG;
                attacker.monsterInfo.aiType = MONSTER_AI_AGGRESSIVE;
                attacker.monsterInfo.level = 100;
                attacker.hp = attacker.monsterInfo.hp;
                auto &hero = pParty->pCharacters[0];
                hero.health = 100000;
                hero.inventory.clear();
                hero._stats[ATTRIBUTE_ENDURANCE] = 100;
                ASSERT_TRUE(Check_LineOfSight(attacker.pos + Vec3f(0, 0, attacker.height * .75f), pParty->pos + Vec3f(0, 0, 64)));
                auto hp = charTapes.hp(0);
                auto state = actorTapes.aiState(actor);
                auto flights = tapes.custom([actor] {
                    std::vector<SpriteId> result;
                    for (const auto &sprite : pSpriteObjects) {
                        if (!sprite.uObjectDescID || sprite.spell_caster_pid != Pid::actor(actor))
                            continue;
                        EXPECT_EQ(sprite.spellCasterAbility, ABILITY_ATTACK2);
                        EXPECT_EQ(sprite.uSpellID, SPELL_NONE);
                        EXPECT_GT(pObjectTable->pObjects[sprite.uObjectDescID].uSpeed, 0);
                        EXPECT_GT(sprite.vVelocity.length(), 0);
                        result.push_back(sprite.spriteId);
                    }
                    return result;
                });
                test.startTaping();
                game.tick();
                for (int frame = 0; frame < 800 && hp.delta() == 0; ++frame)
                    game.tick();
                if (launches) {
                    EXPECT_CONTAINS(state, AttackingRanged2);
                    EXPECT_CONTAINS(flights.flatten(), spriteForMonsterProjectile(control.infos[source.id].attack2MissileType));
                    EXPECT_LT(hp.delta(), 0);
                    EXPECT_GT(hero.health, 0);
                } else {
                    EXPECT_FALSE(state.contains(AttackingRanged2));
                    EXPECT_TRUE(flights.flatten().empty());
                    EXPECT_EQ(hp.delta(), 0);
                }
                test.stopTaping();
            }
        }
    }
}
