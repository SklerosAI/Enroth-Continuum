#include <array>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Objects/Chest.h"
#include "Engine/MM6/MM6ChestBaseItemPicker.h"
#include "Engine/MM6/MM6ChestDirectArtifactPicker.h"
#include "Engine/MM6/MM6ChestItemFinalizer.h"
#include "Engine/MM6/MM6ChestPlacement.h"

UNIT_TEST(MM6ChestGenerationGuard, BlocksMM6BeforeInheritedChestMutation) {
    EXPECT_EQ(mm6::chestGenerationRoute(GameTitle::MM6), mm6::ChestGenerationRoute::Blocked);
    const size_t chestCount = vChests.size();
    EXPECT_THROW(mm6::generateChestItemsForTitle(GameTitle::MM6), std::runtime_error);
    EXPECT_EQ(vChests.size(), chestCount);
}

UNIT_TEST(MM6ChestGenerationGuard, RoutesMM7AndBlocksUnknownTitles) {
    EXPECT_EQ(mm6::chestGenerationRoute(GameTitle::MM7), mm6::ChestGenerationRoute::InheritedMM7);
    EXPECT_EQ(mm6::chestGenerationRoute(static_cast<GameTitle>(2)), mm6::ChestGenerationRoute::Blocked);
}

UNIT_TEST(MM6ChestGenerationGuard, UsesMM6MarkerRemap) {
    // These cells differ from inherited MM7 remapping.
    auto tier4 = mm6::chestTreasureLevelRangeForMarker(-4, MAP_TREASURE_LEVEL_2);
    ASSERT_TRUE(tier4.has_value());
    EXPECT_EQ(tier4->front(), ITEM_TREASURE_LEVEL_2);
    EXPECT_EQ(tier4->back(), ITEM_TREASURE_LEVEL_3);

    auto tier5 = mm6::chestTreasureLevelRangeForMarker(-5, MAP_TREASURE_LEVEL_1);
    ASSERT_TRUE(tier5.has_value());
    EXPECT_EQ(tier5->front(), ITEM_TREASURE_LEVEL_2);
    EXPECT_EQ(tier5->back(), ITEM_TREASURE_LEVEL_3);

    auto tier6 = mm6::chestTreasureLevelRangeForMarker(-6, MAP_TREASURE_LEVEL_1);
    ASSERT_TRUE(tier6.has_value());
    EXPECT_EQ(tier6->front(), ITEM_TREASURE_LEVEL_3);
    EXPECT_EQ(tier6->back(), ITEM_TREASURE_LEVEL_3);

    auto artifact = mm6::chestTreasureLevelRangeForMarker(-7, MAP_TREASURE_LEVEL_7);
    ASSERT_TRUE(artifact.has_value());
    EXPECT_EQ(artifact->front(), ITEM_TREASURE_LEVEL_7);
    EXPECT_EQ(artifact->back(), ITEM_TREASURE_LEVEL_7);
}

UNIT_TEST(MM6ChestGenerationGuard, RejectsUnprovedMarkerAndMapLevels) {
    EXPECT_FALSE(mm6::chestTreasureLevelRangeForMarker(0, MAP_TREASURE_LEVEL_1));
    EXPECT_FALSE(mm6::chestTreasureLevelRangeForMarker(-8, MAP_TREASURE_LEVEL_1));
    EXPECT_FALSE(mm6::chestTreasureLevelRangeForMarker(-1, static_cast<MapTreasureLevel>(-1)));
    EXPECT_FALSE(mm6::chestTreasureLevelRangeForMarker(-1, static_cast<MapTreasureLevel>(7)));
}

UNIT_TEST(MM6ChestGenerationGuard, BasePickerGivesEveryItemItsWeight) {
    // The any-item roll gave item 1 a chance at weight 0 and the last weighted item one chance less than its weight.
    std::array<int, 399> weights{};
    weights[4] = 3;  // Item 5.
    weights[9] = 2;  // Item 10.
    std::array<std::uint8_t, 30> artifacts{};

    auto zero = mm6::pickChestBaseItemId(GameTitle::MM6, ITEM_TREASURE_LEVEL_4, weights, artifacts, 4);
    ASSERT_TRUE(zero.has_value());
    EXPECT_EQ(zero->itemId, 5);  // Remainder 0.
    EXPECT_EQ(zero->drawsConsumed, 2);  // Artifact candidate is drawn even below tier 6.
    EXPECT_EQ(zero->nextRngState, 3323539102u);
    EXPECT_EQ(zero->generatedArtifactFlags, artifacts);

    auto weighted = mm6::pickChestBaseItemId(GameTitle::MM6, ITEM_TREASURE_LEVEL_4, weights, artifacts, 0);
    ASSERT_TRUE(weighted.has_value());
    EXPECT_EQ(weighted->itemId, 10);
    EXPECT_EQ(weighted->drawsConsumed, 2);
    EXPECT_EQ(weighted->nextRngState, 505908858u);

    std::array<int, 11> picks{};
    std::uint32_t state = 1;
    for (int i = 0; i < 5000; i++) {
        auto pick = mm6::pickChestBaseItemId(GameTitle::MM6, ITEM_TREASURE_LEVEL_4, weights, artifacts, state);
        ASSERT_TRUE(pick.has_value());
        ASSERT_TRUE(pick->itemId == 5 || pick->itemId == 10);
        picks[pick->itemId]++;
        state = pick->nextRngState;
    }
    EXPECT_NEAR(picks[5], 3000, 100);
    EXPECT_NEAR(picks[10], 2000, 100);
}

