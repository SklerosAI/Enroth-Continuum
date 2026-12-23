#include "MM8PrivateMods.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "Engine/Engine.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/ImageLoader.h"
#include "Engine/Graphics/MM8AppearanceGraphics.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/Objects/Character.h"
#include "Engine/Party.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Tables/ItemTable.h"
#include "Library/Image/Png.h"
#include "Library/Logger/Logger.h"
#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"
#include "Utility/System/Fs.h"

namespace {
class OptionalPortraitLoader final : public ImageLoader {
 public:
    explicit OptionalPortraitLoader(RgbaImage image)
        : ImageLoader(nullptr, "mm8-optional-portrait"), _image(std::move(image)), _size(_image.size()) {}
    RgbaImage loadRgba() override { return std::move(_image); }
    Sizei loadSize() override { return _size; }

 private:
    RgbaImage _image;
    Sizei _size;
};

constexpr size_t maxPngBytes = 4 * 1024 * 1024;
constexpr size_t maxDecodedBytes = 64 * 1024 * 1024;
constexpr size_t maxPortraitOwners = 64;
constexpr size_t maxArmorBytes = 8192;
constexpr size_t moodCount = static_cast<size_t>(mm7::mods::PortraitMood::Count);

bool identityComponent(std::string_view text) {
    return !text.empty() && text.front() >= 'a' && text.front() <= 'z' &&
        std::ranges::all_of(text, [](char c) {
            return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-';
        });
}

std::string hexComponent(std::string_view text) {
    constexpr std::string_view digits = "0123456789abcdef";
    std::string result;
    for (unsigned char c : text) {
        result += digits[c >> 4];
        result += digits[c & 15];
    }
    return result;
}

/** Bound reads before decoding/allocation and keep symlink targets inside the explicitly selected package root. */
std::optional<Blob> privateFile(PathView root, PathView relative, size_t maximum) {
    const Path path = root / relative;
    if (!fs::exists(path))
        return std::nullopt;
    std::error_code error;
    const auto canonicalRoot = std::filesystem::canonical(std::filesystem::path(root.native()), error);
    if (error)
        throw Exception("Optional MM8 package root is unavailable");
    const auto canonicalPath = std::filesystem::canonical(std::filesystem::path(path.native()), error);
    if (error || std::mismatch(canonicalRoot.begin(), canonicalRoot.end(), canonicalPath.begin(), canonicalPath.end()).first != canonicalRoot.end() ||
        !std::filesystem::is_regular_file(canonicalPath, error) || error)
        throw Exception("Optional MM8 package file is not a contained regular file");
    std::ifstream stream(canonicalPath, std::ios::binary);
    std::vector<char> bytes(maximum + 1);
    stream.read(bytes.data(), bytes.size());
    if (stream.bad() || static_cast<size_t>(stream.gcount()) > maximum || (!stream.eof() && stream.fail()))
        throw Exception("Optional MM8 package file exceeds its read bound");
    return Blob::copy(bytes.data(), static_cast<size_t>(stream.gcount()));
}

bool parseNumber(std::string_view text, int *out) {
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), *out);
    return parsed.ec == std::errc() && parsed.ptr == text.data() + text.size();
}
} // namespace

