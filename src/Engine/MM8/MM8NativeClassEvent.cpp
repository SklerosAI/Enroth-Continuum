#include "MM8NativeClassEvent.h"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <type_traits>

#include "Engine/MM8/MM8Classes.h"
#include "Engine/Objects/Character.h"
#include "Utility/Exception.h"

namespace mm8 {

NativeClassSetAssignment::Scalars NativeClassSetAssignment::scalars(const Character &character) noexcept {
    return {{character.sResFireBase, character.sResAirBase, character.sResWaterBase, character.sResEarthBase},
        character.sResMindBase, character.sResBodyBase, character.uVoiceID, character.uPrevVoiceID,
        character.uPrevFace, character.uCurrentFace, character.uSex};
}

NativeClassSetAssignment prepareNativeClassSetAssignment(const Character &character, int destinationNativeShadow,
                                                        const PortraitRules &portraits) {
    const auto target = engineClass(destinationNativeShadow);
    if (!target || !nativeClass(character.classType) || character.mm8ClassForm)
        throw Exception("Native MM8 Set Class requires explicit native source and destination identities");
    NativeClassSetAssignment result;
    result._sourceClass = character.classType;
    result._targetClass = *target;
    result._sourceAppearance = character.mm8Appearance;
    result._sourcePreviousAppearance = character.mm8PreviousAppearance;
    if (destinationNativeShadow != 1)
        return result;
    result._source = result.scalars(character);
    result._target = result._source;
    result._targetPreviousAppearance = character.mm8Appearance;
    auto &value = *result._target;
    for (auto &element : value.elements)
        element = std::bit_cast<int16_t>(std::max<uint16_t>(20, std::bit_cast<uint16_t>(element)));
    value.mind = value.body = std::bit_cast<int16_t>(uint16_t{65000});
    value.previousVoice = character.uVoiceID; // Native DWORD copy, including every signed runtime bit pattern.
    value.previousFace = std::bit_cast<int8_t>(character.uCurrentFace); // Sign-extended native face BYTE, not voice.
    const Sex sex = character.uCurrentFace < kClassFaceCount ? portraits.sexes[character.uCurrentFace] : SEX_MALE;
    if (sex != SEX_MALE && sex != SEX_FEMALE)
        throw Exception("Native MM8 Lich Set requires a defined current-face sex");
    value.face = sex == SEX_FEMALE ? 27 : 26;
    value.voice = value.face;
    if (portraits.sexes[value.face] != sex)
        throw Exception("Native MM8 Lich Set requires matching native target portrait sex");
    value.sex = sex;
    return result;
}

bool NativeClassSetAssignment::stillCurrent(const Character &character) const noexcept {
    return !_attempted && character.classType == _sourceClass && !character.mm8ClassForm &&
        character.mm8Appearance == _sourceAppearance && character.mm8PreviousAppearance == _sourcePreviousAppearance &&
        (!_source || scalars(character) == *_source);
}

void NativeClassSetAssignment::applyUnchecked(Character &character) noexcept {
    static_assert(std::is_nothrow_swappable_v<std::optional<AppearanceSelection>>);
    character.classType = _targetClass;
    if (_target) {
        const auto &value = *_target;
        character.sResFireBase = value.elements[0];
        character.sResAirBase = value.elements[1];
        character.sResWaterBase = value.elements[2];
        character.sResEarthBase = value.elements[3];
        character.sResMindBase = value.mind;
        character.sResBodyBase = value.body;
        character.uPrevVoiceID = value.previousVoice;
        character.uPrevFace = value.previousFace;
        character.uCurrentFace = value.face;
        character.uVoiceID = value.voice;
        character.uSex = value.sex; // Derived cache must agree with the newly selected native face.
        character.mm8PreviousAppearance.swap(_targetPreviousAppearance);
        character.mm8Appearance.reset();
    }
    _attempted = true;
    _committed = true;
}

bool NativeClassSetAssignment::commit(Character &character) noexcept {
    if (_attempted)
        return false;
    const bool current = stillCurrent(character);
    _attempted = true;
    if (!current)
        return false;
    applyUnchecked(character);
    return true;
}

bool NativeClassSetAssignment::committedStillCurrent(const Character &character) const noexcept {
    return _committed && character.classType == _targetClass && !character.mm8ClassForm &&
        (!_target || scalars(character) == *_target) &&
        (_target ? !character.mm8Appearance && character.mm8PreviousAppearance == _sourceAppearance :
            character.mm8Appearance == _sourceAppearance && character.mm8PreviousAppearance == _sourcePreviousAppearance);
}

} // namespace mm8
