#include "MM8PartyFieldProjection.h"

#include "MM8SpriteCarrier.h"

#include <utility>
#include <memory>
#include <vector>
#include <string>

#include "Engine/Party.h"
#include "Engine/Snapshots/MM8CharacterSnapshot.h"
#include "Engine/Snapshots/MM8CharacterBuffs.h"
#include "Engine/Snapshots/MM8CharacterPresentation.h"
#include "Engine/Snapshots/MM8CharacterBeacons.h"
#include "Engine/Snapshots/MM8CharacterResistances.h"
#include "Engine/Snapshots/MM8CharacterUsage.h"
#include "Engine/Snapshots/MM8PartyGlobals.h"
#include "Engine/Snapshots/MM8PartyHeader.h"
#include "Engine/Snapshots/MM8PartyBuffs.h"
#include "Engine/Snapshots/MM8OverlaySnapshot.h"
#include "Engine/Snapshots/MM8PartyContinuation.h"
#include "Engine/Snapshots/MM8PartyItemStores.h"

#include "Utility/Exception.h"

struct MM8PartyFieldProjection::CharacterResources {
    MM8CharacterPresentationContext presentation;
    MM8BeaconContext beacons;
    std::vector<MM8BeaconPreviews> previews;
};

MM8PartyFieldProjection::MM8PartyFieldProjection(const MM8PartyRecord &backing, const mm8::PortraitRules &portraits,
                                               const MM8InventoryContext &inventoryContext, bool allowEmptyNativeParty, const MM8SpriteCarrierContext *carrier)
    : _party(std::make_unique<Party>()), _backing(backing), _portraits(portraits), _inventoryContext(inventoryContext),
      _allowEmptyNativeParty(allowEmptyNativeParty), _carrier(carrier ? std::make_unique<MM8SpriteCarrierContext>(*carrier) : nullptr) {
    const std::vector<int> nativeMembers = backing.activeRosterIndexes();
    if (nativeMembers.empty() && !allowEmptyNativeParty)
        throw Exception("MM8 runtime field projection needs at least one occupied native member");
    // Party construction can use the live engine's defaults. Give this detached projection fresh, title-owned
    // character storage so an MM6 engine cannot leave its inventory shape on the first four MM8 records.
    PartyCharacters characters;
    characters.configureForTitle(GameTitle::MM8);
    _party->pCharacters = std::move(characters);
    _party->setActiveCharacterIndex(-1);
    applyMM8PartyHeader(backing, _party.get());
    applyMM8PartyGlobals(readMM8PartyGlobals(backing), _party.get());
    applyMM8PartyContinuation(backing, _party.get(), carrier);
    applyMM8PartyItemStores(backing, _inventoryContext, _party.get());
    applyMM8PartyBuffs(backing, _party.get());
    validateMM8PartyBuffOverlayHandles(*_party);
    for (int index = 0; index < MM8PartyRecord::rosterSize; ++index) {
        const MM8CharacterRecord record = backing.character(index);
        applyMM8CharacterProgression(record, &_party->pCharacters.rosterAt(index));
        applyMM8CharacterFlags(record, &_party->pCharacters.rosterAt(index));
        applyMM8CharacterAttributes(record, &_party->pCharacters.rosterAt(index));
        applyMM8CharacterConditions(record, &_party->pCharacters.rosterAt(index));
        applyMM8CharacterAppearance(record, _portraits, &_party->pCharacters.rosterAt(index));
        applyMM8CharacterRecovery(record, &_party->pCharacters.rosterAt(index));
        applyMM8CharacterResistances(record, &_party->pCharacters.rosterAt(index));
        applyMM8CharacterBuffs(readMM8CharacterBuffs(record), &_party->pCharacters.rosterAt(index));
        applyMM8CharacterUsage(readMM8CharacterUsage(record), &_party->pCharacters.rosterAt(index));
        applyMM8Inventory(record, _inventoryContext, &_party->pCharacters.rosterAt(index).inventory);
    }
    const std::vector<size_t> members(nativeMembers.begin(), nativeMembers.end());
    _party->pCharacters.setActiveRosterIds(members);
    // Selection is a transient session/UI policy, not inferred from this partial native field group.
}

MM8PartyFieldProjection::MM8PartyFieldProjection(const MM8PartyRecord &backing, const mm8::PortraitRules &portraits,
                                               const MM8InventoryContext &inventoryContext,
                                               const MM8CharacterPresentationContext &presentation,
                                               const MM8BeaconContext &beacons, std::span<const MM8BeaconPreviews> previews,
                                               bool allowEmptyNativeParty, const MM8SpriteCarrierContext *carrier)
    : MM8PartyFieldProjection(backing, portraits, inventoryContext, allowEmptyNativeParty, carrier) {
    if (previews.size() != MM8PartyRecord::rosterSize)
        throw Exception("Native MM8 character resources need a preview binding for every retained record");
    _characterResources = std::make_unique<CharacterResources>(presentation, beacons,
        std::vector<MM8BeaconPreviews>(previews.begin(), previews.end()));
    for (int index = 0; index < MM8PartyRecord::rosterSize; ++index) {
        const auto &preview = _characterResources->previews[index];
        if (preview.characterIdentity != "mm8:roster-" + std::to_string(index))
            throw Exception("Native MM8 preview identity differs from its retained character owner");
        Character &character = _party->pCharacters.rosterAt(index);
        const auto record = backing.character(index);
        applyMM8CharacterPresentation(readMM8CharacterPresentation(record), _characterResources->presentation, &character);
        applyMM8CharacterBeacons(record, _characterResources->beacons, preview, &character);
    }
}

