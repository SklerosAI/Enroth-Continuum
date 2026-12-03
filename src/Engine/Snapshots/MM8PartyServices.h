#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "Engine/GameTitle.h"
#include "Engine/Objects/MonsterEnums.h"

struct Party;
class MM8PartyRecord;

/** Lossless native service scalars, widened for checked replacement rather than silent narrowing. */
struct MM8PartyServices {
    std::array<int64_t, 5> bountyNextGenerationTicks = {};
    std::array<uint64_t, 5> bountyTargets = {};
    std::array<uint64_t, 5> bountyKilled = {};
    std::array<uint64_t, 5> bountyProgress = {};
    int64_t arenaSelection = 0; // Signedbyte:0 none,-1 claimed,85..88 fighting at the four native tiers.
    std::array<uint64_t, 4> arenaWins = {};
    int64_t armageddonTicks = 0;
    int64_t armageddonSkill = 0;

    bool operator==(const MM8PartyServices &) const = default;
};

/** Explicit copied native MM8 monster domain. Neither enum capacity nor custom stable IDs define native targets. */
class MM8PartyServicesContext {
 public:
    MM8PartyServicesContext(GameTitle title, std::span<const MonsterId> validatedNativeIds);
    bool containsMonster(MonsterId id) const;

 private:
    std::vector<int> _monsters;
};

MM8PartyServices readMM8PartyServices(const MM8PartyRecord &record);
/** Replaces only the five boards, arena byte/counters and two Armageddon DWORDs. All other bytes remain exact. */
void replaceMM8PartyServices(const MM8PartyServices &fields, MM8PartyRecord *record);

/**
 * Checked detached native50 projection. Bounty deadlines retain signed64 ticks without civil-time conversion;
 * killed words must be0/1 and targets must bind the supplied native catalog. Arena state/level is translated
 * explicitly. Armageddon supports a0..417 timer and nonnegative skill whose damage+50 fits signed32; the fork's
 * impulse-budget counter is not a native field: capture ignores it and apply initializes it to0. The coordinator
 * must cancel the active effect at native map-load preparation before world updates; this is not mid-effect replay.
 * No observers, RNG, globals, resources or gameplay callbacks are consulted. Refusal leaves dst unchanged.
 */
void applyMM8PartyServices(const MM8PartyRecord &record, const MM8PartyServicesContext &context, Party *dst);
/** Same checks in reverse over retained backing; supports aliased original/output and preserves all opaque bytes. */
void captureMM8PartyServices(const Party &src, const MM8PartyRecord &original,
                             const MM8PartyServicesContext &context, MM8PartyRecord *dst);
