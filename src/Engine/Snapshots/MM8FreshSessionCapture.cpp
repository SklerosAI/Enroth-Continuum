#include "MM8FreshSessionCapture.h"
#include "MM8SaveThumbnail.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "Engine/Evt/EvtProgram.h"
#include "Engine/Graphics/Overlays.h"
#include "Engine/Party.h"
#include "Engine/MM8/MM8CustomRecruits.h"
#include "Engine/MM8/MM8SessionCompatibility.h"
#include "Engine/Timer.h"

#include "MM8DateSchedule.h"
#include "MM8SpriteCarrier.h"
#include "MM8PartyContinuation.h"
#include "MM8ExtendedSession.h"
#include "MM8PartyServices.h"
#include "MM8MapEntityReferences.h"
#include "MM8BeaconResources.h"
#include "MM8SessionBacking.h"
#include "MM8SessionClock.h"
#include "MM8SessionHeader.h"
#include "MM8SessionSchema.h"
#include "MM8StagedSession.h"

#include "Utility/Exception.h"
#include "Library/Lod/LodReader.h"
#include "Utility/String/Ascii.h"

MM8PartyServicesContext makeMM8SessionServicesContext(const MM8SessionResources &resources) {
    if (!resources.entities)
        throw Exception("MM8 session services require copied native monster definitions");
    std::vector<MonsterId> monsters;
    for (const auto &monster : resources.entities->bindings().monsters)
        monsters.push_back(static_cast<MonsterId>(monster.id));
    return MM8PartyServicesContext(GameTitle::MM8, monsters);
}

void inspectMM8SessionPacket(const MM8SaveEnvelope &packet, const MM8SessionResources &resources) {
    Blob bytes;
    serialize(packet, &bytes);
    MM8StagedSession staged(bytes, resources);
}

template<class T>
static void append(std::vector<MM8SaveEnvelopeFile> *files, std::string name, const T &owner) {
    Blob bytes;
    serialize(owner, &bytes);
    files->push_back({std::move(name), std::move(bytes)});
}

static bool neutralNpc(const NPCData &npc) {
    return npc.name.empty() && npc.portraitId == 0 && npc.flags == NpcFlags() && npc.fame == 0 && npc.rep == 0 &&
        npc.house == HOUSE_INVALID && npc.profession == NPC_PROFESSION_NONE && npc.greetingIndex == 0 && !npc.canJoin &&
        npc.field_24 == 0 && npc.dialogue_1_evt_id == 0 && npc.dialogue_2_evt_id == 0 && npc.dialogue_3_evt_id == 0 &&
        npc.dialogue_4_evt_id == 0 && npc.dialogue_5_evt_id == 0 && npc.dialogue_6_evt_id == 0 && npc.sex == SEX_MALE &&
        npc.hasUsedAbility == 0 && npc.newsTopic == 0;
}

static void requireNpcCapability(const MM8FreshSessionSource &source) {
    // MM8's map preparation admits only its551 authored NPC links and never generates street NPCs. Its
    // recruit path owns retained characters, not the sibling-title two-hireling/profession bank. Native spell96
    // translates to Dark Grasp, so the legacy Sacrifice animation/status owner is also outside this title.
    // Preserve the explicit neutral-state fence; none of these foreign owners may be silently dropped.
    if (source.npcs.uNewlNPCBufPos != 0 || !std::ranges::all_of(source.npcs.pAdditionalNPC, neutralNpc) ||
        !std::ranges::all_of(source.party.pHirelings, neutralNpc) || source.party.hirelingScrollPosition != 0 ||
        !source.party.pHireling1Name.empty() || !source.party.pHireling2Name.empty())
        throw Exception("MM8 first-session capture needs separate generated/hireling ownership");
    for (const auto &sacrifice : source.party.pHirelingsSacrifice)
        if (sacrifice.inProgress || sacrifice.elapsedTime.ticks() || sacrifice.endTime.ticks())
            throw Exception("MM8 first-session capture needs separate hireling sacrifice ownership");
}


