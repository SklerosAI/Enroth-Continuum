#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Graphics/Image.h"
#include "Engine/Mods/HorseshoeSkillPoints.h"
#include "Engine/Mods/PrivateMods.h"

#include "Library/Image/Png.h"

#include "Utility/ScopeGuard.h"

namespace {

class PortraitTestDirectory {
 public:
    PortraitTestDirectory() {
        std::string pattern = (std::filesystem::temp_directory_path() / "mm7-portraits-XXXXXX").string();
        char *created = ::mkdtemp(pattern.data());
        if (created)
            directory = created;
    }

    ~PortraitTestDirectory() {
        if (!directory.empty())
            std::filesystem::remove_all(directory);
    }

    void write(std::string_view relative, Color color) {
        std::filesystem::path path = directory / relative;
        std::filesystem::create_directories(path.parent_path());
        Blob data = png::encode(RgbaImage::solid(color, 32, 32));
        std::ofstream file(path, std::ios::binary);
        file.write(static_cast<const char *>(data.data()), data.size());
    }

    std::filesystem::path directory;
};

}  // namespace

UNIT_TEST(HorseshoeSkillPoints, DefaultEnabledOnlyForMM6AndMM7) {
    for (GameTitle title : {GameTitle::MM6, GameTitle::MM7}) {
        EXPECT_TRUE(horseshoe::skillPointChoiceEnabled(title, nullptr));
        EXPECT_TRUE(horseshoe::skillPointChoiceEnabled(title, "1"));
        EXPECT_FALSE(horseshoe::skillPointChoiceEnabled(title, "0"));
        EXPECT_FALSE(horseshoe::skillPointChoiceEnabled(title, ""));
        EXPECT_FALSE(horseshoe::skillPointChoiceEnabled(title, "true"));
    }
    for (const char *flag : {static_cast<const char *>(nullptr), "0", "1"})
        EXPECT_FALSE(horseshoe::skillPointChoiceEnabled(GameTitle::MM8, flag));
}

UNIT_TEST(MM7PrivateMods, AllArtifactsStorageRequiresExactMM7OptIn) {
    using mm7::mods::allArtifactsStorageEnabled;

    EXPECT_FALSE(allArtifactsStorageEnabled(GameTitle::MM7, nullptr));
    EXPECT_FALSE(allArtifactsStorageEnabled(GameTitle::MM7, ""));
    EXPECT_FALSE(allArtifactsStorageEnabled(GameTitle::MM7, "0"));
    EXPECT_FALSE(allArtifactsStorageEnabled(GameTitle::MM7, "true"));
    EXPECT_FALSE(allArtifactsStorageEnabled(GameTitle::MM7, "01"));
    EXPECT_TRUE(allArtifactsStorageEnabled(GameTitle::MM7, "1"));
    EXPECT_FALSE(allArtifactsStorageEnabled(GameTitle::MM6, "1"));
}

UNIT_TEST(MM7PrivateMods, ChestRerollRequiresExactMM7OptIn) {
    using mm7::mods::chestRerollEnabled;
    EXPECT_FALSE(chestRerollEnabled(GameTitle::MM7, nullptr));
    EXPECT_FALSE(chestRerollEnabled(GameTitle::MM7, "0"));
    EXPECT_FALSE(chestRerollEnabled(GameTitle::MM7, "true"));
    EXPECT_TRUE(chestRerollEnabled(GameTitle::MM7, "1"));
    EXPECT_FALSE(chestRerollEnabled(GameTitle::MM6, "1"));
}

UNIT_TEST(MM7PrivateMods, MonsterLootRerollRequiresExactMM7OptIn) {
    using mm7::mods::monsterLootRerollEnabled;
    EXPECT_FALSE(monsterLootRerollEnabled(GameTitle::MM7, nullptr));
    EXPECT_FALSE(monsterLootRerollEnabled(GameTitle::MM7, "0"));
    EXPECT_FALSE(monsterLootRerollEnabled(GameTitle::MM7, "true"));
    EXPECT_TRUE(monsterLootRerollEnabled(GameTitle::MM7, "1"));
    EXPECT_FALSE(monsterLootRerollEnabled(GameTitle::MM6, "1"));
}

UNIT_TEST(MM7PrivateMods, DragoonClassRequiresExactMM7OptIn) {
    using mm7::mods::dragoonClassEnabled;
    EXPECT_FALSE(dragoonClassEnabled(GameTitle::MM7, nullptr));
    EXPECT_FALSE(dragoonClassEnabled(GameTitle::MM7, "0"));
    EXPECT_FALSE(dragoonClassEnabled(GameTitle::MM7, "true"));
    EXPECT_TRUE(dragoonClassEnabled(GameTitle::MM7, "1"));
    EXPECT_FALSE(dragoonClassEnabled(GameTitle::MM6, "1"));
}

