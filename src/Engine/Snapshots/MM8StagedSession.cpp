#include "MM8StagedSession.h"


#include <algorithm>
#include <array>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

#include "Engine/Party.h"
#include "Engine/Snapshots/MM8ItemSnapshot.h"
#include "Engine/MM8/MM8CustomRecruits.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8EnhancedMinotaurAdoption.h"
#include "Engine/Graphics/Overlays.h"
#include "Engine/Graphics/MM8OutdoorGeometry.h"
#include "Engine/Timer.h"

#include "CompositeSnapshots.h"
#include "MM8BeaconResources.h"
#include "MM8DateSchedule.h"
#include "MM8SpriteCarrier.h"
#include "MM8ExtendedSession.h"
#include "MM8MapDecode.h"
#include "MM8IndoorGeometry.h"
#include "MM8MapEntityReferences.h"
#include "MM8FreshSessionCapture.h"
#include "MM8NewSessionBacking.h"
#include "MM8PartyFieldProjection.h"
#include "MM8PartyGlobals.h"
#include "MM8PartyServices.h"
#include "MM8PartyHeader.h"
#include "MM8SessionClock.h"
#include "MM8SessionHeader.h"
#include "MM8SessionSchema.h"

#include "Library/Lod/LodReader.h"
#include "Library/LodFormats/LodFormats.h"
#include "Library/Snapshots/SnapshotSerialization.h"

#include "Utility/Exception.h"
#include "Utility/String/Ascii.h"

#include "Utility/AcceptanceRed.h"

struct MM8StagedSession::State {
    MM8SaveEnvelope packet;
    MM8SessionHeader header;
    std::unique_ptr<MM8PartyFieldProjection> projection;
    MM8NpcState npcs;
    ActiveOverlayList overlays;
    Timer clock;
    MM8DateSchedule dates;
    GameplayRandomState rng;
    std::unique_ptr<MM8MapEntityContext> entities;
    std::unordered_map<std::string, Blob> maps;
    std::unique_ptr<IndoorLocation_MM8> indoorBase;
    std::unique_ptr<IndoorDelta_MM8> indoorDelta;
    std::unique_ptr<OutdoorLocation_MM8> outdoorBase;
    std::unique_ptr<OutdoorDelta_MM8> outdoorDelta;
};

static MM8PartyRecord nativeImportCoverageSeed(const MM8PartyRecord &seed, const MM8PartyRecord &record) {
    const auto imported = record.bytes();
    const auto startup = std::to_integer<unsigned int>(imported[0x718]);
    if ((startup != 0 && startup != 1 && startup != 15) ||
        (std::to_integer<unsigned int>(imported[0x8A0]) & ~2u) ||
        imported[0x8A1] != std::byte() || imported[0x8A2] != std::byte() || imported[0x8A3] != std::byte() ||
        (imported[0x8A4] != std::byte(0) && imported[0x8A4] != std::byte(1)) ||
        imported[0x8A5] != std::byte() || imported[0x8A6] != std::byte() || imported[0x8A7] != std::byte())
        throw Exception("Original MM8 Party has unsupported startup flags or alignment");

    constexpr std::array<std::pair<size_t, size_t>, 7> retainedRanges = {{
        {0x6D8, 0x6F0}, // Previous-frame movement state. The restore starts at the saved current pose.
        {0x704, 0x708}, // Saved standing facet. MM8-Rel.exe clears the live field at 0x4641FB.
        {0x708, 0x70C}, // Footstep sound countdown.
        {0x718, 0x719}, // Startup byte written by Party creation and reset.
        {0x71C, 0x738}, // Calendar cache derived from the playing time.
        {0x86E, 0x88E}, // Party creation's random array.
        {0x8A0, 0x8A8}, // Input running flag and neutral interface alignment.
    }};
    std::string bytes(reinterpret_cast<const char *>(seed.bytes().data()), seed.bytes().size());
    for (const auto &[first, last] : retainedRanges)
        if (first != 0x704 || !acceptanceRed("original-facet"))
            bytes.replace(first, last - first, reinterpret_cast<const char *>(imported.data() + first), last - first);
    return MM8PartyRecord(Blob::fromString(std::move(bytes)));
}

