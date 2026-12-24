#include "MM8SessionFile.h"

#include "MM8SessionCompatibility.h"

#include <algorithm>
#include <memory>
#include <stdexcept>
#include <string>
#include <typeinfo>
#include <utility>

#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8SaveEnvelope.h"
#include "Engine/Snapshots/MM8SessionHeader.h"
#include "Engine/Snapshots/MM8PartyGlobals.h"
#include "Engine/Snapshots/MM8PartyRecord.h"
#include "Engine/Snapshots/MM8SessionRng.h"
#include "Engine/Snapshots/MM8SessionSchema.h"
#include "Engine/Snapshots/MM8ClassFormState.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"
#include "Utility/String/Ascii.h"

namespace mm8 {

static constexpr atomic_save::SlotPolicy sessionSlotPolicy = {".mm8", MM8StagedSession::maximumBytes, "mm8"};

static constexpr atomic_save::SlotPolicy originalSlotPolicy = {".dod", MM8StagedSession::maximumBytes};

static void requireSessionFileTitle(GameTitle title) {
    if (title != GameTitle::MM8)
        throw std::invalid_argument("MM8 session files require the MM8 title");
}

static Blob prepareOriginalSession(MM8SaveEnvelope *envelope, const GameplayRandomState &rngState) {
    if (envelope->entries().size() > 300 || std::ranges::any_of(envelope->entries(), [](const auto &entry) {
            return ascii::noCaseStartsWith(entry.name, "ec8");
        }))
        throw Exception("Original MM8 save has a port-owned entry or exceeds the native directory limit");

    MM8SessionHeader header;
    deserialize(envelope->read("header.bin"), &header);
    header.setPlayingTimeTicks(readMM8PartyGlobals(MM8PartyRecord(envelope->read("party.bin"))).playingTimeTicks);
    Blob headerBytes;
    serialize(header, &headerBytes);
    envelope->replace("header.bin", std::move(headerBytes));

    Blob rng;
    encodeMM8SessionRng(rngState, GameTitle::MM8, &rng);
    envelope->upsert(MM8_SESSION_RNG_ENTRY, std::move(rng), MM8SaveOutputPolicy::PORT_SESSION);
    envelope->upsert(MM8_NATIVE_IMPORT_ENTRY, Blob::fromString(std::string(MM8_NATIVE_IMPORT_VERSION)), MM8SaveOutputPolicy::PORT_SESSION);
    if (envelope->entries().size() > 300)
        throw Exception("Original MM8 save lacks directory space for import metadata");
    Blob prepared;
    serialize(*envelope, &prepared);
    return prepared;
}

static std::unique_ptr<MM8StagedSession> stageSessionCandidate(std::span<const uint8_t> bytes,
                                                              const MM8SessionResources &resources,
                                                              const GameplayRandomState *originalRng = nullptr) {
    if (bytes.empty() || bytes.size() > sessionSlotPolicy.maximumBytes)
        return nullptr;
    try {
        // Borrow only for this local probe. MM8StagedSession takes its own bounded copy before retaining backing.
        const Blob view = Blob::view(bytes.data(), bytes.size());
        MM8SaveEnvelope envelope;
        deserialize(view, &envelope);
        if (originalRng)
            return std::make_unique<MM8StagedSession>(prepareOriginalSession(&envelope, *originalRng), resources);
        const auto hasEntry = [&](std::string_view name) {
            return std::ranges::any_of(envelope.entries(), [&](const auto &entry) { return ascii::noCaseEquals(entry.name, name); });
        };
        if (hasEntry(MM8_NATIVE_IMPORT_ENTRY) && !hasEntry(MM8_SESSION_SCHEMA_ENTRY))
            return nullptr;
        // Required producer capabilities take precedence over leaf encodings from a future producer.
        const auto features = readMM8SessionOwnerFeatures(envelope);
        if (features.requiresClassForms) {
            MM8ClassFormState classes;
            decodeMM8ClassFormState(envelope.read(MM8_CLASS_FORM_STATE_ENTRY), GameTitle::MM8, &classes);
        }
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
        return std::make_unique<MM8StagedSession>(view, resources);
    } catch (const SessionCompatibilityError &) {
        // A valid selected session needs different content. Never substitute an older, differently configured save.
        throw;
    } catch (const Exception &error) {
        // Detached parsers/projections use the project Exception for malformed or unsupported content/resources.
        // std::bad_alloc, std::length_error and unrelated process exceptions intentionally propagate.
        if (originalRng)
            throw SessionCompatibilityError("{}", error.what());
        return nullptr;
    }
}

std::optional<SessionFileCandidate> readSessionFile(GameTitle title, const std::filesystem::path &profileRoot,
    std::string_view slotName, const MM8SessionResources &resources, const SessionCandidateAdmission &admit, const GameplayRandomState *originalRng) {
    requireSessionFileTitle(title);
    std::unique_ptr<MM8StagedSession> staged;
    const bool original = originalRng && slotName.ends_with(originalSlotPolicy.suffix);
    const auto candidate = atomic_save::preflightSaveSlot(profileRoot, slotName, original ? originalSlotPolicy : sessionSlotPolicy,
        [&](std::span<const uint8_t> bytes) {
            staged = stageSessionCandidate(bytes, resources, original ? originalRng : nullptr);
            // Admission is outside the corruption catch. A required model refusal cannot select an older backup.
            if (staged && admit)
                admit(*staged);
            return static_cast<bool>(staged);
        });
    if (!candidate)
        return std::nullopt;
    return SessionFileCandidate{std::move(staged), candidate->fromBackup};
}

std::string writeSessionFile(GameTitle title, const std::filesystem::path &profileRoot, std::string_view slotName,
    std::span<const uint8_t> bytes, const MM8SessionResources &resources, const atomic_save::AtomicSaveFault &fault,
    const StandbySessionResources &standby) {
    requireSessionFileTitle(title);
    const bool fixedSlot = atomic_save::isFixedSaveSlot(slotName);
    const auto validate = [&](std::span<const uint8_t> candidate) {
        try {
            return static_cast<bool>(stageSessionCandidate(candidate, resources));
        } catch (const SessionCompatibilityError &) {
            try {
                if (const MM8SessionResources *other = standby ? standby() : nullptr)
                    if (stageSessionCandidate(candidate, *other))
                        return true;
            } catch (const Exception &) {
                // The refusal of the live resources decides.
            }
            if (fixedSlot)
                return false;
            throw;
        }
    };
    if (slotName.empty())
        return std::move(atomic_save::writeNewAtomicSaveSlot(profileRoot, bytes, sessionSlotPolicy, validate, fault).slotName);
    return std::move(atomic_save::writeAtomicSaveSlot(profileRoot, slotName, bytes, sessionSlotPolicy, validate, fault).slotName);
}

} // namespace mm8
