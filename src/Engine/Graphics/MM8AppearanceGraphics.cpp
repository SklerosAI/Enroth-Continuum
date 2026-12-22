#include "MM8AppearanceGraphics.h"

#include <algorithm>
#include <cassert>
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
#include "Engine/MM8/MM8SessionCompatibility.h"
#include "Engine/Party.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/ItemEnumFunctions.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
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
    std::optional<mm8::AppearanceCatalog> imageProvider;
    std::map<const Color *, std::unique_ptr<GraphicsImage>, std::less<>> appearanceImages;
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
    state.appearanceImages.clear();
    state.imageProvider.reset();
    state.generation = generation;
}

std::vector<mm8::AppearanceEquippedItem> equippedItems(const CharacterInventory &inventory,
    const MM8InventoryContext *definitions = nullptr) {
    std::vector<mm8::AppearanceEquippedItem> result;
    for (ItemSlot slot : allItemSlots())
        if (auto entry = inventory.entry(slot))
            result.push_back({slot, std::to_underlying(entry->itemId), entry.index(),
                definitions ? definitions->definition(entry->itemId).fields.type : entry->type()});
    return result;
}

FrameKey keyFor(const Character &character, bool jewelry) {
    return {resourceGeneration(), character.uCurrentFace, character.mm8DisplayedAppearance(), jewelry, equippedItems(character.inventory)};
}

RgbaImageView inventoryIcon(int nativeItem) {
    const auto id = static_cast<ItemId>(nativeItem);
    if (!pItemTable->items.indices().contains(id) || pItemTable->items[id].iconName.empty())
        throw Exception("MM8 appearance thumbnail has no selected inventory icon");
    return assets->getMM8PaperdollIcon(pItemTable->items[id].iconName, false)->rgba();
}

const mm8::AppearanceCatalog &selectedCatalog() {
    if (!engine || engine->gameTitle() != GameTitle::MM8 || !engine->_mm8SessionResources ||
        !engine->_mm8SessionResources->view().appearances)
        throw Exception("Required MM8 appearance graphics provider is unavailable");
    return *engine->_mm8SessionResources->view().appearances;
}

const mm8::AppearanceDefinition &selectedDefinition(const Character &character, const mm8::AppearanceCatalog &catalog) {
    const auto appearance = character.mm8DisplayedAppearance();
    assert(appearance);
    const auto *definition = catalog.resolve({character.uCurrentFace, appearance->appearance});
    if (!definition || definition->model != appearance->model)
        throw Exception("Required MM8 appearance graphics model version is incompatible");
    return *definition;
}

void validateEquipment(const Character &character, const CharacterInventory &inventory, const MM8SessionResources &resources) {
    if (!resources.appearances)
        throw Exception("Required MM8 appearance equipment provider is unavailable");
    const auto &catalog = *resources.appearances;
    (void)selectedDefinition(character, catalog);
    const auto appearance = character.mm8DisplayedAppearance();
    const auto equipment = equippedItems(inventory, &resources.inventory);
    for (const auto &item : equipment)
        if (!pItemTable->items.indices().contains(static_cast<ItemId>(item.nativeItem)) ||
            pItemTable->items[static_cast<ItemId>(item.nativeItem)].type != item.type)
            throw Exception("MM8 appearance equipment differs from the selected native item meanings");
    for (bool jewelry : {false, true}) {
        auto scene = mm8::makeAppearanceScene(catalog, {character.uCurrentFace, appearance->appearance},
            appearance->model, equipment, jewelry);
        (void)mm8::rasterizeAppearanceScene(scene, inventoryIcon);
    }
}

GraphicsImage *selectedImage(const mm8::AppearanceCatalog &catalog, const mm8::AppearanceImageBinding &binding) {
    const auto &pixels = catalog.image(binding);
    const auto key = pixels.pixels().data();
    auto found = state.appearanceImages.find(key);
    if (found == state.appearanceImages.end()) {
        state.imageProvider = catalog;
        found = state.appearanceImages.emplace(key, GraphicsImage::Create(RgbaImage::copy(pixels.pixels().data(), pixels.size()))).first;
    }
    return found->second.get();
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
    if (!key.appearance) {
        state.body.reset();
        state.stamp = key;
        state.valid = true;
        return nullptr;
    }
    const auto &catalog = selectedCatalog();
    (void)selectedDefinition(character, catalog);
    auto scene = mm8::makeAppearanceScene(catalog, {key.face, key.appearance->appearance},
        key.appearance->model, key.equipment, jewelry);
    auto raster = mm8::rasterizeAppearanceScene(scene, inventoryIcon);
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
    if (!character.mm8DisplayedAppearance())
        return std::nullopt;
    if (!state.body)
        return -1;
    return mm8::appearanceRasterItemAt(state.body->raster.layers, state.body->imageViews, relativePoint);
}