static void requireCoveredParty(const MM8PartyRecord &record, const MM8PartyFieldProjection &projection,
    const MM8SessionResources &resources, std::span<const MM8BeaconPreviews> previews, bool allowEmptyNativeParty, const MM8SpriteCarrierContext *carrier, bool fromOriginal) {
    requireMM8SupportedPartyState(projection.party());
    // This is a validation baseline, never a replacement for the retained original. The current port producer
    // starts from the proven reset and writes only owned fields. Any other nonneutral bytes need a real owner
    // before live admission. In particular this catches currently omitted native services/resistance words.
    auto seed = makeMM8NewSessionBacking(GameTitle::MM8, readMM8PartyHeader(record));
    if (fromOriginal)
        seed = nativeImportCoverageSeed(seed, record);
    auto covered = captureMM8PartyFieldGroups(projection.party(), seed, resources.portraits, resources.inventory,
                                                  resources.presentation, resources.beacons, previews, allowEmptyNativeParty, carrier);
    const auto services = makeMM8SessionServicesContext(resources);
    captureMM8PartyServices(projection.party(), covered, services, &covered);
    // Short native text rewrites preserve old bytes after NUL. The retained packet owns those inert tails,
    // while the independently projected prefix and every other native byte still require exact coverage.
    for (int index = 0; index < MM8PartyRecord::rosterSize; ++index) {
        auto character = covered.character(index);
        character.retainTextTails(record.character(index));
        covered.replaceCharacter(index, character);
    }
    const auto mismatch = std::ranges::mismatch(covered.bytes(), record.bytes());
    if (mismatch.in1 != covered.bytes().end())
        throw Exception("MM8 packet contains native Party state outside the currently implemented schema at byte {}",
                        mismatch.in1 - covered.bytes().begin());
}

