#include "MM8FreshPartyCapture.h"

#include <array>
#include <memory>
#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "Engine/Party.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/Snapshots/MM8BeaconResources.h"
#include "Engine/Snapshots/MM8CapturePreparation.h"
#include "Engine/Snapshots/MM8ExtendedRoster.h"
#include "Engine/Snapshots/MM8PartyFieldProjection.h"
#include "Engine/Snapshots/MM8PartyServices.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/MM8/MM8SessionCompatibility.h"

#include "Utility/Exception.h"

void requireMM8SupportedPartyState(const Party &party) {
    if (party.pCharacters.gameTitle() != GameTitle::MM8 || party.pCharacters.rosterSize() < MM8PartyRecord::rosterSize)
        throw Exception("MM8 state coverage requires all original native records");
    // The supported MM8 producers never set the legacy attack/vital bonus bytes or physical-resistance
    // pair: native MM8 vitals use class/skill/item rules, and Fire Spike counts live retained-source sprites.
    // MM6/MM7 snapshot import can set these members, so foreign state must refuse instead of disappearing.
    // Registered class/appearance owners are validated and removed from the detached native shadow separately.
    for (const Character &character : party.pCharacters.roster()) {
        if (character.mm8ClassForm || character.mm8Appearance || character.mm8PreviousAppearance ||
            character._some_attack_bonus || character._melee_dmg_bonus || character._ranged_atk_bonus || character._ranged_dmg_bonus ||
            character.uFullHealthBonus || character._health_related || character.uFullManaBonus || character._mana_related ||
            character.sResPhysicalBase || character.sResPhysicalBonus ||
            character.uNumFireSpikeCasts)
            throw Exception("MM8 first-session capture needs a native or versioned owner for nonneutral omitted character state");
    }
    // These are sibling-title containers. MM8 owns five mm8BountyBoards,43 mm8GeneratedArtifacts and its
    // versioned mm8ArtifactCollection; accepting the legacy containers would silently discard contamination.
    for (HouseId house : party.monster_id_for_hunting.indices())
        if (party.monster_id_for_hunting[house] != MONSTER_INVALID || party.monster_for_hunting_killed[house] ||
            party.PartyTimes.bountyHuntNextGenTime[house].ticks() != 0)
            throw Exception("MM8 first-session capture needs explicit native bounty service ownership");
    if (party.artifactCollectionInitialized || party.artifactCollectionVersion ||
        std::ranges::any_of(party.isArtifactCollected, [](bool value) { return value; }) ||
        std::ranges::any_of(party.isArtifactGenerated, [](bool value) { return value; }))
        throw Exception("MM8 first-session capture needs explicit remaining service/effect or fork-state ownership");
}

static void restrictToNativeCore(Party *party, bool allowEmptyNativeParty) {
    const size_t fullRosterSize = party->pCharacters.rosterSize();
    if (fullRosterSize > MM8PartyRecord::rosterSize && !allowEmptyNativeParty)
        throw Exception("MM8 additional characters need a validated required extension before native core capture");
    auto native = party->pCharacters.nativeMM8View();
    if (native.empty() && !allowEmptyNativeParty)
        throw Exception("Empty MM8 native occupancy needs a validated required extension");
    for (int slot = 0; slot < 20; ++slot) {
        const auto key = static_cast<PartyBuff>(slot);
        auto &buff = party->pPartyBuffs[key];
        const auto role = mm8ExtendedBuffMetadataRole(key, buff);
        if (buff.caster >= MM8PartyRecord::rosterSize) {
            if (static_cast<size_t>(buff.caster) >= fullRosterSize)
                throw Exception("MM8 native core caster has no retained custom instance");
            buff.caster = -1;
        }
        // These words encode roster+1 only for their audited metadata roles. Real damage/drain powers and
        // physical overlay handles in other roles must never be mistaken for custom character references.
        if (role == MM8BuffMetadataRole::POWER && buff.power > MM8PartyRecord::rosterSize) {
            if (buff.power > fullRosterSize)
                throw Exception("MM8 native core POWER metadata has no retained custom instance");
            buff.power = 0;
        }
        if (role == MM8BuffMetadataRole::OVERLAY && buff.overlayId > MM8PartyRecord::rosterSize) {
            if (buff.overlayId > fullRosterSize)
                throw Exception("MM8 native core OVERLAY metadata has no retained custom instance");
            buff.overlayId = 0;
        }
    }
    party->pCharacters = std::move(native);
    party->setActiveCharacterIndex(-1); // Native selected-character policy is a separate session/UI owner.
}

