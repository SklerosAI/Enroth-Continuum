#include "GameResourceArchive.h"

#include <string>
#include <string_view>

#include "Library/FileSystem/Interface/FileSystem.h"
#include "Library/LodFormats/LodFormats.h"

#include "Utility/Exception.h"

namespace {

std::string_view archivePath(GameTitle title, GameResourceRole role) {
    switch (title) {
    case GameTitle::MM6:
    case GameTitle::MM7:
        switch (role) {
        case GameResourceRole::TABLES_AND_EVENTS:
            return title == GameTitle::MM6 ? "data/icons.lod" : "data/events.lod";
        case GameResourceRole::ICONS:
            return "data/icons.lod";
        case GameResourceRole::LOCALIZED_MEDIA:
            throw Exception("This title has no localized media LOD role");
        }
        break;
    case GameTitle::MM8:
        switch (role) {
        case GameResourceRole::TABLES_AND_EVENTS: return "data/englisht.lod";
        case GameResourceRole::ICONS: return "data/icons.lod";
        case GameResourceRole::LOCALIZED_MEDIA: return "data/englishd.lod";
        }
        break;
    }
    throw Exception("Unknown game title or resource archive role");
}

} // namespace

void GameResourceArchive::open(const FileSystem &files, GameTitle title, GameResourceRole role) {
    _reader.open(files.read(archivePath(title, role)));
}

void GameResourceArchive::close() {
    _reader.close();
}

bool GameResourceArchive::exists(std::string_view name) const {
    return _reader.exists(name);
}

Blob GameResourceArchive::read(std::string_view name) const {
    Blob entry = _reader.read(name);
    if (_reader.info().version == LOD_VERSION_MM8)
        return lod::convertLanguageEntry(entry);
    return entry;
}

std::string GameResourceArchive::displayPath(std::string_view name) const {
    return _reader.displayPath(name);
}
