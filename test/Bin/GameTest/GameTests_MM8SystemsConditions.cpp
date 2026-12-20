#include <array>
#include <span>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8SystemsActionLedger.h"
#include "MM8SystemsEquipmentHelpers.h"
#include "Engine/MM8/MM8Executable.h"
#include "Engine/Objects/ItemEnumFunctions.h"
#include "Engine/Spells/CastSpellInfo.h"
#include "Engine/Spells/Spells.h"
#include "Utility/ScopeGuard.h"

namespace {
namespace se = mm8_systems_equipment;
struct CureRow {
    int id;
    ItemId potion;
    std::vector<Condition> before;
    std::vector<Condition> after;
};
const std::array cures = {
    CureRow{171, ITEM_POTION_CURE_WEAKNESS, {CONDITION_WEAK}, {}},
    CureRow{172, ITEM_POTION_CURE_DISEASE, {CONDITION_DISEASE_WEAK}, {}},
    CureRow{173, ITEM_POTION_CURE_DISEASE, {CONDITION_DISEASE_MEDIUM}, {}},
    CureRow{174, ITEM_POTION_CURE_DISEASE, {CONDITION_DISEASE_SEVERE}, {}},
    CureRow{175, ITEM_POTION_CURE_POISON, {CONDITION_POISON_WEAK}, {}},
    CureRow{176, ITEM_POTION_CURE_POISON, {CONDITION_POISON_MEDIUM}, {}},
    CureRow{177, ITEM_POTION_CURE_POISON, {CONDITION_POISON_SEVERE}, {}},
    CureRow{178, ITEM_POTION_AWAKEN, {CONDITION_SLEEP}, {}},
    CureRow{179, ITEM_POTION_REMOVE_FEAR, {CONDITION_FEAR}, {}},
    CureRow{180, ITEM_POTION_REMOVE_CURSE, {CONDITION_CURSED}, {}},
    CureRow{181, ITEM_POTION_CURE_INSANITY, {CONDITION_INSANE}, {}},
    CureRow{182, ITEM_POTION_CURE_PARALYSIS, {CONDITION_PARALYZED}, {}},
    CureRow{183, ITEM_POTION_DIVINE_RESTORATION, {CONDITION_DRUNK}, {}},
    CureRow{184, ITEM_POTION_DIVINE_RESTORATION,
        {CONDITION_WEAK, CONDITION_CURSED, CONDITION_FEAR, CONDITION_POISON_SEVERE, CONDITION_DISEASE_SEVERE}, {}},
    CureRow{185, ITEM_POTION_DIVINE_RESTORATION, {CONDITION_DEAD, CONDITION_FEAR}, {CONDITION_DEAD}},
    CureRow{186, ITEM_POTION_DIVINE_RESTORATION, {CONDITION_PETRIFIED, CONDITION_FEAR}, {CONDITION_PETRIFIED}},
    CureRow{187, ITEM_POTION_DIVINE_RESTORATION, {CONDITION_ERADICATED, CONDITION_FEAR}, {CONDITION_ERADICATED}},
    CureRow{196, ITEM_POTION_CURE_DISEASE, {CONDITION_DISEASE_SEVERE, CONDITION_POISON_SEVERE}, {CONDITION_POISON_SEVERE}},
    CureRow{197, ITEM_POTION_DIVINE_RESTORATION, {CONDITION_ZOMBIE, CONDITION_INSANE}, {}},
    CureRow{199, ITEM_POTION_CURE_POISON, {CONDITION_POISON_WEAK, CONDITION_POISON_MEDIUM, CONDITION_POISON_SEVERE, CONDITION_FEAR}, {CONDITION_FEAR}},
    CureRow{200, ITEM_POTION_CURE_DISEASE, {CONDITION_DISEASE_WEAK, CONDITION_DISEASE_MEDIUM, CONDITION_DISEASE_SEVERE, CONDITION_FEAR}, {CONDITION_FEAR}}
};

void prepare(EngineController &game, std::span<const Condition> conditions) {
    game.goToInventory(0); // Pause native world updates; witnesses remain healthy for terminal target fixtures.
    auto &body = pParty->pCharacters[se::targetSlot];
    body.conditions.resetAll();
    body.health = 10;
    body.mana = 1;
    body.sAgeModifier = 0;
    if (std::ranges::find(conditions, CONDITION_DEAD) != conditions.end() ||
        std::ranges::find(conditions, CONDITION_ERADICATED) != conditions.end())
        body.health = 0;
    body.pCharacterBuffs.fill(SpellBuff{});
    for (Condition condition : conditions)
        body.conditions.set(condition, pParty->GetPlayingTime()); // Declared affliction, not enemy-acquisition credit.
}

void drink(EngineController &game, ItemId potion, int power = 2) {
    effect_test::holdPotion(potion, power); // Explicit physical consumable prerequisite.
    ASSERT_NO_FATAL_FAILURE(effect_test::rightClick(game, mm8HudPortraitPosition(se::targetSlot) + Pointi(31, 40)));
}

void expectConditions(std::span<const Condition> wanted) {
    const auto &body = pParty->pCharacters[se::targetSlot];
    for (Condition condition : allConditions())
        EXPECT_EQ(body.conditions.has(condition), std::ranges::find(wanted, condition) != wanted.end() ||
            (condition == CONDITION_UNCONSCIOUS && body.health < 1 && body.GetBaseEndurance() + body.health >= 1)) << std::to_underlying(condition);
}
} // namespace

