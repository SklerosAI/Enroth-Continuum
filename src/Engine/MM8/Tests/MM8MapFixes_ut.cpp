#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8MapFixes.h"
#include "Library/Lod/LodReader.h"
#include "Library/LodFormats/LodFormats.h"
#include "Utility/Memory/Blob.h"
#include "Utility/Sha256.h"

struct MapFixCase {
    std::string_view name;
    bool mm8::MapFixes::*selected;
    size_t fixedSize;
    size_t changedBytes; // Zero when the size changes.
    std::string_view officialHash; // Of the entry in the official MM8Patch 2.5.7 `00 patch.games.lod`, decompressed.
};

static constexpr std::array<MapFixCase, 6> mapFixCases = {{
    {"d38.dlv", &mm8::MapFixes::lostChestArtifact, 162493, 6, "dc6868adde6e3f417c1a3e12d32b989ea81d4631ec99d0c1531893c7b8dabffe"},
    {"eleme.blv", &mm8::MapFixes::duplicateChests, 791706, 23, "a38e0ed7d13e19b055015b8f94ab270fba1d7230d9a65b007e6c5ff6a42582d2"},
    {"d32.blv", &mm8::MapFixes::duplicateChests, 506516, 16, "5617d3125b98368d2ad4a4c24299d151f9dcfe8c320e2a130147d6fdca7bb94b"},
    {"d32.dlv", &mm8::MapFixes::duplicateChests, 166281, 33, "3cd7a21c2e6a6d63fa604278fcf57be1dc01b2c36a63af4cf85407af8509f2d9"},
    {"d46.blv", &mm8::MapFixes::chestFrontClick, 76300, 0, "ab62f993a2e9fbfadb259e504d13f17fe4654a3f66f34c320bd0ac5c6bac8f2f"},
    {"d46.dlv", &mm8::MapFixes::chestFrontClick, 157269, 3, "09b09d41b0914bf871eefe046a2ee41af0c9c33af6456ee059fcd75d680485b3"},
}};

static constexpr mm8::MapFixes allMapFixes = {true, true, true, true};

static mm8::MapFixes onlyFix(bool mm8::MapFixes::*selected) {
    mm8::MapFixes result;
    result.*selected = true;
    return result;
}

UNIT_TEST(MM8MapFixes, UnrecognizedAndForeignMapsAreNeverReplaced) {
    // Only the exact original maps are corrected. Other bytes and titles stay as supplied.
    for (const MapFixCase &file : mapFixCases) {
        const std::string unknown(file.fixedSize, 'x');
        for (GameTitle title : {GameTitle::MM6, GameTitle::MM7, GameTitle::MM8})
            EXPECT_FALSE(mm8::patchedMapFile(title, file.name, unknown, allMapFixes)) << file.name;
    }
}

UNIT_TEST(MM8MapFixes, RecognizedMapsMatchTheOfficialPatchExactly) {
    // Each corrected map is byte for byte the official patch's, and nothing else corrects it.
    auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    for (const MapFixCase &file : mapFixCases) {
        SCOPED_TRACE(file.name);
        const std::string original(data->gamesData(file.name).str());
        const auto fixed = mm8::patchedMapFile(GameTitle::MM8, file.name, original, onlyFix(file.selected));
        ASSERT_TRUE(fixed);
        EXPECT_EQ(fixed->size(), file.fixedSize);
        EXPECT_EQ(sha256(*fixed), file.officialHash);
        if (file.changedBytes) {
            ASSERT_EQ(original.size(), fixed->size());
            size_t changed = 0;
            for (size_t i = 0; i < original.size(); ++i)
                changed += original[i] != (*fixed)[i];
            EXPECT_EQ(changed, file.changedBytes);
        }

        mm8::MapFixes others = allMapFixes;
        others.*file.selected = false;
        EXPECT_FALSE(mm8::patchedMapFile(GameTitle::MM8, file.name, original, others));
        EXPECT_FALSE(mm8::patchedMapFile(GameTitle::MM8, file.name, *fixed, allMapFixes));
        EXPECT_FALSE(mm8::patchedMapFile(GameTitle::MM8, "d01.blv", original, allMapFixes));
        for (GameTitle title : {GameTitle::MM6, GameTitle::MM7})
            EXPECT_FALSE(mm8::patchedMapFile(title, file.name, original, allMapFixes));
        std::string changed(original);
        changed.back() ^= 1;
        EXPECT_FALSE(mm8::patchedMapFile(GameTitle::MM8, file.name, changed, allMapFixes));
    }
}

UNIT_TEST(MM8MapFixes, ArchiveServesOnlyTheSelectedFixes) {
    // Each option corrects only its own maps in games.lod, and only for MM8.
    auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    for (const MapFixCase &selected : mapFixCases) {
        SCOPED_TRACE(selected.name);
        LodReader games(data->read("data/games.lod"));
        mm8::applyMapFixes(&games, GameTitle::MM8, onlyFix(selected.selected));
        for (const MapFixCase &file : mapFixCases) {
            SCOPED_TRACE(file.name);
            const std::string served(lod::decodeMaybeCompressed(games.read(file.name)).str());
            if (file.selected == selected.selected)
                EXPECT_EQ(sha256(served), file.officialHash);
            else
                EXPECT_EQ(served, data->gamesData(file.name).str());
        }
    }

    LodReader games(data->read("data/games.lod"));
    mm8::applyMapFixes(&games, GameTitle::MM7, allMapFixes);
    for (const MapFixCase &file : mapFixCases)
        EXPECT_EQ(lod::decodeMaybeCompressed(games.read(file.name)).str(), data->gamesData(file.name).str()) << file.name;
}

UNIT_TEST(MM8MapFixes, ArenaTorchesLoseOnlyTheirInvisibleFlag) {
    // The Arena's 31 torches were hidden. The fix shows them and changes nothing else.
    auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    constexpr std::array<std::pair<std::string_view, std::string_view>, 2> arena = {{
        {"d42.blv", "3d8a4672855dfaed1e143dd04c917a5b67c507a5e5574668adefa5c40d5756a0"},
        {"d42.dlv", "8f120c551f4ed4b8a112acb9fa59f6ef743426a3943884ea2ddc8ec9e4ed01e8"},
    }};
    for (const auto &[name, fixedHash] : arena) {
        SCOPED_TRACE(name);
        const std::string original(data->gamesData(name).str());
        const auto fixed = mm8::patchedMapFile(GameTitle::MM8, name, original, onlyFix(&mm8::MapFixes::arenaTorches));
        ASSERT_TRUE(fixed);
        ASSERT_EQ(fixed->size(), original.size());
        size_t changed = 0;
        for (size_t i = 0; i < original.size(); ++i)
            changed += original[i] != (*fixed)[i];
        EXPECT_EQ(changed, 31); // The low byte of each torch's flags.
        EXPECT_EQ(sha256(*fixed), fixedHash);

        mm8::MapFixes others = allMapFixes;
        others.arenaTorches = false;
        EXPECT_FALSE(mm8::patchedMapFile(GameTitle::MM8, name, original, others));
        EXPECT_FALSE(mm8::patchedMapFile(GameTitle::MM8, name, *fixed, allMapFixes));
        for (GameTitle title : {GameTitle::MM6, GameTitle::MM7})
            EXPECT_FALSE(mm8::patchedMapFile(title, name, original, allMapFixes));
    }
}
