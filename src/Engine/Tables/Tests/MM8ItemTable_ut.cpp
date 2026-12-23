#include <array>
#include <charconv>
#include <memory>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/GameTitle.h"
#include "Engine/MM8/MM8TypedItemGeneration.h"
#include "Engine/Tables/ItemTable.h"

#include "Utility/Memory/Blob.h"

UNIT_TEST(MM8ItemTable, OwnedTablesLoad) {
    // MM8's items.txt has an extra note line and numbers items past MM7's 799, and its rnditems.txt is longer, so the loader threw.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    std::unique_ptr<ItemTable> table = std::make_unique<ItemTable>();
    ASSERT_NO_THROW(table->loadTables(GameTitle::MM8, data->textData("potion.txt"), data->textData("potnotes.txt"),
                                      data->textData("stditems.txt"), data->textData("spcitems.txt"),
                                      data->textData("items.txt"), data->textData("rnditems.txt")));

    const ItemData &last = table->items[ITEM_LAST_TABLE_ROW];
    EXPECT_FALSE(last.name.empty());
    EXPECT_EQ(last.spriteId, static_cast<SpriteId>(131));

    for (int id = 686; id <= 691; id++) // The six ores.
        EXPECT_EQ(table->items[static_cast<ItemId>(id)].type, ITEM_TYPE_GEM) << id;

    const ItemData &first = table->items[static_cast<ItemId>(1)];
    EXPECT_EQ(first.uChanceByTreasureLvl[ITEM_TREASURE_LEVEL_1], 5);
    EXPECT_EQ(first.uChanceByTreasureLvl[ITEM_TREASURE_LEVEL_3], 2);
    EXPECT_EQ(first.uChanceByTreasureLvl[ITEM_TREASURE_LEVEL_4], 0);
    EXPECT_EQ(table->itemChanceSumByTreasureLevel[ITEM_TREASURE_LEVEL_1], 446);
    EXPECT_EQ(table->itemChanceSumByTreasureLevel[ITEM_TREASURE_LEVEL_6], 775);
    EXPECT_EQ(table->standardEnchantmentChanceForEquipment[ITEM_TREASURE_LEVEL_6], 75);
    EXPECT_EQ(table->specialEnchantmentChanceForEquipment[ITEM_TREASURE_LEVEL_6], 25);
    EXPECT_EQ(table->specialEnchantmentChanceForWeapons[ITEM_TREASURE_LEVEL_6], 50);

    // Independently pinned original rows distinguish both native cumulative-boundary counterexamples.
    for (int id = 2; id <= 5; ++id)
        EXPECT_EQ(table->items[static_cast<ItemId>(id)].uChanceByTreasureLvl[ITEM_TREASURE_LEVEL_1], 0) << id;
    EXPECT_EQ(table->items[static_cast<ItemId>(6)].uChanceByTreasureLvl[ITEM_TREASURE_LEVEL_1], 5);
    EXPECT_EQ(table->standardEnchantmentChanceSumByItemType[ITEM_TYPE_RING], 205);
    EXPECT_EQ(table->standardEnchantments[ATTRIBUTE_MIGHT].chanceByItemType[ITEM_TYPE_RING], 10);
    EXPECT_EQ(table->standardEnchantments[ATTRIBUTE_INTELLIGENCE].chanceByItemType[ITEM_TYPE_RING], 10);

    // Native 0x455CE7 loads this last row even though its random-generation count at 0x455E00 is only 71.
    const auto &lastSpecial = table->specialEnchantments[ITEM_ENCHANTMENT_OF_FEATHER_FALLING];
    EXPECT_FALSE(lastSpecial.description.empty());
    EXPECT_EQ(lastSpecial.chanceByItemType[ITEM_TYPE_RING], 15);
    EXPECT_EQ(lastSpecial.enchantmentLevel, 1);
}

