#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

#include "Engine/MM8/MM8ItemRecord.h"

struct Party;

namespace mm8 {
inline constexpr size_t maximumStorageItems = 4096;

/** Explicit mod-owned physical items. Never bind this owner to a native map chest or refill generation. */
void validateStorageItems(std::span<const MM8ItemRecord> items);

/** Delayed input must match both the live session and the exact stash revision. Refusal changes no item owner. */
bool depositHeldStorageItem(Party *party, uint64_t session, uint64_t revision);
bool depositInventoryStorageItem(Party *party, int record, std::string_view recipient,
    const MM8ItemRecord &expected, uint64_t session, uint64_t revision);
bool withdrawStorageItem(Party *party, size_t index, uint64_t session, uint64_t revision);
} // namespace mm8
