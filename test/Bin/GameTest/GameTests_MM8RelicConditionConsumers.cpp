#include <algorithm>
#include <array>
#include <cstdio>
#include <map>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ArtifactAttributeTestReference.h"
#include "MM8SystemsEquipmentHelpers.h"
#include "Engine/EngineCallObserver.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8CharacterClass.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8Portraits.h"
#include "Engine/MM8/MM8RosterRules.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/Objects/ItemEnumFunctions.h"
#include "Engine/Snapshots/MM8ItemSnapshot.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/ItemTable.h"
#include "GUI/GUIEnums.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UICharacter.h"
#include "GUI/UI/UIGame.h"

// Adverse native primary-stat leaves at zero/negative Stats-screen endpoints (GF-O33).
//
// Expectation authority: the independent original dispatch traversal in MM8ArtifactAttributeTestReference.h supplies
// every item delta. Declared stored stats, legal class/body, Disease and vitals are fixtures, not natural acquisition.
// The open predicate is a zero base with a lower actual value: the shared stats colour helper divides by the base there.
// The first case below is the guarded safe-branch control and never reaches that branch. The separately named
// ...ZeroBaseNegativeActual... case is the intentional, unguarded red-stage counterexample for that exact branch.

namespace relic_condition_test {
namespace se = mm8_systems_equipment;
namespace reference = artifact_attribute_test;

struct StatRow { Attribute attribute; LstrId label; };
constexpr std::array<StatRow, 7> statRows = {{
    {ATTRIBUTE_MIGHT, LSTR_MIGHT}, {ATTRIBUTE_INTELLIGENCE, LSTR_INTELLECT}, {ATTRIBUTE_PERSONALITY, LSTR_PERSONALITY},
    {ATTRIBUTE_ENDURANCE, LSTR_ENDURANCE}, {ATTRIBUTE_ACCURACY, LSTR_ACCURACY}, {ATTRIBUTE_SPEED, LSTR_SPEED},
    {ATTRIBUTE_LUCK, LSTR_LUCK}
}};
constexpr std::array<Attribute, 6> drawnResistances = {ATTRIBUTE_RESIST_FIRE, ATTRIBUTE_RESIST_AIR, ATTRIBUTE_RESIST_WATER,
    ATTRIBUTE_RESIST_EARTH, ATTRIBUTE_RESIST_MIND, ATTRIBUTE_RESIST_BODY
};
constexpr int kMM8StatsLeftX = 16;   // MM8 left Stats column, as drawn by CharacterUI_StatsTab_Draw.
constexpr int kMM8StatsRightX = 264; // MM8 right Stats column.

int delta(int native, Attribute attribute) {
    const auto *effect = reference::effect(native, std::to_underlying(attribute));
    if (!effect)
        return 0;
    EXPECT_EQ(effect->halfSkill, SKILL_INVALID) << native; // Primary-stat leaves are flat in the original dispatch.
    return effect->flat + effect->independent;
}

/** Every native definition with at least one adverse primary-stat leaf in the independent reference. */
std::map<int, std::vector<Attribute>> adverseLeaves() {
    std::map<int, std::vector<Attribute>> result;
    for (const auto &row : reference::effects)
        if (row.attribute >= 0 && row.attribute < 7 && row.flat + row.independent < 0)
            result[row.item].push_back(static_cast<Attribute>(row.attribute));
    return result;
}

/** The open GF-O33 branch: the shared colour helper divides by a zero base whenever the actual value is lower. */
bool openZeroBaseBranch(int actual, int base) {
    return actual < base && base == 0;
}

void guardStatsColourOperands(const Character &hero) {
    for (const auto &row : statRows)
        ASSERT_FALSE(openZeroBaseBranch(hero.GetActualStat(row.attribute), hero.GetBaseStat(row.attribute))) << std::to_underlying(row.attribute);
    ASSERT_FALSE(openZeroBaseBranch(hero.health, hero.GetMaxHealth()));
    ASSERT_FALSE(openZeroBaseBranch(hero.mana, hero.GetMaxMana()));
    ASSERT_FALSE(openZeroBaseBranch(hero.GetActualAC(), hero.GetBaseAC()));
    ASSERT_FALSE(openZeroBaseBranch(hero.GetActualAge(), hero.GetBaseAge()));
    ASSERT_FALSE(openZeroBaseBranch(hero.GetActualLevel(), hero.GetBaseLevel()));
    for (Attribute resistance : drawnResistances)
        ASSERT_FALSE(openZeroBaseBranch(hero.GetActualResistance(resistance), hero.GetBaseResistance(resistance)))
            << std::to_underlying(resistance);
}

/** Actual Stats-tab button input after the guard; the Stats panel is then drawn in the next frame. */
void viewStats(EngineController &game, const Character &hero) {
    ASSERT_NO_FATAL_FAILURE(guardStatsColourOperands(hero));
    game.pressGuiButton("CharacterWindow_Stats");
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_CHARACTERS);
    ASSERT_EQ(current_character_screen_window, WINDOW_CHARACTER_STATS);
}

