#pragma once

#include <array>
#include <cstdint>

class Character;
class MM8CharacterRecord;

/** Native16-byte personal buff fields. Raw access preserves every bit, including unsupported metadata. */
struct MM8CharacterBuff {
    int64_t expireTimeTicks = 0;
    uint16_t power = 0;
    uint16_t mastery = 0;
    uint16_t overlayId = 0;
    uint8_t caster = 0;
    uint8_t flags = 0;

    bool operator==(const MM8CharacterBuff &) const = default;
};

struct MM8CharacterBuffs {
    static constexpr int count = 27;
    std::array<MM8CharacterBuff, count> buffs{};

    bool operator==(const MM8CharacterBuffs &) const = default;
};

/** Reads only the27 native personal/racial buffs, without imposing runtime meanings on their metadata. */
MM8CharacterBuffs readMM8CharacterBuffs(const MM8CharacterRecord &record);

/** Replaces only these432 bytes over copied backing. Arbitrary raw encodings remain admissible. */
void replaceMM8CharacterBuffs(const MM8CharacterBuffs &fields, MM8CharacterRecord *record);

/**
 * Stages all27 explicitly mapped buffs before publishing to a detached Character. Expiry must be nonnegative,
 * mastery0..4 and caster/flags/overlay zero. Native slot23 is Water Breathing, using the legacy WATER_WALK key;
 * slots24..26 use the separate MM8 racial array. Caster zero is a literal metadata token, not an active-slot owner.
 * No Apply/Reset, global overlay access or live session admission occurs. All other Character fields stay intact.
 */
void applyMM8CharacterBuffs(const MM8CharacterBuffs &fields, Character *character);

/**
 * Captures the same strict subset: nonnegative expiry, mastery0..4, literal caster0, isGM false and overlay0.
 * Runtime expired-time(-1), reset caster(-1), nonzero provenance and overlays refuse rather than normalize.
 * No source changes or native save admission occur; use replace over original backing to retain unowned bytes.
 */
MM8CharacterBuffs captureMM8CharacterBuffs(const Character &character);
