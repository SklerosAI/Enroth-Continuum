#pragma once

#include <array>
#include <cstddef>
#include <string>

struct Party;

namespace mm8 {

struct BountyReply {
    std::string text;
    std::string goldStatus;
    std::array<bool, 5> newAwards = {};
    int occupiedCount = 0;
    bool claimed = false;
};

/** Validate and prepare every candidate reply before RNG or fixed-size service/reward publication. */
BountyReply openBounty(Party *party, size_t board, bool npc, bool reroll = false);
/** Feedback follows committed service state, so repeated queued clicks cannot duplicate a reward. */
void showBountyFeedback(BountyReply *reply);

} // namespace mm8
