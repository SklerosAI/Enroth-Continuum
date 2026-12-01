#include "MM8SessionBacking.h"

#include <memory>
#include <utility>

#include "Engine/Party.h"
#include "Engine/Snapshots/MM8NewSessionBacking.h"

#include "Utility/Exception.h"

struct MM8SessionBackingOwner {
    const Party *source;
    bool imported;
    MM8PartyRecord backing;
};

static std::unique_ptr<MM8SessionBackingOwner> sessionBacking;

static void requireNativeParty(const Party &party) {
    if (party.pCharacters.gameTitle() != GameTitle::MM8 || party.pCharacters.rosterSize() != MM8PartyRecord::rosterSize)
        throw Exception("Native MM8 session backing requires all fifty original character records");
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
}

void beginMM8ImportedSessionBacking(const Party &party, const MM8PartyRecord &backing) {
    requireNativeParty(party);
    auto staged = std::make_unique<MM8SessionBackingOwner>(&party, true, backing);
    sessionBacking = std::move(staged);
}

MM8PartyRecord retainMM8NewSessionBacking(const Party &party) {
    requireNativeParty(party);
    if (!sessionBacking || sessionBacking->source != &party || sessionBacking->imported)
        throw Exception("MM8 fresh capture has no matching new-session backing receipt");
    return sessionBacking->backing;
}

void clearMM8SessionBacking() {
    sessionBacking.reset();
}
