#include <algorithm>
#include <array>
#include <filesystem>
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
#include "Utility/ScopeGuard.h"
#include "Utility/ScopedRollback.h"

namespace {

class StartupEnvironment : public Environment {
 public:
    std::string queryRegistry(const std::string &key) const override {
        const auto it = registry.find(key);
        return it == registry.end() ? std::string() : it->second;
    }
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
    std::map<std::string, std::string> registry;
};

// Registry keys as declared by PathResolver.cpp; the synthetic environment answers them on every host.
constexpr char mm8GogRegistryKey[] = "HKEY_LOCAL_MACHINE/SOFTWARE/GOG.com/Games/1207658918/Path";
constexpr char mm8LegacyWowRegistryKey[] = "HKEY_LOCAL_MACHINE/SOFTWARE/WOW6432Node/New World Computing/Might and Magic Day of the Destroyer/1.0/AppPath";
constexpr char mm7GogRegistryKey[] = "HKEY_LOCAL_MACHINE/SOFTWARE/GOG.com/Games/1207658916/Path";
constexpr char mm6GogRegistryKey[] = "HKEY_LOCAL_MACHINE/SOFTWARE/GOG.com/Games/1207661253/PATH";

bool containsPath(const std::vector<Path> &paths, std::string_view value) {
    return std::ranges::any_of(paths, [&](const Path &path) { return path.str() == value; });
}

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

UNIT_TEST(MM8Startup, SiblingTitlesCannotAdoptMm8OverrideOrRegistry) {
    StartupEnvironment environment;
    environment.variables = {{mm8PathOverrideKey, "/owned/mm8"}};
    environment.registry = {{mm8GogRegistryKey, "/registry/mm8"}, {mm8LegacyWowRegistryKey, "/registry/mm8-legacy"}};
    for (GameTitle title : {GameTitle::MM6, GameTitle::MM7}) {
        const std::vector<Path> paths = resolveGameDataPaths(title, &environment);
        ASSERT_FALSE(paths.empty());
        EXPECT_FALSE(containsPath(paths, "/owned/mm8"));
        EXPECT_FALSE(containsPath(paths, "/registry/mm8"));
        EXPECT_FALSE(containsPath(paths, "/registry/mm8-legacy"));
        EXPECT_TRUE(std::ranges::any_of(paths, [](const Path &path) { return path == fs::cwd(); }));
    }
}

UNIT_TEST(MM8Startup, EmptyOverridesAreUnsetAndNeverYieldAnEmptyCandidate) {
    StartupEnvironment unset;
    StartupEnvironment empty;
    empty.variables = {{mm6PathOverrideKey, ""}, {mm7PathOverrideKey, ""}, {mm7PreferredPathOverrideKey, ""},
                       {mm8PathOverrideKey, ""}};
    for (GameTitle title : {GameTitle::MM6, GameTitle::MM7, GameTitle::MM8}) {
        const std::vector<Path> expected = resolveGameDataPaths(title, &unset);
        const std::vector<Path> paths = resolveGameDataPaths(title, &empty);
        EXPECT_EQ(paths, expected);
        for (const Path &path : paths)
            EXPECT_FALSE(path.isEmpty());
    }
}

UNIT_TEST(MM8Startup, Mm8RegistryCandidatesFollowDefaultsAndYieldToTheOverride) {
    StartupEnvironment environment;
    environment.registry = {{mm8LegacyWowRegistryKey, "/registry/mm8-legacy"}, {mm8GogRegistryKey, "/registry/mm8"},
                            {mm7GogRegistryKey, "/registry/mm7"}, {mm6GogRegistryKey, "/registry/mm6"}};
    std::vector<Path> paths = resolveGameDataPaths(GameTitle::MM8, &environment);
    EXPECT_FALSE(containsPath(paths, "/registry/mm7"));
    EXPECT_FALSE(containsPath(paths, "/registry/mm6"));
#ifdef __APPLE__
    ASSERT_EQ(paths.size(), 4);
    EXPECT_EQ(paths[0].str(), "/synthetic-player/Library/Application Support/Enroth Continuum/Game Data/MM8");
    EXPECT_EQ(paths[1], fs::cwd());
    EXPECT_EQ(paths[2].str(), "/registry/mm8");
    EXPECT_EQ(paths[3].str(), "/registry/mm8-legacy");
#elif !defined(__ANDROID__)
    ASSERT_EQ(paths.size(), 3);
    EXPECT_EQ(paths[0], fs::cwd());
    EXPECT_EQ(paths[1].str(), "/registry/mm8");
    EXPECT_EQ(paths[2].str(), "/registry/mm8-legacy");
#endif

    // The title's own override is exclusive, so registry and default candidates are not consulted.
    environment.variables = {{mm8PathOverrideKey, "/owned/mm8"}};
    paths = resolveGameDataPaths(GameTitle::MM8, &environment);
    ASSERT_EQ(paths.size(), 1);
    EXPECT_EQ(paths.front().str(), "/owned/mm8");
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

UNIT_TEST(MM8Startup, Mm8ProfileIgnoresDataOverridesAndOnlySavedGamesOutranksHome) {
    StartupEnvironment environment;
    environment.variables = {{mm6PathOverrideKey, "/owned/mm6"}, {mm7PathOverrideKey, "/owned/mm7"},
                             {mm7PreferredPathOverrideKey, "/owned/preferred-mm7"}, {mm8PathOverrideKey, "/owned/mm8"}};
    environment.paths[PATH_WINDOWS_SAVED_GAMES] = "/synthetic-saved-games";
    const Path profile = resolveGameUserPath(GameTitle::MM8, &environment);
    for (const auto &[key, value] : environment.variables)
        EXPECT_NE(profile.str(), value) << key;
    EXPECT_NE(profile, fs::cwd());
#ifdef _WINDOWS
    EXPECT_EQ(profile, Path("/synthetic-saved-games") / "Enroth Continuum/MM8");
#elif defined(__APPLE__)
    EXPECT_EQ(profile.str(), "/synthetic-player/Library/Application Support/Enroth Continuum/Profiles/MM8");
#elif !defined(__ANDROID__)
    EXPECT_EQ(profile.str(), "/synthetic-player/.enroth-continuum/mm8");
#endif

    // Without a home directory, only the Windows saved-games root can still supply a separate profile.
    environment.paths.erase(PATH_HOME);
    environment.paths.erase(PATH_ANDROID_STORAGE_INTERNAL);
#ifdef _WINDOWS
    EXPECT_EQ(resolveGameUserPath(GameTitle::MM8, &environment), Path("/synthetic-saved-games") / "Enroth Continuum/MM8");
#else
    EXPECT_THROW_MESSAGE((void)resolveGameUserPath(GameTitle::MM8, &environment), "separate MM8 profile");
#endif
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

UNIT_TEST(MM8Startup, DataRootOutsideTheLaunchFolderValidates) {
    // Started from an unrelated folder, the game finds its data at the selected root and not next to the launch folder.
    const Path temporaryRoot = fs::tmp() / "mm8-startup-external-root";
    ScopedTestFolder temporary(temporaryRoot);
    const Path root = temporaryRoot / "data";
    const Path launch = temporaryRoot / "launch";
    fs::mkdirs(root);
    fs::mkdirs(launch);
    const auto previousCwd = std::filesystem::current_path();
    std::filesystem::current_path(std::filesystem::path(launch.native()));
    MM_AT_SCOPE_EXIT(std::filesystem::current_path(previousCwd));

    NativeFileSystem files(root);
    makeMm8Sentinels(&files);
    StartupEnvironment environment;
    environment.variables[mm8PathOverrideKey] = root.str();
    const auto candidates = resolveGameDataPaths(GameTitle::MM8, &environment);
    ASSERT_EQ(candidates, std::vector<Path>{root});

    std::string missing;
    EXPECT_FALSE(validateGameDataPath(GameTitle::MM8, fs::cwd(), &missing));
    EXPECT_TRUE(validateGameDataPath(GameTitle::MM8, candidates.front(), &missing));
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

UNIT_TEST(MM8Startup, RemovedOrReplacedDataRootRefusesWithTheFirstRequiredFile) {
    const Path removed = fs::cwd() / "mm8-startup-removed-root";
    {
        ScopedTestFolder temporary(removed);
        NativeFileSystem files(removed);
        makeMm8Sentinels(&files);
        std::string missing;
        EXPECT_TRUE(validateGameDataPath(GameTitle::MM8, removed, &missing));
    }
    std::string missing;
    EXPECT_FALSE(validateGameDataPath(GameTitle::MM8, removed, &missing));
    EXPECT_EQ(missing, "anims/magicdod.vid");

    const Path parent = fs::cwd() / "mm8-startup-file-root";
    ScopedTestFolder temporary(parent);
    NativeFileSystem files(parent);
    files.write("MM8", Blob());
    missing.clear();
    EXPECT_FALSE(validateGameDataPath(GameTitle::MM8, parent / "MM8", &missing));
    EXPECT_EQ(missing, "anims/magicdod.vid");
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