UNIT_TEST(MM7PrivateMods, VendorRefreshRequiresExactMM7OptIn) {
    using mm7::mods::vendorRefreshEnabled;
    EXPECT_FALSE(vendorRefreshEnabled(GameTitle::MM7, nullptr));
    EXPECT_FALSE(vendorRefreshEnabled(GameTitle::MM7, "0"));
    EXPECT_FALSE(vendorRefreshEnabled(GameTitle::MM7, "true"));
    EXPECT_TRUE(vendorRefreshEnabled(GameTitle::MM7, "1"));
    EXPECT_FALSE(vendorRefreshEnabled(GameTitle::MM6, "1"));
}

UNIT_TEST(MM7PrivateMods, LoadsDragoonClassIconFromModDirectory) {
    PortraitTestDirectory files;
    ASSERT_FALSE(files.directory.empty());
    files.write("dragoon-class-icon.png", Color(20, 30, 40));
    std::unique_ptr<GraphicsImage> icon = mm7::mods::loadDragoonClassIcon(Path(files.directory.string()));
    ASSERT_NE(icon, nullptr);
    EXPECT_EQ(icon->name(), "mm7-mod-dragoon-class-icon");
    EXPECT_EQ(icon->size(), Sizei(32, 32));
}

UNIT_TEST(MM6PrivateMods, AllArtifactsRequiresExactMM6OptIn) {
    using mm6::mods::allArtifactsEnabled;

    EXPECT_FALSE(allArtifactsEnabled(GameTitle::MM6, nullptr));
    EXPECT_FALSE(allArtifactsEnabled(GameTitle::MM6, ""));
    EXPECT_FALSE(allArtifactsEnabled(GameTitle::MM6, "0"));
    EXPECT_FALSE(allArtifactsEnabled(GameTitle::MM6, "true"));
    EXPECT_FALSE(allArtifactsEnabled(GameTitle::MM6, "01"));
    EXPECT_TRUE(allArtifactsEnabled(GameTitle::MM6, "1"));
    EXPECT_FALSE(allArtifactsEnabled(GameTitle::MM7, "1"));
}

UNIT_TEST(MM6PrivateMods, MonsterLootRerollRequiresExactMM6OptIn) {
    using mm6::mods::monsterLootRerollEnabled;

    EXPECT_FALSE(monsterLootRerollEnabled(GameTitle::MM6, nullptr));
    EXPECT_FALSE(monsterLootRerollEnabled(GameTitle::MM6, ""));
    EXPECT_FALSE(monsterLootRerollEnabled(GameTitle::MM6, "0"));
    EXPECT_FALSE(monsterLootRerollEnabled(GameTitle::MM6, "true"));
    EXPECT_FALSE(monsterLootRerollEnabled(GameTitle::MM6, "01"));
    EXPECT_TRUE(monsterLootRerollEnabled(GameTitle::MM6, "1"));
    EXPECT_FALSE(monsterLootRerollEnabled(GameTitle::MM7, "1"));
}

UNIT_TEST(MM6PrivateMods, ChestRerollRequiresExactMM6OptIn) {
    using mm6::mods::chestRerollEnabled;

    EXPECT_FALSE(chestRerollEnabled(GameTitle::MM6, nullptr));
    EXPECT_FALSE(chestRerollEnabled(GameTitle::MM6, ""));
    EXPECT_FALSE(chestRerollEnabled(GameTitle::MM6, "0"));
    EXPECT_FALSE(chestRerollEnabled(GameTitle::MM6, "true"));
    EXPECT_FALSE(chestRerollEnabled(GameTitle::MM6, "01"));
    EXPECT_TRUE(chestRerollEnabled(GameTitle::MM6, "1"));
    EXPECT_FALSE(chestRerollEnabled(GameTitle::MM7, "1"));
}

