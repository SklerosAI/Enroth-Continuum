#pragma once

#include <array>
#include <cstdint>

struct Party;
class MM8PartyRecord;
class MM8SpriteCarrierContext;

/** Audited native continuation fields. Widened scalar inputs allow checked raw replacement, without truncation. */
struct MM8PartyContinuation {
    int64_t yaw = 0;
    int64_t pitch = 0;
    std::array<int64_t, 3> velocity = {};
    int64_t stableFlightZ = 0;
    int64_t standingFacet = 0;
    int64_t hazardDeadlineTicks = 0;
    int64_t fallStartZ = 0;
    uint64_t flying = 0;
    uint64_t partyFlags = 0;
    int64_t carriedSpriteIndex = 0;
    std::array<uint64_t, 43> artifacts = {};
    int64_t lastRegenerationTicks = 0;
    std::array<int64_t, 53> banTicks = {};
    std::array<int64_t, 10> counterTicks = {};
    std::array<int64_t, 29> historyTicks = {};
    std::array<int64_t, 20> specialDateTicks = {};

    bool operator==(const MM8PartyContinuation &) const = default;
};

/** Arbitrary native bits remain lossless. Width refusal leaves original backing unchanged. */
MM8PartyContinuation readMM8PartyContinuation(const MM8PartyRecord &src);
void replaceMM8PartyContinuation(const MM8PartyContinuation &fields, MM8PartyRecord *dst);

/**
 * Atomic partial projection to a detached MM8 Party. Velocity must be exactly representable; boolean/artifact
 * encodings must be canonical. Checks explicit MM8 epoch1172 conversions and runtime regeneration interval count.
 * Safely expired ban clocks are supported; event clocks are restricted to nonnegative representable timestamps.
 * The hazard deadline is signed32 at native70C, including negative rollover states. Standing facet704 is a
 * derived per-map contact cache: native world preparation clears it even after file load. Apply clears the runtime
 * cache; the world builder sets the native indoor comparison seed or outdoor no-contact state from map kind.
 * Carrier index at9E8 is signed32 and stays unrestricted while flag0x800 is clear. Active native carrying refuses
 * unless an explicit validated current-map carrier context is supplied. Default partial APIs never infer it.
 * No reset, observers, RNG or session publication.
 */
void applyMM8PartyContinuation(const MM8PartyRecord &src, Party *dst, const MM8SpriteCarrierContext *carrier = nullptr);

/**
 * Captures current supported owners over original backing, preserving inert contact-cache backing, native ban row0, stale pose,
 * the unowned25 artifact bytes and every other field. Rejects fractional/nonfinite velocity and unsafe clocks.
 * Original/output may alias. Outer native50/custom admission and full session durability remain separate owners.
 */
void captureMM8PartyContinuation(const Party &src, const MM8PartyRecord &original, MM8PartyRecord *dst,
                                  const MM8SpriteCarrierContext *carrier = nullptr);
