#include "PartyCharacters.h"

#include <algorithm>
#include <array>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "Engine/Pid.h"
#include "Engine/MM8/MM8Roster.h"
#include "Engine/Snapshots/MM8ForkState.h"

#include "Utility/Exception.h"

PartyCharacters::PartyCharacters(PartyCharacters &&other) noexcept
    : _title(other._title), _roster(std::move(other._roster)), _mm8Bindings(std::move(other._mm8Bindings)),
      _mm8FirstHirePaid(std::move(other._mm8FirstHirePaid)), _activeRosterIds(other._activeRosterIds),
      _activeCount(std::exchange(other._activeCount, 0)) {}

PartyCharacters &PartyCharacters::operator=(PartyCharacters &&other) noexcept {
    if (this == &other)
        return *this;
    // Same-title save publication retains character addresses, as the old owning array assignment did.
    if (_roster.size() == other._roster.size())
        std::ranges::move(other._roster, _roster.begin());
    else
        _roster = std::move(other._roster);
    _mm8Bindings = std::move(other._mm8Bindings);
    _mm8FirstHirePaid = std::move(other._mm8FirstHirePaid);
    _title = other._title;
    _activeRosterIds = other._activeRosterIds;
    _activeCount = std::exchange(other._activeCount, 0);
    return *this;
}

void PartyCharacters::configureForTitle(GameTitle title) {
    size_t capacity;
    switch (title) {
    case GameTitle::MM6:
    case GameTitle::MM7: capacity = 4; break;
    case GameTitle::MM8: capacity = 50; break;
    default: throw Exception("Unknown party title");
    }
    _roster.resize(capacity);
    _title = title;
    _mm8Bindings.clear();
    _mm8FirstHirePaid.clear();
    if (title == GameTitle::MM8) {
        _mm8Bindings.reserve(capacity);
        _mm8FirstHirePaid.resize(capacity);
        for (size_t index = 0; index < capacity; ++index) {
            const std::string id = "mm8:roster-" + std::to_string(index);
            _mm8Bindings.push_back({id, id, 1, index});
        }
    }
    _activeRosterIds = {0, 1, 2, 3, 0};
    _activeCount = title == GameTitle::MM8 ? 1 : 4;
}

const MM8ForkCharacterBinding &PartyCharacters::mm8BindingForRoster(size_t index) const {
    if (_title != GameTitle::MM8)
        throw Exception("Retained MM8 identity requires an MM8 roster");
    return _mm8Bindings.at(index);
}

std::optional<size_t> PartyCharacters::mm8RosterForInstance(std::string_view instanceId) const {
    const auto binding = std::ranges::find(_mm8Bindings, instanceId, &MM8ForkCharacterBinding::instanceId);
    return binding == _mm8Bindings.end() ? std::nullopt : std::optional<size_t>(binding->rosterIndex);
}

bool PartyCharacters::mm8FirstHirePaid(size_t index) const {
    (void)mm8BindingForRoster(index);
    return _mm8FirstHirePaid.at(index) != 0;
}

void PartyCharacters::setMM8FirstHirePaid(size_t index, bool paid) {
    (void)mm8BindingForRoster(index);
    if (index < mm8::kRosterSize)
        throw Exception("Native MM8 hire receipts keep their original quest owner");
    _mm8FirstHirePaid.at(index) = paid;
}

PartyCharacters PartyCharacters::nativeMM8View() const {
    if (_title != GameTitle::MM8 || _roster.size() < mm8::kRosterSize || _mm8Bindings.size() != _roster.size())
        throw Exception("Native MM8 view requires complete retained identity ownership");
    PartyCharacters result(*this);
    result._roster.resize(mm8::kRosterSize);
    result._mm8Bindings.resize(mm8::kRosterSize);
    result._mm8FirstHirePaid.resize(mm8::kRosterSize);
    std::array<size_t, 5> nativeMembers{};
    size_t count = 0;
    for (size_t slot = 0; slot < _activeCount; ++slot)
        if (_activeRosterIds[slot] < mm8::kRosterSize)
            nativeMembers[count++] = _activeRosterIds[slot];
    result.setActiveRosterIds(std::span(nativeMembers).first(count));
    return result;
}

PartyCharacters PartyCharacters::withMM8AdditionalCharacters(std::span<const Character> bodies,
    std::span<const MM8ForkCharacterBinding> bindings, std::span<const uint8_t> firstHirePaid) const {
    if (_title != GameTitle::MM8 || _roster.size() < mm8::kRosterSize || _mm8Bindings.size() != _roster.size() ||
        _mm8FirstHirePaid.size() != _roster.size() || bodies.size() != bindings.size() || bodies.size() != firstHirePaid.size())
        throw Exception("Additional MM8 characters need complete body, identity and receipt owners");
    if (_roster.size() > size_t{Pid::ID_MAX} + 1 || bodies.size() > size_t{Pid::ID_MAX} + 1 - _roster.size())
        throw Exception("Extended MM8 roster exceeds character-source capacity");
    std::vector<MM8ForkCharacterBinding> combined = _mm8Bindings;
    for (size_t i = 0; i < bodies.size(); ++i) {
        if (bindings[i].rosterIndex != _roster.size() + i || firstHirePaid[i] > 1)
            throw Exception("Additional MM8 identity/receipt does not match its appended body");
        combined.push_back(bindings[i]);
    }
    (void)MM8ForkContext(GameTitle::MM8, combined); // One grammar, native-slot and uniqueness preflight.
    PartyCharacters result(*this);
    result._roster.insert(result._roster.end(), bodies.begin(), bodies.end());
    result._mm8Bindings = std::move(combined);
    result._mm8FirstHirePaid.insert(result._mm8FirstHirePaid.end(), firstHirePaid.begin(), firstHirePaid.end());
    return result;
}

void PartyCharacters::setActiveRosterIds(std::span<const size_t> indexes) {
    const size_t capacity = _title == GameTitle::MM8 ? 5 : 4;
    if (indexes.size() > capacity || (_title != GameTitle::MM8 && indexes.size() != 4))
        throw Exception("Invalid occupied party size {}", indexes.size());
    std::array<size_t, 5> staged{};
    for (size_t i = 0; i < indexes.size(); ++i) {
        if (indexes[i] >= _roster.size())
            throw Exception("Roster index {} is outside the party's storage", indexes[i]);
        if (std::find(staged.begin(), staged.begin() + i, indexes[i]) != staged.begin() + i)
            throw Exception("Roster index {} occupies multiple party slots", indexes[i]);
        staged[i] = indexes[i];
    }
    _activeRosterIds = staged;
    _activeCount = indexes.size();
}

size_t PartyCharacters::rosterIdAt(size_t activeIndex) const {
    if (activeIndex >= _activeCount)
        throw std::out_of_range("Party slot is not occupied");
    return _activeRosterIds[activeIndex];
}

std::optional<size_t> PartyCharacters::activeIndexForRoster(size_t rosterIndex) const {
    if (rosterIndex >= _roster.size())
        throw std::out_of_range("Roster index is outside the party's storage");
    for (size_t i = 0; i < _activeCount; ++i)
        if (_activeRosterIds[i] == rosterIndex)
            return i;
    return std::nullopt;
}

size_t PartyCharacters::activeIndexOf(const Character *character) const {
    for (size_t i = 0; i < _activeCount; ++i)
        if (&(*this)[i] == character)
            return i;
    throw std::out_of_range("Character is not an active member of this party");
}
