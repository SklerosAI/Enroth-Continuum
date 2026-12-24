#pragma once

#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "Engine/AtomicSaveFile.h"

#include "MM8SessionFile.h"

class Blob;
class Time;
class MM8StagedSession;
struct MM8FreshSessionSource;
struct MM8SessionResources;
struct Party;

/** Checked before any narrowing civil-calendar conversion. Supported campaign years1172..100000 inclusive. */
int mm8RecruitAdmissionYear(Time playingTime);

/**
 * Move-only detached append proposal. It never changes the original bank while preparing or validating.
 * Before IO it compares a complete current capture, resource identity, roster metadata and receipt epoch.
 * The exact immutable resource view must outlive the proposal; a replacement view invalidates it.
 * Ordinary retained capture retains its exact-shape guards; this is the only append transaction.
 */
class MM8RosterAdmissionPlan {
 public:
    ~MM8RosterAdmissionPlan();
    MM8RosterAdmissionPlan(MM8RosterAdmissionPlan &&) noexcept;
    MM8RosterAdmissionPlan &operator=(MM8RosterAdmissionPlan &&) noexcept;
    const MM8StagedSession &checkpoint() const;
    void validate(const MM8FreshSessionSource &current, const MM8SessionResources &resources) const;
    /**
     * All staging/allocation precedes IO. After a confirmed write, publication is noexcept. Nothing means bytes
     * committed but publication could not be confirmed; authority is cleared and the caller MUST quarantine.
     * CommitUncertain likewise clears authority and propagates. Pre-primary failures preserve live state.
     * An empty `slot` writes into the first free numbered slot. `slot` and `standby` mean what they mean to
     * `mm8::writeSessionFile`.
     *
     * @return                              Name of the slot the checkpoint went into, nothing when publication
     *                                      could not be confirmed.
     */
    std::optional<std::string> writeAndPublish(Party &party, const MM8FreshSessionSource &current, const MM8SessionResources &resources,
        const std::filesystem::path &profile, std::string_view slot, const atomic_save::AtomicSaveFault &fault = {},
        const mm8::StandbySessionResources &standby = {});

 private:
    MM8RosterAdmissionPlan();
    friend MM8RosterAdmissionPlan prepareMM8RosterAdmission(const MM8FreshSessionSource &, const MM8SessionResources &,
        std::span<const std::string>);
    struct State;
    std::unique_ptr<State> _state;
};

/** Selects stable missing instance IDs only; never manifest ordinals, old bodies or all configured instances. */
MM8RosterAdmissionPlan prepareMM8RosterAdmission(const MM8FreshSessionSource &source, const MM8SessionResources &resources,
                                                std::span<const std::string> requestedInstanceIds);

/**
 * Adds every built-in recruit instance that a campaign being loaded lacks, as a new game would have created them.
 * Nothing is written. The next save of the restored campaign retains them. A campaign that cannot take them loads
 * unchanged.
 *
 * @param bytes                         Complete session packet about to be restored.
 * @param resources                     Selected resources the packet will be restored against.
 * @return                              The packet with the missing builtins appended, or nothing to restore `bytes`
 *                                      as it is.
 */
std::optional<Blob> admitMM8BuiltinRecruits(const Blob &bytes, const MM8SessionResources &resources);

namespace mm8 {
/** Selected live provider preflight for an explicit New Game request only; loading existing campaigns stays available. */
void validateLiveRecruitNewGame();
} // namespace mm8
