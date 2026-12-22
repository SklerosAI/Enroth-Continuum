#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <unordered_map>

#include "Utility/Memory/Blob.h"

struct ActiveOverlayList;
struct GameplayRandomState;
struct IndoorLocation_MM8;
struct IndoorDelta_MM8;
struct OutdoorLocation_MM8;
struct OutdoorDelta_MM8;
struct MM8NpcState;
struct MM8DateSchedule;
struct MM8SessionResources;
class MM8SessionHeader;
class MM8SaveEnvelope;
class Timer;
struct Party;

/**
 * Detached ownership for the current port-produced native session schema. All resources and maps validate before
 * this object is returned. Copies original archive bytes, including non-owning inputs, for lossless subsequent capture.
 * Required additional-character owners validate copied definitions and all bodies before native-empty opt-in.
 * Saved recruit bindings, class forms and appearance/model selections whose loaded definition accepts their saved
 * version are moved to the loaded version in the copy, never in the caller's bytes.
 * Complete required class identities validate saved body shadows before selected definitions. Saved refs attach
 * before fork traits and map references. Storage and occupied/caster IDs use saved bindings. Manifest order never
 * supplies saved body identity. No globals, save-file IO, input,
 * timers, map callbacks or live publication. Native imports and full in-game rollback remain separate gates.
 */
class MM8StagedSession {
 public:
    static constexpr size_t maximumBytes = 64 * 1024 * 1024;
    MM8StagedSession(const Blob &bytes, const MM8SessionResources &resources);
    ~MM8StagedSession();
    MM8StagedSession(const MM8StagedSession &) = delete;
    MM8StagedSession &operator=(const MM8StagedSession &) = delete;

    const Party &party() const;
    const MM8SessionHeader &header() const;
    const MM8SaveEnvelope &originalPacket() const;
    const MM8NpcState &npcs() const;
    const ActiveOverlayList &overlays() const;
    const Timer &clock() const;
    const MM8DateSchedule &dates() const;
    const GameplayRandomState &rng() const;
    const std::unordered_map<std::string, Blob> &mapDeltas() const;
    bool indoors() const;
    const IndoorLocation_MM8 *indoorBase() const;
    const IndoorDelta_MM8 *indoorDelta() const;
    const OutdoorLocation_MM8 *outdoorBase() const;
    const OutdoorDelta_MM8 *outdoorDelta() const;

 private:
    struct State;
    std::unique_ptr<State> _state;
};