std::vector<DrawnText> panel(const std::vector<DrawnText> &lines) {
    std::vector<DrawnText> result;
    for (const auto &line : lines)
        if ((line.position.x == kMM8StatsLeftX || line.position.x == kMM8StatsRightX) && line.position.y < 440)
            result.push_back(line);
    return result;
}

void expectRow(const std::vector<DrawnText> &lines, LstrId label, int actual, int base) {
    const std::string &name = localization->str(label);
    const std::string values = fmt::format("\r428{}\f00000 /\t185{}\n", actual, base);
    const auto count = std::ranges::count_if(lines, [&](const DrawnText &line) {
        return line.position.x == kMM8StatsLeftX && line.text.starts_with(name) && line.text.find(values) != std::string::npos;
    });
    EXPECT_EQ(count, 1) << name << " actual" << actual << " base" << base;
}

using Derived = std::tuple<std::array<int, 7>, std::array<int, 7>, int, int, int, int, int, int, std::array<int, 6>, std::array<int, 6>>;
Derived derived(Character &hero) {
    std::array<int, 7> actual{};
    std::array<int, 7> base{};
    for (size_t i = 0; i < statRows.size(); ++i) {
        actual[i] = hero.GetActualStat(statRows[i].attribute);
        base[i] = hero.GetBaseStat(statRows[i].attribute);
    }
    std::array<int, 6> actualResistance{};
    std::array<int, 6> baseResistance{};
    for (size_t i = 0; i < drawnResistances.size(); ++i) {
        actualResistance[i] = hero.GetActualResistance(drawnResistances[i]);
        baseResistance[i] = hero.GetBaseResistance(drawnResistances[i]);
    }
    return {actual, base, hero.GetMaxHealth(), hero.GetMaxMana(), hero.GetActualAC(), hero.GetBaseAC(),
        hero.GetActualAttack(false), hero.GetRangedAttack(), actualResistance, baseResistance};
}

/** Every drawn Stats colour operand pair that currently satisfies the open zero-base branch (receipt only, no guard). */
std::string openColourOperands(const Character &hero) {
    std::string result;
    auto add = [&](const std::string &name, int actual, int base) {
        if (openZeroBaseBranch(actual, base))
            result += fmt::format("{}{}:{}/{}", result.empty() ? "" : ",", name, actual, base);
    };
    for (const auto &row : statRows)
        add(fmt::format("stat{}", std::to_underlying(row.attribute)), hero.GetActualStat(row.attribute), hero.GetBaseStat(row.attribute));
    add("health", hero.health, hero.GetMaxHealth());
    add("mana", hero.mana, hero.GetMaxMana());
    add("ac", hero.GetActualAC(), hero.GetBaseAC());
    add("age", hero.GetActualAge(), hero.GetBaseAge());
    add("level", hero.GetActualLevel(), hero.GetBaseLevel());
    for (Attribute resistance : drawnResistances)
        add(fmt::format("resistance{}", std::to_underlying(resistance)), hero.GetActualResistance(resistance), hero.GetBaseResistance(resistance));
    return result.empty() ? "none" : result;
}

