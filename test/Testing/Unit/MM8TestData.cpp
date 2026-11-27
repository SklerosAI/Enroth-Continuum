#include "MM8TestData.h"

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "Library/FileSystem/Lowercase/LowercaseFileSystem.h"
#include "Library/FileSystem/Native/NativeFileSystem.h"
#include "Library/LodFormats/LodFormats.h"

#include "Utility/String/Ascii.h"

MM8TestData::~MM8TestData() = default;

std::unique_ptr<MM8TestData> MM8TestData::open() {
    const char *path = std::getenv("OPENENROTH_MM8_PATH");
    if (!path)
        return nullptr;

    std::unique_ptr<MM8TestData> result(new MM8TestData());
    result->_native = std::make_unique<NativeFileSystem>(Path(path));
    result->_lowercase = std::make_unique<LowercaseFileSystem>(result->_native.get());
    result->_games.open(result->read("data/games.lod"));
    result->_text.open(result->read("data/englisht.lod"));
    return result;
}

Blob MM8TestData::read(std::string_view path) const {
    return _lowercase->read(path);
}

Blob MM8TestData::gamesData(std::string_view name) const {
    return lod::decodeMaybeCompressed(_games.read(name));
}

Blob MM8TestData::textData(std::string_view name) const {
    return lod::decodeMaybeCompressed(lod::convertLanguageEntry(_text.read(name)));
}

static std::vector<std::string> namesWithExtension(const LodReader &lod, std::string_view extension) {
    std::vector<std::string> result;
    for (const std::string &name : lod.ls()) {
        std::string lower = ascii::toLower(name);
        if (lower.ends_with(extension))
            result.push_back(std::move(lower));
    }
    std::ranges::sort(result);
    return result;
}

std::vector<std::string> MM8TestData::mapNames(std::string_view extension) const {
    return namesWithExtension(_games, extension);
}

std::vector<std::string> MM8TestData::textNames(std::string_view extension) const {
    return namesWithExtension(_text, extension);
}
