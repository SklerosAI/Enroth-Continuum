#include "MM8AppearanceManifest.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <initializer_list>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Library/FileSystem/Interface/FileSystem.h"
#include "Library/Image/Png.h"
#include "Library/Json/Json.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"
#include "Utility/Streams/InputStream.h"

namespace mm8 {
namespace {

constexpr size_t manifestLimit = 1024 * 1024;
constexpr size_t imageLimit = 4 * 1024 * 1024;
constexpr size_t aggregateLimit = 64 * 1024 * 1024;
constexpr size_t recipeLimit = 65536;

void requireTitle(GameTitle title) {
    if (title != GameTitle::MM8)
        throw Exception("MM8 appearance manifest requires the MM8 title");
}

void keys(const Json &value, std::initializer_list<std::string_view> allowed) {
    if (!value.is_object())
        throw Exception("MM8 appearance manifest needs an object");
    for (const auto &[key, unused] : value.items())
        if (std::ranges::find(allowed, key) == allowed.end())
            throw Exception("Unknown MM8 appearance property '{}'", key);
}

int64_t integer(const Json &value, int64_t minimum, int64_t maximum) {
    if (!value.is_number_integer() || value.is_number_unsigned() && value.get<uint64_t>() > uint64_t(INT64_MAX))
        throw Exception("MM8 appearance manifest needs an exact representable integer");
    const int64_t result = value.get<int64_t>();
    if (result < minimum || result > maximum)
        throw Exception("MM8 appearance manifest integer is outside its supported domain");
    return result;
}

std::string text(const Json &value) {
    if (!value.is_string())
        throw Exception("MM8 appearance manifest needs a string");
    return value.get<std::string>();
}

bool boolean(const Json &value) {
    if (!value.is_boolean())
        throw Exception("MM8 appearance manifest needs an exact boolean");
    return value.get<bool>();
}

void array(const Json &value, size_t maximum, size_t minimum = 0) {
    if (!value.is_array() || value.size() < minimum || value.size() > maximum)
        throw Exception("MM8 appearance manifest array has an unsupported size");
}

std::vector<uint32_t> compatibleVersions(const Json &value) {
    if (!value.contains("compatibleVersions"))
        return {};
    array(value.at("compatibleVersions"), 256);
    std::vector<uint32_t> result;
    for (const auto &version : value.at("compatibleVersions"))
        result.push_back(static_cast<uint32_t>(integer(version, 1, UINT32_MAX)));
    return result;
}

AppearanceModelRef modelRef(const Json &value) {
    keys(value, {"id", "version"});
    return {text(value.at("id")), static_cast<uint32_t>(integer(value.at("version"), 1, UINT32_MAX))};
}

Pointi point(const Json &value, int minimum, int maximum) {
    array(value, 2, 2);
    return {static_cast<int>(integer(value[0], minimum, maximum)), static_cast<int>(integer(value[1], minimum, maximum))};
}

std::string imagePath(const Json &value) {
    const std::string path = text(value);
    if (path.empty() || path.size() > 240 || !path.ends_with(".png"))
        throw Exception("MM8 appearance asset needs a bounded relative PNG path");
    size_t start = 0;
    while (start < path.size()) {
        const size_t end = path.find('/', start);
        const auto part = std::string_view(path).substr(start, end == std::string::npos ? path.size() - start : end - start);
        if (part.empty() || part == "." || part == ".." || !std::ranges::all_of(part, [](char c) {
            return c >= 'a' && c <= 'z' || c >= 'A' && c <= 'Z' || c >= '0' && c <= '9' || c == '.' || c == '_' || c == '-';
        }))
            throw Exception("MM8 appearance asset path is not canonical and relative");
        if (end == std::string::npos)
            break;
        start = end + 1;
    }
    return "mods/mm8/appearances/" + path;
}

Blob boundedRead(const FileSystem &files, std::string_view path, size_t maximum) {
    const auto stat = files.stat(path);
    if (stat.type != FILE_REGULAR || stat.size < 0 || uint64_t(stat.size) > maximum)
        throw Exception("MM8 appearance input '{}' must be a bounded regular file", path);
    auto input = files.openForReading(path);
    std::string bytes;
    std::array<char, 16384> buffer;
    while (true) {
        const size_t count = input->read(buffer.data(), std::min(buffer.size(), maximum - bytes.size() + 1));
        if (count > maximum - bytes.size())
            throw Exception("MM8 appearance input '{}' grew beyond its byte budget", path);
        bytes.append(buffer.data(), count);
        if (count < buffer.size())
            break;
    }
    return Blob::fromString(std::move(bytes));
}

struct Asset {
    std::string id;
    std::string path;
    bool optional = false;
};

struct Reader {
    std::set<std::string> assets;
    size_t recipes = 0;

