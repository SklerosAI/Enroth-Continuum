#include "ResourceManager.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdlib>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

#include "Engine/Data/ResourceMask.h"
#include "Engine/MM6/MM6DataFixes.h"
#include "Engine/MM7/MM7DataFixes.h"
#include "Engine/MM8/MM8ArenaTorch.h"
#include "Engine/MM8/MM8DataFixes.h"
#include "Engine/MM8/MM8MonsterPalettes.h"
#include "Engine/MM8/MM8QuestDataFixes.h"
#include "Engine/Mods/ArcomageArtifacts.h"
#include "Engine/Mods/MinotaurItemArt.h"

#include "Library/Image/ImageFunctions.h"
#include "Library/Image/Pcx.h"
#include "Library/Image/Png.h"
#include "Library/Json/Json.h"
#include "Library/LodFormats/LodFont.h"
#include "Library/LodFormats/LodFormats.h"
#include "Library/LodFormats/LodImage.h"
#include "Library/LodFormats/LodSprite.h"
#include "Library/Logger/Logger.h"
#include "Library/FileSystem/Interface/FileSystem.h"
#include "Library/FileSystem/Lowercase/LowercaseFileSystem.h"
#include "Library/FileSystem/Native/NativeFileSystem.h"

#include "Utility/Math/Float.h"
#include "Utility/Exception.h"
#include "Utility/String/Ascii.h"
#include "Utility/String/Format.h"
#include "Utility/Lambda.h"
#include "Utility/MapAccess.h"

#include "EngineFileSystem.h"
#include "TileGenerator.h"

static Palette maskedPalette(const LodImage &image, const ResourceMask &mask) {
    Palette result = image.palette;
    switch (mask.mode) {
    default:
        assert(false);
        [[fallthrough]];
    case MASK_DEFAULT:
        if (image.zeroIsTransparent)
            result.colors[0] = Color();
        break;
    case MASK_NONE:
        break;
    case MASK_ZERO:
        result.colors[0] = Color();
        break;
    case MASK_COLOR:
        for (Color &color : result.colors)
            if (color == mask.color)
                color = Color();
        break;
    }
    return result;
}

// TODO(captainurist): move the edge blending and the PCX color keying into Library/Image. Sprites and generated
//                     tiles will need them too.
static Color processTransparentPixel(const GrayscaleImage &image, const Palette &palette, size_t x, size_t y) {
    size_t count = 0;
    size_t r = 0, g = 0, b = 0;

    auto processPixel = [&](size_t x, size_t y) {
        uint8_t pal = image[y][x];
        if (palette.colors[pal].a != 0) {
            count++;
            r += palette.colors[pal].r;
            g += palette.colors[pal].g;
            b += palette.colors[pal].b;
        }
    };

    bool canDecX = x > 0;
    bool canIncX = x < image.width() - 1;
    bool canDecY = y > 0;
    bool canIncY = y < image.height() - 1;

    if (canDecX && canDecY)
        processPixel(x - 1, y - 1);
    if (canDecX)
        processPixel(x - 1, y);
    if (canDecX && canIncY)
        processPixel(x - 1, y + 1);
    if (canDecY)
        processPixel(x, y - 1);
    if (canIncY)
        processPixel(x, y + 1);
    if (canIncX && canDecY)
        processPixel(x + 1, y - 1);
    if (canIncX)
        processPixel(x + 1, y);
    if (canIncX && canIncY)
        processPixel(x + 1, y + 1);

    if (count != 0) {
        r /= count;
        g /= count;
        b /= count;
    }

    return Color(static_cast<uint8_t>(r), static_cast<uint8_t>(g), static_cast<uint8_t>(b), 0);
}

/**
 * @param color                         Palette entry zero of an MM6 icon.
 * @return                              Whether it's the cyan MM6 fills an icon's background with.
 */
static bool isMM6IconBackground(Color color) {
    return color.r == 0 && color.g >= 246 && color.b >= 246; // MM6 icons use (0,255,255), (0,252,252) and (0,255,246).
}

/**
 * @param color                         Palette entry zero of an MM8 bitmap.
 * @return                              Whether it's the magenta that MM8's shore tiles mark the uncovered water, lava
 *                                      or tar with. Shore tiles are the only MM8 bitmaps with pixels of that entry.
 */