UNIT_TEST(MM6ChestGenerationGuard, BasePickerStagesTierSixArtifactAndFallback) {
    std::array<int, 399> weights{};
    weights[4] = 3;
    weights[9] = 2;
    std::array<std::uint8_t, 30> artifacts{};

    auto granted = mm6::pickChestBaseItemId(GameTitle::MM6, ITEM_TREASURE_LEVEL_6, weights, artifacts, 17);
    ASSERT_TRUE(granted.has_value());
    EXPECT_EQ(granted->itemId, 404);
    EXPECT_EQ(granted->drawsConsumed, 2);
    EXPECT_EQ(granted->nextRngState, 1743419155u);
    EXPECT_EQ(granted->generatedArtifactFlags[4], 1);
    EXPECT_EQ(artifacts[4], 0);  // A detached result never mutates the caller's state.

    artifacts[4] = 1;
    auto duplicate = mm6::pickChestBaseItemId(GameTitle::MM6, ITEM_TREASURE_LEVEL_6, weights, artifacts, 17);
    ASSERT_TRUE(duplicate.has_value());
    EXPECT_EQ(duplicate->itemId, 5);
    EXPECT_EQ(duplicate->drawsConsumed, 3);
    EXPECT_EQ(duplicate->nextRngState, 1967211914u);
    EXPECT_EQ(duplicate->generatedArtifactFlags, artifacts);

    artifacts.fill(0);
    for (int i = 5; i < 18; ++i)
        artifacts[i] = 1;
    auto limited = mm6::pickChestBaseItemId(GameTitle::MM6, ITEM_TREASURE_LEVEL_6, weights, artifacts, 17);
    ASSERT_TRUE(limited.has_value());
    EXPECT_EQ(limited->itemId, 5);
    EXPECT_EQ(limited->generatedArtifactFlags, artifacts);
}

UNIT_TEST(MM6ChestGenerationGuard, BasePickerUnderAllArtifactsSkipsCollectedWithNoCap) {
    // Under the All Artifacts mod the tier-6 roll skips collected artifacts as well as generated ones, past the cap of
    // 13, with the same draws.
    std::array<int, 399> weights{};
    weights[4] = 3;
    weights[9] = 2;
    std::array<std::uint8_t, 30> generated{};
    for (int i = 5; i < 18; ++i)
        generated[i] = 1;
    std::array<std::uint8_t, 30> collected{};

    auto pastCap = mm6::pickChestBaseItemId(GameTitle::MM6, ITEM_TREASURE_LEVEL_6, weights, generated, 17, &collected);
    ASSERT_TRUE(pastCap.has_value());
    EXPECT_EQ(pastCap->itemId, 404);
    EXPECT_EQ(pastCap->drawsConsumed, 2);
    EXPECT_EQ(pastCap->nextRngState, 1743419155u);
    EXPECT_EQ(pastCap->generatedArtifactFlags[4], 1);

    generated[4] = 1;
    auto again = mm6::pickChestBaseItemId(GameTitle::MM6, ITEM_TREASURE_LEVEL_6, weights, generated, 17, &collected);
    ASSERT_TRUE(again.has_value());
    EXPECT_EQ(again->itemId, 5);  // Generated but never collected.
    EXPECT_EQ(again->drawsConsumed, 3);
    EXPECT_EQ(again->nextRngState, 1967211914u);

    generated[4] = 0;
    collected[4] = 1;
    auto skipped = mm6::pickChestBaseItemId(GameTitle::MM6, ITEM_TREASURE_LEVEL_6, weights, generated, 17, &collected);
    ASSERT_TRUE(skipped.has_value());
    EXPECT_EQ(skipped->itemId, 5);
    EXPECT_EQ(skipped->drawsConsumed, 3);
    EXPECT_EQ(skipped->nextRngState, 1967211914u);

    collected[4] = 2;
    EXPECT_FALSE(mm6::pickChestBaseItemId(GameTitle::MM6, ITEM_TREASURE_LEVEL_6, weights, generated, 17, &collected));
}

