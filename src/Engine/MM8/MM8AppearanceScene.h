#pragma once

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "Engine/MM8/MM8AppearanceCatalog.h"
#include "Engine/Objects/ItemEnums.h"

namespace mm8 {

struct AppearanceWearableRole {
    ItemSlot slot;
    std::string_view nativePiece;
    std::string_view pose;
    std::string_view part;
};

/** One semantic role table for native drawing, selected contracts and registered-model consumption. */
std::span<const AppearanceWearableRole> appearanceWearableRoles();
AppearanceFitKey appearanceEquipmentFitKey(int nativeItem, ItemSlot slot, std::string_view nativePiece = "",
    bool unavailable = false);

/** Copied equipped state. Type comes from the selected item table, index from the physical inventory owner. */
struct AppearanceEquippedItem {
    ItemSlot slot = ITEM_SLOT_INVALID;
    int nativeItem = 0;
    int inventoryIndex = -1;
    ItemType type = ITEM_TYPE_INVALID;
    bool operator==(const AppearanceEquippedItem &) const = default;
};

struct AppearanceSceneLayer {
    // Recti is an explicitly authored inventory-thumbnail target, never an implicit missing-fit fallback.
    std::variant<AppearanceImageLayer, Recti> content;
    std::optional<AppearanceEquippedItem> equipment;
    std::string pose;
    std::string part;
};

/** Owned logical-canvas recipe. The copied immutable catalog keeps every selected image/fallback alive. */
struct AppearanceScene {
    AppearanceCatalog catalog;
    AppearanceSelection selection;
    Sizei canvas;
    std::vector<AppearanceSceneLayer> layers;

    /** Topmost equipped owner at a logical-canvas pixel. Decorative body layers never acquire item ownership. */
    int itemAt(Pointi point) const;
};

/**
 * Materialize a registered model against the native MM8 semantic contract, independently of its wire face shadow.
 * Validates every equipped slot, including jewelry outside the detail view. Missing fits/poses, stale versions,
 * duplicate/unrepresented owners and impossible hand combinations refuse before a scene is returned. Does not
 * consult globals, load files/textures, mutate an inventory, activate a profile or publish a live renderer.
 */
AppearanceScene makeAppearanceScene(const AppearanceCatalog &catalog, const AppearanceIdentity &identity,
    const AppearanceModelRef &model, std::span<const AppearanceEquippedItem> equipment, bool jewelry);

} // namespace mm8
