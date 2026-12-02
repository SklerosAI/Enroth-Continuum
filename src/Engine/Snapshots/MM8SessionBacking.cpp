#include "MM8SessionBacking.h"

#include <memory>
#include <vector>
#include <utility>
#include <type_traits>

#include "Engine/Party.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/Pid.h"
#include "Engine/Snapshots/MM8NewSessionBacking.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "Engine/Snapshots/MM8SaveEnvelope.h"

#include "Utility/Exception.h"

static_assert(std::is_nothrow_move_assignable_v<PartyCharacters>);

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

static mm8::ClassFormIdentity retainedClassIdentity(const Character &character) {
    const auto shadow = mm8::nativeClass(character.classType);
    if (!shadow)
        throw Exception("MM8 session receipt requires a native class storage shadow");
    return {*shadow, character.mm8ClassForm};
}

static bool matchesRetainedClass(const Character &character, const mm8::ClassFormIdentity &identity) noexcept {
    return mm8::nativeClass(character.classType) == identity.nativeShadow && character.mm8ClassForm == identity.form;
}

static std::array<MM8AppearanceSlot, 2> retainedAppearanceIdentity(const Character &character) {
    return {MM8AppearanceSlot{character.uCurrentFace, character.mm8Appearance},
        MM8AppearanceSlot{character.uPrevFace, character.mm8PreviousAppearance}};
}

static bool matchesRetainedAppearance(const Character &character, const std::array<MM8AppearanceSlot, 2> &looks) noexcept {
    return character.uCurrentFace == looks[0].nativeShadow && character.mm8Appearance == looks[0].selection &&
        character.uPrevFace == looks[1].nativeShadow && character.mm8PreviousAppearance == looks[1].selection;
}

static bool sameRetainedCharacterIdentity(const Character &a, const Character &b) noexcept {
    return a.classType == b.classType && a.mm8ClassForm == b.mm8ClassForm &&
        a.uCurrentFace == b.uCurrentFace && a.uPrevFace == b.uPrevFace &&
        a.mm8Appearance == b.mm8Appearance && a.mm8PreviousAppearance == b.mm8PreviousAppearance;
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
        if (!sameRetainedCharacterIdentity(party.pCharacters.rosterAt(index), expected.rosterAt(index)))
            throw Exception("MM8 staged session backing differs from the live class/appearance identity or native shadow");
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
    for (const auto &character : party.pCharacters.roster()) {
        _classes.push_back(retainedClassIdentity(character));
        _appearances.push_back(retainedAppearanceIdentity(character));
    }
    Blob bytes;
    serialize(session.originalPacket(), &bytes);
    _next = std::make_unique<MM8SessionBackingOwner>(&party, true,
        MM8PartyRecord(session.originalPacket().read("party.bin")), std::move(bytes));
}

MM8SessionBackingCommit::~MM8SessionBackingCommit() = default;

bool MM8SessionBackingCommit::commit() noexcept {
    if (!_next || _generation != sessionGeneration || _next->source->pCharacters.gameTitle() != GameTitle::MM8 ||
        _next->source->pCharacters.rosterSize() != _classes.size())
        return false;
    for (size_t index = 0; index < _classes.size(); ++index)
        if (!matchesRetainedClass(_next->source->pCharacters.rosterAt(index), _classes[index]) ||
            !matchesRetainedAppearance(_next->source->pCharacters.rosterAt(index), _appearances[index]))
            return false;
    sessionBacking.swap(_next);
    ++sessionGeneration;
    _next.reset();
    return true;
}

static bool equalAdmissionBinding(const MM8ForkCharacterBinding &a, const MM8ForkCharacterBinding &b) noexcept {
    return a.instanceId == b.instanceId && a.definitionId == b.definitionId &&
        a.definitionVersion == b.definitionVersion && a.rosterIndex == b.rosterIndex;
}

struct MM8RosterAdmissionBackingCommit::State {
    const Party *source;
    uint64_t generation;
    std::vector<MM8ForkCharacterBinding> oldBindings;
    std::vector<uint8_t> oldPaid;
    std::vector<mm8::ClassFormIdentity> oldClasses;
    std::vector<std::array<MM8AppearanceSlot, 2>> oldAppearances;
    std::vector<size_t> oldOccupied;
    int oldSelected;
    PartyCharacters expanded;
    std::unique_ptr<MM8SessionBackingOwner> receipt;
};