class MM8TypedChoiceRandom final : public RandomEngine {
 public:
    int value = 0;
    std::vector<int> bounds;

    float randomFloat() override {
        ADD_FAILURE() << "Typed item choice must use a bounded integer draw";
        return 0;
    }
    int random(int hi) override {
        bounds.push_back(hi);
        EXPECT_GT(hi, 0);
        EXPECT_GE(value, 0);
        EXPECT_LT(value, hi);
        return value;
    }
    int peek(int) const override { return value; }
    void seed(int seed) override { value = seed; bounds.clear(); }
};

UNIT_TEST(MM8TypedItemGeneration, NativeRingEndpointsIncludeTheExactCumulativeBoundary) {
    // Independent original level2 ring weights20/15, not a production-generated expected item or seed search.
    const std::array<ItemId, 2> items = {static_cast<ItemId>(137), static_cast<ItemId>(138)};
    const std::array<int, 2> cumulative = {20, 35};
    std::array<int, 2> counts = {};
    for (int raw = 0; raw < 35; ++raw) {
        SCOPED_TRACE(raw);
        MM8TypedChoiceRandom random;
        random.value = raw;
        const auto selected = mm8::selectTypedItem(items, cumulative, random, mm8::TypedItemGenerationMode::VANILLA);
        EXPECT_EQ(selected, static_cast<ItemId>(raw <= 20 ? 137 : 138));
        EXPECT_EQ(random.bounds, std::vector<int>({35}));
        ASSERT_TRUE(selected == static_cast<ItemId>(137) || selected == static_cast<ItemId>(138));
        ++counts[selected == static_cast<ItemId>(137) ? 0 : 1];
    }
    EXPECT_EQ(counts, (std::array<int, 2>{21, 14})); // Finite bounded-value counts, not a frequency/CRT-stream claim.
}

UNIT_TEST(MM8TypedItemGeneration, ZeroWeightsKeepTheFirstCandidateAtAnEqualEndpoint) {
    const std::array<ItemId, 3> items = {static_cast<ItemId>(10), static_cast<ItemId>(11), static_cast<ItemId>(12)};
    struct Case {
        std::array<int, 3> cumulative;
        int raw;
        ItemId expected;
    };
    const std::array<Case, 6> cases = {{{{0, 0, 5}, 0, static_cast<ItemId>(10)},
        {{0, 0, 5}, 1, static_cast<ItemId>(12)}, {{0, 0, 5}, 4, static_cast<ItemId>(12)},
        {{2, 2, 5}, 2, static_cast<ItemId>(10)}, {{2, 2, 5}, 3, static_cast<ItemId>(12)},
        {{5, 5, 5}, 4, static_cast<ItemId>(10)}}};
    for (size_t index = 0; index < cases.size(); ++index) {
        SCOPED_TRACE(index);
        const auto &entry = cases[index];
        MM8TypedChoiceRandom random;
        random.value = entry.raw;
        EXPECT_EQ(mm8::selectTypedItem(items, entry.cumulative, random, mm8::TypedItemGenerationMode::VANILLA), entry.expected);
        EXPECT_EQ(random.bounds, std::vector<int>({5}));
    }
}

UNIT_TEST(MM8TypedItemGeneration, EmptyAndZeroTotalPoolsSkipOnlyTheChoiceDraw) {
    const std::array<ItemId, 2> items = {static_cast<ItemId>(10), static_cast<ItemId>(11)};
    const std::array<int, 2> zeroWeights = {0, 0};
    MM8TypedChoiceRandom zero;
    EXPECT_EQ(mm8::selectTypedItem(items, zeroWeights, zero, mm8::TypedItemGenerationMode::VANILLA), static_cast<ItemId>(10));
    EXPECT_TRUE(zero.bounds.empty());

    const std::array<ItemId, 0> emptyItems = {};
    const std::array<int, 0> emptyWeights = {};
    MM8TypedChoiceRandom empty;
    EXPECT_EQ(mm8::selectTypedItem(emptyItems, emptyWeights, empty, mm8::TypedItemGenerationMode::VANILLA), static_cast<ItemId>(1));
    EXPECT_TRUE(empty.bounds.empty());

    const std::array<ItemId, 1> singleItem = {static_cast<ItemId>(10)};
    const std::array<int, 1> singleWeight = {1};
    MM8TypedChoiceRandom single;
    EXPECT_EQ(mm8::selectTypedItem(singleItem, singleWeight, single, mm8::TypedItemGenerationMode::VANILLA), static_cast<ItemId>(10));
    EXPECT_EQ(single.bounds, std::vector<int>({1}));
}

