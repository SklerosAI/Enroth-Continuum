#include "MM8Storage.h"

#include "Utility/Exception.h"

namespace mm8 {

void validateStorageItems(std::span<const MM8ItemRecord> items) {
    if (items.size() > maximumStorageItems)
        throw Exception("MM8 item storage exceeds its bounded physical item count");
    for (const auto &item : items) {
        const auto number = item.rawDword(MM8ItemDword::NUMBER);
        if (number < 1 || number > 802)
            throw Exception("MM8 item storage requires concrete native items");
    }
}

} // namespace mm8
