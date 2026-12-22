#include "MM8Dragoon.h"

#include <algorithm>
#include <array>
#include <initializer_list>
#include <string>
#include <utility>

#include "Engine/MM8/MM8Skills.h"

namespace mm8 {
namespace {
constexpr std::array<std::string_view, 2> formIds = {"enroth:dragoon", "enroth:dragon-knight"};

void setCaps(ClassFormRules &rules, int cap, std::initializer_list<Skill> skills) {
    for (Skill skill : skills)
        rules.masteryCaps[*nativeSkill(skill)] = cap;
}
} // namespace

ClassFormIdentity dragoonClass(bool promoted) {
    return {promoted ? 5 : 4, ClassFormRef{std::string(formIds[promoted]), 1}};
}

bool isDragoonFormId(std::string_view id) noexcept {
    return std::ranges::find(formIds, id) != formIds.end();
}

std::array<ClassFormDefinition, 2> dragoonForms(const ClassFormNativeContext &native) {
    const ClassFormCatalog baseline(GameTitle::MM8, native, {});
    std::array<ClassFormDefinition, 2> result;
    for (bool promoted : {false, true}) {
        ClassFormDefinition &form = result[promoted];
        form.identity = dragoonClass(promoted);
        // These copied native policies are explicit values in the resulting definition. No live aliasing or MM7 IDs.
        form.rules = baseline.resolve(promoted ? 5 : 4).rules;
        form.rules.name = promoted ? "Dragon Knight" : "Dragoon";
        form.rules.description = promoted ?
            "Promoted Dragoon: a spear and plate warrior mastering Air and Water magic, with Expert Light eligibility." :
            "A spear warrior studying Air magic, with optional Water magic and martial support skills.";
        form.rules.hpBase = 40;
        form.rules.hpPerLevel = promoted ? 8 : 4;
        form.rules.spBase = 5;
        form.rules.spPerLevel = promoted ? 5 : 2;
        form.rules.manaAttribute = ManaAttribute::Intellect;
        form.rules.minimumMana = 5;
        form.rules.startingSkills.fill(0);
        for (Skill skill : {SKILL_SPEAR, SKILL_AIR})
            form.rules.startingSkills[*nativeSkill(skill)] = 2;
        for (Skill skill : {SKILL_BOW, SKILL_PLATE, SKILL_WATER, SKILL_REPAIR, SKILL_MEDITATION,
                           SKILL_PERCEPTION, SKILL_TRAP_DISARM, SKILL_ARMSMASTER, SKILL_LEARNING})
            form.rules.startingSkills[*nativeSkill(skill)] = 1;
        // MM7's Lancer/Dragon Knight rules are translated by semantic skill, because MM8 has no middle rank.
        // Absent MM8 skills are omitted, not renumbered.
        // Species abilities and Regeneration are not acquired by becoming a Dragoon. Fire is deliberately excluded.
        form.rules.masteryCaps.fill(0);
        setCaps(form.rules, 1, {SKILL_STAFF, SKILL_MACE, SKILL_LEATHER, SKILL_ITEM_ID, SKILL_MERCHANT,
                               SKILL_TRAP_DISARM, SKILL_UNARMED, SKILL_ALCHEMY});
        setCaps(form.rules, 2, {SKILL_SWORD, SKILL_DAGGER, SKILL_BOW, SKILL_CHAIN,
                               SKILL_MONSTER_ID, SKILL_LEARNING, SKILL_MEDITATION, SKILL_PERCEPTION});
        setCaps(form.rules, promoted ? 3 : 2, {SKILL_AXE, SKILL_SHIELD, SKILL_BODYBUILDING, SKILL_REPAIR});
        setCaps(form.rules, promoted ? 4 : 2, {SKILL_PLATE, SKILL_AIR, SKILL_WATER});
        setCaps(form.rules, promoted ? 4 : 3, {SKILL_SPEAR, SKILL_ARMSMASTER});
        if (promoted)
            setCaps(form.rules, 2, {SKILL_LIGHT});
        form.rules.masteryCaps[*nativeSkill(SKILL_BLASTER)] = baseline.resolve(promoted ? 5 : 4).rules.masteryCaps[*nativeSkill(SKILL_BLASTER)];
        form.playerCreation = !promoted;
        if (!promoted)
            form.promotions.push_back({dragoonClass(true)});
    }
    (void)ClassFormCatalog(GameTitle::MM8, native, result);
    return result;
}

} // namespace mm8