UNIT_TEST(MM8TypedItemGeneration, GrayFaceRingEndpointsKeepTheOriginalTwentyAndFifteenWeights) {
    const std::array<ItemId, 2> items = {static_cast<ItemId>(137), static_cast<ItemId>(138)};
    const std::array<int, 2> cumulative = {20, 35};
    std::array<int, 2> counts = {};
    for (int raw = 0; raw < 35; ++raw) {
        SCOPED_TRACE(raw);
        MM8TypedChoiceRandom random;
        random.value = raw;
        const ItemId selected = mm8::selectTypedItem(items, cumulative, random, mm8::TypedItemGenerationMode::FIXED);
        EXPECT_EQ(selected, static_cast<ItemId>(raw < 20 ? 137 : 138));
        EXPECT_EQ(random.bounds, std::vector<int>({35}));
        ASSERT_TRUE(selected == static_cast<ItemId>(137) || selected == static_cast<ItemId>(138));
        ++counts[selected == static_cast<ItemId>(137) ? 0 : 1];
    }
    EXPECT_EQ(counts, (std::array<int, 2>{20, 15})); // Finite bounded values, not a random-stream frequency claim.
}

UNIT_TEST(MM8TypedItemGeneration, GrayFacePositivePoolsSkipZeroWeightCandidatesAtTheCorrectBoundary) {
    const std::array<ItemId, 3> items = {static_cast<ItemId>(10), static_cast<ItemId>(11), static_cast<ItemId>(12)};
    struct Case {
        std::array<int, 3> cumulative;
        int raw;
        ItemId expected;
    };
    const std::array<Case, 4> cases = {{{{0, 0, 5}, 0, static_cast<ItemId>(12)},
        {{0, 0, 5}, 4, static_cast<ItemId>(12)}, {{2, 2, 5}, 2, static_cast<ItemId>(12)},
        {{5, 5, 5}, 4, static_cast<ItemId>(10)}}};
    for (const auto &entry : cases) {
        SCOPED_TRACE(entry.raw);
        MM8TypedChoiceRandom random;
        random.value = entry.raw;
        EXPECT_EQ(mm8::selectTypedItem(items, entry.cumulative, random, mm8::TypedItemGenerationMode::FIXED), entry.expected);
        EXPECT_EQ(random.bounds, std::vector<int>({5}));
    }
}

UNIT_TEST(MM8TypedItemGeneration, EmptyAndZeroTotalPoolsBypassTheGrayFaceHookInBothModes) {
    const std::array<ItemId, 2> items = {static_cast<ItemId>(10), static_cast<ItemId>(11)};
    const std::array<int, 2> zeroWeights = {0, 0};
    const std::array<ItemId, 0> emptyItems = {};
    const std::array<int, 0> emptyWeights = {};
    for (auto mode : std::array{mm8::TypedItemGenerationMode::VANILLA, mm8::TypedItemGenerationMode::FIXED}) {
        MM8TypedChoiceRandom zero;
        EXPECT_EQ(mm8::selectTypedItem(items, zeroWeights, zero, mode), static_cast<ItemId>(10));
        EXPECT_TRUE(zero.bounds.empty());
        MM8TypedChoiceRandom empty;
        EXPECT_EQ(mm8::selectTypedItem(emptyItems, emptyWeights, empty, mode), static_cast<ItemId>(1));
        EXPECT_TRUE(empty.bounds.empty());
    }
}