static bool isMM8ShoreKey(Color color) {
    return color.r >= 252 && color.g == 0 && color.b >= 252; // (252,0,252), and (255,0,255) on the lava shores.
}

static Palette grayscalePalette() {
    Palette result;
    for (int i = 0; i < 256; i++)
        result.colors[i] = Color(i, i, i, 255);
    return result;
}

static RgbaImage frameMinotaurPortrait(RgbaImage portrait, const GameResourceArchive &nativeIcons, GameTitle title) {
    // Reuse the destination game's native oval frame around the borrowed MM8 face.
    const LodImage source = lod::decodeImage(nativeIcons.read(title == GameTitle::MM6 ? "malea01" : "pc01-01"));
    const RgbaImage frame = makeRgbaImage(source.image, source.palette);
    if (portrait.size() != frame.size())
        throw std::runtime_error("MM8 Minotaur portrait does not fit the destination portrait frame");
    const float radiusX = frame.width() / 2 - 3;
    const float radiusY = frame.height() / 2 - 3;
    for (int y = 0; y < frame.height(); ++y) {
        for (int x = 0; x < frame.width(); ++x) {
            const float dx = (x - frame.width() / 2) / radiusX;
            const float dy = (y - frame.height() / 2) / radiusY;
            if (dx * dx + dy * dy >= 1) {
                const Color border = frame[y][x];
                const int spread = std::max({border.r, border.g, border.b}) - std::min({border.r, border.g, border.b});
                // Keep the neutral stone frame. Skin, beard and clothing that cross its inner edge are not frame art.
                portrait[y][x] = spread <= 16 ? border : Color();
            }
        }
    }
    return portrait;
}

ResourceManager::ResourceManager() : _tileGenerator(std::make_unique<TileGenerator>(this)) {}
ResourceManager::~ResourceManager() = default;

