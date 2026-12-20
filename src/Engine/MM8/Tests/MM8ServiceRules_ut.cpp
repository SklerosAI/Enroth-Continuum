#include <array>
#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/SyntheticPe.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/Data/TileEnumFunctions.h"
#include "Engine/Graphics/MM8OutdoorTiles.h"
#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8ServiceRules.h"
#include "Engine/MM8/MM8ShopRules.h"
#include "Engine/Snapshots/TableSerialization.h"
#include "Engine/Tables/TileTable.h"

#include "Utility/Exception.h"

static constexpr std::uint32_t kDataAddress = 0x4F2000;
static constexpr std::uint32_t kDataSize = 0x15000;

static mm8::Executable makeExecutable(const std::string &data) {
    return mm8::Executable(makeSyntheticPe(0x38A317B0, 0xC1D000, kDataAddress, Blob::fromString(data), kDataSize).withDisplayPath("test/MM8-Rel.exe"));
}

static void writeI16(std::string &data, std::uint32_t address, int value) {
    data[address - kDataAddress] = static_cast<char>(value & 0xFF);
    data[address - kDataAddress + 1] = static_cast<char>((value >> 8) & 0xFF);
}

template<class Array>
static std::vector<int> values(const Array &array) {
    return std::vector<int>(array.begin(), array.end());
}

UNIT_TEST(MM8ServiceRules, ReadsRowsByHouse) {
    // Shop rows are read by MM8 house id, with the armor shop's two rows and the unsigned training cap.
    std::string data(kDataSize, '\0');
    writeI16(data, 0x502A64 + (13 * 2 + 1) * 10, 5); // Special stock, bottom row of house 28.
    writeI16(data, 0x502A64 + (13 * 2 + 1) * 10 + 8, 33);
    writeI16(data, 0x5027A4 + 13 * 10 + 2, 27); // Standard stock of house 14.
    writeI16(data, 0x502CFC + 12 * 2, -1); // House 101.
    writeI16(data, 0x5031D8 + 33 * 2, 11); // House 172.

    const mm8::ServiceRules rules = mm8::decodeServiceRules(makeExecutable(data));
    EXPECT_EQ(rules.specialStock.armorShops[28][1], (mm8::ShopItemKinds{5, {0, 0, 0, 33}}));
    EXPECT_EQ(rules.specialStock.armorShops[28][0], (mm8::ShopItemKinds{}));
    EXPECT_EQ(rules.standardStock.weaponShops[14].kinds[0], 27);
    EXPECT_EQ(rules.trainingMaxLevels[101], 65535);
    EXPECT_EQ(rules.guildSpellCounts[172], 11);
}

UNIT_TEST(MM8ServiceRules, RefusesValuesOutOfRange) {
    // A treasure level past 6, an item kind past the generator's, a slot count past 12, a spell count past a school or a
    // negative cost means the table isn't where MM8-Rel.exe keeps it.
    struct Case {
        std::uint32_t address = 0;
        int size = 0;
        int value = 0;
    };
    const std::array<Case, 6> cases = {{
        {0x5027A4, 2, 7}, // Level of weapon shop 1.
        {0x502B98 + 11 * 2, 2, -1}, // Special level of alchemist 53.
        {0x502A64 + 2, 2, 48}, // First kind of armor shop 15.
        {0x5029D0 + 4, 1, 13}, // Slots of an alchemist.
        {0x5031D8, 2, 12}, // Spells of guild 139.
        {0x502CD0, 4, -1}, // Cost of topic 400.
    }};
    for (const Case &c : cases) {
        SCOPED_TRACE(c.address);
        std::string data(kDataSize, '\0');
        EXPECT_NO_THROW((void) mm8::decodeServiceRules(makeExecutable(data)));
        for (int i = 0; i < c.size; i++)
            data[c.address - kDataAddress + i] = static_cast<char>((c.value >> (8 * i)) & 0xFF);
        EXPECT_THROW((void) mm8::decodeServiceRules(makeExecutable(data)), Exception);
    }
}

