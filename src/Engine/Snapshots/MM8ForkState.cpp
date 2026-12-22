#include "MM8ForkState.h"

#include <algorithm>
#include <array>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "Engine/MM8/MM8RecruitCatalog.h"
#include "Engine/MM8/MM8Roster.h"
#include "Engine/Party.h"
#include "Engine/MM8/MM8Storage.h"
#include "Engine/MM8/MM8SessionCompatibility.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static constexpr size_t maximumForkBytes = 5 * 1024 * 1024;
static constexpr size_t forkHeaderBytes = 20;

static void requireForkTitle(GameTitle title) {
    if (title != GameTitle::MM8)
        throw Exception("MM8 fork state requires the MM8 title");
}

static bool forkIdentityComponent(std::string_view text) {
    return !text.empty() && text.front() >= 'a' && text.front() <= 'z' &&
        std::ranges::all_of(text, [](char c) {
            return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-';
        });
}

static void requireForkIdentity(std::string_view id) {
    const size_t separator = id.find(':');
    if (id.size() > 128 || separator == std::string_view::npos || separator != id.rfind(':') ||
        !forkIdentityComponent(id.substr(0, separator)) || !forkIdentityComponent(id.substr(separator + 1)))
        throw Exception("MM8 fork state contains a malformed stable identity");
}

static void validateForkState(const MM8ForkState &state) {
    mm8::validateStorageItems(state.storage);
    const bool hasCollectedArtifact = std::ranges::any_of(state.collection.collected, [](bool value) { return value; });
    if (!state.collection.initialized && hasCollectedArtifact)
        throw Exception("MM8 collection bits require an initialized versioned ledger");
    std::set<std::string_view> instances;
    if (state.characters.size() > maximumForkBytes / 12)
        throw Exception("MM8 fork state exceeds its bounded character count");
    for (const auto &character : state.characters) {
        requireForkIdentity(character.instanceId);
        requireForkIdentity(character.definitionId);
        if (!character.definitionVersion || !instances.insert(character.instanceId).second)
            throw Exception("MM8 fork state contains a duplicate or unversioned instance");
    }
}

MM8ForkContext::MM8ForkContext(GameTitle title, std::span<const MM8ForkCharacterBinding> bindings) {
    requireForkTitle(title);
    std::vector<MM8ForkCharacterBinding> copied(bindings.begin(), bindings.end());
    std::ranges::sort(copied, {}, &MM8ForkCharacterBinding::instanceId);
    const mm8::RecruitCatalog natives;
    std::set<size_t> indexes;
    std::string_view previous;
    for (const auto &binding : copied) {
        requireForkIdentity(binding.instanceId);
        requireForkIdentity(binding.definitionId);
        if (!binding.definitionVersion || binding.instanceId == previous || !indexes.insert(binding.rosterIndex).second)
            throw Exception("MM8 fork context contains duplicate or unversioned live bindings");
        if (std::string_view(binding.instanceId).starts_with("mm8:")) {
            const auto native = natives.find(binding.instanceId);
            if (!native || !native->nativeRosterIndex || static_cast<size_t>(*native->nativeRosterIndex) != binding.rosterIndex ||
                binding.definitionId != native->id || binding.definitionVersion != native->definitionVersion)
                throw Exception("MM8 fork context cannot rebind a native character identity");
        } else if (binding.rosterIndex < mm8::kRosterSize) {
            throw Exception("A custom MM8 instance cannot replace a retained native record");
        }
        previous = binding.instanceId;
    }
    _bindings = std::move(copied);
}

MM8ForkContext makeMM8NativeForkContext(const mm8::RecruitCatalog &catalog) {
    std::vector<MM8ForkCharacterBinding> bindings;
    for (const auto &identity : catalog.identities())
        if (identity.nativeRosterIndex)
            bindings.push_back({identity.id, identity.id, identity.definitionVersion, static_cast<size_t>(*identity.nativeRosterIndex)});
    return MM8ForkContext(GameTitle::MM8, bindings);
}

MM8ForkContext makeMM8NativeForkContext() {
    return makeMM8NativeForkContext(mm8::RecruitCatalog());
}