void ResourceManager::open(float saturation, float lightness, GameTitle gameTitle, bool mm6DataFixes,
                           bool mm8JuggernautRadius, bool mm8TrashPerception,
                           bool mm8HeartDepartureRewards, bool mm8GuardReload, bool mm8DragonTopic,
                           bool mm8CauriRescue, bool mm8DysonRecruitment, bool mm8EntranceFacing,
                           bool mm8SecretPerception, bool mm8BlackmailWererats, bool mm8GuardCalm,
                           bool mm8RavenshoreEvents, bool mm8SilverDustCargo, bool mm8CargoRefusal,
                           bool mm8TempleProphecies, bool mm8TrollHomeClearing, bool mm8WyvernHornPrice,
                           bool mm8VoltylBorder, bool mm8ScoreBackground, bool mm8MonsterPalettes, bool mm8EventSkills,
                           bool mm8ArenaTorches, int worldTextureScale) {
    assert(worldTextureScale >= 1);
    minotaur::resetItemArt();
    _saturation = saturation;
    _lightness = lightness;
    _gameTitle = gameTitle;
    _mm6DataFixes = mm6DataFixes;
    _mm8JuggernautRadius = mm8JuggernautRadius;
    _mm8TrashPerception = mm8TrashPerception && mm8EventSkills; // Without S30 MM8 fails every Perception check.
    _mm8HeartDepartureRewards = mm8HeartDepartureRewards;
    _mm8GuardReload = mm8GuardReload;
    _mm8DragonTopic = mm8DragonTopic;
    _mm8CauriRescue = mm8CauriRescue;
    _mm8DysonRecruitment = mm8DysonRecruitment;
    _mm8EntranceFacing = mm8EntranceFacing;
    _mm8SecretPerception = mm8SecretPerception && mm8EventSkills;
    _mm8BlackmailWererats = mm8BlackmailWererats;
    _mm8GuardCalm = mm8GuardCalm;
    _mm8RavenshoreEvents = mm8RavenshoreEvents;
    _mm8SilverDustCargo = mm8SilverDustCargo;
    _mm8CargoRefusal = mm8CargoRefusal;
    _mm8TempleProphecies = mm8TempleProphecies;
    _mm8TrollHomeClearing = mm8TrollHomeClearing;
    _mm8WyvernHornPrice = mm8WyvernHornPrice;
    _mm8VoltylBorder = mm8VoltylBorder;
    _mm8ScoreBackground = mm8ScoreBackground;
    _worldTextureScale = worldTextureScale;
    _eventsLodReader.open(*dfs, gameTitle, GameResourceRole::TABLES_AND_EVENTS);
    _iconsLodReader.open(*dfs, gameTitle, GameResourceRole::ICONS);
    if (gameTitle == GameTitle::MM8)
        _localizedLodReader.open(*dfs, gameTitle, GameResourceRole::LOCALIZED_MEDIA);
    else
        _localizedLodReader.close();
    _arcomageIcons.close();
    if (gameTitle == GameTitle::MM6) {
        if (const char *root = std::getenv("ENROTH_MM6_ARCOMAGE_MM7_DATA"); root && *root) {
            try {
                NativeFileSystem rootFs{Path(root)};
                LowercaseFileSystem lowerFs(&rootFs);
                _arcomageIcons.open(lowerFs.read("data/icons.lod"));
                if (!_arcomageIcons.exists("layout.pcx") || !_arcomageIcons.exists("sprites.pcx"))
                    throw std::runtime_error("missing inherited Arcomage artwork");
            } catch (const std::exception &e) {
                _arcomageIcons.close();
                MM_WARNING("MM6 Arcomage artwork unavailable: {}", e.what());
            }
        }
    }
    _minotaurIcons.close();
    if (gameTitle == GameTitle::MM6 || gameTitle == GameTitle::MM7) {
        const char *flag = gameTitle == GameTitle::MM6 ? "ENROTH_MM6_MINOTAUR_ICONS" : "ENROTH_MM7_MINOTAUR_ICONS";
        if (const char *path = std::getenv(flag); path && *path) {
            try {
                _minotaurIcons.open(Path(path));
                for (std::string_view stem : {"pc21", "pc22"}) {
                    for (int frame = 1; frame <= 53; ++frame)
                        if (!_minotaurIcons.exists(fmt::format("{}-{:02}", stem, frame)))
                            throw std::runtime_error("missing Minotaur portrait frame");
                    for (std::string_view piece : {"bod", "lhd", "lho", "lhu", "rhb", "rhd", "rhu"})
                        if (!_minotaurIcons.exists(std::string(stem) + std::string(piece)))
                            throw std::runtime_error("missing Minotaur paperdoll piece");
                }
                for (int armor = 84; armor <= 96; ++armor)
                    if (!_minotaurIcons.exists(fmt::format("item{:03}v3", armor)))
                        throw std::runtime_error("missing fitted Minotaur armor");
                if (gameTitle == GameTitle::MM7) {
                    for (int belt = 117; belt <= 121; ++belt)
                        if (!_minotaurIcons.exists(fmt::format("item{}v1", belt)))
                            throw std::runtime_error("missing fitted Minotaur belt");
                    for (int cloak = 122; cloak <= 126; ++cloak)
                        for (char piece : {'a', 'b'})
                            if (!_minotaurIcons.exists(fmt::format("item{}v1{}", cloak, piece)))
                                throw std::runtime_error("missing fitted Minotaur cloak");
                    if (!_minotaurIcons.exists("item126v1c"))
                        throw std::runtime_error("missing fitted Minotaur cloak collar");
                }
            } catch (const std::exception &e) {
                _minotaurIcons.close();
                MM_WARNING("Optional Minotaur appearances unavailable: {}", e.what());
            }
        }
    }
    _bitmapsLodReader.open(dfs->read("data/bitmaps.lod"));
    _spritesLodReader.open(dfs->read("data/sprites.lod"));
    _mm8MonsterPalettes.clear();
    if (gameTitle == GameTitle::MM8 && mm8MonsterPalettes && _eventsLodReader.exists("dsft.bin")) {
        const Blob frameTable = lod::decodeMaybeCompressed(_eventsLodReader.read("dsft.bin"));
        _mm8MonsterPalettes = mm8::monsterPalettes(gameTitle, frameTable.str(), [this](int paletteId) -> std::optional<Palette> {
            std::string name = fmt::format("pal{:03}", paletteId);
            if (!_bitmapsLodReader.exists(name))
                return std::nullopt;
            return lod::decodeImage(_bitmapsLodReader.read(name)).palette;
        });
    }
    _mm8ArenaTorch.reset();
    if (gameTitle == GameTitle::MM8 && mm8ArenaTorches) {
        if (const char *root = std::getenv("ENROTH_MM8_MM7_DATA"); root && *root) {
            try {
                std::unique_ptr<mm8::ArenaTorch> torch = mm8::loadArenaTorch(Path(root));
                if (_bitmapsLodReader.exists(fmt::format("pal{:03}", torch->paletteId)) || _mm8MonsterPalettes.contains(torch->paletteId))
                    throw Exception("MM8 has a palette {} of its own", torch->paletteId);
                _mm8ArenaTorch = std::move(torch);
            } catch (const std::exception &e) {
                MM_WARNING("MM8 Arena torches stay hidden: {}", e.what());
            }
        }
    }
    _masks = {};
    if (gameTitle != GameTitle::MM8)
        from_json(Json::parse(dfs->read("data/resource_mask_table.json").str()), _masks);
    if (gameTitle == GameTitle::MM8) {
        _masks.icons["sprites.pcx"] = ResourceMask{MASK_COLOR, Color(0, 0, 255)};
        _masks.icons["makeme.pcx"] = ResourceMask{MASK_COLOR, Color(0, 255, 255)}; // Clear creation artwork behind the model room.
        _masks.icons["micon1"].mode = MASK_ZERO; // Arrow background is index zero, despite the missing image flag.
        _masks.icons["magnif-b"].mode = MASK_ZERO; // Native UI blits skip index zero despite the missing image flag.
        _masks.icons["pending"] = ResourceMask{MASK_COLOR, Color(0, 252, 252)};
    }
    if (gameTitle == GameTitle::MM6) {
        // The original MM6 top-panel blit skips palette index zero even though
        // these four LOD headers do not set the normal zero-transparency flag.
        for (std::string_view name : {"tap1", "tap2", "tap3", "tap4"})
            _masks.icons[std::string(name)].mode = MASK_ZERO;
    }
    // TODO(captainurist):
    //  on exception:
    //      Error(localization->str(LSTR_MIGHT_AND_MAGIC_VII_IS_HAVING_TROUBLE), localization->str(LSTR_REINSTALL_NECESSARY));
    // but we can't use localization object here cause it's not yet initialized.
}