UNIT_TEST(MM8ServiceRules, OwnedExecutable) {
    // MM8-Rel.exe stocks shops, prices guild membership, caps training and fills guilds from these rows.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    const mm8::ServiceRules rules = mm8::decodeServiceRules(mm8::Executable(data->read("mm8-rel.exe")));
    const mm8::ShopStockRules &standard = rules.standardStock;
    const mm8::ShopStockRules &special = rules.specialStock;

    EXPECT_EQ(standard.weaponShops[1], (mm8::ShopItemKinds{1, {23, 27, 25, 20}}));
    EXPECT_EQ(standard.weaponShops[7], (mm8::ShopItemKinds{4, {25, 26, 30, 20}}));
    EXPECT_EQ(standard.weaponShops[14], (mm8::ShopItemKinds{1, {20, 20, 20, 20}}));
    EXPECT_EQ(special.weaponShops[7], (mm8::ShopItemKinds{5, {27, 23, 24, 28}}));

    EXPECT_EQ(standard.armorShops[15][0], (mm8::ShopItemKinds{1, {35, 35, 38, 38}}));
    EXPECT_EQ(standard.armorShops[15][1], (mm8::ShopItemKinds{1, {31, 31, 31, 34}}));
    EXPECT_EQ(special.armorShops[28][1], (mm8::ShopItemKinds{1, {33, 33, 33, 33}}));

    EXPECT_EQ(values(standard.magicShopLevels), (std::vector<int>{1, 2, 2, 3, 3, 4, 4, 3, 1, 1, 1, 1, 1}));
    EXPECT_EQ(special.magicShopLevels[29], 2);
    EXPECT_EQ(values(standard.alchemistLevels), (std::vector<int>{3, 3, 4, 4, 3, 1, 1, 1, 1, 1, 0, 1})); // Overlaps the magic shop levels.
    EXPECT_EQ(values(special.alchemistLevels), (std::vector<int>{2, 3, 3, 4, 5, 5, 1, 1, 1, 1, 1, 1}));

    EXPECT_EQ(values(rules.shopSlotCounts), (std::vector<int>{6, 8, 12, 12}));
    EXPECT_EQ(values(rules.guildJoinCosts), (std::vector<int>{100, 100, 50, 50, 50, 50, 50, 50, 50, 1000, 1000}));
    EXPECT_EQ(values(rules.trainingMaxLevels), (std::vector<int>{5, 15, 25, 25, 200, 200, 65535, 50, 50, 100, 0, 0, 0}));
    EXPECT_EQ(rules.guildSpellCounts[139], 4);
    EXPECT_EQ(rules.guildSpellCounts[142], 11);
    EXPECT_EQ(rules.guildSpellCounts[144], 0); // The first Spell Shop row.
    EXPECT_EQ(rules.guildSpellCounts[146], 10);
    EXPECT_EQ(rules.guildSpellCounts[172], 0);
}

UNIT_TEST(MM8ServiceRules, TaughtSkillsFollowStock) {
    // MM8 shops taught MM7's skills by MM7's stock rows, where MM8-Rel.exe teaches the skills of MM8's own item kinds.
    mm8::ServiceRules rules;
    rules.standardStock.weaponShops[3] = {1, {23, 20, 30, 23}}; // Sword, nothing, Staff.
    rules.specialStock.weaponShops[3] = {1, {28, 29, 24, 25}}; // Mace, Club, Dagger, Axe.
    rules.standardStock.armorShops[16][1] = {1, {34, 31, 35, 33}}; // Shield, Leather, nothing, Plate.
    EXPECT_EQ(mm8::taughtSkills(rules, 1, 3), (std::vector<int>{1, 0, 6, 2, 3})); // Five at most.
    EXPECT_EQ(mm8::taughtSkills(rules, 2, 16), (std::vector<int>{8, 9, 11}));
    EXPECT_EQ(mm8::taughtSkills(rules, 1, 4), std::vector<int>());
    EXPECT_EQ(mm8::taughtSkills(rules, 23, 74), (std::vector<int>{30, 25})); // Regeneration, Merchant.
    EXPECT_EQ(mm8::taughtSkills(rules, 22, 128), std::vector<int>()); // Banks teach nothing.
    EXPECT_THROW((void) mm8::taughtSkills(rules, 1, 15), std::exception);
}

