#include "Engine/AssetsManager.h"

#include <algorithm>
#include <cassert>
#include <cstdlib>
#include <memory>
#include <string>
#include <utility>

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/MM6/MM6SpriteArt.h"
#include "Engine/Graphics/ImageLoader.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/MM8AppearanceGraphics.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/Mods/MM8PrivateMods.h"
#include "Engine/Resources/ResourceManager.h"

#include "Library/Logger/Logger.h"

#include "GUI/GUIFont.h"

#include "Utility/String/Ascii.h"
#include "Utility/Exception.h"

AssetsManager *assets = new AssetsManager();

static void ReloadFonts() {
    if (assets->pFontBookOnlyShadow)
        assets->pFontBookOnlyShadow->CreateFontTex();
    if (assets->pFontBookLloyds)
        assets->pFontBookLloyds->CreateFontTex();
    if (assets->pFontArrus)
        assets->pFontArrus->CreateFontTex();
    if (assets->pFontLucida)
        assets->pFontLucida->CreateFontTex();
    if (assets->pFontBookTitle)
        assets->pFontBookTitle->CreateFontTex();
    if (assets->pFontBookCalendar)
        assets->pFontBookCalendar->CreateFontTex();
    if (assets->pFontCreate)
        assets->pFontCreate->CreateFontTex();
    if (assets->pFontCChar)
        assets->pFontCChar->CreateFontTex();
    if (assets->pFontComic)
        assets->pFontComic->CreateFontTex();
    if (assets->pFontSmallnum)
        assets->pFontSmallnum->CreateFontTex();
}

AssetsManager::AssetsManager() = default;
AssetsManager::~AssetsManager() = default;

void AssetsManager::releaseAllTextures() {
    MM_TRACE("Render - Releasing Textures.");
    // clears any textures from gpu
    for (auto *cache : {&images, &localizedImages, &bitmaps, &sprites})
        for (const auto &[name, image] : *cache)
            image->releaseRenderId();
    for (const auto &[name, image] : mm6SelectionFrames)
        image->releaseRenderId();
    if (mm6ParticleDot)
        mm6ParticleDot->releaseRenderId();
    if (customPortraits)
        customPortraits->releaseRenderIds();
    releaseMM8AppearanceTextures();
    releaseOptionalMM8PortraitTextures();

    ReloadFonts();
}

void AssetsManager::releaseImage(GraphicsImage *image) {
    for (auto it = mm6SelectionFrames.begin(); it != mm6SelectionFrames.end(); ++it)
        if (it->second.get() == image) {
            mm6SelectionFrames.erase(it);
            return;
        }
    for (auto *cache : {&images, &localizedImages, &bitmaps, &sprites}) {
        auto pos = cache->find(image->name());
        if (pos != cache->end() && pos->second.get() == image) {
            cache->erase(pos);
            return;
        }
    }

    assert(false && "Image is not in the cache");
}

GraphicsImage *AssetsManager::getIcon(std::string_view name) {
    std::string filename = ascii::toLower(name);

    auto i = images.find(filename);
    if (i == images.end())
        i = images.emplace(filename, GraphicsImage::Create(std::make_unique<Icon_LOD_Loader>(engine->resources(), filename))).first;

    return i->second.get();
}

GraphicsImage *AssetsManager::getLocalizedIcon(std::string_view name) {
    std::string filename = ascii::toLower(name);
    auto entry = localizedImages.find(filename);
    if (entry == localizedImages.end())
        entry = localizedImages.emplace(filename, GraphicsImage::Create(
            std::make_unique<LocalizedIcon_LOD_Loader>(engine->resources(), filename))).first;
    return entry->second.get();
}

class MM8PaperdollIconLoader : public ImageLoader {
 public:
    MM8PaperdollIconLoader(ResourceManager *resources, std::string name, std::string source, bool rotate, bool thumbnail)
        : ImageLoader(resources, name), _source(std::move(source)), _rotate(rotate), _thumbnail(thumbnail) {}

    Sizei loadSize() override {
        Sizei size = resources()->iconSize(_source);
        if (_rotate)
            std::swap(size.w, size.h);
        if (_thumbnail && (size.w > 32 || size.h > 32)) {
            const int extent = std::max(size.w, size.h);
            size = {std::max(1, size.w * 32 / extent), std::max(1, size.h * 32 / extent)};
        }
        return size;
    }

    RgbaImage loadRgba() override {
        RgbaImage source = resources()->icon(_source);
        if (!source)
            throw Exception("MM8 paperdoll is missing image '{}'", _source);
        if (_rotate) {
            RgbaImage rotated = RgbaImage::uninitialized(source.height(), source.width());
            for (int y = 0; y < source.height(); ++y)
                for (int x = 0; x < source.width(); ++x)
                    rotated[source.width() - 1 - x][y] = source[y][x];
            source = std::move(rotated);
        }
        const Sizei size = loadSize();
        if (size != source.size()) {
            RgbaImage scaled = RgbaImage::uninitialized(size.w, size.h);
            for (int y = 0; y < size.h; ++y)
                for (int x = 0; x < size.w; ++x)
                    scaled[y][x] = source[y * source.height() / size.h][x * source.width() / size.w];
            return scaled;
        }
        return source;
    }

 private:
    std::string _source;
    bool _rotate;
    bool _thumbnail;
};

