#include "MM8AppearanceCatalog.h"

#include <algorithm>
#include <climits>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "Engine/MM8/MM8Portraits.h"

#include "Utility/Exception.h"

namespace mm8 {

namespace {

constexpr size_t maxPixelBytes = 64 * 1024 * 1024;
constexpr size_t maxRecipeEntries = 65536;

bool component(std::string_view value) {
    return !value.empty() && value.front() >= 'a' && value.front() <= 'z' && value.size() <= 128 &&
        std::ranges::all_of(value, [](char c) {
            return c >= 'a' && c <= 'z' || c >= '0' && c <= '9' || c == '.' || c == '-' || c == '_';
        });
}

bool stableId(std::string_view id) {
    const size_t colon = id.find(':');
    return id.size() <= 128 && colon != std::string_view::npos && colon == id.rfind(':') &&
        id.substr(0, colon) != "mm8" && component(id.substr(0, colon)) && component(id.substr(colon + 1));
}

void requireFitKey(const AppearanceFitKey &key, const std::set<std::string> &poses) {
    if (key.nativeItem < 1 || key.nativeItem > INT16_MAX || !poses.contains(key.pose) || !component(key.part))
        throw Exception("MM8 appearance fit requires a selected native item, declared pose and bounded part key");
}

auto fitKey(const AppearanceFitKey &key) {
    return std::tuple(key.nativeItem, key.pose, key.part);
}

bool inside(const Recti &rect, Sizei canvas) {
    return rect.x >= 0 && rect.y >= 0 && rect.w > 0 && rect.h > 0 &&
        rect.w <= canvas.w && rect.h <= canvas.h && rect.x <= canvas.w - rect.w && rect.y <= canvas.h - rect.h;
}

void requireCompatibleVersions(std::string_view kind, std::string_view id, uint32_t version, std::span<const uint32_t> compatible) {
    std::set<uint32_t> seen;
    for (uint32_t earlier : compatible)
        if (earlier == 0 || earlier >= version || !seen.insert(earlier).second)
            throw Exception("MM8 {} '{}' compatible versions must be distinct and earlier than version {}", kind, id, version);
}

} // namespace

bool isValidAppearanceRef(const AppearanceRef &ref) noexcept {
    return ref.version && stableId(ref.id);
}

bool isValidAppearanceModelRef(const AppearanceModelRef &ref) noexcept {
    return ref.version && stableId(ref.id);
}

struct AppearanceCatalog::State {
    std::map<std::string, AppearanceDefinition, std::less<>> appearances;
    std::map<std::string, AppearanceModelDefinition, std::less<>> models;
    std::map<std::string, RgbaImage, std::less<>> assets;
    std::map<std::string, AppearanceModelRequirements, std::less<>> contracts;
    size_t bytes = 0;

    const RgbaImage &image(const AppearanceImageBinding &binding) const {
        if (!stableId(binding.image) || binding.fallback && !stableId(*binding.fallback))
            throw Exception("MM8 appearance image binding needs stable asset IDs");
        if (binding.fallback && !assets.contains(*binding.fallback))
            throw Exception("MM8 appearance's declared image fallback is unavailable");
        if (const auto found = assets.find(binding.image); found != assets.end())
            return found->second;
        if (binding.fallback)
            return assets.at(*binding.fallback);
        throw Exception("Required MM8 appearance image is unavailable");
    }