UNIT_TEST(MM7PrivatePortraits, MoodMapping) {
    using mm7::mods::PortraitMood;
    using mm7::mods::portraitMood;
    EXPECT_EQ(portraitMood(PORTRAIT_NORMAL, CONDITION_GOOD), PortraitMood::Normal);
    EXPECT_EQ(portraitMood(PORTRAIT_NORMAL, CONDITION_ZOMBIE), PortraitMood::Zombie);
    EXPECT_EQ(portraitMood(PORTRAIT_TALK, CONDITION_GOOD), PortraitMood::Normal);
    EXPECT_EQ(portraitMood(PORTRAIT_MOUTH_OPEN_A, CONDITION_GOOD), PortraitMood::Talk);
    EXPECT_EQ(portraitMood(PORTRAIT_DMGRECVD_MAJOR, CONDITION_GOOD), PortraitMood::Pain);
    EXPECT_EQ(portraitMood(PORTRAIT_POISONED, CONDITION_POISON_WEAK), PortraitMood::Sick);
    EXPECT_EQ(portraitMood(PORTRAIT_PETRIFIED, CONDITION_PETRIFIED), PortraitMood::Stone);
    EXPECT_EQ(portraitMood(PORTRAIT_NORMAL, CONDITION_ERADICATED), PortraitMood::Eradicated);
}

UNIT_TEST(MM7PrivatePortraits, LoadingAndFallback) {
    PortraitTestDirectory files;
    ASSERT_FALSE(files.directory.empty());
    files.write("portraits/1/normal.png", Color(20, 30, 40));
    files.write("portraits/1/hurt.png", Color(80, 90, 100));
    files.write("portraits/1/sleep.png", Color(40, 50, 60));
    files.write("portraits/1/zombie.png", Color(100, 110, 120));
    files.write("portrait-2.png", Color(10, 20, 30));
    {
        std::filesystem::path invalid = files.directory / "portraits/2/normal.png";
        std::filesystem::create_directories(invalid.parent_path());
        std::ofstream(invalid, std::ios::binary) << "invalid PNG";
    }
    files.write("portraits/3/dead.png", Color(1, 2, 3)); // No normal: slot stays original.

    mm7::mods::PrivatePortraits portraits;
    EXPECT_EQ(portraits.loadedSlotCount(), 0);
    portraits.load(Path(files.directory.string()));
    EXPECT_EQ(portraits.loadedSlotCount(), 2);

    GraphicsImage *normal = portraits.get(0, PORTRAIT_NORMAL, CONDITION_GOOD);
    ASSERT_NE(normal, nullptr);
    EXPECT_EQ(normal->name(), "mm7-mod-portrait-1-normal");
    EXPECT_EQ(normal->size(), Sizei(32, 32));
    EXPECT_EQ(portraits.get(0, PORTRAIT_DMGRECVD_MAJOR, CONDITION_GOOD)->name(), "mm7-mod-portrait-1-hurt");
    EXPECT_EQ(portraits.get(0, PORTRAIT_UNCONSCIOUS, CONDITION_GOOD)->name(), "mm7-mod-portrait-1-sleep");
    EXPECT_EQ(portraits.get(0, PORTRAIT_NORMAL, CONDITION_ZOMBIE)->name(), "mm7-mod-portrait-1-zombie");
    EXPECT_EQ(portraits.get(0, PORTRAIT_TALK, CONDITION_GOOD), normal);
    EXPECT_EQ(portraits.get(0, PORTRAIT_DEAD, CONDITION_DEAD), nullptr);
    EXPECT_EQ(portraits.get(0, PORTRAIT_ERADICATED, CONDITION_ERADICATED), nullptr);
    EXPECT_EQ(portraits.get(1, PORTRAIT_NORMAL, CONDITION_GOOD)->name(), "mm7-mod-portrait-2-normal");
    EXPECT_EQ(portraits.get(2, PORTRAIT_DEAD, CONDITION_DEAD), nullptr);
    EXPECT_EQ(portraits.get(3, PORTRAIT_NORMAL, CONDITION_GOOD), nullptr);
    EXPECT_EQ(portraits.get(-1, PORTRAIT_NORMAL, CONDITION_GOOD), nullptr);
}

UNIT_TEST(MM8PrivateMods, FortuneCapabilitiesRequireExactTitleAndSeparateFlags) {
    for (const char *flag : std::array<const char *, 7>{nullptr, "", "0", "true", "01", " 1", "1 "}) {
        EXPECT_FALSE(mm8::mods::monsterLootRerollEnabled(GameTitle::MM8, flag));
        EXPECT_FALSE(mm8::mods::chestRerollEnabled(GameTitle::MM8, flag));
    }
    EXPECT_TRUE(mm8::mods::monsterLootRerollEnabled(GameTitle::MM8, "1"));
    EXPECT_TRUE(mm8::mods::chestRerollEnabled(GameTitle::MM8, "1"));
    for (GameTitle title : {GameTitle::MM6, GameTitle::MM7}) {
        EXPECT_FALSE(mm8::mods::monsterLootRerollEnabled(title, "1"));
        EXPECT_FALSE(mm8::mods::chestRerollEnabled(title, "1"));
    }
    EXPECT_FALSE(mm6::mods::monsterLootRerollEnabled(GameTitle::MM8, "1"));
    EXPECT_FALSE(mm7::mods::monsterLootRerollEnabled(GameTitle::MM8, "1"));
    EXPECT_FALSE(mm6::mods::chestRerollEnabled(GameTitle::MM8, "1"));
    EXPECT_FALSE(mm7::mods::chestRerollEnabled(GameTitle::MM8, "1"));
}

