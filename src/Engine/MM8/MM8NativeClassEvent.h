#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include "Engine/MM8/MM8Portraits.h"
#include "Engine/MM8/MM8AppearanceIdentity.h"

class Character;

namespace mm8 {

class CharacterClassTransaction;

/**
 * Prepared native Set Class value, with no roster, resource, session or event-dispatch authority. Registered class sources
 * refuse. Only native destination1 transforms stored resistance/appearance fields. Add and custom promotion owners
 * must not use this operation. All scalar targets validate before publication, with no callbacks or allocation.
 */
class NativeClassSetAssignment {
 public:
    bool stillCurrent(const Character &character) const noexcept;
    /** One attempt. Rechecks the complete transformation source before identity/scalar publication. */
    bool commit(Character &character) noexcept;
    /** Successful publication is still represented by this character, including every affected Lich scalar. */
    bool committedStillCurrent(const Character &character) const noexcept;

 private:
    friend NativeClassSetAssignment prepareNativeClassSetAssignment(const Character &, int, const PortraitRules &);
    friend class CharacterClassTransaction;
    struct Scalars {
        std::array<int16_t, 4> elements;
        int16_t mind;
        int16_t body;
        int voice;
        int previousVoice;
        int previousFace;
        uint8_t face;
        Sex sex;
        bool operator==(const Scalars &) const = default;
    };
    NativeClassSetAssignment() = default;
    static Scalars scalars(const Character &character) noexcept;
    void applyUnchecked(Character &character) noexcept;
    Class _sourceClass = CLASS_MM8_NECROMANCER;
    Class _targetClass = CLASS_MM8_NECROMANCER;
    std::optional<Scalars> _source;
    std::optional<Scalars> _target;
    std::optional<AppearanceSelection> _sourceAppearance;
    std::optional<AppearanceSelection> _sourcePreviousAppearance;
    std::optional<AppearanceSelection> _targetPreviousAppearance;
    bool _attempted = false;
    bool _committed = false;
};

/** Native0..15 destination, including same-class Set. CURRENT face selects Lich sex, independent of current voice. */
NativeClassSetAssignment prepareNativeClassSetAssignment(const Character &character, int destinationNativeShadow,
                                                        const PortraitRules &portraits);

} // namespace mm8
