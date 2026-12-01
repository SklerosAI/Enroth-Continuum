#include "MM8FreshPartyCapture.h"

#include <array>
#include <algorithm>
#include <string>
#include <utility>

#include "Engine/Party.h"
#include "Engine/Snapshots/MM8BeaconResources.h"
#include "Engine/Snapshots/MM8CapturePreparation.h"
#include "Engine/Snapshots/MM8PartyFieldProjection.h"
#include "Engine/Snapshots/MM8PartyServices.h"
#include "Engine/Snapshots/MM8SessionBacking.h"

#include "Utility/Exception.h"

void requireMM8SupportedPartyState(const Party &party) {
    if (party.pCharacters.gameTitle() != GameTitle::MM8 || party.pCharacters.rosterSize() != MM8PartyRecord::rosterSize)
        throw Exception("Native MM8 state coverage requires the original roster shape");
    for (const Character &character : party.pCharacters.roster()) {
        if (character._some_attack_bonus || character._melee_dmg_bonus || character._ranged_atk_bonus || character._ranged_dmg_bonus ||
            character.uFullHealthBonus || character._health_related || character.uFullManaBonus || character._mana_related ||
            character.sResPhysicalBase || character.sResPhysicalBonus ||
            character.uNumFireSpikeCasts)
            throw Exception("MM8 first-session capture needs a native or versioned owner for nonneutral omitted character state");
    }
    for (HouseId house : party.monster_id_for_hunting.indices())
        if (party.monster_id_for_hunting[house] != MONSTER_INVALID || party.monster_for_hunting_killed[house] ||
            party.PartyTimes.bountyHuntNextGenTime[house].ticks() != 0)
            throw Exception("MM8 first-session capture needs explicit native bounty service ownership");
    if (party.artifactCollectionInitialized || party.artifactCollectionVersion ||
        std::ranges::any_of(party.isArtifactCollected, [](bool value) { return value; }) ||
        std::ranges::any_of(party.isArtifactGenerated, [](bool value) { return value; }))
        throw Exception("MM8 first-session capture needs explicit remaining service/effect or fork-state ownership");
}

static MM8PartyCapture captureParty(const Party &source, const MM8PartyRecord &backing, const mm8::PortraitRules &portraits,
    const MM8InventoryContext &inventory, const MM8CharacterPresentationContext &presentation,
    const MM8BeaconContext &beacons, const MM8ForkContext *forkContext, const MM8PartyServicesContext *services) {
    requireMM8SupportedPartyState(source);
    auto prepared = prepareMM8CaptureCoordinates(source);
    std::array<MM8BeaconPreviews, MM8PartyRecord::rosterSize> previews;
    for (int roster = 0; roster < MM8PartyRecord::rosterSize; ++roster) {
        auto &preview = previews[roster];
        preview.policy = MM8BeaconPreviewPolicy::REQUIRE_LIVE;
        preview.characterIdentity = "mm8:roster-" + std::to_string(roster);
        for (int slot = 0; slot < 5; ++slot)
            if (const auto &beacon = prepared->pCharacters.rosterAt(roster).vBeacons[slot])
                preview.images[slot] = beacon->image;
    }
    auto party = captureMM8PartyFieldGroups(*prepared, backing, portraits, inventory, presentation, beacons, previews);
    const MM8PartyServicesContext neutralServices(GameTitle::MM8, {});
    captureMM8PartyServices(*prepared, party, services ? *services : neutralServices, &party);
    auto images = captureMM8BeaconResources(prepared->pCharacters);
    const auto nativeFork = makeMM8NativeForkContext();
    auto fork = captureMM8ForkState(*prepared, forkContext ? *forkContext : nativeFork);
    return {std::move(party), std::move(images), std::move(fork)};
}

MM8PartyCapture captureMM8FreshParty(const Party &source, const mm8::PortraitRules &portraits,
    const MM8InventoryContext &inventory, const MM8CharacterPresentationContext &presentation,
    const MM8BeaconContext &beacons, const MM8ForkContext *forkContext, const MM8PartyServicesContext *services) {
    return captureParty(source, retainMM8NewSessionBacking(source), portraits, inventory, presentation, beacons, forkContext, services);
}

MM8PartyCapture captureMM8RetainedParty(const Party &source, const mm8::PortraitRules &portraits,
    const MM8InventoryContext &inventory, const MM8CharacterPresentationContext &presentation,
    const MM8BeaconContext &beacons, const MM8ForkContext *forkContext, const MM8PartyServicesContext *services) {
    return captureParty(source, retainMM8ImportedSessionBacking(source), portraits, inventory, presentation, beacons, forkContext, services);
}