UNIT_TEST(MM6ChestGenerationGuard, BasePickerFailsClosedForInvalidInputsAndMM7) {
    std::array<int, 399> weights{};
    weights[4] = 3;
    std::array<std::uint8_t, 30> artifacts{};
    EXPECT_FALSE(mm6::pickChestBaseItemId(GameTitle::MM7, ITEM_TREASURE_LEVEL_4, weights, artifacts, 17));
    EXPECT_FALSE(mm6::pickChestBaseItemId(GameTitle::MM6, ITEM_TREASURE_LEVEL_7, weights, artifacts, 17));
    weights[4] = -1;
    EXPECT_FALSE(mm6::pickChestBaseItemId(GameTitle::MM6, ITEM_TREASURE_LEVEL_4, weights, artifacts, 17));
    weights[4] = 0;
    EXPECT_FALSE(mm6::pickChestBaseItemId(GameTitle::MM6, ITEM_TREASURE_LEVEL_4, weights, artifacts, 17));
    weights[4] = 3;
    artifacts[0] = 2;
    EXPECT_FALSE(mm6::pickChestBaseItemId(GameTitle::MM6, ITEM_TREASURE_LEVEL_4, weights, artifacts, 17));
}

UNIT_TEST(MM6ChestGenerationGuard, FinalizerKeepsPlainPotionFieldsAndWandDraw) {
    mm6::ChestBaseItemPick base{};
    base.itemId = 160;
    base.nextRngState = 505908858u;
    base.drawsConsumed = 2;
    mm6::ChestItemFinalizationRules rules{};
    for (auto &range : rules.standardStrengthRange)
        range = {1, 1};

    auto potion = mm6::finalizeChestAnyItem(GameTitle::MM6, ITEM_TREASURE_LEVEL_4, base,
                                           {160, ITEM_TYPE_POTION, false, 0}, rules);
    ASSERT_TRUE(potion.has_value());
    EXPECT_EQ(potion->itemId, 160);
    EXPECT_EQ(potion->flags, 1u);
    EXPECT_EQ(potion->standardAttributeIndex, 0);
    EXPECT_EQ(potion->standardStrength, 0);
    EXPECT_EQ(potion->numCharges, 0);
    EXPECT_EQ(potion->drawsConsumed, 2);
    EXPECT_EQ(potion->nextRngState, 505908858u);

    base.itemId = 135;
    auto wand = mm6::finalizeChestAnyItem(GameTitle::MM6, ITEM_TREASURE_LEVEL_4, base,
                                         {135, ITEM_TYPE_WAND, true, 50}, rules);
    ASSERT_TRUE(wand.has_value());
    EXPECT_EQ(wand->flags, 0u);
    EXPECT_EQ(wand->numCharges, 54);
    EXPECT_EQ(wand->drawsConsumed, 3);
    EXPECT_EQ(wand->nextRngState, 3539360597u);
    EXPECT_EQ(base.nextRngState, 505908858u);
}

UNIT_TEST(MM6ChestGenerationGuard, FinalizerPreservesStandardZeroRemainderBias) {
    mm6::ChestBaseItemPick base{};
    base.itemId = 200;
    base.nextRngState = 4;
    base.drawsConsumed = 2;
    mm6::ChestItemFinalizationRules rules{};
    for (auto &range : rules.standardStrengthRange)
        range = {1, 1};
    rules.equipmentStandardChance[3] = 100;
    rules.standardAttributeWeightsForType[1] = 3;
    rules.standardAttributeWeightsForType[2] = 2;
    rules.standardStrengthRange[3] = {4, 6};

    auto result = mm6::finalizeChestAnyItem(GameTitle::MM6, ITEM_TREASURE_LEVEL_4, base,
                                           {200, ITEM_TYPE_RING, false, 0}, rules);
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result->standardAttributeIndex, 1);  // Zero roll chooses zero-weight first row.
    EXPECT_EQ(result->standardStrength, 4);
    EXPECT_EQ(result->specialEnchantmentId, 0);
    EXPECT_EQ(result->drawsConsumed, 5);
    EXPECT_EQ(result->nextRngState, 3927378665u);
}