UNIT_TEST(MM8PrivateMods, VendorAndHorseshoeFlagsStayTitleIsolated) {
    for (const char *flag : std::array<const char *, 7>{nullptr, "", "0", "true", "01", " 1", "1 "})
        EXPECT_FALSE(mm8::mods::vendorRefreshEnabled(GameTitle::MM8, flag));
    EXPECT_TRUE(mm8::mods::vendorRefreshEnabled(GameTitle::MM8, "1"));
    for (const char *flag : std::array<const char *, 5>{nullptr, "", "1", "false", "00"})
        EXPECT_TRUE(mm8::mods::horseshoeSkillPointChoiceEnabled(GameTitle::MM8, flag));
    EXPECT_FALSE(mm8::mods::horseshoeSkillPointChoiceEnabled(GameTitle::MM8, "0"));
    for (GameTitle title : {GameTitle::MM6, GameTitle::MM7}) {
        EXPECT_FALSE(mm8::mods::vendorRefreshEnabled(title, "1"));
        EXPECT_FALSE(mm8::mods::horseshoeSkillPointChoiceEnabled(title, nullptr));
        EXPECT_FALSE(mm8::mods::horseshoeSkillPointChoiceEnabled(title, "1"));
    }
}

UNIT_TEST(MM8PrivateMods, EnhancedMinotaurRequiresItsOwnExactOptIn) {
    for (const char *flag : std::array<const char *, 7>{nullptr, "", "0", "true", "01", " 1", "1 "})
        EXPECT_FALSE(mm8::mods::enhancedMinotaurEnabled(GameTitle::MM8, flag));
    EXPECT_TRUE(mm8::mods::enhancedMinotaurEnabled(GameTitle::MM8, "1"));
    EXPECT_FALSE(mm8::mods::enhancedMinotaurEnabled(GameTitle::MM6, "1"));
    EXPECT_FALSE(mm8::mods::enhancedMinotaurEnabled(GameTitle::MM7, "1"));
}

UNIT_TEST(MM8PrivateMods, ArtifactsStorageAndDragoonRequireTheirOwnExactMM8OptIn) {
    // MM8 All Artifacts, Storage and Dragoon turn on only in MM8 and only for a literal 1.
    for (const char *flag : std::array<const char *, 7>{nullptr, "", "0", "true", "01", " 1", "1 "}) {
        EXPECT_FALSE(mm8::mods::allArtifactsEnabled(GameTitle::MM8, flag));
        EXPECT_FALSE(mm8::mods::storageEnabled(GameTitle::MM8, flag));
        EXPECT_FALSE(mm8::mods::dragoonClassEnabled(GameTitle::MM8, flag));
    }
    EXPECT_TRUE(mm8::mods::allArtifactsEnabled(GameTitle::MM8, "1"));
    EXPECT_TRUE(mm8::mods::storageEnabled(GameTitle::MM8, "1"));
    EXPECT_TRUE(mm8::mods::dragoonClassEnabled(GameTitle::MM8, "1"));
    for (GameTitle title : {GameTitle::MM6, GameTitle::MM7}) {
        EXPECT_FALSE(mm8::mods::allArtifactsEnabled(title, "1"));
        EXPECT_FALSE(mm8::mods::storageEnabled(title, "1"));
        EXPECT_FALSE(mm8::mods::dragoonClassEnabled(title, "1"));
    }
    EXPECT_FALSE(mm6::mods::allArtifactsEnabled(GameTitle::MM8, "1"));
    EXPECT_FALSE(mm7::mods::allArtifactsStorageEnabled(GameTitle::MM8, "1"));
    EXPECT_FALSE(mm7::mods::dragoonClassEnabled(GameTitle::MM8, "1"));

    // A loaded save that needs the Dragoon class turns it on for MM8 only.
    mm8::mods::setDragoonClassAdopted(true);
    MM_AT_SCOPE_EXIT(mm8::mods::setDragoonClassAdopted(false));
    EXPECT_TRUE(mm8::mods::dragoonClassEnabled(GameTitle::MM8));
    EXPECT_FALSE(mm8::mods::dragoonClassEnabled(GameTitle::MM6));
    EXPECT_FALSE(mm8::mods::dragoonClassEnabled(GameTitle::MM7));
}
