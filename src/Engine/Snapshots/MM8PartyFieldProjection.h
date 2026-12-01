#pragma once

#include <memory>
#include <span>

#include "Engine/MM8/MM8Portraits.h"

#include "MM8InventorySnapshot.h"
#include "MM8PartyRecord.h"

struct Party;
class MM8CharacterPresentationContext;
class MM8BeaconContext;
struct MM8BeaconPreviews;
class MM8SpriteCarrierContext;

/**
 * Captures the supported current field groups directly from a detached/native-sized MM8 Party over explicit
 * original or fresh-only factory backing. Requires complete copied presentation/beacon bindings for all fifty
 * records. Strict integer coordinates remain the caller's capture-preparation responsibility.
 * Empty native occupancy requires allowEmptyNativeParty after validating a required extended roster owner.
 * This is not full session capability validation or permission to fabricate imported backing.
 */
MM8PartyRecord captureMM8PartyFieldGroups(const Party &party, const MM8PartyRecord &backing,
    const mm8::PortraitRules &portraits, const MM8InventoryContext &inventory,
    const MM8CharacterPresentationContext &presentation, const MM8BeaconContext &beacons,
    std::span<const MM8BeaconPreviews> previews, bool allowEmptyNativeParty = false, const MM8SpriteCarrierContext *carrier = nullptr);

/**
 * Detached composition of the audited native party and character field groups over original native backing.
 * Owns all fifty runtime records and their occupied order, independently of the live engine's title.
 *
 * This remains a partial field projection. Resistance and personal-buff bridges cover only their audited runtime
 * subsets and refuse unsupported representations. The resource-taking constructor also reconstructs all fifty
 * presentation/beacon groups with an explicit preview policy. The three-argument constructor retains those groups
 * raw-only. Remaining timers, map validation and full session resources are separate gates. This must not be
 * published as a playable Party or admitted as a session save.
 * No native new-game backing is fabricated. Future custom instances require extended ownership/persistence;
 * native capture refuses any roster shape other than the fifty original native records. An explicit empty-native
 * core is supported only after its required extended roster owner validates the authoritative occupied ID order.
 */
class MM8PartyFieldProjection {
 public:
    MM8PartyFieldProjection(const MM8PartyRecord &backing, const mm8::PortraitRules &portraits,
                            const MM8InventoryContext &inventoryContext, bool allowEmptyNativeParty = false, const MM8SpriteCarrierContext *carrier = nullptr);
    /** Adds all fifty presentation/beacon owners with explicit copied resources and stable native preview identities. */
    MM8PartyFieldProjection(const MM8PartyRecord &backing, const mm8::PortraitRules &portraits,
                            const MM8InventoryContext &inventoryContext, const MM8CharacterPresentationContext &presentation,
                            const MM8BeaconContext &beacons, std::span<const MM8BeaconPreviews> previews,
                            bool allowEmptyNativeParty = false, const MM8SpriteCarrierContext *carrier = nullptr);
    ~MM8PartyFieldProjection();
    MM8PartyFieldProjection(const MM8PartyFieldProjection &) = delete;
    MM8PartyFieldProjection &operator=(const MM8PartyFieldProjection &) = delete;

    Party &party();
    const Party &party() const;
    const MM8PartyRecord &originalBacking() const { return _backing; }

    /** Captures all fifty covered character groups, globals and represented item stores into a copy. Any refusal preserves this object. */
    MM8PartyRecord capture() const;

 private:
    std::unique_ptr<Party> _party;
    MM8PartyRecord _backing;
    mm8::PortraitRules _portraits;
    MM8InventoryContext _inventoryContext;
    bool _allowEmptyNativeParty;
    std::unique_ptr<MM8SpriteCarrierContext> _carrier;
    struct CharacterResources;
    std::unique_ptr<CharacterResources> _characterResources;
};
