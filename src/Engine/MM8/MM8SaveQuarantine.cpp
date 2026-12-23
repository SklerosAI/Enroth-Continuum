#include "MM8SaveQuarantine.h"

#include <cstdint>
#include <span>

#include "Engine/AtomicSaveFile.h"
#include "Engine/Snapshots/MM8SaveEnvelope.h"
#include "Engine/Snapshots/MM8SessionHeader.h"
#include "Engine/Snapshots/MM8StagedSession.h"

#include "Library/Snapshots/SnapshotSerialization.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

namespace mm8 {
namespace fs = std::filesystem;

static bool malformed(std::span<const uint8_t> bytes) {
    try {
        MM8SaveEnvelope envelope;
        deserialize(Blob::view(bytes.data(), bytes.size()), &envelope);
        MM8SessionHeader header;
        deserialize(envelope.read("header.bin"), &header);
        (void)header.title(); // The text fields throw when they are not terminated.
        (void)header.mapName();
        return false;
    } catch (const Exception &) {
        return true;
    }
}

std::optional<fs::path> quarantineMalformedSave(const fs::path &profile, std::string_view fileName) {
#ifdef _WIN32
    (void)profile;
    (void)fileName;
    return std::nullopt;
#else
    if (!profile.is_absolute() || fs::canonical(profile) != profile.lexically_normal() ||
        !(fileName.ends_with(".mm8") || fileName.ends_with(".mm8.bak")))
        return std::nullopt;
    static constexpr atomic_save::SlotPolicy policy = {".mm8", MM8StagedSession::maximumBytes, "mm8"};
    return atomic_save::retainSaveFile(profile, fileName, policy, "The native save envelope or header is malformed.", malformed);
#endif
}
} // namespace mm8