UNIT_TEST(MM8ServiceRules, OwnedTaughtSkills) {
    // The Dagger Wound Island shops teach what their MM8 stock rows hold.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    const mm8::ServiceRules rules = mm8::decodeServiceRules(mm8::Executable(data->read("mm8-rel.exe")));
    EXPECT_EQ(mm8::taughtSkills(rules, 1, 1), (std::vector<int>{1, 5, 3, 6, 0})); // True Mettle: Sword, Bow, Axe, then Mace and Staff from the special stock.
    EXPECT_EQ(mm8::taughtSkills(rules, 2, 15), (std::vector<int>{9, 8})); // The Tannery: Leather, Shield.
}

UNIT_TEST(MM8ServiceRules, TavernRestUsesMinuteClockAndOriginalDawnBoundary) {
    struct Case { int hour; int minute; int expected; };
    const std::array<Case, 8> cases = {{{0, 0, 360}, {4, 59, 61}, {5, 0, 1500}, {5, 59, 1441},
                                      {6, 0, 1440}, {9, 17, 1243}, {23, 30, 390}, {23, 59, 361}}};
    for (const auto &[hour, minute, expected] : cases) {
        SCOPED_TRACE(fmt::format("{}:{}", hour, minute));
        EXPECT_EQ(mm8::tavernRoomRestMinutes(hour, minute), expected);
    }
}

UNIT_TEST(MM8ServiceRules, OwnedRestClockPresentationAndBuffResetConventions) {
    const auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    const mm8::Executable exe(data->read("mm8-rel.exe"));
    const int branch = exe.u8(0x433864 + 409 - 5);
    EXPECT_EQ(exe.i32(0x43364C + branch * 4), 0x4321AA); // Original RentRoom dispatch.
    ASSERT_EQ(exe.u8(0x4321ED), 0xE8);
    EXPECT_EQ(0x4321ED + 5 + exe.i32(0x4321EE), 0x4948F7);
    EXPECT_EQ(exe.u8(0x4321F2), 0x40); // Add one hour before converting to minutes.
    EXPECT_EQ(exe.u8(0x4321F5), 60);
    EXPECT_EQ(exe.i32(0x4321F8), 0xB214C0); // Subtract only the current minute field.
    EXPECT_EQ(exe.u8(0x494901), 5);
    EXPECT_EQ(exe.u8(0x494908), 29);
    ASSERT_TRUE(exe.string(0x4F6168).has_value());
    EXPECT_EQ(*exe.string(0x4F6168), "%s\r078%d");
    ASSERT_TRUE(exe.string(0x4F60D8).has_value());
    EXPECT_EQ(*exe.string(0x4F60D8), "TERRA%04d");
    const int waitBranch = exe.u8(0x433864 + 109 - 5);
    EXPECT_EQ(exe.i32(0x43364C + waitBranch * 4), 0x432646);
    ASSERT_EQ(exe.u8(0x43267C), 0xE8);
    EXPECT_EQ(0x43267C + 5 + exe.i32(0x43267D), 0x4948F7);
    EXPECT_EQ(exe.u8(0x432681), 0x6B); // Direct conversion to minutes, without the room's extra hour.
    EXPECT_EQ(exe.i32(0x432686), 0xB214C0);
    EXPECT_EQ(exe.u8(0x491B76), 0x6A);
    EXPECT_EQ(exe.u8(0x491B77), 20); // The original rest/heal loop clears all twenty personal buff records.
    EXPECT_EQ(exe.u8(0x42F910), 0x6A);
    EXPECT_EQ(exe.u8(0x42F911), 1);
    EXPECT_EQ(exe.u8(0x42F912), 0x5E); // Dispatch prepares ESI = 1.
    EXPECT_EQ(exe.u8(0x4321DE), 0x56); // RentRoom passes that nonzero window flag.
    EXPECT_EQ(exe.i32(0x4EC1A8 + 216), 0x4D10E9); // Native rest window initialization entry.
    ASSERT_EQ(exe.u8(0x4D111C), 0xE8);
    EXPECT_EQ(0x4D111C + 5 + exe.i32(0x4D111D), 0x41F370);
    EXPECT_EQ(exe.u8(0x41F40C), 0x89);
    EXPECT_EQ(exe.u8(0x41F40D), 0x1D); // A nonzero flag stores zero in the required-food field.
    EXPECT_EQ(exe.i32(0x41F40E), 0x5184BC);
}