GAME_TEST(MM8SystemsConditions, CurePotionsConsumeOnceAndRespectEveryNativeConditionBankFromOneGame) {
    ASSERT_NO_FATAL_FAILURE(se::initialize(game));
    const bool oldPolicy = engine->config->gameplay.NoPotionsForEradicated.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.NoPotionsForEradicated.setValue(oldPolicy));
    engine->config->gameplay.NoPotionsForEradicated.setValue(false); // Native policy for the explicit terminal-preservation row.
    for (const auto &row : cures) {
        SCOPED_TRACE(row.id);
        ASSERT_NO_FATAL_FAILURE(prepare(game, row.before));
        const auto before = se::bodies();
        auto &body = pParty->pCharacters[se::targetSlot];
        std::vector<Time> preserved;
        for (Condition condition : row.after)
            preserved.push_back(body.conditions.get(condition));
        const Time earliest = pParty->GetPlayingTime();
        ASSERT_NO_FATAL_FAILURE(drink(game, row.potion));
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        if (body.health < 1 && body.GetBaseEndurance() + body.health >= 1) {
            EXPECT_GE(body.conditions.get(CONDITION_UNCONSCIOUS), earliest);
            EXPECT_LE(body.conditions.get(CONDITION_UNCONSCIOUS), pParty->GetPlayingTime());
        }
        ASSERT_NO_FATAL_FAILURE(expectConditions(row.after));
        size_t index = 0;
        for (Condition condition : row.after)
            EXPECT_EQ(body.conditions.get(condition), preserved[index++]);
        ASSERT_NO_FATAL_FAILURE(se::otherOwners(before));
        systemsAction(row.id, "Actual portrait potion consumes once and transforms the declared condition bank");
    }
    systemsActionsComplete({171, 172, 173, 174, 175, 176, 177, 178, 179, 180, 181, 182, 183, 184, 185, 186, 187, 196, 197, 199, 200});
}

