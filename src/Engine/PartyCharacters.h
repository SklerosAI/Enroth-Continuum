#pragma once

#include <array>
#include <cassert>
#include <compare>
#include <cstddef>
#include <iterator>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <type_traits>
#include <vector>

#include "Engine/GameTitle.h"
#include "Engine/MM8/MM8CharacterIdentity.h"
#include "Engine/Objects/Character.h"

/** Owns roster records and exposes only occupied active members through its range interface. */
class PartyCharacters {
    template<bool Const>
    class MemberIterator {
        using Owner = std::conditional_t<Const, const PartyCharacters, PartyCharacters>;

     public:
        using value_type = Character;
        using difference_type = std::ptrdiff_t;
        using reference = std::conditional_t<Const, const Character &, Character &>;
        using pointer = std::conditional_t<Const, const Character *, Character *>;
        using iterator_category = std::random_access_iterator_tag;
        using iterator_concept = std::random_access_iterator_tag;

        MemberIterator() = default;
        MemberIterator(Owner *owner, difference_type index) : _owner(owner), _index(index) {}

        template<bool Other> requires (Const && !Other)
        MemberIterator(const MemberIterator<Other> &other) : _owner(other._owner), _index(other._index) {}

        reference operator*() const { return (*_owner)[_index]; }
        pointer operator->() const { return std::addressof(**this); }
        reference operator[](difference_type distance) const { return *(*this + distance); }
        MemberIterator &operator++() { ++_index; return *this; }
        MemberIterator operator++(int) { auto previous = *this; ++*this; return previous; }
        MemberIterator &operator--() { --_index; return *this; }
        MemberIterator operator--(int) { auto previous = *this; --*this; return previous; }
        MemberIterator &operator+=(difference_type distance) { _index += distance; return *this; }
        MemberIterator &operator-=(difference_type distance) { _index -= distance; return *this; }
        friend MemberIterator operator+(MemberIterator it, difference_type distance) { return it += distance; }
        friend MemberIterator operator+(difference_type distance, MemberIterator it) { return it += distance; }
        friend MemberIterator operator-(MemberIterator it, difference_type distance) { return it -= distance; }
        friend difference_type operator-(MemberIterator left, MemberIterator right) {
            assert(left._owner == right._owner);
            return left._index - right._index;
        }
        friend bool operator==(MemberIterator, MemberIterator) = default;
        friend auto operator<=>(MemberIterator left, MemberIterator right) {
            assert(left._owner == right._owner);
            return left._index <=> right._index;
        }

     private:
        template<bool> friend class MemberIterator;
        Owner *_owner = nullptr;
        difference_type _index = 0;
    };

 public:
    using iterator = MemberIterator<false>;
    using const_iterator = MemberIterator<true>;

    PartyCharacters() = default;
    PartyCharacters(const PartyCharacters &) = default;
    PartyCharacters &operator=(const PartyCharacters &) = default;
    PartyCharacters(PartyCharacters &&other) noexcept;
    PartyCharacters &operator=(PartyCharacters &&other) noexcept;

    /** Selects native capacity and initial occupancy. Party reset clears the records separately. */
    void configureForTitle(GameTitle title);
    GameTitle gameTitle() const { return _title; }
    size_t size() const { return _activeCount; }
    bool empty() const { return _activeCount == 0; }
    size_t rosterSize() const { return _roster.size(); }
    std::span<Character> roster() { return _roster; }
    std::span<const Character> roster() const { return _roster; }
    Character &rosterAt(size_t index) { return _roster.at(index); }
    const Character &rosterAt(size_t index) const { return _roster.at(index); }

    /** Stable retained identities are stored alongside the one body bank, in physical roster order. */
    const std::vector<MM8ForkCharacterBinding> &mm8Bindings() const { return _mm8Bindings; }
    const MM8ForkCharacterBinding &mm8BindingForRoster(size_t index) const;
    std::optional<size_t> mm8RosterForInstance(std::string_view instanceId) const;
    bool mm8FirstHirePaid(size_t index) const;
    void setMM8FirstHirePaid(size_t index, bool paid);

    /**
     * Builds a detached extended owner without changing this owner or any existing body. New bindings must append
     * contiguously, preserving all native identities. Callers retire live character views before publishing a
     * changed-size owner. Definition/body validation belongs to the copied definition and complete body codecs.
     */
    /** Native wire view only: retains50 bodies and filters occupied order, which may become empty. */
    PartyCharacters nativeMM8View() const;

    PartyCharacters withMM8AdditionalCharacters(std::span<const Character> bodies,
        std::span<const MM8ForkCharacterBinding> bindings, std::span<const uint8_t> firstHirePaid) const;

    /** Publishes an occupied-slot mapping only after validating its capacity, indexes and uniqueness. */
    void setActiveRosterIds(std::span<const size_t> indexes);
    size_t rosterIdAt(size_t activeIndex) const;
    std::optional<size_t> activeIndexForRoster(size_t rosterIndex) const;
    size_t activeIndexOf(const Character *character) const;

    Character &operator[](size_t index) { return _roster.at(rosterIdAt(index)); }
    const Character &operator[](size_t index) const { return _roster.at(rosterIdAt(index)); }
    Character &front() { return (*this)[0]; }
    const Character &front() const { return (*this)[0]; }
    Character &back() { return (*this)[size() - 1]; }
    const Character &back() const { return (*this)[size() - 1]; }
    iterator begin() { return iterator(this, 0); }
    iterator end() { return iterator(this, size()); }
    const_iterator begin() const { return const_iterator(this, 0); }
    const_iterator end() const { return const_iterator(this, size()); }
    const_iterator cbegin() const { return begin(); }
    const_iterator cend() const { return end(); }

 private:
    GameTitle _title = GameTitle::MM7;
    std::vector<Character> _roster = std::vector<Character>(4);
    std::vector<MM8ForkCharacterBinding> _mm8Bindings;
    std::vector<uint8_t> _mm8FirstHirePaid;
    std::array<size_t, 5> _activeRosterIds = {0, 1, 2, 3, 0};
    size_t _activeCount = 4;
};
