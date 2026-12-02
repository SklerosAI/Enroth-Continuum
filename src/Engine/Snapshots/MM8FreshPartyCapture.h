#pragma once

#include <vector>
#include <memory>

#include "Engine/MM8/MM8Portraits.h"

#include "MM8InventorySnapshot.h"
#include "MM8ForkState.h"
#include "MM8ClassFormState.h"
#include "MM8AppearanceState.h"
#include "MM8PartyRecord.h"
#include "MM8SaveEnvelope.h"

struct Party;
class MM8CharacterPresentationContext;
class MM8BeaconContext;
class MM8PartyServicesContext;
class MM8SpriteCarrierContext;

/** Current native/fork owner coverage. Unowned nonneutral progression must never silently disappear. */
void requireMM8SupportedPartyState(const Party &party);

/**
 * Heap-owned native fifty-record view. Requires the explicit flag for any additional/empty-native roster, after
 * the complete required extension validates. Filters native occupancy, preserves every native body, and replaces
 * custom caster/POWER/OVERLAY identities with external/zero native placeholders according to audited roles.
 * The extension owns the removed references and authoritative occupied ID order. Source and globals stay intact.
 */
std::unique_ptr<Party> makeMM8NativePartyCoreView(const Party &source, bool allowEmptyNativeParty = false);

/**
 * Validated complete class/appearance owners plus a native serialization view. Only this preparation may clear copied refs.
 * Transaction-local snapshot: consume synchronously before changing any source body, occupancy or other owner.
 */
class MM8CharacterCaptureView {
 public:
    ~MM8CharacterCaptureView();
    const Party &shadow() const { return *_shadow; }
    const MM8ClassFormState &forms() const { return _forms; }
    const MM8AppearanceState &appearances() const { return _appearances; }
    void requireSource(const Party &source) const;

 private:
    friend std::unique_ptr<MM8CharacterCaptureView> prepareMM8CharacterCapture(const Party &, const mm8::ClassFormCatalog *, const mm8::AppearanceCatalog *);
    MM8CharacterCaptureView(const Party &source, MM8ClassFormState forms, MM8AppearanceState appearances, std::unique_ptr<Party> shadow);
    const Party *_source;
    MM8ClassFormState _forms;
    MM8AppearanceState _appearances;
    std::unique_ptr<Party> _shadow;
};

/** Validate original complete identities/provider first, then clear only copied refs. No provenance is minted. */
std::unique_ptr<MM8CharacterCaptureView> prepareMM8CharacterCapture(const Party &source, const mm8::ClassFormCatalog *classes,
    const mm8::AppearanceCatalog *appearances);

struct MM8PartyCapture {
    MM8PartyRecord party;
    std::vector<MM8SaveEnvelopeFile> beaconImages;
    MM8ForkState fork;
};

/**
 * Captures all current supported Party/Character owners over the receipt minted at actual new-game reset.
 * Copies/quantizes coordinates, keeps all fifty records, binds current previews by retained identity and encodes
 * their PCX resources. Missing/imported/different-instance provenance refuses, never falls back to zero backing.
 * Fork traits are captured from ALL original source bindings before constructing the native core view. Additional
 * character bodies and ID-based occupied/caster references require the separately validated extension and explicit
 * allowEmptyNativeParty flag. Known fields without a native/fork owner must remain neutral.
 *
 * The fresh seed's cached facet is native zero, following native map-load clearing. Complete session publication
 * must clear/recompute standing geometry after map construction. NPC/maps/clock/date/RNG and durable IO remain
 * outer transaction owners. This function cannot admit a standalone Party blob as a playable session.
 */
MM8PartyCapture captureMM8FreshParty(const Party &source, const mm8::PortraitRules &portraits,
    const MM8InventoryContext &inventory, const MM8CharacterPresentationContext &presentation,
    const MM8BeaconContext &beacons, const MM8ForkContext *forkContext = nullptr, const MM8PartyServicesContext *services = nullptr,
    bool allowEmptyNativeParty = false, const MM8SpriteCarrierContext *carrier = nullptr);

/** Current fields over the matching retained imported Party receipt, with all the same coverage/resource checks. */
MM8PartyCapture captureMM8RetainedParty(const Party &source, const mm8::PortraitRules &portraits,
    const MM8InventoryContext &inventory, const MM8CharacterPresentationContext &presentation,
    const MM8BeaconContext &beacons, const MM8ForkContext *forkContext = nullptr, const MM8PartyServicesContext *services = nullptr,
    bool allowEmptyNativeParty = false, const MM8SpriteCarrierContext *carrier = nullptr);

/** Class/appearance-aware whole-party capture retains provenance from original, never from its detached shadow view. */
MM8PartyCapture captureMM8CharacterFreshParty(const Party &original, const MM8CharacterCaptureView &view,
    const mm8::PortraitRules &portraits, const MM8InventoryContext &inventory,
    const MM8CharacterPresentationContext &presentation, const MM8BeaconContext &beacons,
    const MM8ForkContext &fork, const MM8PartyServicesContext &services, bool extended, const MM8SpriteCarrierContext &carrier);
MM8PartyCapture captureMM8CharacterRetainedParty(const Party &original, const MM8CharacterCaptureView &view,
    const mm8::PortraitRules &portraits, const MM8InventoryContext &inventory,
    const MM8CharacterPresentationContext &presentation, const MM8BeaconContext &beacons,
    const MM8ForkContext &fork, const MM8PartyServicesContext &services, bool extended, const MM8SpriteCarrierContext &carrier);
