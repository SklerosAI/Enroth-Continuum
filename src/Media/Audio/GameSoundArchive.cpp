#include "GameSoundArchive.h"

#include <string_view>
#include <string>

#include "Library/FileSystem/Interface/FileSystem.h"
#include "Library/LodFormats/LodFormats.h"

#include "Utility/Exception.h"
#include "Utility/String/Ascii.h"

static std::string mm8SoundName(std::string_view name) {
    std::string result = ascii::toLower(name);
    if (!result.ends_with(".wav"))
        result += ".wav";
    return result;
}

void GameSoundArchive::open(const FileSystem &files, GameTitle title) {
    _snd.close();
    _localized.close();
    switch (title) {
    case GameTitle::MM6:
    case GameTitle::MM7:
        _snd.open(files.read("sounds/audio.snd"));
        break;
    case GameTitle::MM8:
        _localized.open(files, title, GameResourceRole::LOCALIZED_MEDIA);
        break;
    default:
        throw Exception("Cannot open sound archive for an unknown game title");
    }
    _title = title;
}

bool GameSoundArchive::exists(std::string_view name) const {
    return _title == GameTitle::MM8 ? _localized.exists(mm8SoundName(name)) : _snd.exists(name);
}

Blob GameSoundArchive::read(std::string_view name) const {
    return _title == GameTitle::MM8 ? lod::decodeMaybeCompressed(_localized.read(mm8SoundName(name))) : _snd.read(name);
}
