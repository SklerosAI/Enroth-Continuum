#pragma once

#include <cstdint>
#include <array>
#include <memory>
#include <optional>
#include <vector>

#include "Engine/MM8/MM8ClassFormIdentity.h"

#include "MM8PartyRecord.h"
#include "MM8AppearanceState.h"
#include "MM8SaveEnvelope.h"

struct Party;
class MM8StagedSession;
class PartyCharacters;
class MM8SaveEnvelope;
struct MM8SessionBackingOwner;

/**
 * Installs explicit reset-phase backing at the actual new-game initialization boundary. A later capture cannot
 * manufacture this provenance for an already running or imported Party. The owner is bound to this Party instance.
 * Mint at the native fifty-record boundary before publishing validated additional bodies on the same Party.
 */
void beginMM8NewSessionBacking(const Party &party);

/** Installs retained imported backing distinctly, so the fresh-only capture path cannot discard imported unknowns. */
void beginMM8ImportedSessionBacking(const Party &party, const MM8PartyRecord &backing);

/** Installs a complete validated packet for the same retained roster bindings, including additional bodies. */
void beginMM8ImportedSessionBacking(const Party &party, const MM8StagedSession &session);

/** Copies retained immutable backing. Refuses missing, foreign, different-instance and imported provenance. */
MM8PartyRecord retainMM8NewSessionBacking(const Party &party);

/** Retained imported Party bytes. Requires the matching imported instance, never a fresh-origin substitution. */
MM8PartyRecord retainMM8ImportedSessionBacking(const Party &party);

/** Requires a whole-packet receipt and exact original envelope identity before retained capture. */
void requireMM8ImportedSessionPacket(const Party &party, const MM8SaveEnvelope &original);

/** Returns no packet only for an explicitly matching fresh receipt. Missing or incomplete imported provenance refuses. */
std::optional<MM8SaveEnvelope> retainMM8SessionPacket(const Party &party);

/** Allocate the complete next receipt before durable IO. A failed write simply destroys this uncommitted proposal. */
class MM8SessionBackingCommit {
 public:
    MM8SessionBackingCommit(const Party &party, const MM8StagedSession &session);
    ~MM8SessionBackingCommit();
    /** No allocation. Refuses reset/replacement or changed class/appearance identities since preparation, and a second commit. */
    bool commit() noexcept;

 private:
    uint64_t _generation;
    std::vector<mm8::ClassFormIdentity> _classes;
    std::vector<std::array<MM8AppearanceSlot, 2>> _appearances;
    std::unique_ptr<MM8SessionBackingOwner> _next;
};

/**
 * Dedicated append-only admission receipt. Ordinary save commits still require an identical roster shape.
 * Construction validates the old prefix, unchanged occupied order/receipts and complete candidate bindings.
 * The owner must additionally verify complete source state/resources before IO. Publish only after confirmed IO.
 */
class MM8RosterAdmissionBackingCommit {
 public:
    MM8RosterAdmissionBackingCommit(const Party &party, PartyCharacters expanded, const MM8StagedSession &session);
    ~MM8RosterAdmissionBackingCommit();
    bool stillCurrent() const noexcept;
    /** Before IO, retain same-wire fractional/ephemeral changes from the current old bank. May allocate. */
    void refreshLiveBodies(const Party &party);
    /** One noexcept publication of the expanded common body bank and its preallocated next receipt. */
    bool commit(Party &party) noexcept;

 private:
    struct State;
    std::unique_ptr<State> _state;
};

/** Full live Party reset invalidates its old session receipt before initialization. Detached copies do not. */
void clearMM8SessionBacking();

/** Opaque epoch for delayed MM8 transactions. Changes on reset, import and committed save-receipt replacement. */
uint64_t mm8SessionBackingGeneration() noexcept;