GAME_TEST(MM8SystemsConditions, ResourceThresholdsAndEradicatedPolicyUseActualConsumablesFromOneGame) {
    ASSERT_NO_FATAL_FAILURE(se::initialize(game));
    const bool oldPolicy = engine->config->gameplay.NoPotionsForEradicated.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.NoPotionsForEradicated.setValue(oldPolicy));
    engine->config->gameplay.NoPotionsForEradicated.setValue(false);
    auto &body = pParty->pCharacters[se::targetSlot];
    struct Row { int id; ItemId potion; int kind; };
    constexpr std::array rows = {
        Row{188, ITEM_POTION_CURE_WOUNDS, 1},
        Row{189, ITEM_POTION_CURE_WOUNDS, 2}, Row{190, ITEM_POTION_CURE_WOUNDS, 3},
        Row{191, ITEM_POTION_CURE_WOUNDS, 4}, Row{192, ITEM_POTION_DIVINE_CURE, 5},
        Row{193, ITEM_POTION_DIVINE_POWER, 6}, Row{194, ITEM_POTION_MAGIC, 7},
        Row{195, ITEM_POTION_CURE_WOUNDS, 8}, Row{198, ITEM_POTION_HASTE, 9}
    };
    for (const auto &row : rows) {
        SCOPED_TRACE(row.id);
        ASSERT_NO_FATAL_FAILURE(prepare(game, {}));
        if (row.kind == 1 || row.kind == 2) {
            body.health = row.kind == 1 ? -5 : -12;
            body.conditions.set(CONDITION_UNCONSCIOUS, pParty->GetPlayingTime());
        }
        if (row.kind == 3) {
            body.health = 0;
            body.conditions.set(CONDITION_DEAD, pParty->GetPlayingTime());
        }
        if (row.kind == 4) {
            body.conditions.set(CONDITION_ZOMBIE, pParty->GetPlayingTime());
            body.health = body.GetMaxHealth() / 2 - 1;
        }
        if (row.kind == 7) body.mana = body.GetMaxMana() - 1;
        if (row.kind == 8) {
            body.health = 0;
            body.conditions.set(CONDITION_ERADICATED, pParty->GetPlayingTime());
            engine->config->gameplay.NoPotionsForEradicated.setValue(true);
        }
        if (row.kind == 9) body.conditions.set(CONDITION_WEAK, pParty->GetPlayingTime());
        const auto before = se::bodies();
        ASSERT_NO_FATAL_FAILURE(drink(game, row.potion));
        if (row.kind == 8) {
            EXPECT_EQ(pParty->pPickedItem.itemId, row.potion);
            EXPECT_EQ(se::bodies(), before);
            pParty->takeHoldingItem(); // Explicit post-refusal cleanup, never counted as consumption.
            engine->config->gameplay.NoPotionsForEradicated.setValue(false);
        } else {
            EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        }
        if (row.kind == 1) {
            EXPECT_EQ(body.health, 7);
            EXPECT_FALSE(body.conditions.has(CONDITION_UNCONSCIOUS));
        }
        if (row.kind == 2) {
            EXPECT_EQ(body.health, 0);
            EXPECT_TRUE(body.conditions.has(CONDITION_UNCONSCIOUS));
        }
        if (row.kind == 3) {
            EXPECT_EQ(body.health, 0);
            EXPECT_TRUE(body.conditions.has(CONDITION_DEAD));
        }
        if (row.kind == 4) EXPECT_EQ(body.health, body.GetMaxHealth() / 2 - 1 + 12);
        if (row.kind == 5) EXPECT_EQ(body.health, 20); // Native5*power2, on declared10 HP.
        if (row.kind == 6) EXPECT_EQ(body.mana, 11); // Native5*power2, on declared1 SP.
        if (row.kind == 7) EXPECT_EQ(body.mana, body.GetMaxMana());
        if (row.kind == 9) {
            EXPECT_TRUE(body.conditions.has(CONDITION_WEAK));
            EXPECT_FALSE(body.pCharacterBuffs[CHARACTER_BUFF_HASTE].Active());
        }
        ASSERT_NO_FATAL_FAILURE(se::otherOwners(before));
        systemsAction(row.id, "Actual consumable reaches a distinct resource, aging or eligibility boundary");
    }
    systemsActionsComplete({188, 189, 190, 191, 192, 193, 194, 195, 198});
}