UNIT_TEST(MM8ServiceRules, WaitUntilDawnUsesNativeMinuteClockWithoutRoomHour) {
    struct Case { int hour; int minute; int expected; };
    const std::array<Case, 6> cases = {{{0, 0, 300}, {4, 59, 1}, {5, 0, 1440}, {5, 59, 1381}, {6, 0, 1380}, {23, 30, 330}}};
    for (const auto &[hour, minute, expected] : cases) {
        SCOPED_TRACE(fmt::format("{}:{}", hour, minute));
        EXPECT_EQ(mm8::restMinutesUntilDawn(hour, minute), expected);
    }
}

UNIT_TEST(MM8ServiceRules, NativeRestFoodUsesOriginalTerrainIdentityAcrossThreeProviders) {
    const auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    const mm8::Executable exe(data->read("mm8-rel.exe"));
    EXPECT_EQ(exe.u8(0x48A8FA), 20); // Native tile terrain field, not the normalized shared tileset.
    EXPECT_EQ(exe.u8(0x48A91B), 4);
    EXPECT_EQ(exe.u8(0x48A91F), 5);
    EXPECT_EQ(exe.u8(0x48A923), 3);
    EXPECT_EQ(exe.u8(0x48A927), 1);
    const std::array costs = {1, 3, 5, 4, 2, 2, 4, 3}; // Original terrain dispatch at 0x48A8FB.
    int mergedTerrainWitnesses = 0;
    for (int provider = 0; provider < 3; ++provider) {
        TileTable table;
        deserialize(data->textData(mm8::outdoorTileTable(provider)), &table, GameTitle::MM8);
        std::set<int> seen;
        for (int id = 0; id < static_cast<int>(table.tileCount()); ++id) {
            const auto &tile = table.tile(id);
            if (!seen.insert(tile.sourceTileset).second)
                continue;
            SCOPED_TRACE(fmt::format("provider {} terrain {}", provider, tile.sourceTileset));
            const int expected = tile.sourceTileset < costs.size() ? costs[tile.sourceTileset] : 2;
            EXPECT_EQ(foodRequiredForTile(GameTitle::MM8, tile), expected);
            mergedTerrainWitnesses += tile.sourceTileset == 3 && tile.tileset == TILESET_DIRT;
        }
    }
    EXPECT_GT(mergedTerrainWitnesses, 0);
}

UNIT_TEST(MM8ServiceRules, NativeRestFoodKeepsMM7TerrainNormalizationSeparate) {
    TileData tile;
    tile.sourceTileset = 3;
    tile.tileset = TILESET_DIRT;
    EXPECT_EQ(foodRequiredForTile(GameTitle::MM8, tile), 4);
    EXPECT_EQ(foodRequiredForTile(GameTitle::MM6, tile), 4);
    EXPECT_EQ(foodRequiredForTile(GameTitle::MM7, tile), 2);
}

