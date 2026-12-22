#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "Engine/MM8/MM8ItemRecord.h"

class Blob;

namespace mm8 {

enum class FortuneSource : uint32_t { Corpse = 0, ClickedRandom = 1, Bookshelf = 2, PaidService = 3 };

struct FortuneOffer {
    FortuneSource kind = FortuneSource::ClickedRandom;
    std::string mapName;
    uint32_t objectPid = 0;
    uint32_t event = 0;
    uint32_t instruction = 0;
    uint32_t transaction = 0;
    bool consumed = false;
    MM8ItemRecord currentOffer;
    uint32_t gold = 0;
    int32_t treasureLevel = 0;
    int32_t itemType = 0;
    std::vector<int32_t> bookshelfChoices;
    std::string recipientInstance;
    bool operator==(const FortuneOffer &) const = default;
};

struct FortuneChestMarker {
    uint32_t slot = 0;
    MM8ItemRecord original;
    bool operator==(const FortuneChestMarker &) const = default;
};

struct FortuneChest {
    std::string mapName;
    uint32_t chest = 0;
    std::vector<uint32_t> fixedSlots;
    std::vector<FortuneChestMarker> markers;
    bool identifiesLoot = false; // The shipped chest had MM8's 0x4 flag, so the loot it lays out is identified.
    bool operator==(const FortuneChest &) const = default;
};

/** Explicit port-owned receipts; native item padding and native map bytes retain their original meanings. */
struct FortuneState {
    std::map<std::string, FortuneChest> chests;
    std::map<std::string, FortuneOffer> offers;
    bool empty() const { return chests.empty() && offers.empty(); }
    bool operator==(const FortuneState &) const = default;
};

/**
 * Encodes receipts as EC8T. Receipts with a chest that identifies its loot need version2, all others keep version1.
 *
 * @param state                         Receipts to encode.
 * @return                              The encoded receipts.
 */
Blob encodeFortuneState(const FortuneState &state);

/**
 * Decodes EC8T version1 or version2 receipts. A version1 chest doesn't identify its loot. Malformed or
 * non-canonical bytes throw and leave `state` unchanged.
 *
 * @param bytes                         Encoded receipts.
 * @param[out] state                    Decoded receipts.
 */
void decodeFortuneState(const Blob &bytes, FortuneState *state);

} // namespace mm8