GAME_TEST(MM8SystemsConditions, EveryStackedConditionPairKeepsNativeStatAndIndependentPortraitPriority) {
    ASSERT_NO_FATAL_FAILURE(se::initialize(game));
    game.goToInventory(se::targetSlot);
    auto &body = pParty->pCharacters[se::targetSlot];
    body._stats.fill(100);
    body._statBonuses.fill(0);
    body.uBirthYear = pParty->uCurrentYear - 25;
    const bool old = engine->config->gameplay.AlternativeConditionPriorities.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.AlternativeConditionPriorities.setValue(old));
    constexpr std::array<int, 18> native = {16, 15, 14, 17, 13, 2, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 1, 0};
    constexpr std::array<int, 18> alternative = {16, 14, 15, 13, 12, 2, 1, 0, 11, 10, 9, 8, 7, 6, 5, 4, 3, 17};
    const auto before = se::bodies();
    int rows = 0;
    for (bool alternate : {false, true}) {
        engine->config->gameplay.AlternativeConditionPriorities.setValue(alternate);
        for (int first = 0; first < 18; ++first) {
            for (int second = 0; second < 18; ++second) {
                SCOPED_TRACE(fmt::format("first{} second{} alternative{}", first, second, alternate));
                body.conditions.resetAll();
                const Time onset = pParty->GetPlayingTime();
                body.conditions.set(static_cast<Condition>(first), onset);
                body.conditions.set(static_cast<Condition>(second), onset);
                const auto &portraitOrder = alternate ? alternative : native;
                const auto portrait = std::ranges::find_if(portraitOrder, [&](int condition) {
                    return condition == first || condition == second;
                });
                const auto stat = std::ranges::find_if(native, [&](int condition) {
                    return condition == first || condition == second;
                });
                EXPECT_EQ(body.GetMajorConditionIdx(), static_cast<Condition>(*portrait));
                for (Attribute attribute : allStatAttributes()) {
                    // Independently address the original percentage table, rather than calling the runtime decoder.
                    const int percent = mm8::executable().u8(0x500000 + std::to_underlying(attribute) * 19 + *stat);
                    EXPECT_EQ(body.GetActualStat(attribute), percent);
                }
                for (int condition = 0; condition < 18; ++condition)
                    EXPECT_EQ(body.conditions.get(static_cast<Condition>(condition)),
                        condition == first || condition == second ? onset : Time());
                ++rows;
            }
        }
    }
    ASSERT_NO_FATAL_FAILURE(se::otherOwners(before));
    EXPECT_EQ(rows, 648);
    ::testing::Test::RecordProperty("initialized_games", 1);
    ::testing::Test::RecordProperty("stacked_priority_rows", rows);
}

