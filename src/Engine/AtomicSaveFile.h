#pragma once

#include <cstdint>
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

/** Read-only primary/backup selection. Does not repair files, create directories or authorize a title/profile. */
std::optional<SaveFileCandidate> preflightSaveSlot(const std::filesystem::path &profileRoot, std::string_view slotName,
                                                const SlotPolicy &policy, const SaveBytesValidator &validate);

/**
 * Sibling temporary write/fsync/exact validated readback, previous valid primary backup, rename and directory fsync.
 * Refuses corrupt existing candidates, backup-only slots and nonnative or symlink endpoints. Never reports success following
 * a failed post-rename sync: an exception after primary rename has an uncertain commit and does not imply rollback.
 * Policy and complete candidate validation precede mutation. Fault callbacks are deterministic test seams only.
 */
void writeAtomicSaveSlot(const std::filesystem::path &profileRoot, std::string_view slotName, std::span<const std::uint8_t> bytes,
                         const SlotPolicy &policy, const SaveBytesValidator &validate, const AtomicSaveFault &fault = {});

} // namespace atomic_save
