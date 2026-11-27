#include "PartyCharacters.h"

#include <algorithm>
#include <array>
#include <stdexcept>
#include <utility>

#include "Utility/Exception.h"

PartyCharacters::PartyCharacters(PartyCharacters &&other) noexcept
    : _title(other._title), _roster(std::move(other._roster)), _activeRosterIds(other._activeRosterIds),
      _activeCount(std::exchange(other._activeCount, 0)) {}

PartyCharacters &PartyCharacters::operator=(PartyCharacters &&other) noexcept {
    if (this == &other)
        return *this;
    // Same-title save publication retains character addresses, as the old owning array assignment did.
    if (_roster.size() == other._roster.size())
        std::ranges::move(other._roster, _roster.begin());
    else
        _roster = std::move(other._roster);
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
    _activeRosterIds = {0, 1, 2, 3, 0};
    _activeCount = title == GameTitle::MM8 ? 1 : 4;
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
