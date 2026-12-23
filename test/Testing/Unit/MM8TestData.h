#pragma once

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "Library/Lod/LodReader.h"

#include "Utility/Memory/Blob.h"

class FileSystem;

/**
 * The MM8 install named by `OPENENROTH_MM8_PATH`, for unit tests that run production readers over the shipped files.
 * CI has no MM8 data, so a test that needs it skips when `open()` returns nothing.
 */
class MM8TestData {
 public:
    ~MM8TestData();

    /**
     * @return                          The MM8 data, or `nullptr` if `OPENENROTH_MM8_PATH` is not set.
     */
    static std::unique_ptr<MM8TestData> open();

    FileSystem &files() const { return *_lowercase; }

    /**
     * @param path                      Path of a file in the MM8 data folder, case-insensitive, e.g. `mm8-rel.exe`.
     * @return                          Contents of the file.
     */
    Blob read(std::string_view path) const;

    /**
     * @param name                      Name of a `games.lod` entry.
     * @return                          The entry decompressed.
     */
    Blob gamesData(std::string_view name) const;

    /**
     * @param name                      Name of an `EnglishT.lod` entry, a table or an event script.
     * @return                          The entry decompressed.
     */
    Blob textData(std::string_view name) const;

    /**
     * @param extension                 Map file extension, e.g. `.blv`.
     * @return                          Lowercase names of the `games.lod` entries with that extension, sorted.
     */
    std::vector<std::string> mapNames(std::string_view extension) const;

    /**
     * @param extension                 Entry extension, e.g. `.evt`.
     * @return                          Lowercase names of the `EnglishT.lod` entries with that extension, sorted.
     */
    std::vector<std::string> textNames(std::string_view extension) const;

 private:
    MM8TestData() = default;

 private:
    std::unique_ptr<FileSystem> _native;
    std::unique_ptr<FileSystem> _lowercase;
    LodReader _games;
    LodReader _text;
};

inline constexpr std::string_view mm8TestDataMissing = "Set OPENENROTH_MM8_PATH to the MM8 data folder";
