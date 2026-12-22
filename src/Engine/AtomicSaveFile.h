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

/** Call-scoped native slot policy, independent of game title or profile admission. Suffix is dot+lowercase alphanumeric. */
struct SlotPolicy {
    std::string_view suffix;
    std::uintmax_t maximumBytes = 64 * 1024 * 1024;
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

/**
 * What a slot write does with an existing primary or backup that fails validation.
 */
enum class UnreadableSlotFiles {
    UNREADABLE_SLOT_FILES_REFUSE, // Throw without touching either file. A backup-only slot is refused too.
    UNREADABLE_SLOT_FILES_MOVE_ASIDE, // Rename each one to `<file>.unreadable-N`, N the first free number, then write the new save.
};
using enum UnreadableSlotFiles;

/**
 * Primary rename succeeded, but completion/sync did not. The original failure is nested. The runtime_error
 * diagnostic must be allocated before IO; copying it and capturing the current exception are noexcept.
 */
class CommitUncertain : public std::runtime_error, public std::nested_exception {
 public:
    explicit CommitUncertain(const std::runtime_error &diagnostic) noexcept
        : std::runtime_error(diagnostic), std::nested_exception() {}
};

/** Read-only primary/backup selection. Does not repair files, create directories or authorize a title/profile. */
std::optional<SaveFileCandidate> preflightSaveSlot(const std::filesystem::path &profileRoot, std::string_view slotName,
                                                const SlotPolicy &policy, const SaveBytesValidator &validate);

/**
 * Sibling temporary write/fsync/exact validated readback, previous valid primary backup, rename and directory fsync.
 * Refuses nonnative or symlink endpoints, and corrupt existing candidates and backup-only slots unless `unreadable` moves
 * them aside. Never reports success following
 * a failed post-rename sync: CommitUncertain nests any error after confirmed primary rename and does not imply rollback.
 * Pre-primary failures keep their original exception type. No allocation for the diagnostic occurs after rename.
 * Policy and complete candidate validation precede mutation. Fault callbacks are deterministic test seams only.
 */
void writeAtomicSaveSlot(const std::filesystem::path &profileRoot, std::string_view slotName, std::span<const std::uint8_t> bytes,
                         const SlotPolicy &policy, const SaveBytesValidator &validate, const AtomicSaveFault &fault = {},
                         UnreadableSlotFiles unreadable = UNREADABLE_SLOT_FILES_REFUSE);

} // namespace atomic_save