/** Colour tag the left Stats column emits between a row label and its `\r428` actual/base text; empty if not unique. */
std::string rowTag(const std::vector<DrawnText> &lines, LstrId label, int actual, int base) {
    const std::string &name = localization->str(label);
    const std::string values = fmt::format("\r428{}\f00000 /\t185{}\n", actual, base);
    std::string result;
    int count = 0;
    for (const auto &line : lines) {
        if (line.position.x != kMM8StatsLeftX || !line.text.starts_with(name) || line.text.find(values) == std::string::npos)
            continue;
        ++count;
        if (line.text.size() >= name.size() + 6 && line.text[name.size()] == '\f')
            result = line.text.substr(name.size(), 6);
    }
    return count == 1 ? result : std::string();
}

MM8ItemRecord normalized(const Item &item) {
    auto record = captureMM8WorldItem(item, mm8::liveInventoryContext());
    record.setRawByte(MM8ItemByte::BODY_SLOT, 0); // Equipping/removal alone owns this one native role byte.
    return record;
}

/**
 * Declared row prerequisites: a legal native class/body for the definition (same search as the accepted native
 * artifact-attribute matrix), its learned equipment skill, stored stats placing each adverse leaf at `endpoint`, full
 * vitals and the physical source in the bag. None of these is natural acquisition or progression credit.
 */
void prepare(EngineController &game, int native, const std::vector<Attribute> &adverse, int endpoint) {
    ASSERT_NO_FATAL_FAILURE(effect_test::settle(game));
    game.goToGame();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    auto &hero = pParty->pCharacters[se::targetSlot];
    const ItemId id = static_cast<ItemId>(native);
    const auto &definition = pItemTable->items[id];
    ASSERT_TRUE(definition.rarity == RARITY_ARTIFACT || definition.rarity == RARITY_RELIC) << native;
    ASSERT_TRUE(mm8::equipSlot(definition.type)) << native;
    hero.inventory.clear();
    hero.conditions.resetAll();
    hero.pCharacterBuffs.fill(SpellBuff{});
    hero.mm8CharacterBuffs.fill(SpellBuff{});
    hero.mm8ClassForm.reset();
    hero.mm8Appearance.reset();
    hero.timeToRecovery = 0_ticks;
    bool legal = false;
    for (int cls = 0; cls < 16 && !legal; ++cls) {
        hero.classType = *mm8::engineClass(cls);
        for (int face = 0; face < mm8::kClassFaceCount; ++face) {
            const int bodyClass = mm8::portraitRules().nativeClasses[face];
            if (bodyClass != cls && bodyClass != (cls & ~1))
                continue;
            hero.uCurrentFace = face;
            const bool needsSkill = isWeapon(definition.type) || definition.type == ITEM_TYPE_ARMOUR || definition.type == ITEM_TYPE_SHIELD;
            if (!hero.CanEquip_RaceAndAlignmentCheck(id) || (needsSkill && hero.maxSkillMastery(definition.skill) == MASTERY_NONE))
                continue;
            legal = true;
            break;
        }
    }
    ASSERT_TRUE(legal) << native;
    // Same neutral learned-skill fixture as the accepted Relic matrices; no skill regeneration or bonus source remains.
    for (int index = 0; index < 39; ++index)
        hero.setSkillValue(*mm8::engineSkill(index), CombinedSkillValue());
    hero.setSkillValue(SKILL_CLUB, CombinedSkillValue::novice());
    hero.setSkillValue(SKILL_MISC, CombinedSkillValue::novice());
    if (mm8::nativeSkill(definition.skill) && !hero.getSkillValue(definition.skill))
        hero.setSkillValue(definition.skill, CombinedSkillValue::novice()); // Equip prerequisite only.
    for (const auto &row : statRows)
        hero._stats[row.attribute] = 50;
    hero._statBonuses.fill(0);
    hero.sAgeModifier = 0;
    hero.sLevelModifier = 0;
    for (Attribute attribute : adverse) {
        hero._stats[attribute] = endpoint - delta(native, attribute);
        ASSERT_GT(hero._stats[attribute], 0) << "Stored stat fixtures stay positive; only the equipped leaf crosses zero";
    }
    GameUI_ReloadPlayerPortraits(se::targetSlot, hero.uCurrentFace);
    hero.health = hero.GetMaxHealth();
    hero.mana = hero.GetMaxMana();
    ASSERT_TRUE(hero.inventory.tryAdd(effect_test::nativeItem(id))); // Declared physical source, not acquisition.
    for (const auto &row : statRows) {
        // No age, condition, buff or NPC scaling before the row: actual and base both equal the stored fixture.
        ASSERT_EQ(hero.GetBaseStat(row.attribute), hero._stats[row.attribute]) << std::to_underlying(row.attribute);
        ASSERT_EQ(hero.GetActualStat(row.attribute), hero._stats[row.attribute]) << std::to_underlying(row.attribute);
    }
}

} // namespace relic_condition_test

