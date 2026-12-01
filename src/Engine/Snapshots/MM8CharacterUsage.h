#pragma once

#include <array>
#include <cstdint>

class Character;
class MM8CharacterRecord;

/** Raw native receipts, independent of runtime admission. Potion order is Luck, Speed, Int, End, Pers, Acc, Might. */
struct MM8CharacterUsage {
    std::array<uint32_t, 7> pureStatPotionUsed = {};
    uint8_t divineInterventionCasts = 0;
    uint8_t armageddonCasts = 0;

    bool operator==(const MM8CharacterUsage &) const = default;
};

MM8CharacterUsage readMM8CharacterUsage(const MM8CharacterRecord &record);
/** Replaces only these raw fields over copied original backing. Every raw DWORD/byte encoding is preserved. */
void replaceMM8CharacterUsage(const MM8CharacterUsage &fields, MM8CharacterRecord *record);

/**
 * Stages canonical potion booleans and unsigned daily counters representable by runtime char fields.
 * Refuses noncanonical flags and narrowing before publication. Does not consume potions, cast or reset spells.
 * The foreign Fire Spike counter and all other runtime fields are outside this native group.
 */
void applyMM8CharacterUsage(const MM8CharacterUsage &fields, Character *character);
MM8CharacterUsage captureMM8CharacterUsage(const Character &character);
