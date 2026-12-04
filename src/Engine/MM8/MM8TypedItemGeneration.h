#pragma once

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <span>

#include "Engine/Objects/ItemEnums.h"

#include "Library/Random/RandomEngine.h"

namespace mm8 {

/**
 * Selects the first cumulative weight at or above the raw bounded draw, as in MM8's typed generator at
 * 0x45545D..0x45551E. Zero-weight matches remain candidates. A zero total selects the first candidate without
 * drawing, and an empty pool falls back to native item 1.
 *
 * @param candidates                    Matching native item IDs in ascending order.
 * @param cumulativeWeights             Nondecreasing cumulative weights, one per candidate.
 * @param random                        Source of the single choice draw when the total is positive.
 * @return                              Selected native item ID.
 */
inline ItemId selectTypedItem(std::span<const ItemId> candidates, std::span<const int> cumulativeWeights,
                             RandomEngine &random) {
    assert(candidates.size() == cumulativeWeights.size());
    if (candidates.empty())
        return static_cast<ItemId>(1);
    const int total = cumulativeWeights.back();
    assert(total >= 0);
    const int raw = total ? random.random(total) : 0;
    const auto selected = std::lower_bound(cumulativeWeights.begin(), cumulativeWeights.end(), raw);
    assert(selected != cumulativeWeights.end());
    return candidates[static_cast<size_t>(selected - cumulativeWeights.begin())];
}

} // namespace mm8