Blob ResourceManager::eventsData(std::string_view filename) {
    Blob original = lod::decodeMaybeCompressed(_eventsLodReader.read(filename));
    if (_gameTitle == GameTitle::MM6) {
        if (auto patched = mm6::patchedDataFile(_gameTitle, filename, original.str(), _mm6DataFixes))
            return Blob::fromString(std::move(*patched)).withDisplayPath(original.displayPath());
    }
    if (auto patched = mm7::patchedDataFile(_gameTitle, filename, original.str()))
        return Blob::fromString(std::move(*patched)).withDisplayPath(original.displayPath());
    if (auto patched = mm8::patchedQuestDataFile(_gameTitle, filename, original.str(),
                                                _mm8HeartDepartureRewards, _mm8GuardReload, _mm8DragonTopic,
                                                _mm8CauriRescue, _mm8DysonRecruitment, _mm8TrashPerception,
                                                _mm8EntranceFacing, _mm8SecretPerception, _mm8BlackmailWererats,
                                                _mm8GuardCalm, _mm8RavenshoreEvents, _mm8SilverDustCargo,
                                                _mm8CargoRefusal, _mm8TempleProphecies, _mm8TrollHomeClearing,
                                                _mm8WyvernHornPrice))
        return Blob::fromString(std::move(*patched)).withDisplayPath(original.displayPath());
    if (auto patched = mm8::patchedDataFile(_gameTitle, filename, original.str(), _mm8JuggernautRadius, _mm8TrashPerception))
        return Blob::fromString(std::move(*patched)).withDisplayPath(original.displayPath());
    if (auto patched = mm8::repointMonsterFrames(_gameTitle, filename, original.str(), _mm8MonsterPalettes))
        return Blob::fromString(std::move(*patched)).withDisplayPath(original.displayPath());
    return original;
}

RgbaImage ResourceManager::icon(std::string_view filename) {
    return readIcon(_iconsLodReader, filename);
}