GraphicsImage *registeredMM8Portrait(const Character &character, int frameIndex) {
    syncGeneration(resourceGeneration());
    if (!character.mm8DisplayedAppearance())
        return nullptr;
    if (frameIndex < 0 || frameIndex >= 56)
        throw Exception("MM8 appearance portrait requires a native frame slot");
    const auto &catalog = selectedCatalog();
    const auto &definition = selectedDefinition(character, catalog);
    return selectedImage(catalog, definition.portraits[frameIndex]);
}

GraphicsImage *registeredMM8InnBust(const Character &character) {
    syncGeneration(resourceGeneration());
    if (!character.mm8DisplayedAppearance())
        return nullptr;
    const auto &catalog = selectedCatalog();
    return selectedImage(catalog, selectedDefinition(character, catalog).innBust);
}

void validateMM8AppearanceEquipment(const Character &character, const CharacterInventory &inventory) {
    if (!character.mm8DisplayedAppearance())
        return;
    (void)selectedCatalog();
    validateEquipment(character, inventory, engine->_mm8SessionResources->view());
}

void validateMM8AppearanceParty(const Party &party, const MM8SessionResources &resources) {
    for (const auto &character : party.pCharacters.roster()) {
        if (!character.mm8Appearance)
            continue;
        try {
            if (!engine || engine->gameTitle() != GameTitle::MM8 || !engine->_mm8SessionResources || !pItemTable ||
                party.pCharacters.gameTitle() != GameTitle::MM8 ||
                resources.appearances != engine->_mm8SessionResources->view().appearances)
                throw Exception("MM8 appearance admission requires the selected live resource provider");
            validateEquipment(character, character.inventory, resources);
        } catch (const Exception &error) {
            throw mm8::SessionCompatibilityError("MM8 retained appearance cannot be rendered: {}", error.what());
        }
    }
}

ItemSlot registeredMM8RingSlotAt(const Character &character, const Item &heldRing, Pointi relativePoint) {
    const auto appearance = character.mm8DisplayedAppearance();
    if (!appearance || heldRing.type() != ITEM_TYPE_RING)
        return ITEM_SLOT_INVALID;
    const auto owner = queryMM8AppearancePaperdoll(character, true, relativePoint);
    if (!owner)
        return ITEM_SLOT_INVALID;
    if (auto entry = character.inventory.entry(*owner); entry && entry.slot() >= ITEM_SLOT_RING1)
        return entry.slot();
    // A missing/stale displayed frame cannot authorize a new target, even if a proposed recipe would fit there.
    if (!state.valid || !state.stamp || *state.stamp != keyFor(character, true))
        return ITEM_SLOT_INVALID;
    const auto &catalog = selectedCatalog();
    (void)selectedDefinition(character, catalog);
    for (ItemSlot slot : allRingSlots()) {
        if (character.inventory.entry(slot))
            continue;
        auto inventory = std::make_unique<CharacterInventory>(character.inventory);
        auto ring = inventory->tryEquip(slot, heldRing);
        if (!ring)
            continue;
        try {
            auto scene = mm8::makeAppearanceScene(catalog, {character.uCurrentFace, appearance->appearance},
                appearance->model, equippedItems(*inventory), true);
            auto raster = mm8::rasterizeAppearanceScene(scene, inventoryIcon);
            std::vector<RgbaImageView> views;
            for (const auto &image : raster.images)
                views.push_back(image);
            if (mm8::appearanceRasterItemAt(raster.layers, views, relativePoint) == ring.index())
                return slot;
        } catch (const Exception &) {
            // An unavailable empty slot cannot mask another empty slot's declared target.
        }
    }
    return ITEM_SLOT_INVALID;
}

void releaseMM8AppearanceTextures() {
    if (state.body)
        for (const auto &image : state.body->images)
            image->releaseRenderId();
    for (const auto &[pixels, image] : state.appearanceImages)
        image->releaseRenderId();
}

void resetMM8AppearanceGraphics() {
    state.valid = false;
    state.stamp.reset();
    state.body.reset();
    state.appearanceImages.clear();
    state.imageProvider.reset();
    state.generation = 0;
}
