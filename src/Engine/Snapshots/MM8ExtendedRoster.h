#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Engine/GameTitle.h"
#include "Engine/MM8/MM8Portraits.h"
#include "Engine/MM8/MM8CharacterIdentity.h"
#include "Engine/PartyEnums.h"

#include "MM8CharacterBeacons.h"
#include "MM8CharacterPresentation.h"
#include "MM8CharacterRecord.h"
#include "MM8InventorySnapshot.h"

class Blob;
class Character;
struct SpellBuff;

inline constexpr std::string_view MM8_EXTENDED_ROSTER_ENTRY = "ec8chars.bin";

/** Saved bodies are immutable wire backing, not another mutable runtime character store. */
struct MM8ExtendedCharacter {
    MM8ForkCharacterBinding binding;
    bool firstHirePaid = false; // First hire settled, including a definition with zero hiring cost.
    MM8CharacterRecord body;
    // Exactly92*68*3 opaque RGB bytes for each PRESENT beacon, empty for absent slots. No extra LOD entries.
    std::array<std::vector<uint8_t>, 5> beaconRgb;
};

enum class MM8BuffMetadataRole { NONE, POWER, OVERLAY };
/** Audited ordinary-cast provenance roles, independent of physical overlay handle ownership. */
MM8BuffMetadataRole mm8ExtendedBuffMetadataRole(PartyBuff buff);
/** Native Boon and Day of Protection use OVERLAY for two POWER banks. A validated receipt restores their neutral placeholder. */
MM8BuffMetadataRole mm8ExtendedBuffMetadataRole(PartyBuff buff, const SpellBuff &value, bool overlayIdentityReceipt = false);

struct MM8ExtendedBuffReceipt {
    std::string casterInstanceId; // Empty is the runtime external/reset source(-1).
    std::string powerInstanceId;
    std::string overlayInstanceId;
    bool operator==(const MM8ExtendedBuffReceipt &) const = default;
};

struct MM8ExtendedRoster {
    std::vector<MM8ExtendedCharacter> characters; // Saved storage bindings must densely cover50..50+count-1.
    std::vector<std::string> occupiedInstanceIds; // Authoritative occupied order1..5, including custom-only parties.
    std::array<MM8ExtendedBuffReceipt, 20> partyBuffs;
};

/** Copied resources for one COMPLETE supported native-compatible extra body, with no global title/table lookup. */
struct MM8ExtendedCharacterContext {
    mm8::PortraitRules portraits;
    MM8InventoryContext inventory;
    MM8CharacterPresentationContext presentation;
    MM8BeaconContext beacons;
};

/**
 * Version1/title8, at most16MiB. Checks all lengths, identities, dense saved storage, references, preview shapes and
 * exact EOF before publication. Raw character bytes stay lossless even if their later semantic projection refuses.
 * Native fifty identities are reserved. Definition/version compatibility is a separate explicit binding preflight.
 */
void encodeMM8ExtendedRoster(const MM8ExtendedRoster &state, GameTitle title, Blob *dst);
void decodeMM8ExtendedRoster(const Blob &bytes, GameTitle title, MM8ExtendedRoster *dst);
void validateMM8ExtendedRosterBindings(const MM8ExtendedRoster &state, std::span<const MM8ForkCharacterBinding> bindings);

/**
 * Composes progression, flags, attributes, conditions, appearance, recovery, resistances,27 personal buffs, usage,
 * inventory, presentation and beacons. Inline previews are CPU-only/lazy images. A failure preserves dst and sources.
 * Unowned RUNTIME legacy bonuses/physical resistance/FireSpike must be neutral; alchemy training has its fork owner.
 * Unnamed native bytes, including physical resistance index4 and opaque tails, remain lossless backing.
 * Custom recruitment never consumes a native quest-bit receipt. No live publication, callbacks or RNG.
 */
void applyMM8ExtendedCharacter(const MM8ExtendedCharacter &src, const MM8ExtendedCharacterContext &context, Character *dst);
void captureMM8ExtendedCharacter(const Character &src, const MM8ExtendedCharacter &original,
                                 const MM8ExtendedCharacterContext &context, MM8ExtendedCharacter *dst);
