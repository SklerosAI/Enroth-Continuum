#include <array>

#include "Testing/Game/GameTest.h"
#include "MM8PassiveEffectsTestHelpers.h"

namespace {
void oneSpecial(EngineController &game, const TestMultiTape<MonsterSpecialAttack> &specials, MonsterSpecialAttack expected) {
    const size_t before = specials.flatten().size();
    for (int frame = 0; frame < 6000 && specials.flatten().size() == before; ++frame)
        game.tick();
    const auto calls = specials.flatten();
    ASSERT_EQ(calls.size(), before + 1);
    EXPECT_EQ(calls.back(), expected); // Real native AI completion, hit, chance and saving-throw consumer.
}

void encounter(EngineController &game, const TestMultiTape<MonsterSpecialAttack> &specials,
        MonsterSpecialAttack attack, Condition condition, int gear, bool broken, bool inBag, bool protectedTarget) {
    auto &hero = pParty->pCharacters[0];
    ASSERT_NO_FATAL_FAILURE(passive_test::combatVictim());
    ASSERT_NO_FATAL_FAILURE(effect_test::settle(game));
    hero.inventory.clear();
    pParty->pPartyBuffs[PARTY_BUFF_PROTECTION_FROM_MAGIC].Reset(); // Declared absence fixture, not a dispel action.
    if (gear) {
        Item item = effect_test::nativeItem(static_cast<ItemId>(gear));
        if (inBag)
            ASSERT_TRUE(hero.inventory.tryAdd(item));
        else
            ASSERT_NO_FATAL_FAILURE(passive_test::equip(game, item));
        if (broken)
            hero.inventory.find(item.itemId)->SetBroken();
    }
    const auto owned = ore_test::ownedItems(*pParty);
    const auto identity = pParty->pCharacters.mm8BindingForRoster(0).instanceId;
    ASSERT_EQ(hero.GetActualResistance(ATTRIBUTE_RESIST_BODY), 0);
    ASSERT_EQ(hero.GetActualResistance(ATTRIBUTE_RESIST_MIND), 0);
    ASSERT_EQ(hero.GetActualResistance(ATTRIBUTE_RESIST_EARTH), 0);
    const int actor = passive_test::spawnSpecial(game, attack);
    for (int attempt = 0; attempt < 3 && !hero.conditions.has(condition); ++attempt)
        ASSERT_NO_FATAL_FAILURE(oneSpecial(game, specials, attack));
    EXPECT_EQ(hero.conditions.has(condition), !protectedTarget);
    EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
    EXPECT_EQ(pParty->pCharacters.mm8BindingForRoster(0).instanceId, identity);
    pActors[actor].aiState = Removed;
    hero.conditions = {}; // Declared episode cleanup after assertions, before a later frame can resolve solo incapacity.
}

void castProtection(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(passive_test::combatVictim());
    ASSERT_NO_FATAL_FAILURE(effect_test::settle(game));
    auto &hero = pParty->pCharacters[0];
    ASSERT_GE(hero.maxSkillMastery(SKILL_BODY), MASTERY_MASTER);
    hero.setSkillValue(SKILL_BODY, CombinedSkillValue(7, MASTERY_MASTER));
    hero.setSpellKnown(SPELL_BODY_PROTECTION_FROM_MAGIC); // Declared legal learned/trained prerequisite, actual book pays mana.
    hero.uLevel = 40;
    hero.mana = hero.GetMaxMana();
    const int mana = hero.mana;
    game.castSpell(0, SPELL_BODY_PROTECTION_FROM_MAGIC);
    game.tick();
    ASSERT_TRUE(pParty->pPartyBuffs[PARTY_BUFF_PROTECTION_FROM_MAGIC].Active());
    EXPECT_EQ(pParty->pPartyBuffs[PARTY_BUFF_PROTECTION_FROM_MAGIC].power, 7);
    EXPECT_EQ(hero.mana, mana - pSpellDatas[SPELL_BODY_PROTECTION_FROM_MAGIC].mana_per_skill[MASTERY_MASTER]);
    EXPECT_GT(hero.timeToRecovery, 0_ticks);
    ASSERT_NO_FATAL_FAILURE(effect_test::settle(game));
}
} // namespace

GAME_TEST(MM8ConditionEquipment, NativeArtifactsBlockRealOriginalEnemySpecialsWithoutMm7IdentityLeaks) {
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    ASSERT_NO_FATAL_FAILURE(passive_test::emptySite(game));
    auto specials = tapes.specialAttacks();
    test.startTaping();
    game.tick();
    struct Case { MonsterSpecialAttack special; Condition condition; int nativeGear; int alias; };
    const std::array<Case, 4> cases = {{{SPECIAL_ATTACK_POISON_SEVERE, CONDITION_POISON_SEVERE, 511, 530},
        {SPECIAL_ATTACK_DISEASE_SEVERE, CONDITION_DISEASE_SEVERE, 511, 505},
        {SPECIAL_ATTACK_PARALYZED, CONDITION_PARALYZED, 534, 507},
        {SPECIAL_ATTACK_PETRIFIED, CONDITION_PETRIFIED, 534, 520}}};
    for (const auto &row : cases) {
        SCOPED_TRACE(static_cast<int>(row.condition));
        ASSERT_NO_FATAL_FAILURE(encounter(game, specials, row.special, row.condition, 0, false, false, false));
        ASSERT_NO_FATAL_FAILURE(encounter(game, specials, row.special, row.condition, row.nativeGear, false, false, true));
        ASSERT_NO_FATAL_FAILURE(encounter(game, specials, row.special, row.condition, row.nativeGear, true, false, false));
        ASSERT_NO_FATAL_FAILURE(encounter(game, specials, row.special, row.condition, row.nativeGear, false, true, false));
        ASSERT_NO_FATAL_FAILURE(encounter(game, specials, row.special, row.condition, row.alias, false, false, false));
    }
    // Original MM8 has no authored Sleep/Fear special-attack rows. Their exact native equipment dispatch is covered
    // by independent rule units, not a newly invented monster or a claim of natural campaign exposure.
}