static int matrixNumber(std::string_view cell) {
    if (cell == "no")
        return 0;
    if (cell.starts_with('E'))
        cell.remove_prefix(1);
    int number = 0;
    const auto [end, error] = std::from_chars(cell.data(), cell.data() + cell.size(), number);
    EXPECT_EQ(error, std::errc());
    EXPECT_TRUE(end == cell.data() + cell.size());
    return number;
}

UNIT_TEST(MM8ItemTable, EveryOwnedAlchemyCellKeepsItsRowAndColumnIdentity) {
    const auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    const Blob formulas = data->textData("potion.txt");
    const Blob notes = data->textData("potnotes.txt");
    const auto table = std::make_unique<ItemTable>();
    table->loadTables(GameTitle::MM8, formulas, notes, data->textData("stditems.txt"), data->textData("spcitems.txt"),
                      data->textData("items.txt"), data->textData("rnditems.txt"));
    for (const Blob *source : {&formulas, &notes}) {
        int physicalLine = 0;
        int checkedRows = 0;
        for (const auto &line : source->str() | std::views::split(std::string_view("\r\n"))) {
            if (physicalLine++ == 0 || line.empty())
                continue;
            auto columns = std::string_view(line.begin(), line.end()) | std::views::split('\t');
            const auto idCell = *columns.begin();
            if (idCell.empty())
                continue;
            const int id = matrixNumber(std::string_view(idCell.begin(), idCell.end()));
            if (id < 222 || id > 271)
                continue;
            SCOPED_TRACE(id);
            ASSERT_EQ(id, 222 + checkedRows++);
            int column = 0;
            for (const auto &token : columns) {
                if (column++ < 7)
                    continue;
                if (column > 57)
                    break;
                const int result = matrixNumber(std::string_view(token.begin(), token.end()));
                const auto rowId = static_cast<ItemId>(id);
                const auto colId = static_cast<ItemId>(222 + column - 8);
                if (source == &notes)
                    EXPECT_EQ(table->potionNotes[rowId][colId], result);
                else
                    EXPECT_EQ(std::to_underlying(table->potionCombination[rowId][colId]), result);
            }
            EXPECT_GE(column, 57);
        }
        EXPECT_EQ(checkedRows, 50);
    }
}

UNIT_TEST(MM8ItemTable, AlchemySkipsNonPotionRowsAndExtraCells) {
    // The two arrays use the same coordinates with different value grammars.
    std::string rowPrefix = "header\r\n221\tignored\r\n\tignored\r\n271\t\t\t\t\t\t\t";
    std::string formulas = rowPrefix + "E3";
    std::string notes = rowPrefix + "65535";
    for (int i = 1; i < 49; ++i) {
        formulas += "\tno";
        notes += "\tno";
    }
    formulas += "\t223\tinvalid extra cell";
    notes += "\t29\tinvalid extra cell";

    const auto table = std::make_unique<ItemTable>();
    table->LoadPotions(Blob::fromString(formulas));
    table->LoadPotionNotes(Blob::fromString(notes));
    EXPECT_EQ(std::to_underlying(table->potionCombination[ITEM_LAST_REAL_POTION][ITEM_FIRST_REAL_POTION]), 3);
    EXPECT_EQ(std::to_underlying(table->potionCombination[ITEM_LAST_REAL_POTION][ITEM_LAST_REAL_POTION]), 223);
    EXPECT_EQ(table->potionNotes[ITEM_LAST_REAL_POTION][ITEM_FIRST_REAL_POTION], 65535);
    EXPECT_EQ(table->potionNotes[ITEM_LAST_REAL_POTION][ITEM_LAST_REAL_POTION], 29);
}