UNIT_TEST(MM6ChestGenerationGuard, FinalizerFiltersSpecialRowsByTier) {
    mm6::ChestBaseItemPick base{};
    base.itemId = 200;
    base.nextRngState = 5;
    base.drawsConsumed = 2;
    mm6::ChestItemFinalizationRules rules{};
    for (auto &range : rules.standardStrengthRange)
        range = {1, 1};
    rules.equipmentStandardChance[3] = 1;
    rules.equipmentSpecialChance[3] = 99;
    rules.specialChancesForType[2] = {2, 3};
    rules.specialChancesForType[4] = {2, 2};
    rules.specialChancesForType[6] = {3, 100};  // Tier 4 excludes level code 3.

    auto equipment = mm6::finalizeChestAnyItem(GameTitle::MM6, ITEM_TREASURE_LEVEL_4, base,
                                               {200, ITEM_TYPE_RING, true, 0}, rules);
    ASSERT_TRUE(equipment.has_value());
    EXPECT_EQ(equipment->specialEnchantmentId, 5);
    EXPECT_EQ(equipment->standardAttributeIndex, 0);
    EXPECT_EQ(equipment->flags, 0u);
    EXPECT_EQ(equipment->drawsConsumed, 4);
    EXPECT_EQ(equipment->nextRngState, 1880463015u);

    base.itemId = 10;
    rules.weaponSpecialChance[2] = 100;
    rules.specialChancesForType = {};
    rules.specialChancesForType[0] = {0, 3};
    rules.specialChancesForType[1] = {1, 2};
    rules.specialChancesForType[2] = {2, 100};
    auto weapon = mm6::finalizeChestAnyItem(GameTitle::MM6, ITEM_TREASURE_LEVEL_3, base,
                                            {10, ITEM_TYPE_BOW, false, 0}, rules);
    ASSERT_TRUE(weapon.has_value());
    EXPECT_EQ(weapon->specialEnchantmentId, 2);
    EXPECT_EQ(weapon->drawsConsumed, 4);
    EXPECT_EQ(weapon->nextRngState, 1880463015u);
}

UNIT_TEST(MM6ChestGenerationGuard, FinalizerStagesArtifactAndRejectsMalformedRows) {
    mm6::ChestBaseItemPick base{};
    base.itemId = 404;
    base.nextRngState = 1743419155u;
    base.drawsConsumed = 2;
    base.generatedArtifactFlags[4] = 1;
    mm6::ChestItemFinalizationRules rules{};
    auto artifact = mm6::finalizeChestAnyItem(GameTitle::MM6, ITEM_TREASURE_LEVEL_6, base,
                                             {}, rules);
    ASSERT_TRUE(artifact.has_value());
    EXPECT_EQ(artifact->flags, 0u);
    EXPECT_EQ(artifact->generatedArtifactFlags[4], 1);
    EXPECT_EQ(artifact->nextRngState, base.nextRngState);
    EXPECT_EQ(artifact->drawsConsumed, base.drawsConsumed);

    base.itemId = 200;
    base.drawsConsumed = 2;
    rules.equipmentStandardChance[3] = 100;
    for (auto &range : rules.standardStrengthRange)
        range = {1, 1};
    EXPECT_FALSE(mm6::finalizeChestAnyItem(GameTitle::MM6, ITEM_TREASURE_LEVEL_4, base,
                                           {200, ITEM_TYPE_RING, false, 0}, rules));
    rules.standardAttributeWeightsForType[0] = 1;
    rules.specialChancesForType[0] = {4, 1};
    EXPECT_FALSE(mm6::finalizeChestAnyItem(GameTitle::MM6, ITEM_TREASURE_LEVEL_4, base,
                                           {200, ITEM_TYPE_RING, false, 0}, rules));
    rules.specialChancesForType[0] = {0, 1};
    EXPECT_FALSE(mm6::finalizeChestAnyItem(GameTitle::MM7, ITEM_TREASURE_LEVEL_4, base,
                                           {200, ITEM_TYPE_RING, false, 0}, rules));
    EXPECT_EQ(base.nextRngState, 1743419155u);
    EXPECT_EQ(base.generatedArtifactFlags[4], 1);
}

UNIT_TEST(MM6ChestGenerationGuard, PlacementStagesGridAndWandChargeDraw) {
    mm6::ChestPlacementInput input;
    input.title = GameTitle::MM6;
    input.width = 3;
    input.height = 2;
    input.rngState = 67;
    input.items[0] = {10, 16, 16, 0};
    input.items[1] = {135, 50, 16, 0};
    input.items[2] = {200, 16, 16, 0};

    auto placed = mm6::placeChestItemsDetached(input);
    ASSERT_TRUE(placed.has_value());
    EXPECT_EQ(placed->placedCount, 3);
    EXPECT_EQ(placed->unplacedCount, 0);
    EXPECT_EQ(placed->flags, 2);
    EXPECT_EQ(placed->drawsConsumed, 206);
    EXPECT_EQ(placed->nextRngState, 4188316497u);
    EXPECT_EQ(placed->items[1].currentCharges, 28);
    EXPECT_EQ(placed->grid[1], 3);   // Third item anchor stores slot + 1.
    EXPECT_EQ(placed->grid[3], 2);   // Wand anchor.
    EXPECT_EQ(placed->grid[4], -4);  // Wand body refers to anchor cell 3.
    EXPECT_EQ(placed->grid[5], 1);   // First item anchor.
    EXPECT_EQ(input.grid[3], 0);
    EXPECT_EQ(input.items[1].currentCharges, 0);
    EXPECT_EQ(input.rngState, 67u);
}

