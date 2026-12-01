#include "MM8FreshSessionCapture.h"

#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "Engine/Evt/EvtProgram.h"
#include "Engine/Graphics/Overlays.h"
#include "Engine/Party.h"
#include "Engine/Timer.h"

#include "CompositeSnapshots.h"
#include "MM8BeaconResources.h"
#include "MM8DateSchedule.h"
#include "MM8PartyFieldProjection.h"
#include "MM8PartyGlobals.h"
#include "MM8SessionClock.h"
#include "MM8SessionHeader.h"

#include "Library/Lod/LodReader.h"
#include "Library/LodFormats/LodFormats.h"
#include "Library/Snapshots/SnapshotSerialization.h"

#include "Utility/Exception.h"

static bool usesDateOpcodes(const EvtProgram &program) {
    // enumerateTriggers currently has a non-const interface but only reads its event table.
    EvtProgram copy = program;
    return !copy.enumerateTriggers(EVENT_OnDateTimer).empty() || !copy.enumerateTriggers(EVENT_EnableDateTimer).empty();
}

static void inspectMaps(const MM8SaveEnvelope &packet, const MM8SessionResources &resources, std::string_view currentMap, int64_t playingTime) {
    bool currentFound = false;
    size_t count = 0;
    for (const std::string &baseName : resources.originalGames.ls()) {
        const bool indoor = baseName.ends_with(".blv");
        if (!indoor && !baseName.ends_with(".odm"))
            continue;
        const auto deltaName = baseName.substr(0, baseName.size() - 3) + (indoor ? "dlv" : "ddm");
        const Blob deltaBytes = lod::decodeMaybeCompressed(packet.read(deltaName));
        const Blob baseBytes = lod::decodeMaybeCompressed(resources.originalGames.read(baseName));
        auto checkActors = [](const auto &actors) {
            for (const auto &actor : actors)
                if (actor.npcId < 0 || static_cast<size_t>(actor.npcId) >= MM8NpcBacking::npcCount)
                    throw Exception("MM8 session map contains an unowned generated/custom NPC link");
        };
        if (indoor) {
            auto base = std::make_unique<IndoorLocation_MM8>();
            auto delta = std::make_unique<IndoorDelta_MM8>();
            deserialize(baseBytes, base.get());
            deserialize(deltaBytes, delta.get(), tags::context(static_cast<const IndoorLocation_MM7 &>(*base)));
            validateMM8MapDelta(*base, *delta, resources.inventory, resources.chestSizes);
            checkActors(delta->actors);
            if (baseName == currentMap && delta->lastVisitTime != playingTime)
                throw Exception("MM8 current map delta has not been stamped at this capture boundary");
        } else {
            auto base = std::make_unique<OutdoorLocation_MM8>();
            auto delta = std::make_unique<OutdoorDelta_MM8>();
            deserialize(baseBytes, base.get());
            deserialize(deltaBytes, delta.get(), tags::context(static_cast<const OutdoorLocation_MM7 &>(*base)));
            validateMM8MapDelta(*base, *delta, resources.inventory, resources.chestSizes);
            checkActors(delta->actors);
            if (baseName == currentMap && delta->lastVisitTime != playingTime)
                throw Exception("MM8 current map delta has not been stamped at this capture boundary");
        }
        currentFound |= baseName == currentMap;
        ++count;
    }
    if (!currentFound || !count)
        throw Exception("MM8 session header has no matching original base map");
    for (const auto &entry : packet.entries()) {
        if (!entry.name.ends_with(".ddm") && !entry.name.ends_with(".dlv"))
            continue;
        const auto baseName = entry.name.substr(0, entry.name.size() - 3) + (entry.name.ends_with(".dlv") ? "blv" : "odm");
        if (!resources.originalGames.exists(baseName))
            throw Exception("MM8 session delta has no explicitly supplied base map");
    }
}

