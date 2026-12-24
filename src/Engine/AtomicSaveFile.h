#pragma once

#include <cstdint>
#include <exception>
#include <stdexcept>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace atomic_save {

/** File naming and size limits for a title's native save slots. */
struct SlotPolicy {
    std::string_view suffix; // A dot followed by lowercase ASCII letters or digits.
    std::uintmax_t maximumBytes = 64 * 1024 * 1024;
    std::string_view game; // `mm6`, `mm7` or `mm8` in a retention notice. Empty refuses retention.
};

/** Full detached content validation, not merely a header check. Must not mutate live state; exceptions propagate. */
using SaveBytesValidator = std::function<bool(std::span<const std::uint8_t>)>;

struct SaveFileCandidate {
    std::vector<std::uint8_t> bytes;
    bool fromBackup = false;
};

/** Primary and backup bytes of a slot. A file over the size limit holds no bytes. */
struct SaveSlotFiles {
    std::optional<std::vector<std::uint8_t>> primary;
    std::optional<std::vector<std::uint8_t>> backup;
};

/** Files a committed write found in its slot and the files it left there, both under the profile's save lock. */
struct SaveWriteReceipt {
    std::string slotName;
    SaveSlotFiles before;
    SaveSlotFiles after;
};

enum class AtomicSaveStep {
    WaitingForLock, // Another game holds the profile's save lock. Reported once per write.
    BeforeTempWrite,
    AfterPartialTempWrite,
    BeforeBackupReplace,
    BeforePrimaryReplace,
    AfterPrimaryReplaceBeforeDirectorySync,
};
using AtomicSaveFault = std::function<void(AtomicSaveStep)>;

/** Checks the bytes of the open save file before it is moved. */
using RetainedFileCheck = std::function<bool(std::span<const std::uint8_t>)>;

enum class RetentionStep {
    AfterMadePrivate,
    AfterTransactionCreated,
    AfterNoticeWritten,
    AfterMove,
};
using RetentionFault = std::function<void(RetentionStep)>;

/**
 * Primary rename succeeded, but completion/sync did not. The original failure is nested. The runtime_error
 * diagnostic must be allocated before IO; copying it and capturing the current exception are noexcept.
 */
class CommitUncertain : public std::runtime_error, public std::nested_exception {
 public:
    explicit CommitUncertain(const std::runtime_error &diagnostic) noexcept
        : std::runtime_error(diagnostic), std::nested_exception() {}
};

/**
 * @param slotName                      Slot file name.
 * @return                              Whether the name denotes an autosave, quick save or crash autosave.
 */
bool isFixedSaveSlot(std::string_view slotName);

/**
 * Moves a save into an owner-only subfolder of `quarantined-saves` with a notice for Atlas.
 *
 * @param profileRoot                   Native profile directory that holds `saves`.
 * @param fileName                      Primary or backup file name in `saves`.
 * @param policy                        Slot policy with the game ID for the notice.
 * @param reason                        Player-facing reason for moving the file.
 * @param check                         Receives the pinned bytes and returns true to allow the move.
 * @param fault                         Optional fault injection callback for tests.
 * @return                              Retained file path after a verified move. Empty if retention is refused.
 *                                      Filesystem errors can propagate, and so does a refusal while another game
 *                                      process keeps writing the profile's saves.
 */
std::optional<std::filesystem::path> retainSaveFile(const std::filesystem::path &profileRoot, std::string_view fileName,
                                                    const SlotPolicy &policy, std::string_view reason,
                                                    const RetainedFileCheck &check, const RetentionFault &fault = {});

/** Read-only primary/backup selection. Does not repair files, create directories or authorize a title/profile. */
std::optional<SaveFileCandidate> preflightSaveSlot(const std::filesystem::path &profileRoot, std::string_view slotName,
                                                const SlotPolicy &policy, const SaveBytesValidator &validate);

/**
 * Atomically installs a save. A valid primary replaces the backup. An existing valid backup survives when the
 * slot has no valid primary.
 *
 * Fixed slots move unreadable files to `quarantined-saves` after the new save is staged durably, files over the size
 * limit included. Numbered slots
 * move an unreadable backup there when the primary is valid and refuse other overwrites of unreadable files.
 * A failure after the primary rename throws `CommitUncertain` with the original error nested. A write waits a few
 * seconds for another game process writing the same profile, then refuses. It also refuses when the save folder
 * can't be locked, and when another program changes the slot's files while the write is under way. When another
 * program changes the backup after the primary rename, the previous save moves to `quarantined-saves`.
 *
 * @param profileRoot                   Native profile directory that holds `saves`.
 * @param slotName                      Primary file name in `saves`.
 * @param bytes                         Candidate save bytes.
 * @param policy                        File naming and size limits.
 * @param validate                      Content check for the candidate and existing files.
 * @param fault                         Optional fault injection callback for tests.
 * @return                              The slot's name and its files before and after the write.
 */
SaveWriteReceipt writeAtomicSaveSlot(const std::filesystem::path &profileRoot, std::string_view slotName,
                                     std::span<const std::uint8_t> bytes, const SlotPolicy &policy,
                                     const SaveBytesValidator &validate, const AtomicSaveFault &fault = {});

/**
 * `writeAtomicSaveSlot` into the first numbered slot, `save000` to `save999` with the policy's suffix, that has
 * neither a primary nor a backup. The slot is picked under the profile's save lock, so two games saving a new save
 * at once get two slots.
 *
 * @param profileRoot                   Native profile directory that holds `saves`.
 * @param bytes                         Candidate save bytes.
 * @param policy                        File naming and size limits.
 * @param validate                      Content check for the candidate.
 * @param fault                         Optional fault injection callback for tests.
 * @return                              The slot's name and its files before and after the write.
 */
SaveWriteReceipt writeNewAtomicSaveSlot(const std::filesystem::path &profileRoot, std::span<const std::uint8_t> bytes,
                                        const SlotPolicy &policy, const SaveBytesValidator &validate,
                                        const AtomicSaveFault &fault = {});

} // namespace atomic_save
