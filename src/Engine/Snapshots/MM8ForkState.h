#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Engine/GameTitle.h"
#include "Engine/MM8/MM8CharacterIdentity.h"
#include "Engine/MM8/MM8FortuneState.h"
#include "Engine/MM8/MM8ArtifactCollection.h"

class Blob;
struct Party;
namespace mm8 { class RecruitCatalog; }

inline constexpr std::string_view MM8_FORK_STATE_ENTRY = "ec8fork.bin";

/** Stable instance and definition identities are distinct; neither is an occupied slot or manifest ordinal. */
struct MM8ForkCharacterState {
    std::string instanceId;
    std::string definitionId;
    uint32_t definitionVersion = 1;
    bool architectAlchemyTraining = false;
    bool operator==(const MM8ForkCharacterState &) const = default;
};

/** Versioned fork claims, traits, Fortune receipts, collection history and physical storage. Native progression stays native. */
struct MM8ForkState {
    bool architectRingClaimed = false;
    bool warlordRingClaimed = false;
    bool magisterRingClaimed = false;
    std::vector<MM8ForkCharacterState> characters;
    mm8::FortuneState fortune;
    mm8::ArtifactCollectionState collection;
    std::vector<MM8ItemRecord> storage;
    mm8::ArtifactRecoveryState recovery;
    bool operator==(const MM8ForkState &) const = default;
};


/** Copied live-instance bindings. Custom metadata alone never binds or replaces a native record. */
class MM8ForkContext {
 public:
    MM8ForkContext(GameTitle title, std::span<const MM8ForkCharacterBinding> bindings);
    const std::vector<MM8ForkCharacterBinding> &bindings() const { return _bindings; }

 private:
    std::vector<MM8ForkCharacterBinding> _bindings;
};

/** Native factory ignores unbound custom definitions. Future extended live rosters supply their own complete bindings. */
MM8ForkContext makeMM8NativeForkContext(const mm8::RecruitCatalog &catalog);
MM8ForkContext makeMM8NativeForkContext();
MM8ForkState makeMM8NeutralForkState(const MM8ForkContext &context);

/** Version1 is neutral, version2 adds Fortune, version3 collection and storage, version4 the Seer's artifact history. */
void encodeMM8ForkState(const MM8ForkState &state, GameTitle title, Blob *dst);
/** Checks lengths, uniqueness and exact EOF before replacing dst. No resource/global lookup or live publication. */
void decodeMM8ForkState(const Blob &bytes, GameTitle title, MM8ForkState *dst);

/** Pure complete identity/version/storage preflight, also used to preserve retained packet identity. */
void validateMM8ForkBindings(const MM8ForkState &state, const MM8ForkContext &context, size_t rosterSize);

MM8ForkState captureMM8ForkState(const Party &party, const MM8ForkContext &context);
/** Checks complete instance/definition/version and storage bindings before any field changes. Other owners remain untouched. */
void applyMM8ForkState(const MM8ForkState &state, const MM8ForkContext &context, Party *party);
