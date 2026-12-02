#include "MM8AppearanceGraphics.h"

#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Image.h"
#include "Engine/MM8/MM8AppearanceRaster.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/ItemEnumFunctions.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Tables/ItemTable.h"

#include "Utility/Exception.h"

namespace {

struct FrameKey {
    uint64_t generation = 0;
    int face = 0;
    std::optional<mm8::AppearanceSelection> appearance;
    bool jewelry = false;
    std::vector<mm8::AppearanceEquippedItem> equipment;
    bool operator==(const FrameKey &) const = default;
};

struct BodyFrame {
    mm8::AppearanceScene scene;
    mm8::AppearanceRaster raster;
    std::vector<std::unique_ptr<GraphicsImage>> images;
    std::vector<RgbaImageView> imageViews;
    MM8AppearanceGraphicsFrame view;

    BodyFrame(mm8::AppearanceScene selected, mm8::AppearanceRaster projected, uint64_t revision)
        : scene(std::move(selected)), raster(std::move(projected)) {
        for (auto &pixels : raster.images) {
            images.push_back(GraphicsImage::Create(std::move(pixels)));
            imageViews.push_back(images.back()->rgba());
        }
        for (const auto &layer : raster.layers)
            view.layers.push_back({images.at(layer.imageIndex).get(), layer.position, layer.inventoryIndex});
        const auto &poses = scene.catalog.requirements(scene.selection.model).poses;
        view.supportsJewelry = std::ranges::find(poses, "jewelry-background") != poses.end();
        view.revision = revision;
    }
};

struct GraphicsState {
    uint64_t generation = 0;
    uint64_t revision = 0;
    std::optional<FrameKey> stamp;
    bool valid = false;
    std::unique_ptr<BodyFrame> body;
    std::optional<mm8::AppearanceCatalog> portraitProvider;
    std::map<const Color *, std::unique_ptr<GraphicsImage>, std::less<>> portraits;
};

GraphicsState state;

uint64_t resourceGeneration() {
    return engine && engine->_mm8SessionResources ? engine->_mm8SessionResources->generation() : 0;
}

void syncGeneration(uint64_t generation) {
    if (state.generation == generation)
        return;
    state.valid = false;
    state.stamp.reset();
    state.body.reset();
    state.portraits.clear();
    state.portraitProvider.reset();
    state.generation = generation;
}

FrameKey keyFor(const Character &character, bool jewelry) {
    FrameKey result{resourceGeneration(), character.uCurrentFace, character.mm8Appearance, jewelry, {}};
    for (ItemSlot slot : allItemSlots())
        if (auto entry = character.inventory.entry(slot))
            result.equipment.push_back({slot, std::to_underlying(entry->itemId), entry.index(), entry->type()});
    return result;
}

const mm8::AppearanceCatalog &selectedCatalog() {
    if (!engine || engine->gameTitle() != GameTitle::MM8 || !engine->_mm8SessionResources ||
        !engine->_mm8SessionResources->view().appearances)
        throw Exception("Required MM8 appearance graphics provider is unavailable");
    return *engine->_mm8SessionResources->view().appearances;
}

const mm8::AppearanceDefinition &selectedDefinition(const Character &character, const mm8::AppearanceCatalog &catalog) {
    const auto *definition = catalog.resolve({character.uCurrentFace, character.mm8Appearance->appearance});
    if (!definition || definition->model != character.mm8Appearance->model)
        throw Exception("Required MM8 appearance graphics model version is incompatible");
    return *definition;
}

} // namespace

const MM8AppearanceGraphicsFrame *prepareMM8AppearancePaperdoll(const Character &character, bool jewelry) {
    if (!engine || engine->gameTitle() != GameTitle::MM8)
        throw Exception("MM8 appearance paperdoll preparation requires MM8");
    const FrameKey key = keyFor(character, jewelry);
    syncGeneration(key.generation);
    if (state.valid && state.stamp == key)
        return state.body ? &state.body->view : nullptr;
    state.valid = false;
    if (!character.mm8Appearance) {
        state.body.reset();
        state.stamp = key;
        state.valid = true;
        return nullptr;
    }
    const auto &catalog = selectedCatalog();
    (void)selectedDefinition(character, catalog);
    auto scene = mm8::makeAppearanceScene(catalog, {key.face, key.appearance->appearance},
        key.appearance->model, key.equipment, jewelry);
    auto raster = mm8::rasterizeAppearanceScene(scene, [](int nativeItem) -> RgbaImageView {
        const auto id = static_cast<ItemId>(nativeItem);
        if (!pItemTable->items.indices().contains(id) || pItemTable->items[id].iconName.empty())
            throw Exception("MM8 appearance thumbnail has no selected inventory icon");
        return assets->getMM8PaperdollIcon(pItemTable->items[id].iconName, false)->rgba();
    });
    auto candidate = std::make_unique<BodyFrame>(std::move(scene), std::move(raster), state.revision + 1);
    state.body = std::move(candidate);
    state.revision++;
    state.stamp = key;
    state.valid = true;
    return &state.body->view;
}

std::optional<int> queryMM8AppearancePaperdoll(const Character &character, bool jewelry, Pointi relativePoint) {
    if (!state.valid || !state.stamp || *state.stamp != keyFor(character, jewelry))
        return -1;
    if (!character.mm8Appearance)
        return std::nullopt;
    if (!state.body)
        return -1;
    return mm8::appearanceRasterItemAt(state.body->raster.layers, state.body->imageViews, relativePoint);
}

GraphicsImage *registeredMM8Portrait(const Character &character, int frameIndex) {
    syncGeneration(resourceGeneration());
    if (!character.mm8Appearance)
        return nullptr;
    if (frameIndex < 0 || frameIndex >= 56)
        throw Exception("MM8 appearance portrait requires a native frame slot");
    const auto &catalog = selectedCatalog();
    const auto &definition = selectedDefinition(character, catalog);
    const auto &pixels = catalog.image(definition.portraits[frameIndex]);
    const auto key = pixels.pixels().data();
    auto found = state.portraits.find(key);
    if (found == state.portraits.end()) {
        state.portraitProvider = catalog;
        found = state.portraits.emplace(key, GraphicsImage::Create(RgbaImage::copy(pixels.pixels().data(), pixels.size()))).first;
    }
    return found->second.get();
}

void releaseMM8AppearanceTextures() {
    if (state.body)
        for (const auto &image : state.body->images)
            image->releaseRenderId();
    for (const auto &[pixels, image] : state.portraits)
        image->releaseRenderId();
}

void resetMM8AppearanceGraphics() {
    state.valid = false;
    state.stamp.reset();
    state.body.reset();
    state.portraits.clear();
    state.portraitProvider.reset();
    state.generation = 0;
}
