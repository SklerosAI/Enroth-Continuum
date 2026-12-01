#pragma once

#include <array>
#include <cstdint>

class Character;
class MM8CharacterRecord;

/**
 * Audited native storage: eleven unsigned16 base words followed by eleven unsigned16 bonus words.
 * Indexes0/1/2/3/6/7/8 have proven Fire/Air/Water/Earth/Spirit/Mind/Body meanings. Numeric native EVT
 * storage additionally binds indexes5/9/10 to runtime Magic/Light/Dark fields, without claiming combat semantics.
 * Index4 remains unnamed raw storage; native Physical EVT selectors have no operation.
 */
struct MM8CharacterResistances {
    std::array<uint16_t, 11> base = {};
    std::array<uint16_t, 11> bonus = {};
    bool operator==(const MM8CharacterResistances &) const = default;
};

MM8CharacterResistances readMM8CharacterResistances(const MM8CharacterRecord &record);

/** Replaces only the44-byte group over copied original backing, preserving every other byte. */
void replaceMM8CharacterResistances(const MM8CharacterResistances &fields, MM8CharacterRecord *record);

/**
 * Applies the ten proven storage pairs to a copied Character, refusing values above signed16 runtime capacity.
 * Leaves all unowned runtime fields unchanged. This is a partial storage projection, not resistance gameplay
 * reconstruction, a getter/racial fix, or permission to admit a live Character/session save. Full unsigned16
 * native EVT wrapping is not representable in the current signed16 runtime storage.
 */
void applyMM8CharacterResistances(const MM8CharacterRecord &src, Character *dst);

/**
 * Captures the same ten pairs into copied original backing, refusing negative runtime values. The unowned
 * native index4 pair retains its original bytes. Refusal leaves dst and sources unchanged, including aliased capture.
 */
void captureMM8CharacterResistances(const Character &src, const MM8CharacterRecord &original, MM8CharacterRecord *dst);
