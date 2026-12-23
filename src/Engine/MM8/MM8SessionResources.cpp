#include "MM8SessionResources.h"

#include <atomic>
#include <limits>
#include <memory>
#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "Engine/MM8/MM8Portraits.h"
#include "Engine/MM8/MM8ClassForms.h"
#include "Engine/MM8/MM8EnhancedMinotaur.h"
#include "Engine/MM8/MM8AppearanceCatalog.h"
#include "Engine/MM8/MM8CustomRecruits.h"
#include "Engine/MM8/MM8PromotionBindings.h"
#include "Engine/Snapshots/MM8CharacterResources.h"
#include "Engine/Snapshots/MM8ExtendedRoster.h"
#include "Engine/Snapshots/MM8ForkState.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8MapEntityReferences.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/OverlayTable.h"

#include "Library/Lod/LodReader.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"
#include "Utility/String/Ascii.h"

static uint64_t nextMM8ResourceGeneration() {
    static std::atomic<uint64_t> sequence = 0;
    uint64_t current = sequence.load(std::memory_order_relaxed);
    do {
        if (current == std::numeric_limits<uint64_t>::max())
            throw Exception("MM8 resource generation exhausted");
    } while (!sequence.compare_exchange_weak(current, current + 1, std::memory_order_relaxed));
    return current + 1;
}

static MM8InventoryContext copyMM8InventoryDefinitions(const ItemTable &items) {
    std::vector<MM8InventoryItemDefinition> definitions;
    definitions.reserve(std::to_underlying(ITEM_LAST_TABLE_ROW));
    for (ItemId id : items.items.indices())
        definitions.push_back({{id, items.items[id].type}, items.itemSizes[id]});
    return MM8InventoryContext(definitions);
}

static std::vector<Sizei> nativeMM8SessionChestSizes() {
    // All eight native MM8 chest types use the verified9x9 matrix; no MM7 geometry lookup is involved.
    return std::vector<Sizei>(8, Sizei(9, 9));
}

static MM8ForkContext copyMM8RecruitBindings(const MM8SessionResourceInputs &inputs) {
    const MM8ForkContext native = makeMM8NativeForkContext();
    if (!inputs.customRecruits)
        return inputs.forkContext ? *inputs.forkContext : native;
    auto bindings = inputs.forkContext ? inputs.forkContext->bindings() : native.bindings();
    for (const auto &instance : inputs.customRecruits->instances()) {
        const auto found = std::ranges::find(bindings, instance.instanceId, &MM8ForkCharacterBinding::instanceId);
        if (found == bindings.end()) {
            if (inputs.forkContext)
                continue; // Imported/native-only storage is authoritative, not the current manifest's instance count.
            bindings.push_back({instance.instanceId, instance.definitionId, instance.definitionVersion, bindings.size()});
        } else if (found->definitionId != instance.definitionId || found->definitionVersion != instance.definitionVersion) {
            throw Exception("MM8 explicit roster binding differs from registered definition '{}'", instance.instanceId);
        }
    }
    for (const auto &binding : bindings) {
        if (binding.rosterIndex < 50)
            continue;
        const auto &instances = inputs.customRecruits->instances();
        if (std::ranges::find(instances, binding.instanceId, &mm8::CustomRecruitInstance::instanceId) == instances.end())
            throw Exception("MM8 explicit roster binding has no registered instance '{}'", binding.instanceId);
    }
    return MM8ForkContext(GameTitle::MM8, bindings);
}

static std::unique_ptr<const mm8::PromotionQuestBindingCatalog> copyMM8PromotionQuestBindings(
    const MM8SessionResourceInputs &inputs, const mm8::ClassFormCatalog *ownedForms) {
    if (inputs.promotionQuestBindings.empty()) {
        if (inputs.promotionQuestProgram)
            throw Exception("MM8 inactive promotion bindings cannot retain a stray selected program");
        return nullptr;
    }
    if (!ownedForms || !inputs.promotionQuestProgram)
        throw Exception("MM8 promotion bindings require copied class forms and the selected global program");
    // State's preceding beacon construction proves archive presence; bind the scope to the exact selected map row too.
    for (const auto &definition : inputs.promotionQuestBindings) {
        const auto map = static_cast<MapId>(definition.scope.loadedMapId);
        if (!inputs.maps.pInfos.indices().contains(map) ||
            ascii::toLower(inputs.maps.pInfos[map].fileName) != definition.scope.mapFilename)
            throw Exception("MM8 promotion binding map differs from its selected canonical MapStats row");
    }
    return std::make_unique<const mm8::PromotionQuestBindingCatalog>(
        GameTitle::MM8, *ownedForms, *inputs.promotionQuestProgram, inputs.promotionQuestBindings);
}

struct MM8SessionResourceBundle::State {
    LodReader games;
    mm8::PortraitRules portraits;
    MM8InventoryContext inventory;
    MM8CharacterPresentationContext presentation;
    MM8BeaconContext beacons;
    MM8NpcContext npcs;
    MM8OverlayContext overlays;
    MM8MapEntityContext entities;
    std::unique_ptr<const mm8::CustomRecruitCatalog> customRecruits;
    std::unique_ptr<const mm8::ClassFormCatalog> classForms;
    std::unique_ptr<const mm8::AppearanceCatalog> appearances;
    std::unique_ptr<const mm8::PromotionQuestBindingCatalog> promotionQuestBindings;
    std::optional<std::string> enhancedMinotaurRefusalReason;
    MM8ForkContext fork;
    MM8SessionResources resources;

