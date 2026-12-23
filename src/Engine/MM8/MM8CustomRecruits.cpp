#include "MM8CustomRecruits.h"

#include <algorithm>
#include <cassert>
#include <climits>
#include <initializer_list>
#include <iterator>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include <set>
#include <utility>

#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8Dragoon.h"
#include "Engine/MM8/MM8EnhancedMinotaur.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/Inventory.h"
#include "Engine/Objects/Item.h"
#include "Engine/Pid.h"
#include "Engine/Snapshots/MM8ExtendedRoster.h"
#include "Engine/Snapshots/MM8ForkState.h"
#include "Engine/Snapshots/MM8LiveItems.h"

#include "Library/FileSystem/Interface/FileSystem.h"
#include "Library/Json/Json.h"
#include "Library/Logger/Logger.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"
#include "Utility/String/Ascii.h"

#include "Utility/AcceptanceRed.h"

namespace mm8 {

static int skillContribution(const CustomRecruitDefinition &definition, Skill skill, const ClassFormRules &rules) {
    const auto found = std::ranges::find(definition.skills, skill, &CustomRecruitSkill::skill);
    if (found == definition.skills.end())
        return 0;
    constexpr std::array<int, 5> multipliers = {0, 1, 2, 3, 5};
    const int native = *nativeSkill(skill);
    return std::min(found->value.level(), rules.effectiveRankCaps[native]) * multipliers[std::to_underlying(found->value.mastery())];
}

static int initialParameterBonus(const CustomRecruitDefinition &definition, int stat, const CombatRules &rules, int currentYear) {
    const int age = currentYear - definition.birthYear;
    int percent = 100;
    for (size_t bracket = 0; bracket < rules.ageThresholds.size(); ++bracket) {
        if (age < rules.ageThresholds[bracket]) {
            percent = rules.ageStatPercent[stat][bracket];
            break;
        }
    }
    const int64_t value = int64_t(definition.stats[stat]) * percent / 100;
    for (const auto &step : rules.statBonusSteps)
        if (value >= step.threshold)
            return step.bonus;
    throw Exception("MM8 custom recruit stat rules have no terminal threshold");
}

/**
 * @param nativeSpell                   MM8 spell number, from 1 to 132.
 * @return                              Mastery a character needs in the spell's school to know it. A book spell
 *                                      needs what its book does. A racial ability unlocks its spells one per mastery.
 */
static Mastery requiredSpellMastery(int nativeSpell) {
    if (nativeSpell <= 99)
        return spellbookMastery(static_cast<ItemId>(399 + nativeSpell));
    return static_cast<Mastery>((nativeSpell - 100) % 11 + 1);
}

static MM8CharacterRecord makeFreshCustomBody(const CustomRecruitDefinition &definition, const CustomRecruitRules &rules,
                                               const MM8InventoryContext *items, int currentYear) {
    if (!rules.classForms)
        throw Exception("MM8 custom recruit factory requires a copied class catalog");
    const auto native = nativeClass(definition.classType);
    if (!native || definition.level < 1 || definition.level > UINT16_MAX || definition.birthYear < 0 ||
        definition.birthYear > currentYear || definition.experience < 0 ||
        (definition.requiredQuestBit && (*definition.requiredQuestBit < 1 || *definition.requiredQuestBit > 512)))
        throw Exception("MM8 custom recruit has invalid class, progression or quest rules");
    if (currentYear < 1172 || currentYear > 100000)
        throw Exception("MM8 custom recruit needs matching copied calendar and stat rules");
    const auto &classRules = rules.classForms->resolve(*native, definition.classForm).rules;
    const auto &combat = rules.classForms->combatRules();
    std::set<Skill> skills;
    for (const auto &learned : definition.skills) {
        const auto nativeSkillId = nativeSkill(learned.skill);
        if (!nativeSkillId || !learned.value || !skills.insert(learned.skill).second ||
            std::to_underlying(learned.value.mastery()) > classRules.masteryCaps[*nativeSkillId])
            throw Exception("MM8 custom recruit has duplicate, unavailable or unsupported learned skills");
    }
    std::set<SpellId> spells;
    for (SpellId spell : definition.spells) {
        const auto number = nativeSpellNumber(spell);
        if (!number || !spells.insert(spell).second)
            throw Exception("MM8 custom recruit has duplicate or unsupported native spells");
        const auto school = std::ranges::find(definition.skills, *engineSkill(12 + (*number - 1) / 11), &CustomRecruitSkill::skill);
        if (school == definition.skills.end() || school->value.mastery() < requiredSpellMastery(*number))
            throw Exception("MM8 custom recruit knows a spell without its school at the mastery the spell needs");
    }
    // Explicit NEW-instance provenance: all native words, inventory leaves and dormant fields start at zero.
    // Imported or retained instances never call this factory; their complete original backing has a separate owner.
    MM8CharacterRecord body;
    body.setName(definition.name);
    body.setBiography(definition.biography);
    body.setClassType(definition.classType);
    body.setFace(definition.portrait);
    body.setPreviousFace(definition.portrait);
    body.setVoice(acceptanceRed("custom-voice") ? definition.portrait : definition.voice);
    body.setPreviousVoice(acceptanceRed("custom-voice") ? definition.portrait : definition.voice);
    body.setBaseLevel(definition.level);
    body.setBirthYear(definition.birthYear);
    body.setExperience(definition.experience);
    body.setSkillPoints(definition.skillPoints);
    body.setRosterReceiptBit(0);
    constexpr std::array<Attribute, 7> attributes = {ATTRIBUTE_MIGHT, ATTRIBUTE_INTELLIGENCE, ATTRIBUTE_PERSONALITY,
        ATTRIBUTE_ENDURANCE, ATTRIBUTE_ACCURACY, ATTRIBUTE_SPEED, ATTRIBUTE_LUCK};
    for (size_t index = 0; index < attributes.size(); ++index) {
        if (definition.stats[index] < 0 || definition.stats[index] > INT16_MAX)
            throw Exception("MM8 custom recruit initial stat is outside native positive signed16 storage");
        body.setBaseAttribute(attributes[index], definition.stats[index]);
    }
    for (const auto &learned : definition.skills)
        body.setSkill(learned.skill, learned.value);
    for (SpellId spell : definition.spells)
        body.setSpellKnown(spell, true);
    const int64_t hp = std::max<int64_t>(1, int64_t(classRules.hpBase) + int64_t(classRules.hpPerLevel) *
        (int64_t(definition.level) + initialParameterBonus(definition, 3, combat, currentYear) + skillContribution(definition, SKILL_BODYBUILDING, classRules)));
    int64_t sp = 0;
    if (classRules.manaAttribute != ManaAttribute::None) {
        const int stat = classRules.manaAttribute == ManaAttribute::Intellect ? 1 : 2;
        sp = std::max<int64_t>(classRules.minimumMana, int64_t(classRules.spBase) + int64_t(classRules.spPerLevel) *
            (int64_t(definition.level) + initialParameterBonus(definition, stat, combat, currentYear) + skillContribution(definition, SKILL_MEDITATION, classRules)));
    }
    if ((definition.health && (*definition.health <= 0 || *definition.health > hp)) ||
        (definition.mana && (*definition.mana < 0 || *definition.mana > sp)))
        throw Exception("MM8 custom recruit health/mana overrides must describe a living, nonnegative initial state");
    body.setHealth(definition.health ? int64_t(*definition.health) : hp);
    body.setMana(definition.mana ? int64_t(*definition.mana) : sp);
    if (definition.startingItems.empty())
        return body;
    if (!items)
        throw Exception("MM8 custom recruit starting items need a copied item catalog");
    CharacterInventory pack;
    applyMM8Inventory(body, *items, &pack);
    for (ItemId item : definition.startingItems)
        if (!addItemById(&pack, items->definition(item), std::to_underlying(ITEM_IDENTIFIED)))
            throw Exception("MM8 custom recruit starting items don't fit in the pack");
    MM8CharacterRecord packed;
    captureMM8Inventory(pack, body, *items, &packed);
    return packed;
}

static bool isCreationName(std::string_view name) {
    // MM8 party creation takes at most 31 bytes, each one printable ASCII.
    return !name.empty() && name.size() <= 31 && std::ranges::all_of(name, [](unsigned char c) { return c >= 32 && c <= 126; });
}

/**
 * @param definition                    Definition as authored.
 * @param rules                         Factory rules of the catalog.
 * @return                              The definition with the class form its new bodies get. While Enhanced
 *                                      Minotaur is on, a native Minotaur or Minotaur Lord takes its default path.
 */
static CustomRecruitDefinition withActiveClassForm(CustomRecruitDefinition definition, const CustomRecruitRules &rules) {
    const auto native = nativeClass(definition.classType);
    if (!definition.classForm && rules.enhancedMinotaurDefaultPath && native && (*native == 8 || *native == 9))
        definition.classForm = enhancedMinotaurClass(*rules.enhancedMinotaurDefaultPath, *native == 9).form;
    return definition;
}

/**
 * @param definition                    Definition as authored.
 * @return                              The definition with its experience raised to the least that its level needs.
 */
static CustomRecruitDefinition withLevelExperience(CustomRecruitDefinition definition) {
    if (definition.experience >= 0 && definition.level >= 1 && definition.level <= UINT16_MAX)
        definition.experience = std::max(definition.experience, int64_t{1000} * definition.level * (definition.level - 1) / 2); // What training to this level takes.
    return definition;
}

CustomRecruitCatalog::CustomRecruitCatalog(std::span<const CustomRecruitDefinition> definitions,
    std::span<const CustomRecruitInstance> instances, const MM8ExtendedCharacterContext &context, const CustomRecruitRules &rules,
    CustomRecruitDependencies missing) : _missingDependencies(missing) {
    auto copiedRules = rules;
    if (!definitions.empty() && !copiedRules.classForms)
        throw Exception("MM8 custom recruit definitions require a copied selected class catalog");
    RecruitCatalog identities;
    std::vector<RecruitIdentity> keys;
    for (const auto &definition : definitions)
        keys.push_back(definition.identity);
    identities.registerCustom(keys);
    std::map<std::string, CustomRecruitDefinition, std::less<>> copied;
    std::map<std::string, MM8CharacterRecord, std::less<>> templates;
    std::map<std::string, RecruitAppearance, std::less<>> appearances;
    for (const auto &authored : definitions) {
        const auto definition = withLevelExperience(withActiveClassForm(authored, copiedRules));
        if (!isCreationName(definition.name))
            throw Exception("MM8 custom recruit name must be 1 to 31 printable ASCII characters, as party creation takes");
        if (definition.placement && (definition.placement->house < HOUSE_FIRST || definition.placement->house > HOUSE_LAST ||
            definition.placement->map.empty() || definition.placement->map != ascii::toLower(definition.placement->map)))
            throw Exception("MM8 custom recruit placement requires a house ID and a lowercase map file name");
        if (definition.appearance && !isValidAppearanceRef(*definition.appearance))
            throw Exception("MM8 custom recruit appearance requires a stable versioned ID");
        std::set<uint32_t> compatible;
        for (uint32_t version : definition.compatibleVersions)
            if (version == 0 || version >= definition.identity.definitionVersion || !compatible.insert(version).second)
                throw Exception("MM8 recruit '{}' compatible versions must be distinct and earlier than version {}",
                                definition.identity.id, definition.identity.definitionVersion);
        MM8ExtendedCharacter candidate;
        candidate.binding = {"validation:instance", definition.identity.id, definition.identity.definitionVersion, 50};
        if (definition.birthYear < 0 ||
            (definition.health && *definition.health <= 0) || (definition.mana && *definition.mana < 0))
            throw Exception("MM8 custom recruit has invalid initial calendar or vital override");
        auto sampleDefinition = definition;
        sampleDefinition.health.reset();
        sampleDefinition.mana.reset();
        candidate.body = makeFreshCustomBody(sampleDefinition, copiedRules, &context.inventory, std::max(copiedRules.initialYear, definition.birthYear));
        Character checked;
        applyMM8ExtendedCharacter(candidate, context, &checked);
        copied.emplace(definition.identity.id, definition);
        templates.emplace(definition.identity.id, std::move(candidate.body));
        const AppearanceIdentity look{definition.portrait, definition.appearance};
        if (definition.appearance && copiedRules.appearances && std::ranges::contains(copiedRules.appearances->registeredAppearances(), look))
            appearances.emplace(definition.identity.id, RecruitAppearance{definition.portrait,
                {*definition.appearance, copiedRules.appearances->resolve(look)->model}});
    }
    std::vector<CustomRecruitInstance> owned(instances.begin(), instances.end());
    if (owned.size() > size_t{Pid::ID_MAX} + 1 - 50)
        throw Exception("MM8 custom recruit instances exceed character-source capacity");
    std::ranges::sort(owned, {}, &CustomRecruitInstance::instanceId);
    std::vector<MM8ForkCharacterBinding> bindings;
    for (const auto &instance : owned) {
        const auto definition = copied.find(instance.definitionId);
        if (definition == copied.end() || instance.definitionVersion != definition->second.identity.definitionVersion)
            throw Exception("MM8 recruit instance references a missing or incompatible definition");
        if (definition->second.appearance && !appearances.contains(instance.definitionId))
            _missingDependencies.appearance = true;
        bindings.push_back({instance.instanceId, instance.definitionId, instance.definitionVersion, 50 + bindings.size()});
    }
    (void)MM8ForkContext(GameTitle::MM8, bindings); // Shared stable/reserved ID and instance uniqueness contract.
    MM8ExtendedRoster initial;
    initial.occupiedInstanceIds.push_back("mm8:roster-0");
    for (const auto &binding : bindings)
        initial.characters.push_back({binding, false, templates.at(binding.definitionId), {}});
    Blob checked;
    encodeMM8ExtendedRoster(initial, GameTitle::MM8, &checked); // Actual extension format, not a separate estimated roster cap.
    _definitions = std::move(copied);
    _appearances = std::move(appearances);
    _rules = std::move(copiedRules);
    _inventory.emplace(context.inventory);
    _instances = std::move(owned);
}

std::optional<RecruitAppearance> CustomRecruitCatalog::recruitAppearance(std::string_view definitionId) const {
    const auto found = _appearances.find(definitionId);
    if (found == _appearances.end())
        return std::nullopt;
    return found->second;
}

std::vector<CustomRecruitDefinition> CustomRecruitCatalog::definitions() const {
    std::vector<CustomRecruitDefinition> result;
    for (const auto &[id, definition] : _definitions)
        result.push_back(definition);
    return result;
}

std::optional<CustomRecruitDefinition> CustomRecruitCatalog::findDefinition(std::string_view id) const {
    const auto found = _definitions.find(id);
    return found == _definitions.end() ? std::nullopt : std::optional(found->second);
}

MM8CharacterRecord CustomRecruitCatalog::initialBody(std::string_view definitionId) const {
    return freshBodyAtYear(definitionId, _rules.initialYear);
}

MM8CharacterRecord CustomRecruitCatalog::freshBodyAtYear(std::string_view definitionId, int currentYear) const {
    const auto found = _definitions.find(definitionId);
    if (found == _definitions.end())
        throw Exception("MM8 recruit factory references a missing definition");
    return makeFreshCustomBody(found->second, _rules, _inventory ? &*_inventory : nullptr, currentYear);
}

bool acceptsSavedRecruitVersion(const CustomRecruitDefinition &definition, uint32_t savedVersion) {
    return savedVersion == definition.identity.definitionVersion || std::ranges::contains(definition.compatibleVersions, savedVersion);
}

bool isRecruitOfferedAt(const CustomRecruitDefinition &definition, const RecruitVenue &venue) {
    return !definition.placement || *definition.placement == venue;
}

StagedCustomRecruit::StagedCustomRecruit() = default;
StagedCustomRecruit::~StagedCustomRecruit() = default;
StagedCustomRecruit::StagedCustomRecruit(StagedCustomRecruit &&) noexcept = default;
StagedCustomRecruit &StagedCustomRecruit::operator=(StagedCustomRecruit &&) noexcept = default;

StagedCustomRecruit makeCustomRecruit(const CustomRecruitCatalog &catalog, const MM8ForkCharacterBinding &binding,
                                     const MM8ExtendedCharacterContext &context) {
    return makeCustomRecruitAtYear(catalog, binding, context, catalog.initialYear());
}

StagedCustomRecruit makeCustomRecruitAtYear(const CustomRecruitCatalog &catalog, const MM8ForkCharacterBinding &binding,
                                           const MM8ExtendedCharacterContext &context, int currentYear) {
    const auto definition = catalog.findDefinition(binding.definitionId);
    const auto instance = std::ranges::find(catalog.instances(), binding.instanceId, &CustomRecruitInstance::instanceId);
    if (binding.rosterIndex < 50 || !definition || definition->identity.definitionVersion != binding.definitionVersion ||
        instance == catalog.instances().end() || instance->definitionId != binding.definitionId || instance->definitionVersion != binding.definitionVersion)
        throw Exception("MM8 custom recruit factory binding differs from its registered instance");
    StagedCustomRecruit result;
    result.backing = std::make_unique<MM8ExtendedCharacter>();
    result.backing->binding = binding;
    result.backing->body = catalog.freshBodyAtYear(binding.definitionId, currentYear);
    result.character = std::make_unique<Character>();
    applyMM8ExtendedCharacter(*result.backing, context, result.character.get());
    result.character->mm8ClassForm = definition->classForm;
    result.character->mm8RecruitAppearance = catalog.recruitAppearance(binding.definitionId);
    return result;
}

void validateCustomRecruitNewGame(const CustomRecruitCatalog &catalog, const MM8ExtendedCharacterContext &context) {
    MM8ExtendedRoster batch;
    batch.occupiedInstanceIds.push_back("mm8:roster-0");
    for (const auto &instance : catalog.instances()) {
        const MM8ForkCharacterBinding binding{instance.instanceId, instance.definitionId, instance.definitionVersion, 50 + batch.characters.size()};
        auto candidate = makeCustomRecruitAtYear(catalog, binding, context, 1172);
        batch.characters.push_back(std::move(*candidate.backing));
    }
    Blob checked;
    encodeMM8ExtendedRoster(batch, GameTitle::MM8, &checked);
}

static void requireManifestKeys(const Json &value, std::initializer_list<std::string_view> allowed) {
    if (!value.is_object())
        throw Exception("MM8 recruit manifest requires objects");
    for (const auto &[key, child] : value.items())
        if (std::ranges::find(allowed, key) == allowed.end())
            throw Exception("Unknown MM8 recruit manifest property '{}'", key);
}

static int64_t manifestInteger(const Json &value) {
    if (!value.is_number_integer() || (value.is_number_unsigned() && value.get<uint64_t>() > uint64_t(INT64_MAX)))
        throw Exception("MM8 recruit manifest requires a signed64-representable integer");
    return value.get<int64_t>();
}

static int manifestInt(const Json &value) {
    const int64_t number = manifestInteger(value);
    if (number < INT_MIN || number > INT_MAX)
        throw Exception("MM8 recruit manifest integer exceeds its runtime domain");
    return static_cast<int>(number);
}

static uint32_t manifestVersion(const Json &value) {
    const int64_t version = manifestInteger(value);
    if (version <= 0 || version > UINT32_MAX)
        throw Exception("MM8 recruit definition version must be positive unsigned32");
    return static_cast<uint32_t>(version);
}

bool isBuiltinRecruitId(std::string_view id) {
    return id.starts_with("enroth:");
}

static CustomRecruitBuiltins parseCustomRecruitManifest(const Blob &manifest) {
    if (manifest.size() > 1024 * 1024)
        throw Exception("MM8 recruit manifest exceeds its 1MiB bounded input size");
    try {
        std::vector<std::set<std::string>> keys;
        const auto callback = [&keys](int depth, Json::parse_event_t event, Json &value) {
            if (depth > 32)
                throw Exception("MM8 recruit manifest exceeds its bounded nesting depth");
            if (event == Json::parse_event_t::object_start) {
                keys.emplace_back();
            } else if (event == Json::parse_event_t::object_end) {
                keys.pop_back();
            } else if (event == Json::parse_event_t::key && !keys.back().insert(value.get<std::string>()).second) {
                throw Exception("MM8 recruit manifest repeats a JSON property");
            }
            return true;
        };
        const Json source = Json::parse(manifest.str(), callback);
        requireManifestKeys(source, {"version", "game", "definitions", "instances"});
        if (manifestInteger(source.at("version")) != 1 || source.at("game").get<std::string>() != "mm8" ||
            !source.at("definitions").is_array() || !source.at("instances").is_array())
            throw Exception("Unsupported MM8 recruit manifest schema/title or collection type");
        std::vector<CustomRecruitDefinition> definitions;
        for (const Json &value : source.at("definitions")) {
            requireManifestKeys(value, {"id", "version", "name", "biography", "nativeClass", "portrait", "voice", "level",
                "birthYear", "experience", "skillPoints", "stats", "skills", "spells", "equipment", "health", "mana", "hireCost", "requiredQuestBit", "classForm",
                "placement", "appearance", "compatibleVersions"});
            const Json &equipment = value.at("equipment");
            if (!equipment.is_array() && equipment.get<std::string>() != "none")
                throw Exception("MM8 recruit equipment is \"none\" or an array of native item numbers");
            CustomRecruitDefinition definition;
            definition.identity.id = value.at("id").get<std::string>();
            if (isBuiltinRecruitId(definition.identity.id))
                throw Exception("MM8 recruit manifest cannot define '{}' in the reserved built-in namespace", definition.identity.id);
            definition.identity.definitionVersion = manifestVersion(value.at("version"));
            if (equipment.is_array())
                for (const auto &item : equipment)
                    definition.startingItems.push_back(static_cast<ItemId>(manifestInt(item)));
            definition.name = value.at("name").get<std::string>();
            definition.biography = value.value("biography", std::string());
            const auto cls = engineClass(manifestInt(value.at("nativeClass")));
            if (!cls)
                throw Exception("MM8 custom recruit requires an existing native class");
            definition.classType = *cls;
            if (value.contains("classForm")) {
                const Json &form = value.at("classForm");
                requireManifestKeys(form, {"id", "version"});
                definition.classForm = ClassFormRef{form.at("id").get<std::string>(), manifestVersion(form.at("version"))};
            }
            definition.portrait = manifestInt(value.at("portrait"));
            definition.voice = manifestInt(value.at("voice"));
            if (value.contains("level")) definition.level = manifestInt(value.at("level"));
            if (value.contains("birthYear")) definition.birthYear = manifestInt(value.at("birthYear"));
            if (value.contains("experience")) definition.experience = manifestInteger(value.at("experience"));
            if (value.contains("skillPoints")) {
                const int64_t points = manifestInteger(value.at("skillPoints"));
                if (points < 0 || points > UINT32_MAX)
                    throw Exception("MM8 initial skill points exceed unsigned32");
                definition.skillPoints = static_cast<uint32_t>(points);
            }
            if (value.contains("stats")) {
                const auto &stats = value.at("stats");
                if (!stats.is_array() || stats.size() != 7)
                    throw Exception("MM8 initial stats require exactly seven native-order values");
                for (size_t i = 0; i < 7; ++i)
                    definition.stats[i] = manifestInt(stats.at(i));
            }
            if (value.contains("skills")) {
                if (!value.at("skills").is_array())
                    throw Exception("MM8 initial skills require an array");
                for (const auto &skill : value.at("skills")) {
                    requireManifestKeys(skill, {"skill", "level", "mastery"});
                    const auto native = engineSkill(manifestInt(skill.at("skill")));
                    const int rank = manifestInt(skill.at("level"));
                    const int mastery = manifestInt(skill.at("mastery"));
                    if (!native || rank < 1 || rank > 63 || mastery < 1 || mastery > 4)
                        throw Exception("MM8 initial skill requires a native ID, rank1..63 and mastery1..4");
                    definition.skills.push_back({*native, CombinedSkillValue(rank, static_cast<Mastery>(mastery))});
                }
            }
            if (value.contains("spells")) {
                if (!value.at("spells").is_array())
                    throw Exception("MM8 initial spells require an array");
                for (const auto &spell : value.at("spells")) {
                    const auto native = engineSpell(manifestInt(spell));
                    if (!native)
                        throw Exception("MM8 initial spell references an unused or unsupported native slot");
                    definition.spells.push_back(*native);
                }
            }
            if (value.contains("health")) definition.health = manifestInt(value.at("health"));
            if (value.contains("mana")) definition.mana = manifestInt(value.at("mana"));
            if (value.contains("hireCost"))
                MM_WARNING("MM8 recruit '{}' sets a hireCost, which is ignored. Recruits join for free.", definition.identity.id);
            if (value.contains("requiredQuestBit")) definition.requiredQuestBit = manifestInt(value.at("requiredQuestBit"));
            if (value.contains("placement")) {
                const Json &placement = value.at("placement");
                requireManifestKeys(placement, {"house", "map"});
                definition.placement = RecruitVenue{static_cast<HouseId>(manifestInt(placement.at("house"))), placement.at("map").get<std::string>()};
            }
            if (value.contains("appearance")) {
                const Json &appearance = value.at("appearance");
                requireManifestKeys(appearance, {"id", "version"});
                definition.appearance = AppearanceRef{appearance.at("id").get<std::string>(), manifestVersion(appearance.at("version"))};
            }
            if (value.contains("compatibleVersions")) {
                if (!value.at("compatibleVersions").is_array())
                    throw Exception("MM8 recruit compatible versions require an array");
                for (const auto &version : value.at("compatibleVersions"))
                    definition.compatibleVersions.push_back(manifestVersion(version));
            }
            definitions.push_back(std::move(definition));
        }
        std::vector<CustomRecruitInstance> instances;
        for (const auto &value : source.at("instances")) {
            requireManifestKeys(value, {"id", "definition", "version"});
            instances.push_back({value.at("id").get<std::string>(), value.at("definition").get<std::string>(), manifestVersion(value.at("version"))});
            if (isBuiltinRecruitId(instances.back().instanceId))
                throw Exception("MM8 recruit manifest cannot add instance '{}' in the reserved built-in namespace", instances.back().instanceId);
        }
        return {std::move(definitions), std::move(instances)};
    } catch (const Json::exception &error) {
        throw Exception("Invalid MM8 recruit manifest: {}", error.what());
    }
}

CustomRecruitCatalog parseCustomRecruitCatalog(const Blob &manifest, const MM8ExtendedCharacterContext &context, const CustomRecruitRules &rules) {
    const auto parsed = parseCustomRecruitManifest(manifest);
    return CustomRecruitCatalog(parsed.definitions, parsed.instances, context, rules);
}

/**
 * @param form                          Class form a recruit definition names.
 * @param rules                         Rules the catalog is built with.
 * @return                              Whether `form` is a built-in Dragoon or Minotaur form that the class catalog
 *                                      lacks because its option is off.
 */
static bool isDisabledBuiltinForm(const std::optional<ClassFormRef> &form, const CustomRecruitRules &rules) {
    if (!form || !rules.classForms || (!isDragoonFormId(form->id) && !isEnhancedMinotaurFormId(form->id)))
        return false;
    return std::ranges::none_of(rules.classForms->registeredForms(), [&](const ClassFormRef &registered) { return registered.id == form->id; });
}

CustomRecruitCatalog loadCustomRecruitCatalog(const FileSystem &files, const MM8ExtendedCharacterContext &context, const CustomRecruitRules &rules,
                                              const CustomRecruitBuiltins &builtins) {
    assert(std::ranges::all_of(builtins.definitions, [](const auto &definition) { return isBuiltinRecruitId(definition.identity.id); }));
    assert(std::ranges::all_of(builtins.instances, [](const auto &instance) { return isBuiltinRecruitId(instance.instanceId); }));
    auto combined = builtins;
    CustomRecruitDependencies missing;
    if (files.exists(customRecruitManifestPath)) {
        auto parsed = parseCustomRecruitManifest(files.read(customRecruitManifestPath));
        std::map<std::string, bool, std::less<>> disabledIsDragoon;
        for (const auto &definition : parsed.definitions) {
            if (isDisabledBuiltinForm(definition.classForm, rules)) {
                MM_WARNING("MM8 recruit '{}' needs the class form '{}', whose option is off. It is not offered.",
                           definition.identity.id, definition.classForm->id);
                disabledIsDragoon.emplace(definition.identity.id, isDragoonFormId(definition.classForm->id));
            }
        }
        std::erase_if(parsed.definitions, [&](const CustomRecruitDefinition &definition) { return disabledIsDragoon.contains(definition.identity.id); });
        std::erase_if(parsed.instances, [&](const CustomRecruitInstance &instance) {
            const auto form = disabledIsDragoon.find(instance.definitionId);
            if (form == disabledIsDragoon.end())
                return false;
            if (form->second) {
                missing.dragoon = true;
            } else {
                missing.enhancedMinotaur = true;
            }
            return true;
        });
        std::ranges::move(parsed.definitions, std::back_inserter(combined.definitions));
        std::ranges::move(parsed.instances, std::back_inserter(combined.instances));
    }
    if (combined.definitions.empty() && combined.instances.empty() && !missing.any())
        return {};
    return CustomRecruitCatalog(combined.definitions, combined.instances, context, rules, missing);
}

} // namespace mm8
