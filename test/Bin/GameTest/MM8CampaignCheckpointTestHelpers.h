#pragma once

#include <vector>

#include "MM8ProfileTestHelpers.h"

#include "Engine/Party.h"

namespace campaign_checkpoint_test {

struct Alliances {
    bool necromancers = false;
    bool temple = false;
    bool dragonHunters = false;
    bool dragons = false;
    bool minotaurs = false;

    bool operator==(const Alliances &) const = default;
};

inline Alliances alliances() {
    const auto &bits = pParty->_questBits;
    return {bits[static_cast<QuestBit>(19)], bits[static_cast<QuestBit>(20)], bits[static_cast<QuestBit>(21)],
        bits[static_cast<QuestBit>(22)], bits[static_cast<QuestBit>(23)]};
}

inline std::vector<size_t> activeRoster(const Party &party) {
    std::vector<size_t> result;
    for (size_t slot = 0; slot < party.pCharacters.size(); ++slot)
        result.push_back(party.pCharacters.rosterIdAt(slot));
    return result;
}

inline void quitWithSaves(EngineController &game) {
    const auto files = profileSaveFiles();
    game.goToMainMenu();
    EXPECT_TRUE(profileSaveFiles() == files);
}

} // namespace campaign_checkpoint_test
