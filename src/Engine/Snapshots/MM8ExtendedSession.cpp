#include "MM8ExtendedSession.h"

#include <algorithm>
#include <climits>
#include <functional>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "Engine/MM8/MM8CustomRecruits.h"
#include "Engine/MM8/MM8SessionCompatibility.h"
#include "Engine/Party.h"
#include "Engine/Snapshots/MM8CapturePreparation.h"
#include "Engine/Snapshots/MM8ForkState.h"
#include "Engine/Snapshots/MM8SaveEnvelope.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"
#include "Utility/String/Ascii.h"

static_assert(std::is_nothrow_move_assignable_v<Party>);

static void requireDefinition(const MM8ForkCharacterBinding &binding, const mm8::CustomRecruitCatalog &catalog) {
    const auto instance = std::ranges::find(catalog.instances(), binding.instanceId, &mm8::CustomRecruitInstance::instanceId);
    const auto definition = catalog.findDefinition(binding.definitionId);
    if (!definition)
        throw mm8::SessionCompatibilityError("MM8 save needs recruit definition '{}' version {} for '{}', and no loaded recruit pack defines it",
                                             binding.definitionId, binding.definitionVersion, binding.instanceId);
    if (definition->identity.definitionVersion != binding.definitionVersion)
        throw mm8::SessionCompatibilityError("MM8 save needs recruit definition '{}' version {} for '{}'. The loaded pack has version {}, "
                                             "which does not accept saves made with version {}", binding.definitionId,
                                             binding.definitionVersion, binding.instanceId, definition->identity.definitionVersion,
                                             binding.definitionVersion);
    if (instance == catalog.instances().end() || instance->definitionId != binding.definitionId ||
        instance->definitionVersion != binding.definitionVersion)
        throw mm8::SessionCompatibilityError("MM8 save needs recruit '{}' of definition '{}', and the loaded recruit pack doesn't configure it",
                                             binding.instanceId, binding.definitionId);
}

void migrateMM8ExtendedSessionDefinitions(const mm8::CustomRecruitCatalog &catalog, MM8ExtendedRoster *state, MM8SaveEnvelope *packet) {
    std::map<std::string, std::pair<uint32_t, uint32_t>, std::less<>> migrated; // Instance to saved and current version.
    for (auto &row : state->characters) {
        auto &binding = row.binding;
        const auto instance = std::ranges::find(catalog.instances(), binding.instanceId, &mm8::CustomRecruitInstance::instanceId);
        const auto definition = catalog.findDefinition(binding.definitionId);
        if (instance == catalog.instances().end() || instance->definitionId != binding.definitionId || !definition ||
            definition->identity.definitionVersion == binding.definitionVersion || !mm8::acceptsSavedRecruitVersion(*definition, binding.definitionVersion))
            continue;
        migrated.emplace(binding.instanceId, std::pair(binding.definitionVersion, definition->identity.definitionVersion));
        binding.definitionVersion = definition->identity.definitionVersion;
    }
    if (migrated.empty())
        return;
    Blob roster;
    encodeMM8ExtendedRoster(*state, GameTitle::MM8, &roster);
    packet->replace(MM8_EXTENDED_ROSTER_ENTRY, std::move(roster), MM8SaveOutputPolicy::PORT_SESSION);
    const bool savedFork = std::ranges::any_of(packet->entries(), [](const auto &entry) {
        return ascii::noCaseEquals(entry.name, MM8_FORK_STATE_ENTRY);
    });
    if (!savedFork)
        return;
    MM8ForkState fork;
    decodeMM8ForkState(packet->read(MM8_FORK_STATE_ENTRY), GameTitle::MM8, &fork);
    for (auto &character : fork.characters) {
        const auto found = migrated.find(character.instanceId);
        if (found != migrated.end() && character.definitionVersion == found->second.first)
            character.definitionVersion = found->second.second;
    }
    Blob bytes;
    encodeMM8ForkState(fork, GameTitle::MM8, &bytes);
    packet->replace(MM8_FORK_STATE_ENTRY, std::move(bytes), MM8SaveOutputPolicy::PORT_SESSION);
}

static std::vector<MM8ForkCharacterBinding> savedBindings(const MM8ExtendedRoster &state) {
    auto result = makeMM8NativeForkContext().bindings();
    for (const auto &row : state.characters)
        result.push_back(row.binding);
    std::ranges::sort(result, {}, &MM8ForkCharacterBinding::rosterIndex);
    validateMM8ExtendedRosterBindings(state, result);
    return result;
}

