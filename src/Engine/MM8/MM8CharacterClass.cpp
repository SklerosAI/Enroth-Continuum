#include "MM8CharacterClass.h"

#include <algorithm>
#include <array>
#include <memory>
#include <type_traits>
#include <utility>
#include <vector>
#include <cstdint>

#include "Engine/Engine.h"
#include "Engine/MM8/MM8ClassForms.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8NativeClassEvent.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/MM8/MM8StatCondition.h"
#include "Engine/MM8/MM8AgeStats.h"
#include "Engine/Objects/Character.h"
#include "Engine/Party.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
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

Condition characterStatCondition(const Character &character) {
    const auto &catalog = liveClassForms();
    (void)characterClassForm(character, catalog);
    return actualStatCondition(catalog.combatRules(), [&](Condition condition) { return character.conditions.has(condition); });
}

int characterConditionStatPercent(const Character &character, Attribute stat) {
    const auto &catalog = liveClassForms();
    (void)characterClassForm(character, catalog);
    return actualStatConditionPercent(catalog.combatRules(), stat, [&](Condition condition) { return character.conditions.has(condition); });
}

int characterStatAfterAgeAndCondition(const Character &character, Attribute stat) {
    const auto &catalog = liveClassForms();
    (void)characterClassForm(character, catalog);
    const int condition = actualStatConditionPercent(catalog.combatRules(), stat,
        [&](Condition candidate) { return character.conditions.has(candidate); });
    return statAfterAgeAndCondition(catalog.combatRules(), stat, character.GetActualAge(), character._stats[stat], condition);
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

void resetCharacterCreation(Character &character, const ClassFormIdentity &identity) {
    const auto &form = liveClassForms().resolve(identity.nativeShadow, identity.form);
    if (identity.form ? !form.playerCreation : !isStartingClass(identity.nativeShadow))
        throw Exception("MM8 creation requires a native starting class or an explicit starting-form opt-in");
    auto staged = std::make_unique<Character>(character);
    staged->classType = *engineClass(identity.nativeShadow);
    staged->mm8ClassForm = identity.form;
    staged->uBirthYear = 1152;
    for (int skill = 0; skill < kSkillCount; ++skill)
        staged->setSkillValue(*engineSkill(skill), form.rules.startingSkills[skill] == 2 ? CombinedSkillValue::novice() : CombinedSkillValue::none());
    for (Attribute stat : allStatAttributes())
        staged->_stats[stat] = form.rules.startingStats[std::to_underlying(stat)].base;
    staged->health = staged->GetMaxHealth();
    staged->mana = staged->GetMaxMana();
    static_assert(std::is_nothrow_move_assignable_v<Character>);
    character = std::move(*staged);
}

ClassFormTransitionPlan prepareClassFormPromotion(const ClassFormCatalog &catalog, const ClassFormIdentity &current,
                                                  const ClassFormIdentity &exactTarget) {
    const auto &source = catalog.resolve(current.nativeShadow, current.form);
    (void)catalog.resolve(exactTarget.nativeShadow, exactTarget.form);
    const auto edge = std::ranges::find(source.promotions, exactTarget, &ClassFormPromotion::target);
    if (edge == source.promotions.end())
        throw Exception("MM8 class promotion requires an exact direct declared edge");
    if (edge->vitals != ClassPromotionVitalsPolicy::CLASS_PROMOTION_VITALS_PRESERVE_CURRENT)
        throw Exception("MM8 class promotion has an unsupported vitals policy");
    return {current, exactTarget, edge->vitals};
}

ClassFormTransitionPlan prepareNativeClassAssignment(const ClassFormCatalog &catalog, const ClassFormIdentity &current,
                                                     const ClassFormIdentity &exactTarget) {
    if (current.form || exactTarget.form)
        throw Exception("Native MM8 class assignment cannot discard or infer a registered form");
    (void)catalog.resolve(current.nativeShadow);
    (void)catalog.resolve(exactTarget.nativeShadow);
    return {current, exactTarget};
}

struct CharacterClassTransaction::State {
    struct Change {
        size_t rosterIndex;
        Class sourceClass;
        Class targetClass;
        std::optional<ClassFormRef> sourceForm;
        std::optional<ClassFormRef> targetForm;
        std::optional<ClassFormRef> publishForm;
        std::optional<NativeClassSetAssignment> nativeSet;
    };
    const Party *party = nullptr; // Identity fence only. Always compare to pParty before dereferencing the live Party.
    uint64_t resources = 0;
    uint64_t session = 0;
    std::vector<MM8ForkCharacterBinding> bindings;
    std::vector<size_t> occupied;
    int activeIndex = -1;
    std::vector<Change> changes;
    bool attempted = false;
    bool committed = false;
};

CharacterClassTransaction::CharacterClassTransaction() = default;
CharacterClassTransaction::~CharacterClassTransaction() = default;
CharacterClassTransaction::CharacterClassTransaction(CharacterClassTransaction &&) noexcept = default;
CharacterClassTransaction &CharacterClassTransaction::operator=(CharacterClassTransaction &&) noexcept = default;

CharacterClassTransaction CharacterClassTransaction::prepare(std::span<const CharacterClassTransitionRequest> requests,
                                                            Operation operation) {
    const auto &catalog = liveClassForms();
    if (!pParty || pParty->pCharacters.gameTitle() != GameTitle::MM8 || requests.empty())
        throw Exception("MM8 class transaction requires a nonempty explicit live roster selection");
    CharacterClassTransaction result;
    result._state = std::make_unique<State>();
    auto &state = *result._state;
    state.party = pParty;
    state.resources = engine->_mm8SessionResources->generation();
    state.session = mm8SessionBackingGeneration();
    state.bindings = pParty->pCharacters.mm8Bindings();
    state.activeIndex = pParty->hasActiveCharacter() ? pParty->activeCharacterIndex() : -1;
    for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
        state.occupied.push_back(pParty->pCharacters.rosterIdAt(slot));
    state.changes.reserve(requests.size());
    for (const auto &request : requests) {
        const auto roster = pParty->pCharacters.mm8RosterForInstance(request.instanceId);
        if (!roster || std::ranges::find(state.changes, *roster, &State::Change::rosterIndex) != state.changes.end())
            throw Exception("MM8 class transaction needs unique retained instance identities");
        const auto &character = pParty->pCharacters.rosterAt(*roster);
        const auto current = characterClassIdentity(character);
        if (current != request.expectedSource)
            throw Exception("MM8 class transaction source changed before preparation");
        const auto plan = operation == Operation::PROMOTION ? prepareClassFormPromotion(catalog, current, request.exactTarget) :
            prepareNativeClassAssignment(catalog, current, request.exactTarget);
        std::optional<NativeClassSetAssignment> nativeSet;
        if (operation == Operation::NATIVE_SET)
            nativeSet = prepareNativeClassSetAssignment(character, plan.target.nativeShadow, engine->_mm8SessionResources->view().portraits);
        state.changes.push_back({*roster, *engineClass(plan.source.nativeShadow), *engineClass(plan.target.nativeShadow),
            plan.source.form, plan.target.form, plan.target.form, std::move(nativeSet)});
    }
    return result;
}

bool CharacterClassTransaction::stillCurrent() const noexcept {
    return _state && !_state->attempted && matchesState(false);
}

bool CharacterClassTransaction::committedStillCurrent() const noexcept {
    return _state && _state->committed && matchesState(true);
}

bool CharacterClassTransaction::matchesState(bool terminal) const noexcept {
    if (!_state || !engine || engine->gameTitle() != GameTitle::MM8 || !pParty ||
        _state->party != pParty || !engine->_mm8SessionResources ||
        _state->resources != engine->_mm8SessionResources->generation() || _state->session != mm8SessionBackingGeneration())
        return false;
    const auto &state = *_state;
    const auto &characters = pParty->pCharacters;
    if (characters.gameTitle() != GameTitle::MM8 || characters.rosterSize() != state.bindings.size() ||
        characters.mm8Bindings().size() != state.bindings.size() || characters.size() != state.occupied.size() ||
        state.activeIndex != (pParty->hasActiveCharacter() ? pParty->activeCharacterIndex() : -1))
        return false;
    const auto &bindings = characters.mm8Bindings();
    for (size_t index = 0; index < bindings.size(); ++index)
        if (bindings[index].instanceId != state.bindings[index].instanceId ||
            bindings[index].definitionId != state.bindings[index].definitionId ||
            bindings[index].definitionVersion != state.bindings[index].definitionVersion ||
            bindings[index].rosterIndex != state.bindings[index].rosterIndex)
            return false;
    for (size_t slot = 0; slot < characters.size(); ++slot)
        if (characters.rosterIdAt(slot) != state.occupied[slot])
            return false;
    for (const auto &change : state.changes) {
        const auto &character = characters.roster()[change.rosterIndex];
        if (character.classType != (terminal ? change.targetClass : change.sourceClass) ||
            character.mm8ClassForm != (terminal ? change.targetForm : change.sourceForm) ||
            (change.nativeSet && !(terminal ? change.nativeSet->committedStillCurrent(character) : change.nativeSet->stillCurrent(character))))
            return false;
    }
    return true;
}

bool CharacterClassTransaction::commit() noexcept {
    if (!_state || _state->attempted)
        return false;
    const bool current = stillCurrent();
    _state->attempted = true;
    if (!current)
        return false;
    static_assert(std::is_nothrow_swappable_v<std::optional<ClassFormRef>>);
    for (auto &change : _state->changes) {
        auto &character = pParty->pCharacters.roster()[change.rosterIndex];
        if (change.nativeSet) {
            change.nativeSet->applyUnchecked(character); // Every source has already passed the complete batch fence.
        } else {
            character.mm8ClassForm.swap(change.publishForm);
            character.classType = change.targetClass;
        }
    }
    _state->committed = true;
    return true;
}

CharacterClassTransaction prepareCharacterClassPromotions(std::span<const CharacterClassTransitionRequest> requests) {
    return CharacterClassTransaction::prepare(requests, CharacterClassTransaction::Operation::PROMOTION);
}

CharacterClassTransaction prepareNativeCharacterClassAssignments(std::span<const CharacterClassTransitionRequest> requests) {
    return CharacterClassTransaction::prepare(requests, CharacterClassTransaction::Operation::NATIVE_ASSIGNMENT);
}

CharacterClassTransaction prepareNativeCharacterClassSetAssignments(std::span<const CharacterClassTransitionRequest> requests) {
    return CharacterClassTransaction::prepare(requests, CharacterClassTransaction::Operation::NATIVE_SET);
}

} // namespace mm8
