#include "MM8ClassFormManifest.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <initializer_list>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Engine/MM8/MM8EnhancedMinotaur.h"
#include "Engine/MM8/MM8Dragoon.h"

#include "Library/FileSystem/Interface/FileSystem.h"
#include "Library/Json/Json.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

namespace mm8 {

static constexpr size_t maximumClassManifestBytes = 1024 * 1024;
static constexpr std::array<std::string_view, 7> classStatNames = {
    "might", "intellect", "personality", "endurance", "accuracy", "speed", "luck"
};
static constexpr std::array<std::string_view, 7> classResistanceNames = {
    "fire", "air", "water", "earth", "spirit", "mind", "body"
};

static void requireManifestTitle(GameTitle title) {
    if (title != GameTitle::MM8)
        throw Exception("MM8 class form manifest requires the MM8 title");
}

static void requireObjectKeys(const Json &object, std::initializer_list<std::string_view> allowed, bool complete = false,
                              std::initializer_list<std::string_view> optional = {}) {
    if (!object.is_object())
        throw Exception("MM8 class form manifest needs a JSON object");
    for (const auto &[key, value] : object.items())
        if (std::ranges::find(allowed, key) == allowed.end())
            throw Exception("Unknown MM8 class form manifest property '{}'", key);
    if (complete)
        for (std::string_view key : allowed)
            if (!object.contains(key) && std::ranges::find(optional, key) == optional.end())
                throw Exception("MM8 class form manifest is missing required property '{}'", key);
}

static int64_t manifestNumber(const Json &value, int64_t minimum, int64_t maximum) {
    if (!value.is_number_integer() || (value.is_number_unsigned() && value.get<uint64_t>() > uint64_t(INT64_MAX)))
        throw Exception("MM8 class form manifest needs an exact representable integer");
    const int64_t result = value.get<int64_t>();
    if (result < minimum || result > maximum)
        throw Exception("MM8 class form manifest integer is outside its supported domain");
    return result;
}

static std::string manifestText(const Json &value) {
    if (!value.is_string())
        throw Exception("MM8 class form manifest needs a string");
    return value.get<std::string>();
}

static uint32_t manifestFormVersion(const Json &value) {
    return static_cast<uint32_t>(manifestNumber(value, 1, UINT32_MAX));
}

static void requireArray(const Json &value) {
    if (!value.is_array())
        throw Exception("MM8 class form manifest needs an array");
}

static void readByteOverride(const Json &rules, std::string_view name, int *dst, int minimum = 0) {
    if (rules.contains(name))
        *dst = static_cast<int>(manifestNumber(rules.at(name), minimum, UINT8_MAX));
}

static void readStartingStats(const Json &source, bool complete, ClassFormRules *rules) {
    requireObjectKeys(source, {"might", "intellect", "personality", "endurance", "accuracy", "speed", "luck"}, complete);
    for (size_t i = 0; i < classStatNames.size(); ++i) {
        if (!source.contains(classStatNames[i]))
            continue;
        const Json &stat = source.at(classStatNames[i]);
        requireObjectKeys(stat, {"base", "max", "cost", "gain"}, complete);
        auto &dst = rules->startingStats[i];
        if (stat.contains("base")) dst.base = static_cast<int>(manifestNumber(stat.at("base"), 0, INT8_MAX));
        if (stat.contains("max")) dst.max = static_cast<int>(manifestNumber(stat.at("max"), 0, INT8_MAX));
        if (stat.contains("cost")) dst.cost = static_cast<int>(manifestNumber(stat.at("cost"), 1, INT8_MAX));
        if (stat.contains("gain")) dst.gain = static_cast<int>(manifestNumber(stat.at("gain"), 1, INT8_MAX));
    }
}

static void readSkills(const Json &source, bool complete, ClassFormRules *rules) {
    requireArray(source);
    std::set<int> seen;
    for (const Json &entry : source) {
        requireObjectKeys(entry, {"skill", "starting", "masteryCap", "effectiveRankCap"}, complete);
        const int skill = static_cast<int>(manifestNumber(entry.at("skill"), 0, kSkillCount - 1));
        if (!seen.insert(skill).second)
            throw Exception("MM8 class form manifest repeats a skill override");
        if (entry.contains("starting")) rules->startingSkills[skill] = static_cast<int>(manifestNumber(entry.at("starting"), 0, 2));
        if (entry.contains("masteryCap")) rules->masteryCaps[skill] = static_cast<int>(manifestNumber(entry.at("masteryCap"), 0, 4));
        if (entry.contains("effectiveRankCap")) rules->effectiveRankCaps[skill] = static_cast<int>(manifestNumber(entry.at("effectiveRankCap"), 0, 63));
    }
    if (complete && seen.size() != kSkillCount)
        throw Exception("MM8 class form without a template requires all39 skill rules");
}

static void readArtifactAllowlist(const Json &source, ClassFormRules *rules) {
    requireArray(source);
    std::set<int> seen;
    rules->allowedRestrictedArtifacts.fill(false);
    for (const Json &value : source) {
        const int item = static_cast<int>(manifestNumber(value, 1, INT32_MAX));
        const auto found = std::ranges::find(kClassRestrictedArtifacts, item);
        if (found == kClassRestrictedArtifacts.end() || !seen.insert(item).second)
            throw Exception("MM8 class form artifact list has a duplicate or unsupported restricted item");
        rules->allowedRestrictedArtifacts[found - kClassRestrictedArtifacts.begin()] = true;
    }
}

static void readResistanceAdditions(const Json &source, bool complete, ClassFormRules *rules) {
    requireObjectKeys(source, {"fire", "air", "water", "earth", "spirit", "mind", "body"}, complete);
    for (size_t i = 0; i < classResistanceNames.size(); ++i)
        if (source.contains(classResistanceNames[i]))
            rules->resistanceAdditions[i] = static_cast<int>(manifestNumber(source.at(classResistanceNames[i]), 0, UINT16_MAX));
}

static void readResistanceSentinels(const Json &source, ClassFormRules *rules) {
    requireArray(source);
    rules->resistance65000Mask = 0;
    for (const Json &value : source) {
        const std::string name = manifestText(value);
        const auto found = std::ranges::find(classResistanceNames, name);
        if (found == classResistanceNames.end())
            throw Exception("MM8 class form names an unsupported resistance sentinel");
        const uint8_t bit = static_cast<uint8_t>(1u << (found - classResistanceNames.begin()));
        if (rules->resistance65000Mask & bit)
            throw Exception("MM8 class form repeats a resistance sentinel");
        rules->resistance65000Mask |= bit;
    }
}

static void readRuleOverrides(const Json &source, bool complete, ClassFormRules *rules) {
    requireObjectKeys(source, {"hpBase", "hpPerLevel", "spBase", "spPerLevel", "manaAttribute", "startingStats", "skills",
        "trainingFactor", "allowedRestrictedArtifacts", "resistanceAdditions", "resistance65000", "highResistance", "primaryAttack", "spellAccess",
        "minimumMana"}, complete, {"minimumMana"});
    readByteOverride(source, "hpBase", &rules->hpBase);
    readByteOverride(source, "hpPerLevel", &rules->hpPerLevel);
    readByteOverride(source, "spBase", &rules->spBase);
    readByteOverride(source, "spPerLevel", &rules->spPerLevel);
    readByteOverride(source, "minimumMana", &rules->minimumMana);
    readByteOverride(source, "trainingFactor", &rules->trainingFactor, 1);
    if (source.contains("manaAttribute")) {
        const std::string name = manifestText(source.at("manaAttribute"));
        if (name == "none") {
            rules->manaAttribute = ManaAttribute::None;
        } else if (name == "intellect") {
            rules->manaAttribute = ManaAttribute::Intellect;
        } else if (name == "personality") {
            rules->manaAttribute = ManaAttribute::Personality;
        } else {
            throw Exception("MM8 class form has an unsupported mana attribute");
        }
    }
    if (source.contains("startingStats")) readStartingStats(source.at("startingStats"), complete, rules);
    if (source.contains("skills")) readSkills(source.at("skills"), complete, rules);
    if (source.contains("allowedRestrictedArtifacts")) readArtifactAllowlist(source.at("allowedRestrictedArtifacts"), rules);
    if (source.contains("resistanceAdditions")) readResistanceAdditions(source.at("resistanceAdditions"), complete, rules);
    if (source.contains("resistance65000")) readResistanceSentinels(source.at("resistance65000"), rules);
    if (source.contains("highResistance")) {
        const std::string name = manifestText(source.at("highResistance"));
        if (name == "ordinary-rolls") {
            rules->highResistance = ClassHighResistancePolicy::CLASS_HIGH_RESISTANCE_ORDINARY_ROLLS;
        } else if (name == "negate-at-65000") {
            rules->highResistance = ClassHighResistancePolicy::CLASS_HIGH_RESISTANCE_NEGATE_AT_65000;
        } else {
            throw Exception("MM8 class form has an unsupported high-resistance policy");
        }
    }
    if (source.contains("primaryAttack")) {
        const std::string name = manifestText(source.at("primaryAttack"));
        if (name == "equipped-weapon") {
            rules->primaryAttack = ClassPrimaryAttackPolicy::CLASS_PRIMARY_ATTACK_EQUIPPED_WEAPON;
        } else if (name == "native-dragon-ranged") {
            rules->primaryAttack = ClassPrimaryAttackPolicy::CLASS_PRIMARY_ATTACK_NATIVE_DRAGON_RANGED;
        } else {
            throw Exception("MM8 class form has an unsupported primary attack policy");
        }
    }
    if (source.contains("spellAccess")) {
        if (manifestText(source.at("spellAccess")) != "native-learned-state")
            throw Exception("MM8 class form cannot register new spell mechanics");
        rules->spellAccess = ClassSpellAccessPolicy::CLASS_SPELL_ACCESS_NATIVE_LEARNED_STATE;
    }
}

static std::vector<ClassFormPromotion> readPromotions(const Json &source) {
    requireArray(source);
    std::vector<ClassFormPromotion> result;
    for (const Json &value : source) {
        requireObjectKeys(value, {"nativeShadow", "id", "version", "vitals"});
        ClassFormPromotion promotion;
        promotion.target.nativeShadow = static_cast<int>(manifestNumber(value.at("nativeShadow"), 0, 15));
        if (value.contains("id") != value.contains("version") || manifestText(value.at("vitals")) != "preserve-current")
            throw Exception("MM8 class form promotion needs an explicit identity and preserve-current vitals");
        if (value.contains("id"))
            promotion.target.form = ClassFormRef{manifestText(value.at("id")), manifestFormVersion(value.at("version"))};
        result.push_back(std::move(promotion));
    }
    return result;
}

ClassFormCatalog parseClassFormCatalog(const Blob &manifest, GameTitle title, const ClassFormNativeContext &native,
                                     std::span<const ClassFormDefinition> builtins) {
    requireManifestTitle(title);
    if (manifest.size() > maximumClassManifestBytes)
        throw Exception("MM8 class form manifest exceeds its1MiB bounded input size");
    try {
        std::vector<std::set<std::string>> keys;
        const auto callback = [&keys](int depth, Json::parse_event_t event, Json &value) {
            if (depth > 32)
                throw Exception("MM8 class form manifest exceeds its bounded nesting depth");
            if (event == Json::parse_event_t::object_start) {
                keys.emplace_back();
            } else if (event == Json::parse_event_t::object_end) {
                keys.pop_back();
            } else if (event == Json::parse_event_t::key && !keys.back().insert(value.get<std::string>()).second) {
                throw Exception("MM8 class form manifest repeats a JSON property");
            }
            return true;
        };
        const Json source = Json::parse(manifest.str(), callback);
        requireObjectKeys(source, {"version", "game", "forms"}, true);
        if (manifestNumber(source.at("version"), 1, 1) != 1 || manifestText(source.at("game")) != "mm8")
            throw Exception("Unsupported MM8 class form manifest version or title");
        requireArray(source.at("forms"));
        const ClassFormCatalog templates(title, native, {});
        std::vector<ClassFormDefinition> definitions(builtins.begin(), builtins.end());
        for (const Json &value : source.at("forms")) {
            requireObjectKeys(value, {"id", "version", "nativeShadow", "name", "description", "nativeTemplate", "rules", "promotions",
                "playerCreation", "compatibleVersions"});
            ClassFormDefinition definition;
            definition.identity = {static_cast<int>(manifestNumber(value.at("nativeShadow"), 0, 15)),
                ClassFormRef{manifestText(value.at("id")), manifestFormVersion(value.at("version"))}};
            if (isDragoonFormId(definition.identity.form->id))
                throw Exception("MM8 class manifest cannot define a reserved built-in Dragoon identity");
            if (isEnhancedMinotaurFormId(definition.identity.form->id))
                throw Exception("MM8 class manifest cannot define a reserved built-in Minotaur identity");
            const bool complete = !value.contains("nativeTemplate");
            if (!complete) {
                const int index = static_cast<int>(manifestNumber(value.at("nativeTemplate"), 0, 15));
                definition.rules = templates.resolve(index).rules;
            }
            definition.rules.name = manifestText(value.at("name"));
            definition.rules.description = value.contains("description") ? manifestText(value.at("description")) : std::string();
            if (complete || value.contains("rules"))
                readRuleOverrides(value.at("rules"), complete, &definition.rules);
            if (value.contains("promotions"))
                definition.promotions = readPromotions(value.at("promotions"));
            if (value.contains("playerCreation")) {
                if (!value.at("playerCreation").is_boolean())
                    throw Exception("MM8 class form playerCreation must be a boolean");
                definition.playerCreation = value.at("playerCreation").get<bool>();
            }
            if (value.contains("compatibleVersions")) {
                requireArray(value.at("compatibleVersions"));
                for (const Json &version : value.at("compatibleVersions"))
                    definition.compatibleVersions.push_back(manifestFormVersion(version));
            }
            definitions.push_back(std::move(definition));
        }
        return ClassFormCatalog(title, native, definitions);
    } catch (const Json::exception &error) {
        throw Exception("Invalid MM8 class form manifest: {}", error.what());
    }
}

ClassFormCatalog loadClassFormCatalog(const FileSystem &files, GameTitle title, const ClassFormNativeContext &native,
                                    std::span<const ClassFormDefinition> builtins) {
    requireManifestTitle(title);
    const auto stat = files.stat(classFormManifestPath);
    if (!stat)
        return ClassFormCatalog(title, native, builtins);
    if (stat.type != FILE_REGULAR || stat.size < 0 || uint64_t(stat.size) > maximumClassManifestBytes)
        throw Exception("MM8 class form manifest must be a bounded regular file");
    return parseClassFormCatalog(files.read(classFormManifestPath), title, native, builtins);
}

} // namespace mm8
