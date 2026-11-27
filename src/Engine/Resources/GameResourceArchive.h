#pragma once

#include <string>
#include <string_view>

#include "Engine/GameTitle.h"
#include "Library/Lod/LodReader.h"

class FileSystem;

enum class GameResourceRole { TABLES_AND_EVENTS, ICONS, LOCALIZED_MEDIA };

/** A title's LOD role. Reads normalize language headers using archive metadata, never payload guessing. */
class GameResourceArchive {
 public:
    void open(const FileSystem &files, GameTitle title, GameResourceRole role);
    void close();
    bool exists(std::string_view name) const;
    Blob read(std::string_view name) const;
    std::string displayPath(std::string_view name) const;

 private:
    LodReader _reader;
};
