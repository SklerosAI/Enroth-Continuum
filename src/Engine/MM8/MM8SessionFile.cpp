#include "MM8SessionFile.h"

#include <memory>
#include <stdexcept>
#include <typeinfo>
#include <utility>

#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8SaveEnvelope.h"
#include "Engine/Snapshots/MM8SessionRng.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

namespace mm8 {

static constexpr atomic_save::SlotPolicy sessionSlotPolicy = {".mm8", MM8StagedSession::maximumBytes};

static void requireSessionFileTitle(GameTitle title) {
    if (title != GameTitle::MM8)
        throw std::invalid_argument("MM8 session files require the MM8 title");
}

static std::unique_ptr<MM8StagedSession> stageSessionCandidate(std::span<const uint8_t> bytes,
                                                              const MM8SessionResources &resources) {
    if (bytes.empty() || bytes.size() > sessionSlotPolicy.maximumBytes)
        return nullptr;
    try {
        // MM8SaveEnvelope shares its input. A returned session must never retain a view into the atomic helper's
        // temporary read vector (or the caller's candidate span).
        const Blob owned = Blob::copy(bytes.data(), bytes.size());
        MM8SaveEnvelope envelope;
        deserialize(owned, &envelope);
        GameplayRandomState rngState;
        try {
            // The local MT text parser uses plain std::runtime_error for malformed text. Keep this conversion
            // confined to the pure RNG leaf: no callbacks, file IO, global engines or session publication occur.
            decodeMM8SessionRng(envelope.read(MM8_SESSION_RNG_ENTRY), GameTitle::MM8, &rngState);
        } catch (const Exception &) {
            throw;
        } catch (const std::runtime_error &error) {
            // Do not absorb derived process failures (notably std::system_error) as corrupt save candidates.
            if (typeid(error) != typeid(std::runtime_error))
                throw;
            return nullptr;
        }
        // Every other owner, map and cross-owner constraint must validate, even after the cheap RNG preflight.
        return std::make_unique<MM8StagedSession>(owned, resources);
    } catch (const Exception &) {
        // Detached parsers/projections use the project Exception for malformed or unsupported content/resources.
        // std::bad_alloc, std::length_error and unrelated process exceptions intentionally propagate.
        return nullptr;
    }
}

std::optional<SessionFileCandidate> readSessionFile(GameTitle title, const std::filesystem::path &profileRoot,
    std::string_view slotName, const MM8SessionResources &resources) {
    requireSessionFileTitle(title);
    std::unique_ptr<MM8StagedSession> staged;
    const auto candidate = atomic_save::preflightSaveSlot(profileRoot, slotName, sessionSlotPolicy,
        [&](std::span<const uint8_t> bytes) {
            staged = stageSessionCandidate(bytes, resources);
            return static_cast<bool>(staged);
        });
    if (!candidate)
        return std::nullopt;
    return SessionFileCandidate{std::move(staged), candidate->fromBackup};
}

void writeSessionFile(GameTitle title, const std::filesystem::path &profileRoot, std::string_view slotName,
    std::span<const uint8_t> bytes, const MM8SessionResources &resources, const atomic_save::AtomicSaveFault &fault) {
    requireSessionFileTitle(title);
    atomic_save::writeAtomicSaveSlot(profileRoot, slotName, bytes, sessionSlotPolicy,
        [&](std::span<const uint8_t> candidate) { return static_cast<bool>(stageSessionCandidate(candidate, resources)); }, fault);
}

} // namespace mm8