GAME_TEST(MM8ProtectionPoison, ActualProtectionChargesKeepCorrectedDefaultAndVerifiedNativePoisonPolicyDistinct) {
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, CLASS_MM8_CLERIC));
    ASSERT_NO_FATAL_FAILURE(passive_test::emptySite(game));
    ASSERT_TRUE(engine->config->gameplay.FixMM8ProtectionFromMagicPoison.value());
    auto specials = tapes.specialAttacks();
    test.startTaping();
    game.tick();
    const std::array attacks = {SPECIAL_ATTACK_POISON_WEAK, SPECIAL_ATTACK_POISON_MEDIUM, SPECIAL_ATTACK_POISON_SEVERE};
    const std::array conditions = {CONDITION_POISON_WEAK, CONDITION_POISON_MEDIUM, CONDITION_POISON_SEVERE};
    auto &hero = pParty->pCharacters[0];
    for (bool fixed : {true, false})
        for (bool gear : {false, true})
            for (int severity = 0; severity < 3; ++severity) {
                SCOPED_TRACE(fixed);
                SCOPED_TRACE(gear);
                SCOPED_TRACE(severity);
                ASSERT_NO_FATAL_FAILURE(passive_test::combatVictim());
                ASSERT_NO_FATAL_FAILURE(effect_test::settle(game));
                hero.inventory.clear();
                if (gear)
                    ASSERT_NO_FATAL_FAILURE(passive_test::equip(game, effect_test::nativeItem(static_cast<ItemId>(511))));
                engine->config->gameplay.FixMM8ProtectionFromMagicPoison.setValue(fixed);
                ASSERT_NO_FATAL_FAILURE(castProtection(game));
                const auto raw = ore_test::ownedItems(*pParty);
                auto &buff = pParty->pPartyBuffs[PARTY_BUFF_PROTECTION_FROM_MAGIC];
                const SpellBuff receipt = buff;
                const int actor = passive_test::spawnSpecial(game, attacks[severity]);
                ASSERT_EQ(hero.GetActualResistance(ATTRIBUTE_RESIST_BODY), 0);
                for (int charge = 7; charge >= 1; --charge) {
                    // Explicit repeated-onset fixture. No natural cure is claimed, and mana/recovery/gear stay runtime-owned.
                    hero.conditions.reset(conditions[severity]);
                    ASSERT_NO_FATAL_FAILURE(oneSpecial(game, specials, attacks[severity]));
                    EXPECT_EQ(hero.conditions.has(conditions[severity]), !fixed && !gear);
                    EXPECT_EQ(buff.Active(), charge > 1);
                    EXPECT_EQ(buff.power, charge - 1); // Even native gear immunity is checked AFTER consuming the charge.
                    if (charge > 1) {
                        EXPECT_EQ(buff.expireTime, receipt.expireTime);
                        EXPECT_EQ(buff.skillMastery, receipt.skillMastery);
                        EXPECT_EQ(buff.overlayId, receipt.overlayId);
                        EXPECT_EQ(buff.caster, receipt.caster);
                        EXPECT_EQ(buff.isGM, receipt.isGM);
                    }
                }
                hero.conditions.reset(conditions[severity]);
                ASSERT_NO_FATAL_FAILURE(oneSpecial(game, specials, attacks[severity]));
                EXPECT_EQ(hero.conditions.has(conditions[severity]), !gear); // Exhaustion permits the next unprotected onset.
                EXPECT_EQ(ore_test::ownedItems(*pParty), raw);
                pActors[actor].aiState = Removed;
            }
    // Non-poison and explicitly unblockable controls exercise the same public condition boundary as native EVT.
    // These are declared API-negative controls, not player-earned attacks or extra feature outcomes.
    ASSERT_NO_FATAL_FAILURE(castProtection(game));
    engine->config->gameplay.FixMM8ProtectionFromMagicPoison.setValue(false);
    hero.inventory.clear();
    const int charges = pParty->pPartyBuffs[PARTY_BUFF_PROTECTION_FROM_MAGIC].power;
    hero.SetCondition(CONDITION_DISEASE_WEAK, 1);
    EXPECT_FALSE(hero.conditions.has(CONDITION_DISEASE_WEAK));
    EXPECT_EQ(pParty->pPartyBuffs[PARTY_BUFF_PROTECTION_FROM_MAGIC].power, charges - 1);
    hero.SetCondition(CONDITION_POISON_WEAK, 0);
    EXPECT_TRUE(hero.conditions.has(CONDITION_POISON_WEAK));
    EXPECT_EQ(pParty->pPartyBuffs[PARTY_BUFF_PROTECTION_FROM_MAGIC].power, charges - 1);
}
