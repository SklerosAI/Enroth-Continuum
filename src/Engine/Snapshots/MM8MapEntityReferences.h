#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "Engine/GameTitle.h"

struct Actor_MM7;
struct SpriteObject_MM7;
struct MonsterStats;
struct MonsterList;
struct ObjectTable;
struct SpriteFrameTable;
struct SpellStats;
struct HostilityTable;

struct MM8MapMonsterBinding {
    int id = 0;
    std::array<uint16_t, 8> preparedFrames = {};
};

struct MM8MapFrameBinding {
    bool hasMore = false;
    int64_t frameTicks = 0;
    int64_t animationTicks = 0;
};

struct MM8MapObjectBinding {
    uint16_t spriteId = 0;
    uint16_t frame = 0;
    bool noSprite = false;
    bool interactable = false;
};

/** Copied resource meanings, not a catalog inferred from the entities being admitted. */
struct MM8MapEntityBindings {
    std::vector<MM8MapMonsterBinding> monsters;
    std::vector<MM8MapFrameBinding> frames;
    std::vector<MM8MapObjectBinding> objects;
    std::vector<int> spells;
    std::vector<int> hostilityGroups;
    size_t uniqueNameCount = 0;
    size_t npcCount = 0;
};

class MM8MapEntityContext {
 public:
    MM8MapEntityContext(GameTitle title, MM8MapEntityBindings bindings);

    const MM8MapEntityBindings &bindings() const { return _bindings; }

 private:
    MM8MapEntityBindings _bindings;
};

/** Copies selected MM8 tables without loading sprites, consulting globals or consuming randomness. */
MM8MapEntityContext makeMM8MapEntityContext(GameTitle title, const MonsterStats &stats, const MonsterList &monsters,
                                          const ObjectTable &objects, const SpriteFrameTable &frames,
                                          const SpellStats &spells, const HostilityTable &hostility, size_t npcCount);

struct MM8MapEntityShape {
    bool indoor = false;
    bool preserveSavedActorFrames = false; // Direct saved-world restore bypasses actor frame replacement.
    size_t sectorCount = 0;
    size_t doorCount = 0;
    size_t decorationCount = 0;
    std::vector<size_t> modelFaceCounts;
    size_t indoorFaceCount = 0;
    size_t nativeRosterCount = 50; // Full retained source bank only after required extension validation.
    size_t occupiedCharacterCount = 0;
    bool allowExtendedRoster = false; // Outer session has already validated the required extra-body owner.
};

/**
 * Checks consumed resource and object references before reconstruction can assert or publish live owners.
 * Does not validate item payloads, buff lifecycles, asset-file existence or every gameplay arithmetic operand.
 * Dormant metadata without a reached consumer remains raw; this is not a complete session admission policy.
 */
void validateMM8MapEntityReferences(std::span<const Actor_MM7> actors, std::span<const SpriteObject_MM7> sprites,
                                    const MM8MapEntityContext &context, const MM8MapEntityShape &shape);
