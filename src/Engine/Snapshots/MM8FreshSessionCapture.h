#pragma once

#include <optional>
#include <vector>
#include <string>
#include <string_view>
#include <unordered_map>

#include "MM8FreshPartyCapture.h"
#include "MM8DateSchedule.h"
#include "MM8NpcResources.h"
#include "MM8OverlaySnapshot.h"
#include "MM8SessionRng.h"

class MM8MapEntityContext;
class MM8PartyServicesContext;
class EvtProgram;
class LodReader;
class Timer;
struct ActiveOverlayList;
namespace mm8 { class CustomRecruitCatalog; class ClassFormCatalog; class AppearanceCatalog; enum class EnhancedMinotaurPath; }

/** Explicit matching MM8 providers. No lookup through global resource registries during packet construction. */
struct MM8SessionResources {
    const mm8::PortraitRules &portraits;
    const MM8InventoryContext &inventory;
    const MM8CharacterPresentationContext &presentation;
    const MM8BeaconContext &beacons;
    const MM8NpcContext &npcs;
    const MM8OverlayContext &overlays;
    const LodReader &originalGames;
    MM8NpcDomains additionalNpcDomains = {};
    std::vector<Sizei> chestSizes = {};
    const MM8MapEntityContext *entities = nullptr;
    const MM8ForkContext *forkContext = nullptr; // Resource metadata only; session bodies use their saved/live instance bindings.
    const mm8::CustomRecruitCatalog *customRecruits = nullptr; // Copied definitions owned by the resource bundle.
    const mm8::ClassFormCatalog *classForms = nullptr; // Immutable copied class rules owned by the resource bundle.
    const mm8::AppearanceCatalog *appearances = nullptr; // Exact copied appearance/model providers, independently versioned.
    std::optional<mm8::EnhancedMinotaurPath> enhancedMinotaurDefaultPath; // Immutable selected native-family policy, not a live setting.
};

/** Derives the explicit native bounty target domain from matching copied map-entity definitions. No globals. */
MM8PartyServicesContext makeMM8SessionServicesContext(const MM8SessionResources &resources);

struct MM8FreshSessionSource {
    const Party &party;
    const Timer &clock;
    const ActiveOverlayList &overlays;
    const NPCStats &npcs;
    const GameplayRandomState &rng;
    const std::unordered_map<std::string, Blob> &mapDeltas;
    const EvtProgram &globalEvents;
    const EvtProgram &localEvents;
    std::string_view mapName;
    std::string_view saveTitle;
    const MM8DateSchedule &dates;
    const Blob *thumbnailPcx = nullptr; // Optional borrowed native 260x160 image; outer save owns its lifetime.
};

/**
 * Assembles all seven native owners, required PCXs, every supplied parked/current map and the versioned port RNG.
 * Requires the actual new-game receipt and the current first-session capability. Generated NPCs and
 * unowned progression refuse. Re-parses the completed envelope and inspects its detached owners before returning.
 * No IO, renderer calls, live parking or session publication. Complete map construction, callback ordering and
 * durable load/save admission remain outer gates. Additional bodies require copied definitions and the complete
 * ec8chars owner, paired atomically with its required producer feature. Registered forms require a complete
 * ec8forms owner over all retained identities. Their detached native serialization view retains provenance from
 * the original Party. Native-only output remains unchanged.
 */
MM8SaveEnvelope captureMM8FreshSession(const MM8FreshSessionSource &source, const MM8SessionResources &resources);

/**
 * Detached packet inspection for the currently covered first-session owners. Requires all matching providers and
 * every original base map's delta, checks native actor NPC links, and reconstructs covered Party/NPC/overlay/clock
 * and preview owners. This does not construct live maps or authorize native imports or save/load admission.
 */
void inspectMM8SessionPacket(const MM8SaveEnvelope &packet, const MM8SessionResources &resources);

/**
 * Re-captures a staged, imported-origin session over its original envelope and backing. Unknown entries/metadata
 * remain intact, current fields/images/maps/RNG replace their explicit owners, and absent native beacon PCXs are
 * removed only from their reserved native filename domain. Does not mint fresh provenance or write files.
 */
MM8SaveEnvelope captureMM8RetainedSession(const MM8FreshSessionSource &source, const MM8SessionResources &resources,
                                         const MM8SaveEnvelope &original);
