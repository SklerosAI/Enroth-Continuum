#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#ifndef _WIN32
#include <unistd.h>
#endif

#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8SessionProfile.h"
#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"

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

static std::string fileText(const std::filesystem::path &path) {
    std::ifstream file(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(file), {});
}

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
UNIT_TEST(MM8SessionProfile, UnreadableProfileFoldersRefuseStartupWithTheirPath) {
    // An unreadable profile folder escaped startup as a raw filesystem exception instead of a profile refusal.
    if (geteuid() == 0)
        GTEST_SKIP() << "Root reads folders whatever their permissions.";
    for (const char *endpoint : {"", "logs", "saves"}) {
        MM8TestSessionProfile profile;
        const auto root = std::filesystem::canonical(profile.root);
        const auto folder = *endpoint ? root / endpoint : root;
        std::filesystem::create_directories(folder);
        std::ofstream(root / "enroth-continuum-mm8.ini", std::ios::binary) << "[gameplay]\n";
        std::filesystem::permissions(folder, std::filesystem::perms::none);
        MM_AT_SCOPE_EXIT(std::error_code error; std::filesystem::permissions(folder, std::filesystem::perms::owner_all, error));
        try {
            mm8::setStartupSessionProfile(GameTitle::MM8, false, profile.root);
            ADD_FAILURE() << "Startup accepted an unreadable '" << endpoint << "' folder.";
        } catch (const Exception &error) {
            EXPECT_CONTAINS(std::string_view(error.what()), "cannot be read");
            EXPECT_CONTAINS(std::string_view(error.what()), folder.filename().string());
        }
        EXPECT_FALSE(mm8::startupSessionProfile());
        std::filesystem::permissions(folder, std::filesystem::perms::owner_all);
        EXPECT_FALSE(std::filesystem::exists(root / ".enroth-mm8-profile"));
        EXPECT_EQ(fileText(root / "enroth-continuum-mm8.ini"), "[gameplay]\n");
    }
}

UNIT_TEST(MM8SessionProfile, MissingProfileFolderRefusesStartupWithoutCreatingIt) {
    // A missing profile folder was refused with the same text as a link or a file, which didn't say it was missing.
    MM8TestSessionProfile parent;
    const auto missing = parent.root / "profile";
    EXPECT_THROW_MESSAGE(mm8::setStartupSessionProfile(GameTitle::MM8, false, missing), "does not exist");
    EXPECT_FALSE(mm8::startupSessionProfile());
    EXPECT_FALSE(std::filesystem::exists(missing));
}

UNIT_TEST(MM8SessionProfile, EndpointsBrokenDuringASessionAreRefusedWithoutThrowing) {
    // Profile endpoints broken under a running game either threw from the profile check or weren't noticed at all.
    if (geteuid() == 0)
        GTEST_SKIP() << "Root reads folders whatever their permissions.";
    MM8TestSessionProfile profile;
    std::filesystem::create_directories(profile.root / "saves");
    std::filesystem::create_directories(profile.root / "logs");
    std::ofstream(profile.root / "saves/save000.mm8", std::ios::binary) << "player save";
    mm8::setStartupSessionProfile(GameTitle::MM8, false, profile.root);
    const auto root = std::filesystem::canonical(profile.root);
    const auto moved = root.parent_path() / (root.filename().string() + "-moved");
    MM_AT_SCOPE_EXIT(std::error_code error; std::filesystem::rename(moved, root, error));
    const auto chmod = [](const std::filesystem::path &path, std::filesystem::perms perms) {
        return [path, perms] { std::filesystem::permissions(path, perms); };
    };
    struct Case {
        std::function<void()> breakEndpoint;
        std::function<void()> restoreEndpoint;
        std::string_view refusal;
    };
    const std::vector<Case> cases = {
        {chmod(root, std::filesystem::perms::none), chmod(root, std::filesystem::perms::owner_all),
            "The MM8 profile folder cannot be read."},
        {[&] { std::filesystem::rename(root, moved); }, [&] { std::filesystem::rename(moved, root); },
            "The MM8 profile folder is missing."},
        {[&] { std::filesystem::rename(root, moved); std::filesystem::create_directory_symlink(moved, root); },
            [&] { std::filesystem::remove(root); std::filesystem::rename(moved, root); },
            "The MM8 profile folder was moved or replaced."},
        {[&] { std::filesystem::rename(root / ".enroth-mm8-profile", root / "marker"); std::ofstream(root / ".enroth-mm8-profile") << "v2"; },
            [&] { std::filesystem::rename(root / "marker", root / ".enroth-mm8-profile"); },
            "The MM8 profile marker is missing or damaged."},
        {[&] { std::filesystem::create_directory(root / "enroth-continuum-mm8.ini"); },
            [&] { std::filesystem::remove(root / "enroth-continuum-mm8.ini"); },
            "The MM8 settings file is not an ordinary file."},
        {chmod(root / "logs", std::filesystem::perms::none), chmod(root / "logs", std::filesystem::perms::owner_all),
            "The MM8 logs folder cannot be read."},
        {chmod(root / "saves", std::filesystem::perms::none), chmod(root / "saves", std::filesystem::perms::owner_all),
            "The MM8 saves folder cannot be read."},
        {[&] { std::filesystem::rename(root / "saves", root / "saves-moved"); std::ofstream(root / "saves") << "file"; },
            [&] { std::filesystem::remove(root / "saves"); std::filesystem::rename(root / "saves-moved", root / "saves"); },
            "The MM8 saves folder is not an ordinary folder."},
    };
    for (const Case &entry : cases) {
        entry.breakEndpoint();
        EXPECT_NO_THROW(EXPECT_FALSE(mm8::startupSessionProfile())) << entry.refusal;
        EXPECT_EQ(mm8::startupSessionProfileRefusal(), entry.refusal);
        entry.restoreEndpoint();
        EXPECT_EQ(mm8::startupSessionProfile(), root) << entry.refusal;
        EXPECT_EQ(mm8::startupSessionProfileRefusal(), "");
    }
    EXPECT_EQ(fileText(root / "saves/save000.mm8"), "player save");
}

UNIT_TEST(MM8SessionProfile, RamAndForeignTitleSessionsHaveNoProfileRefusal) {
    // The preview keeps its own status line, so a session without a native profile has no profile refusal.
    MM8TestSessionProfile profile;
    mm8::setStartupSessionProfile(GameTitle::MM8, true, profile.root);
    EXPECT_EQ(mm8::startupSessionProfileRefusal(), "");
    mm8::setStartupSessionProfile(GameTitle::MM7, false, profile.root);
    EXPECT_EQ(mm8::startupSessionProfileRefusal(), "");
}
#endif
