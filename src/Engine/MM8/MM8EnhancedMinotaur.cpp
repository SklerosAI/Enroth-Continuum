#include "MM8EnhancedMinotaur.h"

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <vector>

#include "Engine/MM8/MM8PromotionBindings.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Utility/Exception.h"

namespace mm8 {

static constexpr std::array<std::string_view, 4> formIds = {
    "enroth:minotaur-light", "enroth:minotaur-lord-light", "enroth:minotaur-dark", "enroth:minotaur-lord-dark"
};

static bool isWeaponOrArmorSkill(Skill skill) {
    return std::ranges::contains(allWeaponSkills(), skill) || std::ranges::contains(allArmorSkills(), skill);
}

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

std::optional<EnhancedMinotaurPath> enhancedMinotaurPath(const ClassFormIdentity &identity) {
    if (!identity.form)
        return std::nullopt;
    const auto found = std::ranges::find(formIds, identity.form->id);
    if (found == formIds.end())
        return std::nullopt;
    return found - formIds.begin() < 2 ? EnhancedMinotaurPath::MINOTAUR_PATH_LIGHT : EnhancedMinotaurPath::MINOTAUR_PATH_DARK;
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
            form.rules.description = "Enhanced Minotaur: Body, Mind and Spirit with a chosen Light or Dark path.";
            form.rules.spBase = cleric.spBase;
            form.rules.spPerLevel = cleric.spPerLevel;
            form.rules.manaAttribute = cleric.manaAttribute;
            for (int native = 0; native < kSkillCount; ++native)
                if (!isWeaponOrArmorSkill(*engineSkill(native)))
                    form.rules.masteryCaps[native] = std::max(form.rules.masteryCaps[native], cleric.masteryCaps[native]);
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
            form.rules.masteryCaps[*nativeSkill(SKILL_CHAIN)] = std::max(1, form.rules.masteryCaps[*nativeSkill(SKILL_CHAIN)]);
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

std::vector<PromotionQuestBindingDefinition> enhancedMinotaurPromotionBindings(
    std::span<const PromotionQuestBindingDefinition> authored, const EvtProgram *selectedProgram) {
    std::vector<PromotionQuestBindingDefinition> result(authored.begin(), authored.end());
    for (const auto family : {PromotionQuestFamily::KNIGHT, PromotionQuestFamily::CLERIC, PromotionQuestFamily::TROLL,
         PromotionQuestFamily::MINOTAUR, PromotionQuestFamily::VAMPIRE, PromotionQuestFamily::DRAGON,
         PromotionQuestFamily::DARK_ELF, PromotionQuestFamily::LICH}) {
        const auto &profile = promotionQuestFamilyProfile(family, selectedProgram);
        for (const auto &route : {profile.initial, profile.followup}) {
            for (const auto &site : route.sites) {
                const PromotionQuestScope scope{GameTitle::MM8, EVT_SOURCE_GLOBAL, route.eventId, site.nativeNpcId,
                    site.surface, site.surfaceHouseId, site.npcHouseId, site.loadedMapId, site.topicSlot, std::string(site.mapFilename)};
                auto found = std::ranges::find(result, scope, &PromotionQuestBindingDefinition::scope);
                if (found == result.end()) {
                    result.push_back({scope, {}});
                    found = result.end() - 1;
                }
                for (const auto &participant : found->participants)
                    if (participant.source.form && isEnhancedMinotaurFormId(participant.source.form->id))
                        throw Exception("Authored MM8 promotion policy cannot replace a reserved built-in Minotaur participant");
                for (const auto path : {EnhancedMinotaurPath::MINOTAUR_PATH_LIGHT, EnhancedMinotaurPath::MINOTAUR_PATH_DARK}) {
                    for (bool promoted : {false, true}) {
                        const bool promote = family == PromotionQuestFamily::MINOTAUR && !promoted;
                        found->participants.push_back({enhancedMinotaurClass(path, promoted), promote ?
                            PromotionQuestRole::PROMOTION_QUEST_ROLE_PROMOTE : PromotionQuestRole::PROMOTION_QUEST_ROLE_HONORARY,
                            promote ? std::optional(enhancedMinotaurClass(path, true)) : std::nullopt});
                    }
                }
            }
        }
    }
    return result;
}

} // namespace mm8
