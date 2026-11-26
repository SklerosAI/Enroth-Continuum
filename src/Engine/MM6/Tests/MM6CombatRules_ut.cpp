#include <algorithm>
#include <memory>
#include <stdexcept>
#include <utility>

#include "Testing/Unit/UnitTest.h"

#include "Engine/MM6/MM6ArtifactEffects.h"
#include "Engine/MM6/MM6CombatRules.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Party.h"

#include "Library/Random/SequentialRandomEngine.h"

static void setResistances(Character *character) {
    character->sResFireBase = 1;
    character->sResFireBonus = 2;
    character->sResAirBase = 4;
    character->sResAirBonus = 8;
    character->sResWaterBase = 16;
    character->sResWaterBonus = 32;
    character->sResBodyBase = 64;
    character->sResBodyBonus = 128;
    character->sResMagicBase = 256;
    character->sResMagicBonus = 512;
    character->sResEarthBase = 1000;
    character->sResEarthBonus = 1000;
}

UNIT_TEST(MM6CombatRules, EachChannelReadsItsOwnResistance) {
    // MM6 characters used to refuse Poison, Magic and Energy damage. Each channel reads its own resistance, Magic
    // without the Enchanter, and Energy has none.
    Character character;
    setResistances(&character);
    auto party = std::make_unique<Party>();

    EXPECT_EQ(mm6::characterResistance(character, DAMAGE_FIRE, *party, 0), 3);
    EXPECT_EQ(mm6::characterResistance(character, DAMAGE_AIR, *party, 0), 12);
    EXPECT_EQ(mm6::characterResistance(character, DAMAGE_WATER, *party, 0), 48);
    EXPECT_EQ(mm6::characterResistance(character, DAMAGE_EARTH, *party, 0), 192);
    EXPECT_EQ(mm6::characterResistance(character, DAMAGE_MAGIC, *party, 0), 768);
    EXPECT_EQ(mm6::characterResistance(character, DAMAGE_ENERGY, *party, 0), 0);

    EXPECT_EQ(mm6::characterResistance(character, DAMAGE_FIRE, *party, 20), 23);
    EXPECT_EQ(mm6::characterResistance(character, DAMAGE_AIR, *party, 20), 32);
    EXPECT_EQ(mm6::characterResistance(character, DAMAGE_WATER, *party, 20), 68);
    EXPECT_EQ(mm6::characterResistance(character, DAMAGE_EARTH, *party, 20), 212);
    EXPECT_EQ(mm6::characterResistance(character, DAMAGE_MAGIC, *party, 20), 768);
    EXPECT_EQ(mm6::characterResistance(character, DAMAGE_ENERGY, *party, 20), 0);

    EXPECT_THROW(mm6::characterResistance(character, DAMAGE_PHYSICAL, *party, 0), std::runtime_error);
    EXPECT_THROW(mm6::characterResistance(character, DAMAGE_MIND, *party, 0), std::runtime_error);
}

UNIT_TEST(MM6CombatRules, PartyProtectionAddsToItsChannel) {
    // Each party protection buff adds its power to one channel, and Energy stays unresisted.
    Character character;
    auto party = std::make_unique<Party>();
    party->pPartyBuffs[PARTY_BUFF_RESIST_FIRE].power = 1;
    party->pPartyBuffs[PARTY_BUFF_RESIST_AIR].power = 2;
    party->pPartyBuffs[PARTY_BUFF_RESIST_WATER].power = 4;
    party->pPartyBuffs[PARTY_BUFF_RESIST_BODY].power = 8;
    party->pPartyBuffs[PARTY_BUFF_PROTECTION_FROM_MAGIC].power = 16;
    party->pPartyBuffs[PARTY_BUFF_RESIST_EARTH].power = 1000;

    EXPECT_EQ(mm6::characterResistance(character, DAMAGE_FIRE, *party, 0), 1);
    EXPECT_EQ(mm6::characterResistance(character, DAMAGE_AIR, *party, 0), 2);
    EXPECT_EQ(mm6::characterResistance(character, DAMAGE_WATER, *party, 0), 4);
    EXPECT_EQ(mm6::characterResistance(character, DAMAGE_EARTH, *party, 0), 8);
    EXPECT_EQ(mm6::characterResistance(character, DAMAGE_MAGIC, *party, 0), 16);
    EXPECT_EQ(mm6::characterResistance(character, DAMAGE_ENERGY, *party, 0), 0);
}