Sizei ResourceManager::iconSize(std::string_view filename) {
    return readIconSize(_iconsLodReader, filename);
}

RgbaImage ResourceManager::localizedIcon(std::string_view filename) {
    if (_gameTitle != GameTitle::MM8)
        throw Exception("Localized images require the MM8 media archive");
    return readIcon(_localizedLodReader, filename);
}

Sizei ResourceManager::localizedIconSize(std::string_view filename) {
    if (_gameTitle != GameTitle::MM8)
        throw Exception("Localized images require the MM8 media archive");
    return readIconSize(_localizedLodReader, filename);
}

RgbaImage ResourceManager::readIcon(const GameResourceArchive &archive, std::string_view filename) {
    std::string name = ascii::toLower(filename);
    constexpr std::string_view arcomagePrefix = "mm7-arcomage/";
    if (_gameTitle == GameTitle::MM6 && name.starts_with(arcomagePrefix)) {
        const std::string_view source = std::string_view(name).substr(arcomagePrefix.size());
        if (!_arcomageIcons.isOpen() || (source != "layout.pcx" && source != "sprites.pcx"))
            throw std::runtime_error("MM6 Arcomage requires its configured original MM7 archive");
        RgbaImage result = pcx::decode(lod::decodeMaybeCompressed(_arcomageIcons.read(source)));
        const ResourceMask mask = valueOr(_masks.icons, std::string(source));
        if (mask.mode == MASK_COLOR)
            for (Color &pixel : result.pixels())
                if (pixel == mask.color)
                    pixel = Color();
        return result;
    }
    if (name == arcomage::architectIcon || name == "images/arcomage-magister.png" || name == "images/arcomage-warlord.png")
        return png::decode(dfs->read(name));
    if (name.starts_with(minotaur::fittedIconPrefix)) {
        const RgbaImage source = icon(name.substr(minotaur::fittedIconPrefix.size()));
        const Sizei size = minotaur::fittedPaperdollSize(source.size());
        RgbaImage fitted = RgbaImage::uninitialized(size.w, size.h);
        for (int y = 0; y < size.h; ++y)
            for (int x = 0; x < size.w; ++x)
                fitted[y][x] = source[std::min(source.height() - 1, y * 5 / 4)][std::min(source.width() - 1, x * 5 / 4)];
        return fitted;
    }
    constexpr std::string_view skinPrefix = "mm8-minotaur-skin/";
    if (name.starts_with(skinPrefix)) {
        const size_t separator = name.find('/', skinPrefix.size());
        if (separator == std::string::npos)
            throw std::runtime_error("Invalid Minotaur equipment skin");
        const int variant = std::stoi(name.substr(skinPrefix.size(), separator - skinPrefix.size()));
        RgbaImage source = icon("mm8-minotaur/" + name.substr(separator + 1));
        if (variant < 0 || variant > 65535)
            throw std::runtime_error("Invalid Minotaur equipment skin identity");
        const uint32_t hue = static_cast<uint32_t>(variant) * 2654435761u;
        const Color tint(75 + (hue & 255) * 155 / 255, 75 + ((hue >> 8) & 255) * 155 / 255,
                         75 + ((hue >> 16) & 255) * 155 / 255);
        for (Color &pixel : source.pixels()) {
            if (!pixel.a)
                continue;
            const int light = (54 * pixel.r + 183 * pixel.g + 19 * pixel.b) / 256;
            const int blend = 40 + (hue >> 24) % 20;
            pixel.r = std::clamp((pixel.r * (100 - blend) + light * tint.r * blend / 160) / 100, 0, 255);
            pixel.g = std::clamp((pixel.g * (100 - blend) + light * tint.g * blend / 160) / 100, 0, 255);
            pixel.b = std::clamp((pixel.b * (100 - blend) + light * tint.b * blend / 160) / 100, 0, 255);
        }
        return source;
    }
    constexpr std::string_view nativeOffhandPrefix = "minotaur-offhand/";
    if (name.starts_with(nativeOffhandPrefix)) {
        RgbaImage source = icon(name.substr(nativeOffhandPrefix.size()));
        RgbaImage rotated = RgbaImage::uninitialized(source.height(), source.width());
        for (int y = 0; y < source.height(); ++y)
            for (int x = 0; x < source.width(); ++x)
                rotated[source.width() - 1 - x][y] = source[y][x];
        return rotated;
    }
    constexpr std::string_view offhandPrefix = "mm7-minotaur-offhand/";
    if (_gameTitle == GameTitle::MM7 && name.starts_with(offhandPrefix)) {
        RgbaImage source = icon(std::string_view(name).substr(offhandPrefix.size()));
        RgbaImage rotated = RgbaImage::uninitialized(source.height(), source.width());
        for (int y = 0; y < source.height(); ++y)
            for (int x = 0; x < source.width(); ++x)
                rotated[source.width() - 1 - x][y] = source[y][x];
        return rotated;
    }
    if (name.starts_with("mm8-minotaur/")) {
        const std::string_view source = std::string_view(name).substr(13);
        if (!_minotaurIcons.isOpen() || !_minotaurIcons.exists(source))
            throw std::runtime_error("Minotaur appearance requires its configured vanilla MM8 archive");
        LodImage image = lod::decodeImage(_minotaurIcons.read(source));
        image.palette.colors[0] = Color();
        RgbaImage result = makeRgbaImage(image.image, image.palette);
        if (source.starts_with("pc21-") || source.starts_with("pc22-"))
            result = frameMinotaurPortrait(std::move(result), _iconsLodReader, _gameTitle);
        return result;
    }
    if (!archive.exists(name)) {
        MM_ERROR("Trying to load non-existent LOD entry '{}'.", archive.displayPath(name));
        return {};
    }

    ResourceMask mask = valueOr(_masks.icons, name);
    if (name.ends_with(".pcx")) {
        RgbaImage result = pcx::decode(lod::decodeMaybeCompressed(archive.read(name)));
        if (mask.mode == MASK_COLOR)
            for (Color &pixel : result.pixels())
                if (pixel == mask.color)
                    pixel = Color();
        return result;
    }

    Blob data = archive.read(name);
    LodImage image = lod::decodeImage(data);
    if (_mm8ScoreBackground)
        mm8::fixScoreBackground(_gameTitle, name, data.str(), &image.image);
    if (_gameTitle == GameTitle::MM8 && name == "micon2")
        image.palette.colors[255] = Color(); // Crosshair clear area. Preserve its distinct black outline at index2.
    if (_gameTitle == GameTitle::MM6 && mask.mode == MASK_DEFAULT && isMM6IconBackground(image.palette.colors[0]))
        mask.mode = MASK_ZERO; // Hands, buttons, tabs and class icons have no transparency flag but a cyan background.
    return makeRgbaImage(image.image, maskedPalette(image, mask));
}