MM8ForkState makeMM8NeutralForkState(const MM8ForkContext &context) {
    MM8ForkState state;
    for (const auto &binding : context.bindings())
        state.characters.push_back({binding.instanceId, binding.definitionId, binding.definitionVersion, false});
    return state;
}

static void appendForkWord(std::string *bytes, uint32_t word, size_t width = 4) {
    for (size_t i = 0; i < width; i++)
        bytes->push_back(static_cast<char>(word >> (8 * i)));
}

static uint32_t takeForkWord(std::string_view bytes, size_t *offset, size_t width = 4) {
    if (*offset > bytes.size() || width > bytes.size() - *offset)
        throw Exception("MM8 fork state is truncated");
    uint32_t word = 0;
    for (size_t i = 0; i < width; i++)
        word |= static_cast<uint32_t>(static_cast<unsigned char>(bytes[(*offset)++])) << (8 * i);
    return word;
}

static uint64_t packForkBits(const std::array<bool, 43> &bits) {
    uint64_t mask = 0;
    for (size_t i = 0; i < bits.size(); ++i)
        mask |= uint64_t(bits[i]) << i;
    return mask;
}

static std::array<bool, 43> unpackForkBits(uint64_t mask) {
    std::array<bool, 43> bits = {};
    for (size_t i = 0; i < bits.size(); ++i)
        bits[i] = (mask >> i) & 1;
    return bits;
}

void encodeMM8ForkState(const MM8ForkState &state, GameTitle title, Blob *dst) {
    requireForkTitle(title);
    validateForkState(state);
    std::string bytes = "EC8F";
    const bool collectionStorage = state.collection.initialized || !state.storage.empty();
    const uint32_t version = !state.recovery.empty() ? 4 : collectionStorage ? 3 : state.fortune.empty() ? 1 : 2;
    appendForkWord(&bytes, version);
    appendForkWord(&bytes, 8);
    appendForkWord(&bytes, state.architectRingClaimed | (state.warlordRingClaimed << 1) | (state.magisterRingClaimed << 2));
    appendForkWord(&bytes, static_cast<uint32_t>(state.characters.size()));
    auto characters = state.characters;
    std::ranges::sort(characters, {}, &MM8ForkCharacterState::instanceId);
    for (const auto &character : characters) {
        const size_t required = 12 + character.instanceId.size() + character.definitionId.size();
        if (required > maximumForkBytes - bytes.size())
            throw Exception("MM8 fork state exceeds its bounded byte size");
        appendForkWord(&bytes, static_cast<uint32_t>(character.instanceId.size()), 2);
        appendForkWord(&bytes, static_cast<uint32_t>(character.definitionId.size()), 2);
        appendForkWord(&bytes, character.definitionVersion);
        appendForkWord(&bytes, character.architectAlchemyTraining);
        bytes += character.instanceId;
        bytes += character.definitionId;
    }
    if (version >= 2) {
        const Blob fortune = mm8::encodeFortuneState(state.fortune);
        if (fortune.size() + 4 > maximumForkBytes - bytes.size())
            throw Exception("MM8 Fortune receipts exceed the bounded fork owner");
        appendForkWord(&bytes, static_cast<uint32_t>(fortune.size()));
        bytes += fortune.str();
    }
    if (version >= 3) {
        appendForkWord(&bytes, state.collection.initialized);
        uint64_t collected = 0;
        for (size_t i = 0; i < state.collection.collected.size(); ++i)
            collected |= uint64_t(state.collection.collected[i]) << i;
        appendForkWord(&bytes, static_cast<uint32_t>(collected));
        appendForkWord(&bytes, static_cast<uint32_t>(collected >> 32));
        appendForkWord(&bytes, static_cast<uint32_t>(state.storage.size()));
        for (const auto &item : state.storage) {
            Blob raw;
            serialize(item, &raw);
            bytes += raw.str();
        }
        if (bytes.size() > maximumForkBytes)
            throw Exception("MM8 collection/storage exceeds the bounded fork owner");
    }
    if (version == 4) {
        for (const auto &bits : {state.recovery.held, state.recovery.sold}) {
            const uint64_t mask = packForkBits(bits);
            appendForkWord(&bytes, static_cast<uint32_t>(mask));
            appendForkWord(&bytes, static_cast<uint32_t>(mask >> 32));
        }
    }
    *dst = Blob::fromString(std::move(bytes));
}

