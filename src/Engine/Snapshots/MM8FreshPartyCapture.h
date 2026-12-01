#pragma once

#include <vector>

#include "Engine/MM8/MM8Portraits.h"

#include "MM8InventorySnapshot.h"
#include "MM8ForkState.h"
#include "MM8PartyRecord.h"
#include "MM8SaveEnvelope.h"

struct Party;
class MM8CharacterPresentationContext;
class MM8BeaconContext;
class MM8PartyServicesContext;

/** Current native/fork owner coverage. Unowned nonneutral progression must never silently disappear. */
void requireMM8SupportedPartyState(const Party &party);

struct MM8PartyCapture {
    MM8PartyRecord party;
    std::vector<MM8SaveEnvelopeFile> beaconImages;
    MM8ForkState fork;
};

/**
 * Captures all current supported Party/Character owners over the receipt minted at actual new-game reset.
 * Copies/quantizes coordinates, keeps all fifty records, binds current previews by retained identity and encodes
 * their PCX resources. Missing/imported/different-instance provenance refuses, never falls back to zero backing.
 * Known fields without an established native/fork owner must remain neutral before this first-session capability.
 *
 * The fresh seed's cached facet is native zero, following native map-load clearing. Complete session publication
 * must clear/recompute standing geometry after map construction. NPC/maps/clock/date/RNG and durable IO remain
 * outer transaction owners. This function cannot admit a standalone Party blob as a playable session.
 */
MM8PartyCapture captureMM8FreshParty(const Party &source, const mm8::PortraitRules &portraits,
    const MM8InventoryContext &inventory, const MM8CharacterPresentationContext &presentation,
    const MM8BeaconContext &beacons, const MM8ForkContext *forkContext = nullptr, const MM8PartyServicesContext *services = nullptr);

/** Current fields over the matching retained imported Party receipt, with all the same coverage/resource checks. */
MM8PartyCapture captureMM8RetainedParty(const Party &source, const mm8::PortraitRules &portraits,
    const MM8InventoryContext &inventory, const MM8CharacterPresentationContext &presentation,
    const MM8BeaconContext &beacons, const MM8ForkContext *forkContext = nullptr, const MM8PartyServicesContext *services = nullptr);
