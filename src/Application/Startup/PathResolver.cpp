#include "PathResolver.h"

#include <string>
#include <utility>
#include <vector>

#include "Library/Logger/Logger.h"
#include "Library/Environment/Interface/Environment.h"
#include "Library/FileSystem/Native/NativeFileSystem.h"
#include "Library/FileSystem/Lowercase/LowercaseFileSystem.h"

#include "Utility/System/Fs.h"
#include "Utility/Exception.h"

static const std::vector<std::string_view> mm7ValidateList = {
    {"anims/magic7.vid"},
    {"anims/might7.vid"},
    {"data/bitmaps.lod"},
//    {"data/d3dbitmap.hwl"}, // We're not using HWL textures, so these are not required.
//    {"data/d3dsprite.hwl"},
    {"data/events.lod"},
    {"data/games.lod"},
    {"data/icons.lod"},
    {"data/sprites.lod"},
    {"sounds/audio.snd"}
};

static const std::vector<std::string_view> mm6ValidateList = {
    "anims/anims1.vid",
    "anims/anims2.vid",
    "data/bitmaps.lod",
    "data/games.lod",
    "data/icons.lod",
    "data/sprites.lod",
    "sounds/audio.snd"
};

static const std::vector<std::string_view> mm8ValidateList = {
    "anims/magicdod.vid",
    "anims/mightdod.vid",
    "data/bitmaps.lod",
    "data/englishd.lod",
    "data/englisht.lod",
    "data/games.lod",
    "data/icons.lod",
    "data/sprites.lod",
    "mm8-rel.exe"
};

struct PathResolutionConfig {
    const char *overrideEnvKey = nullptr;
    const char *preferredOverrideEnvKey = nullptr;
    const std::vector<const char *> registryKeys;

    constexpr PathResolutionConfig(const char* overrideEnvKey, std::initializer_list<const char*> registryKeys,
                                   const char* preferredOverrideEnvKey = nullptr)
        : overrideEnvKey(overrideEnvKey), preferredOverrideEnvKey(preferredOverrideEnvKey), registryKeys(registryKeys) {}
};

static const PathResolutionConfig mm6Config = {
    mm6PathOverrideKey,
    {
        "HKEY_LOCAL_MACHINE/SOFTWARE/GOG.com/Games/1207661253/PATH",
        "HKEY_LOCAL_MACHINE/SOFTWARE/GOG.com/GOGMM6/PATH",
        "HKEY_LOCAL_MACHINE/SOFTWARE/New World Computing/Might and Magic\xC2\xAE VI/1.0/AppPath", // \xC2\xAE is (R) in utf-8.
        "HKEY_LOCAL_MACHINE/SOFTWARE/WOW6432Node/GOG.com/Games/1207661253/PATH",
        "HKEY_LOCAL_MACHINE/SOFTWARE/WOW6432Node/GOG.com/GOGMM6/PATH",
        "HKEY_LOCAL_MACHINE/SOFTWARE/WOW6432Node/New World Computing/Might and Magic\xC2\xAE VI/1.0/AppPath"
    }
};

static const PathResolutionConfig mm7Config = {
    mm7PathOverrideKey,
    {
        "HKEY_LOCAL_MACHINE/SOFTWARE/GOG.com/Games/1207658916/Path",
        "HKEY_LOCAL_MACHINE/SOFTWARE/GOG.com/GOGMM7/PATH",
        "HKEY_LOCAL_MACHINE/SOFTWARE/New World Computing/Might and Magic VII/1.0/AppPath",
        "HKEY_LOCAL_MACHINE/SOFTWARE/WOW6432Node/GOG.com/Games/1207658916/Path",
        "HKEY_LOCAL_MACHINE/SOFTWARE/WOW6432Node/GOG.com/GOGMM7/PATH",
        "HKEY_LOCAL_MACHINE/SOFTWARE/WOW6432Node/New World Computing/Might and Magic VII/1.0/AppPath"
    },
    mm7PreferredPathOverrideKey
};

