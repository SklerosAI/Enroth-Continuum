#pragma once

#include <array>
#include <cstdint>
#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Engine/GameTitle.h"

#include "Library/Geometry/Point.h"
#include "Library/Geometry/Rect.h"
#include "Library/Geometry/Size.h"
#include "Library/Image/Image.h"

namespace mm8 {

/** Distinct identity domains. Neither ID is a class, recruit, native face number or filesystem path. */
struct AppearanceRef {
    std::string id;
    uint32_t version = 1;
    bool operator==(const AppearanceRef &) const = default;
};
struct AppearanceModelRef {
    std::string id;
    uint32_t version = 1;
    bool operator==(const AppearanceModelRef &) const = default;
};
struct AppearanceIdentity {
    int nativeShadow = 0;
    std::optional<AppearanceRef> appearance; // Null explicitly selects the native backend, never a custom fallback.
    bool operator==(const AppearanceIdentity &) const = default;
};

bool isValidAppearanceRef(const AppearanceRef &ref) noexcept;
bool isValidAppearanceModelRef(const AppearanceModelRef &ref) noexcept;

/** A missing primary may use only this explicitly named, validated asset. Invalid present art never falls back. */
struct AppearanceImageBinding {
    std::string image;
    std::optional<std::string> fallback;
};
struct AppearanceImageLayer {
    AppearanceImageBinding art;
    Pointi position;
    bool rectangularHit = false; // Otherwise hit ownership follows the exact image alpha, including faint pixels.
};
struct AppearancePose {
    std::string key;
    std::vector<AppearanceImageLayer> layers; // Back to front, sharing the model's logical canvas.
};
struct AppearanceFitKey {
    int nativeItem = 0;
    std::string pose;
    std::string part;
    bool operator==(const AppearanceFitKey &) const = default;
};
struct AppearanceEquipmentFit {
    AppearanceFitKey key;
    std::vector<AppearanceImageLayer> layers;
    // Explicit removable inventory-icon fallback. Mutually exclusive with fitted layers. No item semantics change.
    std::optional<Recti> inventoryThumbnail;
    bool hidden = false; // Only an independently permitted omitted sublayer. Never an implicit missing fit.
};
struct AppearanceModelDefinition {
    AppearanceModelRef identity;
    Sizei canvas;
    std::vector<AppearancePose> poses;
    std::vector<AppearanceEquipmentFit> equipment;
};
struct AppearanceDefinition {
    AppearanceIdentity identity;
    std::string name;
    AppearanceModelRef model;
    std::array<AppearanceImageBinding, 56> portraits; // Native table-driven frame slots, not an emotion numbering.
    AppearanceImageBinding innBust;
    AppearanceImageBinding creationBackground;
};

/** Selected renderer/eligibility contracts, supplied independently of the author's model and its native face shadow. */
struct AppearanceModelRequirements {
    AppearanceModelRef model;
    std::vector<std::string> poses;
    std::vector<AppearanceFitKey> equipment;
    std::vector<AppearanceFitKey> mayHide; // Subset of equipment, owned by the selected renderer contract.
};
struct AppearanceAssetInput {
    std::string id;
    RgbaImageView pixels; // Copied before publication. Caller's buffers may then change or disappear.
};

/**
 * Immutable detached provider. Copies definitions, contracts and decoded pixels before any publication. Catalog
 * copies share only const owned state. No global resources, IO, RNG, native aliases or live Character mutation.
 * This does not activate a manifest, save dependency, character selector or renderer consumer.
 */
class AppearanceCatalog {
 public:
    AppearanceCatalog(GameTitle title, std::span<const AppearanceDefinition> appearances,
        std::span<const AppearanceModelDefinition> models, std::span<const AppearanceModelRequirements> requirements,
        std::span<const AppearanceAssetInput> assets);
    /** Native identity returns null for explicit native dispatch. Required custom identities always resolve or throw. */
    const AppearanceDefinition *resolve(const AppearanceIdentity &identity) const &;
    const AppearanceDefinition *resolve(const AppearanceIdentity &) const && = delete;
    const AppearanceModelDefinition &model(const AppearanceModelRef &identity) const &;
    const AppearanceModelDefinition &model(const AppearanceModelRef &) const && = delete;
    const AppearanceModelRequirements &requirements(const AppearanceModelRef &identity) const &;
    const AppearanceModelRequirements &requirements(const AppearanceModelRef &) const && = delete;
    const AppearancePose &pose(const AppearanceModelRef &identity, std::string_view key) const &;
    const AppearancePose &pose(const AppearanceModelRef &, std::string_view) const && = delete;
    const AppearanceEquipmentFit &fit(const AppearanceModelRef &identity, const AppearanceFitKey &key) const &;
    const AppearanceEquipmentFit &fit(const AppearanceModelRef &, const AppearanceFitKey &) const && = delete;
    const RgbaImage &image(const AppearanceImageBinding &binding) const &;
    const RgbaImage &image(const AppearanceImageBinding &) const && = delete;
    bool usesFallback(const AppearanceImageBinding &binding) const;
    std::vector<AppearanceIdentity> registeredAppearances() const;
    size_t pixelBytes() const;

 private:
    struct State;
    std::shared_ptr<const State> _state;
};

} // namespace mm8