void validateMM8ExtendedSessionRoster(const MM8ExtendedRoster &state, const mm8::CustomRecruitCatalog &catalog,
                                      const MM8ExtendedCharacterContext &context) {
    if (state.characters.empty())
        throw Exception("MM8 required additional-body owner must contain retained additional characters");
    (void)savedBindings(state);
    for (const auto &row : state.characters) {
        requireDefinition(row.binding, catalog);
        auto character = std::make_unique<Character>();
        applyMM8ExtendedCharacter(row, context, character.get());
    }
}

static std::string referenceIdentity(const Party &source, int64_t value, bool oneBased) {
    const int64_t empty = oneBased ? 0 : -1;
    if (value == empty)
        return {};
    if (value < (oneBased ? 1 : 0))
        throw Exception("MM8 extended provenance contains an invalid negative source");
    const auto index = static_cast<uint64_t>(value - (oneBased ? 1 : 0));
    if (index >= source.pCharacters.rosterSize())
        throw Exception("MM8 extended provenance references an absent retained instance");
    return source.pCharacters.mm8BindingForRoster(index).instanceId;
}

static MM8ExtendedRoster captureAdditional(const Party &source, const mm8::CustomRecruitCatalog &catalog,
                                           const MM8ExtendedCharacterContext &context, const MM8ExtendedRoster *original) {
    if (source.pCharacters.gameTitle() != GameTitle::MM8 || source.pCharacters.rosterSize() <= 50 || source.pCharacters.empty())
        throw Exception("MM8 additional capture needs a complete extended roster and occupied party");
    if (original) {
        validateMM8ExtendedSessionRoster(*original, catalog, context);
        if (original->characters.size() != source.pCharacters.rosterSize() - 50)
            throw Exception("MM8 retained capture cannot invent or discard an additional body");
    }
    auto prepared = prepareMM8CaptureCoordinates(source);
    std::map<size_t, const MM8ExtendedCharacter *> previous;
    if (original)
        for (const auto &row : original->characters)
            previous.emplace(row.binding.rosterIndex, &row);
    MM8ExtendedRoster result;
    result.characters.reserve(source.pCharacters.rosterSize() - 50);
    for (size_t index = 50; index < source.pCharacters.rosterSize(); ++index) {
        const auto &binding = source.pCharacters.mm8BindingForRoster(index);
        requireDefinition(binding, catalog);
        MM8ExtendedCharacter row;
        if (original) {
            const auto found = previous.find(index);
            if (found == previous.end())
                throw Exception("MM8 retained additional body is missing");
            row = *found->second;
            if (row.binding.instanceId != binding.instanceId || row.binding.definitionId != binding.definitionId ||
                row.binding.definitionVersion != binding.definitionVersion)
                throw Exception("MM8 retained body identity differs from its saved storage binding");
            if (row.firstHirePaid && !source.pCharacters.mm8FirstHirePaid(index))
                throw Exception("MM8 retained capture cannot forget a settled first-hire receipt");
        } else {
            row.binding = binding;
            row.body = catalog.initialBody(binding.definitionId);
        }
        row.firstHirePaid = source.pCharacters.mm8FirstHirePaid(index);
        captureMM8ExtendedCharacter(prepared->pCharacters.rosterAt(index), row, context, &row);
        result.characters.push_back(std::move(row));
    }
    for (size_t slot = 0; slot < source.pCharacters.size(); ++slot)
        result.occupiedInstanceIds.push_back(source.pCharacters.mm8BindingForRoster(source.pCharacters.rosterIdAt(slot)).instanceId);
    for (int slot = 0; slot < 20; ++slot) {
        const auto key = static_cast<PartyBuff>(slot);
        const auto &buff = source.pPartyBuffs[key];
        auto &receipt = result.partyBuffs[slot];
        receipt.casterInstanceId = referenceIdentity(source, buff.caster, false);
        const auto role = mm8ExtendedBuffMetadataRole(key, buff);
        if (role == MM8BuffMetadataRole::POWER)
            receipt.powerInstanceId = referenceIdentity(source, buff.power, true);
        if (role == MM8BuffMetadataRole::OVERLAY)
            receipt.overlayInstanceId = referenceIdentity(source, buff.overlayId, true);
    }
    validateMM8ExtendedRosterBindings(result, source.pCharacters.mm8Bindings());
    return result;
}

MM8ExtendedRoster captureMM8FreshAdditionalCharacters(const Party &source, const mm8::CustomRecruitCatalog &catalog,
                                                     const MM8ExtendedCharacterContext &context) {
    return captureAdditional(source, catalog, context, nullptr);
}