namespace mm8::mods {

bool privatePortraitsEnabled(GameTitle title, const char *flag) {
    return title == GameTitle::MM8 && flag && std::string_view(flag) == "1";
}
bool privatePortraitsEnabled(GameTitle title) {
    return privatePortraitsEnabled(title, std::getenv("ENROTH_MM8_PRIVATE_PORTRAITS"));
}
bool armorOverridesEnabled(GameTitle title, const char *flag) {
    return title == GameTitle::MM8 && flag && std::string_view(flag) == "1";
}
bool armorOverridesEnabled(GameTitle title) {
    return armorOverridesEnabled(title, std::getenv("ENROTH_MM8_ARMOR_OVERRIDES"));
}

std::string privatePortraitDirectory(std::string_view instanceId, int nativeFace) {
    const size_t colon = instanceId.find(':');
    if (instanceId.size() > 128 || colon == std::string_view::npos || colon != instanceId.rfind(':') ||
        !identityComponent(instanceId.substr(0, colon)) || !identityComponent(instanceId.substr(colon + 1)) || nativeFace < 0 || nativeFace >= 30)
        throw Exception("Optional MM8 portrait requires a valid retained identity and native face");
    return "portraits/" + hexComponent(instanceId.substr(0, colon)) + "/" + hexComponent(instanceId.substr(colon + 1)) +
        "/face-" + std::to_string(nativeFace);
}

struct PrivatePortraits::State {
    uint64_t resources = 0;
    uint64_t session = 0;
    Path directory;
    bool enabled = false;
    bool ownerLimitReported = false;
    size_t decodedBytes = 0;
    PrivateModReport report;
    std::map<std::pair<std::string, int>, std::array<std::unique_ptr<GraphicsImage>, moodCount>> owners;
};
PrivatePortraits::PrivatePortraits() : _state(std::make_unique<State>()) {}
PrivatePortraits::~PrivatePortraits() = default;

GraphicsImage *PrivatePortraits::get(GameTitle title, bool enabled, PathView directory, uint64_t resources, uint64_t session,
    std::string_view instanceId, int nativeFace, PortraitId portrait, Condition condition) {
    enabled = title == GameTitle::MM8 && enabled;
    if (_state->resources != resources || _state->session != session || _state->directory != directory || _state->enabled != enabled) {
        _state = std::make_unique<State>();
        _state->resources = resources;
        _state->session = session;
        _state->directory = Path(directory);
        _state->enabled = enabled;
        _state->report.status = enabled ? PrivateModStatus::MISSING : PrivateModStatus::DISABLED;
    }
    if (!enabled || directory.isEmpty())
        return nullptr;
    std::string relative;
    try {
        relative = privatePortraitDirectory(instanceId, nativeFace);
    } catch (const std::exception &) {
        return nullptr; // A face or identity outside the pack's layout keeps its native portrait.
    }
    const auto key = std::pair(std::string(instanceId), nativeFace);
    auto found = _state->owners.find(key);
    if (found == _state->owners.end()) {
        if (_state->owners.size() >= maxPortraitOwners) {
            if (!_state->ownerLimitReported) {
                _state->ownerLimitReported = true;
                ++_state->report.ignored;
                if (!_state->report.loaded)
                    _state->report.status = PrivateModStatus::IGNORED;
                MM_WARNING("Ignoring additional optional MM8 portrait owners beyond the cache bound.");
            }
            return nullptr;
        }
        auto &images = _state->owners[key];
        for (size_t mood = 0; mood < moodCount; ++mood) {
            if (mood && !images[0])
                break; // Mood art never activates an owner with missing/invalid normal art.
            try {
                const auto bytes = privateFile(directory, Path(relative) / (std::string(mm7::mods::portraitMoodName(
                    static_cast<mm7::mods::PortraitMood>(mood))) + ".png"), maxPngBytes);
                if (!bytes)
                    continue;
                const Sizei size = png::decodeSize(*bytes);
                const size_t decoded = size_t(size.w) * size_t(size.h) * sizeof(Color);
                if (size.w < 32 || size.h < 32 || size.w > 512 || size.h > 512 || decoded > maxDecodedBytes - _state->decodedBytes)
                    throw Exception("Optional MM8 portrait exceeds pixel bounds");
                const auto decodedImage = png::decode(*bytes);
                auto canvas = RgbaImage::uninitialized(59, 79);
                for (int y = 0; y < canvas.height(); ++y)
                    for (int x = 0; x < canvas.width(); ++x)
                        canvas[y][x] = decodedImage[(2 * y + 1) * size.h / (2 * canvas.height())]
                                                   [(2 * x + 1) * size.w / (2 * canvas.width())];
                images[mood] = GraphicsImage::Create(std::make_unique<OptionalPortraitLoader>(std::move(canvas)));
                _state->decodedBytes += decoded;
            } catch (const std::exception &) {
                ++_state->report.ignored;
                MM_WARNING("Ignoring invalid optional MM8 portrait PNG; native fallback remains available.");
            }
        }
        if (images[0]) {
            ++_state->report.loaded;
            MM_INFO("Loaded optional MM8 retained portrait override.");
        }
        _state->report.status = _state->report.loaded ? PrivateModStatus::LOADED :
            _state->report.ignored ? PrivateModStatus::IGNORED : PrivateModStatus::MISSING;
        found = _state->owners.find(key);
    }
    const auto &images = found->second;
    const auto mood = mm7::mods::portraitMood(portrait, condition);
    const size_t index = static_cast<size_t>(mood);
    if (images[index])
        return images[index].get();
    if (mood == mm7::mods::PortraitMood::Dead || mood == mm7::mods::PortraitMood::Eradicated)
        return nullptr;
    if (mood == mm7::mods::PortraitMood::Pain && images[static_cast<size_t>(mm7::mods::PortraitMood::Hurt)])
        return images[static_cast<size_t>(mm7::mods::PortraitMood::Hurt)].get();
    if (mood == mm7::mods::PortraitMood::Unconscious && images[static_cast<size_t>(mm7::mods::PortraitMood::Sleep)])
        return images[static_cast<size_t>(mm7::mods::PortraitMood::Sleep)].get();
    return images[0].get();
}
PrivateModReport PrivatePortraits::report() const { return _state->report; }
void PrivatePortraits::releaseRenderIds() {
    for (const auto &[key, images] : _state->owners)
        for (const auto &image : images)
            if (image)
                image->releaseRenderId();
}

PrivateModReport applyPrivateArmorOverrides(GameTitle title, bool enabled, PathView directory, ItemTable *items) {
    if (title != GameTitle::MM8 || !enabled)
        return {};
    PrivateModReport report{PrivateModStatus::MISSING};
    if (directory.isEmpty())
        return report;
    try {
        const auto input = privateFile(directory, "armor.tsv", maxArmorBytes);
        if (!input)
            return report;
        std::vector<std::tuple<ItemId, int, int>> overrides;
        std::set<int> seen;
        auto remaining = input->str();
        while (!remaining.empty()) {
            const size_t newline = remaining.find('\n');
            auto line = remaining.substr(0, newline);
            remaining = newline == std::string_view::npos ? std::string_view() : remaining.substr(newline + 1);
            if (line.ends_with('\r'))
                line.remove_suffix(1);
            if (line.size() > 128)
                throw Exception("Optional MM8 armor row exceeds its bound");
            if (line.empty() || line.front() == '#')
                continue;
            const size_t first = line.find('\t');
            const size_t second = first == std::string_view::npos ? first : line.find('\t', first + 1);
            int id = 0, base = 0, bonus = 0;
            if (first == std::string_view::npos || second == std::string_view::npos || line.find('\t', second + 1) != std::string_view::npos ||
                !parseNumber(line.substr(0, first), &id) || !parseNumber(line.substr(first + 1, second - first - 1), &base) ||
                !parseNumber(line.substr(second + 1), &bonus) || id < 1 || id > 802 || base < 0 || base > 100 || bonus < 0 || bonus > 100 ||
                !seen.insert(id).second || !items || items->items[static_cast<ItemId>(id)].type != ITEM_TYPE_ARMOUR || overrides.size() >= 32)
                throw Exception("Optional MM8 armor row is invalid");
            overrides.emplace_back(static_cast<ItemId>(id), base, bonus);
        }
        for (auto [id, base, bonus] : overrides) {
            items->items[id].damageDice = base;
            items->items[id].damageMod = bonus;
        }
        report = {PrivateModStatus::LOADED, overrides.size(), 0};
        MM_INFO("Loaded optional MM8 armor overrides: {} entries.", report.loaded);
    } catch (const std::exception &) {
        report = {PrivateModStatus::IGNORED, 0, 1};
        MM_WARNING("Ignoring optional MM8 armor overrides; native templates remain in use.");
    }
    return report;
}
} // namespace mm8::mods