static MM8SpriteCarrierContext sourceCarrierContext(const MM8FreshSessionSource &source, const MM8SessionResources &resources) {
    if (!resources.entities)
        throw Exception("MM8 carrier capture needs copied current-map resources");
    const auto baseName = ascii::toLower(source.mapName);
    const auto deltaName = baseName.substr(0, baseName.size() - 3) + (baseName.ends_with(".blv") ? "dlv" : "ddm");
    const auto map = source.mapDeltas.find(deltaName);
    if (map == source.mapDeltas.end())
        throw Exception("MM8 capture is missing its current-map delta");
    const auto &objects = *resources.entities;
    // This preliminary raw record carries only exact flags/index for context validation, never source provenance.
    auto seed = retainMM8SessionPacket(source.party);
    MM8PartyRecord raw = seed ? MM8PartyRecord(seed->read("party.bin")) : retainMM8NewSessionBacking(source.party);
    auto fields = readMM8PartyContinuation(raw);
    fields.partyFlags = static_cast<uint32_t>(std::to_underlying(source.party.uFlags));
    fields.carriedSpriteIndex = source.party.mm8CarriedSpriteIndex;
    replaceMM8PartyContinuation(fields, &raw);
    return makeMM8SpriteCarrierContext(raw, baseName, resources.originalGames.read(baseName), map->second, objects);
}

