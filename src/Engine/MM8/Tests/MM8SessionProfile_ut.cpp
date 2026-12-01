#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <string_view>

#ifndef _WIN32
#include <unistd.h>
#endif

#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8SessionProfile.h"
#include "Utility/Exception.h"

#ifndef _WIN32
class MM8TestSessionProfile {
 public:
    MM8TestSessionProfile() {
        std::string pattern = (std::filesystem::temp_directory_path() / "mm8-profile-XXXXXX").string();
        const auto result = mkdtemp(pattern.data());
        if (!result)
            throw std::runtime_error("Cannot create an MM8 test profile");
        root = result;
    }
    ~MM8TestSessionProfile() {
        mm8::setStartupSessionProfile(GameTitle::MM8, true, {});
        std::error_code error;
        std::filesystem::remove_all(root, error);
    }
    std::filesystem::path root;
};

UNIT_TEST(MM8SessionProfile, MarkerPersistsAndRamOrForeignTitlesClearTheRegistry) {
    MM8TestSessionProfile profile;
    mm8::setStartupSessionProfile(GameTitle::MM8, false, profile.root);
    EXPECT_EQ(mm8::startupSessionProfile(), std::filesystem::canonical(profile.root));
    EXPECT_TRUE(std::filesystem::is_regular_file(profile.root / ".enroth-mm8-profile"));
    mm8::setStartupSessionProfile(GameTitle::MM7, false, profile.root);
    EXPECT_FALSE(mm8::startupSessionProfile());
    mm8::setStartupSessionProfile(GameTitle::MM8, false, profile.root);
    mm8::setStartupSessionProfile(GameTitle::MM8, true, profile.root);
    EXPECT_FALSE(mm8::startupSessionProfile());
    mm8::setStartupSessionProfile(GameTitle::MM8, false, profile.root);
    std::ofstream(profile.root / ".enroth-mm8-profile", std::ios::binary) << "future version";
    EXPECT_FALSE(mm8::startupSessionProfile());
    EXPECT_THROW(mm8::setStartupSessionProfile(GameTitle::MM8, false, profile.root), Exception);
}

UNIT_TEST(MM8SessionProfile, ForeignConfigsAndSlotsRefuseBeforeCreatingAMarker) {
    for (const char *name : {"openenroth.ini", "enroth-continuum-mm7.ini", "saves/save000.MM7", "saves/autosave.ec6.bak", "icons.lod"}) {
        MM8TestSessionProfile profile;
        const auto foreign = profile.root / name;
        std::filesystem::create_directories(foreign.parent_path());
        std::ofstream(foreign, std::ios::binary) << "foreign sentinel";
        EXPECT_THROW(mm8::setStartupSessionProfile(GameTitle::MM8, false, profile.root), Exception);
        EXPECT_FALSE(mm8::startupSessionProfile());
        EXPECT_FALSE(std::filesystem::exists(profile.root / ".enroth-mm8-profile"));
        EXPECT_EQ(std::filesystem::file_size(foreign), 16);
    }
}

UNIT_TEST(MM8SessionProfile, SymlinkedRootSavesAndMarkerCannotBecomeProfileEndpoints) {
    MM8TestSessionProfile profile;
    const auto link = profile.root / "linked-root";
    std::filesystem::create_directory_symlink(profile.root, link);
    EXPECT_THROW(mm8::setStartupSessionProfile(GameTitle::MM8, false, link), Exception);
    std::filesystem::create_directory_symlink(profile.root, profile.root / "saves");
    EXPECT_THROW(mm8::setStartupSessionProfile(GameTitle::MM8, false, profile.root), Exception);
    std::filesystem::remove(profile.root / "saves");
    std::ofstream(profile.root / "unrelated", std::ios::binary) << "untouched";
    std::filesystem::create_symlink(profile.root / "unrelated", profile.root / ".enroth-mm8-profile");
    EXPECT_THROW(mm8::setStartupSessionProfile(GameTitle::MM8, false, profile.root), Exception);
    EXPECT_EQ(std::filesystem::file_size(profile.root / "unrelated"), 9);
    EXPECT_THROW(mm8::setStartupSessionProfile(GameTitle::MM8, false, "relative-profile"), Exception);
}

UNIT_TEST(MM8SessionProfile, ConfigAndLogSymlinksRefuseBeforeAnyProfileWrite) {
    for (const char *endpoint : {"enroth-continuum-mm8.ini", "logs", "logs/enroth-continuum-mm8.log"}) {
        MM8TestSessionProfile profile;
        MM8TestSessionProfile unrelated;
        const auto target = unrelated.root / "sentinel";
        std::ofstream(target, std::ios::binary) << "untouched";
        const auto link = profile.root / endpoint;
        std::filesystem::create_directories(link.parent_path());
        if (std::string_view(endpoint) == "logs")
            std::filesystem::create_directory_symlink(unrelated.root, link);
        else
            std::filesystem::create_symlink(target, link);
        EXPECT_THROW(mm8::setStartupSessionProfile(GameTitle::MM8, false, profile.root), Exception);
        EXPECT_FALSE(mm8::startupSessionProfile());
        EXPECT_FALSE(std::filesystem::exists(profile.root / ".enroth-mm8-profile"));
        EXPECT_EQ(std::filesystem::file_size(target), 9);
        std::filesystem::remove(link);
        mm8::setStartupSessionProfile(GameTitle::MM8, false, profile.root);
        if (std::string_view(endpoint) == "logs")
            std::filesystem::create_directory_symlink(unrelated.root, link);
        else
            std::filesystem::create_symlink(target, link);
        EXPECT_FALSE(mm8::startupSessionProfile()); // Changed endpoints cannot redirect a later config save.
        EXPECT_EQ(std::filesystem::file_size(target), 9);
    }
}

UNIT_TEST(MM8SessionProfile, GameDataDirectoriesCannotBeAdoptedAsProfiles) {
    MM8TestSessionProfile data;
    const auto nested = data.root / "Data";
    std::filesystem::create_directory(nested);
    for (const auto &candidate : {data.root, nested}) {
        EXPECT_THROW(mm8::setStartupSessionProfile(GameTitle::MM8, false, candidate, data.root), Exception);
        EXPECT_FALSE(std::filesystem::exists(candidate / ".enroth-mm8-profile"));
    }
    EXPECT_THROW(mm8::setStartupSessionProfile(GameTitle::MM8, false, data.root, nested), Exception);
    MM8TestSessionProfile separate;
    EXPECT_NO_THROW(mm8::setStartupSessionProfile(GameTitle::MM8, false, separate.root, data.root));
    EXPECT_EQ(mm8::startupSessionProfile(), std::filesystem::canonical(separate.root));
}
#endif
