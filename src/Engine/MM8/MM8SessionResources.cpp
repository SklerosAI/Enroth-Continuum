#include "MM8SessionResources.h"

#include <memory>
#include <utility>
#include <vector>

#include "Engine/MM8/MM8Portraits.h"
#include "Engine/Snapshots/MM8CharacterResources.h"
#include "Engine/Snapshots/MM8ForkState.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8MapEntityReferences.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/OverlayTable.h"

#include "Library/Lod/LodReader.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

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

struct MM8SessionResourceBundle::State {
    LodReader games;
    mm8::PortraitRules portraits;
    MM8InventoryContext inventory;
    MM8CharacterPresentationContext presentation;
    MM8BeaconContext beacons;
    MM8NpcContext npcs;
    MM8OverlayContext overlays;
    MM8MapEntityContext entities;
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
        fork(inputs.forkContext ? *inputs.forkContext : makeMM8NativeForkContext()),
        resources{portraits, inventory, presentation, beacons, npcs, overlays, games, inputs.additionalNpcDomains,
                  nativeMM8SessionChestSizes(), &entities, &fork} {}
};

MM8SessionResourceBundle::MM8SessionResourceBundle(GameTitle title, const MM8SessionResourceInputs &inputs) {
    if (title != GameTitle::MM8)
        throw Exception("MM8 session resources require the explicit MM8 title");
    _state = std::make_unique<State>(inputs);
}

MM8SessionResourceBundle::~MM8SessionResourceBundle() = default;

const MM8SessionResources &MM8SessionResourceBundle::view() const & {
    return _state->resources;
}
