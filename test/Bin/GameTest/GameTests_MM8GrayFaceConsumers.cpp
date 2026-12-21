#include <array>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8ChestTestHelpers.h"
#include "MM8GrayFaceOwnerTestHelpers.h"
#include "MM8EventSkillDoorTestHelpers.h"
#include "MM8ItemEffectTestHelpers.h"
#include "MM8OreTestHelpers.h"
#include "MM8PassiveEffectsTestHelpers.h"

#include "Engine/MM8/MM8Classes.h"
#include "Engine/Random/Random.h"
#include "Engine/Timer.h"
#include "Utility/ScopeGuard.h"

namespace gf_consumers {
class UpperRolls final : public RandomEngine {
 public:
    float randomFloat() override { return 0.5f; }
    int random(int hi) override { return hi - 1; }
    int peek(int hi) const override { return hi - 1; }
    void seed(int) override {}
};
} // namespace gf_consumers

GAME_TEST(MM8GrayFaceConsumers, AcidEnchantmentUsesBodyByDefaultAndNativeWaterOnlyWhenDisabledOnActualHits) {
    ASSERT_TRUE(engine->config->gameplay.FixMM8AcidEnchantment.value());
    const bool oldFix = engine->config->gameplay.FixMM8AcidEnchantment.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8AcidEnchantment.setValue(oldFix));
    ASSERT_NO_FATAL_FAILURE(effect_test::create(game));
    ASSERT_NO_FATAL_FAILURE(passive_test::emptySite(game));
    auto &hero = pParty->pCharacters[0];
    hero._stats[ATTRIBUTE_MIGHT] = 13;
    hero._stats[ATTRIBUTE_ACCURACY] = 200;
    hero._stats[ATTRIBUTE_SPEED] = 13;
    hero.setSkillValue(SKILL_ARMSMASTER, CombinedSkillValue::none());
    int rows = 0;
    for (bool fixed : {false, true}) {
        engine->config->gameplay.FixMM8AcidEnchantment.setValue(fixed);
        for (int enchantment : {15, 14}) {
            for (bool waterImmune : {false, true}) {
                for (bool bodyImmune : {false, true}) {
                    for (int state : {0, 1, 2}) { // Functional worn, broken worn, backpack.
                        SCOPED_TRACE(fmt::format("fixed{} enchant{} water{} body{} state{}", fixed, enchantment, waterImmune, bodyImmune, state));
                        ASSERT_NO_FATAL_FAILURE(effect_test::settle(game));
                        game.runGameRoutine([&] {
                            for (Actor &actor : pActors)
                                actor.aiState = Removed;
                            pParty->takeHoldingItem();
                            hero.inventory.clear();
                        });
                        Item source = effect_test::nativeItem(static_cast<ItemId>(1));
                        source.specialEnchantment = static_cast<ItemEnchantment>(enchantment);
                        if (state == 2) {
                            ASSERT_NO_FATAL_FAILURE(passive_test::equip(game, effect_test::nativeItem(static_cast<ItemId>(1))));
                            ASSERT_TRUE(hero.inventory.tryAdd(source));
                        } else {
                            ASSERT_NO_FATAL_FAILURE(passive_test::equip(game, source));
                            if (state == 1)
                                hero.inventory.entry(ITEM_SLOT_MAIN_HAND)->SetBroken();
                        }
                        const Vec3f forward(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
                        const int id = game.spawnMonster(pParty->pos + forward * 250, static_cast<MonsterId>(4),
                            SPAWN_DUMMY | SPAWN_NO_RESISTANCES)->id;
                        pActors[id].hp = 10000;
                        pActors[id].monsterInfo.ac = 0;
                        pActors[id].monsterInfo.resPhysical = 200; // Isolate the actual enchantment consumer.
                        pActors[id].monsterInfo.resWater = waterImmune ? 200 : 0;
                        pActors[id].monsterInfo.resBody = bodyImmune ? 200 : 0;
                        const int nominal = enchantment == 15 ? 12 : 8;
                        const bool usesBody = enchantment != 15 || fixed;
                        const int expected = state != 0 || (usesBody ? bodyImmune : waterImmune) ? 0 : nominal;
                        const auto owned = ore_test::ownedItems(*pParty);
                        const int mana = hero.mana;
                        auto hp = actorTapes.hp(id);
                        auto recovery = charTapes.isRecovering(0);
                        gf_consumers::UpperRolls upper;
                        RandomEngine *previous = grng;
                        ScopeGuard restore([&] { grng = previous; });
                        grng = &upper; // Declared to-hit/damage endpoints, not a bypass of ordinary A input.
                        game.pointMouseAtActor(id);
                        test.startTaping();
                        game.tick();
                        game.pressAndReleaseKey(PlatformKey::KEY_A);
                        game.tick(2);
                        test.stopTaping();
                        if (expected) {
                            EXPECT_EQ(hp, tape(10000, 10000 - expected));
                        } else {
                            EXPECT_EQ(hp, tape(10000));
                        }
                        EXPECT_CONTAINS(recovery, true);
                        EXPECT_EQ(hero.mana, mana);
                        EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
                        ++rows;
                    }
                }
            }
        }
    }
    EXPECT_EQ(rows, 48);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_acid_venom_rows", rows);
}