GAME_TEST(MM8RelicConditionConsumers, AdverseNativeStatLeavesReachZeroAndNegativeStatsRowsThroughActualEquipConditionAndRemoval) {
    namespace rc = relic_condition_test;
    namespace se = mm8_systems_equipment;
    ASSERT_NO_FATAL_FAILURE(se::initialize(game)); // One initialization; fifth member on nonadjacent roster 49.
    auto &hero = pParty->pCharacters[se::targetSlot];
    const auto adverse = rc::adverseLeaves();
    ASSERT_FALSE(adverse.empty());
    auto text = tapes.drawnTexts();
    test.startTaping();
    int rows = 0;
    int zeroLeaves = 0;
    int negativeLeaves = 0;
    int conditionRows = 0;
    int conditionScaledLeaves = 0;
    int relicRows = 0;
    int artifactRows = 0;
    for (const auto &[native, attributes] : adverse) {
        for (int endpoint : {0, -7}) {
            SCOPED_TRACE(fmt::format("native{} endpoint{}", native, endpoint));
            ASSERT_NO_FATAL_FAILURE(rc::prepare(game, native, attributes, endpoint));
            const ItemId id = static_cast<ItemId>(native);
            const auto others = se::bodies();
            const auto source = rc::normalized(*hero.inventory.find(id));
            const int health = hero.health;
            const int mana = hero.mana;
            const auto gold = pParty->GetGold();
            const auto food = pParty->GetFood();

            game.goToInventory(se::targetSlot);
            ASSERT_NO_FATAL_FAILURE(rc::viewStats(game, hero));
            const auto before = rc::panel(text.back());
            const auto derivedBefore = rc::derived(hero);
            ASSERT_FALSE(before.empty());

            // Property 1: the adverse leaf reaches the exact zero/negative endpoint through actual paperdoll input,
            // and the actual Stats tab draws the signed actual/base pair for every primary row.
            ASSERT_NO_FATAL_FAILURE(se::equip(game, id));
            std::array<int, 7> equipped{};
            for (size_t i = 0; i < rc::statRows.size(); ++i) {
                const Attribute attribute = rc::statRows[i].attribute;
                equipped[i] = hero._stats[attribute] + rc::delta(native, attribute);
                EXPECT_EQ(hero.GetBaseStat(attribute), equipped[i]) << std::to_underlying(attribute);
                EXPECT_EQ(hero.GetActualStat(attribute), equipped[i]) << std::to_underlying(attribute);
            }
            for (Attribute attribute : attributes) {
                EXPECT_EQ(hero.GetActualStat(attribute), endpoint);
                EXPECT_EQ(hero.GetBaseStat(attribute), endpoint);
                if (endpoint)
                    ++negativeLeaves;
                else
                    ++zeroLeaves;
            }
            ASSERT_NO_FATAL_FAILURE(rc::viewStats(game, hero));
            for (size_t i = 0; i < rc::statRows.size(); ++i)
                rc::expectRow(text.back(), rc::statRows[i].label, equipped[i], equipped[i]);
            EXPECT_EQ(hero.health, health);
            EXPECT_EQ(hero.mana, mana);

            // Property 2 (nonzero bases only): under one declared native condition the leaf stays additive after
            // condition scaling. Compared against the same condition after actual removal, not against arithmetic.
            const bool conditioned = endpoint != 0;
            std::array<int, 7> conditionedActual{};
            std::array<int, 7> conditionedBase{};
            if (conditioned) {
                hero.conditions.set(CONDITION_DISEASE_SEVERE, pParty->GetPlayingTime()); // Declared affliction fixture.
                ASSERT_NO_FATAL_FAILURE(rc::guardStatsColourOperands(hero));
                game.tick();
                ASSERT_EQ(current_character_screen_window, WINDOW_CHARACTER_STATS);
                for (size_t i = 0; i < rc::statRows.size(); ++i) {
                    conditionedActual[i] = hero.GetActualStat(rc::statRows[i].attribute);
                    conditionedBase[i] = hero.GetBaseStat(rc::statRows[i].attribute);
                    EXPECT_EQ(conditionedBase[i], equipped[i]); // Conditions never scale the displayed base column.
                    rc::expectRow(text.back(), rc::statRows[i].label, conditionedActual[i], conditionedBase[i]);
                }
            }

            // Property 3: actual removal restores the complete Stats panel and its derived consumers and conserves
            // the item record, the other 49 roster owners, cursor, stored vitals and party resources.
            ASSERT_NO_FATAL_FAILURE(se::removeToBag(game, id));
            ASSERT_NO_FATAL_FAILURE(rc::viewStats(game, hero));
            if (conditioned) {
                ++conditionRows;
                for (size_t i = 0; i < rc::statRows.size(); ++i) {
                    const Attribute attribute = rc::statRows[i].attribute;
                    const int removedActual = hero.GetActualStat(attribute);
                    const int removedBase = hero.GetBaseStat(attribute);
                    EXPECT_EQ(conditionedActual[i] - removedActual, rc::delta(native, attribute)) << std::to_underlying(attribute);
                    EXPECT_EQ(conditionedBase[i] - removedBase, rc::delta(native, attribute)) << std::to_underlying(attribute);
                    EXPECT_EQ(removedBase, hero._stats[attribute]);
                    rc::expectRow(text.back(), rc::statRows[i].label, removedActual, removedBase);
                    if (std::ranges::find(attributes, attribute) != attributes.end() && removedActual < removedBase)
                        ++conditionScaledLeaves;
                }
                hero.conditions.resetAll(); // Declared cleanup of the affliction fixture, not a cure claim.
                ASSERT_NO_FATAL_FAILURE(rc::guardStatsColourOperands(hero));
                game.tick();
                ASSERT_EQ(current_character_screen_window, WINDOW_CHARACTER_STATS);
            }
            EXPECT_EQ(rc::panel(text.back()), before);
            EXPECT_EQ(rc::derived(hero), derivedBefore);
            ASSERT_TRUE(hero.inventory.find(id));
            EXPECT_EQ(hero.inventory.find(id).zone(), INVENTORY_ZONE_GRID);
            EXPECT_EQ(rc::normalized(*hero.inventory.find(id)), source);
            EXPECT_EQ(hero.inventory.size(), 1);
            EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
            EXPECT_EQ(hero.health, health);
            EXPECT_EQ(hero.mana, mana);
            EXPECT_EQ(pParty->GetGold(), gold);
            EXPECT_EQ(pParty->GetFood(), food);
            ASSERT_NO_FATAL_FAILURE(se::otherOwners(others));
            if (pItemTable->items[id].rarity == RARITY_RELIC)
                ++relicRows;
            else
                ++artifactRows;
            ++rows;
        }
    }
    EXPECT_EQ(rows, 2 * static_cast<int>(adverse.size()));
    EXPECT_EQ(zeroLeaves, negativeLeaves);
    EXPECT_GT(zeroLeaves, 0);
    EXPECT_EQ(conditionRows, static_cast<int>(adverse.size()));
    EXPECT_GT(conditionScaledLeaves, 0); // Non-vacuity: Disease scales at least one adverse stored stat.
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("adverse_native_definitions", static_cast<int>(adverse.size()));
    testing::Test::RecordProperty("actual_equip_stats_removal_rows", rows);
    testing::Test::RecordProperty("zero_endpoint_leaves", zeroLeaves);
    testing::Test::RecordProperty("negative_endpoint_leaves", negativeLeaves);
    testing::Test::RecordProperty("condition_composition_rows", conditionRows);
    testing::Test::RecordProperty("condition_scaled_adverse_leaves", conditionScaledLeaves);
    testing::Test::RecordProperty("relic_rows", relicRows);
    testing::Test::RecordProperty("artifact_rows", artifactRows);
}