    explicit State(const MM8SessionResourceInputs &inputs) :
        games(Blob::copy(inputs.originalGames)), portraits(inputs.portraits),
        inventory(copyMM8InventoryDefinitions(inputs.items)),
        presentation(makeMM8CharacterPresentationContext(GameTitle::MM8, inputs.portraitFrames)),
        beacons(makeMM8BeaconContext(GameTitle::MM8, games, inputs.maps)),
        npcs(makeMM8NpcContext(GameTitle::MM8, inputs.npcs, inputs.additionalNpcDomains)),
        overlays(GameTitle::MM8, inputs.overlays.overlays.size()),
        entities(makeMM8MapEntityContext(GameTitle::MM8, inputs.monsterStats, inputs.monsters, inputs.objects,
                                         inputs.spriteFrames, inputs.spells, inputs.hostility, MM8NpcBacking::npcCount)),
        customRecruits(inputs.customRecruits ? std::make_unique<mm8::CustomRecruitCatalog>(*inputs.customRecruits) : nullptr),
        classForms(inputs.classForms ? std::make_unique<const mm8::ClassFormCatalog>(*inputs.classForms) : nullptr),
        appearances(inputs.appearances ? std::make_unique<const mm8::AppearanceCatalog>(*inputs.appearances) : nullptr),
        promotionQuestBindings(copyMM8PromotionQuestBindings(inputs, classForms.get())),
        enhancedMinotaurRefusalReason(inputs.enhancedMinotaurRefusalReason),
        fork(copyMM8RecruitBindings(inputs)),
        resources{portraits, inventory, presentation, beacons, npcs, overlays, games, inputs.additionalNpcDomains,
                  nativeMM8SessionChestSizes(), &entities, &fork, customRecruits.get(), classForms.get(), appearances.get(), inputs.enhancedMinotaurDefaultPath} {
        mm8::applyMapFixes(&games, GameTitle::MM8, inputs.mapFixes);
    }
};

MM8SessionResourceBundle::MM8SessionResourceBundle(GameTitle title, const MM8SessionResourceInputs &inputs) {
    if (title != GameTitle::MM8)
        throw Exception("MM8 session resources require the explicit MM8 title");
    if (inputs.enhancedMinotaurDefaultPath) {
        if (!inputs.classForms)
            throw Exception("Enhanced MM8 Minotaur resource selection needs its class provider");
        (void)mm8::enhancedMinotaurClass(*inputs.enhancedMinotaurDefaultPath, false);
        for (const auto path : {mm8::EnhancedMinotaurPath::MINOTAUR_PATH_LIGHT, mm8::EnhancedMinotaurPath::MINOTAUR_PATH_DARK}) {
            for (bool promoted : {false, true}) {
                const auto identity = mm8::enhancedMinotaurClass(path, promoted);
                (void)inputs.classForms->resolve(identity.nativeShadow, identity.form);
            }
        }
    }
    _state = std::make_unique<State>(inputs);
    _generation = nextMM8ResourceGeneration();
}

MM8SessionResourceBundle::~MM8SessionResourceBundle() = default;

const MM8SessionResources &MM8SessionResourceBundle::view() const & {
    return _state->resources;
}

const mm8::PromotionQuestBindingCatalog *MM8SessionResourceBundle::promotionQuestBindings() const & {
    return _state->promotionQuestBindings.get();
}

const std::optional<std::string> &MM8SessionResourceBundle::enhancedMinotaurRefusalReason() const & {
    return _state->enhancedMinotaurRefusalReason;
}

uint64_t MM8SessionResourceBundle::generation() const noexcept {
    return _generation;
}

std::unique_ptr<MM8SessionResourceBundle> loadMM8SessionResourceBundle(GameTitle title,
    const MM8SessionResourceInputs &inputs, const FileSystem &files, const mm8::CustomRecruitRules &rules,
    const mm8::CustomRecruitBuiltins &builtins) {
    if (inputs.customRecruits)
        throw Exception("MM8 manifest loading requires one external definition source");
    auto native = std::make_unique<MM8SessionResourceBundle>(title, inputs);
    const auto &view = native->view();
    const MM8ExtendedCharacterContext context{view.portraits, view.inventory, view.presentation, view.beacons};
    auto catalog = mm8::loadCustomRecruitCatalog(files, context, rules, builtins);
    if (catalog.instances().empty() && catalog.definitions().empty() && !catalog.missingDependencies().any())
        return native;
    MM8SessionResourceInputs complete = inputs;
    complete.customRecruits = &catalog;
    auto fork = copyMM8RecruitBindings(complete);
    auto owned = std::make_unique<const mm8::CustomRecruitCatalog>(std::move(catalog));
    native->_state->fork = std::move(fork);
    native->_state->customRecruits = std::move(owned);
    native->_state->resources.customRecruits = native->_state->customRecruits.get();
    return native;
}