    void count(size_t n) {
        if (n > recipeLimit - recipes)
            throw Exception("MM8 appearance manifest exceeds its aggregate recipe budget");
        recipes += n;
    }

    AppearanceImageBinding binding(const Json &value) const {
        keys(value, {"image", "fallback"});
        AppearanceImageBinding result{text(value.at("image")), std::nullopt};
        if (value.contains("fallback"))
            result.fallback = text(value.at("fallback"));
        if (!assets.contains(result.image) || result.fallback && !assets.contains(*result.fallback))
            throw Exception("MM8 appearance binding refers to an undeclared asset ID");
        return result;
    }

    std::vector<AppearanceImageLayer> layers(const Json &value) {
        array(value, 32, 1);
        count(value.size());
        std::vector<AppearanceImageLayer> result;
        for (const auto &layer : value) {
            keys(layer, {"art", "position", "rectangularHit"});
            result.push_back({binding(layer.at("art")), point(layer.at("position"), -512, 511),
                layer.contains("rectangularHit") && boolean(layer.at("rectangularHit"))});
        }
        return result;
    }

    AppearanceModelDefinition model(const Json &value) {
        keys(value, {"id", "version", "nativeTemplate", "canvas", "poses", "equipment", "compatibleVersions"});
        AppearanceModelDefinition result;
        result.identity = {text(value.at("id")), static_cast<uint32_t>(integer(value.at("version"), 1, UINT32_MAX))};
        result.compatibleVersions = compatibleVersions(value);
        if (!isValidAppearanceModelRef(result.identity))
            throw Exception("MM8 appearance model needs a stable non-native identity");
        const Pointi size = point(value.at("canvas"), 1, 512);
        result.canvas = {size.x, size.y};
        array(value.at("poses"), 64, 1);
        array(value.at("equipment"), 8192);
        count(value.at("poses").size() + value.at("equipment").size());
        for (const auto &pose : value.at("poses")) {
            keys(pose, {"key", "layers"});
            result.poses.push_back({text(pose.at("key")), layers(pose.at("layers"))});
        }
        for (const auto &fit : value.at("equipment")) {
            keys(fit, {"item", "pose", "part", "layers", "inventoryThumbnail", "hidden"});
            AppearanceEquipmentFit entry;
            entry.key = {static_cast<int>(integer(fit.at("item"), 1, INT16_MAX)), text(fit.at("pose")), text(fit.at("part"))};
            // Exactly one rendering policy, even if an author explicitly writes hidden:false.
            const int policies = fit.contains("layers") + fit.contains("inventoryThumbnail") + fit.contains("hidden");
            if (policies != 1)
                throw Exception("MM8 appearance fit requires exactly one explicit rendering policy");
            if (fit.contains("layers"))
                entry.layers = layers(fit.at("layers"));
            if (fit.contains("hidden")) {
                entry.hidden = boolean(fit.at("hidden"));
                if (!entry.hidden)
                    throw Exception("MM8 appearance hidden policy must explicitly be true");
            }
            if (fit.contains("inventoryThumbnail")) {
                const auto &rect = fit.at("inventoryThumbnail");
                array(rect, 4, 4);
                entry.inventoryThumbnail = Recti(integer(rect[0], 0, 511), integer(rect[1], 0, 511),
                    integer(rect[2], 1, 512), integer(rect[3], 1, 512));
            }
            result.equipment.push_back(std::move(entry));
        }
        return result;
    }

