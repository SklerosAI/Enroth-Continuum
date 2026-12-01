#include "MM8FreshPartyCapture.h"

#include <array>
#include <string>
#include <utility>

#include "Engine/Party.h"
#include "Engine/Snapshots/MM8BeaconResources.h"
#include "Engine/Snapshots/MM8CapturePreparation.h"
#include "Engine/Snapshots/MM8PartyFieldProjection.h"
#include "Engine/Snapshots/MM8SessionBacking.h"

#include "Utility/Exception.h"

static void requireFreshCaptureCapabilities(const Party &party) {
    for (const Character &character : party.pCharacters.roster()) {
        if (character._some_attack_bonus || character._melee_dmg_bonus || character._ranged_atk_bonus || character._ranged_dmg_bonus ||
            character.uFullHealthBonus || character._health_related || character.uFullManaBonus || character._mana_related ||
            character.sResPhysicalBase || character.sResPhysicalBonus || character.sResMagicBase || character.sResMagicBonus ||
            character.sResLightBase || character.sResLightBonus || character.sResDarkBase || character.sResDarkBonus ||
            character.architectAlchemyTraining || character.uNumFireSpikeCasts)
            throw Exception("MM8 first-session capture needs a native or versioned owner for nonneutral omitted character state");
    }
    for (HouseId house : party.monster_id_for_hunting.indices())
        if (party.monster_id_for_hunting[house] != MONSTER_INVALID || party.monster_for_hunting_killed[house] ||
            party.PartyTimes.bountyHuntNextGenTime[house].ticks() != 0)
            throw Exception("MM8 first-session capture needs explicit native bounty service ownership");
    if (party.arenaState != ARENA_STATE_INITIAL || party.arenaLevel != ARENA_LEVEL_INVALID || party.armageddon_timer ||
        party.armageddonDamage || party.armageddonForceCount || party.artifactCollectionInitialized ||
        party.architectRingClaimed || party.warlordRingClaimed || party.magisterRingClaimed)
        throw Exception("MM8 first-session capture needs explicit remaining service/effect or fork-state ownership");
    for (uint8_t wins : party.uNumArenaWins)
        if (wins)
            throw Exception("MM8 first-session capture needs native arena victory ownership");
}

MM8FreshPartyCapture captureMM8FreshParty(const Party &source, const mm8::PortraitRules &portraits,
    const MM8InventoryContext &inventory, const MM8CharacterPresentationContext &presentation,
    const MM8BeaconContext &beacons) {
    const MM8PartyRecord backing = retainMM8NewSessionBacking(source);
    requireFreshCaptureCapabilities(source);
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
    auto images = captureMM8BeaconResources(prepared->pCharacters);
    return {std::move(party), std::move(images)};
}