namespace {
mm8::mods::PrivatePortraits optionalPortraits;
}
GraphicsImage *optionalMM8Portrait(const Character &character) {
    if (!engine || engine->gameTitle() != GameTitle::MM8)
        return nullptr;
    // Required appearance admission wins even when the optional feature is disabled or its file is present.
    if (character.mm8Appearance) {
        (void)registeredMM8Portrait(character, 0);
        return nullptr;
    }
    if (!engine->_mm8SessionResources || !pParty || pParty->pCharacters.gameTitle() != GameTitle::MM8)
        return nullptr;
    const auto roster = pParty->pCharacters.roster();
    const auto owner = std::ranges::find_if(roster, [&](const Character &candidate) { return &candidate == &character; });
    if (owner == roster.end())
        return nullptr;
    const auto &binding = pParty->pCharacters.mm8BindingForRoster(owner - roster.begin());
    const char *directory = std::getenv("ENROTH_MM8_MOD_DIR");
    return optionalPortraits.get(GameTitle::MM8, mm8::mods::privatePortraitsEnabled(GameTitle::MM8), Path(directory ? directory : ""),
        engine->_mm8SessionResources->generation(), mm8SessionBackingGeneration(), binding.instanceId, character.uCurrentFace,
        character.portrait == PORTRAIT_TALK ? character.talkAnimation.currentPortrait() : character.portrait, character.GetMajorConditionIdx());
}
void releaseOptionalMM8PortraitTextures() { optionalPortraits.releaseRenderIds(); }
mm8::mods::PrivateModReport optionalMM8PortraitReport() { return optionalPortraits.report(); }
