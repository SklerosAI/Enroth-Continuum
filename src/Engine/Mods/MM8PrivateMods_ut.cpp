#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

#include "Testing/Unit/UnitTest.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Mods/MM8PrivateMods.h"
#include "Engine/Tables/ItemTable.h"
#include "Library/Image/Png.h"

namespace {
class PrivateFiles {
 public:
    PrivateFiles() {
        auto pattern = (std::filesystem::temp_directory_path() / "mm8-private-XXXXXX").string();
        if (const char *created = ::mkdtemp(pattern.data()))
            root = created;
    }
    ~PrivateFiles() { if (!root.empty()) std::filesystem::remove_all(root); }
    Path path() const { return Path(root.string()); }
    void text(std::string_view relative, std::string_view data) {
        const auto file = root / relative;
        std::filesystem::create_directories(file.parent_path());
        std::ofstream(file, std::ios::binary).write(data.data(), data.size());
    }
    void png(std::string_view instance, int face, std::string_view mood, Color color, int width = 32) {
        const auto data = png::encode(RgbaImage::solid(color, width, 32));
        text(mm8::mods::privatePortraitDirectory(instance, face) + "/" + std::string(mood) + ".png", data.str());
    }
    std::filesystem::path root;
};
} // namespace

UNIT_TEST(MM8PrivateMods, IndependentExactTitleFlags) {
    for (GameTitle title : {GameTitle::MM6, GameTitle::MM7, GameTitle::MM8})
        for (const char *flag : std::array<const char *, 6>{nullptr, "", "0", "true", "01", "1"}) {
            const bool expected = title == GameTitle::MM8 && flag && std::string_view(flag) == "1";
            EXPECT_EQ(mm8::mods::privatePortraitsEnabled(title, flag), expected);
            EXPECT_EQ(mm8::mods::armorOverridesEnabled(title, flag), expected);
        }
}

UNIT_TEST(MM8PrivateMods, RetainedNamesAreCollisionFreeContainedComponents) {
    EXPECT_EQ(mm8::mods::privatePortraitDirectory("mm8:roster-0", 7), "portraits/6d6d38/726f737465722d30/face-7");
    EXPECT_NE(mm8::mods::privatePortraitDirectory("test:a-b", 1), mm8::mods::privatePortraitDirectory("test-a:b", 1));
    for (std::string_view id : {"", "../escape:a", "test:../escape", "test:a:b", "Test:a", "test:"})
        EXPECT_ANY_THROW(mm8::mods::privatePortraitDirectory(id, 0));
    EXPECT_ANY_THROW(mm8::mods::privatePortraitDirectory("test:a", -1));
    EXPECT_ANY_THROW(mm8::mods::privatePortraitDirectory("test:a", 30));
    EXPECT_ANY_THROW(mm8::mods::privatePortraitDirectory("test:" + std::string(125, 'a'), 0));
}

