#pragma once

#include "MM8PartyRecord.h"

struct Party;
class MM8StagedSession;
class MM8SaveEnvelope;

/**
 * Installs explicit reset-phase backing at the actual new-game initialization boundary. A later capture cannot
 * manufacture this provenance for an already running or imported Party. The owner is bound to this Party instance.
 */
void beginMM8NewSessionBacking(const Party &party);

/** Installs retained imported backing distinctly, so the fresh-only capture path cannot discard imported unknowns. */
void beginMM8ImportedSessionBacking(const Party &party, const MM8PartyRecord &backing);

/** Installs the complete validated imported packet for whole-session retention, not just its Party slice. */
void beginMM8ImportedSessionBacking(const Party &party, const MM8StagedSession &session);

/** Copies retained immutable backing. Refuses missing, foreign, different-instance and imported provenance. */
MM8PartyRecord retainMM8NewSessionBacking(const Party &party);

/** Retained imported Party bytes. Requires the matching imported instance, never a fresh-origin substitution. */
MM8PartyRecord retainMM8ImportedSessionBacking(const Party &party);

/** Requires a whole-packet receipt and exact original envelope identity before retained capture. */
void requireMM8ImportedSessionPacket(const Party &party, const MM8SaveEnvelope &original);

/** Full live Party reset invalidates its old session receipt before initialization. Detached copies do not. */
void clearMM8SessionBacking();