static const PathResolutionConfig mm8Config = {
    mm8PathOverrideKey,
    {
        "HKEY_LOCAL_MACHINE/SOFTWARE/GOG.com/Games/1207658918/Path",
        "HKEY_LOCAL_MACHINE/SOFTWARE/GOG.com/GOGMM8/PATH",
        "HKEY_LOCAL_MACHINE/SOFTWARE/New World Computing/Might and Magic Day of the Destroyer/1.0/AppPath",
        "HKEY_LOCAL_MACHINE/SOFTWARE/WOW6432Node/GOG.com/Games/1207658918/Path",
        "HKEY_LOCAL_MACHINE/SOFTWARE/WOW6432Node/GOG.com/GOGMM8/PATH",
        "HKEY_LOCAL_MACHINE/SOFTWARE/WOW6432Node/New World Computing/Might and Magic Day of the Destroyer/1.0/AppPath"
    }
};

static std::vector<Path> resolvePaths(Environment *environment, const PathResolutionConfig &config,
                                      [[maybe_unused]] std::string_view macSupportPath,
                                      [[maybe_unused]] bool preferMacSupportPath = false) {
#ifdef __APPLE__
    if (config.preferredOverrideEnvKey) {
        std::string preferredPath = environment->getenv(config.preferredOverrideEnvKey);
        if (!preferredPath.empty()) {
            MM_INFO("Path override provided, '{}={}'.", config.preferredOverrideEnvKey, preferredPath);
            return {Path(std::move(preferredPath))};
        }
    }
#endif
    // If we have a path override then it'll be the only path we'll check.
    std::string envPath = environment->getenv(config.overrideEnvKey);
    if (!envPath.empty()) {
        MM_INFO("Path override provided, '{}={}'.", config.overrideEnvKey, envPath);
        return {Path(std::move(envPath))};
    }

    std::vector<Path> result;

#ifdef __APPLE__
    auto appendMacSupportPath = [&] {
        std::string home = environment->path(PATH_HOME);
        if (!home.empty())
            result.push_back(Path(std::move(home)) / "Library/Application Support" / macSupportPath);
    };
    if (preferMacSupportPath)
        appendMacSupportPath();
#endif

    // MM7 on macOS prefers its private data root; other paths retain PWD first.
    result.push_back(fs::cwd());

    // Then we check paths from registry on Windows,...
    for (const char *registryKey : config.registryKeys) {
        if (registryKey) {
            std::string registryPath = environment->queryRegistry(registryKey);
            if (!registryPath.empty())
                result.push_back(Path(std::move(registryPath)));
        }
    }

#ifdef __ANDROID__
    // ...Android storage paths on Android,...
    std::string externalPath = environment->path(PATH_ANDROID_STORAGE_EXTERNAL);
    if (!externalPath.empty())
        result.push_back(Path(std::move(externalPath)));
    std::string internalPath = environment->path(PATH_ANDROID_STORAGE_INTERNAL);
    if (!internalPath.empty())
        result.push_back(Path(std::move(internalPath)));
    // TODO(captainurist): need a mechanism to show user-visible errors. Commenting out for now.
    //if (ANDROID && result.empty())
    //    platform->showMessageBox("Device currently unsupported", "Your device doesn't have any storage so it is unsupported!");
#endif

#ifdef __APPLE__
    // ...or Library/Application Support in home on macOS.
    if (!preferMacSupportPath)
        appendMacSupportPath();
#endif

    return result;
}

std::vector<Path> resolveMm6Paths(Environment *environment) {
    return resolvePaths(environment, mm6Config, "Enroth Continuum/Game Data/MM6/app");
}

std::vector<Path> resolveMm7Paths(Environment *environment) {
    return resolvePaths(environment, mm7Config, "Enroth Continuum/Game Data/MM7", true);
}

std::vector<Path> resolveMm8Paths(Environment *environment) {
    return resolvePaths(environment, mm8Config, "Enroth Continuum/Game Data/MM8", true);
}

static bool validatePath(PathView dataPath, const std::vector<std::string_view> &files, std::string *missingFile,
                         bool regularFilesOnly = false) {
    NativeFileSystem dirFs(dataPath);
    LowercaseFileSystem lowerFs(&dirFs);

    for (std::string_view entry : files) {
        if (regularFilesOnly ? lowerFs.stat(entry).type != FILE_REGULAR : !lowerFs.exists(entry)) {
            *missingFile = entry;
            return false;
        }
    }

    return true;
}