Sizei ResourceManager::readIconSize(const GameResourceArchive &archive, std::string_view filename) {
    std::string name = ascii::toLower(filename);
    if (name.starts_with(minotaur::fittedIconPrefix))
        return minotaur::fittedPaperdollSize(iconSize(name.substr(minotaur::fittedIconPrefix.size())));
    constexpr std::string_view arcomagePrefix = "mm7-arcomage/";
    if (_gameTitle == GameTitle::MM6 && name.starts_with(arcomagePrefix)) {
        const std::string_view source = std::string_view(name).substr(arcomagePrefix.size());
        if (!_arcomageIcons.isOpen() || (source != "layout.pcx" && source != "sprites.pcx"))
            throw std::runtime_error("MM6 Arcomage requires its configured original MM7 archive");
        return pcx::decodeSize(lod::decodeMaybeCompressed(_arcomageIcons.read(source)));
    }
    if (name == arcomage::architectIcon || name == "images/arcomage-magister.png" || name == "images/arcomage-warlord.png")
        return png::decodeSize(dfs->read(name));
    constexpr std::string_view skinPrefix = "mm8-minotaur-skin/";
    if (name.starts_with(skinPrefix)) {
        const size_t separator = name.find('/', skinPrefix.size());
        if (separator == std::string::npos)
            throw std::runtime_error("Invalid Minotaur equipment skin");
        return iconSize("mm8-minotaur/" + name.substr(separator + 1));
    }
    constexpr std::string_view nativeOffhandPrefix = "minotaur-offhand/";
    if (name.starts_with(nativeOffhandPrefix)) {
        const Sizei size = iconSize(name.substr(nativeOffhandPrefix.size()));
        return {size.h, size.w};
    }
    constexpr std::string_view offhandPrefix = "mm7-minotaur-offhand/";
    if (_gameTitle == GameTitle::MM7 && name.starts_with(offhandPrefix)) {
        const Sizei size = iconSize(std::string_view(name).substr(offhandPrefix.size()));
        return {size.h, size.w};
    }
    if (name.starts_with("mm8-minotaur/")) {
        const std::string_view source = std::string_view(name).substr(13);
        if (!_minotaurIcons.isOpen() || !_minotaurIcons.exists(source))
            throw std::runtime_error("Minotaur appearance requires its configured vanilla MM8 archive");
        return lod::decodeImageSize(_minotaurIcons.read(source));
    }
    if (!archive.exists(name)) {
        MM_ERROR("Trying to load non-existent LOD entry '{}'.", archive.displayPath(name));
        return {};
    }

    if (name.ends_with(".pcx"))
        return pcx::decodeSize(lod::decodeMaybeCompressed(archive.read(name)));
    return lod::decodeImageSize(archive.read(name));
}