UNIT_TEST(MM6CombatRules, ResistanceRollHalvesUpToFourTimes) {
    // Each roll at or above 30 out of luck bonus plus resistance plus 30 halves the hit, the first lower roll stops it.
    SequentialRandomEngine rng;

    rng.seed(29);
    EXPECT_EQ(mm6::resistedDamage(100, 0, 30, rng), 6);
    EXPECT_EQ(rng.state(), 33);

    rng.seed(59);
    EXPECT_EQ(mm6::resistedDamage(100, 1, 30, rng), 50);
    EXPECT_EQ(rng.state(), 61);

    rng.seed(28);
    EXPECT_EQ(mm6::resistedDamage(100, 0, 30, rng), 100);
    EXPECT_EQ(rng.state(), 29);
}

UNIT_TEST(MM6CombatRules, ResistanceRollRunsWithoutLuckOrResistance) {
    // With nothing to add the roll can't reach 30, but it still draws once. A negative total skips the roll.
    SequentialRandomEngine rng;

    rng.seed(0);
    EXPECT_EQ(mm6::resistedDamage(100, 0, 0, rng), 100);
    EXPECT_EQ(rng.state(), 1);

    EXPECT_EQ(mm6::resistedDamage(100, 0, -30, rng), 100);
    EXPECT_EQ(rng.state(), 1);
}

UNIT_TEST(MM6CombatRules, MonsterResistanceReadsItsOwnColumn) {
    // Each damage kind rolls against its own MM6 monster resistance column, 200 or more is immunity without a roll,
    // and Energy rolls against nothing.
    MonsterInfo monster;
    monster.mm6Resistances = mm6::MonsterResistances{.fire = 200, .electricity = 30, .cold = 0, .poison = 0, .physical = 0, .magic = 30};
    SequentialRandomEngine rng;

    rng.seed(0);
    EXPECT_EQ(mm6::monsterIncomingDamage(monster, DAMAGE_FIRE, 100, rng), 0);
    EXPECT_EQ(rng.state(), 0);

    rng.seed(29);
    EXPECT_EQ(mm6::monsterIncomingDamage(monster, DAMAGE_MAGIC, 100, rng), 6);
    EXPECT_EQ(rng.state(), 33);

    rng.seed(29);
    EXPECT_EQ(mm6::monsterIncomingDamage(monster, DAMAGE_AIR, 100, rng), 6);
    EXPECT_EQ(rng.state(), 33);

    rng.seed(29);
    EXPECT_EQ(mm6::monsterIncomingDamage(monster, DAMAGE_WATER, 100, rng), 100);
    EXPECT_EQ(rng.state(), 30);

    rng.seed(29);
    EXPECT_EQ(mm6::monsterIncomingDamage(monster, DAMAGE_ENERGY, 100, rng), 100);
    EXPECT_EQ(rng.state(), 30);

    EXPECT_THROW(mm6::monsterIncomingDamage(monster, DAMAGE_MIND, 100, rng), std::runtime_error);
}