void decodeMM8ForkState(const Blob &source, GameTitle title, MM8ForkState *dst) {
    requireForkTitle(title);
    const auto bytes = source.str();
    if (bytes.size() < 12 || bytes.substr(0, 4) != "EC8F")
        throw Exception("Invalid MM8 fork state envelope");
    size_t offset = 4;
    const auto forkVersion = takeForkWord(bytes, &offset);
    if (forkVersion < 1 || forkVersion > 4)
        throw mm8::SessionCompatibilityError("MM8 fork state needs a different capability reader");
    if (takeForkWord(bytes, &offset) != 8)
        throw Exception("Wrong MM8 fork state title");
    if (bytes.size() < forkHeaderBytes || bytes.size() > maximumForkBytes)
        throw Exception("Invalid MM8 fork state envelope length");
    const uint32_t flags = takeForkWord(bytes, &offset);
    const uint32_t count = takeForkWord(bytes, &offset);
    if ((flags & ~7u) || count > (bytes.size() - offset) / 12)
        throw Exception("Invalid MM8 fork state flags or count");
    MM8ForkState state;
    state.architectRingClaimed = flags & 1;
    state.warlordRingClaimed = flags & 2;
    state.magisterRingClaimed = flags & 4;
    state.characters.reserve(count);
    for (uint32_t index = 0; index < count; index++) {
        const uint32_t instanceBytes = takeForkWord(bytes, &offset, 2);
        const uint32_t definitionBytes = takeForkWord(bytes, &offset, 2);
        const uint32_t version = takeForkWord(bytes, &offset);
        const uint32_t traits = takeForkWord(bytes, &offset);
        if ((traits & ~1u) || instanceBytes > 128 || definitionBytes > 128 ||
            instanceBytes + definitionBytes > bytes.size() - offset)
            throw Exception("Invalid MM8 fork character shape");
        MM8ForkCharacterState character;
        character.instanceId = bytes.substr(offset, instanceBytes);
        offset += instanceBytes;
        character.definitionId = bytes.substr(offset, definitionBytes);
        offset += definitionBytes;
        character.definitionVersion = version;
        character.architectAlchemyTraining = traits;
        state.characters.push_back(std::move(character));
    }
    if (forkVersion >= 2) {
        const auto size = takeForkWord(bytes, &offset);
        if (size > bytes.size() - offset || (forkVersion == 2 && size != bytes.size() - offset))
            throw Exception("MM8 Fortune fork payload length differs from its owner");
        mm8::decodeFortuneState(Blob::view(bytes.substr(offset, size)), &state.fortune);
        if (forkVersion == 2 && state.fortune.empty())
            throw Exception("MM8 version2 fork owner requires Fortune receipts");
        offset += size;
    }
    if (forkVersion >= 3) {
        const uint32_t initialized = takeForkWord(bytes, &offset);
        const uint64_t low = takeForkWord(bytes, &offset);
        const uint64_t collected = low | (uint64_t(takeForkWord(bytes, &offset)) << 32);
        const uint32_t storageCount = takeForkWord(bytes, &offset);
        if (initialized > 1 || (collected >> 43) || storageCount > mm8::maximumStorageItems ||
            storageCount > (bytes.size() - offset) / MM8ItemRecord::byteSize)
            throw Exception("Invalid MM8 collection/storage shape");
        state.collection.initialized = initialized;
        for (size_t i = 0; i < state.collection.collected.size(); ++i)
            state.collection.collected[i] = (collected >> i) & 1;
        state.storage.resize(storageCount);
        for (auto &item : state.storage) {
            deserialize(Blob::view(bytes.substr(offset, MM8ItemRecord::byteSize)), &item);
            offset += MM8ItemRecord::byteSize;
        }
        if (forkVersion == 3 && !state.collection.initialized && state.storage.empty())
            throw Exception("MM8 version3 fork owner requires collection or storage state");
    }
    if (forkVersion == 4) {
        for (auto *bits : {&state.recovery.held, &state.recovery.sold}) {
            const uint64_t low = takeForkWord(bytes, &offset);
            const uint64_t mask = low | (uint64_t(takeForkWord(bytes, &offset)) << 32);
            if (mask >> bits->size())
                throw Exception("Invalid MM8 artifact recovery shape");
            *bits = unpackForkBits(mask);
        }
        if (state.recovery.empty())
            throw Exception("MM8 version4 fork owner requires artifact recovery state");
    }
    if (offset != bytes.size())
        throw Exception("MM8 fork state contains trailing bytes");
    validateForkState(state);
    *dst = std::move(state);
}

