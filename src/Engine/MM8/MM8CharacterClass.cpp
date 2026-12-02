#include "MM8CharacterClass.h"

#include <array>
#include <cstdint>

#include "Engine/Engine.h"
#include "Engine/MM8/MM8ClassForms.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Objects/Character.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"

#include "Utility/Exception.h"

namespace mm8 {

ClassFormIdentity characterClassIdentity(const Character &character) {
    const auto shadow = nativeClass(character.classType);
    if (!shadow)
        throw Exception("MM8 character class identity needs a native MM8 wire shadow");
    if (character.mm8ClassForm && !isValidClassFormRef(*character.mm8ClassForm))
        throw Exception("MM8 character class identity has a malformed or reserved form reference");
    return {*shadow, character.mm8ClassForm};
}

const ResolvedClassForm &characterClassForm(const Character &character, const ClassFormCatalog &catalog) {
    const auto shadow = nativeClass(character.classType);
    if (!shadow)
        throw Exception("MM8 character class resolution needs a native MM8 wire shadow");
    return catalog.resolve(*shadow, character.mm8ClassForm);
}

static const ClassFormCatalog &liveClassForms() {
    if (!engine || engine->gameTitle() != GameTitle::MM8 || !engine->_mm8SessionResources ||
        !engine->_mm8SessionResources->view().classForms)
        throw Exception("MM8 character class resolution requires the live selected class-form catalog");
    return *engine->_mm8SessionResources->view().classForms;
}

const ResolvedClassForm &characterClassForm(const Character &character) {
    return characterClassForm(character, liveClassForms());
}

int characterSkillRankCap(const Character &character, int nativeSkill, const ClassFormCatalog &catalog) {
    if (nativeSkill < 0 || nativeSkill >= kSkillCount)
        throw Exception("MM8 class-form rank query needs a native skill index");
    return characterClassForm(character, catalog).rules.effectiveRankCaps[nativeSkill];
}

int characterSkillRankCap(const Character &character, int nativeSkill) {
    return characterSkillRankCap(character, nativeSkill, liveClassForms());
}

ResistanceStatBinding characterResistanceBinding(const Character &character, Attribute attribute, const ClassFormCatalog &catalog) {
    const auto &rules = characterClassForm(character, catalog).rules;
    constexpr std::array<Attribute, kClassFormResistanceCount> attributes = {ATTRIBUTE_RESIST_FIRE, ATTRIBUTE_RESIST_AIR,
        ATTRIBUTE_RESIST_WATER, ATTRIBUTE_RESIST_EARTH, ATTRIBUTE_RESIST_SPIRIT, ATTRIBUTE_RESIST_MIND, ATTRIBUTE_RESIST_BODY};
    constexpr std::array<int16_t Character::*, kClassFormResistanceCount> storage = {&Character::sResFireBase, &Character::sResAirBase,
        &Character::sResWaterBase, &Character::sResEarthBase, &Character::sResSpiritBase, &Character::sResMindBase, &Character::sResBodyBase};
    for (int index = 0; index < kClassFormResistanceCount; ++index)
        if (attribute == attributes[index])
            return {storage[index], rules.resistanceAdditions[index], (rules.resistance65000Mask & (1u << index)) != 0};
    throw Exception("Attribute has no native MM8 class-form combat resistance getter");
}

ResistanceStatBinding characterResistanceBinding(const Character &character, Attribute attribute) {
    return characterResistanceBinding(character, attribute, liveClassForms());
}

} // namespace mm8