MM8SaveEnvelope captureMM8FreshSession(const MM8FreshSessionSource &source, const MM8SessionResources &resources) {
    const auto &dates = source.dates;
    validateMM8DateScheduleForRuntime(dates, source.party.playing_time.ticks());
    requireNpcCapability(source);
    const auto services = makeMM8SessionServicesContext(resources);
    const auto carrier = sourceCarrierContext(source, resources);
    const bool activeCarrier = bool(source.party.uFlags & static_cast<PartyFlag>(0x800));
    const bool extended = source.party.pCharacters.rosterSize() > 50;
    const bool classOwner = std::ranges::any_of(source.party.pCharacters.roster(), [](const Character &character) {
        return character.mm8ClassForm.has_value();
    });
    const bool appearanceOwner = std::ranges::any_of(source.party.pCharacters.roster(), [](const Character &character) {
        return character.mm8Appearance.has_value() || character.mm8PreviousAppearance.has_value();
    });
    if (classOwner && !resources.classForms)
        throw mm8::SessionCompatibilityError("MM8 class capture requires its copied class provider");
    std::unique_ptr<MM8CharacterCaptureView> characterView;
    if (classOwner || appearanceOwner)
        characterView = prepareMM8CharacterCapture(source.party, classOwner ? resources.classForms : nullptr, resources.appearances);
    const Party &bodySource = characterView ? characterView->shadow() : source.party;
    std::optional<MM8ExtendedRoster> extra;
    if (extended) {
        if (!resources.customRecruits)
            throw Exception("MM8 extended session capture requires copied custom definitions");
        // The exact ORIGINAL reset receipt must precede any use of an immutable fresh definition template.
        (void)retainMM8NewSessionBacking(source.party);
        extra = captureMM8FreshAdditionalCharacters(bodySource, *resources.customRecruits,
            {resources.portraits, resources.inventory, resources.presentation, resources.beacons});
    }
    const MM8ForkContext forkContext(GameTitle::MM8, source.party.pCharacters.mm8Bindings());
    auto party = characterView ? captureMM8CharacterFreshParty(source.party, *characterView, resources.portraits, resources.inventory,
        resources.presentation, resources.beacons, forkContext, services, extended, carrier) :
        captureMM8FreshParty(source.party, resources.portraits, resources.inventory,
            resources.presentation, resources.beacons, &forkContext, &services, extended, &carrier);
    auto npc = captureMM8NewSessionNpcs(resources.npcs, source.npcs);
    const auto clock = captureMM8SessionClockPortRebased(source.clock, makeFreshMM8SessionClock());
    const auto header = makeFreshMM8SessionHeader(source.saveTitle, source.mapName, source.party.playing_time.ticks());
    MM8OverlayRecord overlays(Blob::fromString(std::string(MM8OverlayRecord::byteSize, '\0')));
    captureMM8Overlays(source.overlays, overlays, resources.overlays, &overlays);
    std::vector<MM8SaveEnvelopeFile> files = std::move(party.beaconImages);
    if (source.thumbnailPcx) {
        (void)decodeMM8SaveThumbnail(*source.thumbnailPcx);
        files.push_back({std::string(MM8_SAVE_THUMBNAIL_ENTRY), Blob::share(*source.thumbnailPcx)});
    }
    append(&files, "party.bin", party.party);
    append(&files, "header.bin", header);
    append(&files, "clock.bin", clock);
    append(&files, "schedule.bin", dates);
    files.push_back({"overlay.bin", Blob::fromString(std::string(reinterpret_cast<const char *>(overlays.bytes().data()), overlays.bytes().size()))});
    files.push_back({"npcdata.bin", Blob::fromString(std::string(reinterpret_cast<const char *>(npc.npcBytes().data()), npc.npcBytes().size()))});
    files.push_back({"npcgroup.bin", Blob::fromString(std::string(reinterpret_cast<const char *>(npc.groupBytes().data()), npc.groupBytes().size()))});
    Blob rng;
    encodeMM8SessionRng(source.rng, GameTitle::MM8, &rng);
    files.push_back({std::string(MM8_SESSION_RNG_ENTRY), std::move(rng)});
    Blob fork;
    encodeMM8ForkState(party.fork, GameTitle::MM8, &fork);
    files.push_back({std::string(MM8_FORK_STATE_ENTRY), std::move(fork)});
    if (extra) {
        Blob bytes;
        encodeMM8ExtendedRoster(*extra, GameTitle::MM8, &bytes);
        files.push_back({std::string(MM8_EXTENDED_ROSTER_ENTRY), std::move(bytes)});
    }
    if (classOwner) {
        Blob forms;
        encodeMM8ClassFormState(characterView->forms(), GameTitle::MM8, &forms);
        files.push_back({std::string(MM8_CLASS_FORM_STATE_ENTRY), std::move(forms)});
    }
    if (appearanceOwner) {
        Blob appearances;
        encodeMM8AppearanceState(characterView->appearances(), GameTitle::MM8, &appearances);
        files.push_back({std::string(MM8_APPEARANCE_STATE_ENTRY), std::move(appearances)});
    }
    const bool largeEnvelope = files.size() + 1 + source.mapDeltas.size() > 300;
    files.push_back({std::string(MM8_SESSION_SCHEMA_ENTRY),
        makeMM8SessionSchema(GameTitle::MM8, extended, activeCarrier, classOwner, appearanceOwner, largeEnvelope,
                             party.fork.collection.initialized, !party.fork.storage.empty())});
    for (const auto &[name, bytes] : source.mapDeltas) {
        if (!name.ends_with(".ddm") && !name.ends_with(".dlv"))
            throw Exception("MM8 parked map owner contains a non-delta resource");
        files.push_back({name, Blob::share(bytes)});
    }
    MM8SaveEnvelope result;
    buildMM8SaveEnvelope(files, &result, MM8SaveOutputPolicy::PORT_SESSION);
    Blob bytes;
    serialize(result, &bytes);
    MM8SaveEnvelope reparsed;
    deserialize(bytes, &reparsed);
    inspectMM8SessionPacket(reparsed, resources);
    return reparsed;
}

