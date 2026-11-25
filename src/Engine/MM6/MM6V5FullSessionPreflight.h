#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>

#include "MM6V4FullSessionPreflight.h"
#include "MM6BeaconSection.h"
#include "MM6V5ActorRuntimeFields.h"
#include "MM6V5DecorationRuntimeFields.h"
#include "MM6V5SpriteRuntimeFields.h"

struct DecorationTable;

namespace mm6 {

// Detached v5 outdoor candidate. V4 proves the Party, map, actor, NPC, RNG,
// event and chest owners. SPRT then binds every ordered runtime sprite to the
// same retained native DDM, without projecting its float coordinates into it.
struct V5FullSessionPreflight {
    V4FullSessionPreflight v4;
    ActorRuntimeSaveFields actors;
    DecorationRuntimeSaveFields decorations;
    SpriteRuntimeSaveFields sprites;
    std::string lastTown;
    SavedBeacons beacons;
};

V5FullSessionPreflight stageV5FullSessionPreflight(
    std::span<const std::uint8_t> bytes,
    const NpcStaticBaseline &freshNpcs,
    std::span<const std::string> expectedNames,
    const MapBaseReader &readBase,
    const GroundItemVerifier &verifyItem,
    const ItemTable &itemTable,
    std::size_t overlayTableCount,
    std::size_t tileTableCount,
    std::size_t runtimeActorCap,
    RandomEngineType selectedRngType,
    std::span<LevelDecoration> rebuiltDecorations,
    const DecorationTable &decorationTable,
    GameTitle title);

// Same detached validation with the large composed owner graph allocated
// directly on the heap for fresh game-thread child processes.
std::unique_ptr<V5FullSessionPreflight> stageV5FullSessionPreflightOnHeap(
    std::span<const std::uint8_t> bytes,
    const NpcStaticBaseline &freshNpcs,
    std::span<const std::string> expectedNames,
    const MapBaseReader &readBase,
    const GroundItemVerifier &verifyItem,
    const ItemTable &itemTable,
    std::size_t overlayTableCount,
    std::size_t tileTableCount,
    std::size_t runtimeActorCap,
    RandomEngineType selectedRngType,
    std::span<LevelDecoration> rebuiltDecorations,
    const DecorationTable &decorationTable,
    GameTitle title);

} // namespace mm6
