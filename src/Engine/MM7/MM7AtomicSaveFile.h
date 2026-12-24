#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "Engine/AtomicSaveFile.h"
#include "Engine/GameTitle.h"

namespace mm7 {

/**
 * Resolves the MM7 profile folder once at startup. RAM user data and other titles clear it. The rechecked result of
 * `startupNativeProfileRoot` is available only while that folder is still an ordinary native directory. Callers must
 * not use it as authority to bypass the atomic file helper's own path checks.
 *
 * @param title                         Running game title.
 * @param ramFsUserData                 Whether user data lives in RAM.
 * @param userPath                      User path from the command line or the default.
 * @return                              Folder the user path resolves to, following links. Empty when there is none.
 */
std::optional<std::filesystem::path> setStartupNativeProfileRoot(GameTitle title, bool ramFsUserData,
                                                                 const std::filesystem::path &userPath);
std::optional<std::filesystem::path> startupNativeProfileRoot();

// Content validation is supplied by the caller so the native file transaction
// cannot accidentally admit a save after checking only its lightweight header.
// The callback returns false for invalid bytes and lets I/O or process errors
// propagate. It must not mutate live game state.
using SaveBytesValidator = atomic_save::SaveBytesValidator;
using SaveFileCandidate = atomic_save::SaveFileCandidate;

// Read-only selection. Returns no value if neither file exists; throws if
// neither existing candidate passes validation. A valid backup is not copied
// over the primary until a separate, explicit recovery decision is made.
std::optional<SaveFileCandidate>
preflightSaveSlot(const std::filesystem::path &profileRoot,
                  std::string_view slotName,
                  const SaveBytesValidator &validate);

/**
 * Writes a slot in a native MM7 profile. The previous valid primary becomes `.bak` before the new primary is
 * installed. A write error after the primary rename has an uncertain result and must never be reported as a
 * successful save.
 *
 * @param profileRoot                   Native profile directory that holds `saves`.
 * @param slotName                      Slot file name, e.g. `save000.mm7`.
 * @param bytes                         New save. It must pass `validate`.
 * @param validate                      Content check for the new save and for the slot's existing files. See
 *                                      `atomic_save::writeAtomicSaveSlot` for existing files that fail it.
 */
void writeAtomicSaveSlot(const std::filesystem::path &profileRoot,
                         std::string_view slotName,
                         std::span<const std::uint8_t> bytes,
                         const SaveBytesValidator &validate);

/**
 * `writeAtomicSaveSlot` into the first free numbered slot, picked as `atomic_save::writeNewAtomicSaveSlot` does.
 *
 * @param profileRoot                   Native profile directory that holds `saves`.
 * @param bytes                         New save. It must pass `validate`.
 * @param validate                      Content check for the new save.
 */
void writeNewAtomicSaveSlot(const std::filesystem::path &profileRoot,
                            std::span<const std::uint8_t> bytes,
                            const SaveBytesValidator &validate);

namespace detail {

using AtomicSaveStep = atomic_save::AtomicSaveStep;
using AtomicSaveFault = atomic_save::AtomicSaveFault;

// Deterministic filesystem fault seam for tests; do not install in gameplay.
void writeAtomicSaveSlot(const std::filesystem::path &profileRoot,
                         std::string_view slotName,
                         std::span<const std::uint8_t> bytes,
                         const SaveBytesValidator &validate,
                         const AtomicSaveFault &fault);

} // namespace detail
} // namespace mm7