bool validateMm7Path(PathView dataPath, std::string *missingFile) {
    return validatePath(dataPath, mm7ValidateList, missingFile);
}

bool validateMm6Path(PathView dataPath, std::string *missingFile) {
    return validatePath(dataPath, mm6ValidateList, missingFile);
}

bool validateMm8Path(PathView dataPath, std::string *missingFile) {
    return validatePath(dataPath, mm8ValidateList, missingFile, true);
}

Path resolveMm6UserPath(Environment *environment) {
#ifdef _WINDOWS
    std::string savedGames = environment->path(PATH_WINDOWS_SAVED_GAMES);
    return savedGames.empty() ? fs::cwd() : Path(std::move(savedGames)) / "Enroth Continuum/MM6";
#elif __ANDROID__
    return Path(environment->path(PATH_ANDROID_STORAGE_INTERNAL)) / ".enroth-continuum/mm6";
#elif __APPLE__
    return Path(environment->path(PATH_HOME)) / "Library/Application Support/Enroth Continuum/Profiles/MM6";
#else
    return Path(environment->path(PATH_HOME)) / ".enroth-continuum/mm6";
#endif
}

Path resolveMm7UserPath(Environment *environment) {
#ifdef _WINDOWS
    std::string savedGames = environment->path(PATH_WINDOWS_SAVED_GAMES);
    if (savedGames.empty())
        return fs::cwd(); // Shouldn't really happen.
    return Path(std::move(savedGames)) / "OpenEnroth";
#elif __ANDROID__
    return Path(environment->path(PATH_ANDROID_STORAGE_INTERNAL)) / ".openenroth";
#elif __APPLE__
    return Path(environment->path(PATH_HOME)) / "Library/Application Support/Enroth Continuum/Profiles/MM7-Atlas";
#else // Linux and other Unix-like hosts
    return Path(environment->path(PATH_HOME)) / ".openenroth";
#endif
}

Path resolveMm8UserPath(Environment *environment) {
#ifdef _WINDOWS
    std::string savedGames = environment->path(PATH_WINDOWS_SAVED_GAMES);
    if (!savedGames.empty())
        return Path(std::move(savedGames)) / "Enroth Continuum/MM8";
#endif
#ifdef __ANDROID__
    std::string home = environment->path(PATH_ANDROID_STORAGE_INTERNAL);
#else
    std::string home = environment->path(PATH_HOME);
#endif
    if (home.empty())
        throw Exception("Cannot resolve a separate MM8 profile without a home directory");
#ifdef __APPLE__
    return Path(std::move(home)) / "Library/Application Support/Enroth Continuum/Profiles/MM8";
#else
    return Path(std::move(home)) / ".enroth-continuum/mm8";
#endif
}

std::vector<Path> resolveGameDataPaths(GameTitle title, Environment *environment) {
    switch (title) {
    case GameTitle::MM6: return resolveMm6Paths(environment);
    case GameTitle::MM7: return resolveMm7Paths(environment);
    case GameTitle::MM8: return resolveMm8Paths(environment);
    }
    throw Exception("Cannot resolve data paths for an unknown game title");
}

Path resolveGameUserPath(GameTitle title, Environment *environment) {
    switch (title) {
    case GameTitle::MM6: return resolveMm6UserPath(environment);
    case GameTitle::MM7: return resolveMm7UserPath(environment);
    case GameTitle::MM8: return resolveMm8UserPath(environment);
    }
    throw Exception("Cannot resolve a profile for an unknown game title");
}

bool validateGameDataPath(GameTitle title, PathView dataPath, std::string *missingFile) {
    switch (title) {
    case GameTitle::MM6: return validateMm6Path(dataPath, missingFile);
    case GameTitle::MM7: return validateMm7Path(dataPath, missingFile);
    case GameTitle::MM8: return validateMm8Path(dataPath, missingFile);
    }
    throw Exception("Cannot validate data for an unknown game title");
}
