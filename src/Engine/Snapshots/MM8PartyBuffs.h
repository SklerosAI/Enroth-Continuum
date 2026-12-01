#pragma once

#include <array>
#include <cstdint>

struct Party;
class MM8PartyRecord;

/** Raw native16-byte party buff. Widened inputs permit checked replacement without implicit narrowing. */
struct MM8PartyBuff {
    int64_t expireTimeTicks = 0;
    uint64_t power = 0;
    uint64_t mastery = 0;
    uint64_t overlayId = 0;
    uint64_t caster = 0;
    uint64_t flags = 0;

    bool operator==(const MM8PartyBuff &) const = default;
};

struct MM8PartyBuffs {
    static constexpr int count = 20;
    std::array<MM8PartyBuff, count> buffs = {};

    bool operator==(const MM8PartyBuffs &) const = default;
};

/** Lossless raw access to all20 party buffs, independent of runtime semantic admission. */
MM8PartyBuffs readMM8PartyBuffs(const MM8PartyRecord &src);
void replaceMM8PartyBuffs(const MM8PartyBuffs &fields, MM8PartyRecord *dst);

/**
 * Atomic detached MM8 projection with explicit key bindings. Native caster0 is external(-1), caster1..50 is stable
 * native roster index0..49, including inactive members. Power and overlay words survive directly; flags0/1 and
 * mastery0..4 are the supported runtime subset. Native negative expiry refuses. No Apply/Reset or overlay access.
 * Overlay ownership/cross-validation belongs to the outer session, not this scalar bridge or live publication.
 */
void applyMM8PartyBuffs(const MM8PartyRecord &src, Party *dst);

/**
 * Captures over original backing without changing other Party bytes. Runtime expired-time(-1) maps to native0
 * only when power/mastery/overlay are cleared, retaining caster/flags. Runtime reset source(-1) maps to native0.
 * Other negative times and custom/out-of-native caster identities refuse. Original/output may alias; no save admission.
 */
void captureMM8PartyBuffs(const Party &src, const MM8PartyRecord &original, MM8PartyRecord *dst);