UNIT_TEST(MM6ChestGenerationGuard, PlacementKeepsNoFitItemWithoutExtraWandDraw) {
    mm6::ChestPlacementInput input;
    input.title = GameTitle::MM6;
    input.width = 2;
    input.height = 1;
    input.rngState = 4;
    input.items[0] = {10, 50, 16, 0};
    input.items[1] = {135, 16, 16, 0};

    auto placed = mm6::placeChestItemsDetached(input);
    ASSERT_TRUE(placed.has_value());
    EXPECT_EQ(placed->placedCount, 1);
    EXPECT_EQ(placed->unplacedCount, 1);
    EXPECT_EQ(placed->grid[0], 1);
    EXPECT_EQ(placed->grid[1], -1);
    EXPECT_EQ(placed->items[1].itemId, 135);
    EXPECT_EQ(placed->items[1].currentCharges, 0);
    EXPECT_EQ(placed->drawsConsumed, 192);
    EXPECT_EQ(placed->nextRngState, 3372229316u);
    EXPECT_EQ(placed->flags, 2);  // Original marks initialized even when an item cannot fit.
}

UNIT_TEST(MM6ChestGenerationGuard, PlacementUsesCellsBeyondInheritedNineByNineGrid) {
    mm6::ChestPlacementInput input;
    input.title = GameTitle::MM6;
    input.width = 14;
    input.height = 10;
    input.rngState = 6;
    input.items[0] = {10, 16, 16, 0};

    auto placed = mm6::placeChestItemsDetached(input);
    ASSERT_TRUE(placed.has_value());
    EXPECT_EQ(placed->placedCount, 1);
    EXPECT_EQ(placed->grid[128], 1);
    EXPECT_EQ(placed->drawsConsumed, 255);
    EXPECT_EQ(placed->nextRngState, 2019930943u);
}

UNIT_TEST(MM6ChestGenerationGuard, PlacementRejectsMalformedOrRepeatedInputAtomically) {
    mm6::ChestPlacementInput input;
    input.title = GameTitle::MM6;
    input.width = 2;
    input.height = 1;
    input.rngState = 4;
    input.items[0] = {10, 16, 16, 0};
    input.items[1] = {-1, 16, 16, 0};
    EXPECT_FALSE(mm6::placeChestItemsDetached(input));
    EXPECT_EQ(input.rngState, 4u);
    EXPECT_EQ(input.grid[0], 0);
    EXPECT_EQ(input.flags, 0);

    input.items[1] = {};
    input.grid[0] = 1;
    EXPECT_FALSE(mm6::placeChestItemsDetached(input));
    input.grid[0] = 0;
    input.flags = 2;
    EXPECT_FALSE(mm6::placeChestItemsDetached(input));
    input.flags = 0;
    input.title = GameTitle::MM7;
    EXPECT_FALSE(mm6::placeChestItemsDetached(input));
    input.title = GameTitle::MM6;
    input.width = 141;
    EXPECT_FALSE(mm6::placeChestItemsDetached(input));
}

UNIT_TEST(MM6ChestGenerationGuard, OverflowPlacementLeavesFittingChestAsVanilla) {
    // A chest whose items all fit is laid out as MM6.exe does, with the same random draws.
    mm6::ChestPlacementInput input;
    input.title = GameTitle::MM6;
    input.width = 3;
    input.height = 2;
    input.rngState = 67;
    input.items[0] = {10, 16, 16, 0, 1};
    input.items[1] = {135, 50, 16, 0, 2};
    input.items[2] = {200, 16, 16, 0, 3};
    const auto vanilla = mm6::placeChestItemsDetached(input);
    input.overflow = mm6::ChestOverflow::Paged;
    const auto fixed = mm6::placeChestItemsDetached(input);
    ASSERT_TRUE(vanilla && fixed);
    EXPECT_EQ(fixed->grid, vanilla->grid);
    EXPECT_EQ(fixed->items[1].currentCharges, 28);
    EXPECT_EQ(fixed->drawsConsumed, 206);
    EXPECT_EQ(fixed->nextRngState, 4188316497u);
}

