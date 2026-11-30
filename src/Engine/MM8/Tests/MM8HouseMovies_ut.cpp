#include <cstdint>
#include <string>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/SyntheticPe.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8HouseMovies.h"

#include "Utility/Exception.h"

static constexpr std::uint32_t sectionAddress = 0x4F8000;
static constexpr std::uint32_t tableOffset = 0x6A0;
static constexpr std::uint32_t nameOffset = 0x100;

static void put32(std::string *bytes, std::uint32_t offset, std::uint32_t value) {
    for (int i = 0; i < 4; ++i)
        bytes->at(offset + i) = static_cast<char>(value >> (i * 8));
}

static mm8::Executable makeExecutable(const std::string &bytes) {
    return mm8::Executable(makeSyntheticPe(0x38A317B0, 0xC1D000, sectionAddress,
                                          Blob::fromString(bytes), bytes.size()));
}

UNIT_TEST(MM8HouseMovies, DecodesNativeRecordFieldsAndRefusesMalformedMetadata) {
    std::string bytes(0x3000, '\0');
    bytes.replace(nameOffset, 10, "test-house");
    for (int i = 0; i < mm8::kHouseMovieCount; ++i) {
        const int offset = tableOffset + i * 16;
        put32(&bytes, offset, sectionAddress + nameOffset);
        bytes[offset + 12] = 29;
    }
    bytes[tableOffset + 4] = 8;
    put32(&bytes, tableOffset + 8, 1234);
    bytes[tableOffset + 12] = 14;
    bytes[tableOffset + 13] = 17;
    bytes[tableOffset + 16 + 12] = 35;

    const auto movies = mm8::decodeHouseMovies(makeExecutable(bytes));
    EXPECT_EQ(movies[0].name, "test-house");
    EXPECT_EQ(movies[0].background, 8);
    EXPECT_EQ(movies[0].portrait, 1234);
    EXPECT_EQ(movies[0].type, HOUSE_TYPE_ELEMENTAL_GUILD);
    EXPECT_EQ(movies[0].soundSet, 17);
    EXPECT_EQ(movies[1].type, HOUSE_TYPE_ADVENTURERS_INN);
    EXPECT_EQ(movies.back().type, HOUSE_TYPE_HOUSE);

    bytes[tableOffset + 12] = static_cast<char>(255);
    EXPECT_THROW(mm8::decodeHouseMovies(makeExecutable(bytes)), Exception);
    bytes[tableOffset + 12] = 29;
    put32(&bytes, tableOffset, 0xFFFFFFFF);
    EXPECT_THROW(mm8::decodeHouseMovies(makeExecutable(bytes)), Exception);
    put32(&bytes, tableOffset, sectionAddress + nameOffset);
    put32(&bytes, tableOffset + 8, 0xFFFFFFFF);
    EXPECT_THROW(mm8::decodeHouseMovies(makeExecutable(bytes)), Exception);
    put32(&bytes, tableOffset + 8, 1234);
    bytes.resize(tableOffset + 160 * 16);
    EXPECT_THROW(mm8::decodeHouseMovies(makeExecutable(bytes)), Exception);
}

UNIT_TEST(MM8HouseMovies, OwnedCatalogUsesNativeTypes) {
    const auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    const auto movies = mm8::decodeHouseMovies(mm8::Executable(data->read("mm8-rel.exe")));
    bool elementalGuild = false;
    bool inn = false;
    for (const auto &movie : movies) {
        EXPECT_FALSE(movie.name.empty());
        EXPECT_GE(movie.portrait, 0);
        elementalGuild |= movie.type == HOUSE_TYPE_ELEMENTAL_GUILD;
        inn |= movie.type == HOUSE_TYPE_ADVENTURERS_INN;
    }
    EXPECT_TRUE(elementalGuild);
    EXPECT_TRUE(inn);
}