GAME_TEST(MM8SystemsConditions, EveryLegalCureMasteryUsesStrictAgeEndpointsAndPreservesOtherConditionBanks) {
    ASSERT_NO_FATAL_FAILURE(se::initialize(game));
    game.goToInventory(0);
    // A late, rested clock is an explicit age fixture. This matrix does not claim naturally waiting for old ailments.
    pParty->GetPlayingTime() = Time::fromDays(120) + Duration::fromHours(12);
    pParty->last_regenerated = pParty->GetPlayingTime();
    pParty->days_played_without_rest = 0;
    for (auto &member : pParty->pCharacters)
        for (Skill skill : {SKILL_DARK_ELF_ABILITY, SKILL_VAMPIRE_ABILITY, SKILL_DRAGON_ABILITY, SKILL_REGENERATION})
            member.setSkillValue(skill, CombinedSkillValue::none());
    struct Cure {
        int native;
        std::vector<Condition> conditions;
        int noviceMinutes;
        bool expertDays;
        bool weak;
        bool revives;
    };
    const std::array cures = {
        Cure{23, {CONDITION_SLEEP}, 3, false, false, false},
        Cure{40, {CONDITION_PETRIFIED}, 60, false, false, false},
        Cure{49, {CONDITION_CURSED}, 60, false, false, false},
        Cure{53, {CONDITION_DEAD, CONDITION_UNCONSCIOUS}, 1440, true, true, true},
        Cure{55, {CONDITION_ERADICATED, CONDITION_DEAD, CONDITION_UNCONSCIOUS}, 0, false, true, true},
        Cure{57, {CONDITION_FEAR}, 3, false, false, false},
        Cure{61, {CONDITION_PARALYZED}, 60, false, false, false},
        Cure{64, {CONDITION_INSANE}, 1440, true, true, false},
        Cure{67, {CONDITION_WEAK}, 3, false, false, false},
        Cure{72, {CONDITION_POISON_WEAK, CONDITION_POISON_MEDIUM, CONDITION_POISON_SEVERE}, 60, false, false, false},
        Cure{74, {CONDITION_DISEASE_WEAK, CONDITION_DISEASE_MEDIUM, CONDITION_DISEASE_SEVERE}, 1440, true, false, false}
    };
    int rows = 0;
    for (const auto &row : cures) {
        const SpellId spell = *mm8::engineSpell(row.native);
        const Skill skill = skillForSpell(spell);
        const Mastery minimum = mm8::spellbookMastery(static_cast<ItemId>(399 + row.native));
        for (Mastery mastery : {MASTERY_NOVICE, MASTERY_EXPERT, MASTERY_MASTER, MASTERY_GRANDMASTER}) {
            if (mastery < minimum)
                continue;
            for (int boundary : {-1, 0, 1}) {
                SCOPED_TRACE(fmt::format("spell{} mastery{} boundary{}", row.native, std::to_underlying(mastery), boundary));
                game.goToInventory(0);
                auto &caster = pParty->pCharacters[0];
                auto &recipient = pParty->pCharacters[se::targetSlot];
                caster.conditions.resetAll();
                recipient.conditions.resetAll();
                caster.timeToRecovery = 0_ticks;
                bool eligible = false;
                for (int cls = 0; cls < 16; ++cls) {
                    caster.classType = *mm8::engineClass(cls);
                    caster.mm8ClassForm.reset();
                    if (caster.maxSkillMastery(skill) >= mastery) {
                        eligible = true;
                        break;
                    }
                }
                ASSERT_TRUE(eligible);
                caster.setSkillValue(skill, CombinedSkillValue(10, mastery));
                caster.setSpellKnown(spell);
                caster.health = caster.GetMaxHealth();
                caster.mana = 1000;
                recipient.health = row.revives ? 0 : 10;
                recipient.mana = 1;
                pParty->pPartyBuffs.fill(SpellBuff{});
                game.goToGame();
                const int mana = caster.mana;
                game.castSpell(0, spell);
                if (row.native != 23) {
                    game.tick();
                    ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
                }
                const Time commitClock = pParty->GetPlayingTime();
                const Duration window = mastery == MASTERY_MASTER ? Duration::fromDays(10) :
                    mastery == MASTERY_EXPERT ? (row.expertDays ? Duration::fromDays(10) : Duration::fromHours(10)) :
                    Duration::fromMinutes(10 * row.noviceMinutes);
                const Time onset = mastery == MASTERY_GRANDMASTER ? Time::fromTicks(1 + boundary + 1) :
                    commitClock - window + Duration::fromTicks(boundary);
                ASSERT_TRUE(onset.isValid());
                recipient.conditions.resetAll();
                for (Condition condition : row.conditions)
                    recipient.conditions.set(condition, onset);
                recipient.conditions.set(CONDITION_DRUNK, commitClock);
                const auto before = se::bodies();
                if (row.native != 23)
                    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
                game.tick();
                EXPECT_EQ(caster.mana, mana - pSpellDatas[spell].mana_per_skill[mastery]);
                EXPECT_GT(caster.timeToRecovery, 0_ticks);
                EXPECT_TRUE(caster.knowsSpell(spell));
                EXPECT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
                const bool cured = mastery == MASTERY_GRANDMASTER || boundary > 0;
                for (Condition condition : row.conditions) {
                    EXPECT_EQ(recipient.conditions.has(condition), !cured);
                    if (!cured)
                        EXPECT_EQ(recipient.conditions.get(condition), onset);
                }
                EXPECT_EQ(recipient.conditions.get(CONDITION_DRUNK), commitClock);
                EXPECT_EQ(recipient.conditions.has(CONDITION_WEAK), row.weak || (!cured && row.native == 67));
                EXPECT_EQ(recipient.health, row.revives ? 1 : 10);
                EXPECT_EQ(recipient.mana, 1);
                const auto after = se::bodies();
                for (size_t roster = 0; roster < before.size(); ++roster)
                    if (roster != 0 && roster != se::targetRoster)
                        EXPECT_EQ(after[roster], before[roster]) << roster;
                ++rows;
            }
        }
    }
    EXPECT_EQ(rows, 93);
    ::testing::Test::RecordProperty("initialized_games", 1);
    ::testing::Test::RecordProperty("legal_cure_age_rows", rows);
}