    void layers(std::span<const AppearanceImageLayer> layers, Sizei canvas) const {
        if (layers.empty() || layers.size() > 32)
            throw Exception("MM8 appearance pose or fit requires between 1 and 32 explicit layers");
        for (const auto &layer : layers) {
            const auto &pixels = image(layer.art);
            const auto pos = layer.position;
            if (pos.x < -512 || pos.y < -512 || pos.x >= canvas.w || pos.y >= canvas.h ||
                pos.x + pixels.width() <= 0 || pos.y + pixels.height() <= 0)
                throw Exception("MM8 appearance layer lies outside its logical canvas");
            // Clipping cannot make an otherwise nonempty image completely invisible/unremovable.
            bool visible = false;
            for (int y = std::max(0, -pos.y); y < std::min(pixels.height(), canvas.h - pos.y) && !visible; ++y)
                for (int x = std::max(0, -pos.x); x < std::min(pixels.width(), canvas.w - pos.x); ++x)
                    if (pixels[y][x].a) {
                        visible = true;
                        break;
                    }
            if (!visible)
                throw Exception("MM8 appearance layer has no visible pixels within its logical canvas");
        }
    }
};

AppearanceCatalog::AppearanceCatalog(GameTitle title, std::span<const AppearanceDefinition> appearances,
    std::span<const AppearanceModelDefinition> models, std::span<const AppearanceModelRequirements> requirements,
    std::span<const AppearanceAssetInput> assets) {
    if (title != GameTitle::MM8 || appearances.size() > 256 || models.size() > 128 ||
        requirements.size() != models.size() || assets.size() > 4096)
        throw Exception("MM8 appearance catalog requires bounded title-owned definitions and complete model contracts");
    auto state = std::make_shared<State>();
    for (const auto &asset : assets) {
        const auto &pixels = asset.pixels;
        if (!stableId(asset.id) || pixels.width() < 1 || pixels.height() < 1 || pixels.width() > 512 || pixels.height() > 512 ||
            !pixels || std::ranges::none_of(pixels.pixels(), [](Color c) { return c.a != 0; }))
            throw Exception("MM8 appearance image needs a stable ID and visible decoded pixels within 512 x 512");
        const size_t bytes = pixels.pixels().size_bytes();
        if (bytes > maxPixelBytes - state->bytes)
            throw Exception("MM8 appearance decoded pixels exceed the 64 MiB catalog budget");
        if (state->assets.contains(asset.id))
            throw Exception("MM8 appearance asset IDs must be unique");
        state->assets.emplace(asset.id, RgbaImage::copy(pixels.pixels().data(), pixels.size()));
        state->bytes += bytes;
    }
    size_t contractEntries = 0;
    for (const auto &requirement : requirements) {
        if (!isValidAppearanceModelRef(requirement.model) || requirement.poses.empty() || requirement.poses.size() > 64 ||
            requirement.equipment.size() > 8192 || requirement.mayHide.size() > requirement.equipment.size())
            throw Exception("MM8 appearance needs one bounded selected contract per model identity");
        contractEntries += requirement.poses.size() + requirement.equipment.size() + requirement.mayHide.size();
        if (contractEntries > maxRecipeEntries)
            throw Exception("MM8 appearance contracts exceed the aggregate recipe budget");
        std::set<std::string> poses;
        for (const auto &key : requirement.poses)
            if (!component(key) || !poses.insert(key).second)
                throw Exception("MM8 appearance contract has invalid or repeated pose keys");
        std::set<decltype(fitKey(AppearanceFitKey()))> fits;
        for (const auto &key : requirement.equipment) {
            requireFitKey(key, poses);
            if (!fits.insert(fitKey(key)).second)
                throw Exception("MM8 appearance contract repeats an equipment fit");
        }
        std::set<decltype(fitKey(AppearanceFitKey()))> hidden;
        for (const auto &key : requirement.mayHide)
            if (!fits.contains(fitKey(key)) || !hidden.insert(fitKey(key)).second)
                throw Exception("MM8 appearance contract may hide only unique declared equipment sublayers");
        std::set<int> requiredVisibleItems;
        for (const auto &key : requirement.equipment)
            if (!hidden.contains(fitKey(key)))
                requiredVisibleItems.insert(key.nativeItem);
        for (const auto &key : requirement.mayHide)
            if (!requiredVisibleItems.contains(key.nativeItem))
                throw Exception("MM8 appearance contract cannot permit every fit of one item to be hidden");
        if (!state->contracts.emplace(requirement.model.id, requirement).second)
            throw Exception("MM8 appearance needs one selected contract per model identity");
    }
    size_t recipeEntries = 0;
    const auto layers = [&](std::span<const AppearanceImageLayer> layers, Sizei canvas) {
        recipeEntries += layers.size();
        if (recipeEntries > maxRecipeEntries)
            throw Exception("MM8 appearance layers exceed the aggregate recipe budget");
        state->layers(layers, canvas);
    };
    for (const auto &model : models) {
        const auto contract = state->contracts.find(model.identity.id);
        if (!isValidAppearanceModelRef(model.identity) || contract == state->contracts.end() || contract->second.model != model.identity ||
            model.canvas.w < 1 || model.canvas.h < 1 || model.canvas.w > 512 || model.canvas.h > 512 ||
            model.poses.size() != contract->second.poses.size() || model.equipment.size() != contract->second.equipment.size())
            throw Exception("MM8 appearance model must match its exact selected contract and bounded canvas");
        recipeEntries += model.poses.size() + model.equipment.size();
        if (recipeEntries > maxRecipeEntries)
            throw Exception("MM8 appearance poses and fits exceed the aggregate recipe budget");
        const std::set<std::string> expectedPoses(contract->second.poses.begin(), contract->second.poses.end());
        std::set<std::string> poses;
        for (const auto &pose : model.poses) {
            if (!expectedPoses.contains(pose.key) || !poses.insert(pose.key).second)
                throw Exception("MM8 appearance model omits or repeats a required pose");
            layers(pose.layers, model.canvas);
        }
        std::set<decltype(fitKey(AppearanceFitKey()))> expectedFits;
        for (const auto &key : contract->second.equipment) {
            requireFitKey(key, poses);
            if (!expectedFits.insert(fitKey(key)).second)
                throw Exception("MM8 appearance contract repeats an equipment fit");
        }
        for (const auto &fit : model.equipment) {
            requireFitKey(fit.key, poses);
            if (!expectedFits.erase(fitKey(fit.key)))
                throw Exception("MM8 appearance model has missing, extra or repeated equipment fits");
            if (fit.hidden) {
                if (!fit.layers.empty() || fit.inventoryThumbnail || std::ranges::find(contract->second.mayHide, fit.key) == contract->second.mayHide.end())
                    throw Exception("MM8 appearance can omit only a contract-permitted sublayer without competing art");
            } else if (fit.inventoryThumbnail) {
                if (!fit.layers.empty() || !inside(*fit.inventoryThumbnail, model.canvas))
                    throw Exception("MM8 appearance inventory fallback needs one bounded rectangle and no fitted layers");
            } else {
                layers(fit.layers, model.canvas);
            }
        }
        requireCompatibleVersions("appearance model", model.identity.id, model.identity.version, model.compatibleVersions);
        if (!state->models.emplace(model.identity.id, model).second)
            throw Exception("MM8 appearance model repeats an ID, including another version");
    }
    for (const auto &appearance : appearances) {
        if (!appearance.identity.appearance || !isValidAppearanceRef(*appearance.identity.appearance) ||
            appearance.identity.nativeShadow < 0 || appearance.identity.nativeShadow >= kPortraitCount ||
            appearance.name.empty() || appearance.name.size() > 128 || std::ranges::any_of(appearance.name, [](unsigned char c) {
                return c < 32 || c == 127;
            }))
            throw Exception("MM8 registered appearance needs an exact custom identity, native wire shadow and bounded display name");
        const auto model = state->models.find(appearance.model.id);
        if (!isValidAppearanceModelRef(appearance.model) || model == state->models.end() || model->second.identity != appearance.model)
            throw Exception("MM8 appearance requires its exact model provider version");
        for (const auto &portrait : appearance.portraits)
            if (state->image(portrait).size() != Sizei(59, 79))
                throw Exception("MM8 appearance portraits must fill each native 59 x 79 frame slot");
        if (state->image(appearance.innBust).size() != Sizei(63, 73) ||
            state->image(appearance.creationBackground).size() != Sizei(172, 378))
            throw Exception("MM8 appearance requires its native-sized Inn bust and creation background");
        requireCompatibleVersions("appearance", appearance.identity.appearance->id, appearance.identity.appearance->version,
            appearance.compatibleVersions);
        if (!state->appearances.emplace(appearance.identity.appearance->id, appearance).second)
            throw Exception("MM8 appearance repeats an ID, including another version");
    }
    _state = std::move(state); // No partial provider escapes any validation failure.
}

const AppearanceDefinition *AppearanceCatalog::resolve(const AppearanceIdentity &identity) const & {
    if (identity.nativeShadow < 0 || identity.nativeShadow >= kPortraitCount)
        throw Exception("MM8 appearance has an invalid native wire shadow");
    if (!identity.appearance)
        return nullptr;
    if (!isValidAppearanceRef(*identity.appearance))
        throw Exception("MM8 appearance has an invalid custom identity");
    const auto found = _state->appearances.find(identity.appearance->id);
    if (found == _state->appearances.end() || found->second.identity != identity)
        throw Exception("Required MM8 appearance definition, version or native shadow is incompatible");
    return &found->second;
}

const AppearanceModelDefinition &AppearanceCatalog::model(const AppearanceModelRef &identity) const & {
    const auto found = _state->models.find(identity.id);
    if (!isValidAppearanceModelRef(identity) || found == _state->models.end() || found->second.identity != identity)
        throw Exception("Required MM8 appearance model definition or version is incompatible");
    return found->second;
}

const AppearanceModelRequirements &AppearanceCatalog::requirements(const AppearanceModelRef &identity) const & {
    (void)model(identity);
    return _state->contracts.at(identity.id);
}

const AppearancePose &AppearanceCatalog::pose(const AppearanceModelRef &identity, std::string_view key) const & {
    const auto &poses = model(identity).poses;
    const auto found = std::ranges::find(poses, key, &AppearancePose::key);
    if (found == poses.end())
        throw Exception("MM8 appearance model has no selected pose");
    return *found;
}

const AppearanceEquipmentFit &AppearanceCatalog::fit(const AppearanceModelRef &identity, const AppearanceFitKey &key) const & {
    const auto &fits = model(identity).equipment;
    const auto found = std::ranges::find(fits, key, &AppearanceEquipmentFit::key);
    if (found == fits.end())
        throw Exception("MM8 appearance model has no selected equipment fit");
    return *found;
}

const RgbaImage &AppearanceCatalog::image(const AppearanceImageBinding &binding) const & {
    return _state->image(binding);
}

bool AppearanceCatalog::usesFallback(const AppearanceImageBinding &binding) const {
    (void)_state->image(binding); // Validate the binding even when only status is requested.
    return !_state->assets.contains(binding.image);
}

std::vector<AppearanceIdentity> AppearanceCatalog::registeredAppearances() const {
    std::vector<AppearanceIdentity> result;
    for (const auto &[id, definition] : _state->appearances)
        result.push_back(definition.identity);
    return result;
}

size_t AppearanceCatalog::pixelBytes() const {
    return _state->bytes;
}

const AppearanceDefinition *AppearanceCatalog::findAppearance(std::string_view id) const & {
    const auto found = _state->appearances.find(id);
    return found == _state->appearances.end() ? nullptr : &found->second;
}

const AppearanceModelDefinition *AppearanceCatalog::findModel(std::string_view id) const & {
    const auto found = _state->models.find(id);
    return found == _state->models.end() ? nullptr : &found->second;
}

bool acceptsSavedAppearanceVersion(const AppearanceDefinition &definition, uint32_t savedVersion) {
    return definition.identity.appearance &&
        (savedVersion == definition.identity.appearance->version || std::ranges::contains(definition.compatibleVersions, savedVersion));
}

bool acceptsSavedAppearanceVersion(const AppearanceModelDefinition &definition, uint32_t savedVersion) {
    return savedVersion == definition.identity.version || std::ranges::contains(definition.compatibleVersions, savedVersion);
}

} // namespace mm8