UNIT_TEST(MM8ShopRules, NativeArtifactBoundaryAndCorrectedNoValueSalesRemainSeparate) {
    // Native artifacts above MM7's cutoff remain tradable, and GrayFace removes MM8's later special-artifact limit.
    mm8::ShopItemView item{529, ITEM_TYPE_SINGLE_HANDED, SKILL_DAGGER, 30000, false};
    for (int number : {529, 537}) {
        item.number = number;
        EXPECT_FALSE(mm8::shopItemRefusal(item, HOUSE_TYPE_WEAPON_SHOP, false, true));
        EXPECT_TRUE(mm8::shopAcceptsItem(item, HOUSE_TYPE_WEAPON_SHOP, false));
    }
    item.number = 538;
    EXPECT_EQ(mm8::shopItemRefusal(item, HOUSE_TYPE_WEAPON_SHOP, false, true), MERCHANT_PHRASE_INVALID_ACTION);
    EXPECT_FALSE(mm8::shopAcceptsItem(item, HOUSE_TYPE_WEAPON_SHOP, false));
    EXPECT_FALSE(mm8::shopItemRefusal(item, HOUSE_TYPE_WEAPON_SHOP, true, true));
    EXPECT_TRUE(mm8::shopAcceptsItem(item, HOUSE_TYPE_WEAPON_SHOP, true));
    item.number = 539;
    item.baseValue = 0;
    EXPECT_EQ(mm8::shopItemRefusal(item, HOUSE_TYPE_WEAPON_SHOP, true, true), MERCHANT_PHRASE_INVALID_ACTION);
    EXPECT_FALSE(mm8::shopItemRefusal(item, HOUSE_TYPE_WEAPON_SHOP, true, false));
    EXPECT_TRUE(mm8::shopAcceptsItem(item, HOUSE_TYPE_WEAPON_SHOP, true));
    item.number = 600;
    EXPECT_FALSE(mm8::shopAcceptsItem(item, HOUSE_TYPE_WEAPON_SHOP, true));
}

UNIT_TEST(MM8ShopRules, NativeRecipeQuotesDoNotWidenTheSeparateActionGate) {
    // MM8's recipe offer and original GOG transaction use different number ranges. The artifact correction does not change them.
    mm8::ShopItemView item{700, ITEM_TYPE_MESSAGE_SCROLL, SKILL_MISC, 1000, false};
    for (bool corrected : {false, true}) {
        for (int number : {700, 731}) {
            item.number = number;
            EXPECT_FALSE(mm8::shopItemRefusal(item, HOUSE_TYPE_ALCHEMY_SHOP, corrected, true));
            EXPECT_FALSE(mm8::shopAcceptsItem(item, HOUSE_TYPE_ALCHEMY_SHOP, corrected));
            EXPECT_EQ(mm8::shopItemRefusal(item, HOUSE_TYPE_MAGIC_SHOP, corrected, true), MERCHANT_PHRASE_INVALID_ACTION);
        }
        for (int number : {699, 732, 740, 771}) {
            item.number = number;
            EXPECT_EQ(mm8::shopItemRefusal(item, HOUSE_TYPE_ALCHEMY_SHOP, corrected, true), MERCHANT_PHRASE_INVALID_ACTION);
        }
    }
}

UNIT_TEST(MM8ShopRules, CategoryAndStolenRefusalsKeepNativePrecedence) {
    // Number refusal precedes item-category refusal, which precedes stolen-item feedback.
    mm8::ShopItemView item{529, ITEM_TYPE_SINGLE_HANDED, SKILL_DAGGER, 30000, true};
    EXPECT_EQ(mm8::shopItemRefusal(item, HOUSE_TYPE_ARMOR_SHOP, false, true), MERCHANT_PHRASE_INCOMPATIBLE_ITEM);
    EXPECT_EQ(mm8::shopItemRefusal(item, HOUSE_TYPE_WEAPON_SHOP, false, true), MERCAHNT_PHRASE_STOLEN_ITEM);
    item.number = 600;
    EXPECT_EQ(mm8::shopItemRefusal(item, HOUSE_TYPE_ARMOR_SHOP, false, true), MERCHANT_PHRASE_INVALID_ACTION);
    EXPECT_FALSE(mm8::shopAcceptsItem(item, HOUSE_TYPE_WEAPON_SHOP, true));
}