GAME_TEST(MM8SystemsConditions, ReapplyingEveryNativeOnsetKeepsItsTimestampAndIndependentConditionBanks) {
    ASSERT_NO_FATAL_FAILURE(se::initialize(game));
    game.goToInventory(0);
    auto &body = pParty->pCharacters[se::targetSlot];
    int rows = 0;
    for (int raw = 0; raw < 17; ++raw) {
        SCOPED_TRACE(raw);
        body.conditions.resetAll();
        body.health = 10;
        body.mana = 10;
        const auto before = se::bodies();
        const auto condition = static_cast<Condition>(raw);
        const Time onset = pParty->GetPlayingTime();
        body.SetCondition(condition, 0); // Declared public onset, not natural enemy acquisition.
        EXPECT_EQ(body.conditions.get(condition), onset);
        const auto applied = se::bodies();
        pParty->GetPlayingTime() += Duration::fromMinutes(3); // Paused age fixture without elapsed world effects.
        body.SetCondition(condition, 0);
        EXPECT_EQ(se::bodies(), applied);
        for (int other = 0; other < 18; ++other)
            EXPECT_EQ(body.conditions.has(static_cast<Condition>(other)), other == raw);
        EXPECT_EQ(body.CanAct(), raw != 2 && raw != 12 && raw != 13 && raw != 14 && raw != 15 && raw != 16);
        ASSERT_NO_FATAL_FAILURE(se::otherOwners(before));
        ++rows;
    }
    EXPECT_EQ(rows, 17);
    ::testing::Test::RecordProperty("initialized_games", 1);
    ::testing::Test::RecordProperty("canonical_onset_rows", rows);
}

