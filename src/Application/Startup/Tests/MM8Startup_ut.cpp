#include <array>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Application/Startup/GameTitleStartup.h"
#include "Application/Startup/PathResolver.h"
#include "Core/Time/Time.h"
#include "Engine/MM6/MM6Calendar.h"

#include "Library/Environment/Interface/Environment.h"
#include "Library/FileSystem/Native/NativeFileSystem.h"

#include "Utility/System/Fs.h"
#include "Utility/ScopedRollback.h"

namespace {

class StartupEnvironment : public Environment {
 public:
    std::string queryRegistry(const std::string &) const override { return {}; }
    std::string path(EnvironmentPath key) const override {
        const auto it = paths.find(key);
        return it == paths.end() ? std::string() : it->second;
    }
    std::string getenv(const std::string &key) const override {
        const auto it = variables.find(key);
        return it == variables.end() ? std::string() : it->second;
    }
    void setenv(const std::string &key, const std::string &value) const override { variables[key] = value; }

    std::map<EnvironmentPath, std::string> paths = {{PATH_HOME, "/synthetic-player"},
                                                  {PATH_ANDROID_STORAGE_INTERNAL, "/synthetic-player"}};
    mutable std::map<std::string, std::string> variables;
};

constexpr std::array<std::string_view, 9> mm8Files = {
    "Anims/Magicdod.vid", "Anims/mightdod.vid", "Data/bitmaps.lod", "Data/EnglishD.lod", "Data/EnglishT.lod",
    "Data/games.lod", "Data/icons.lod", "Data/sprites.lod", "MM8-Rel.exe"
};

void makeMm8Sentinels(NativeFileSystem *files) {
    for (std::string_view name : mm8Files)
        files->write(name, Blob());
}

} // namespace

UNIT_TEST(MM8Startup, ExclusiveDataOverrides) {
    StartupEnvironment environment;
    environment.variables = {{mm6PathOverrideKey, "/owned/mm6"}, {mm7PathOverrideKey, "/owned/mm7"},
                             {mm8PathOverrideKey, "/owned/mm8"}};
    for (auto [title, expected] : {std::pair{GameTitle::MM6, "/owned/mm6"}, std::pair{GameTitle::MM7, "/owned/mm7"},
                                  std::pair{GameTitle::MM8, "/owned/mm8"}}) {
        const std::vector<Path> paths = resolveGameDataPaths(title, &environment);
        ASSERT_EQ(paths.size(), 1);
        EXPECT_EQ(paths.front().str(), expected);
    }
}

UNIT_TEST(MM8Startup, ForeignOverrideCannotSelectMm8Data) {
    StartupEnvironment environment;
    environment.variables = {{mm6PathOverrideKey, "/foreign/mm6"}, {mm7PathOverrideKey, "/foreign/mm7"},
                             {mm7PreferredPathOverrideKey, "/foreign/preferred-mm7"}};
    const std::vector<Path> paths = resolveGameDataPaths(GameTitle::MM8, &environment);
    ASSERT_FALSE(paths.empty());
    for (const Path &path : paths) {
        EXPECT_NE(path.str(), "/foreign/mm6");
        EXPECT_NE(path.str(), "/foreign/mm7");
        EXPECT_NE(path.str(), "/foreign/preferred-mm7");
    }
#ifdef __APPLE__
    EXPECT_EQ(paths.front().str(), "/synthetic-player/Library/Application Support/Enroth Continuum/Game Data/MM8");
    ASSERT_GE(paths.size(), 2);
    EXPECT_EQ(paths[1], fs::cwd());
#endif
}