static void requireCompleteForkBindings(const Party &party, const MM8ForkContext &context) {
    if (party.pCharacters.gameTitle() != GameTitle::MM8 || context.bindings().size() != party.pCharacters.rosterSize())
        throw Exception("MM8 fork state needs a complete retained-roster binding context");
    for (const auto &binding : context.bindings())
        if (binding.rosterIndex >= party.pCharacters.rosterSize())
            throw Exception("MM8 fork context references a missing retained character");
}

MM8ForkState captureMM8ForkState(const Party &party, const MM8ForkContext &context) {
    requireCompleteForkBindings(party, context);
    auto state = makeMM8NeutralForkState(context);
    state.architectRingClaimed = party.architectRingClaimed;
    state.warlordRingClaimed = party.warlordRingClaimed;
    state.magisterRingClaimed = party.magisterRingClaimed;
    state.fortune = party.mm8Fortune;
    state.collection = party.mm8ArtifactCollection;
    state.storage = party.mm8Storage;
    state.recovery = party.mm8ArtifactRecovery;
    for (size_t index = 0; index < state.characters.size(); index++)
        state.characters[index].architectAlchemyTraining = party.pCharacters.rosterAt(context.bindings()[index].rosterIndex).architectAlchemyTraining;
    return state;
}

static std::vector<std::pair<size_t, bool>> resolveForkBindings(const MM8ForkState &state, const MM8ForkContext &context, size_t rosterSize) {
    validateForkState(state);
    if (context.bindings().size() != rosterSize)
        throw Exception("MM8 fork context does not cover the retained roster");
    for (const auto &binding : context.bindings())
        if (binding.rosterIndex >= rosterSize)
            throw Exception("MM8 fork context references a missing character");
    if (state.characters.size() != context.bindings().size())
        throw Exception("MM8 fork state does not cover every retained character");
    std::map<std::string_view, const MM8ForkCharacterState *> instances;
    for (const auto &character : state.characters)
        instances.emplace(character.instanceId, &character);
    std::vector<std::pair<size_t, bool>> traits;
    for (const auto &binding : context.bindings()) {
        const auto entry = instances.find(binding.instanceId);
        if (entry == instances.end() || entry->second->definitionId != binding.definitionId ||
            entry->second->definitionVersion != binding.definitionVersion)
            throw Exception("MM8 fork state requires a missing or incompatible character definition");
        traits.emplace_back(binding.rosterIndex, entry->second->architectAlchemyTraining);
    }
    return traits;
}

void validateMM8ForkBindings(const MM8ForkState &state, const MM8ForkContext &context, size_t rosterSize) {
    (void)resolveForkBindings(state, context, rosterSize);
}

void applyMM8ForkState(const MM8ForkState &state, const MM8ForkContext &context, Party *party) {
    requireForkTitle(party->pCharacters.gameTitle());
    const auto traits = resolveForkBindings(state, context, party->pCharacters.rosterSize());
    // Validate the complete receipt graph before publishing any party fields.
    (void)mm8::encodeFortuneState(state.fortune);
    auto fortune = state.fortune;
    auto storage = state.storage;
    std::swap(party->mm8Fortune, fortune);
    party->mm8ArtifactCollection = state.collection;
    party->mm8ArtifactRecovery = state.recovery;
    party->mm8Storage.swap(storage);
    party->mm8StorageRevision = 0;
    party->architectRingClaimed = state.architectRingClaimed;
    party->warlordRingClaimed = state.warlordRingClaimed;
    party->magisterRingClaimed = state.magisterRingClaimed;
    for (const auto &[index, training] : traits)
        party->pCharacters.rosterAt(index).architectAlchemyTraining = training;
}
