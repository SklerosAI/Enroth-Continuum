#include "MM8Executable.h"

#include <array>
#include <cstdint>
#include <string_view>
#include <utility>

#include "Engine/Resources/EngineFileSystem.h"

#include "Utility/Exception.h"

namespace mm8 {

namespace {

struct KnownImage {
    std::uint32_t timestamp = 0;
    std::uint32_t imageSize = 0;
    std::string_view description;
};

constexpr KnownImage gog10Image = {0x38A317B0, 0xC1D000, "MM8-Rel.exe of the GOG release, version 1.0"};

constexpr std::array<KnownImage, 3> refusedImages = {{
    {0xBC9B32C1, 0x7000, "GOG's launcher MM8.exe, which only starts MM8-Rel.exe"},
    {0x38A317B0, 0xC1B000, "the copy-protected MM8.ICD, whose code and data are encrypted"},
    {0x42EE05DE, 0xC1B000, "the version 1.1 mm8.exe that the GrayFace patch installs, which keeps its tables elsewhere"},
}};

} // namespace

Executable::Executable(Blob image) : PeImage(std::move(image)) {
    if (timestamp() == gog10Image.timestamp && imageSize() == gog10Image.imageSize)
        return;

    for (const KnownImage &known : refusedImages)
        if (timestamp() == known.timestamp && imageSize() == known.imageSize)
            throw Exception("'{}' is {}. MM8 reads its rule tables from {}.", displayPath(), known.description, gog10Image.description);

    throw Exception("'{}' is not {}, which MM8 reads its rule tables from.", displayPath(), gog10Image.description);
}

const Executable &executable() {
    static const Executable result = [] {
        if (!dfs->exists("mm8-rel.exe"))
            throw Exception("MM8-Rel.exe is missing from the MM8 data folder. MM8 reads its rule tables from the MM8-Rel.exe "
                            "of the GOG release, version 1.0.");
        return Executable(dfs->read("mm8-rel.exe"));
    }();
    return result;
}

} // namespace mm8
