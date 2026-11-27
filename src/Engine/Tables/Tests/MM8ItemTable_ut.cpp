#include <memory>
#include <utility>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/GameTitle.h"
#include "Engine/Tables/ItemTable.h"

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
}