UNIT_TEST(MM6ChestGenerationGuard, OverflowPlacementPutsMostValuableItemFirst) {
    // Only one of the two items fits. MM6.exe showed the first slot's, the fix shows the more valuable one on the first
    // page, and a quest item before anything.
    mm6::ChestPlacementInput input;
    input.title = GameTitle::MM6;
    input.width = 2;
    input.height = 1;
    input.rngState = 4;
    input.overflow = mm6::ChestOverflow::Paged;
    input.items[0] = {10, 16, 16, 0, 1};
    input.items[1] = {20, 50, 16, 0, 50};
    auto placed = mm6::placeChestItemsDetached(input);
    ASSERT_TRUE(placed);
    EXPECT_EQ(placed->grid[0], 2);
    EXPECT_EQ(placed->grid[1], -1);
    EXPECT_EQ(placed->pages, (std::vector<mm6::ChestPageItem>{{1, 0, 0}}));
    EXPECT_EQ(placed->placedCount, 2);
    EXPECT_EQ(placed->unplacedCount, 0);
    EXPECT_EQ(placed->drawsConsumed, 192);

    input.items[0] = {10, 16, 16, 0, 1000};
    input.items[1] = {450, 50, 16, 0, 0};
    placed = mm6::placeChestItemsDetached(input);
    ASSERT_TRUE(placed);
    EXPECT_EQ(placed->grid[0], 2);
    EXPECT_EQ(placed->grid[1], -1);
}

UNIT_TEST(MM6ChestGenerationGuard, PlacementPutsQuestItemFirstInEveryOverflowMode) {
    // A quest item that came after an item filling the chest, or after the chest's area in slot order, had no cell and
    // was hidden. It gets the cell in both overflow modes.
    for (mm6::ChestOverflow overflow : {mm6::ChestOverflow::Hidden, mm6::ChestOverflow::Paged}) {
        mm6::ChestPlacementInput input;
        input.title = GameTitle::MM6;
        input.width = 2;
        input.height = 1;
        input.rngState = 4;
        input.overflow = overflow;
        input.items[0] = {10, 50, 16, 0, 1000};
        input.items[1] = {450, 50, 16, 0, 0};
        auto placed = mm6::placeChestItemsDetached(input);
        ASSERT_TRUE(placed);
        EXPECT_EQ(placed->grid[0], 2);
        EXPECT_EQ(placed->grid[1], -1);
        EXPECT_EQ(placed->drawsConsumed, 192);

        input.width = 1;
        input.items[0] = {10, 16, 16, 0, 1000};
        input.items[1] = {};
        input.items[5] = {450, 16, 16, 0, 0};
        placed = mm6::placeChestItemsDetached(input);
        ASSERT_TRUE(placed);
        EXPECT_EQ(placed->grid[0], 6);
    }
}

UNIT_TEST(MM6ChestGenerationGuard, QuestItemGetsFirstCellWhenBothItemsFit) {
    mm6::ChestPlacementInput input;
    input.title = GameTitle::MM6;
    input.width = 2;
    input.height = 1;
    input.rngState = 4;
    input.items[0] = {10, 16, 16, 0, 1000};
    input.items[1] = {450, 16, 16, 0, 0};

    const auto legacy = mm6::placeChestItemsDetached(input);
    ASSERT_TRUE(legacy);
    input.questItemsFirst = true;
    const auto fixed = mm6::placeChestItemsDetached(input);
    ASSERT_TRUE(fixed);
    EXPECT_EQ(legacy->placedCount, 2);
    EXPECT_EQ(fixed->placedCount, 2);
    EXPECT_EQ(fixed->grid[0], legacy->grid[1]);
    EXPECT_EQ(fixed->grid[1], legacy->grid[0]);
    EXPECT_EQ(fixed->nextRngState, legacy->nextRngState);
}

UNIT_TEST(MM6ChestGenerationGuard, OverflowPlacementCompactsWhenScatterShowsLess) {
    // The shuffle puts the first two-cell item in the middle of a four-cell row, leaving no room for the second. Packed
    // from the left, both fit.
    mm6::ChestPlacementInput input;
    input.title = GameTitle::MM6;
    input.width = 4;
    input.height = 1;
    input.rngState = 2;
    input.items[0] = {10, 50, 16, 0, 5};
    input.items[1] = {11, 50, 16, 0, 5};
    const auto vanilla = mm6::placeChestItemsDetached(input);
    ASSERT_TRUE(vanilla);
    EXPECT_EQ(vanilla->placedCount, 1);
    EXPECT_EQ(vanilla->grid[1], 1);

    input.overflow = mm6::ChestOverflow::Paged;
    const auto fixed = mm6::placeChestItemsDetached(input);
    ASSERT_TRUE(fixed);
    EXPECT_EQ(fixed->placedCount, 2);
    EXPECT_EQ(fixed->unplacedCount, 0);
    EXPECT_EQ(fixed->grid, (std::array<std::int16_t, 140>{1, -1, 2, -3}));
    EXPECT_EQ(fixed->drawsConsumed, 166);
    EXPECT_EQ(fixed->nextRngState, 3573641392u);
}

