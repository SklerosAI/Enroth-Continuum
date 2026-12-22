#include "MM8SessionProfile.h"

#include <array>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>

#include "Utility/Exception.h"
#include "Utility/String/Ascii.h"
#include "Utility/String/Format.h"

static std::optional<std::filesystem::path> sessionProfile;
static constexpr std::string_view profileMarker = "Enroth Continuum MM8 profile v1\n";
static constexpr std::string_view profileMarkerName = ".enroth-mm8-profile";

/**
 * Profile endpoint that can't be used.
 */
struct ProfileProblem {
    std::string_view summary; // Player-facing sentence.
    std::filesystem::path path;
    std::error_code error; // Empty when the endpoint was read but has the wrong type or contents.
};

static std::string describe(const ProfileProblem &problem) {
    if (problem.error)
        return fmt::format("{} ('{}': {})", problem.summary, problem.path.string(), problem.error.message());
    return fmt::format("{} ('{}')", problem.summary, problem.path.string());
}

/**
 * @param path                          Endpoint to look up without following a final symlink.
 * @param[out] error                    Set when the endpoint exists but can't be looked up.
 * @return                              Endpoint type, `not_found` when it doesn't exist.
 */
static std::filesystem::file_type endpointType(const std::filesystem::path &path, std::error_code *error) {
    const auto type = std::filesystem::symlink_status(path, *error).type();
    if (type == std::filesystem::file_type::not_found)
        error->clear(); // symlink_status reports ENOENT along with not_found.
    return type;
}

/**
 * @param directory                     Optional profile folder.
 * @param notDirectory                  Summary when it exists but isn't an ordinary folder.
 * @param unreadable                    Summary when it can't be looked up or listed.
 * @param foreignEntry                  Summary for an entry that isn't an ordinary file, empty to accept any entry.
 * @return                              What's wrong with the folder, nothing when it's usable or absent.
 */
static std::optional<ProfileProblem> findDirectoryProblem(const std::filesystem::path &directory, std::string_view notDirectory,
    std::string_view unreadable, std::string_view foreignEntry = {}) {
    std::error_code error;
    const auto type = endpointType(directory, &error);
    if (error)
        return ProfileProblem{unreadable, directory, error};
    if (type == std::filesystem::file_type::not_found)
        return std::nullopt;
    if (type != std::filesystem::file_type::directory)
        return ProfileProblem{notDirectory, directory};
    std::filesystem::directory_iterator entry(directory, error);
    for (; !error && !foreignEntry.empty() && entry != std::filesystem::directory_iterator(); entry.increment(error)) {
        const auto entryType = entry->symlink_status(error).type();
        if (!error && entryType != std::filesystem::file_type::regular)
            return ProfileProblem{foreignEntry, entry->path()};
    }
    if (error)
        return ProfileProblem{unreadable, directory, error};
    return std::nullopt;
}

static std::optional<ProfileProblem> findEndpointProblem(const std::filesystem::path &root) {
    std::error_code error;
    const auto config = root / "enroth-continuum-mm8.ini";
    const auto configType = endpointType(config, &error);
    if (error)
        return ProfileProblem{"The MM8 settings file cannot be read.", config, error};
    if (configType != std::filesystem::file_type::not_found && configType != std::filesystem::file_type::regular)
        return ProfileProblem{"The MM8 settings file is not an ordinary file.", config};
    if (auto problem = findDirectoryProblem(root / "logs", "The MM8 logs folder is not an ordinary folder.",
            "The MM8 logs folder cannot be read.", "The MM8 logs folder holds something other than log files."))
        return problem;
    return findDirectoryProblem(root / "saves", "The MM8 saves folder is not an ordinary folder.", "The MM8 saves folder cannot be read.");
}

static bool matchesProfileMarker(const std::filesystem::path &root) {
    const auto path = root / profileMarkerName;
    std::error_code error;
    if (!std::filesystem::is_regular_file(std::filesystem::symlink_status(path, error)) ||
        std::filesystem::file_size(path, error) != profileMarker.size())
        return false;
    std::ifstream file(path, std::ios::binary);
    std::array<char, 64> text = {};
    file.read(text.data(), profileMarker.size());
    return file.gcount() == static_cast<std::streamsize>(profileMarker.size()) &&
        std::string_view(text.data(), profileMarker.size()) == profileMarker;
}

