#include "MM8AppearanceScene.h"

#include <algorithm>
#include <array>
#include <climits>
#include <ranges>
#include <set>
#include <string>
#include <utility>

#include "Utility/Exception.h"
#include "Utility/String/Format.h"

namespace mm8 {
namespace {

constexpr AppearanceWearableRole wearableRoles[] = {
    {ITEM_SLOT_CLOAK, "", "body", "cloak-back"},
    {ITEM_SLOT_ARMOUR, "", "body", "armor"},
    {ITEM_SLOT_BOOTS, "", "body", "boots"},
    {ITEM_SLOT_ARMOUR, "arm1", "right-holding", "sleeve"},
    {ITEM_SLOT_ARMOUR, "arm1f", "right-free", "sleeve"},
    {ITEM_SLOT_BELT, "", "body", "belt"},
    {ITEM_SLOT_CLOAK, "scarf", "body", "cloak-front"},
    {ITEM_SLOT_HELMET, "", "body", "helmet"},
    {ITEM_SLOT_CLOAK, "scarf2", "body", "cloak-collar"},
};

bool slotAcceptsType(ItemSlot slot, ItemType type) {
    switch (slot) {
    case ITEM_SLOT_MAIN_HAND: return type == ITEM_TYPE_SINGLE_HANDED || type == ITEM_TYPE_TWO_HANDED || type == ITEM_TYPE_WAND;
    case ITEM_SLOT_OFF_HAND: return type == ITEM_TYPE_SINGLE_HANDED || type == ITEM_TYPE_SHIELD;
    case ITEM_SLOT_BOW: return type == ITEM_TYPE_BOW;
    case ITEM_SLOT_ARMOUR: return type == ITEM_TYPE_ARMOUR;
    case ITEM_SLOT_HELMET: return type == ITEM_TYPE_HELMET;
    case ITEM_SLOT_BELT: return type == ITEM_TYPE_BELT;
    case ITEM_SLOT_CLOAK: return type == ITEM_TYPE_CLOAK;
    case ITEM_SLOT_GAUNTLETS: return type == ITEM_TYPE_GAUNTLETS;
    case ITEM_SLOT_BOOTS: return type == ITEM_TYPE_BOOTS;
    case ITEM_SLOT_AMULET: return type == ITEM_TYPE_AMULET;
    default: return slot >= ITEM_SLOT_RING1 && slot <= ITEM_SLOT_RING6 && type == ITEM_TYPE_RING;
    }
}

bool nativeContract(const AppearanceModelRequirements &contract, bool *articulated, bool *jewelry) {
    const std::set<std::string> poses(contract.poses.begin(), contract.poses.end());
    *articulated = poses.contains("body");
    *jewelry = poses.contains("jewelry-background");
    std::set<std::string> expected = {"background"};
    if (*jewelry)
        expected.insert("jewelry-background");
    if (*articulated) {
        if (!*jewelry)
            return false;
        for (const auto *pose : {"body", "right-free", "right-holding", "left-free", "left-two-handed", "left-closed", "right-fingers"})
            expected.insert(pose);
    }
    if (poses != expected)
        return false;
    for (const auto &key : contract.equipment) {
        bool known = false;
        if (!*jewelry) {
            for (int slot = std::to_underlying(ITEM_SLOT_FIRST_VALID); slot <= std::to_underlying(ITEM_SLOT_LAST_VALID); ++slot)
                known |= key == appearanceEquipmentFitKey(key.nativeItem, static_cast<ItemSlot>(slot), "", true);
        } else {
            if (*articulated) {
                for (const auto &role : wearableRoles)
                    known |= key.pose == role.pose && key.part == role.part;
                for (ItemSlot slot : {ITEM_SLOT_MAIN_HAND, ITEM_SLOT_OFF_HAND, ITEM_SLOT_BOW})
                    known |= key == appearanceEquipmentFitKey(key.nativeItem, slot);
            }
            for (int slot = std::to_underlying(ITEM_SLOT_AMULET); slot <= std::to_underlying(ITEM_SLOT_RING6); ++slot)
                known |= key == appearanceEquipmentFitKey(key.nativeItem, static_cast<ItemSlot>(slot));
            known |= key == appearanceEquipmentFitKey(key.nativeItem, ITEM_SLOT_GAUNTLETS);
        }
        if (!known)
            return false;
    }
    return true;
}

void requireRenderedOwners(const AppearanceScene &scene, std::span<const AppearanceEquippedItem> equipment, bool hiddenJewelry) {
    for (const auto &item : equipment) {
        if (hiddenJewelry && (item.slot >= ITEM_SLOT_RING1 || item.slot == ITEM_SLOT_AMULET || item.slot == ITEM_SLOT_GAUNTLETS))
            continue;
        if (!std::ranges::any_of(scene.layers, [&](const auto &layer) {
            return layer.equipment && layer.equipment->inventoryIndex == item.inventoryIndex;
        }))
            throw Exception("MM8 appearance scene would hide every active layer of an equipped owner");
    }
}

} // namespace

std::span<const AppearanceWearableRole> appearanceWearableRoles() {
    return wearableRoles;
}

AppearanceFitKey appearanceEquipmentFitKey(int nativeItem, ItemSlot slot, std::string_view nativePiece, bool unavailable) {
    if (nativeItem < 1 || nativeItem > INT16_MAX || slot < ITEM_SLOT_FIRST_VALID || slot > ITEM_SLOT_LAST_VALID)
        throw Exception("MM8 appearance fit needs a bounded native item and equipment slot");
    if (unavailable)
        return {nativeItem, "background", fmt::format("slot-{}", std::to_underlying(slot))};
    if (slot >= ITEM_SLOT_RING1 && slot <= ITEM_SLOT_RING6)
        return {nativeItem, "jewelry-background", fmt::format("ring-{}", std::to_underlying(slot) - std::to_underlying(ITEM_SLOT_RING1) + 1)};
    switch (slot) {
    case ITEM_SLOT_MAIN_HAND: return {nativeItem, "right-holding", "main-hand"};
    case ITEM_SLOT_OFF_HAND: return {nativeItem, "left-closed", "off-hand"};
    case ITEM_SLOT_BOW: return {nativeItem, "body", "stored-bow"};
    case ITEM_SLOT_AMULET: return {nativeItem, "jewelry-background", "amulet"};
    case ITEM_SLOT_GAUNTLETS: return {nativeItem, "jewelry-background", "gauntlets"};
    default: break;
    }
    for (const auto &role : wearableRoles)
        if (role.slot == slot && role.nativePiece == nativePiece)
            return {nativeItem, std::string(role.pose), std::string(role.part)};
    throw Exception("MM8 appearance slot has no selected equipment layer role");
}

int AppearanceScene::itemAt(Pointi point) const {
    if (!Recti(Pointi(), canvas).contains(point))
        return -1;
    for (const auto &layer : layers | std::views::reverse) {
        if (!layer.equipment)
            continue;
        if (const auto *thumbnail = std::get_if<Recti>(&layer.content)) {
            if (thumbnail->contains(point))
                return layer.equipment->inventoryIndex;
        } else {
            const auto &image = std::get<AppearanceImageLayer>(layer.content);
            const auto &pixels = catalog.image(image.art);
            const Pointi local = point - image.position;
            if (pixels.geometry().contains(local) && (image.rectangularHit || pixels[local].a))
                return layer.equipment->inventoryIndex;
        }
    }
    return -1;
}

AppearanceScene makeAppearanceScene(const AppearanceCatalog &catalog, const AppearanceIdentity &identity,
    const AppearanceModelRef &model, std::span<const AppearanceEquippedItem> equipment, bool jewelry) {
    const auto *definition = catalog.resolve(identity);
    if (!definition || definition->model != model)
        throw Exception("MM8 appearance scene requires an exact registered appearance/model selection");
    const auto &selected = catalog.model(model);
    bool articulated;
    bool hasJewelry;
    if (!nativeContract(catalog.requirements(model), &articulated, &hasJewelry))
        throw Exception("MM8 appearance scene requires the selected native renderer's semantic contract");
    if (equipment.size() > std::to_underlying(ITEM_SLOT_LAST_VALID))
        throw Exception("MM8 appearance scene has too many equipped owners");
    std::array<const AppearanceEquippedItem *, std::to_underlying(ITEM_SLOT_LAST_VALID) + 1> slots{};
    std::set<int> indices;
    for (const auto &item : equipment) {
        if (!slotAcceptsType(item.slot, item.type) || item.inventoryIndex < 0 || item.inventoryIndex > INT16_MAX ||
            !indices.insert(item.inventoryIndex).second || slots[std::to_underlying(item.slot)])
            throw Exception("MM8 appearance scene has an invalid or duplicated equipped owner");
        slots[std::to_underlying(item.slot)] = &item;
        bool wearable = false;
        if (hasJewelry) {
            for (const auto &role : wearableRoles) {
                if (role.slot != item.slot)
                    continue;
                (void)catalog.fit(model, appearanceEquipmentFitKey(item.nativeItem, item.slot, role.nativePiece));
                wearable = true;
            }
        }
        if (!wearable)
            (void)catalog.fit(model, appearanceEquipmentFitKey(item.nativeItem, item.slot, "", !hasJewelry));
    }
    const auto *main = slots[std::to_underlying(ITEM_SLOT_MAIN_HAND)];
    const auto *off = slots[std::to_underlying(ITEM_SLOT_OFF_HAND)];
    const bool twoHands = main && main->type == ITEM_TYPE_TWO_HANDED;
    if (twoHands && off)
        throw Exception("MM8 appearance scene cannot occupy an offhand beside a two-handed weapon");
    AppearanceScene scene{catalog, {*identity.appearance, model}, selected.canvas, {}};
    const auto pose = [&](std::string_view key) {
        for (const auto &layer : catalog.pose(model, key).layers)
            scene.layers.push_back({layer, std::nullopt, std::string(key), {}});
    };
    const auto fit = [&](ItemSlot slot, std::string_view piece = "") {
        const auto *item = slots[std::to_underlying(slot)];
        if (!item)
            return;
        const auto key = appearanceEquipmentFitKey(item->nativeItem, slot, piece, !hasJewelry);
        const auto &fitted = catalog.fit(model, key);
        if (fitted.inventoryThumbnail) {
            scene.layers.push_back({*fitted.inventoryThumbnail, *item, key.pose, key.part});
        } else {
            for (const auto &layer : fitted.layers)
                scene.layers.push_back({layer, *item, key.pose, key.part});
        }
    };
    pose("background");
    if (!hasJewelry) {
        for (int slot = std::to_underlying(ITEM_SLOT_FIRST_VALID); slot <= std::to_underlying(ITEM_SLOT_LAST_VALID); ++slot)
            fit(static_cast<ItemSlot>(slot));
        requireRenderedOwners(scene, equipment, false);
        return scene;
    }
    if (articulated) {
        fit(ITEM_SLOT_BOW);
        fit(ITEM_SLOT_CLOAK);
        pose("body");
        pose(main ? "right-holding" : "right-free");
        if (!off)
            pose(twoHands ? "left-two-handed" : "left-free");
        else if (off->type == ITEM_TYPE_SHIELD)
            pose("left-closed");
        fit(ITEM_SLOT_ARMOUR);
        fit(ITEM_SLOT_BOOTS);
        fit(ITEM_SLOT_ARMOUR, main ? "arm1" : "arm1f");
        fit(ITEM_SLOT_BELT);
        fit(ITEM_SLOT_CLOAK, "scarf");
        fit(ITEM_SLOT_HELMET);
        fit(ITEM_SLOT_CLOAK, "scarf2");
        if (main) {
            fit(ITEM_SLOT_MAIN_HAND);
            pose("right-fingers");
        }
        if (off) {
            fit(ITEM_SLOT_OFF_HAND);
            if (off->type != ITEM_TYPE_SHIELD)
                pose("left-closed");
        }
    }
    if (jewelry) {
        pose("jewelry-background");
        for (int slot = std::to_underlying(ITEM_SLOT_RING1); slot <= std::to_underlying(ITEM_SLOT_RING6); ++slot)
            fit(static_cast<ItemSlot>(slot));
        fit(ITEM_SLOT_AMULET);
        fit(ITEM_SLOT_GAUNTLETS);
    }
    requireRenderedOwners(scene, equipment, !jewelry);
    return scene;
}

} // namespace mm8
