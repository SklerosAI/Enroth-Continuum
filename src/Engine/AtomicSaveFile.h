#pragma once

#include <cstdint>
#include <exception>
#include <stdexcept>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace atomic_save {

/** Call-scoped native slot policy, independent of profile admission. Suffix is dot+lowercase alphanumeric. */
struct SlotPolicy {
    std::string_view suffix;
    std::uintmax_t maximumBytes = 64 * 1024 * 1024;
    std::string_view game; // `mm6`, `mm7` or `mm8` in a retention notice. Empty refuses retention.
};

/** Full detached content validation, not merely a header check. Must not mutate live state; exceptions propagate. */
using SaveBytesValidator = std::function<bool(std::span<const std::uint8_t>)>;

struct SaveFileCandidate {
    std::vector<std::uint8_t> bytes;
    bool fromBackup = false;
};

enum class AtomicSaveStep {
    BeforeTempWrite,
    AfterPartialTempWrite,
    BeforeBackupReplace,
    BeforePrimaryReplace,
    AfterPrimaryReplaceBeforeDirectorySync,
};
using AtomicSaveFault = std::function<void(AtomicSaveStep)>;

/** Decides whether a pinned file is still the one the caller means to retain. */
using RetainedFileCheck = std::function<bool(std::span<const std::uint8_t>)>;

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
 * @return                              Whether the game writes the slot on its own, so the player can't pick another
 *                                      one for it: the autosave, a quick save or the crash autosave, in any title.
 */
bool isFixedSaveSlot(std::string_view slotName);

/**
 * Moves one file of a slot out of `saves/` into its own owner-only `quarantined-saves/save-NNNN/` folder, next to a
 * `notice.json` that Atlas reads. Nothing is deleted. The folder is only made once the file is pinned and checked.
 *
 * @param profileRoot                   Native profile directory that holds `saves`.
 * @param fileName                      `<slot><suffix>` or `<slot><suffix>.bak`, a file of the user's in `saves/`.
 * @param policy                        Slot policy. Its `game` goes into the notice.
 * @param reason                        Player-facing sentence on why the file was moved.
 * @param check                         Called with the pinned bytes. False leaves the file where it is.
 * @return                              Retained file after a verified move. Nothing when the file is missing, not an
 *                                      ordinary file of the user's, fails `check`, or the folder can't be made
 *                                      private. Throws when the move itself fails.
 */
std::optional<std::filesystem::path> retainSaveFile(const std::filesystem::path &profileRoot, std::string_view fileName,
                                                    const SlotPolicy &policy, std::string_view reason,
                                                    const RetainedFileCheck &check);

/** Read-only primary/backup selection. Does not repair files, create directories or authorize a title/profile. */
std::optional<SaveFileCandidate> preflightSaveSlot(const std::filesystem::path &profileRoot, std::string_view slotName,
                                                const SlotPolicy &policy, const SaveBytesValidator &validate);

/**
 * Sibling temporary write/fsync/exact validated readback, previous valid primary backup, rename and directory fsync.
 * Refuses nonnative or symlink endpoints. Never reports success following a failed post-rename sync: CommitUncertain
 * nests any error after confirmed primary rename and does not imply rollback. Pre-primary failures keep their original
 * exception type. No allocation for the diagnostic occurs after rename. Policy and complete candidate validation precede
 * mutation. Fault callbacks are deterministic test seams only.
 *
 * Existing files that fail `validate`: a fixed slot (`isFixedSaveSlot`) retains them with `retainSaveFile` once the new
 * save is durable in its temp file, then writes. A player slot refuses an unreadable primary, or an unreadable backup
 * with no valid primary, without touching either file, and retains an unreadable backup behind a valid primary. A valid
 * backup is never retained. With no primary to replace it, it stays the backup of the new save.
 */
void writeAtomicSaveSlot(const std::filesystem::path &profileRoot, std::string_view slotName, std::span<const std::uint8_t> bytes,
                         const SlotPolicy &policy, const SaveBytesValidator &validate, const AtomicSaveFault &fault = {});

} // namespace atomic_save