MM8PartyFieldProjection::~MM8PartyFieldProjection() = default;

Party &MM8PartyFieldProjection::party() {
    return *_party;
}

const Party &MM8PartyFieldProjection::party() const {
    return *_party;
}

static MM8PartyRecord captureFieldGroups(const Party &party, const MM8PartyRecord &backing,
    const mm8::PortraitRules &portraits, const MM8InventoryContext &inventory,
    const MM8CharacterPresentationContext *presentation, const MM8BeaconContext *beacons,
    std::span<const MM8BeaconPreviews> previews, bool allowEmptyNativeParty, const MM8SpriteCarrierContext *carrier) {
    if (party.pCharacters.gameTitle() != GameTitle::MM8 ||
        party.pCharacters.rosterSize() != MM8PartyRecord::rosterSize || (party.pCharacters.empty() && !allowEmptyNativeParty))
        throw Exception("Native MM8 capture needs fifty records and explicitly supported occupied order");
    if (presentation || beacons) {
        if (!presentation || !beacons || previews.size() != MM8PartyRecord::rosterSize)
            throw Exception("Native MM8 field capture needs all fifty character resource bindings");
        for (size_t index = 0; index < previews.size(); ++index)
            if (previews[index].characterIdentity != "mm8:roster-" + std::to_string(index))
                throw Exception("Native MM8 field capture preview identity differs from its retained record");
    }
    const MM8PartyGlobals globals = captureMM8PartyGlobals(party);
    std::vector<int> members;
    for (size_t slot = 0; slot < party.pCharacters.size(); ++slot)
        members.push_back(static_cast<int>(party.pCharacters.rosterIdAt(slot)));
    MM8PartyRecord staged = backing;
    captureMM8PartyHeader(party, backing, &staged);
    for (int index = 0; index < MM8PartyRecord::rosterSize; ++index) {
        MM8CharacterRecord record = backing.character(index);
        const Character &character = party.pCharacters.rosterAt(index);
        captureMM8CharacterProgression(character, record, &record);
        captureMM8CharacterFlags(character, record, &record);
        captureMM8CharacterAttributes(character, record, &record);
        captureMM8CharacterConditions(character, record, &record);
        captureMM8CharacterAppearance(character, record, portraits, &record);
        captureMM8CharacterRecovery(character, record, &record);
        captureMM8CharacterResistances(character, record, &record);
        replaceMM8CharacterBuffs(captureMM8CharacterBuffs(character), &record);
        if (presentation) {
            replaceMM8CharacterPresentation(captureMM8CharacterPresentation(character, *presentation), &record);
            captureMM8CharacterBeacons(character, record, *beacons, previews[index], &record);
        }
        replaceMM8CharacterUsage(captureMM8CharacterUsage(character), &record);
        captureMM8Inventory(character.inventory, record, inventory, &record);
        staged.replaceCharacter(index, record);
    }
    replaceMM8PartyGlobals(globals, &staged);
    captureMM8PartyContinuation(party, staged, &staged, carrier);
    captureMM8PartyItemStores(party, staged, inventory, &staged);
    validateMM8PartyBuffOverlayHandles(party);
    captureMM8PartyBuffs(party, staged, &staged);
    staged.setActiveRosterIndexes(members);
    return staged;
}

MM8PartyRecord captureMM8PartyFieldGroups(const Party &party, const MM8PartyRecord &backing,
    const mm8::PortraitRules &portraits, const MM8InventoryContext &inventory,
    const MM8CharacterPresentationContext &presentation, const MM8BeaconContext &beacons,
    std::span<const MM8BeaconPreviews> previews, bool allowEmptyNativeParty, const MM8SpriteCarrierContext *carrier) {
    return captureFieldGroups(party, backing, portraits, inventory, &presentation, &beacons, previews, allowEmptyNativeParty, carrier);
}

MM8PartyRecord MM8PartyFieldProjection::capture() const {
    if (_characterResources)
        return captureFieldGroups(*_party, _backing, _portraits, _inventoryContext,
            &_characterResources->presentation, &_characterResources->beacons, _characterResources->previews, _allowEmptyNativeParty, _carrier.get());
    return captureFieldGroups(*_party, _backing, _portraits, _inventoryContext, nullptr, nullptr, {}, _allowEmptyNativeParty, _carrier.get());
}