UNIT_TEST(MM6ChestGenerationGuard, OverflowPlacementPutsTheRestOnLaterPages) {
    // A chest with room for one of its four items. Each takes a page of its own, most valuable first, and the wand on
    // the second page draws its charges.
    mm6::ChestPlacementInput input;
    input.title = GameTitle::MM6;
    input.width = 2;
    input.height = 2;
    input.rngState = 4;
    input.items[0] = {10, 50, 50, 0, 1};
    input.items[1] = {135, 50, 50, 0, 5};
    input.items[2] = {11, 50, 50, 0, 9};
    input.items[3] = {12, 50, 50, 0, 3};
    const auto vanilla = mm6::placeChestItemsDetached(input);
    input.overflow = mm6::ChestOverflow::Paged;
    const auto paged = mm6::placeChestItemsDetached(input);
    ASSERT_TRUE(vanilla && paged);
    EXPECT_TRUE(vanilla->pages.empty());
    EXPECT_EQ(vanilla->items[1].currentCharges, 0);
    EXPECT_EQ(paged->grid, (std::array<std::int16_t, 140>{3, -1, -1, -1}));
    EXPECT_EQ(paged->pages, (std::vector<mm6::ChestPageItem>{{1, 1, 0}, {2, 3, 0}, {3, 0, 0}}));
    EXPECT_EQ(paged->placedCount, 4);
    EXPECT_EQ(paged->unplacedCount, 0);
    EXPECT_GE(paged->items[1].currentCharges, 10);
    EXPECT_LE(paged->items[1].currentCharges, 30);
    EXPECT_EQ(paged->drawsConsumed, vanilla->drawsConsumed + 1);
}

UNIT_TEST(MM6ChestGenerationGuard, DirectArtifactPickerIncludesOriginalExtraCandidate) {
    mm6::DirectArtifactScanMemory memory{};
    auto picked = mm6::pickDirectChestArtifactDetached(GameTitle::MM6, memory, 0);
    ASSERT_TRUE(picked.has_value());
    EXPECT_EQ(picked->candidateCount, 31);  // The original list includes ID 430.
    EXPECT_EQ(picked->itemId, 407);
    EXPECT_EQ(picked->drawsConsumed, 1);
    EXPECT_EQ(picked->nextRngState, 2531011u);
    EXPECT_FALSE(mm6::pickDirectChestArtifactDetached(GameTitle::MM7, memory, 0));
}

UNIT_TEST(MM6ChestGenerationGuard, DirectArtifactPickerMasksByScanSlotAndHasNoThirteenCap) {
    mm6::DirectArtifactScanMemory memory{};
    auto putId = [&memory](int slot, int id) {
        const int offset = slot * 28;
        memory[offset] = id & 255;
        memory[offset + 1] = (id >> 8) & 255;
    };
    putId(400, 429);  // PE marks candidate 400 by scan slot, not item ID 429.
    auto one = mm6::pickDirectChestArtifactDetached(GameTitle::MM6, memory, 16);
    ASSERT_TRUE(one.has_value());
    EXPECT_EQ(one->candidateCount, 30);
    EXPECT_EQ(one->itemId, 401);
    EXPECT_EQ(one->nextRngState, 5955219u);

    for (int slot = 401; slot <= 412; ++slot)
        putId(slot, 400);
    auto thirteen = mm6::pickDirectChestArtifactDetached(GameTitle::MM6, memory, 0);
    ASSERT_TRUE(thirteen.has_value());
    EXPECT_EQ(thirteen->candidateCount, 18);
    EXPECT_EQ(thirteen->itemId, 415);  // Direct source ignores the tier-six 13-artifact cap.
    EXPECT_EQ(thirteen->drawsConsumed, 1);

    for (int slot = 413; slot <= 429; ++slot)
        putId(slot, 400);
    auto extra = mm6::pickDirectChestArtifactDetached(GameTitle::MM6, memory, 0);
    ASSERT_TRUE(extra.has_value());
    EXPECT_EQ(extra->candidateCount, 1);
    EXPECT_EQ(extra->itemId, 430);
    EXPECT_EQ(extra->drawsConsumed, 1);
    putId(430, 400);
    auto none = mm6::pickDirectChestArtifactDetached(GameTitle::MM6, memory, 0);
    ASSERT_TRUE(none.has_value());
    EXPECT_EQ(none->candidateCount, 0);
    EXPECT_EQ(none->itemId, 0);
    EXPECT_EQ(none->drawsConsumed, 0);
    EXPECT_EQ(none->nextRngState, 0u);
}

