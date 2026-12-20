#pragma once

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <span>

#include "Engine/Objects/ItemEnums.h"

#include "Library/Random/RandomEngine.h"

namespace mm8 {

// GOG455991 jump-table entries46/47 share the Gem selector at45541A.
inline constexpr int kSecondGemItemFamily = 47;

enum class TypedItemGenerationMode {
    VANILLA,
    FIXED
};

/**
 * Selects MM8's typed item candidate, using either the original raw remainder or GrayFace's one-based choice.
 * The GrayFace hook at 1.1 address 0x4540CF adds one only after a positive-total draw. A zero total selects the
 * first matching candidate without drawing in both modes, and an empty pool falls back to native item 1.
 *
 * @param candidates                    Matching native item IDs in ascending order.
 * @param cumulativeWeights             Nondecreasing cumulative weights, one per candidate.
 * @param random                        Source of the single choice draw when the total is positive.
 * @param mode                          Original first-candidate bias or the GrayFace correction.
 * @return                              Selected native item ID.
 */
inline ItemId selectTypedItem(std::span<const ItemId> candidates, std::span<const int> cumulativeWeights,
                             RandomEngine &random, TypedItemGenerationMode mode) {
    assert(candidates.size() == cumulativeWeights.size());
    if (candidates.empty())
        return static_cast<ItemId>(1);
    const int total = cumulativeWeights.back();
    assert(total >= 0);
    const int raw = total ? random.random(total) + (mode == TypedItemGenerationMode::FIXED ? 1 : 0) : 0;
    const auto selected = std::lower_bound(cumulativeWeights.begin(), cumulativeWeights.end(), raw);
    assert(selected != cumulativeWeights.end());
    return candidates[static_cast<size_t>(selected - cumulativeWeights.begin())];
}

} // namespace mm8
