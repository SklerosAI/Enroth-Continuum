#include <algorithm>
#include <array>
#include <utility>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/Item.h"
#include "Engine/Party.h"
#include "Engine/Random/Random.h"

namespace {

void applyWaterDamageTick() {
    pParty->uFlags |= PARTY_FLAG_WATER_DAMAGE;
    pParty->_6FC_water_lava_timer = Time();
    _494035_timed_effects__water_walking_damage__etc(1_ticks);
}

} // namespace

GAME_TEST(MM7ItemEffects, CompositeEnchantmentsSupplyDamageAndExpireNormally) {
    game.startNewGame();
    for (ItemEnchantment enchantment : {ITEM_ENCHANTMENT_ASSASINS, ITEM_ENCHANTMENT_BARBARIANS}) {
        Item weapon(ITEM_BROADSWORD);
        weapon.specialEnchantment = enchantment;
        bool sawMinimum = false;
        bool sawMaximum = false;
        for (int seed = 0; seed < 128; ++seed) {
            grng->seed(seed);
            DamageType type = DAMAGE_FIRE;
            bool drains = true;
            int damage = weapon._439DF3_get_additional_damage(&type, &drains);
            const bool assassin = enchantment == ITEM_ENCHANTMENT_ASSASINS;
            EXPECT_EQ(type, assassin ? DAMAGE_BODY : DAMAGE_WATER);
            EXPECT_GE(damage, assassin ? 5 : 6);
            EXPECT_LE(damage, assassin ? 5 : 8);
            EXPECT_FALSE(drains);
            sawMinimum |= damage == (assassin ? 5 : 6);
            sawMaximum |= damage == (assassin ? 5 : 8);
        }
        EXPECT_TRUE(sawMinimum);
        EXPECT_TRUE(sawMaximum);

        weapon.flags |= ITEM_TEMP_BONUS;
        weapon.enchantmentExpirationTime = pParty->GetPlayingTime() - 1_ticks;
        DamageType type = DAMAGE_BODY;
        bool drains = true;
        EXPECT_EQ(weapon._439DF3_get_additional_damage(&type, &drains), 0);
        EXPECT_EQ(weapon.specialEnchantment, ITEM_ENCHANTMENT_NULL);
        EXPECT_FALSE(weapon.flags & ITEM_TEMP_BONUS);
        EXPECT_FALSE(drains);
    }
}

GAME_TEST(MM7ItemEffects, CompositeEnchantmentsRetainDisarmAndArmorBonuses) {
    game.startNewGame();
    Character &character = pParty->pCharacters[0];
    character.inventory.clear();
    character.setSkillValue(SKILL_TRAP_DISARM, CombinedSkillValue(1, MASTERY_NOVICE));
    const int baseDisarm = character.getActualSkillValue(SKILL_TRAP_DISARM).level();
    const int baseArmor = character.GetActualAC();

    Item weapon(ITEM_BROADSWORD);
    weapon.specialEnchantment = ITEM_ENCHANTMENT_ASSASINS;
    character.inventory.equip(ITEM_SLOT_MAIN_HAND, weapon);
    EXPECT_EQ(character.getActualSkillValue(SKILL_TRAP_DISARM).level(), baseDisarm + 2);
    EXPECT_EQ(character.GetActualAC(), baseArmor);

    character.inventory.clear();
    weapon.specialEnchantment = ITEM_ENCHANTMENT_BARBARIANS;
    character.inventory.equip(ITEM_SLOT_MAIN_HAND, weapon);
    EXPECT_EQ(character.GetActualAC(), baseArmor + 5);
    EXPECT_EQ(character.getActualSkillValue(SKILL_TRAP_DISARM).level(), baseDisarm);
}

GAME_TEST(MM7ItemEffects, CompositeDamageRespectsImmunityAndFunctionalEquipment) {
    game.startNewGame();
    ASSERT_GT(pActors.size(), 10u);
    Character &character = pParty->pCharacters[0];
    character.classType = CLASS_KNIGHT;
    Actor &target = pActors[10];
    target.monsterInfo.resPhysical = 200;
    for (ItemEnchantment enchantment : {ITEM_ENCHANTMENT_ASSASINS, ITEM_ENCHANTMENT_BARBARIANS}) {
        for (int state : {0, 1, 2, 3}) { // Functional, resisted, broken, in backpack.
            SCOPED_TRACE(fmt::format("enchantment={}, state={}", std::to_underlying(enchantment), state));
            character.inventory.clear();
            Item weapon(ITEM_BROADSWORD);
            weapon.specialEnchantment = enchantment;
            if (state == 2)
                weapon.flags |= ITEM_BROKEN;
            if (state == 3)
                character.inventory.add(weapon);
            else
                character.inventory.equip(ITEM_SLOT_MAIN_HAND, weapon);
            target.monsterInfo.resBody = state == 1 ? 200 : 0;
            target.monsterInfo.resWater = state == 1 ? 200 : 0;
            int maximumDamage = 0;
            for (int attempt = 0; attempt < 128; ++attempt) {
                grng->seed(attempt);
                target.aiState = Standing;
                target.hp = 10000;
                (void) Actor::DamageMonsterFromParty(Pid(OBJECT_Character, 0), 10, Vec3f());
                int damage = 10000 - target.hp;
                if (state != 0) {
                    EXPECT_EQ(damage, 0);
                } else if (enchantment == ITEM_ENCHANTMENT_ASSASINS) {
                    EXPECT_TRUE(damage == 0 || damage == 5);
                } else {
                    EXPECT_TRUE(damage == 0 || (damage >= 6 && damage <= 8));
                }
                maximumDamage = std::max(maximumDamage, damage);
            }
            if (state == 0)
                EXPECT_GE(maximumDamage, enchantment == ITEM_ENCHANTMENT_ASSASINS ? 5 : 6);
        }
    }
}

