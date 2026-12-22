#include "MM8SessionProfile.h"

#include <array>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>

#include "Utility/Exception.h"
#include "Utility/String/Ascii.h"

static std::optional<std::filesystem::path> sessionProfile;
static constexpr std::string_view profileMarker = "Enroth Continuum MM8 profile v1\n";
static constexpr std::string_view profileMarkerName = ".enroth-mm8-profile";

static void requireProfileWriteEndpoints(const std::filesystem::path &root) {
    const auto config = std::filesystem::symlink_status(root / "enroth-continuum-mm8.ini");
    if (std::filesystem::exists(config) && !std::filesystem::is_regular_file(config))
        throw Exception("MM8 profile configuration must be an ordinary file");
    const auto logs = root / "logs";
    const auto status = std::filesystem::symlink_status(logs);
    if (!std::filesystem::exists(status))
        return;
    if (!std::filesystem::is_directory(status))
        throw Exception("MM8 profile logs must be an ordinary directory");
    for (const auto &entry : std::filesystem::directory_iterator(logs))
        if (!std::filesystem::is_regular_file(entry.symlink_status()))
            throw Exception("MM8 profile log endpoints must be ordinary files");
}

static bool matchesProfileMarker(const std::filesystem::path &root) {
    const auto path = root / profileMarkerName;
    if (!std::filesystem::is_regular_file(std::filesystem::symlink_status(path)) ||
        std::filesystem::file_size(path) != profileMarker.size())
        return false;
    std::ifstream file(path, std::ios::binary);
    std::array<char, 64> text = {};
    file.read(text.data(), profileMarker.size());
    return file.gcount() == static_cast<std::streamsize>(profileMarker.size()) &&
        std::string_view(text.data(), profileMarker.size()) == profileMarker;
}

void mm8::setStartupSessionProfile(GameTitle title, bool ramUserData, const std::filesystem::path &path,
    const std::filesystem::path &gameDataRoot) {
    sessionProfile.reset();
    if (title != GameTitle::MM8 || ramUserData)
        return;
    if (path.empty() || !path.is_absolute() || path != path.lexically_normal() ||
        !std::filesystem::is_directory(std::filesystem::symlink_status(path)))
        throw Exception("MM8 session profile must be an explicit ordinary absolute directory");
    const auto root = std::filesystem::canonical(path);
    if (!gameDataRoot.empty()) {
        const auto data = std::filesystem::canonical(gameDataRoot);
        const auto relative = root.lexically_relative(data);
        const auto reverse = data.lexically_relative(root);
        if (root == data || (!relative.empty() && *relative.begin() != "..") ||
            (!reverse.empty() && *reverse.begin() != ".."))
            throw Exception("MM8 profiles and game data must use separate directories");
    }
    requireProfileWriteEndpoints(root);
    for (const auto &entry : std::filesystem::directory_iterator(root)) {
        const auto name = ascii::toLower(entry.path().filename().string());
        if (name == "openenroth.ini" || name == "enroth-continuum-mm7.ini" || name == "data" ||
            name == "icons.lod" || name == "games.lod" || name == "englishd.lod")
            throw Exception("MM8 session profile cannot share another title's profile or game data");
    }
    const auto saves = root / "saves";
    const auto savesStatus = std::filesystem::symlink_status(saves);
    if (std::filesystem::exists(savesStatus)) {
        if (!std::filesystem::is_directory(savesStatus))
            throw Exception("MM8 session saves must be an ordinary directory");
        for (const auto &entry : std::filesystem::directory_iterator(saves)) {
            const auto name = ascii::toLower(entry.path().filename().string());
            if (name.ends_with(".mm7") || name.ends_with(".mm7.bak") || name.ends_with(".ec6") || name.ends_with(".ec6.bak"))
                throw Exception("MM8 session profile contains another title's save slots");
        }
    }
    const auto marker = root / profileMarkerName;
    if (std::filesystem::exists(std::filesystem::symlink_status(marker))) {
        if (!matchesProfileMarker(root))
            throw Exception("MM8 session profile has an incompatible title marker");
    } else {
        std::ofstream file(marker, std::ios::binary);
        file.write(profileMarker.data(), profileMarker.size());
        file.close();
        if (!file || !matchesProfileMarker(root))
            throw Exception("Cannot initialize the MM8 session profile title marker");
    }
    sessionProfile = root;
}

std::optional<std::filesystem::path> mm8::startupSessionProfile() {
    if (!sessionProfile)
        return std::nullopt;
    std::error_code error;
    const auto status = std::filesystem::symlink_status(*sessionProfile, error);
    if (error || !std::filesystem::is_directory(status))
        return std::nullopt;
    const auto canonical = std::filesystem::canonical(*sessionProfile, error);
    if (error || canonical != *sessionProfile || !matchesProfileMarker(*sessionProfile))
        return std::nullopt;
    try {
        requireProfileWriteEndpoints(*sessionProfile);
    } catch (const Exception &) {
        return std::nullopt;
    }
    return sessionProfile;
}

std::string mm8::startupSessionProfileRefusal() {
    return {};
}