RgbaImage ResourceManager::bitmap(std::string_view filename) {
    std::string name = ascii::toLower(filename);
    if (name == mm8::necromancersGuildSlitBitmap || name == mm8::necromancersGuildFurnitureBitmap)
        return embeddedBitmap(name);

    LodImage image = rawBitmap(filename);
    if (!image.image)
        return {};

    ResourceMask mask = valueOr(_masks.bitmaps, name);
    if (_gameTitle == GameTitle::MM8 && mask.mode == MASK_DEFAULT && isMM8ShoreKey(image.palette.colors[0]))
        mask.mode = MASK_ZERO;
    Palette palette = maskedPalette(image, mask);
    desaturate(palette.colors);
    if (std::ranges::all_of(palette.colors, _1 != 0, &Color::a))
        return makeRgbaImage(image.image, palette);

    // Bitmaps are drawn with bilinear filtering, so transparent pixels take the color of their opaque neighbors
    // to keep the filter from bleeding the mask color into the edges.
    RgbaImage result = RgbaImage::uninitialized(image.image.width(), image.image.height());
    for (size_t y = 0; y < image.image.height(); y++) {
        for (size_t x = 0; x < image.image.width(); x++) {
            uint8_t pal = image.image[y][x];
            if (palette.colors[pal].a == 0) {
                result[y][x] = processTransparentPixel(image.image, palette, x, y);
            } else {
                result[y][x] = palette.colors[pal];
            }
        }
    }
    return result;
}

Sizei ResourceManager::bitmapSize(std::string_view filename) {
    std::string name = ascii::toLower(filename);
    if (name == mm8::necromancersGuildSlitBitmap || name == mm8::necromancersGuildFurnitureBitmap) {
        const Sizei size = png::decodeSize(dfs->read(name));
        return {size.w * _worldTextureScale, size.h * _worldTextureScale};
    }
    if (!_bitmapsLodReader.exists(name)) {
        MM_ERROR("Trying to load non-existent LOD entry '{}'.", _bitmapsLodReader.displayPath(name));
        return {};
    }
    return lod::decodeImageSize(_bitmapsLodReader.read(name));
}

RgbaImage ResourceManager::generated(std::string_view filename) {
    _tileGenerator->ensureTile(filename);
    RgbaImage result = png::decode(ufs->read(filename));
    desaturate(result.pixels());
    return result;
}

Sizei ResourceManager::generatedSize() const {
    return _tileGenerator->tileSize();
}

void ResourceManager::addGeneratedTiles(TileTable *table) {
    _tileGenerator->fillTable(table);
}

LodImage ResourceManager::rawIcon(std::string_view filename) {
    std::string name = ascii::toLower(filename);
    if (!_iconsLodReader.exists(name)) {
        MM_ERROR("Trying to load non-existent LOD entry '{}'.", _iconsLodReader.displayPath(name));
        return {};
    }
    return lod::decodeImage(_iconsLodReader.read(name));
}

