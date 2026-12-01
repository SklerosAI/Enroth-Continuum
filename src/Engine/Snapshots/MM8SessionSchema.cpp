#include "MM8SessionSchema.h"

#include <algorithm>
#include <string>
#include <string_view>
#include <utility>

#include "Engine/Snapshots/MM8ExtendedRoster.h"
#include "Engine/Snapshots/MM8ForkState.h"
#include "Engine/Snapshots/MM8SaveEnvelope.h"
#include "Engine/Snapshots/MM8PartyRecord.h"
#include "Engine/Snapshots/MM8PartyContinuation.h"

#include "Utility/Exception.h"
#include "Utility/String/Ascii.h"

static constexpr std::string_view sessionSchema("EC8S\x01\0\0\0\x08\0\0\0\x01\0\0\0", 16);

Blob makeMM8SessionSchema(GameTitle title, bool requiresExtendedRoster, bool requiresSpriteCarrier) {
    if (title != GameTitle::MM8)
        throw Exception("MM8 session schema requires the MM8 title");
    std::string bytes(sessionSchema);
    bytes[12] = 1 | (requiresExtendedRoster ? 2 : 0) | (requiresSpriteCarrier ? 4 : 0);
    // Bit2 requires the complete current-map SpecialJump owner; older readers reject5/7.
    return Blob::fromString(std::move(bytes));
}

MM8SessionFeatures readMM8SessionSchema(const Blob &bytes, GameTitle title) {
    if (title != GameTitle::MM8 || bytes.size() != sessionSchema.size() ||
        bytes.str().substr(0, 12) != sessionSchema.substr(0, 12) || bytes.str().substr(13) != sessionSchema.substr(13) ||
        ((static_cast<unsigned char>(bytes.str()[12]) & ~7u) || !(bytes.str()[12] & 1)))
        throw Exception("Unsupported MM8 session schema or required extension owner");
    return {true, (bytes.str()[12] & 2) != 0, (bytes.str()[12] & 4) != 0};
}

void requireMM8SessionSchema(const Blob &bytes, GameTitle title) {
    (void)readMM8SessionSchema(bytes, title);
}

MM8SessionFeatures readMM8SessionOwnerFeatures(const MM8SaveEnvelope &packet) {
    const auto present = [&](std::string_view name) {
        return std::ranges::any_of(packet.entries(), [&](const auto &entry) { return ascii::noCaseEquals(entry.name, name); });
    };
    const bool fork = present(MM8_FORK_STATE_ENTRY);
    const bool schema = present(MM8_SESSION_SCHEMA_ENTRY);
    const bool extra = present(MM8_EXTENDED_ROSTER_ENTRY);
    if (fork != schema || (extra && !schema))
        throw Exception("MM8 packet is missing a required producer schema or extension owner");
    MM8SessionFeatures features;
    if (schema)
        features = readMM8SessionSchema(packet.read(MM8_SESSION_SCHEMA_ENTRY), GameTitle::MM8);
    if (features.requiresExtendedRoster != extra)
        throw Exception("MM8 additional body owner and required producer capability must appear together");
    const bool activeCarrier = (readMM8PartyContinuation(MM8PartyRecord(packet.read("party.bin"))).partyFlags & 0x800) != 0;
    if (features.requiresSpriteCarrier != activeCarrier)
        throw Exception("MM8 active carrier and required current-map capability must appear together");
    return features;
}
