#include "MM6Executable.h"

#include <string>
#include <string_view>
#include <utility>

#include "Engine/Resources/EngineFileSystem.h"

#include "Utility/Exception.h"
#include "Utility/Sha256.h"

namespace mm6 {

static constexpr std::string_view GOG_1_2_SHA256 = "b804fda03f56c38cfeecd1a620ac97c2eeebe916e3048189520b34d43688e3e6";

static Blob checkedImage(Blob image) {
    const std::string hash = sha256(image.str());
    if (hash != GOG_1_2_SHA256)
        throw Exception("'{}' is not the MM6.exe of the GOG release of Might and Magic VI 1.2, which MM6 reads its rule tables from. "
                        "Expected SHA-256 {}, got {}.", image.displayPath(), GOG_1_2_SHA256, hash);
    return image;
}

Executable::Executable(Blob image) : PeImage(checkedImage(std::move(image))) {}

const Executable &executable() {
    static const Executable result = [] {
        if (!dfs->exists("mm6.exe"))
            throw Exception("MM6.exe is missing from the MM6 data folder. MM6 reads its rule tables from the MM6.exe of the GOG release, version 1.2.");
        return Executable(dfs->read("mm6.exe"));
    }();
    return result;
}

} // namespace mm6