UNIT_TEST(MM6CombatRules, MonsterEffectRollAddsLevelToResistance) {
    // A stun lands when a roll below level plus resistance plus 30 stays under 30, and never at a resistance of 200.
    MonsterInfo monster;
    monster.level = 10;
    monster.mm6Resistances = mm6::MonsterResistances{.fire = 0, .electricity = 0, .cold = 0, .poison = 0, .physical = 0, .magic = 20};
    SequentialRandomEngine rng;

    rng.seed(28);
    EXPECT_TRUE(mm6::monsterFailsEffectRoll(monster, DAMAGE_MAGIC, rng));
    EXPECT_FALSE(mm6::monsterFailsEffectRoll(monster, DAMAGE_MAGIC, rng));
    rng.seed(59);
    EXPECT_TRUE(mm6::monsterFailsEffectRoll(monster, DAMAGE_MAGIC, rng));

    monster.mm6Resistances->magic = 200;
    rng.seed(0);
    EXPECT_FALSE(mm6::monsterFailsEffectRoll(monster, DAMAGE_MAGIC, rng));
    EXPECT_EQ(rng.state(), 0);
}

UNIT_TEST(MM6CombatRules, EnchantmentsRollTheirOwnElementAndRange) {
    // Weapon enchantments added no damage. Each rolls MM6.exe's range in its own channel, the poisons are fixed.
    struct Case {
        ItemEnchantment enchantment;
        DamageType type;
        int min;
        int max;
    };
    const Case cases[] = {
        {ITEM_ENCHANTMENT_OF_COLD, DAMAGE_WATER, 3, 4},
        {ITEM_ENCHANTMENT_OF_FROST, DAMAGE_WATER, 6, 8},
        {ITEM_ENCHANTMENT_OF_ICE, DAMAGE_WATER, 9, 12},
        {ITEM_ENCHANTMENT_OF_SPARKS, DAMAGE_AIR, 2, 5},
        {ITEM_ENCHANTMENT_OF_LIGHTNING, DAMAGE_AIR, 4, 10},
        {ITEM_ENCHANTMENT_OF_THUNDERBOLTS, DAMAGE_AIR, 6, 15},
        {ITEM_ENCHANTMENT_OF_FIRE, DAMAGE_FIRE, 1, 5},
        {ITEM_ENCHANTMENT_OF_FLAME, DAMAGE_FIRE, 2, 12},
        {ITEM_ENCHANTMENT_OF_INFERNOS, DAMAGE_FIRE, 16, 18},
        {ITEM_ENCHANTMENT_OF_POISON, DAMAGE_EARTH, 5, 5},
        {ITEM_ENCHANTMENT_OF_VENOM, DAMAGE_EARTH, 8, 8},
        {ITEM_ENCHANTMENT_OF_ACID, DAMAGE_EARTH, 12, 12},
        {ITEM_ENCHANTMENT_OF_DRAGON, DAMAGE_FIRE, 10, 20},
    };
    SequentialRandomEngine rng;
    for (const Case &c : cases) {
        int min = 1000;
        int max = 0;
        for (int i = 0; i < 100; i++) {
            const mm6::EnchantmentDamage damage = mm6::enchantmentDamage(c.enchantment, rng);
            EXPECT_EQ(damage.type, c.type);
            min = std::min(min, damage.damage);
            max = std::max(max, damage.damage);
        }
        EXPECT_EQ(min, c.min) << std::to_underlying(c.enchantment);
        EXPECT_EQ(max, c.max) << std::to_underlying(c.enchantment);
    }
    for (ItemEnchantment enchantment : {ITEM_ENCHANTMENT_NULL, ITEM_ENCHANTMENT_OF_CARNAGE, ITEM_ENCHANTMENT_VAMPIRIC, ITEM_ENCHANTMENT_OF_FORCE,
                                        ITEM_ENCHANTMENT_DEMON_SLAYING, ITEM_ENCHANTMENT_ANTIQUE, ITEM_ENCHANTMENT_SWIFT})
        EXPECT_EQ(mm6::enchantmentDamage(enchantment, rng).damage, 0);
    EXPECT_TRUE(mm6::enchantmentDrainsLife(ITEM_ENCHANTMENT_VAMPIRIC));
    EXPECT_TRUE(mm6::enchantmentDrainsLife(ITEM_ENCHANTMENT_OF_DARKNESS));
    EXPECT_FALSE(mm6::enchantmentDrainsLife(ITEM_ENCHANTMENT_SWIFT));
}