GAME_TEST(MM8GrayFaceConsumers, NativeVampireMindImmunityNegatesActualEventDamageWithoutChangingOtherClassesOrSchools) {
    ASSERT_TRUE(engine->config->gameplay.FixMM8VampireMindImmunity.value());
    const bool oldFix = engine->config->gameplay.FixMM8VampireMindImmunity.value();
    const bool oldDamage = engine->config->debug.NoDamage.value();
    const bool oldActors = engine->config->debug.NoActors.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8VampireMindImmunity.setValue(oldFix);
        engine->config->debug.NoDamage.setValue(oldDamage); engine->config->debug.NoActors.setValue(oldActors));
    engine->config->debug.NoActors.setValue(false);
    ASSERT_NO_FATAL_FAILURE(mm8_owner_test::create(game));
    engine->config->debug.NoDamage.setValue(true); // Placement protection only; measured damage below is enabled.
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, pMapTable->GetMapInfo("d05.blv")));
    ASSERT_NO_FATAL_FAILURE(mm8_owner_test::quiesceOriginalActors(game));
    engine->config->debug.NoActors.setValue(true);
    const auto host = event_fix_test::findHost(game); // Use supported native floor geometry, not a guessed pose.
    engine->config->debug.NoDamage.setValue(false);
    auto &hero = pParty->pCharacters[0];
    int rows = 0;
    for (bool fixed : {false, true}) {
        engine->config->gameplay.FixMM8VampireMindImmunity.setValue(fixed);
        for (Class clazz : {CLASS_MM8_VAMPIRE, CLASS_MM8_NOSFERATU, CLASS_MM8_LICH, CLASS_MM8_KNIGHT}) {
            for (DamageType type : {DAMAGE_MIND, DAMAGE_BODY, DAMAGE_FIRE}) {
                for (bool high : {false, true}) {
                    SCOPED_TRACE(fmt::format("fixed{} class{} type{} high{}", fixed, std::to_underlying(clazz), std::to_underlying(type), high));
                    mm8_owner_test::clearBaseResistanceFixture(hero);
                    hero.classType = clazz; // Native identity, never a registered form or naturally acquired promotion.
                    hero.conditions.resetAll();
                    hero.health = 1000;
                    hero.mana = 17;
                    hero.timeToRecovery = 0_ticks;
                    if (high) {
                        hero.sResMindBase = hero.sResBodyBase = hero.sResFireBase = mm8::resistanceStorage(65000);
                    }
                    const bool vampire = clazz == CLASS_MM8_VAMPIRE || clazz == CLASS_MM8_NOSFERATU;
                    const bool lich = clazz == CLASS_MM8_LICH;
                    const bool immune = (lich && (high || type != DAMAGE_FIRE)) || (fixed && vampire && type == DAMAGE_MIND);
                    const bool resisted = high || (vampire && type == DAMAGE_MIND) || (lich && type != DAMAGE_FIRE);
                    const int expected = immune ? 0 : resisted ? 4 : 64;
                    mm8_owner_test::LocalProgram source(game, mm8_owner_test::record(host.event, 0, EVENT_ReceiveDamage,
                        {0, static_cast<int>(type), 64, 0, 0, 0}) + mm8_owner_test::exit(host.event, 1));
                    const auto owned = ore_test::ownedItems(*pParty);
                    const auto quests = pParty->_questBits;
                    auto hp = charTapes.hp(0);
                    gf_consumers::UpperRolls upper;
                    RandomEngine *previous = grng;
                    ScopeGuard restore([&] { grng = previous; });
                    grng = &upper; // Upper resistance draws ensure all four native halvings when not immune.
                    test.startTaping();
                    game.tick();
                    ASSERT_NO_FATAL_FAILURE(event_fix_test::click(game, host)); // Actual face and original-dialect ReceiveDamage.
                    test.stopTaping();
                    if (expected) {
                        EXPECT_EQ(hp, tape(1000, 1000 - expected));
                    } else {
                        EXPECT_EQ(hp, tape(1000));
                    }
                    EXPECT_EQ(hero.mana, 17);
                    EXPECT_EQ(hero.GetMajorConditionIdx(), CONDITION_GOOD);
                    EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
                    EXPECT_EQ(pParty->_questBits, quests);
                    ++rows;
                }
            }
        }
    }
    EXPECT_EQ(rows, 48);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_native_mind_damage_rows", rows);
}
