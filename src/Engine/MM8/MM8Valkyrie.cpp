#include "MM8Valkyrie.h"

#include <string>

#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8Dragoon.h"

namespace mm8 {

CustomRecruitBuiltins valkyrieRecruit() {
    const auto dragoon = dragoonClass(false);
    CustomRecruitDefinition definition;
    definition.identity = {std::string(valkyrieDefinitionId), 1, std::nullopt, std::nullopt};
    definition.name = "Valkyrie";
    definition.biography = "Valkyrie comes from a storm-lashed northern coast, where the old songs say the wind carries the "
        "voices of fallen warriors. She fights with a spear in her hand and the gale at her back, and she chooses her battles "
        "as carefully as the heroes she would carry home from them. The thunder over Jadame drew her south to Ravenshore.";
    definition.classType = *engineClass(dragoon.nativeShadow);
    definition.classForm = dragoon.form;
    definition.portrait = 3; // pc04, a native human female Knight face.
    definition.voice = 3; // Native creation gives each starting face the voice with the same number.
    definition.level = 5;
    definition.birthYear = 1150;
    definition.experience = 10000; // The native training threshold for level 5.
    definition.skillPoints = 20; // Four native level-ups at five points each.
    definition.stats = {15, 14, 9, 15, 13, 13, 9};
    for (Skill skill : {SKILL_SPEAR, SKILL_AIR, SKILL_PLATE, SKILL_WATER})
        definition.skills.push_back({skill, CombinedSkillValue::novice()});
    definition.spells = {SPELL_AIR_WIZARD_EYE, SPELL_WATER_AWAKEN};
    definition.placement = RecruitVenue{static_cast<HouseId>(185), "out02.odm"};
    definition.appearance = AppearanceRef{std::string(valkyrieAppearanceId), 1};
    const CustomRecruitInstance instance{std::string(valkyrieInstanceId), definition.identity.id, definition.identity.definitionVersion};
    return {{definition}, {instance}};
}

} // namespace mm8