UNIT_TEST(MM6ChestGenerationGuard, DirectArtifactPickerRejectsUnsafeOriginalMarkWrite) {
    mm6::DirectArtifactScanMemory memory{};
    memory[0] = 400 & 255;
    memory[1] = 400 >> 8;
    EXPECT_FALSE(mm6::pickDirectChestArtifactDetached(GameTitle::MM6, memory, 17));
    EXPECT_EQ(memory[0], 400 & 255);
    EXPECT_EQ(memory[1], 400 >> 8);
}

UNIT_TEST(MM6ChestGenerationGuard, SafeDirectArtifactPolicyStagesUniqueThirtyId) {
    std::array<std::uint8_t, 30> owned{};
    std::array<std::uint8_t, 30> generated{};
    auto first = mm6::pickDirectChestArtifactSafePolicy(GameTitle::MM6, owned, generated, 0);
    ASSERT_TRUE(first.has_value());
    EXPECT_EQ(first->candidateCount, 30);
    EXPECT_EQ(first->itemId, 408);
    EXPECT_EQ(first->drawsConsumed, 1);
    EXPECT_EQ(first->nextRngState, 2531011u);
    EXPECT_EQ(first->generatedArtifactFlags[8], 1);
    EXPECT_EQ(generated[8], 0);

    owned[8] = 1;
    auto second = mm6::pickDirectChestArtifactSafePolicy(GameTitle::MM6, owned, generated, 0);
    ASSERT_TRUE(second.has_value());
    EXPECT_EQ(second->candidateCount, 29);
    EXPECT_EQ(second->itemId, 410);
    EXPECT_EQ(second->generatedArtifactFlags[8], 0);
    EXPECT_EQ(second->generatedArtifactFlags[10], 1);
    EXPECT_FALSE(mm6::pickDirectChestArtifactSafePolicy(GameTitle::MM7, owned, generated, 0));
}

UNIT_TEST(MM6ChestGenerationGuard, SafeDirectArtifactPolicyCapsUnionAndRejectsMalformedFlags) {
    std::array<std::uint8_t, 30> owned{};
    std::array<std::uint8_t, 30> generated{};
    for (int i = 0; i < 12; ++i)
        generated[i] = 1;
    owned[12] = 1;
    auto capped = mm6::pickDirectChestArtifactSafePolicy(GameTitle::MM6, owned, generated, 17);
    ASSERT_TRUE(capped.has_value());
    EXPECT_TRUE(capped->capped);
    EXPECT_EQ(capped->itemId, 0);
    EXPECT_EQ(capped->drawsConsumed, 0);
    EXPECT_EQ(capped->nextRngState, 17u);
    EXPECT_EQ(capped->generatedArtifactFlags, generated);

    owned[12] = 2;
    EXPECT_FALSE(mm6::pickDirectChestArtifactSafePolicy(GameTitle::MM6, owned, generated, 17));
    owned[12] = 0;
    generated[12] = 2;
    EXPECT_FALSE(mm6::pickDirectChestArtifactSafePolicy(GameTitle::MM6, owned, generated, 17));
}

UNIT_TEST(MM6ChestGenerationGuard, SafeDirectArtifactPolicyUnderAllArtifactsSkipsOwnedAndCollected) {
    // Under the All Artifacts mod the direct picker has no cap and skips what the party carries, collected or what was
    // generated.
    std::array<std::uint8_t, 30> owned{};
    std::array<std::uint8_t, 30> generated{};
    std::array<std::uint8_t, 30> collected{};
    for (int i = 0; i < 12; ++i)
        generated[i] = 1;
    owned[12] = 1;
    auto uncapped = mm6::pickDirectChestArtifactSafePolicy(GameTitle::MM6, owned, generated, 0, &collected);
    ASSERT_TRUE(uncapped.has_value());
    EXPECT_FALSE(uncapped->capped);
    EXPECT_EQ(uncapped->candidateCount, 17);
    EXPECT_EQ(uncapped->itemId, 417);
    auto expectedGenerated = generated;
    expectedGenerated[17] = 1;
    EXPECT_EQ(uncapped->generatedArtifactFlags, expectedGenerated);

    collected[17] = 1;
    auto skipped = mm6::pickDirectChestArtifactSafePolicy(GameTitle::MM6, owned, generated, 0, &collected);
    ASSERT_TRUE(skipped.has_value());
    EXPECT_EQ(skipped->candidateCount, 16);
    EXPECT_EQ(skipped->itemId, 420);

    collected[17] = 2;
    EXPECT_FALSE(mm6::pickDirectChestArtifactSafePolicy(GameTitle::MM6, owned, generated, 0, &collected));
}