GAME_TEST(MM8SystemsConditions, EveryConditionProtectionSourceHonorsFunctionalOwnershipAndSpellChargePriority) {
    ASSERT_NO_FATAL_FAILURE(se::initialize(game));
    game.goToInventory(0);
    auto &body = pParty->pCharacters[se::targetSlot];
    const bool old = engine->config->gameplay.FixMM8ProtectionFromMagicPoison.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8ProtectionFromMagicPoison.setValue(old));
    ItemId ring = ITEM_NULL;
    for (int id = 1; id <= 151; ++id)
        if (Item(static_cast<ItemId>(id)).type() == ITEM_TYPE_RING) {
            ring = static_cast<ItemId>(id);
            break;
        }
    ASSERT_NE(ring, ITEM_NULL);
    const std::array enchantments = {ITEM_ENCHANTMENT_OF_ALARMS, ITEM_ENCHANTMENT_OF_SANITY,
        ITEM_ENCHANTMENT_OF_ANTIDOTES, ITEM_ENCHANTMENT_OF_IMMUNITY, ITEM_ENCHANTMENT_OF_FREEDOM, ITEM_ENCHANTMENT_OF_MEDUSA};
    constexpr std::array artifactIds = {511, 518, 534, 537};
    int gearRows = 0;
    for (int raw = 0; raw < 17; ++raw) {
        for (int source = 0; source < 10; ++source) {
            for (int state = 0; state < 3; ++state) {
                SCOPED_TRACE(fmt::format("condition{} source{} state{}", raw, source, state));
                body.conditions.resetAll();
                body.health = body.mana = 10;
                body.inventory.clear();
                pParty->pPartyBuffs[PARTY_BUFF_PROTECTION_FROM_MAGIC].Reset();
                const int artifact = source < 6 ? 0 : artifactIds[source - 6];
                Item item = effect_test::nativeItem(artifact ? static_cast<ItemId>(artifact) : ring);
                if (!artifact)
                    item.specialEnchantment = enchantments[source];
                if (state == 1)
                    item.SetBroken();
                if (state == 2) {
                    ASSERT_TRUE(body.inventory.tryAdd(item));
                } else {
                    const auto slots = itemSlotsForItemType(item.type());
                    ASSERT_TRUE(body.inventory.tryEquip(*slots.begin(), item,
                        {item.itemId, mm8::liveInventoryContext().definition(item.itemId).footprint}));
                }
                const auto before = se::bodies();
                const bool standard = source == 0 ? raw == 2 : source == 1 ? raw == 5 :
                    source == 2 ? raw == 6 || raw == 8 || raw == 10 : source == 3 ? raw == 7 || raw == 9 || raw == 11 :
                    source == 4 ? raw == 12 : source == 5 && raw == 15;
                const bool native = (raw == 2 && (artifact == 518 || artifact == 534)) ||
                    (raw == 3 && (artifact == 534 || artifact == 537)) ||
                    (raw >= 6 && raw <= 11 && artifact == 511) ||
                    (raw == 12 && (artifact == 511 || artifact == 534)) || (raw == 15 && artifact == 534);
                body.SetCondition(static_cast<Condition>(raw), 1); // Public native condition consumer with declared equipment.
                EXPECT_EQ(body.conditions.has(static_cast<Condition>(raw)), !(state == 0 && (standard || native)));
                const auto after = se::bodies();
                EXPECT_EQ(std::get<10>(after[se::targetRoster]), std::get<10>(before[se::targetRoster]));
                ASSERT_NO_FATAL_FAILURE(se::otherOwners(before));
                ++gearRows;
            }
        }
    }
    int spellRows = 0;
    for (Mastery mastery : {MASTERY_MASTER, MASTERY_GRANDMASTER}) {
        for (bool fixed : {false, true}) {
            for (bool blockable : {false, true}) {
                for (int raw = 0; raw < 17; ++raw) {
                    SCOPED_TRACE(fmt::format("condition{} mastery{} fixed{} blockable{}", raw, std::to_underlying(mastery), fixed, blockable));
                    body.inventory.clear();
                    body.conditions.resetAll();
                    body.health = body.mana = 10;
                    engine->config->gameplay.FixMM8ProtectionFromMagicPoison.setValue(fixed);
                    auto &buff = pParty->pPartyBuffs[PARTY_BUFF_PROTECTION_FROM_MAGIC];
                    ASSERT_TRUE(buff.Apply(pParty->GetPlayingTime() + Duration::fromHours(1), mastery, 2, 0, -1));
                    const SpellBuff receipt = buff;
                    const auto before = se::bodies();
                    const bool poison = raw == 6 || raw == 8 || raw == 10;
                    const bool gate = raw == 1 || (raw >= 6 && raw <= 12) || raw == 15 ||
                        ((raw == 14 || raw == 16) && mastery == MASTERY_GRANDMASTER);
                    const bool consumed = blockable && gate;
                    const bool blocked = consumed && (fixed || !poison);
                    body.SetCondition(static_cast<Condition>(raw), blockable);
                    EXPECT_EQ(body.conditions.has(static_cast<Condition>(raw)), !blocked);
                    EXPECT_EQ(buff.power, consumed ? 1 : 2);
                    EXPECT_EQ(buff.expireTime, receipt.expireTime);
                    EXPECT_EQ(buff.skillMastery, receipt.skillMastery);
                    EXPECT_EQ(buff.caster, receipt.caster);
                    ASSERT_NO_FATAL_FAILURE(se::otherOwners(before));
                    ++spellRows;
                }
            }
        }
    }
    EXPECT_EQ(gearRows, 510);
    EXPECT_EQ(spellRows, 136);
    ::testing::Test::RecordProperty("initialized_games", 1);
    ::testing::Test::RecordProperty("condition_gear_rows", gearRows);
    ::testing::Test::RecordProperty("condition_spell_charge_rows", spellRows);
}