    AppearanceDefinition appearance(const Json &value) const {
        keys(value, {"id", "version", "nativeShadow", "name", "model", "portraits", "innBust", "creationBackground", "compatibleVersions"});
        AppearanceDefinition result;
        result.identity = {static_cast<int>(integer(value.at("nativeShadow"), 0, 29)),
            AppearanceRef{text(value.at("id")), static_cast<uint32_t>(integer(value.at("version"), 1, UINT32_MAX))}};
        result.name = text(value.at("name"));
        result.model = modelRef(value.at("model"));
        result.compatibleVersions = compatibleVersions(value);
        array(value.at("portraits"), result.portraits.size(), result.portraits.size());
        for (size_t i = 0; i < result.portraits.size(); ++i)
            result.portraits[i] = binding(value.at("portraits")[i]);
        result.innBust = binding(value.at("innBust"));
        result.creationBackground = binding(value.at("creationBackground"));
        return result;
    }
};

} // namespace

AppearanceCatalog parseAppearanceCatalog(const Blob &manifest, const FileSystem &files, GameTitle title,
    const AppearanceRequirementsProvider &requirements) {
    requireTitle(title);
    if (manifest.size() > manifestLimit)
        throw Exception("MM8 appearance manifest exceeds its 1 MiB byte budget");
    try {
        std::vector<std::set<std::string>> objects;
        const auto callback = [&](int depth, Json::parse_event_t event, Json &value) {
            if (depth > 32)
                throw Exception("MM8 appearance manifest exceeds its bounded nesting depth");
            if (event == Json::parse_event_t::object_start) objects.emplace_back();
            if (event == Json::parse_event_t::object_end) objects.pop_back();
            if (event == Json::parse_event_t::key && !objects.back().insert(value.get<std::string>()).second)
                throw Exception("MM8 appearance manifest repeats a JSON property");
            return true;
        };
        const Json source = Json::parse(manifest.str(), callback);
        keys(source, {"version", "game", "assets", "models", "appearances"});
        if (integer(source.at("version"), 1, 1) != 1 || text(source.at("game")) != "mm8")
            throw Exception("Unsupported MM8 appearance manifest version or game");
        array(source.at("assets"), 4096);
        array(source.at("models"), 128);
        array(source.at("appearances"), 256);
        Reader reader;
        std::vector<Asset> assetFiles;
        for (const auto &value : source.at("assets")) {
            keys(value, {"id", "path", "optional"});
            Asset asset{text(value.at("id")), imagePath(value.at("path")), value.contains("optional") && boolean(value.at("optional"))};
            if (!isValidAppearanceRef({asset.id, 1}) || !reader.assets.insert(asset.id).second)
                throw Exception("MM8 appearance asset requires a unique stable non-native ID");
            assetFiles.push_back(std::move(asset));
        }
        std::vector<AppearanceModelDefinition> models;
        std::vector<AppearanceModelRequirements> contracts;
        for (const auto &value : source.at("models")) {
            models.push_back(reader.model(value));
            const int nativeTemplate = static_cast<int>(integer(value.at("nativeTemplate"), 0, 29));
            if (!requirements)
                throw Exception("MM8 appearance manifest needs selected renderer requirements");
            contracts.push_back(requirements(models.back().identity, nativeTemplate));
            if (contracts.back().model != models.back().identity)
                throw Exception("MM8 appearance requirements provider returned a different model identity");
        }
        std::vector<AppearanceDefinition> appearances;
        for (const auto &value : source.at("appearances"))
            appearances.push_back(reader.appearance(value));
        std::vector<RgbaImage> pixels;
        std::vector<AppearanceAssetInput> assets;
        size_t encodedBytes = 0, pixelBytes = 0;
        for (const auto &asset : assetFiles) {
            if (!files.stat(asset.path) && asset.optional)
                continue;
            const Blob encoded = boundedRead(files, asset.path, std::min(imageLimit, aggregateLimit - encodedBytes));
            encodedBytes += encoded.size();
            const Sizei size = png::decodeSize(encoded);
            if (size.w < 1 || size.h < 1 || size.w > 512 || size.h > 512)
                throw Exception("MM8 appearance PNG dimensions exceed 512 x 512");
            const size_t bytes = size_t(size.w) * size.h * sizeof(Color);
            if (bytes > aggregateLimit - pixelBytes)
                throw Exception("MM8 appearance decoded pixels exceed the 64 MiB budget");
            pixelBytes += bytes;
            pixels.push_back(png::decode(encoded));
            assets.push_back({asset.id, pixels.back()});
        }
        return AppearanceCatalog(title, appearances, models, contracts, assets);
    } catch (const Json::exception &error) {
        throw Exception("Invalid MM8 appearance manifest: {}", error.what());
    }
}

AppearanceCatalog loadAppearanceCatalog(const FileSystem &files, GameTitle title, const AppearanceRequirementsProvider &requirements) {
    requireTitle(title);
    if (!files.stat(appearanceManifestPath))
        return AppearanceCatalog(title, {}, {}, {}, {});
    return parseAppearanceCatalog(boundedRead(files, appearanceManifestPath, manifestLimit), files, title, requirements);
}

} // namespace mm8