UNIT_TEST(MM8PrivateMods, PortraitMoodFallbackIdentityFaceAndBothEpochs) {
    PrivateFiles files;
    ASSERT_FALSE(files.root.empty());
    const Color normal(23, 61, 111), hurt(177, 41, 29), other(11, 177, 91), replacement(121, 9, 204);
    files.png("test:first", 0, "normal", normal);
    files.png("test:first", 0, "hurt", hurt);
    files.png("test:second", 0, "normal", other);
    mm8::mods::PrivatePortraits portraits;
    const auto get = [&](std::string_view id, int face, PortraitId mood, Condition condition, uint64_t resource = 1, uint64_t session = 1) {
        return portraits.get(GameTitle::MM8, true, files.path(), resource, session, id, face, mood, condition);
    };
    ASSERT_NE(get("test:first", 0, PORTRAIT_NORMAL, CONDITION_GOOD), nullptr);
    EXPECT_EQ(get("test:first", 0, PORTRAIT_NORMAL, CONDITION_GOOD)->size(), Sizei(59, 79));
    EXPECT_EQ(get("test:first", 0, PORTRAIT_NORMAL, CONDITION_GOOD)->rgba()[0][0], normal);
    EXPECT_EQ(get("test:first", 0, PORTRAIT_DMGRECVD_MAJOR, CONDITION_GOOD)->rgba()[0][0], hurt);
    EXPECT_EQ(get("test:first", 0, PORTRAIT_CAST_SPELL, CONDITION_GOOD)->rgba()[0][0], normal);
    EXPECT_EQ(get("test:first", 0, PORTRAIT_NORMAL, CONDITION_DEAD), nullptr);
    EXPECT_EQ(get("test:first", 0, PORTRAIT_NORMAL, CONDITION_ERADICATED), nullptr);
    EXPECT_EQ(get("test:second", 0, PORTRAIT_NORMAL, CONDITION_GOOD)->rgba()[0][0], other);
    EXPECT_EQ(get("test:first", 1, PORTRAIT_NORMAL, CONDITION_GOOD), nullptr);
    EXPECT_EQ(get("test:first", 30, PORTRAIT_NORMAL, CONDITION_GOOD), nullptr); // Used to throw past MM8's 30 faces.
    EXPECT_EQ(get("no-colon", 0, PORTRAIT_NORMAL, CONDITION_GOOD), nullptr);
    files.png("test:first", 0, "normal", replacement);
    EXPECT_EQ(get("test:first", 0, PORTRAIT_NORMAL, CONDITION_GOOD)->rgba()[0][0], normal); // Frozen within this epoch.
    EXPECT_EQ(get("test:first", 0, PORTRAIT_NORMAL, CONDITION_GOOD, 1, 2)->rgba()[0][0], replacement);
    files.png("test:first", 0, "normal", other);
    EXPECT_EQ(get("test:first", 0, PORTRAIT_NORMAL, CONDITION_GOOD, 2, 2)->rgba()[0][0], other);
    EXPECT_EQ(portraits.report().loaded, 1);
    EXPECT_EQ(portraits.get(GameTitle::MM7, true, files.path(), 2, 2, "test:first", 0, PORTRAIT_NORMAL, CONDITION_GOOD), nullptr);
    EXPECT_EQ(portraits.report().status, mm8::mods::PrivateModStatus::DISABLED);
}

UNIT_TEST(MM8PrivateMods, InvalidNormalAndMoodUseSafeFallbackAndBoundedContainedFiles) {
    PrivateFiles files, outside;
    ASSERT_FALSE(files.root.empty());
    ASSERT_FALSE(outside.root.empty());
    const Color normal(7, 17, 29);
    files.png("test:good", 0, "normal", normal);
    files.text(mm8::mods::privatePortraitDirectory("test:good", 0) + "/cast.png", "not a PNG");
    files.png("test:small", 0, "normal", normal, 31);
    files.png("test:large", 0, "normal", normal, 513);
    files.text(mm8::mods::privatePortraitDirectory("test:bytes", 0) + "/normal.png", std::string(4 * 1024 * 1024 + 1, 'x'));
    files.png("test:only-mood", 0, "dead", normal);
    outside.png("test:escape", 0, "normal", normal);
    const auto relative = mm8::mods::privatePortraitDirectory("test:escape", 0) + "/normal.png";
    std::filesystem::create_directories((files.root / relative).parent_path());
    std::error_code linkError;
    std::filesystem::create_symlink(outside.root / relative, files.root / relative, linkError);
    mm8::mods::PrivatePortraits portraits;
    const auto get = [&](std::string_view id, PortraitId mood = PORTRAIT_NORMAL) {
        return portraits.get(GameTitle::MM8, true, files.path(), 1, 1, id, 0, mood, CONDITION_GOOD);
    };
    ASSERT_NE(get("test:good", PORTRAIT_CAST_SPELL), nullptr);
    EXPECT_EQ(get("test:good", PORTRAIT_CAST_SPELL)->rgba()[0][0], normal);
    for (std::string_view id : {"test:small", "test:large", "test:bytes", "test:only-mood"})
        EXPECT_EQ(get(id), nullptr);
    if (!linkError)
        EXPECT_EQ(get("test:escape"), nullptr);
    EXPECT_EQ(portraits.report().loaded, 1);
    EXPECT_GE(portraits.report().ignored, 4);
}

