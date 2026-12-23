#pragma once

#include <unistd.h>

#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

#include "Engine/Engine.h"
#include "Engine/GameTitle.h"
#include "Engine/MM7/MM7AtomicSaveFile.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/Resources/EngineFileSystem.h"

#include "Library/FileSystem/Native/NativeFileSystem.h"
#include "Library/Json/Json.h"

class NativeSaveProfileForTest {
 public:
    NativeSaveProfileForTest() : _title(engine->gameTitle()), _previous(ufs) {
        // The user filesystem and the atomic writer share this temporary profile.
        const std::filesystem::path temp = std::filesystem::canonical(std::filesystem::temp_directory_path());
        std::string created = (temp / "native-save-profile-XXXXXX").string();
        if (!::mkdtemp(created.data()))
            throw std::runtime_error("Can't create a temporary native save profile");
        _root = std::filesystem::canonical(created);
        _fs = std::make_unique<NativeFileSystem>(Path(_root.string()));
        ufs = _fs.get();
        if (_title == GameTitle::MM8) {
            mm8::setStartupSessionProfile(_title, false, _root);
        } else {
            mm7::setStartupNativeProfileRoot(_title, false, _root);
        }
    }

    ~NativeSaveProfileForTest() {
        mm8::setStartupSessionProfile(_title, true, {});
        mm7::setStartupNativeProfileRoot(_title, true, {});
        ufs = _previous;
        std::error_code error;
        std::filesystem::remove_all(_root, error);
    }

    NativeSaveProfileForTest(const NativeSaveProfileForTest &) = delete;
    NativeSaveProfileForTest &operator=(const NativeSaveProfileForTest &) = delete;

    const std::filesystem::path &root() const { return _root; }

    std::string read(const std::string &relativePath) const {
        std::ifstream input(_root / relativePath, std::ios::binary);
        return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    }

    void write(const std::string &relativePath, const std::string &bytes) const {
        std::ofstream(_root / relativePath, std::ios::binary | std::ios::trunc) << bytes;
    }

    std::map<std::string, std::string> saves() const {
        std::map<std::string, std::string> result;
        if (std::filesystem::exists(_root / "saves"))
            for (const auto &entry : std::filesystem::directory_iterator(_root / "saves"))
                result.emplace(entry.path().filename().string(), read("saves/" + entry.path().filename().string()));
        return result;
    }

    std::map<std::string, std::pair<std::string, std::string>> retained() const {
        // Original file name mapped to the notice's game ID and the retained bytes.
        std::map<std::string, std::pair<std::string, std::string>> result;
        if (!std::filesystem::exists(_root / "quarantined-saves"))
            return result;
        for (const auto &transaction : std::filesystem::directory_iterator(_root / "quarantined-saves")) {
            const std::string folder = "quarantined-saves/" + transaction.path().filename().string();
            const Json notice = Json::parse(read(folder + "/notice.json"));
            const std::string file = notice.at("file").get<std::string>();
            result.emplace(file, std::pair(notice.at("game").get<std::string>(), read(folder + "/" + file)));
        }
        return result;
    }

 private:
    GameTitle _title;
    FileSystem *_previous;
    std::filesystem::path _root;
    std::unique_ptr<NativeFileSystem> _fs;
};
