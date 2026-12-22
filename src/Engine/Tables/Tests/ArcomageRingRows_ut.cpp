#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include "Testing/Unit/MM6TestData.h"
#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/GameTitle.h"
#include "Engine/Mods/ArcomageArtifacts.h"
#include "Engine/Tables/ItemTable.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static Blob withModdedRow(const Blob &items, int row) {
    // The shipped table with `row` holding a copy of the item in row 1, as a mod that uses the row would.
    std::string text(items.str());
    const size_t first = text.find("\r\n1\t") + 2;
    const std::string item = text.substr(first + 1, text.find("\r\n", first) - first - 1);
    const std::string prefix = "\r\n" + std::to_string(row) + "\t";
    const size_t start = text.find(prefix) + 2;
    text.replace(start, text.find("\r\n", start) - start, std::to_string(row) + item);
    return Blob::fromString(std::move(text));
}

static std::unique_ptr<ItemTable> mm8Table(const MM8TestData &data, const Blob &items) {
    auto table = std::make_unique<ItemTable>();
    table->loadTables(GameTitle::MM8, data.textData("potion.txt"), data.textData("potnotes.txt"), data.textData("stditems.txt"),
                      data.textData("spcitems.txt"), items, data.textData("rnditems.txt"));
    return table;
}

static std::unique_ptr<ItemTable> mm6Table(const MM6TestData &data, const Blob &items) {
    auto table = std::make_unique<ItemTable>();
    table->loadMm6Tables(data.iconsData("stditems.txt"), data.iconsData("spcitems.txt"), items, data.iconsData("rnditems.txt"));
    return table;
}

static std::string refusal(ItemTable *table, GameTitle title) {
    try {
        arcomage::initializeArtifacts(table, title);
    } catch (const Exception &error) {
        return error.what();
    }
    return {};
}

UNIT_TEST(ArcomageRingRows, MM8RingsTakeOnlyTheShippedEmptyRows) {
    // The championship rings replaced whatever MM8's rows 797 to 799 held, so a mod's item there was lost.
    const auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    const Blob items = data->textData("items.txt");

    auto shipped = mm8Table(*data, items);
    EXPECT_EQ(refusal(shipped.get(), GameTitle::MM8), "");
    EXPECT_EQ(shipped->items[static_cast<ItemId>(797)].iconName, arcomage::magisterIcon);
    EXPECT_EQ(shipped->items[static_cast<ItemId>(798)].iconName, arcomage::architectIcon);
    EXPECT_EQ(shipped->items[static_cast<ItemId>(799)].iconName, arcomage::warlordIcon);

    auto modded = mm8Table(*data, withModdedRow(items, 798));
    const std::string moddedIcon = modded->items[static_cast<ItemId>(798)].iconName;
    ASSERT_EQ(moddedIcon, modded->items[static_cast<ItemId>(1)].iconName);
    EXPECT_TRUE(refusal(modded.get(), GameTitle::MM8).starts_with("Item row 798 "));
    EXPECT_EQ(modded->items[static_cast<ItemId>(798)].iconName, moddedIcon);
    EXPECT_EQ(modded->items[static_cast<ItemId>(797)].iconName, "null"); // No ring was added before the refusal.
}

UNIT_TEST(ArcomageRingRows, MM6RingsTakeOnlyTheShippedEmptyRows) {
    // MM6 reserves rows 299, 399 and 581, which its table leaves empty or doesn't have.
    const auto data = MM6TestData::open();
    if (!data)
        GTEST_SKIP() << mm6TestDataMissing;
    const Blob items = data->iconsData("items.txt");

    auto shipped = mm6Table(*data, items);
    EXPECT_EQ(refusal(shipped.get(), GameTitle::MM6), "");
    EXPECT_EQ(shipped->items[static_cast<ItemId>(299)].iconName, arcomage::magisterIcon);
    EXPECT_EQ(shipped->items[static_cast<ItemId>(399)].iconName, arcomage::architectIcon);
    EXPECT_EQ(shipped->items[static_cast<ItemId>(581)].iconName, arcomage::warlordIcon);

    auto modded = mm6Table(*data, withModdedRow(items, 399));
    const std::string moddedIcon = modded->items[static_cast<ItemId>(399)].iconName;
    ASSERT_EQ(moddedIcon, modded->items[static_cast<ItemId>(1)].iconName);
    EXPECT_TRUE(refusal(modded.get(), GameTitle::MM6).starts_with("Item row 399 "));
    EXPECT_EQ(modded->items[static_cast<ItemId>(399)].iconName, moddedIcon);
}