void inspectMM8SessionPacket(const MM8SaveEnvelope &packet, const MM8SessionResources &resources) {
    MM8SessionHeader header;
    deserialize(packet.read("header.bin"), &header);
    (void)header.title();
    MM8PartyRecord party(packet.read("party.bin"));
    if (readMM8PartyGlobals(party).playingTimeTicks != header.playingTimeTicks())
        throw Exception("MM8 session header and Party calendar disagree");
    const auto previews = decodeMM8BeaconResources(party, packet);
    MM8PartyFieldProjection staged(party, resources.portraits, resources.inventory,
                                  resources.presentation, resources.beacons, previews);
    validateMM8PartyBuffOverlayHandles(staged.party());
    MM8OverlayRecord overlay(packet.read("overlay.bin"));
    ActiveOverlayList overlays;
    applyMM8Overlays(overlay, resources.overlays, &overlays);
    MM8NpcBacking npc(packet.read("npcdata.bin"), packet.read("npcgroup.bin"));
    MM8NpcState npcs;
    applyMM8NpcState(npc, resources.npcs, &npcs);
    MM8SessionClock clock;
    deserialize(packet.read("clock.bin"), &clock);
    Timer timer;
    applyMM8SessionClock(clock, &timer);
    MM8DateSchedule dates;
    deserialize(packet.read("schedule.bin"), &dates);
    requireMM8EmptyDateSchedule(dates, false);
    GameplayRandomState rng;
    decodeMM8SessionRng(packet.read(MM8_SESSION_RNG_ENTRY), GameTitle::MM8, &rng);
    inspectMaps(packet, resources, header.mapName(), header.playingTimeTicks());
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
    if (source.npcs.uNewlNPCBufPos != 0 || !std::ranges::all_of(source.npcs.pAdditionalNPC, neutralNpc) ||
        !std::ranges::all_of(source.party.pHirelings, neutralNpc) || source.party.hirelingScrollPosition != 0 ||
        !source.party.pHireling1Name.empty() || !source.party.pHireling2Name.empty())
        throw Exception("MM8 first-session capture needs separate generated/hireling ownership");
    for (const auto &sacrifice : source.party.pHirelingsSacrifice)
        if (sacrifice.inProgress || sacrifice.elapsedTime.ticks() || sacrifice.endTime.ticks())
            throw Exception("MM8 first-session capture needs separate hireling sacrifice ownership");
}

MM8SaveEnvelope captureMM8FreshSession(const MM8FreshSessionSource &source, const MM8SessionResources &resources) {
    const auto dates = makeFreshMM8DateSchedule();
    requireMM8EmptyDateSchedule(dates, usesDateOpcodes(source.globalEvents) || usesDateOpcodes(source.localEvents));
    requireNpcCapability(source);
    auto party = captureMM8FreshParty(source.party, resources.portraits, resources.inventory,
                                     resources.presentation, resources.beacons);
    auto npc = captureMM8NewSessionNpcs(GameTitle::MM8, source.npcs, resources.additionalNpcDomains);
    MM8NpcState checkedNpcs;
    applyMM8NpcState(npc, resources.npcs, &checkedNpcs);
    checkedNpcs.records = source.npcs.pNPCData;
    checkedNpcs.groups = source.npcs.pGroups;
    captureMM8NpcState(checkedNpcs, &npc);
    const auto clock = captureMM8SessionClockPortRebased(source.clock, makeFreshMM8SessionClock());
    const auto header = makeFreshMM8SessionHeader(source.saveTitle, source.mapName, source.party.playing_time.ticks());
    MM8OverlayRecord overlays(Blob::fromString(std::string(MM8OverlayRecord::byteSize, '\0')));
    captureMM8Overlays(source.overlays, overlays, resources.overlays, &overlays);
    std::vector<MM8SaveEnvelopeFile> files = std::move(party.beaconImages);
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
    for (const auto &[name, bytes] : source.mapDeltas) {
        if (!name.ends_with(".ddm") && !name.ends_with(".dlv"))
            throw Exception("MM8 parked map owner contains a non-delta resource");
        files.push_back({name, Blob::share(bytes)});
    }
    MM8SaveEnvelope result;
    buildMM8SaveEnvelope(files, &result);
    Blob bytes;
    serialize(result, &bytes);
    MM8SaveEnvelope reparsed;
    deserialize(bytes, &reparsed);
    inspectMM8SessionPacket(reparsed, resources);
    return reparsed;
}
