#include "MM8SessionBacking.h"

#include <memory>
#include <utility>

#include "Engine/Party.h"
#include "Engine/Pid.h"
#include "Engine/Snapshots/MM8NewSessionBacking.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "Engine/Snapshots/MM8SaveEnvelope.h"

#include "Utility/Exception.h"

struct MM8SessionBackingOwner {
    const Party *source;
    bool imported;
    MM8PartyRecord backing;
    Blob packet;
};

static std::unique_ptr<MM8SessionBackingOwner> sessionBacking;
static uint64_t sessionGeneration = 0;

uint64_t mm8SessionBackingGeneration() noexcept {
    return sessionGeneration;
}

static void requireNativeParty(const Party &party) {
    if (party.pCharacters.gameTitle() != GameTitle::MM8 || party.pCharacters.rosterSize() != MM8PartyRecord::rosterSize)
        throw Exception("Native MM8 session backing requires all fifty original character records");
}

static void requireRetainedParty(const Party &party) {
    const auto &characters = party.pCharacters;
    if (characters.gameTitle() != GameTitle::MM8 || characters.rosterSize() < MM8PartyRecord::rosterSize ||
        characters.rosterSize() > size_t{Pid::ID_MAX} + 1 || characters.mm8Bindings().size() != characters.rosterSize())
        throw Exception("MM8 retained session backing requires a complete identity-bound roster");
}

static void requireStagedRoster(const Party &party, const MM8StagedSession &session) {
    requireRetainedParty(party);
    const auto &expected = session.party().pCharacters;
    if (party.pCharacters.rosterSize() != expected.rosterSize())
        throw Exception("MM8 staged session backing differs from the live roster");
    for (size_t index = 0; index < expected.rosterSize(); ++index) {
        const auto &actual = party.pCharacters.mm8BindingForRoster(index);
        const auto &saved = expected.mm8BindingForRoster(index);
        if (actual.instanceId != saved.instanceId || actual.definitionId != saved.definitionId ||
            actual.definitionVersion != saved.definitionVersion || actual.rosterIndex != saved.rosterIndex)
            throw Exception("MM8 staged session backing differs from the live character identity");
    }
}

void beginMM8NewSessionBacking(const Party &party) {
    requireNativeParty(party);
    if (party.pCharacters.size() != 1 || party.pCharacters.rosterIdAt(0) != 0)
        throw Exception("MM8 new-session provenance must begin at the one-protagonist reset boundary");
    MM8PartyHeader header;
    header.opaqueFirst = 25;
    header.height = party.height;
    header.defaultHeight = party.mm8DefaultHeight;
    header.eyeLevel = party.eyeLevel;
    header.defaultEyeLevel = party.mm8DefaultEyeLevel;
    header.radius = party.radius;
    header.yawGranularity = party._yawGranularity;
    header.walkSpeed = party.walkSpeed;
    header.yawRotationSpeed = party._yawRotationSpeed;
    header.jumpStrength = party.jump_strength;
    auto staged = std::make_unique<MM8SessionBackingOwner>(&party, false, makeMM8NewSessionBacking(GameTitle::MM8, header));
    sessionBacking = std::move(staged);
    ++sessionGeneration;
}

void beginMM8ImportedSessionBacking(const Party &party, const MM8PartyRecord &backing) {
    requireNativeParty(party);
    auto staged = std::make_unique<MM8SessionBackingOwner>(&party, true, backing);
    sessionBacking = std::move(staged);
    ++sessionGeneration;
}

void beginMM8ImportedSessionBacking(const Party &party, const MM8StagedSession &session) {
    requireStagedRoster(party, session);
    Blob packet;
    serialize(session.originalPacket(), &packet);
    const MM8PartyRecord backing(session.originalPacket().read("party.bin"));
    auto staged = std::make_unique<MM8SessionBackingOwner>(&party, true, backing, std::move(packet));
    sessionBacking = std::move(staged);
    ++sessionGeneration;
}

MM8PartyRecord retainMM8NewSessionBacking(const Party &party) {
    requireRetainedParty(party);
    if (!sessionBacking || sessionBacking->source != &party || sessionBacking->imported)
        throw Exception("MM8 fresh capture has no matching new-session backing receipt");
    return sessionBacking->backing;
}

MM8PartyRecord retainMM8ImportedSessionBacking(const Party &party) {
    requireRetainedParty(party);
    if (!sessionBacking || sessionBacking->source != &party || !sessionBacking->imported)
        throw Exception("MM8 retained capture has no matching imported-session backing receipt");
    return sessionBacking->backing;
}

void requireMM8ImportedSessionPacket(const Party &party, const MM8SaveEnvelope &original) {
    (void)retainMM8ImportedSessionBacking(party);
    if (!sessionBacking->packet.size())
        throw Exception("MM8 whole-session capture requires the complete imported packet receipt");
    Blob bytes;
    serialize(original, &bytes);
    if (bytes.str() != sessionBacking->packet.str())
        throw Exception("MM8 original packet differs from the installed complete session receipt");
}

void clearMM8SessionBacking() {
    sessionBacking.reset();
    ++sessionGeneration;
}

std::optional<MM8SaveEnvelope> retainMM8SessionPacket(const Party &party) {
    requireRetainedParty(party);
    if (!sessionBacking || sessionBacking->source != &party)
        throw Exception("MM8 session capture has no matching provenance receipt");
    if (!sessionBacking->imported)
        return std::nullopt;
    if (!sessionBacking->packet.size())
        throw Exception("MM8 session capture cannot replace an incomplete imported packet receipt");
    MM8SaveEnvelope packet;
    deserialize(sessionBacking->packet, &packet);
    return packet;
}

MM8SessionBackingCommit::MM8SessionBackingCommit(const Party &party, const MM8StagedSession &session) :
    _generation(sessionGeneration) {
    // Require existing provenance even for a first successful disk save; a live Party cannot mint it here.
    (void)retainMM8SessionPacket(party);
    requireStagedRoster(party, session);
    Blob bytes;
    serialize(session.originalPacket(), &bytes);
    _next = std::make_unique<MM8SessionBackingOwner>(&party, true,
        MM8PartyRecord(session.originalPacket().read("party.bin")), std::move(bytes));
}

MM8SessionBackingCommit::~MM8SessionBackingCommit() = default;

bool MM8SessionBackingCommit::commit() noexcept {
    if (!_next || _generation != sessionGeneration)
        return false;
    sessionBacking.swap(_next);
    ++sessionGeneration;
    _next.reset();
    return true;
}
