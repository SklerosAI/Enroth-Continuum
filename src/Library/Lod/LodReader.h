#pragma once

#include <string>
#include <string_view>
#include <vector>
#include <unordered_map>

#include "Utility/Memory/Blob.h"
#include "Utility/System/Path.h"

#include "LodEnums.h"
#include "LodInfo.h"

class InputStream;

/**
 * A single stop shop to read LOD files.
 * Even though LODs support a multi-directory structure, in reality vanilla games only ever had a single directory each.
 * 
 * Given that we don't plan to expand the LOD format support, when resolving the files this class always looks
 * into the first available directory, which is consistent with the vanilla behaviour.
 */
class LodReader final {
 public:
    LodReader();
    explicit LodReader(PathView path, LodOpenFlags openFlags = 0);
    LodReader(Blob blob, LodOpenFlags openFlags = 0);
    ~LodReader();

    /**
     * @param path                      Path to the LOD file to open for reading.
     * @param openFlags                 Open flags.
     * @throw Exception                 If the LOD couldn't be opened - e.g., if the file doesn't exist,
     *                                  or if it's not a LOD.
     */
    void open(PathView path, LodOpenFlags openFlags = 0);

    /**
     * @param blob                      LOD data.
     * @param openFlags                 Open flags.
     * @throw Exception                 If there are errors in the provided LOD file.
     */
    void open(Blob blob, LodOpenFlags openFlags = 0);

    /**
     * Closes this LOD reader & frees all associated resources.
     */
    void close();

    [[nodiscard]] bool isOpen() const {
        return !!_lod;
    }

    /**
     * @param filename                  Name of the LOD file entry.
     * @return                          Whether the file exists inside the LOD. The check is case-insensitive.
     */
    [[nodiscard]] bool exists(std::string_view filename) const;

    /**
     * @param filename                  Name of the LOD file entry.
     * @return                          Contents of the file inside the LOD as a `Blob`.
     * @throws Exception                If file doesn't exist inside the LOD.
     */
    [[nodiscard]] Blob read(std::string_view filename) const;

    /**
     * @param filename                  Existing entry to replace, case-insensitive.
     * @param data                      Replacement contents and their display path.
     * @throws Exception                If the original archive has no such entry.
     */
    void overrideFile(std::string_view filename, Blob data);

    /**
     * @param filename                  Name of the LOD file entry.
     * @return                          Display path for the given LOD entry. Same as `read(filename).displayPath()` but
     *                                  also works for non-existent entries.
     */
    [[nodiscard]] std::string displayPath(std::string_view filename) const;

    /**
     * @return                          List of all files in a LOD.
     */
    [[nodiscard]] std::vector<std::string> ls() const;

    /**
     * @return                          The raw name at a one-based directory position, preserving the archive's
     *                                  original entry order. Numeric MM6 Games LOD references use this order, not
     *                                  the sorted order returned by `ls()`.
     * @throws Exception                 If the index is zero or outside the directory.
     */
    [[nodiscard]] std::string_view entryNameAtDirectoryIndex(size_t oneBasedIndex) const;

    /**
     * @return                          Number of entries in the LOD directory, duplicates included.
     */
    [[nodiscard]] size_t directoryEntryCount() const;

    /**
     * @return                          LOD info, containing LOD version, description of this LOD file as specified in
     *                                  the LOD header, and a name of the single folder inside this LOD file.
     */
    [[nodiscard]] const LodInfo &info() const;

 private:
    struct LodRegion {
        size_t offset = 0;
        size_t size = 0;
    };

 private:
    Blob _lod;
    LodInfo _info;
    std::unordered_map<std::string, LodRegion> _files;
    std::vector<std::string> _directoryEntryNames;
    std::unordered_map<std::string, Blob> _overrides;
};

namespace lod {
bool detect(const Blob &data);
} // namespace lod
