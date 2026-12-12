#include "MM8EnhancedMinotaur.h"

#include <algorithm>
#include <array>
#include <string>

#include "Engine/MM8/MM8Skills.h"
#include "Utility/Exception.h"

namespace mm8 {

static constexpr std::array<std::string_view, 4> formIds = {
    "enroth:minotaur-light", "enroth:minotaur-lord-light", "enroth:minotaur-dark", "enroth:minotaur-lord-dark"
};

ClassFormIdentity enhancedMinotaurClass(EnhancedMinotaurPath path, bool promoted) {
    size_t index;
    switch (path) {
    case EnhancedMinotaurPath::MINOTAUR_PATH_LIGHT: index = 0; break;
    case EnhancedMinotaurPath::MINOTAUR_PATH_DARK: index = 2; break;
    default: throw Exception("Unknown enhanced MM8 Minotaur magic path");
    }
    if (promoted)
        ++index;
    return {promoted ? 9 : 8, ClassFormRef{std::string(formIds[index]), 1}};
}

bool isEnhancedMinotaurFormId(std::string_view id) noexcept {
    return std::ranges::find(formIds, id) != formIds.end();
}

std::array<ClassFormDefinition, 4> enhancedMinotaurForms(const ClassFormNativeContext &native) {
    const ClassFormCatalog baseline(GameTitle::MM8, native, {});
    std::array<ClassFormDefinition, 4> result;
    size_t index = 0;
    for (const auto path : {EnhancedMinotaurPath::MINOTAUR_PATH_LIGHT, EnhancedMinotaurPath::MINOTAUR_PATH_DARK}) {
        const bool dark = path == EnhancedMinotaurPath::MINOTAUR_PATH_DARK;
        for (bool promoted : {false, true}) {
            ClassFormDefinition &form = result[index++];
            form.identity = enhancedMinotaurClass(path, promoted);
            form.rules = baseline.resolve(promoted ? 9 : 8).rules;
            const auto &cleric = baseline.resolve(promoted ? 3 : 2).rules;
            form.rules.name += dark ? " (Dark)" : " (Light)";
            form.rules.description = "Enhanced Minotaur: Body, Mind and Spirit with a chosen Light or Dark path.";
            form.rules.spBase = cleric.spBase;
            form.rules.spPerLevel = cleric.spPerLevel;
            form.rules.manaAttribute = cleric.manaAttribute;
            const int schoolCeiling = promoted ? 4 : 3;
            for (Skill skill : {SKILL_BODY, SKILL_MIND, SKILL_SPIRIT, dark ? SKILL_DARK : SKILL_LIGHT}) {
                const int nativeSkillIndex = *nativeSkill(skill);
                form.rules.masteryCaps[nativeSkillIndex] = schoolCeiling;
                if (!form.rules.startingSkills[nativeSkillIndex])
                    form.rules.startingSkills[nativeSkillIndex] = 1;
            }
            const int otherSchool = *nativeSkill(dark ? SKILL_LIGHT : SKILL_DARK);
            form.rules.masteryCaps[otherSchool] = 0;
            form.rules.startingSkills[otherSchool] = 0;
            form.rules.masteryCaps[*nativeSkill(SKILL_MEDITATION)] = promoted ? 4 : cleric.masteryCaps[*nativeSkill(SKILL_MEDITATION)];
            form.rules.masteryCaps[*nativeSkill(SKILL_PLATE)] = 3;
            form.rules.masteryCaps[*nativeSkill(SKILL_ARMSMASTER)] = 3;
            form.rules.masteryCaps[*nativeSkill(SKILL_SHIELD)] = 0;
            form.rules.startingSkills[*nativeSkill(SKILL_SHIELD)] = 0;
            // Keep the native base Axe ceiling; Lord retains the requested Grandmaster target.
            if (promoted)
                form.rules.masteryCaps[*nativeSkill(SKILL_AXE)] = 4;
            form.playerCreation = !promoted;
            if (!promoted)
                form.promotions.push_back({enhancedMinotaurClass(path, true)});
        }
    }
    // Validate creation choices and the complete exact promotion graph before returning a package.
    (void)ClassFormCatalog(GameTitle::MM8, native, result);
    return result;
}

} // namespace mm8