GAME_TEST(MM7ItemEffects, SheepBlocksHostileSleepButKeepsForcedSleepAndEquipmentRules) {
    game.startNewGame();
    Character &character = pParty->pCharacters[0];
    for (int state : {0, 1, 2}) { // Functional, broken, backpack.
        character.inventory.clear();
        character.conditions.resetAll();
        Item cloak(ITEM_ARTIFACT_CLOAK_OF_THE_SHEEP);
        if (state == 1)
            cloak.flags |= ITEM_BROKEN;
        if (state == 2)
            character.inventory.add(cloak);
        else
            character.inventory.equip(ITEM_SLOT_CLOAK, cloak);
        character.SetCondition(CONDITION_SLEEP, true);
        EXPECT_EQ(character.conditions.has(CONDITION_SLEEP), state != 0);
        character.conditions.reset(CONDITION_SLEEP);
        character.SetCondition(CONDITION_SLEEP, false); // Rest and other forced sleep remain possible.
        EXPECT_TRUE(character.conditions.has(CONDITION_SLEEP));
    }
}

GAME_TEST(MM7ItemEffects, LadyEscortProtectsOnlyFunctionalWearerFromWaterDamage) {
    game.startNewGame();
    for (int state : {0, 1, 2}) { // Functional, broken, backpack.
        for (Character &character : pParty->pCharacters) {
            character.inventory.clear();
            character.conditions.resetAll();
            character.sResFireBase = 0;
            character.health = character.GetMaxHealth();
        }
        Item ring(ITEM_ARTIFACT_LADYS_ESCORT);
        if (state == 1)
            ring.flags |= ITEM_BROKEN;
        if (state == 2)
            pParty->pCharacters[0].inventory.add(ring);
        else
            pParty->pCharacters[0].inventory.equip(ITEM_SLOT_RING1, ring);

        Item control(ITEM_BRASS_RING);
        control.specialEnchantment = ITEM_ENCHANTMENT_OF_WATER_WALKING;
        pParty->pCharacters[1].inventory.equip(ITEM_SLOT_RING1, control);
        std::array<int, 4> before;
        for (int i = 0; i < 4; ++i)
            before[i] = pParty->pCharacters[i].health;
        ASSERT_FALSE(pParty->WaterWalkActive());
        applyWaterDamageTick();
        EXPECT_FALSE(pParty->WaterWalkActive());
        if (state == 0)
            EXPECT_EQ(pParty->pCharacters[0].health, before[0]);
        else
            EXPECT_LT(pParty->pCharacters[0].health, before[0]);
        EXPECT_EQ(pParty->pCharacters[1].health, before[1]); // Existing enchantment still works.
        EXPECT_LT(pParty->pCharacters[2].health, before[2]); // No party-wide protection.
        EXPECT_LT(pParty->pCharacters[3].health, before[3]);
    }
}

GAME_TEST(MM7ItemEffects, ElfbaneMatchesElfSlayingWithoutAffectingOtherTargets) {
    game.startNewGame();
    Character &character = pParty->pCharacters[0];
    Item weapon(ITEM_ARTIFACT_ELFBANE);
    for (MonsterId target : {MONSTER_ELF_ARCHER_A, MONSTER_ELF_SPEARMAN_C, MONSTER_RAT_A}) {
        for (int seed = 0; seed < 64; ++seed) {
            weapon.specialEnchantment = ITEM_ENCHANTMENT_ELF_SLAYING;
            grng->seed(seed);
            int expected = character.CalculateMeleeDmgToEnemyWithWeapon(&weapon, target, false);
            weapon.specialEnchantment = ITEM_ENCHANTMENT_NULL;
            grng->seed(seed);
            EXPECT_EQ(character.CalculateMeleeDmgToEnemyWithWeapon(&weapon, target, false), expected);
        }
    }

    character.inventory.clear();
    InventoryEntry equipped = character.inventory.equip(ITEM_SLOT_MAIN_HAND, weapon);
    ASSERT_TRUE(equipped);
    for (int seed = 0; seed < 64; ++seed) {
        grng->seed(seed);
        int ordinary = character.CalculateMeleeDamageTo(true, true, MONSTER_RAT_A);
        grng->seed(seed);
        EXPECT_EQ(character.CalculateMeleeDamageTo(true, true, MONSTER_ELF_ARCHER_A), ordinary * 2);
    }
    equipped->flags |= ITEM_BROKEN;
    grng->seed(42);
    int broken = character.CalculateMeleeDamageTo(true, true, MONSTER_RAT_A);
    grng->seed(42);
    EXPECT_EQ(character.CalculateMeleeDamageTo(true, true, MONSTER_ELF_ARCHER_A), broken);
}
