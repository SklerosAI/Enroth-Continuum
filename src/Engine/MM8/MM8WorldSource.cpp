#include "MM8WorldSource.h"

#include "Engine/PartyCharacters.h"

#include "Utility/Exception.h"

namespace mm8 {

static void requireCharacterSource(const PartyCharacters &party, Pid source) {
    const size_t count = party.gameTitle() == GameTitle::MM8 ? party.rosterSize() : party.size();
    if (source.type() != OBJECT_Character || source.id() >= count)
        throw Exception("Character world source {} is outside its title-owned records", source.packed());
}

Pid worldCharacterSource(const PartyCharacters &party, size_t activeSlot) {
    const size_t roster = party.rosterIdAt(activeSlot); // Checks that the slot is occupied before encoding anything.
    const size_t source = party.gameTitle() == GameTitle::MM8 ? roster : activeSlot;
    if (source > Pid::ID_MAX)
        throw Exception("Character world source {} exceeds PID capacity", source);
    return Pid(OBJECT_Character, static_cast<int>(source));
}

Character &resolveWorldCharacterSource(PartyCharacters &party, Pid source) {
    requireCharacterSource(party, source);
    return party.gameTitle() == GameTitle::MM8 ? party.rosterAt(source.id()) : party[source.id()];
}

std::optional<size_t> activeSlotForWorldCharacterSource(const PartyCharacters &party, Pid source) {
    requireCharacterSource(party, source);
    if (party.gameTitle() == GameTitle::MM8)
        return party.activeIndexForRoster(source.id());
    return source.id();
}

} // namespace mm8