static std::optional<ProfileProblem> findProfileProblem(const std::filesystem::path &root) {
    std::error_code error;
    const auto type = endpointType(root, &error);
    if (error)
        return ProfileProblem{"The MM8 profile folder cannot be read.", root, error};
    if (type == std::filesystem::file_type::not_found)
        return ProfileProblem{"The MM8 profile folder is missing.", root};
    const auto canonical = std::filesystem::canonical(root, error);
    if (error == std::errc::permission_denied)
        return ProfileProblem{"The MM8 profile folder cannot be read.", root, error};
    if (type != std::filesystem::file_type::directory || error || canonical != root)
        return ProfileProblem{"The MM8 profile folder was moved or replaced.", root, error};
    const auto marker = root / profileMarkerName;
    endpointType(marker, &error);
    if (error)
        return ProfileProblem{"The MM8 profile folder cannot be read.", root, error};
    if (!matchesProfileMarker(root))
        return ProfileProblem{"The MM8 profile marker is missing or damaged.", marker};
    return findEndpointProblem(root);
}

void mm8::setStartupSessionProfile(GameTitle title, bool ramUserData, const std::filesystem::path &path,
    const std::filesystem::path &gameDataRoot) {
    sessionProfile.reset();
    if (title != GameTitle::MM8 || ramUserData)
        return;
    if (path.empty() || !path.is_absolute() || path != path.lexically_normal())
        throw Exception("MM8 session profile must be an explicit ordinary absolute directory");
    std::error_code error;
    const auto type = endpointType(path, &error);
    if (error)
        throw Exception("MM8 session profile '{}' cannot be read: {}", path.string(), error.message());
    if (type == std::filesystem::file_type::not_found)
        throw Exception("MM8 session profile '{}' does not exist", path.string());
    if (type != std::filesystem::file_type::directory)
        throw Exception("MM8 session profile must be an explicit ordinary absolute directory");
    const auto root = std::filesystem::canonical(path, error);
    if (error)
        throw Exception("MM8 session profile '{}' cannot be read: {}", path.string(), error.message());
    if (!gameDataRoot.empty()) {
        const auto data = std::filesystem::canonical(gameDataRoot, error);
        if (error)
            throw Exception("MM8 game data folder '{}' cannot be read: {}", gameDataRoot.string(), error.message());
        const auto relative = root.lexically_relative(data);
        const auto reverse = data.lexically_relative(root);
        if (root == data || (!relative.empty() && *relative.begin() != "..") ||
            (!reverse.empty() && *reverse.begin() != ".."))
            throw Exception("MM8 profiles and game data must use separate directories");
    }
    const auto marker = root / profileMarkerName;
    const auto markerType = endpointType(marker, &error);
    if (error)
        throw Exception("MM8 session profile '{}' cannot be read: {}", root.string(), error.message());
    if (const auto problem = findEndpointProblem(root))
        throw Exception("{}", describe(*problem));

    std::filesystem::directory_iterator entry(root, error);
    for (; !error && entry != std::filesystem::directory_iterator(); entry.increment(error)) {
        const auto name = ascii::toLower(entry->path().filename().string());
        if (name == "openenroth.ini" || name == "enroth-continuum-mm7.ini" || name == "data" ||
            name == "icons.lod" || name == "games.lod" || name == "englishd.lod")
            throw Exception("MM8 session profile cannot share another title's profile or game data");
    }
    if (error)
        throw Exception("MM8 session profile '{}' cannot be read: {}", root.string(), error.message());

    const auto saves = root / "saves";
    if (endpointType(saves, &error) == std::filesystem::file_type::directory) {
        for (entry = std::filesystem::directory_iterator(saves, error); !error && entry != std::filesystem::directory_iterator();
             entry.increment(error)) {
            const auto name = ascii::toLower(entry->path().filename().string());
            if (name.ends_with(".mm7") || name.ends_with(".mm7.bak") || name.ends_with(".ec6") || name.ends_with(".ec6.bak"))
                throw Exception("MM8 session profile contains another title's save slots");
        }
    }
    if (error)
        throw Exception("MM8 saves folder '{}' cannot be read: {}", saves.string(), error.message());

    if (markerType != std::filesystem::file_type::not_found) {
        if (!matchesProfileMarker(root))
            throw Exception("MM8 session profile has an incompatible title marker");
    } else {
        std::ofstream file(marker, std::ios::binary);
        file.write(profileMarker.data(), profileMarker.size());
        file.close();
        if (!file || !matchesProfileMarker(root))
            throw Exception("Cannot initialize the MM8 session profile title marker '{}'", marker.string());
    }
    sessionProfile = root;
}

std::optional<std::filesystem::path> mm8::startupSessionProfile() {
    if (!sessionProfile || findProfileProblem(*sessionProfile))
        return std::nullopt;
    return sessionProfile;
}

std::string mm8::startupSessionProfileRefusal() {
    if (!sessionProfile)
        return {};
    const auto problem = findProfileProblem(*sessionProfile);
    return problem ? std::string(problem->summary) : std::string();
}