MM8StagedSession::MM8StagedSession(const Blob &bytes, const MM8SessionResources &resources) {
    if (bytes.size() > maximumBytes)
        throw Exception("MM8 session exceeds the bounded native slot policy");
    if (!resources.entities)
        throw Exception("MM8 session staging needs explicit copied map entity resources");
    auto staged = std::make_unique<State>();
    staged->entities = std::make_unique<MM8MapEntityContext>(*resources.entities);
    const Blob owned = Blob::copy(bytes); // A non-owning caller view must not become retained session backing.
    deserialize(owned, &staged->packet);
    const auto &entries = staged->packet.entries();
    const auto hasEntry = [&](std::string_view name) {
        return std::ranges::any_of(entries, [&](const auto &entry) { return ascii::noCaseEquals(entry.name, name); });
    };
    const bool fromOriginal = hasEntry(MM8_NATIVE_IMPORT_ENTRY);
    if (fromOriginal && staged->packet.read(MM8_NATIVE_IMPORT_ENTRY).str() != MM8_NATIVE_IMPORT_VERSION)
        throw Exception("Unsupported original MM8 import metadata");
    const bool importingOriginal = fromOriginal && !hasEntry(MM8_SESSION_SCHEMA_ENTRY);
    deserialize(staged->packet.read("header.bin"), &staged->header);
    (void)staged->header.title();
    MM8PartyRecord party(staged->packet.read("party.bin"));
    if (readMM8PartyGlobals(party).playingTimeTicks != staged->header.playingTimeTicks())
        throw Exception("MM8 session header and Party calendar disagree");
    // Required owner/feature pairing and full extra-body/resource preflight precede empty-native opt-in.
    const auto features = readMM8SessionOwnerFeatures(staged->packet);
    std::optional<MM8ExtendedRoster> extra;
    const MM8ExtendedCharacterContext characterContext = {resources.portraits, resources.inventory, resources.presentation, resources.beacons};
    if (features.requiresExtendedRoster) {
        extra.emplace();
        decodeMM8ExtendedRoster(staged->packet.read(MM8_EXTENDED_ROSTER_ENTRY), GameTitle::MM8, &*extra);
        if (resources.customRecruits)
            migrateMM8ExtendedSessionDefinitions(*resources.customRecruits, &*extra, &staged->packet);
    }
    std::optional<MM8ClassFormState> classState;
    if (features.requiresClassForms) {
        // Structural coverage is checked against actual saved body shadows before selected content is consulted.
        auto bindings = makeMM8NativeForkContext().bindings();
        std::vector<MM8ClassFormBodyBinding> bodies;
        const auto appendBody = [&](const std::string &id, const MM8CharacterRecord &body) {
            const auto shadow = mm8::nativeClass(body.classType());
            if (!shadow)
                throw Exception("MM8 saved class owner has a non-native body shadow");
            bodies.push_back({id, *shadow});
        };
        for (int index = 0; index < MM8PartyRecord::rosterSize; ++index)
            appendBody("mm8:roster-" + std::to_string(index), party.character(index));
        if (extra) {
            for (const auto &row : extra->characters) {
                bindings.push_back(row.binding);
                appendBody(row.binding.instanceId, row.body);
            }
            validateMM8ExtendedRosterBindings(*extra, bindings);
        }
        const MM8ForkContext domain(GameTitle::MM8, bindings);
        classState.emplace();
        decodeMM8ClassFormState(staged->packet.read(MM8_CLASS_FORM_STATE_ENTRY), GameTitle::MM8, &*classState);
        validateMM8ClassFormBodyBindings(*classState, domain, bodies);
        if (resources.classForms && migrateMM8ClassFormVersions(*resources.classForms, &*classState)) {
            Blob forms;
            encodeMM8ClassFormState(*classState, GameTitle::MM8, &forms);
            staged->packet.replace(MM8_CLASS_FORM_STATE_ENTRY, std::move(forms), MM8SaveOutputPolicy::PORT_SESSION);
        }
    }
    std::optional<MM8AppearanceState> appearanceState;
    if (features.requiresAppearances) {
        auto bindings = makeMM8NativeForkContext().bindings();
        std::vector<MM8AppearanceBodyBinding> bodies;
        const auto appendBody = [&](const std::string &id, const MM8CharacterRecord &body) {
            bodies.push_back({id, body.face(), body.previousFace()});
        };
        for (int index = 0; index < MM8PartyRecord::rosterSize; ++index)
            appendBody("mm8:roster-" + std::to_string(index), party.character(index));
        if (extra) {
            for (const auto &row : extra->characters) {
                bindings.push_back(row.binding);
                appendBody(row.binding.instanceId, row.body);
            }
            validateMM8ExtendedRosterBindings(*extra, bindings);
        }
        const MM8ForkContext domain(GameTitle::MM8, bindings);
        appearanceState.emplace();
        decodeMM8AppearanceState(staged->packet.read(MM8_APPEARANCE_STATE_ENTRY), GameTitle::MM8, &*appearanceState);
        validateMM8AppearanceBodyBindings(*appearanceState, domain, bodies);
        if (resources.appearances && migrateMM8AppearanceVersions(*resources.appearances, &*appearanceState)) {
            Blob looks;
            encodeMM8AppearanceState(*appearanceState, GameTitle::MM8, &looks);
            staged->packet.replace(MM8_APPEARANCE_STATE_ENTRY, std::move(looks), MM8SaveOutputPolicy::PORT_SESSION);
        }
    }
    if (classState)
        requireMM8ClassFormResources(*classState, resources.classForms);
    if (appearanceState)
        requireMM8AppearanceResources(*appearanceState, resources.appearances);
    static const mm8::CustomRecruitCatalog noRecruitPack;
    const auto &recruits = resources.customRecruits ? *resources.customRecruits : noRecruitPack;
    if (extra)
        validateMM8ExtendedSessionRoster(*extra, recruits, characterContext);
    const auto currentName = ascii::toLower(staged->header.mapName());
    const auto currentDeltaName = currentName.substr(0, currentName.size() - 3) + (currentName.ends_with(".blv") ? "dlv" : "ddm");
    const auto carrier = makeMM8SpriteCarrierContext(party, currentName, resources.originalGames.read(currentName),
        staged->packet.read(currentDeltaName), *staged->entities);
    carrier.requireMap(staged->header.mapName());
    const auto previews = decodeMM8BeaconResources(party, staged->packet);
    staged->projection = std::make_unique<MM8PartyFieldProjection>(party, resources.portraits, resources.inventory,
                                                                 resources.presentation, resources.beacons, previews, features.requiresExtendedRoster, &carrier);
    const auto services = makeMM8SessionServicesContext(resources);
    applyMM8PartyServices(party, services, &staged->projection->party());
    requireCoveredParty(party, *staged->projection, resources, previews, features.requiresExtendedRoster, &carrier, fromOriginal);
    if (extra)
        applyMM8AdditionalCharacters(*extra, recruits, characterContext, &staged->projection->party());
    if (classState) {
        // All leaf coverage checks run over strict native bodies. Saved refs then precede every semantic owner.
        auto &characters = staged->projection->party().pCharacters;
        for (const auto &row : classState->characters) {
            const auto index = characters.mm8RosterForInstance(row.instanceId);
            if (!index || mm8::nativeClass(characters.rosterAt(*index).classType) != row.nativeShadow)
                throw Exception("MM8 staged class attachment differs from its validated saved bodies");
            characters.rosterAt(*index).mm8ClassForm = row.form;
        }
    }
    if (appearanceState) {
        auto &characters = staged->projection->party().pCharacters;
        for (const auto &row : appearanceState->characters) {
            const auto index = characters.mm8RosterForInstance(row.instanceId);
            if (!index)
                throw Exception("MM8 staged appearance has no retained instance");
            auto &character = characters.rosterAt(*index);
            if (character.uCurrentFace != row.current.nativeShadow || character.uPrevFace != row.previous.nativeShadow)
                throw Exception("MM8 staged appearance differs from its validated saved body shadows");
            character.mm8Appearance = row.current.selection;
            character.mm8PreviousAppearance = row.previous.selection;
        }
    }
    mm8::adoptEnhancedMinotaurs(&staged->projection->party(), resources);
    const MM8ForkContext forkContext(GameTitle::MM8, staged->projection->party().pCharacters.mm8Bindings());
    auto fork = makeMM8NeutralForkState(forkContext);
    if (features.requiresFork)
        decodeMM8ForkState(staged->packet.read(MM8_FORK_STATE_ENTRY), GameTitle::MM8, &fork);
    if (features.requiresCollection != fork.collection.initialized || features.requiresStorage != !fork.storage.empty())
        throw Exception("MM8 collection/storage owner and required capabilities must appear together");
    // Pre-extension port packets could only capture neutral fork state. This is the explicit compatibility policy.
    for (const auto &item : fork.storage) {
        Item validated;
        applyMM8WorldItem(item, resources.inventory, &validated);
    }
    applyMM8ForkState(fork, forkContext, &staged->projection->party());
    validateMM8PartyBuffOverlayHandles(staged->projection->party());
    MM8OverlayRecord overlay(staged->packet.read("overlay.bin"));
    applyMM8Overlays(overlay, resources.overlays, &staged->overlays);
    MM8NpcBacking npc(staged->packet.read("npcdata.bin"), staged->packet.read("npcgroup.bin"));
    applyMM8NpcState(npc, resources.npcs, &staged->npcs);
    MM8NpcBacking coveredNpc(Blob::fromString(std::string(MM8NpcBacking::npcByteSize, '\0')),
                             Blob::fromString(std::string(MM8NpcBacking::groupByteSize, '\0')));
    if (fromOriginal) {
        for (int row = 1; row < MM8NpcBacking::npcCount; ++row)
            coveredNpc.setDword(row, 0, npc.dword(row, 0)); // Runtime names come from the authored NPC table.
    }
    MM8NpcState npcCoverage;
    applyMM8NpcState(coveredNpc, resources.npcs, &npcCoverage);
    npcCoverage.records = staged->npcs.records;
    npcCoverage.groups = staged->npcs.groups;
    captureMM8NpcState(npcCoverage, &coveredNpc);
    if (!std::ranges::equal(coveredNpc.npcBytes(), npc.npcBytes()) || !std::ranges::equal(coveredNpc.groupBytes(), npc.groupBytes()))
        throw Exception("MM8 packet contains NPC state outside the currently implemented schema");
    MM8SessionClock clock;
    deserialize(staged->packet.read("clock.bin"), &clock);
    applyMM8SessionClock(clock, &staged->clock);
    deserialize(staged->packet.read("schedule.bin"), &staged->dates);
    validateMM8DateScheduleForRuntime(staged->dates, staged->projection->party().playing_time.ticks());
    decodeMM8SessionRng(staged->packet.read(MM8_SESSION_RNG_ENTRY), GameTitle::MM8, &staged->rng);
    bool found = false;
    size_t packetSize = bytes.size();
    for (const std::string &baseName : resources.originalGames.ls()) {
        const bool indoor = baseName.ends_with(".blv");
        if (!indoor && !baseName.ends_with(".odm"))
            continue;
        const auto name = baseName.substr(0, baseName.size() - 3) + (indoor ? "dlv" : "ddm");
        const Blob original = staged->packet.read(name);
        const Blob baseEntry = resources.originalGames.read(baseName);
        const bool current = ascii::noCaseEquals(baseName, staged->header.mapName());
        Blob repaired;
        auto validate = [&](const auto &base, const auto &delta) {
            MM8MapEntityShape shape;
            shape.indoor = indoor;
            shape.preserveSavedActorFrames = current;
            shape.occupiedCharacterCount = staged->projection->party().pCharacters.size();
            shape.nativeRosterCount = staged->projection->party().pCharacters.rosterSize();
            shape.allowExtendedRoster = features.requiresExtendedRoster;
            shape.decorationCount = base.decorations.size();
            if constexpr (std::is_same_v<std::decay_t<decltype(base)>, IndoorLocation_MM8>) {
                validateMM8IndoorGeometry(base, delta);
                shape.indoorFaceCount = base.faces.size();
                shape.sectorCount = base.sectors.size();
                shape.doorCount = base.doorCount;
            } else {
                validateMM8OutdoorGeometry(base, delta);
                for (const auto &model : base.models)
                    shape.modelFaceCounts.push_back(model.numFaces);
            }
            validateMM8MapEntityReferences(delta.actors, delta.spriteObjects, *staged->entities, shape);
            validateMM8MapDelta(base, delta, resources.inventory, resources.chestSizes);
            for (const auto &actor : delta.actors)
                if (actor.npcId < 0 || static_cast<size_t>(actor.npcId) >= MM8NpcBacking::npcCount)
                    throw Exception("MM8 session map has an unowned NPC link");
            if (current) {
                const int64_t playingTime = staged->header.playingTimeTicks();
                if (importingOriginal) {
                    if (delta.lastVisitTime < 0 || delta.lastVisitTime > playingTime)
                        throw Exception("Original MM8 map visit is outside its Party calendar");
                } else if (delta.lastVisitTime != playingTime) {
                    throw Exception("MM8 current map delta is stale at the capture boundary");
                }
            }
        };
        if (indoor) {
            auto base = std::make_unique<IndoorLocation_MM8>();
            auto delta = std::make_unique<IndoorDelta_MM8>();
            decodeMM8IndoorBase(baseEntry, base.get());
            if (importingOriginal)
                repaired = decodeMM8OriginalIndoorDelta(original, *base, *staged->entities, delta.get());
            else
                decodeMM8IndoorDelta(original, *base, delta.get());
            validate(*base, *delta);
            if (current) {
                staged->indoorBase = std::move(base);
                staged->indoorDelta = std::move(delta);
            }
        } else {
            auto base = std::make_unique<OutdoorLocation_MM8>();
            auto delta = std::make_unique<OutdoorDelta_MM8>();
            decodeMM8OutdoorBase(baseEntry, base.get());
            if (importingOriginal)
                repaired = decodeMM8OriginalOutdoorDelta(original, *base, *staged->entities, delta.get());
            else
                decodeMM8OutdoorDelta(original, *base, delta.get());
            validate(*base, *delta);
            if (current) {
                staged->outdoorBase = std::move(base);
                staged->outdoorDelta = std::move(delta);
            }
        }
        if (!repaired.empty()) {
            packetSize -= original.size();
            if (repaired.size() > maximumBytes - packetSize)
                throw Exception("Repaired MM8 session exceeds the bounded native slot policy");
            packetSize += repaired.size();
            staged->packet.replace(name, std::move(repaired));
        }
        found |= current;
        staged->maps.try_emplace(name);
    }
    if (!found)
        throw Exception("MM8 packet header has no matching original base map");
    for (const auto &entry : staged->packet.entries())
        if ((entry.name.ends_with(".ddm") || entry.name.ends_with(".dlv")) && !staged->maps.contains(ascii::toLower(entry.name)))
            throw Exception("MM8 packet contains a map without a matching original base owner");
    for (auto &[name, delta] : staged->maps)
        delta = staged->packet.read(name);
    _state = std::move(staged);
}