UNIT_TEST(MM8Startup, SeparateProfilesAndConfiguration) {
    StartupEnvironment environment;
    const Path mm6 = resolveGameUserPath(GameTitle::MM6, &environment);
    const Path mm7 = resolveGameUserPath(GameTitle::MM7, &environment);
    const Path mm8 = resolveGameUserPath(GameTitle::MM8, &environment);
    EXPECT_NE(mm8, mm6);
    EXPECT_NE(mm8, mm7);
#ifdef __APPLE__
    EXPECT_EQ(mm8.str(), "/synthetic-player/Library/Application Support/Enroth Continuum/Profiles/MM8");
    EXPECT_EQ(gameTitleStartupInfo(GameTitle::MM7).configName, "enroth-continuum-mm7.ini");
    EXPECT_EQ(gameTitleStartupInfo(GameTitle::MM7).logName, "logs/enroth-continuum-mm7.log");
#else
    EXPECT_EQ(mm8.str(), "/synthetic-player/.enroth-continuum/mm8");
    EXPECT_EQ(gameTitleStartupInfo(GameTitle::MM7).configName, "openenroth.ini");
    EXPECT_EQ(gameTitleStartupInfo(GameTitle::MM7).logName, "logs/openenroth.log");
#endif
    EXPECT_EQ(gameTitleStartupInfo(GameTitle::MM6).configName, "openenroth.ini");
    EXPECT_EQ(gameTitleStartupInfo(GameTitle::MM6).logName, "logs/openenroth.log");
    EXPECT_EQ(gameTitleStartupInfo(GameTitle::MM8).configName, "enroth-continuum-mm8.ini");
    EXPECT_EQ(gameTitleStartupInfo(GameTitle::MM8).logName, "logs/enroth-continuum-mm8.log");
    EXPECT_FALSE(gameTitleStartupInfo(GameTitle::MM8).runtimeImplemented);
}

UNIT_TEST(MM8Startup, MissingHomeDoesNotReuseCurrentDirectory) {
    StartupEnvironment environment;
    environment.paths.clear();
    EXPECT_THROW_MESSAGE((void)resolveGameUserPath(GameTitle::MM8, &environment), "separate MM8 profile");
}

UNIT_TEST(MM8Startup, NativeCalendarEpochsRetainCivilNewGameTime) {
    EXPECT_EQ(gameTitleStartupInfo(GameTitle::MM6).startingYear, mm6::calendarStartingYear);
    for (auto [title, year] : {std::pair{GameTitle::MM6, 1165}, std::pair{GameTitle::MM7, 1168},
                              std::pair{GameTitle::MM8, 1172}}) {
        ScopedRollback epoch(&gameStartingYear, gameTitleStartupInfo(title).startingYear);
        CivilTime date = gameStartingTime.toCivilTime();
        EXPECT_EQ(date.year, year);
        EXPECT_EQ(date.month, 1);
        EXPECT_EQ(date.day, 1);
        EXPECT_EQ(date.hour, 9);
    }
}

UNIT_TEST(MM8Startup, OwnAssetLayoutIsCaseInsensitive) {
    const Path root = fs::cwd() / "mm8-startup-sentinels";
    ScopedTestFolder temporary(root);
    NativeFileSystem files(root);
    makeMm8Sentinels(&files);
    std::string missing;
    EXPECT_TRUE(validateGameDataPath(GameTitle::MM8, root, &missing));
    EXPECT_FALSE(validateGameDataPath(GameTitle::MM7, root, &missing));
    EXPECT_FALSE(validateGameDataPath(GameTitle::MM6, root, &missing));

    files.remove("Data/EnglishT.lod");
    EXPECT_FALSE(validateGameDataPath(GameTitle::MM8, root, &missing));
    EXPECT_EQ(missing, "data/englisht.lod");
}

UNIT_TEST(MM8Startup, ArchiveDirectoryIsNotARequiredFile) {
    const Path root = fs::cwd() / "mm8-startup-archive-directory";
    ScopedTestFolder temporary(root);
    NativeFileSystem files(root);
    makeMm8Sentinels(&files);
    files.remove("Data/EnglishD.lod");
    fs::mkdirs(root / "Data/EnglishD.lod");
    std::string missing;
    EXPECT_FALSE(validateGameDataPath(GameTitle::MM8, root, &missing));
    EXPECT_EQ(missing, "data/englishd.lod");
}

UNIT_TEST(MM8Startup, UnknownTitleNeverFallsBackToMm7) {
    StartupEnvironment environment;
    const GameTitle invalid = static_cast<GameTitle>(99);
    std::string missing;
    EXPECT_THROW((void)gameTitleStartupInfo(invalid), std::exception);
    EXPECT_THROW((void)resolveGameDataPaths(invalid, &environment), std::exception);
    EXPECT_THROW((void)resolveGameUserPath(invalid, &environment), std::exception);
    EXPECT_THROW((void)validateGameDataPath(invalid, fs::cwd(), &missing), std::exception);
}
