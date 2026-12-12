#include "MM8EnhancedMinotaurAdoption.h"

#include <optional>
#include <type_traits>
#include <utility>
#include <vector>

#include "Engine/MM8/MM8CharacterClass.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8SessionCompatibility.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/Party.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8InventorySnapshot.h"

namespace mm8 {
namespace {

bool builtin(const ClassFormIdentity &identity) noexcept {
    return identity.form && isEnhancedMinotaurFormId(identity.form->id);
}

void validateEquipment(const Character &character, const ClassFormIdentity &identity, const MM8InventoryContext &items) {
    for (const auto entry : character.inventory.equipment())
        if (!enhancedMinotaurAllowsItemType(identity, items.definition(entry->itemId).fields.type))
            throw SessionCompatibilityError("Enhanced MM8 Minotaur has incompatible equipped headgear, boots or shield");
}

void validateMagic(const Character &character, const ResolvedClassForm &form) {
    for (int nativeSkillIndex : {16, 17, 18, 19, 20}) {
        const auto learned = character.getSkillValue(*engineSkill(nativeSkillIndex));
        const int ceiling = form.rules.masteryCaps[nativeSkillIndex];
        if (learned && std::to_underlying(learned.mastery()) > ceiling)
            throw SessionCompatibilityError("Enhanced MM8 Minotaur path cannot retain the stored magic mastery");
        for (int place = 1; place <= 11; ++place) {
            const int nativeSpellId = (nativeSkillIndex - 12) * 11 + place;
            if (character.knowsSpell(*engineSpell(nativeSpellId)) &&
                std::to_underlying(spellbookMastery(static_cast<ItemId>(399 + nativeSpellId))) > ceiling)
                throw SessionCompatibilityError("Enhanced MM8 Minotaur path cannot retain the stored spell");
        }
    }
}

} // namespace

bool enhancedMinotaurAllowsItemType(const ClassFormIdentity &identity, ItemType type) noexcept {
    return !builtin(identity) || (type != ITEM_TYPE_HELMET && type != ITEM_TYPE_BOOTS && type != ITEM_TYPE_SHIELD);
}

void validateEnhancedMinotaurEquipment(const Party &party, const MM8InventoryContext &items) {
    if (party.pCharacters.gameTitle() != GameTitle::MM8)
        throw SessionCompatibilityError("Enhanced MM8 Minotaur equipment validation requires its title-owned roster");
    for (const auto &character : party.pCharacters.roster()) {
        if (character.mm8ClassForm && isEnhancedMinotaurFormId(character.mm8ClassForm->id))
            validateEquipment(character, characterClassIdentity(character), items);
    }
}

void adoptEnhancedMinotaurRoster(PartyCharacters *characters, const ClassFormCatalog &forms,
                                 const MM8InventoryContext &items, EnhancedMinotaurPath path) {
    if (!characters || characters->gameTitle() != GameTitle::MM8)
        throw SessionCompatibilityError("Enhanced MM8 Minotaur adoption requires its title-owned roster");
    // Validate the selected default even when the roster happens to contain no native family body.
    (void)forms.resolve(8, enhancedMinotaurClass(path, false).form);
    (void)forms.resolve(9, enhancedMinotaurClass(path, true).form);
    struct Change { size_t roster; std::optional<ClassFormRef> form; };
    std::vector<Change> changes;
    for (size_t roster = 0; roster < characters->rosterSize(); ++roster) {
        const auto &character = characters->rosterAt(roster);
        const auto native = nativeClass(character.classType);
        if (!native || (*native != 8 && *native != 9))
            continue;
        const auto current = characterClassIdentity(character);
        if (current.form && !builtin(current))
            continue;
        const auto target = current.form ? current : enhancedMinotaurClass(path, *native == 9);
        const auto &resolved = forms.resolve(target.nativeShadow, target.form);
        validateMagic(character, resolved);
        validateEquipment(character, target, items);
        if (!current.form)
            changes.push_back({roster, target.form});
    }
    static_assert(std::is_nothrow_swappable_v<std::optional<ClassFormRef>>);
    for (auto &change : changes)
        characters->rosterAt(change.roster).mm8ClassForm.swap(change.form);
}

void adoptEnhancedMinotaurRoster(PartyCharacters *characters, const MM8SessionResources &resources) {
    if (!characters || characters->gameTitle() != GameTitle::MM8)
        throw SessionCompatibilityError("Enhanced MM8 Minotaur adoption requires its title-owned roster");
    if (resources.enhancedMinotaurDefaultPath) {
        if (!resources.classForms)
            throw SessionCompatibilityError("Enhanced MM8 Minotaur adoption requires its immutable class provider");
        adoptEnhancedMinotaurRoster(characters, *resources.classForms, resources.inventory, *resources.enhancedMinotaurDefaultPath);
    } else {
        for (const auto &character : characters->roster())
            if (character.mm8ClassForm && isEnhancedMinotaurFormId(character.mm8ClassForm->id))
                validateEquipment(character, characterClassIdentity(character), resources.inventory);
    }
}

void adoptEnhancedMinotaurs(Party *party, const ClassFormCatalog &forms, const MM8InventoryContext &items, EnhancedMinotaurPath path) {
    if (!party)
        throw SessionCompatibilityError("Enhanced MM8 Minotaur adoption requires a party owner");
    adoptEnhancedMinotaurRoster(&party->pCharacters, forms, items, path);
}

void adoptEnhancedMinotaurs(Party *party, const MM8SessionResources &resources) {
    if (!party)
        throw SessionCompatibilityError("Enhanced MM8 Minotaur adoption requires a party owner");
    adoptEnhancedMinotaurRoster(&party->pCharacters, resources);
}

} // namespace mm8
