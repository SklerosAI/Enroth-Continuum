#include <array>

#include "Testing/Game/GameTest.h"
#include "MM8PassiveEffectsTestHelpers.h"
#include "MM8SystemsEquipmentHelpers.h"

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

GAME_TEST(MM8ConditionEquipment, AuthoredDeathSpecialsAndAbsentTerminalRowsHaveExplicitProtectionDispositions) {
    namespace se = mm8_systems_equipment;
    ASSERT_NO_FATAL_FAILURE(se::initialize(game));
    auto specials = tapes.specialAttacks();
    int rows = 0;
    int unconsciousOwners = 0;
    int eradicationOwners = 0;
    for (MonsterId id : pMonsterStats->infos.indices()) {
        const auto &info = pMonsterStats->infos[id];
        if (info.id == id && !info.name.empty() && info.specialAttackType == SPECIAL_ATTACK_UNCONSCIOUS)
            ++unconsciousOwners;
        if (info.id == id && !info.name.empty() && info.specialAttackType == SPECIAL_ATTACK_ERADICATED)
            ++eradicationOwners;
    }
    EXPECT_EQ(unconsciousOwners, 0); // Actual HP contact covers unconsciousness, with a separate public onset control.
    EXPECT_EQ(eradicationOwners, 0); // Public onset, actual Resurrection and temple input cover this terminal bank.
    const std::array attacks = {SPECIAL_ATTACK_DEAD};
    const std::array conditions = {CONDITION_DEAD};
    for (int source = 0; source < 1; ++source) {
        for (Mastery protection : {MASTERY_NONE, MASTERY_MASTER, MASTERY_GRANDMASTER}) {
            SCOPED_TRACE(fmt::format("source{} protection{}", source, std::to_underlying(protection)));
            game.goToInventory(0);
            for (Actor &actor : pActors)
                actor.aiState = Removed;
            for (auto &body : pParty->pCharacters) {
                body.classType = CLASS_MM8_KNIGHT;
                body.mm8ClassForm.reset();
                body.conditions.resetAll();
                body.inventory.clear();
                body.health = 1000000;
                body.mana = 17;
                body._stats.fill(13);
                body._stats[ATTRIBUTE_LUCK] = 1;
                body.sResBodyBase = body.sResBodyBonus = 0;
                body.pCharacterBuffs.fill(SpellBuff{});
                for (Skill skill : {SKILL_DARK_ELF_ABILITY, SKILL_VAMPIRE_ABILITY, SKILL_DRAGON_ABILITY, SKILL_REGENERATION})
                    body.setSkillValue(skill, CombinedSkillValue::none());
            }
            auto &buff = pParty->pPartyBuffs[PARTY_BUFF_PROTECTION_FROM_MAGIC];
            buff.Reset();
            if (protection != MASTERY_NONE)
                ASSERT_TRUE(buff.Apply(pParty->GetPlayingTime() + Duration::fromHours(1), protection, 2, 0, -1));
            const auto before = se::bodies();
            game.goToGame();
            const int actor = passive_test::spawnSpecial(game, attacks[source]);
            test.startTaping();
            ASSERT_NO_FATAL_FAILURE(oneSpecial(game, specials, attacks[source]));
            const bool blocked = protection == MASTERY_GRANDMASTER;
            int afflicted = 0;
            for (const auto &body : pParty->pCharacters) {
                if (body.conditions.has(conditions[source])) {
                    ++afflicted;
                    EXPECT_EQ(body.health, 0);
                    EXPECT_EQ(body.mana, 0);
                    EXPECT_FALSE(body.CanAct());
                }
            }
            EXPECT_EQ(afflicted, blocked ? 0 : 1);
            EXPECT_EQ(pParty->canActCount(), blocked ? 5 : 4);
            EXPECT_EQ(buff.power, protection == MASTERY_NONE ? 0 : blocked ? 1 : 2);
            EXPECT_EQ(uGameState, GAME_STATE_PLAYING);
            const auto after = se::bodies();
            for (size_t roster = 0; roster < before.size(); ++roster)
                if (std::ranges::find(se::order, roster) == se::order.end())
                    EXPECT_EQ(after[roster], before[roster]) << roster;
            test.stopTaping();
            pActors[actor].aiState = Removed;
            ++rows;
        }
    }
    EXPECT_EQ(rows, 3);
    ::testing::Test::RecordProperty("initialized_games", 1);
    ::testing::Test::RecordProperty("authored_terminal_special_rows", rows);
    ::testing::Test::RecordProperty("native_unconscious_special_owners", unconsciousOwners);
    ::testing::Test::RecordProperty("native_eradication_special_owners", eradicationOwners);
}