MM8SaveEnvelope captureMM8RetainedSession(const MM8FreshSessionSource &source, const MM8SessionResources &resources,
                                         const MM8SaveEnvelope &original) {
    requireNpcCapability(source);
    requireMM8ImportedSessionPacket(source.party, original);
    const auto carrier = sourceCarrierContext(source, resources);
    const bool activeCarrier = bool(source.party.uFlags & static_cast<PartyFlag>(0x800));
    const auto features = readMM8SessionOwnerFeatures(original);
    const bool extended = source.party.pCharacters.rosterSize() > 50;
    const bool classOwner = features.requiresClassForms || std::ranges::any_of(source.party.pCharacters.roster(), [](const Character &character) {
        return character.mm8ClassForm.has_value();
    });
    const bool appearanceOwner = features.requiresAppearances || std::ranges::any_of(source.party.pCharacters.roster(), [](const Character &character) {
        return character.mm8Appearance.has_value() || character.mm8PreviousAppearance.has_value();
    });
    if (classOwner && !resources.classForms)
        throw mm8::SessionCompatibilityError("MM8 class capture requires its copied class provider");
    std::unique_ptr<MM8CharacterCaptureView> characterView;
    if (classOwner || appearanceOwner)
        characterView = prepareMM8CharacterCapture(source.party, classOwner ? resources.classForms : nullptr, resources.appearances);
    const Party &bodySource = characterView ? characterView->shadow() : source.party;
    if (features.requiresExtendedRoster != extended)
        throw Exception("MM8 retained capture cannot add or remove a required additional-body owner");
    std::optional<MM8ExtendedRoster> extra;
    if (extended) {
        if (!resources.customRecruits)
            throw Exception("MM8 retained extended session needs its copied definition provider");
        MM8ExtendedRoster previous;
        decodeMM8ExtendedRoster(original.read(MM8_EXTENDED_ROSTER_ENTRY), GameTitle::MM8, &previous);
        extra = captureMM8RetainedAdditionalCharacters(bodySource, previous, *resources.customRecruits,
            {resources.portraits, resources.inventory, resources.presentation, resources.beacons});
    }
    const MM8ForkContext forkContext(GameTitle::MM8, source.party.pCharacters.mm8Bindings());
    auto oldFork = makeMM8NeutralForkState(forkContext);
    if (std::ranges::any_of(original.entries(), [](const auto &entry) {
        return ascii::noCaseEquals(entry.name, MM8_FORK_STATE_ENTRY);
    }))
        decodeMM8ForkState(original.read(MM8_FORK_STATE_ENTRY), GameTitle::MM8, &oldFork);
    validateMM8ForkBindings(oldFork, forkContext, source.party.pCharacters.rosterSize());
    const auto retained = retainMM8ImportedSessionBacking(source.party);
    const MM8PartyRecord originalParty(original.read("party.bin"));
    if (!std::ranges::equal(retained.bytes(), originalParty.bytes()))
        throw Exception("MM8 original envelope differs from the installed imported-session receipt");
    const auto services = makeMM8SessionServicesContext(resources);
    auto party = characterView ? captureMM8CharacterRetainedParty(source.party, *characterView, resources.portraits, resources.inventory,
        resources.presentation, resources.beacons, forkContext, services, extended, carrier) :
        captureMM8RetainedParty(source.party, resources.portraits, resources.inventory,
            resources.presentation, resources.beacons, &forkContext, &services, extended, &carrier);
    const auto &dates = source.dates;
    validateMM8DateScheduleForRuntime(dates, source.party.playing_time.ticks());
    MM8NpcBacking npc(original.read("npcdata.bin"), original.read("npcgroup.bin"));
    MM8NpcState npcs;
    applyMM8NpcState(npc, resources.npcs, &npcs);
    npcs.records = source.npcs.pNPCData;
    npcs.groups = source.npcs.pGroups;
    captureMM8NpcState(npcs, &npc);
    MM8SessionClock originalClock;
    deserialize(original.read("clock.bin"), &originalClock);
    const auto clock = captureMM8SessionClockPortRebased(source.clock, originalClock);
    MM8SessionHeader header;
    deserialize(original.read("header.bin"), &header);
    header.setTitle(source.saveTitle);
    header.setMapName(source.mapName);
    header.setPlayingTimeTicks(source.party.playing_time.ticks());
    MM8OverlayRecord overlays(original.read("overlay.bin"));
    captureMM8Overlays(source.overlays, overlays, resources.overlays, &overlays);
    Blob originalBytes;
    serialize(original, &originalBytes);
    MM8SaveEnvelope result;
    deserialize(originalBytes, &result);
    std::vector<MM8SaveEnvelopeFile> files;
    if (source.thumbnailPcx) {
        (void)decodeMM8SaveThumbnail(*source.thumbnailPcx);
        files.push_back({std::string(MM8_SAVE_THUMBNAIL_ENTRY), Blob::share(*source.thumbnailPcx)});
    }
    append(&files, "party.bin", party.party);
    append(&files, "header.bin", header);
    append(&files, "clock.bin", clock);
    append(&files, "schedule.bin", dates);
    files.push_back({"overlay.bin", Blob::fromString(std::string(reinterpret_cast<const char *>(overlays.bytes().data()), overlays.bytes().size()))});
    files.push_back({"npcdata.bin", Blob::fromString(std::string(reinterpret_cast<const char *>(npc.npcBytes().data()), npc.npcBytes().size()))});
    files.push_back({"npcgroup.bin", Blob::fromString(std::string(reinterpret_cast<const char *>(npc.groupBytes().data()), npc.groupBytes().size()))});
    Blob rng;
    encodeMM8SessionRng(source.rng, GameTitle::MM8, &rng);
    files.push_back({std::string(MM8_SESSION_RNG_ENTRY), std::move(rng)});
    Blob fork;
    encodeMM8ForkState(party.fork, GameTitle::MM8, &fork);
    files.push_back({std::string(MM8_FORK_STATE_ENTRY), std::move(fork)});
    if (extra) {
        Blob bytes;
        encodeMM8ExtendedRoster(*extra, GameTitle::MM8, &bytes);
        files.push_back({std::string(MM8_EXTENDED_ROSTER_ENTRY), std::move(bytes)});
    }
    if (classOwner) {
        Blob forms;
        encodeMM8ClassFormState(characterView->forms(), GameTitle::MM8, &forms);
        files.push_back({std::string(MM8_CLASS_FORM_STATE_ENTRY), std::move(forms)});
    }
    if (appearanceOwner) {
        Blob appearances;
        encodeMM8AppearanceState(characterView->appearances(), GameTitle::MM8, &appearances);
        files.push_back({std::string(MM8_APPEARANCE_STATE_ENTRY), std::move(appearances)});
    }
    files.push_back({std::string(MM8_SESSION_SCHEMA_ENTRY), makeMM8SessionSchema(GameTitle::MM8, extended, activeCarrier, classOwner, appearanceOwner, false,
        party.fork.collection.initialized, !party.fork.storage.empty())});
    for (const auto &entry : original.entries())
        if ((entry.name.ends_with(".ddm") || entry.name.ends_with(".dlv")) && !source.mapDeltas.contains(ascii::toLower(entry.name)))
            throw Exception("MM8 retained capture cannot silently omit a parked map owner");
    for (const auto &[name, bytes] : source.mapDeltas) {
        if (!name.ends_with(".ddm") && !name.ends_with(".dlv"))
            throw Exception("MM8 retained map owner contains a non-delta resource");
        files.push_back({name, Blob::share(bytes)});
    }
    for (int roster = 0; roster < MM8PartyRecord::rosterSize; ++roster) {
        for (int slot = 0; slot < 5; ++slot) {
            const auto name = mm8NativeBeaconImageName(roster, slot);
            const bool present = std::ranges::any_of(party.beaconImages, [&](const auto &image) { return image.name == name; });
            const bool exists = std::ranges::any_of(result.entries(), [&](const auto &entry) { return ascii::noCaseEquals(entry.name, name); });
            if (!present && exists)
                result.removeOwnedOptional(name, MM8SaveOutputPolicy::PORT_SESSION);
        }
    }
    for (const auto &image : party.beaconImages)
        result.upsert(image.name, Blob::share(image.bytes), MM8SaveOutputPolicy::PORT_SESSION);
    for (auto &file : files)
        result.upsert(file.name, std::move(file.bytes), MM8SaveOutputPolicy::PORT_SESSION);
    result.upsert(MM8_SESSION_SCHEMA_ENTRY,
        makeMM8SessionSchema(GameTitle::MM8, extended, activeCarrier, classOwner, appearanceOwner, result.entries().size() > 300,
                             party.fork.collection.initialized, !party.fork.storage.empty()),
        MM8SaveOutputPolicy::PORT_SESSION);
    inspectMM8SessionPacket(result, resources);
    return result;
}