LodImage ResourceManager::rawBitmap(std::string_view filename) {
    std::string name = ascii::toLower(filename);
    if (!_bitmapsLodReader.exists(name)) {
        MM_ERROR("Trying to load non-existent LOD entry '{}'.", _bitmapsLodReader.displayPath(name));
        return {};
    }
    Blob data = _bitmapsLodReader.read(name);
    LodImage result = lod::decodeImage(data);
    if (_mm8VoltylBorder)
        mm8::fixVoltylBorder(_gameTitle, name, data.str(), &result.image);
    return result;
}

LodFont ResourceManager::font(std::string_view filename) {
    return lod::decodeFont(lod::decodeMaybeCompressed(_iconsLodReader.read(filename)));
}

Palette ResourceManager::palette(int paletteId) {
    Palette result;
    if (const Palette *recoloured = valuePtr(_mm8MonsterPalettes, paletteId)) {
        result = *recoloured;
    } else if (_mm8ArenaTorch && paletteId == _mm8ArenaTorch->paletteId) {
        result = _mm8ArenaTorch->palette;
    } else {
        std::string name = fmt::format("pal{:03}", paletteId);
        if (!_bitmapsLodReader.exists(name))
            return grayscalePalette();
        result = lod::decodeImage(_bitmapsLodReader.read(name)).palette;
    }
    desaturate(result.colors);
    return result;
}

void ResourceManager::addMM8ArenaTorch(DecorationTable *decorations, SpriteFrameTable *frames) const {
    if (_mm8ArenaTorch)
        mm8::addArenaTorch(*_mm8ArenaTorch, decorations, frames);
}

const LodReader &ResourceManager::spriteArchive(std::string *name) const {
    *name = ascii::toLower(*name);
    if (_mm8ArenaTorch && name->starts_with(mm8::arenaTorchSpritePrefix)) {
        name->erase(0, mm8::arenaTorchSpritePrefix.size());
        return _mm8ArenaTorch->sprites;
    }
    return _spritesLodReader;
}

RgbaImage ResourceManager::sprite(std::string_view filename) {
    std::string name(filename);
    const LodReader &archive = spriteArchive(&name);
    if (!archive.exists(name)) {
        MM_ERROR("Trying to load non-existent LOD entry '{}'.", archive.displayPath(name));
        return {};
    }

    LodSprite sprite = lod::decodeSprite(archive.read(name));
    RgbaImage result = RgbaImage::uninitialized(sprite.image.width(), sprite.image.height());
    auto srcPixels = sprite.image.pixels();
    auto dstPixels = result.pixels();
    for (size_t i = 0, size = srcPixels.size(); i < size; i++)
        dstPixels[i] = Color(srcPixels[i], 0, 0, srcPixels[i] == 0 ? 0 : 255);
    return result;
}

GrayscaleImage ResourceManager::spriteIndices(std::string_view filename) {
    std::string name(filename);
    const LodReader &archive = spriteArchive(&name);
    if (!archive.exists(name))
        return {};
    return lod::decodeSprite(archive.read(name)).image;
}

Sizei ResourceManager::spriteSize(std::string_view filename) {
    std::string name(filename);
    const LodReader &archive = spriteArchive(&name);
    if (!archive.exists(name)) {
        MM_ERROR("Trying to load non-existent LOD entry '{}'.", archive.displayPath(name));
        return {};
    }
    return lod::decodeSpriteSize(archive.read(name));
}

bool ResourceManager::hasSprite(std::string_view filename) {
    std::string name(filename);
    return spriteArchive(&name).exists(name);
}

void ResourceManager::desaturate(std::span<Color> colors) const {
    if (fuzzyEquals(_saturation, 1.0f) && fuzzyEquals(_lightness, 1.0f))
        return;

    for (Color &color : colors)
        color = color.toHsvColorf().adjusted(0, _saturation, _lightness).toColor();
}

RgbaImage ResourceManager::embeddedBitmap(std::string_view path) const {
    const RgbaImage source = png::decode(dfs->read(path));
    RgbaImage result = RgbaImage::uninitialized(source.width() * _worldTextureScale, source.height() * _worldTextureScale);
    for (int y = 0; y < result.height(); ++y)
        for (int x = 0; x < result.width(); ++x)
            result[y][x] = source[y / _worldTextureScale][x / _worldTextureScale];
    desaturate(result.pixels());
    return result;
}
