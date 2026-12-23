#include <array>
#include <memory>
#include <string>
#include <vector>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/GameTitle.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/HistoryTable.h"
#include "Engine/Tables/ItemTable.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"
#include "Utility/ScopedRollback.h"

UNIT_TEST(MM8CodexParserSafety, HistoryRefusesAnIndexOutsideItsNativeArrayBeforeWriting) {
    // A supplied history row could write before or beyond the native twenty-nine-entry array.
    for (int row : {-1, 29, 2147483647}) {
        SCOPED_TRACE(row);
        HistoryTable table;
        ASSERT_NO_THROW(table.Initialize(Blob::fromString("localized header\r\n28\ttext\tnote\ttitle\r\n")));
        EXPECT_THROW(table.Initialize(Blob::fromString(fmt::format("localized header\r\n{}\tother text\tnote\tother title\r\n", row))), Exception);
        EXPECT_EQ(table.historyLines[28].pText, "text");
        EXPECT_EQ(table.historyLines[28].pPageTitle, "title");
    }
}

UNIT_TEST(MM8CodexParserSafety, OriginalTablesOwnTheirResultsAfterAllSourceBlobsDie) {
    // Original parsers read past the final history/spell rows or freed rnditems before its final section.
    const auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    ScopedRollback<decltype(pSpellDatas)> restore(&pSpellDatas, pSpellDatas);
    HistoryTable history;
    SpellStats spells;
    auto items = std::make_unique<ItemTable>();
    history.Initialize(Blob::copy(data->textData("history.txt")));
    spells.Initialize(Blob::copy(data->textData("spells.txt")), GameTitle::MM8);
    items->loadTables(GameTitle::MM8, data->textData("potion.txt"), data->textData("potnotes.txt"),
        data->textData("stditems.txt"), data->textData("spcitems.txt"), data->textData("items.txt"), data->textData("rnditems.txt"));
    const std::vector<std::string> releasedSourceChurn(64, std::string(8192, '#'));
    EXPECT_FALSE(history.historyLines[1].pText.empty());
    EXPECT_FALSE(history.historyLines[18].pText.empty());
    EXPECT_TRUE(history.historyLines[28].pText.empty());
    EXPECT_FALSE(history.historyLines[28].pPageTitle.empty());
    EXPECT_FALSE(spells.pInfos[SPELL_FIRE_TORCH_LIGHT].name.empty());
    EXPECT_FALSE(spells.pInfos[SPELL_DRAGON_FEAR].name.empty());
    EXPECT_FALSE(spells.pInfos[SPELL_DRAGON_WING_BUFFET].name.empty());
    EXPECT_EQ(items->itemChanceSumByTreasureLevel[ITEM_TREASURE_LEVEL_1], 446);
    EXPECT_EQ(items->itemChanceSumByTreasureLevel[ITEM_TREASURE_LEVEL_6], 775);
    EXPECT_EQ(items->standardEnchantmentChanceForEquipment[ITEM_TREASURE_LEVEL_6], 75);
    EXPECT_EQ(items->specialEnchantmentChanceForEquipment[ITEM_TREASURE_LEVEL_6], 25);
    EXPECT_EQ(items->specialEnchantmentChanceForWeapons[ITEM_TREASURE_LEVEL_6], 50);
    EXPECT_EQ(releasedSourceChurn.front().size(), 8192u);
}

UNIT_TEST(MM8CodexParserSafety, UnusedAndInvalidNativeSpellRowsNeverIndexTheEngineSpellArray) {
    // Native spell rows beyond a supported racial slot must not index engine spell records.
    ScopedRollback<decltype(pSpellDatas)> restore(&pSpellDatas, pSpellDatas);
    for (int row : {-1, 0, 104, 110, 115, 121, 126, 132, 133, 2147483647}) {
        SCOPED_TRACE(row);
        SpellStats spells;
        ASSERT_NO_THROW(spells.Initialize(Blob::fromString(fmt::format(
            "header\r\nheader\r\n"
            "1\tx\tbefore\tnone\tshort\tdescription\tbasic\texpert\tmaster\tgrand\t\t\r\n"
            "{}\tx\tunused\tnone\tshort\tdescription\tbasic\texpert\tmaster\tgrand\t\t\r\n"
            "2\tx\tafter\tnone\tshort\tdescription\tbasic\texpert\tmaster\tgrand\t\t\r\n", row)), GameTitle::MM8));
        for (SpellId id : spells.pInfos.indices())
            EXPECT_EQ(spells.pInfos[id].name, id == SPELL_FIRE_TORCH_LIGHT ? "before" : id == SPELL_FIRE_FIRE_BOLT ? "after" : "");
    }
}