// GF-O33 RED-STAGE COUNTEREXAMPLE (intentionally unguarded; frozen source, never run in the authoring checkout).
//
// Source chain under the current tracked runtime:
//   GetBaseStat   = stored + items                                      (Character.cpp GetBaseStat)
//   GetActualStat = trunc(trunc(stored*age%/100)*condition%/100) + items + magic + permanent + NPC  (MM8 branch,
//                   MM8CharacterClass.cpp characterStatAfterAgeAndCondition, MM8AgeStats.h, MM8StatCondition.h)
// With the declared stored fixture stored == -delta (> 0) for an independent-reference adverse leaf, the equipped base
// is exactly 0. Under one declared native condition whose live selected percentage for that stat is below 100, the
// actual value is trunc(stored*p/100) - stored < 0. CharacterUI_StatsTab_Draw then passes (actual<0, base==0) to
// UI_GetHealthManaAndOtherQualitiesStringColor, whose actual<base branch evaluates 100*actual/base.
//
// The risky step is the ordinary Stats tab button press. No guard, clamp or substitute base precedes that frame.
// Pre-draw reach is written to stderr (flushed) and as test properties so a crashed child still identifies the reach.
// Post-draw expectations are only what current source establishes independently of the zero divisor: the frame
// completes on the Stats tab, every primary row draws its exact signed actual/base text once, and each open row's tag
// uses Yellow for the zero-base/negative-actual branch. Independent pinned GrayFace StatColorFixHook substitutes
// denominator -1 only when the original base is zero, preserving signed division otherwise. A negative numerator
// divided by -1 exceeds the quarter-base threshold. This tests the correction's visible result even on arm64,
// where an unsanitized integer divide by zero need not trap. A returned frame alone is never red-stage proof.
GAME_TEST(MM8RelicConditionConsumers, ZeroBaseNegativeActualStatsRowReachesColourDivisionThroughActualEquipConditionAndStatsTab) {
    namespace rc = relic_condition_test;
    namespace se = mm8_systems_equipment;
    ASSERT_NO_FATAL_FAILURE(se::initialize(game)); // One initialization; fifth member on nonadjacent roster 49.
    auto &hero = pParty->pCharacters[se::targetSlot];
    const auto adverse = rc::adverseLeaves();
    ASSERT_FALSE(adverse.empty());

    // Live selected-catalog percentage of the declared severe Disease fixture, per primary stat. The probe sets and
    // clears the condition with no intervening tick, so no frame observes it.
    std::array<int, 7> diseasePercent{};
    hero.conditions.resetAll();
    hero.conditions.set(CONDITION_DISEASE_SEVERE, pParty->GetPlayingTime());
    const Condition probed = mm8::characterStatCondition(hero);
    for (const auto &row : rc::statRows)
        diseasePercent[std::to_underlying(row.attribute)] = mm8::characterConditionStatPercent(hero, row.attribute);
    hero.conditions.resetAll();
    ASSERT_EQ(probed, CONDITION_DISEASE_SEVERE) << "Live native order does not select the sole declared Disease fixture";

    // First independent-reference definition (Relics before Artifacts, ascending native id) with an adverse leaf that
    // the live Disease percentage scales below 100%. No item id is hardcoded.
    int native = -1;
    for (bool relicPass : {true, false})
        for (const auto &[candidate, attributes] : adverse) {
            if (native >= 0 || (pItemTable->items[static_cast<ItemId>(candidate)].rarity == RARITY_RELIC) != relicPass)
                continue;
            if (std::ranges::any_of(attributes, [&](Attribute a) {
                    return diseasePercent[std::to_underlying(a)] < 100;
                }))
                native = candidate;
        }
    ASSERT_GE(native, 0) << "GAP: current tracked Disease percentages never scale an adverse native leaf below 100%; "
                            "the zero-base/negative-actual Stats boundary is not established by these rules";
    const ItemId id = static_cast<ItemId>(native);
    const auto &attributes = adverse.at(native);
    std::vector<Attribute> openLeaves;
    for (Attribute attribute : attributes)
        if (diseasePercent[std::to_underlying(attribute)] < 100)
            openLeaves.push_back(attribute);
    SCOPED_TRACE(fmt::format("native{}", native));

    auto text = tapes.drawnTexts();
    test.startTaping();
    ASSERT_NO_FATAL_FAILURE(rc::prepare(game, native, attributes, 0)); // Declared stored = -delta, so equipped base 0.
    const auto others = se::bodies();
    const auto source = rc::normalized(*hero.inventory.find(id));
    const int health = hero.health;
    const int mana = hero.mana;
    const auto gold = pParty->GetGold();
    const auto food = pParty->GetFood();

    // Positive control 1 (guarded): bag-only body on the actual Stats tab.
    game.goToInventory(se::targetSlot);
    ASSERT_NO_FATAL_FAILURE(rc::viewStats(game, hero));
    const auto before = rc::panel(text.back());
    ASSERT_FALSE(before.empty());

    // Ordinary paperdoll equip. Positive control 2 (guarded): equal zero pair actual == base == 0 draws safely.
    ASSERT_NO_FATAL_FAILURE(se::equip(game, id));
    for (Attribute attribute : attributes) {
        ASSERT_EQ(hero.GetBaseStat(attribute), 0) << std::to_underlying(attribute);
        ASSERT_EQ(hero.GetActualStat(attribute), 0) << std::to_underlying(attribute);
    }
    ASSERT_NO_FATAL_FAILURE(rc::viewStats(game, hero));
    for (Attribute attribute : attributes)
        rc::expectRow(text.back(), rc::statRows[std::to_underlying(attribute)].label, 0, 0);

    // Back to the inventory tab (no Stats colour consumer drawn there), then the declared affliction fixture.
    game.goToInventory(se::targetSlot);
    ASSERT_EQ(current_character_screen_window, WINDOW_CHARACTER_INVENTORY);
    hero.conditions.set(CONDITION_DISEASE_SEVERE, pParty->GetPlayingTime()); // Declared affliction fixture.
    ASSERT_EQ(mm8::characterStatCondition(hero), CONDITION_DISEASE_SEVERE);

    // Pre-draw reach receipt: every chosen leaf is exactly on the open branch (base == 0, actual < 0).
    std::array<int, 7> actual{};
    std::array<int, 7> base{};
    for (const auto &row : rc::statRows) {
        actual[std::to_underlying(row.attribute)] = hero.GetActualStat(row.attribute);
        base[std::to_underlying(row.attribute)] = hero.GetBaseStat(row.attribute);
    }
    const std::string open = rc::openColourOperands(hero);
    for (Attribute attribute : openLeaves) {
        const int i = std::to_underlying(attribute);
        const int stored = hero._stats[attribute];
        std::fprintf(stderr, "[MM8-O33-PREDRAW] native=%d rarity=%s attribute=%d stored=%d delta=%d disease_percent=%d "
                             "base=%d actual=%d open=%s\n", native,
            pItemTable->items[id].rarity == RARITY_RELIC ? "relic" : "artifact", i, stored, rc::delta(native, attribute),
            diseasePercent[i], base[i], actual[i], open.c_str());
        testing::Test::RecordProperty(fmt::format("predraw_attribute{}_base", i), base[i]);
        testing::Test::RecordProperty(fmt::format("predraw_attribute{}_actual", i), actual[i]);
        ASSERT_EQ(base[i], 0) << i;
        ASSERT_LT(actual[i], 0) << i;
        ASSERT_TRUE(rc::openZeroBaseBranch(actual[i], base[i])) << i;
    }
    testing::Test::RecordProperty("predraw_native", native);
    testing::Test::RecordProperty("predraw_open_pairs", open);
    std::fprintf(stderr, "[MM8-O33-PREDRAW] pressing CharacterWindow_Stats now (unguarded)\n");
    std::fflush(stderr);

    // THE RISKY ACTUAL INPUT: the Stats tab button, then the frame that draws the panel. Intentionally unguarded.
    game.pressGuiButton("CharacterWindow_Stats");
    game.tick();
    std::fprintf(stderr, "[MM8-O33-POSTDRAW] Stats frame returned\n");
    std::fflush(stderr);
    testing::Test::RecordProperty("postdraw_frame_returned", 1);

    ASSERT_EQ(current_screen_type, SCREEN_CHARACTERS);
    ASSERT_EQ(current_character_screen_window, WINDOW_CHARACTER_STATS);
    const auto drawn = text.back();
    for (const auto &row : rc::statRows)
        rc::expectRow(drawn, row.label, actual[std::to_underlying(row.attribute)], base[std::to_underlying(row.attribute)]);
    const std::string yellow = fmt::format("{::}", Color(255, 255, 100).tag());
    for (Attribute attribute : openLeaves) {
        const int i = std::to_underlying(attribute);
        const std::string tag = rc::rowTag(drawn, rc::statRows[i].label, actual[i], base[i]);
        EXPECT_EQ(tag, yellow) << "attribute" << i << " must use GrayFace's zero-base denominator -1";
    }
    EXPECT_EQ(hero.health, health);
    EXPECT_EQ(hero.mana, mana);

    // Declared cleanup and conservation after an actual removal (all guarded again).
    hero.conditions.resetAll(); // Declared cleanup of the affliction fixture, not a cure claim.
    ASSERT_NO_FATAL_FAILURE(rc::guardStatsColourOperands(hero));
    game.tick();
    ASSERT_NO_FATAL_FAILURE(se::removeToBag(game, id));
    ASSERT_NO_FATAL_FAILURE(rc::viewStats(game, hero));
    EXPECT_EQ(rc::panel(text.back()), before);
    EXPECT_EQ(rc::normalized(*hero.inventory.find(id)), source);
    EXPECT_EQ(hero.inventory.size(), 1);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_EQ(hero.health, health);
    EXPECT_EQ(hero.mana, mana);
    EXPECT_EQ(pParty->GetGold(), gold);
    EXPECT_EQ(pParty->GetFood(), food);
    ASSERT_NO_FATAL_FAILURE(se::otherOwners(others));
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("open_zero_base_leaves", static_cast<int>(openLeaves.size()));
}
