#include "MM6GameArchives.h"

#include <algorithm>
#include <cassert>
#include <string>
#include <utility>
#include <vector>

#include "Library/FileSystem/Interface/FileSystem.h"
#include "Library/Lod/LodReader.h"

#include "Utility/String/Ascii.h"

void mm6::applyGameArchives(LodReader *games, const FileSystem &data, GameTitle title, bool enabled) {
    if (title != GameTitle::MM6 || !enabled)
        return;
    assert(games && games->isOpen());
    std::vector<std::string> names;
    for (const DirectoryEntry &entry : data.ls("data"))
        if (entry.type == FILE_REGULAR && ascii::toLower(entry.name).ends_with(".games.lod"))
            names.push_back(entry.name);
    std::ranges::sort(names, [](const std::string &left, const std::string &right) {
        const std::string lowerLeft = ascii::toLower(left);
        const std::string lowerRight = ascii::toLower(right);
        return lowerLeft == lowerRight ? left < right : lowerLeft < lowerRight;
    });
    for (const std::string &name : names) {
        LodReader overlay(data.read("data/" + name));
        for (const std::string &entry : overlay.ls())
            if (games->exists(entry))
                games->overrideFile(entry, overlay.read(entry));
    }
}
