#include "MM8SessionSchema.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

#include "Engine/Snapshots/MM8ExtendedRoster.h"
#include "Engine/Snapshots/MM8ClassFormState.h"
#include "Engine/Snapshots/MM8AppearanceState.h"
#include "Engine/MM8/MM8SessionCompatibility.h"
#include "Engine/Snapshots/MM8ForkState.h"
#include "Engine/Snapshots/MM8SaveEnvelope.h"
#include "Engine/Snapshots/MM8PartyRecord.h"
#include "Engine/Snapshots/MM8PartyContinuation.h"

#include "Utility/Exception.h"
#include "Utility/String/Ascii.h"

static constexpr std::string_view sessionSchema("EC8S\x01\0\0\0\x08\0\0\0\x01\0\0\0", 16);

Blob makeMM8SessionSchema(GameTitle title, bool requiresExtendedRoster, bool requiresSpriteCarrier, bool requiresClassForms,
                          bool requiresAppearances, bool requiresLargeEnvelope, bool requiresCollection, bool requiresStorage) {
    if (title != GameTitle::MM8)
        throw Exception("MM8 session schema requires the MM8 title");
    std::string bytes(sessionSchema);
    bytes[12] = 1 | (requiresExtendedRoster ? 2 : 0) | (requiresSpriteCarrier ? 4 : 0) | (requiresClassForms ? 8 : 0) |
                (requiresAppearances ? 16 : 0) | (requiresLargeEnvelope ? 32 : 0) |
                (requiresCollection ? 64 : 0) | (requiresStorage ? 128 : 0);
    // Bit2 requires the complete current-map SpecialJump owner; older readers reject5/7.
    // Bit5 requires the port-session directory domain; earlier readers reject packets larger than the native cap.
    return Blob::fromString(std::move(bytes));
}

MM8SessionFeatures readMM8SessionSchema(const Blob &bytes, GameTitle title) {
    if (title != GameTitle::MM8 || bytes.size() < 12 || bytes.str().substr(0, 4) != "EC8S")
        throw Exception("Invalid MM8 session schema framing or title");
    const auto word = [&](size_t offset) {
        uint32_t value = 0;
        for (size_t i = 0; i < 4; ++i)
            value |= static_cast<uint32_t>(static_cast<unsigned char>(bytes.str()[offset + i])) << (8 * i);
        return value;
    };
    const auto version = word(4);
    if (!version || word(8) != 8)
        throw Exception("Invalid MM8 session schema version or title");
    if (version != 1)
        throw mm8::SessionCompatibilityError("MM8 session needs a newer producer-schema reader");
    if (bytes.size() != sessionSchema.size())
        throw Exception("Invalid MM8 version1 session schema length");
    const auto flags = word(12);
    if (flags & ~255u)
        throw mm8::SessionCompatibilityError("MM8 session needs a newer reader for its required capabilities");
    if (!(flags & 1))
        throw Exception("MM8 session schema is missing its required fork capability");
    return {true, (flags & 2) != 0, (flags & 4) != 0, (flags & 8) != 0, (flags & 16) != 0, (flags & 32) != 0,
            (flags & 64) != 0, (flags & 128) != 0};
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
    const bool classes = present(MM8_CLASS_FORM_STATE_ENTRY);
    const bool appearances = present(MM8_APPEARANCE_STATE_ENTRY);
    if (fork != schema || ((extra || classes || appearances) && !schema))
        throw Exception("MM8 packet is missing a required producer schema or extension owner");
    MM8SessionFeatures features;
    if (schema)
        features = readMM8SessionSchema(packet.read(MM8_SESSION_SCHEMA_ENTRY), GameTitle::MM8);
    // The original MM8 reader has a real 300-entry buffer; larger port sessions need an explicit required capability.
    if (features.requiresLargeEnvelope != (packet.entries().size() > 300))
        throw Exception("MM8 large envelope and required producer capability must appear together");
    if (features.requiresExtendedRoster != extra)
        throw Exception("MM8 additional body owner and required producer capability must appear together");
    if (features.requiresClassForms != classes)
        throw Exception("MM8 class owner and required producer capability must appear together");
    if (features.requiresAppearances != appearances)
        throw Exception("MM8 appearance owner and required producer capability must appear together");
    if (fork) {
        MM8ForkState state;
        decodeMM8ForkState(packet.read(MM8_FORK_STATE_ENTRY), GameTitle::MM8, &state);
        if (features.requiresCollection != state.collection.initialized || features.requiresStorage != !state.storage.empty())
            throw Exception("MM8 collection/storage owner and required capabilities must appear together");
    }
    const bool activeCarrier = (readMM8PartyContinuation(MM8PartyRecord(packet.read("party.bin"))).partyFlags & 0x800) != 0;
    if (features.requiresSpriteCarrier != activeCarrier)
        throw Exception("MM8 active carrier and required current-map capability must appear together");
    return features;
}
