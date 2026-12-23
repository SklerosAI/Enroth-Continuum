#include <limits>
#include <memory>
#include <utility>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/GameTitle.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/HistoryTable.h"
#include "Engine/Tables/ItemTable.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"
#include "Utility/ScopedRollback.h"

UNIT_TEST(NativeTableParserSafety, HistoryRejectsOutOfRangeRows) {
    // Invalid history rows could index past the history array.
    HistoryTable history;
    for (int row : {-1, 29})
        EXPECT_THROW(history.Initialize(Blob::fromString(fmt::format("header\r\n{}\ttext\tnote\ttitle\r\n", row))), Exception);

    history.Initialize(Blob::fromString("header\r\n28\t\"text\nmore\"\tnote\t\"title\""));
    EXPECT_EQ(history.historyLines[28].pText, "text\nmore");
    EXPECT_EQ(history.historyLines[28].pPageTitle, "title");
}

UNIT_TEST(NativeTableParserSafety, InvalidSpellRowsDoNotReachTheSpellArrays) {
    // A numeric row outside the spell array could index it during table load.
    ScopedRollback<decltype(pSpellDatas)> restore(&pSpellDatas, pSpellDatas);
    for (GameTitle title : {GameTitle::MM6, GameTitle::MM7, GameTitle::MM8}) {
        SCOPED_TRACE(std::to_underlying(title));
        SpellStats spells;
        for (int row : {std::numeric_limits<int>::min(), 0, 133})
            EXPECT_NO_THROW(spells.Initialize(Blob::fromString(fmt::format(
                "header\r\nheader\r\n{}\tx\tname\tnone\tshort\t\t\t\t\t\tme\t\r\n", row)), title));

        for (const SpellInfo &info : spells.pInfos)
            EXPECT_TRUE(info.name.empty());
    }
}

UNIT_TEST(NativeTableParserSafety, OriginalMM8TablesKeepTheirFinalRowsAfterSourceRelease) {
    // The original table loaders could read past the final rows or release the random item table too early.
    const auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    ScopedRollback<decltype(pSpellDatas)> restore(&pSpellDatas, pSpellDatas);
    HistoryTable history;
    SpellStats spells;
    auto items = std::make_unique<ItemTable>();
    history.Initialize(data->textData("history.txt"));
    spells.Initialize(data->textData("spells.txt"), GameTitle::MM8);
    items->loadTables(GameTitle::MM8, data->textData("potion.txt"), data->textData("potnotes.txt"),
        data->textData("stditems.txt"), data->textData("spcitems.txt"), data->textData("items.txt"), data->textData("rnditems.txt"));

    EXPECT_FALSE(history.historyLines[1].pText.empty());
    EXPECT_FALSE(history.historyLines[18].pText.empty());
    EXPECT_TRUE(history.historyLines[28].pText.empty());
    EXPECT_FALSE(history.historyLines[28].pPageTitle.empty());
    EXPECT_FALSE(spells.pInfos[SPELL_FIRE_TORCH_LIGHT].name.empty());
    EXPECT_FALSE(spells.pInfos[SPELL_DRAGON_WING_BUFFET].name.empty());
    EXPECT_EQ(items->itemChanceSumByTreasureLevel[ITEM_TREASURE_LEVEL_1], 446);
    EXPECT_EQ(items->itemChanceSumByTreasureLevel[ITEM_TREASURE_LEVEL_6], 775);
    EXPECT_EQ(items->standardEnchantmentChanceForEquipment[ITEM_TREASURE_LEVEL_6], 75);
    EXPECT_EQ(items->specialEnchantmentChanceForEquipment[ITEM_TREASURE_LEVEL_6], 25);
    EXPECT_EQ(items->specialEnchantmentChanceForWeapons[ITEM_TREASURE_LEVEL_6], 50);
}