MM8ExtendedRoster captureMM8RetainedAdditionalCharacters(const Party &source, const MM8ExtendedRoster &original,
                                                        const mm8::CustomRecruitCatalog &catalog,
                                                        const MM8ExtendedCharacterContext &context) {
    return captureAdditional(source, catalog, context, &original);
}

static int resolveReference(const Party &party, std::string_view identity) {
    if (identity.empty())
        return -1;
    const auto index = party.pCharacters.mm8RosterForInstance(identity);
    if (!index || *index > INT_MAX)
        throw Exception("MM8 extended reference has no representable retained instance");
    return static_cast<int>(*index);
}

static uint16_t restoreMetadata(const Party &party, std::string_view identity, uint16_t native) {
    const int index = resolveReference(party, identity);
    if (index >= UINT16_MAX)
        throw Exception("MM8 additional metadata reference exceeds its runtime word capacity");
    const int value = index + 1;
    const int shadow = index >= 50 ? 0 : value;
    if (value > UINT16_MAX || native != shadow)
        throw Exception("MM8 additional metadata receipt differs from its native core placeholder");
    return static_cast<uint16_t>(value);
}

void applyMM8AdditionalCharacters(const MM8ExtendedRoster &state, const mm8::CustomRecruitCatalog &catalog,
                                 const MM8ExtendedCharacterContext &context, Party *party) {
    validateMM8ExtendedSessionRoster(state, catalog, context);
    if (party->pCharacters.gameTitle() != GameTitle::MM8 || party->pCharacters.rosterSize() != 50)
        throw Exception("MM8 additional bodies must compose over exactly the native fifty");
    std::vector<const MM8ExtendedCharacter *> rows;
    for (const auto &row : state.characters)
        rows.push_back(&row);
    std::ranges::sort(rows, [](const auto *a, const auto *b) { return a->binding.rosterIndex < b->binding.rosterIndex; });
    std::vector<Character> bodies;
    std::vector<MM8ForkCharacterBinding> bindings;
    std::vector<uint8_t> paid;
    bodies.reserve(rows.size());
    for (const auto *row : rows) {
        auto character = std::make_unique<Character>();
        applyMM8ExtendedCharacter(*row, context, character.get());
        character->mm8RecruitAppearance = catalog.recruitAppearance(row->binding.definitionId);
        bodies.push_back(std::move(*character));
        bindings.push_back(row->binding);
        paid.push_back(row->firstHirePaid);
    }
    auto staged = std::make_unique<Party>(*party);
    staged->pCharacters = staged->pCharacters.withMM8AdditionalCharacters(bodies, bindings, paid);
    std::vector<size_t> occupied;
    std::vector<size_t> nativeOrder;
    for (const auto &id : state.occupiedInstanceIds) {
        const int index = resolveReference(*staged, id);
        if (index < 0)
            throw Exception("MM8 additional occupied order contains an external source");
        occupied.push_back(static_cast<size_t>(index));
        if (index < 50)
            nativeOrder.push_back(static_cast<size_t>(index));
    }
    if (nativeOrder.size() != party->pCharacters.size())
        throw Exception("MM8 additional occupied order differs from its native core subsequence");
    for (size_t slot = 0; slot < nativeOrder.size(); ++slot)
        if (nativeOrder[slot] != party->pCharacters.rosterIdAt(slot))
            throw Exception("MM8 additional occupied order disagrees with the native core");
    staged->pCharacters.setActiveRosterIds(occupied);
    staged->setActiveCharacterIndex(-1);
    for (int slot = 0; slot < 20; ++slot) {
        const auto key = static_cast<PartyBuff>(slot);
        auto &buff = staged->pPartyBuffs[key];
        const auto &receipt = state.partyBuffs[slot];
        const int caster = resolveReference(*staged, receipt.casterInstanceId);
        if (buff.caster != (caster >= 50 ? -1 : caster))
            throw Exception("MM8 additional caster receipt differs from its native core placeholder");
        buff.caster = caster;
        const auto role = mm8ExtendedBuffMetadataRole(key, buff, !receipt.overlayInstanceId.empty());
        if ((!receipt.powerInstanceId.empty() && role != MM8BuffMetadataRole::POWER) ||
            (!receipt.overlayInstanceId.empty() && role != MM8BuffMetadataRole::OVERLAY))
            throw Exception("MM8 additional buff receipt differs from its typed native metadata role");
        if (role == MM8BuffMetadataRole::POWER)
            buff.power = restoreMetadata(*staged, receipt.powerInstanceId, buff.power);
        if (role == MM8BuffMetadataRole::OVERLAY)
            buff.overlayId = restoreMetadata(*staged, receipt.overlayInstanceId, buff.overlayId);
    }
    *party = std::move(*staged);
}
