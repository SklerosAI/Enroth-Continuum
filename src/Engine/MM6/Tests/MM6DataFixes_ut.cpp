#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>

#include "Testing/Unit/UnitTest.h"
#include "Testing/Unit/MM6TestData.h"

#include "Engine/MM6/MM6DataFixes.h"

#include "Utility/Sha256.h"
#include "Utility/String/Ascii.h"

TEST(MM6DataFixes, ExactOriginalScriptsMatchReference) {
    auto data = MM6TestData::open();
    if (!data)
        GTEST_SKIP() << mm6TestDataMissing;
    const char *reference = std::getenv("ENROTH_MM6_PATCH_REFERENCE");
    if (!reference || !*reference)
        GTEST_SKIP() << "Set ENROTH_MM6_PATCH_REFERENCE to the local decoded patch reference";
    const std::filesystem::path directory = std::filesystem::path(reference) / "icons";
    ASSERT_TRUE(std::filesystem::is_directory(directory));
    int changed = 0;
    int unchanged = 0;
    for (const auto &entry : std::filesystem::directory_iterator(directory)) {
        if (entry.path().extension() != ".evt")
            continue;
        const std::string name = entry.path().filename().string();
        SCOPED_TRACE(name);
        std::ifstream file(entry.path(), std::ios::binary);
        ASSERT_TRUE(file);
        const std::string expected{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
        const Blob original = data->iconsData(name);
        const auto patched = mm6::patchedDataFile(GameTitle::MM6, name, original.str(), true);
        if (sha256(original.str()) == sha256(expected)) {
            EXPECT_FALSE(patched);
            ++unchanged;
        } else {
            ASSERT_TRUE(patched);
            EXPECT_EQ(sha256(*patched), sha256(expected));
            ++changed;
        }
    }
    EXPECT_EQ(changed, 34);
    EXPECT_EQ(unchanged, 2);
}

TEST(MM6DataFixes, ExactSourceTitlePolicyAndCase) {
    auto data = MM6TestData::open();
    if (!data)
        GTEST_SKIP() << mm6TestDataMissing;
    const Blob original = data->iconsData("d11.evt");
    const auto patched = mm6::patchedDataFile(GameTitle::MM6, "d11.evt", original.str(), true);
    ASSERT_TRUE(patched);
    const auto upper = mm6::patchedDataFile(GameTitle::MM6, "D11.EVT", original.str(), true);
    ASSERT_TRUE(upper);
    EXPECT_EQ(sha256(*upper), sha256(*patched));
    EXPECT_FALSE(mm6::patchedDataFile(GameTitle::MM7, "d11.evt", original.str(), true));
    EXPECT_FALSE(mm6::patchedDataFile(GameTitle::MM6, "d11.evt", original.str(), false));
    EXPECT_FALSE(mm6::patchedDataFile(GameTitle::MM6, "d19.evt", original.str(), true));
    EXPECT_FALSE(mm6::patchedDataFile(GameTitle::MM6, "../d11.evt", original.str(), true));
    EXPECT_FALSE(mm6::patchedDataFile(GameTitle::MM6, "unrecognized.evt", original.str(), true));
    EXPECT_FALSE(mm6::patchedDataFile(GameTitle::MM6, "d11.evt", *patched, true));
    std::string modified(original.str());
    modified[0] ^= 1;
    EXPECT_FALSE(mm6::patchedDataFile(GameTitle::MM6, "d11.evt", modified, true));
    EXPECT_NE(sha256(original.str()), sha256(*patched));
}

TEST(MM6DataFixes, ExactOriginalTablesMatchReference) {
    auto data = MM6TestData::open();
    if (!data)
        GTEST_SKIP() << mm6TestDataMissing;
    const char *reference = std::getenv("ENROTH_MM6_PATCH_REFERENCE");
    if (!reference || !*reference)
        GTEST_SKIP() << "Set ENROTH_MM6_PATCH_REFERENCE to the local decoded patch reference";
    for (std::string_view name : {"global.txt", "npcnames.txt", "proftext.txt"}) {
        SCOPED_TRACE(name);
        std::ifstream file(std::filesystem::path(reference) / "icons" / name, std::ios::binary);
        ASSERT_TRUE(file);
        const std::string expected{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
        const Blob original = data->iconsData(name);
        const auto patched = mm6::patchedDataFile(GameTitle::MM6, name, original.str(), true);
        ASSERT_TRUE(patched);
        EXPECT_EQ(sha256(*patched), sha256(expected));
        EXPECT_FALSE(mm6::patchedDataFile(GameTitle::MM6, name, original.str(), false));
        EXPECT_FALSE(mm6::patchedDataFile(GameTitle::MM7, name, original.str(), true));
        EXPECT_FALSE(mm6::patchedDataFile(GameTitle::MM6, name, *patched, true));
        std::string modified(original.str());
        modified[0] ^= 1;
        EXPECT_FALSE(mm6::patchedDataFile(GameTitle::MM6, name, modified, true));
    }
}
