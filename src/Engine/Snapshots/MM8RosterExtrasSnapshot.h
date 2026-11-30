#pragma once

#include <array>
#include <cstdint>

#include "Engine/Snapshots/EntitySnapshots.h"

class PartyCharacters;
struct MapTable;

#pragma pack(push, 1)

/** Port-owned beacon state. Images are separate save resources and are not part of this record. */
struct MM8BeaconSnapshot {
    uint8_t present;
    Unaligned<int64_t> time;
    Unaligned<Vec3f> position;
    int16_t yaw;
    int16_t pitch;
    uint16_t unknown;
    std::array<char, 20> mapName;
};
static_assert(sizeof(MM8BeaconSnapshot) == 47);

/** Fields the legacy character record cannot preserve for MM8. These are not native MM8 wire structs. */
struct MM8CharacterExtrasSnapshot {
    std::array<char, 32> name;
    uint8_t nativeClass;
    uint8_t spellbookPage;
    uint8_t nativeQuickSpell; // Zero means none.
    uint8_t architectAlchemyTraining;
    std::array<Unaligned<uint16_t>, 16> skills; // Semantic offsets from SKILL_FIRST_MM8, unused entries must be zero.
    std::array<uint8_t, 64> spells; // Semantic offsets from SPELL_FIRST_MM8, unused entries must be zero.
    std::array<SpellBuff_MM7, 3> buffs; // Semantic offsets from CHARACTER_BUFF_FIRST_MM8.
    std::array<MM8BeaconSnapshot, 5> beacons;
};
static_assert(sizeof(MM8CharacterExtrasSnapshot) == 415);

/**
 * Versioned port companion for an independently staged base roster. This does not contain base character state,
 * party globals, recruitment availability or a whole session, and is never admitted as a save by itself.
 */
struct MM8RosterExtrasSnapshot {
    std::array<char, 4> magic; // "EC8R".
    uint32_t version;
    uint8_t activeCount;
    std::array<uint8_t, 5> activeRosterIds;
    std::array<MM8CharacterExtrasSnapshot, 50> characters;
};
static_assert(sizeof(MM8RosterExtrasSnapshot) == 20764);
MM_DECLARE_MEMCOPY_SERIALIZABLE(MM8RosterExtrasSnapshot)

#pragma pack(pop)

/** Captures MM8-only character state and occupied order, rejecting unrepresentable values. */
void snapshot(const PartyCharacters &src, MM8RosterExtrasSnapshot *dst, const MapTable &maps);

/**
 * Applies the companion to a copy of an already staged MM8 base roster. A failure leaves dst unchanged.
 * Beacon images are cleared for the surrounding save reader to restore from separate resources.
 * This must be followed by validation of the complete session before any live-game publication.
 */
void reconstruct(const MM8RosterExtrasSnapshot &src, PartyCharacters *dst, const MapTable &maps);