GraphicsImage *AssetsManager::getMM8PaperdollIcon(std::string_view name, bool rotate, bool thumbnail) {
    if (!engine || engine->gameTitle() != GameTitle::MM8)
        throw Exception("Native MM8 paperdoll images require MM8");
    const std::string source = ascii::toLower(name);
    const std::string key = fmt::format("mm8-paperdoll/{}/{}/{}", rotate, thumbnail, source);
    auto entry = images.find(key);
    if (entry == images.end())
        entry = images.emplace(key, GraphicsImage::Create(std::make_unique<MM8PaperdollIconLoader>(
            engine->resources(), key, source, rotate, thumbnail))).first;
    return entry->second.get();
}

GraphicsImage *AssetsManager::getMM6SelectionFrame() {
    return getMM6SelectionFrame(Duration());
}

GraphicsImage *AssetsManager::getMM6SelectionFrame(Duration elapsed) {
    if (engine->gameTitle() != GameTitle::MM6)
        return nullptr;
    const int frameId = pSpriteFrameTable->FastFindSprite("aframe1");
    if (frameId <= 0)
        return nullptr;
    const SpriteFrame *frame = pSpriteFrameTable->GetFrame(frameId, elapsed);
    const std::string name = ascii::toLower(frame->textureName);
    if (auto it = mm6SelectionFrames.find(name); it != mm6SelectionFrames.end())
        return it->second.get();

    RgbaImage image = engine->resources()->sprite(name);
    if (!image)
        return nullptr;
    // Sprite decoding keeps palette indices in red for billboards; 2D HUD art needs colors.
    const Palette palette = engine->resources()->palette(frame->paletteId);
    for (Color &pixel : image.pixels()) {
        if (pixel.a)
            pixel = palette.colors[pixel.r];
    }
    return mm6SelectionFrames.emplace(name, GraphicsImage::Create(std::move(image))).first->second.get();
}

GraphicsImage *AssetsManager::getMM6ParticleDot() {
    if (!mm6ParticleDot)
        mm6ParticleDot = GraphicsImage::Create(RgbaImage::solid(Color(255, 255, 255), 2, 2));
    return mm6ParticleDot.get();
}

GraphicsImage *AssetsManager::getCustomPortrait(int partySlot, PortraitId portrait, Condition condition) {
    if (!engine || engine->gameTitle() != GameTitle::MM7)
        return nullptr;
    if (partySlot < 0 || partySlot >= 4)
        return nullptr;

    if (!customPortraitsLoaded) {
        customPortraitsLoaded = true;
        const char *directory = std::getenv("ENROTH_MM7_MOD_DIR");
        if (directory && *directory) {
            customPortraits = std::make_unique<mm7::mods::PrivatePortraits>();
            customPortraits->load(Path(directory));
        }
    }
    return customPortraits ? customPortraits->get(partySlot, portrait, condition) : nullptr;
}

int AssetsManager::customPortraitCount() const {
    return customPortraits ? customPortraits->loadedSlotCount() : 0;
}

GraphicsImage *AssetsManager::getDragoonClassIcon() {
    if (!engine || !mm7::mods::dragoonClassEnabled(engine->gameTitle()))
        return nullptr;
    if (!dragoonClassIconLoaded) {
        dragoonClassIconLoaded = true;
        const char *directory = std::getenv("ENROTH_MM7_MOD_DIR");
        if (directory && *directory)
            dragoonClassIcon = mm7::mods::loadDragoonClassIcon(Path(directory));
    }
    return dragoonClassIcon.get();
}

GraphicsImage *AssetsManager::getImage_Buff(std::string_view name) {
    std::string filename = ascii::toLower(name);

    auto i = images.find(filename);
    if (i == images.end())
        i = images.emplace(filename, GraphicsImage::Create(std::make_unique<Buff_LOD_Loader>(engine->resources(), filename))).first;

    return i->second.get();
}

GraphicsImage *AssetsManager::getBitmap(std::string_view name, bool generated) {
    std::string filename = ascii::toLower(name);

    auto i = bitmaps.find(filename);
    if (i == bitmaps.end()) {
        std::unique_ptr<ImageLoader> loader;
        if (generated) {
            loader = std::make_unique<Bitmaps_GEN_Loader>(engine->resources(), filename);
        } else {
            loader = std::make_unique<Bitmaps_LOD_Loader>(engine->resources(), filename);
        }
        i = bitmaps.emplace(filename, GraphicsImage::Create(std::move(loader))).first;
    }

    return i->second.get();
}

GraphicsImage *AssetsManager::getSprite(std::string_view name) {
    std::string filename = ascii::toLower(name);
    if (engine->gameTitle() == GameTitle::MM6 && !engine->resources()->hasSprite(filename)) {
        std::string fallback = mm6::fallbackSpriteName(engine->gameTitle(), filename);
        if (!fallback.empty() && engine->resources()->hasSprite(fallback))
            filename = std::move(fallback);
    }


    auto i = sprites.find(filename);
    if (i == sprites.end()) {
        auto loader = std::make_unique<Sprites_LOD_Loader>(engine->resources(), filename);
        // Sprite decoding is title-neutral: index 0 is transparent and the palette is applied in the billboard shader.
        bool compact = engine->config->graphics.CompactSprites.value();
        auto image = compact ? GraphicsImage::CreateIndexed(std::move(loader)) : GraphicsImage::Create(std::move(loader));
        if (!image->size())
            return nullptr;
        i = sprites.emplace(filename, std::move(image)).first;
    }

    return i->second.get();
}

void AssetsManager::releaseSprites() {
    sprites.clear();
}