UNIT_TEST(MM8PrivateMods, ArmorPublishesAtomicallyWithinNativeItemAndArmorDomains) {
    PrivateFiles files;
    ASSERT_FALSE(files.root.empty());
    ItemTable native{};
    // Synthetic catalogue boundaries: this proves parsing/domain behavior, not that native item802 is armor.
    for (int id : {1, 802}) {
        native.items[static_cast<ItemId>(id)].type = ITEM_TYPE_ARMOUR;
        native.items[static_cast<ItemId>(id)].damageDice = 3;
        native.items[static_cast<ItemId>(id)].damageMod = 4;
    }
    EXPECT_EQ(mm8::mods::applyPrivateArmorOverrides(GameTitle::MM8, true, files.path(), &native).status,
        mm8::mods::PrivateModStatus::MISSING);
    files.text("armor.tsv", "# bounded native IDs\r\n1\t17\t23\r\n802\t0\t100\n");
    ItemTable selected = native;
    auto report = mm8::mods::applyPrivateArmorOverrides(GameTitle::MM8, true, files.path(), &selected);
    EXPECT_EQ(report.status, mm8::mods::PrivateModStatus::LOADED);
    EXPECT_EQ(report.loaded, 2);
    EXPECT_EQ(selected.items[static_cast<ItemId>(1)].damageDice, 17);
    EXPECT_EQ(selected.items[static_cast<ItemId>(802)].damageMod, 100);
    for (std::string_view invalid : {"1\t8\t9\n0\t1\t2", "1\t8\t9\n803\t1\t2", "1\t8\t9\n2\t1\t2",
        "1\t8\t9\n1\t1\t2", "1\t-1\t9", "1\t101\t9", "1\t8\t9\textra", "1\t8x\t9"}) {
        SCOPED_TRACE(invalid);
        files.text("armor.tsv", invalid);
        selected = native;
        report = mm8::mods::applyPrivateArmorOverrides(GameTitle::MM8, true, files.path(), &selected);
        EXPECT_EQ(report.status, mm8::mods::PrivateModStatus::IGNORED);
        EXPECT_EQ(report.loaded, 0);
        for (int id : {1, 802}) {
            EXPECT_EQ(selected.items[static_cast<ItemId>(id)].damageDice, 3);
            EXPECT_EQ(selected.items[static_cast<ItemId>(id)].damageMod, 4);
        }
    }
    files.text("armor.tsv", std::string(8193, '#'));
    EXPECT_EQ(mm8::mods::applyPrivateArmorOverrides(GameTitle::MM8, true, files.path(), &selected).status,
        mm8::mods::PrivateModStatus::IGNORED);
    for (GameTitle title : {GameTitle::MM6, GameTitle::MM7})
        EXPECT_EQ(mm8::mods::applyPrivateArmorOverrides(title, true, files.path(), &selected).status, mm8::mods::PrivateModStatus::DISABLED);
    EXPECT_EQ(mm8::mods::applyPrivateArmorOverrides(GameTitle::MM8, false, files.path(), &selected).status, mm8::mods::PrivateModStatus::DISABLED);
}

UNIT_TEST(MM8PrivateMods, ArmorRowCountLineLengthAndOutsideSymlinkRefuseBeforePublication) {
    PrivateFiles files, outside;
    ASSERT_FALSE(files.root.empty());
    ASSERT_FALSE(outside.root.empty());
    ItemTable native{};
    std::string rows;
    for (int id = 1; id <= 33; ++id) {
        native.items[static_cast<ItemId>(id)].type = ITEM_TYPE_ARMOUR;
        native.items[static_cast<ItemId>(id)].damageDice = 3;
        rows += std::to_string(id) + "\t8\t9\n";
    }
    files.text("armor.tsv", rows);
    auto report = mm8::mods::applyPrivateArmorOverrides(GameTitle::MM8, true, files.path(), &native);
    EXPECT_EQ(report.status, mm8::mods::PrivateModStatus::IGNORED);
    EXPECT_EQ(native.items[static_cast<ItemId>(1)].damageDice, 3);
    files.text("armor.tsv", "1\t8\t9\n#" + std::string(128, 'x'));
    report = mm8::mods::applyPrivateArmorOverrides(GameTitle::MM8, true, files.path(), &native);
    EXPECT_EQ(report.status, mm8::mods::PrivateModStatus::IGNORED);
    EXPECT_EQ(native.items[static_cast<ItemId>(1)].damageDice, 3);
    outside.text("armor.tsv", "1\t8\t9\n");
    std::filesystem::remove(files.root / "armor.tsv");
    std::error_code error;
    std::filesystem::create_symlink(outside.root / "armor.tsv", files.root / "armor.tsv", error);
    if (!error) {
        report = mm8::mods::applyPrivateArmorOverrides(GameTitle::MM8, true, files.path(), &native);
        EXPECT_EQ(report.status, mm8::mods::PrivateModStatus::IGNORED);
        EXPECT_EQ(native.items[static_cast<ItemId>(1)].damageDice, 3);
    }
}