UNIT_TEST(MM8ShopRules, CorrectedNoValueRefusalFollowsCategoryButPrecedesStolenFeedback) {
    // GrayFace inserts its zero-value sale check after type validation and before the native stolen check.
    const mm8::ShopItemView item{529, ITEM_TYPE_SINGLE_HANDED, SKILL_DAGGER, 0, true};
    EXPECT_EQ(mm8::shopItemRefusal(item, HOUSE_TYPE_ARMOR_SHOP, true, true), MERCHANT_PHRASE_INCOMPATIBLE_ITEM);
    EXPECT_EQ(mm8::shopItemRefusal(item, HOUSE_TYPE_WEAPON_SHOP, true, true), MERCHANT_PHRASE_INVALID_ACTION);
    EXPECT_EQ(mm8::shopItemRefusal(item, HOUSE_TYPE_WEAPON_SHOP, true, false), MERCAHNT_PHRASE_STOLEN_ITEM);
}


UNIT_TEST(MM8ShopRules, OriginalCategoryMasksKeepStoredClubMiscAndMaceDistinctAtEveryNumberBoundary) {
    // Independently decoded native quote491D1B..491D70 and action4BDC77..4BDCD3 category truth table.
    // Abstract classifier cells include impossible item combinations and do not claim playable fixtures.
    constexpr std::array<unsigned, 21> trainedSkillMasks = {1, 1, 1, 2, 2, 2, 2, 2, 2, 2,
        0, 0, 0, 8, 8, 0, 4, 8, 0, 0, 0}; // Weapon1, armor2, magic4, alchemy8.
    struct Number { int value; unsigned native; unsigned corrected; };
    constexpr std::array<Number, 17> numbers = {{{0, 0, 0}, {1, 15, 15}, {76, 15, 15}, {77, 15, 15},
        {537, 15, 15}, {538, 0, 15}, {599, 0, 15}, {600, 0, 0}, {699, 0, 0}, {700, 8, 8}, {731, 8, 8},
        {732, 0, 0}, {739, 0, 0}, {740, 0, 0}, {771, 0, 0}, {772, 0, 0}, {802, 0, 0}}};
    for (const auto &number : numbers) {
        for (int type = 0; type <= 20; ++type) {
            for (Skill skill : {SKILL_MISC, SKILL_CLUB, SKILL_MACE}) {
                const unsigned categoryMask = trainedSkillMasks[type] | (skill == SKILL_MACE ? 0 : 4);
                for (bool corrected : {false, true}) {
                    const unsigned numberMask = corrected ? number.corrected : number.native;
                    for (bool stolen : {false, true}) {
                        for (bool selling : {false, true}) {
                            for (int shop = 0; shop < 4; ++shop) {
                                SCOPED_TRACE(fmt::format("number{} type{} skill{} corrected{} stolen{} selling{} shop{}",
                                    number.value, type, std::to_underlying(skill), corrected, stolen, selling, shop));
                                const unsigned bit = 1u << shop;
                                std::optional<MerchantPhrase> expected;
                                if (!(numberMask & bit))
                                    expected = MERCHANT_PHRASE_INVALID_ACTION;
                                else if (!(categoryMask & bit))
                                    expected = MERCHANT_PHRASE_INCOMPATIBLE_ITEM;
                                else if (stolen)
                                    expected = MERCAHNT_PHRASE_STOLEN_ITEM;
                                const mm8::ShopItemView item{number.value, static_cast<ItemType>(type), skill, 100, stolen};
                                const auto house = static_cast<HouseType>(shop + 1);
                                EXPECT_EQ(mm8::shopItemRefusal(item, house, corrected, selling), expected);
                                // Original alchemy message-scroll action interval never intersects an allowed quote interval.
                                const bool accepted = !expected && !(shop == 3 && type == 17);
                                EXPECT_EQ(mm8::shopAcceptsItem(item, house, corrected), accepted);
                            }
                        }
                    }
                }
            }
        }
    }
}