MM8StagedSession::~MM8StagedSession() = default;
const Party &MM8StagedSession::party() const { return _state->projection->party(); }
const MM8SessionHeader &MM8StagedSession::header() const { return _state->header; }
const MM8SaveEnvelope &MM8StagedSession::originalPacket() const { return _state->packet; }
const MM8NpcState &MM8StagedSession::npcs() const { return _state->npcs; }
const ActiveOverlayList &MM8StagedSession::overlays() const { return _state->overlays; }
const Timer &MM8StagedSession::clock() const { return _state->clock; }
const MM8DateSchedule &MM8StagedSession::dates() const { return _state->dates; }
const GameplayRandomState &MM8StagedSession::rng() const { return _state->rng; }
const std::unordered_map<std::string, Blob> &MM8StagedSession::mapDeltas() const { return _state->maps; }
bool MM8StagedSession::indoors() const { return static_cast<bool>(_state->indoorBase); }
const IndoorLocation_MM8 *MM8StagedSession::indoorBase() const { return _state->indoorBase.get(); }
const IndoorDelta_MM8 *MM8StagedSession::indoorDelta() const { return _state->indoorDelta.get(); }
const OutdoorLocation_MM8 *MM8StagedSession::outdoorBase() const { return _state->outdoorBase.get(); }
const OutdoorDelta_MM8 *MM8StagedSession::outdoorDelta() const { return _state->outdoorDelta.get(); }
