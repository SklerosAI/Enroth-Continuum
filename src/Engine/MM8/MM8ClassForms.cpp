#include "MM8ClassForms.h"


#include <algorithm>
#include <climits>
#include <cstddef>
#include <deque>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8CreationRules.h"
#include "Engine/MM8/MM8Resistance.h"
#include "Engine/MM8/MM8RosterRules.h"
#include "Engine/Objects/ItemEnums.h"

#include "Utility/Exception.h"

namespace mm8 {

static bool formLetter(char value) {
    return value >= 'a' && value <= 'z';
}

static bool formComponent(std::string_view value) {
    return !value.empty() && formLetter(value.front()) && std::ranges::all_of(value, [](char c) {
        return formLetter(c) || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-';
    });
}

bool isValidClassFormRef(const ClassFormRef &form) noexcept {
    const std::string_view id(form.id);
    const size_t colon = id.find(':');
    return form.version && id.size() <= 128 && colon != std::string_view::npos && colon == id.rfind(':') &&
        id.substr(0, colon) != "mm8" && formComponent(id.substr(0, colon)) && formComponent(id.substr(colon + 1));
}

static void requireFormRules(const ClassFormRules &rules) {
    if (rules.name.empty() || rules.name.size() > 128 || rules.name.find('\0') != std::string::npos ||
        rules.description.size() > 4095 || rules.description.find('\0') != std::string::npos)
        throw Exception("MM8 class form needs bounded display text without embedded NULs");
    for (int value : {rules.hpBase, rules.hpPerLevel, rules.spBase, rules.spPerLevel})
        if (value < 0 || value > UINT8_MAX)
            throw Exception("MM8 class form vital growth is outside the supported native byte vocabulary");
    if (rules.minimumMana < 0 || rules.minimumMana > UINT8_MAX ||
        (rules.manaAttribute == ManaAttribute::None && rules.minimumMana))
        throw Exception("MM8 class form needs a bounded mana floor and a matching mana attribute");
    switch (rules.manaAttribute) {
    case ManaAttribute::Intellect:
    case ManaAttribute::Personality:
    case ManaAttribute::None:
        break;
    default:
        throw Exception("MM8 class form has an unsupported mana policy");
    }
    for (const StartingStat &stat : rules.startingStats)
        if (stat.base < 0 || stat.base > INT8_MAX || stat.max < stat.base || stat.max > INT8_MAX ||
            stat.cost < 1 || stat.cost > INT8_MAX || stat.gain < 1 || stat.gain > INT8_MAX)
            throw Exception("MM8 class form creation stats need representable native exchanges");
    for (size_t skill = 0; skill < kSkillCount; ++skill)
        if (rules.startingSkills[skill] < 0 || rules.startingSkills[skill] > 2 ||
            rules.masteryCaps[skill] < 0 || rules.masteryCaps[skill] > 4 ||
            rules.effectiveRankCaps[skill] < 0 || rules.effectiveRankCaps[skill] > 63)
            throw Exception("MM8 class form has an unsupported skill code, mastery or effective rank cap");
    if (rules.trainingFactor < 1 || rules.trainingFactor > UINT8_MAX)
        throw Exception("MM8 class form training factor is outside supported positive byte arithmetic");
    for (int addition : rules.resistanceAdditions)
        if (addition < 0 || addition > UINT16_MAX)
            throw Exception("MM8 class form resistance addition is outside its supported nonnegative WORD range");
    if (rules.resistance65000Mask & 0x80)
        throw Exception("MM8 class form names an unsupported combat resistance");
    if (rules.highResistance != ClassHighResistancePolicy::CLASS_HIGH_RESISTANCE_ORDINARY_ROLLS &&
        rules.highResistance != ClassHighResistancePolicy::CLASS_HIGH_RESISTANCE_NEGATE_AT_65000)
        throw Exception("MM8 class form has an unsupported high-resistance damage policy");
    if (rules.primaryAttack != ClassPrimaryAttackPolicy::CLASS_PRIMARY_ATTACK_EQUIPPED_WEAPON &&
        rules.primaryAttack != ClassPrimaryAttackPolicy::CLASS_PRIMARY_ATTACK_NATIVE_DRAGON_RANGED)
        throw Exception("MM8 class form has an unsupported primary attack policy");
    if (rules.spellAccess != ClassSpellAccessPolicy::CLASS_SPELL_ACCESS_NATIVE_LEARNED_STATE)
        throw Exception("MM8 class form cannot register new spell mechanics");
}

static void requireCombatContext(const CombatRules &combat) {
    for (int recovery : combat.weaponRecovery)
        if (recovery < 0 || recovery > INT16_MAX)
            throw Exception("MM8 class context has an invalid native weapon recovery");
    for (int condition : combat.conditionOrder)
        if (condition < 0 || condition >= kConditionCount)
            throw Exception("MM8 class context has an unsupported native condition");
    for (const auto &row : combat.conditionStatPercent)
        for (int percent : row)
            if (percent < 0 || percent > UINT8_MAX)
                throw Exception("MM8 class context has an invalid native condition percentage");
    for (const auto &row : combat.ageStatPercent)
        for (int percent : row)
            if (percent < 0 || percent > UINT8_MAX)
                throw Exception("MM8 class context has an invalid native age percentage");
    for (const StatBonusStep &step : combat.statBonusSteps)
        if (step.threshold < INT16_MIN || step.threshold > INT16_MAX || step.bonus < INT8_MIN || step.bonus > INT8_MAX)
            throw Exception("MM8 class context has an invalid native stat bonus");
    if (combat.statBonusSteps.back().threshold != 0)
        throw Exception("MM8 class context has no terminal native stat bonus threshold");
}

static ResolvedClassForm nativeForm(int native, const ClassFormNativeContext &context) {
    ResolvedClassForm result;
    result.identity.nativeShadow = native;
    auto &rules = result.rules;
    rules.name = context.names[native];
    rules.description = context.descriptions[native];
    rules.hpBase = context.classes.hpBase[native];
    rules.hpPerLevel = context.classes.hpPerLevel[native];
    rules.spBase = context.classes.spBase[native];
    rules.spPerLevel = context.classes.spPerLevel[native];
    rules.manaAttribute = context.classes.manaAttribute[native];
    rules.startingStats = context.classes.startingStats[native];
    rules.startingSkills = context.classes.startingSkills[native / 2];
    rules.masteryCaps = context.classes.masteryCaps[native];
    rules.effectiveRankCaps = context.effectiveRankCaps;
    rules.trainingFactor = native % 2 + 1;
    const Class cls = *engineClass(native);
    // Face0 is unrestricted. Only the class-owned artifact restriction is materialized, never appearance shape.
    for (size_t i = 0; i < kClassRestrictedArtifacts.size(); ++i)
        rules.allowedRestrictedArtifacts[i] = canWear(0, cls, ITEM_TYPE_MISC, kClassRestrictedArtifacts[i]);
    constexpr std::array<Attribute, kClassFormResistanceCount> attributes = {ATTRIBUTE_RESIST_FIRE, ATTRIBUTE_RESIST_AIR,
        ATTRIBUTE_RESIST_WATER, ATTRIBUTE_RESIST_EARTH, ATTRIBUTE_RESIST_SPIRIT, ATTRIBUTE_RESIST_MIND, ATTRIBUTE_RESIST_BODY};
    for (size_t i = 0; i < attributes.size(); ++i) {
        const auto binding = resistanceStatBinding(cls, attributes[i]);
        rules.resistanceAdditions[i] = binding.classBonus;
        if (binding.immune)
            rules.resistance65000Mask |= 1 << i;
    }
    // A65000 getter does not imply damage negation for Vampire/Nosferatu. Only native Lich has that policy.
    if (cls == CLASS_MM8_LICH)
        rules.highResistance = ClassHighResistancePolicy::CLASS_HIGH_RESISTANCE_NEGATE_AT_65000;
    if (cls == CLASS_MM8_DRAGON || cls == CLASS_MM8_GREAT_WYRM)
        rules.primaryAttack = ClassPrimaryAttackPolicy::CLASS_PRIMARY_ATTACK_NATIVE_DRAGON_RANGED;
    if (native % 2 == 0)
        result.promotions.push_back({{native + 1, std::nullopt}});
    return result;
}

ClassFormCatalog::ClassFormCatalog(GameTitle title, const ClassFormNativeContext &native,
                                 std::span<const ClassFormDefinition> definitions) {
    if (title != GameTitle::MM8)
        throw Exception("MM8 class form context requires its explicit title");
    requireCombatContext(native.combat);
    for (int index = 0; index < kClassCount; ++index) {
        _native[index] = nativeForm(index, native);
        requireFormRules(_native[index].rules);
    }
    for (const auto &definition : definitions) {
        if (!definition.identity.form || !isValidClassFormRef(*definition.identity.form) || !engineClass(definition.identity.nativeShadow))
            throw Exception("Registered MM8 class form needs a stable non-native identity and explicit native shadow");
        requireFormRules(definition.rules);
        if (definition.playerCreation) {
            const auto &rules = definition.rules;
            if (std::ranges::count(rules.startingSkills, 2) != 2 || std::ranges::count(rules.startingSkills, 1) < 2 ||
                std::ranges::any_of(rules.name, [](unsigned char c) {
                    return c < 32 || c == 127;
                }) || !hasCreationPointAllocation(rules.startingStats))
                throw Exception("MM8 starting form requires two given skills, two optional skills and a spendable point budget");
            for (const auto &stat : rules.startingStats)
                if (stat.base < 2)
                    throw Exception("MM8 starting form stats must retain a representable two-point floor");
            for (size_t skill = 0; skill < kSkillCount; ++skill)
                if (rules.startingSkills[skill] && (!rules.masteryCaps[skill] || !rules.effectiveRankCaps[skill]))
                    throw Exception("MM8 starting form cannot offer a forbidden or ineffective skill");
        }
        std::set<uint32_t> compatible;
        for (uint32_t version : definition.compatibleVersions)
            if (version == 0 || version >= definition.identity.form->version || !compatible.insert(version).second)
                throw Exception("MM8 class form '{}' compatible versions must be distinct and earlier than version {}",
                                definition.identity.form->id, definition.identity.form->version);
        if (!_registered.emplace(definition.identity.form->id, definition).second)
            throw Exception("MM8 class form batch repeats an identity, including another version of the same ID");
    }
    _combat = native.combat;
    // Resolve every target before computing a nonrecursive topological order; adversarial long chains cannot
    // overflow the C++ stack. Constructor failure never publishes a partially validated replacement catalog.
    std::vector<const ResolvedClassForm *> rows;
    std::map<std::string, size_t, std::less<>> registeredIndices;
    for (const auto &form : _native)
        rows.push_back(&form);
    for (const auto &[id, form] : _registered) {
        registeredIndices.emplace(id, rows.size());
        rows.push_back(&form);
    }
    std::vector<std::vector<size_t>> edges(rows.size());
    std::vector<size_t> incoming(rows.size());
    for (size_t index = 0; index < rows.size(); ++index) {
        for (const auto &promotion : rows[index]->promotions) {
            if (promotion.vitals != ClassPromotionVitalsPolicy::CLASS_PROMOTION_VITALS_PRESERVE_CURRENT)
                throw Exception("MM8 class form promotion cannot register unsupported vital-reset mechanics");
            const auto &target = resolve(promotion.target.nativeShadow, promotion.target.form);
            const size_t targetIndex = target.identity.form ? registeredIndices.at(target.identity.form->id) : target.identity.nativeShadow;
            edges[index].push_back(targetIndex);
            ++incoming[targetIndex];
        }
        std::ranges::sort(edges[index]);
        if (std::ranges::adjacent_find(edges[index]) != edges[index].end())
            throw Exception("MM8 class form repeats a promotion target");
    }
    std::deque<size_t> ready;
    for (size_t index = 0; index < incoming.size(); ++index)
        if (!incoming[index])
            ready.push_back(index);
    size_t visited = 0;
    while (!ready.empty()) {
        const size_t index = ready.front();
        ready.pop_front();
        ++visited;
        for (size_t target : edges[index])
            if (!--incoming[target])
                ready.push_back(target);
    }
    if (visited != rows.size())
        throw Exception("MM8 class form promotion graph contains a cycle");
}

const ResolvedClassForm &ClassFormCatalog::resolve(int nativeShadow, const std::optional<ClassFormRef> &form) const & {
    if (!engineClass(nativeShadow))
        throw Exception("MM8 class form has an invalid native shadow");
    if (!form)
        return _native[nativeShadow];
    if (!isValidClassFormRef(*form))
        throw Exception("MM8 class form reference is malformed or reserved");
    const auto found = _registered.find(form->id);
    if (found == _registered.end() || found->second.identity.form != form || found->second.identity.nativeShadow != nativeShadow)
        throw Exception("MM8 class form definition, version or native shadow is incompatible");
    return found->second;
}

std::span<const ResolvedClassForm> ClassFormCatalog::nativeForms() const & {
    return _native;
}

std::vector<ClassFormRef> ClassFormCatalog::registeredForms() const {
    std::vector<ClassFormRef> result;
    for (const auto &[id, definition] : _registered)
        result.push_back(*definition.identity.form);
    return result;
}

const ResolvedClassForm *ClassFormCatalog::findRegistered(std::string_view id) const & {
    const auto found = _registered.find(id);
    return found == _registered.end() ? nullptr : &found->second;
}

std::vector<ClassFormIdentity> ClassFormCatalog::playerCreationForms() const {
    std::vector<ClassFormIdentity> result;
    for (const auto &[id, definition] : _registered)
        if (definition.playerCreation)
            result.push_back(definition.identity);
    return result;
}

const CombatRules &ClassFormCatalog::combatRules() const & {
    return _combat;
}

bool acceptsSavedClassFormVersion(const ClassFormDefinition &form, uint32_t savedVersion) {
    return form.identity.form && (savedVersion == form.identity.form->version || std::ranges::contains(form.compatibleVersions, savedVersion));
}

bool classFormAllowsArtifact(const ResolvedClassForm &form, int nativeItem) {
    const auto found = std::ranges::find(kClassRestrictedArtifacts, nativeItem);
    return found == kClassRestrictedArtifacts.end() || form.rules.allowedRestrictedArtifacts[found - kClassRestrictedArtifacts.begin()];
}

} // namespace mm8
