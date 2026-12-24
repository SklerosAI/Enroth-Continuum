#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "Engine/AtomicSaveFile.h"
#include "Engine/GameTitle.h"
#include "Engine/Snapshots/MM8StagedSession.h"

struct GameplayRandomState;
struct MM8SessionResources;

namespace mm8 {

struct SessionFileCandidate {
    std::unique_ptr<MM8StagedSession> session;
    bool fromBackup = false;
};

/** Additional read-only admission after complete detached staging. Required-content refusals must propagate. */
using SessionCandidateAdmission = std::function<void(const MM8StagedSession &)>;

/**
 * Read-only primary/valid-backup selection for an explicit native .mm8 slot. Returns no candidate when neither
 * file exists; refuses when no existing candidate validates as a complete detached session. Does not repair the
 * primary. The returned session owns its packet bytes independently of the file/read buffer and resource arguments.
 * A supplied initial RNG state also allows read-only .dod import. Matching copied resources remain the caller's
 * responsibility. No startup profile or live load admission.
 */
std::optional<SessionFileCandidate> readSessionFile(GameTitle title, const std::filesystem::path &profileRoot,
    std::string_view slotName, const MM8SessionResources &resources, const SessionCandidateAdmission &admit = {}, const GameplayRandomState *originalRng = nullptr);

/** Resources an existing save may load with instead of the live ones, or null when there are none. */
using StandbySessionResources = std::function<const MM8SessionResources *()>;

/**
 * Validates the entire proposed/old/readback session through the shared durable atomic transaction. Explicit MM8
 * title, ordinary native paths and .mm8/64MiB policy are mandatory. Startup/profile/UI admission belongs to the
 * outer session bridge. Content refusals preserve existing files. Allocation/process/IO
 * failures propagate. A post-rename failure has an uncertain commit, never an implied successful save or rollback.
 * Fault callbacks are deterministic test seams and must not be installed by gameplay. An existing file the live
 * resources refuse as incompatible still counts as loadable when the `standby` resources stage it. An empty
 * `slotName` writes a new save into the first free numbered slot, as `atomic_save::writeNewAtomicSaveSlot` does.
 *
 * @return                              Name of the slot the save went into.
 */
std::string writeSessionFile(GameTitle title, const std::filesystem::path &profileRoot, std::string_view slotName,
    std::span<const uint8_t> bytes, const MM8SessionResources &resources, const atomic_save::AtomicSaveFault &fault = {},
    const StandbySessionResources &standby = {});

} // namespace mm8