std::unique_ptr<Party> makeMM8NativePartyCoreView(const Party &source, bool allowEmptyNativeParty) {
    requireMM8SupportedPartyState(source);
    auto result = std::make_unique<Party>(source);
    restrictToNativeCore(result.get(), allowEmptyNativeParty);
    return result;
}

static MM8PartyCapture captureParty(const Party &source, const MM8PartyRecord &backing, const mm8::PortraitRules &portraits,
    const MM8InventoryContext &inventory, const MM8CharacterPresentationContext &presentation,
    const MM8BeaconContext &beacons, const MM8ForkContext *forkContext, const MM8PartyServicesContext *services,
    bool allowEmptyNativeParty, const MM8SpriteCarrierContext *carrier) {
    requireMM8SupportedPartyState(source);
    auto prepared = prepareMM8CaptureCoordinates(source);
    const auto nativeFork = makeMM8NativeForkContext();
    auto fork = captureMM8ForkState(*prepared, forkContext ? *forkContext : nativeFork);
    restrictToNativeCore(prepared.get(), allowEmptyNativeParty);
    std::array<MM8BeaconPreviews, MM8PartyRecord::rosterSize> previews;
    for (int roster = 0; roster < MM8PartyRecord::rosterSize; ++roster) {
        auto &preview = previews[roster];
        preview.policy = MM8BeaconPreviewPolicy::REQUIRE_LIVE;
        preview.characterIdentity = "mm8:roster-" + std::to_string(roster);
        for (int slot = 0; slot < 5; ++slot)
            if (const auto &beacon = prepared->pCharacters.rosterAt(roster).vBeacons[slot])
                preview.images[slot] = beacon->image;
    }
    auto party = captureMM8PartyFieldGroups(*prepared, backing, portraits, inventory, presentation, beacons, previews, allowEmptyNativeParty, carrier);
    const MM8PartyServicesContext neutralServices(GameTitle::MM8, {});
    captureMM8PartyServices(*prepared, party, services ? *services : neutralServices, &party);
    auto images = captureMM8BeaconResources(prepared->pCharacters);
    return {std::move(party), std::move(images), std::move(fork)};
}

MM8PartyCapture captureMM8FreshParty(const Party &source, const mm8::PortraitRules &portraits,
    const MM8InventoryContext &inventory, const MM8CharacterPresentationContext &presentation,
    const MM8BeaconContext &beacons, const MM8ForkContext *forkContext, const MM8PartyServicesContext *services,
    bool allowEmptyNativeParty, const MM8SpriteCarrierContext *carrier) {
    // Retain from the ORIGINAL full Party instance before any detached/native view is made.
    return captureParty(source, retainMM8NewSessionBacking(source), portraits, inventory, presentation, beacons, forkContext, services, allowEmptyNativeParty, carrier);
}

MM8PartyCapture captureMM8RetainedParty(const Party &source, const mm8::PortraitRules &portraits,
    const MM8InventoryContext &inventory, const MM8CharacterPresentationContext &presentation,
    const MM8BeaconContext &beacons, const MM8ForkContext *forkContext, const MM8PartyServicesContext *services,
    bool allowEmptyNativeParty, const MM8SpriteCarrierContext *carrier) {
    return captureParty(source, retainMM8ImportedSessionBacking(source), portraits, inventory, presentation, beacons, forkContext, services, allowEmptyNativeParty, carrier);
}

MM8CharacterCaptureView::MM8CharacterCaptureView(const Party &source, MM8ClassFormState forms,
    MM8AppearanceState appearances, std::unique_ptr<Party> shadow)
    : _source(&source), _forms(std::move(forms)), _appearances(std::move(appearances)), _shadow(std::move(shadow)) {}

MM8CharacterCaptureView::~MM8CharacterCaptureView() = default;