MM8RosterAdmissionBackingCommit::MM8RosterAdmissionBackingCommit(const Party &party, PartyCharacters expanded,
    const MM8StagedSession &session) {
    if (!retainMM8SessionPacket(party))
        throw Exception("Existing-campaign roster admission requires a complete retained checkpoint receipt");
    const auto &old = party.pCharacters;
    const auto &saved = session.party().pCharacters;
    if (expanded.rosterSize() <= old.rosterSize() || expanded.rosterSize() != saved.rosterSize() ||
        expanded.mm8Bindings().size() != expanded.rosterSize() || expanded.size() != old.size())
        throw Exception("MM8 admission must append bodies without changing occupied membership");
    auto state = std::make_unique<State>();
    state->source = &party;
    state->generation = sessionGeneration;
    state->oldBindings = old.mm8Bindings();
    state->oldSelected = party.hasActiveCharacter() ? party.activeCharacterIndex() : -1;
    for (size_t index = 0; index < expanded.rosterSize(); ++index) {
        if (!equalAdmissionBinding(expanded.mm8BindingForRoster(index), saved.mm8BindingForRoster(index)) ||
            expanded.mm8FirstHirePaid(index) != saved.mm8FirstHirePaid(index) ||
            !sameRetainedCharacterIdentity(expanded.rosterAt(index), saved.rosterAt(index)))
            throw Exception("MM8 admission candidate differs from its validated body/receipt bindings");
        if (index < old.rosterSize()) {
            if (!equalAdmissionBinding(old.mm8BindingForRoster(index), expanded.mm8BindingForRoster(index)) ||
                old.mm8FirstHirePaid(index) != expanded.mm8FirstHirePaid(index) ||
                !sameRetainedCharacterIdentity(old.rosterAt(index), expanded.rosterAt(index)))
                throw Exception("MM8 admission cannot rewrite an existing identity or hire receipt");
            state->oldPaid.push_back(old.mm8FirstHirePaid(index));
            state->oldClasses.push_back(retainedClassIdentity(old.rosterAt(index)));
            state->oldAppearances.push_back(retainedAppearanceIdentity(old.rosterAt(index)));
        } else if (expanded.mm8FirstHirePaid(index) || expanded.activeIndexForRoster(index)) {
            throw Exception("New MM8 campaign admissions must begin inactive and unpaid");
        }
    }
    for (size_t slot = 0; slot < old.size(); ++slot) {
        if (old.rosterIdAt(slot) != expanded.rosterIdAt(slot))
            throw Exception("MM8 admission cannot reorder occupied characters");
        state->oldOccupied.push_back(old.rosterIdAt(slot));
    }
    state->expanded = std::move(expanded);
    Blob packet;
    serialize(session.originalPacket(), &packet);
    state->receipt = std::make_unique<MM8SessionBackingOwner>(&party, true,
        MM8PartyRecord(session.originalPacket().read("party.bin")), std::move(packet));
    _state = std::move(state);
}

MM8RosterAdmissionBackingCommit::~MM8RosterAdmissionBackingCommit() = default;

bool MM8RosterAdmissionBackingCommit::stillCurrent() const noexcept {
    if (!_state || !_state->receipt || _state->generation != sessionGeneration)
        return false;
    const Party &party = *_state->source;
    const auto &live = party.pCharacters;
    if (live.gameTitle() != GameTitle::MM8 || live.rosterSize() != _state->oldBindings.size() ||
        live.mm8Bindings().size() != live.rosterSize() || live.size() != _state->oldOccupied.size() ||
        (party.hasActiveCharacter() ? party.activeCharacterIndex() : -1) != _state->oldSelected)
        return false;
    for (size_t index = 0; index < live.rosterSize(); ++index)
        if (!equalAdmissionBinding(live.mm8BindingForRoster(index), _state->oldBindings[index]) ||
            live.mm8FirstHirePaid(index) != (_state->oldPaid[index] != 0) ||
            !matchesRetainedClass(live.rosterAt(index), _state->oldClasses[index]) ||
            !matchesRetainedAppearance(live.rosterAt(index), _state->oldAppearances[index]))
            return false;
    for (size_t slot = 0; slot < live.size(); ++slot)
        if (live.rosterIdAt(slot) != _state->oldOccupied[slot])
            return false;
    return true;
}

void MM8RosterAdmissionBackingCommit::refreshLiveBodies(const Party &party) {
    if (!stillCurrent() || _state->source != &party)
        throw Exception("MM8 admission cannot refresh a stale source bank");
    std::vector<Character> bodies;
    std::vector<MM8ForkCharacterBinding> bindings;
    std::vector<uint8_t> paid;
    for (size_t index = party.pCharacters.rosterSize(); index < _state->expanded.rosterSize(); ++index) {
        bodies.push_back(_state->expanded.rosterAt(index));
        bindings.push_back(_state->expanded.mm8BindingForRoster(index));
        paid.push_back(false);
    }
    _state->expanded = party.pCharacters.withMM8AdditionalCharacters(bodies, bindings, paid);
}

bool MM8RosterAdmissionBackingCommit::commit(Party &party) noexcept {
    if (!stillCurrent() || _state->source != &party)
        return false;
    party.pCharacters = std::move(_state->expanded);
    sessionBacking.swap(_state->receipt);
    ++sessionGeneration;
    _state->receipt.reset();
    return true;
}
