#pragma once

#include <string_view>

#include "Engine/GameTitle.h"
#include "Engine/Resources/GameResourceArchive.h"
#include "Library/Snd/SndReader.h"

class FileSystem;

/**
 * The existing SND source for MM6/MM7, or MM8's localized LOD of compressed WAV entries.
 * MM8 sound-table names omit the archive entry's .wav suffix. Both forms are accepted, case-insensitively.
 */
class GameSoundArchive {
 public:
    void open(const FileSystem &files, GameTitle title);
    bool exists(std::string_view name) const;
    Blob read(std::string_view name) const;

 private:
    GameTitle _title = GameTitle::MM7;
    SndReader _snd;
    GameResourceArchive _localized;
};