GAME_TEST(MM8RelicCurse, ActualPotionAndSpellCureTheCharacterWithoutCleansingFixedRelicPenaltiesOrOpaqueItemBits) {
    ASSERT_NO_FATAL_FAILURE(se::initialize(game));
    auto &recipient = pParty->pCharacters[se::targetSlot];
    recipient.classType = CLASS_MM8_KNIGHT;
    recipient.uCurrentFace = 0;
    recipient.mm8ClassForm.reset();
    recipient.mm8Appearance.reset();
    recipient._stats.fill(100);
    recipient._statBonuses.fill(0);
    recipient.sResWaterBase = 100;
    recipient.sResWaterBonus = 0;
    recipient.setSkillValue(SKILL_SWORD, CombinedSkillValue::novice());
    GameUI_ReloadPlayerPortraits(se::targetSlot, 0);
    auto &caster = pParty->pCharacters[0];
    const auto spell = *mm8::engineSpell(49);
    ASSERT_GE(caster.maxSkillMastery(SKILL_SPIRIT), MASTERY_GRANDMASTER);
    caster.setSkillValue(SKILL_SPIRIT, CombinedSkillValue(10, MASTERY_GRANDMASTER));
    caster.setSpellKnown(spell);
    const auto id = static_cast<ItemId>(523);
    int rows = 0;
    for (bool identified : {false, true}) {
        for (bool useSpell : {false, true}) {
            SCOPED_TRACE(fmt::format("identified{} spell{}", identified, useSpell));
            ASSERT_NO_FATAL_FAILURE(effect_test::settle(game));
            game.goToInventory(se::targetSlot);
            recipient.inventory.clear();
            recipient.conditions.resetAll();
            recipient.health = recipient.GetMaxHealth();
            caster.mana = caster.GetMaxMana();
            Item item = effect_test::nativeItem(id);
            item.flags = ItemFlags(0x80000004u | (identified ? 1 : 0));
            ASSERT_TRUE(recipient.inventory.tryAdd(item));
            ASSERT_NO_FATAL_FAILURE(se::equip(game, id));
            EXPECT_EQ(recipient.GetActualPersonality(), 85);
            EXPECT_EQ(recipient.GetActualResistance(ATTRIBUTE_RESIST_WATER), 50);
            const auto source = captureMM8WorldItem(*recipient.inventory.find(id), mm8::liveInventoryContext());
            recipient.conditions.set(CONDITION_CURSED, pParty->GetPlayingTime()); // Explicit affliction, not enemy-acquisition credit.
            ASSERT_TRUE(recipient.conditions.has(CONDITION_CURSED));
            if (useSpell) {
                game.goToGame();
                const int mana = caster.mana;
                game.castSpell(0, spell);
                game.tick();
                ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
                game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
                game.tick();
                EXPECT_EQ(caster.mana, mana - pSpellDatas[spell].mana_per_skill[MASTERY_GRANDMASTER]);
                ASSERT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
            } else {
                game.goToInventory(se::targetSlot);
                ASSERT_NO_FATAL_FAILURE(drink(game, ITEM_POTION_REMOVE_CURSE));
                EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
            }
            EXPECT_FALSE(recipient.conditions.has(CONDITION_CURSED));
            EXPECT_EQ(captureMM8WorldItem(*recipient.inventory.find(id), mm8::liveInventoryContext()), source);
            EXPECT_EQ(recipient.GetActualPersonality(), 85);
            EXPECT_EQ(recipient.GetActualResistance(ATTRIBUTE_RESIST_WATER), 50);
            ASSERT_NO_FATAL_FAILURE(se::removeToBag(game, id));
            EXPECT_EQ(captureMM8WorldItem(*recipient.inventory.find(id), mm8::liveInventoryContext()), source);
            EXPECT_EQ(recipient.GetActualPersonality(), 100);
            EXPECT_EQ(recipient.GetActualResistance(ATTRIBUTE_RESIST_WATER), 100);
            ++rows;
        }
    }
    EXPECT_EQ(rows, 4);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("native_relic_character_curse_cure_and_actual_removal_rows", rows);
}