void MM8CharacterCaptureView::requireSource(const Party &source) const {
    if (&source != _source || source.pCharacters.gameTitle() != GameTitle::MM8 ||
        source.pCharacters.rosterSize() != _forms.characters.size())
        throw Exception("MM8 character capture view belongs to another complete Party");
    for (size_t i = 0; i < _forms.characters.size(); ++i) {
        const auto &row = _forms.characters[i];
        const auto &appearance = _appearances.characters[i];
        const auto &binding = source.pCharacters.mm8BindingForRoster(i);
        const auto &saved = _shadow->pCharacters.mm8BindingForRoster(i);
        const auto &character = source.pCharacters.rosterAt(i);
        if (binding.instanceId != row.instanceId || binding.definitionId != saved.definitionId ||
            binding.definitionVersion != saved.definitionVersion || binding.rosterIndex != saved.rosterIndex ||
            mm8::nativeClass(character.classType) != row.nativeShadow || character.mm8ClassForm != row.form ||
            character.uCurrentFace != appearance.current.nativeShadow || character.uPrevFace != appearance.previous.nativeShadow ||
            character.mm8Appearance != appearance.current.selection || character.mm8PreviousAppearance != appearance.previous.selection)
            throw Exception("MM8 character capture view has stale character/class/appearance identities");
    }
}

std::unique_ptr<MM8CharacterCaptureView> prepareMM8CharacterCapture(const Party &source,
    const mm8::ClassFormCatalog *classes, const mm8::AppearanceCatalog *appearances) {
    const MM8ForkContext fork(GameTitle::MM8, source.pCharacters.mm8Bindings());
    MM8ClassFormState state;
    MM8AppearanceState looks;
    std::vector<MM8ClassFormBodyBinding> bodies;
    std::vector<MM8AppearanceBodyBinding> faces;
    for (size_t i = 0; i < source.pCharacters.rosterSize(); ++i) {
        const auto &character = source.pCharacters.rosterAt(i);
        const auto shadow = mm8::nativeClass(character.classType);
        if (!shadow)
            throw Exception("MM8 character capture has a non-native class shadow");
        const auto &binding = source.pCharacters.mm8BindingForRoster(i);
        state.characters.push_back({binding.instanceId, *shadow, character.mm8ClassForm});
        bodies.push_back({binding.instanceId, *shadow});
        looks.characters.push_back({binding.instanceId, {character.uCurrentFace, character.mm8Appearance},
            {character.uPrevFace, character.mm8PreviousAppearance}});
        faces.push_back({binding.instanceId, character.uCurrentFace, character.uPrevFace});
    }
    validateMM8ClassFormBodyBindings(state, fork, bodies);
    const bool customClasses = std::ranges::any_of(state.characters, [](const auto &row) {
        return row.form.has_value();
    });
    if (classes) {
        requireMM8ClassFormResources(state, classes);
    } else if (customClasses) {
        throw mm8::SessionCompatibilityError("MM8 character capture requires its selected class provider");
    }
    validateMM8AppearanceBodyBindings(looks, fork, faces);
    requireMM8AppearanceResources(looks, appearances);
    auto shadow = std::make_unique<Party>(source);
    for (auto &character : shadow->pCharacters.roster()) {
        character.mm8ClassForm.reset();
        character.mm8Appearance.reset();
        character.mm8PreviousAppearance.reset();
    }
    requireMM8SupportedPartyState(*shadow);
    return std::unique_ptr<MM8CharacterCaptureView>(new MM8CharacterCaptureView(source, std::move(state), std::move(looks), std::move(shadow)));
}

MM8PartyCapture captureMM8CharacterFreshParty(const Party &original, const MM8CharacterCaptureView &view,
    const mm8::PortraitRules &portraits, const MM8InventoryContext &inventory,
    const MM8CharacterPresentationContext &presentation, const MM8BeaconContext &beacons,
    const MM8ForkContext &fork, const MM8PartyServicesContext &services, bool extended, const MM8SpriteCarrierContext &carrier) {
    const auto backing = retainMM8NewSessionBacking(original);
    view.requireSource(original);
    return captureParty(view.shadow(), backing, portraits, inventory, presentation, beacons, &fork, &services, extended, &carrier);
}

MM8PartyCapture captureMM8CharacterRetainedParty(const Party &original, const MM8CharacterCaptureView &view,
    const mm8::PortraitRules &portraits, const MM8InventoryContext &inventory,
    const MM8CharacterPresentationContext &presentation, const MM8BeaconContext &beacons,
    const MM8ForkContext &fork, const MM8PartyServicesContext &services, bool extended, const MM8SpriteCarrierContext &carrier) {
    const auto backing = retainMM8ImportedSessionBacking(original);
    view.requireSource(original);
    return captureParty(view.shadow(), backing, portraits, inventory, presentation, beacons, &fork, &services, extended, &carrier);
}
