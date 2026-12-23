#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <span>
#include <string_view>
#include <vector>

#include "Engine/GameTitle.h"
#include "MM6AtomicSaveFile.h"
#include "MM6V5FirstMapSaveWriter.h"
#include "MM6V5LiveSaveCapture.h"

namespace mm6 {

// The caller must supply the native MM6 path resolved at startup, including
// any explicit --user-path override. A display path or an inferred home path
// is not an authority for a production slot.
struct V5FirstMapNativeRoot {
    std::filesystem::path startupResolvedMm6Root;
    std::filesystem::path requestedRoot;
};

using SaveThumbnailCapture = std::function<std::vector<std::uint8_t>()>;

inline constexpr std::string_view AUTOSAVE_SLOT = "autosave.ec6";
inline constexpr std::string_view CRASH_AUTOSAVE_SLOT = "crashsave.ec6";

/**
 * @param slotName                      File name to check.
 * @return                              Whether it names a numbered manual slot, `saveNNN.ec6`.
 */
bool isNumberedV5FirstMapSlot(std::string_view slotName);

/**
 * @param slotName                      File name to check.
 * @return                              Whether it names a slot of the MM6 profile: a numbered slot, the autosave, the
 *                                      crash autosave or a quick save, `quicksaveN.ec6`.
 */
bool isMM6SaveSlot(std::string_view slotName);

// Read-only admission for one slot of the profile, by the slot rules of
// `atomic_save::writeAtomicSaveSlot`. A file that isn't an exact, semantically
// valid v7 save or first-map v5 candidate doesn't read as a save. A numbered
// slot whose primary doesn't, or whose only file doesn't, refuses writes.
V5FirstMapSlotState preflightV5FirstMapNativeWriteSlot(
    const V5FirstMapNativeRoot &root, std::string_view slotName,
    std::span<const std::uint8_t> candidate, GameTitle title,
    const SaveCandidateValidator &validate);

// Detached test seam for the future native write policy. It never captures a
// live world or touches SaveLoad/UI. Tests use disposable native directories.
// A non-committed result always requires read-only preflight before retry.
V5FirstMapSaveOutcome writeV5FirstMapNativeCandidateForTest(
    const V5FirstMapNativeRoot &root, std::string_view slotName,
    std::span<const std::uint8_t> candidate, GameTitle title,
    const SaveCandidateValidator &validate,
    const detail::AtomicSaveFault &fault = {});

/**
 * Commits a candidate to one slot of the profile, keeping the old primary as the backup. The candidate
 * must be a v7 save, or a v5 save on the first map, and pass `validate`. Files of the slot that fail these checks follow the
 * slot rules of `atomic_save::writeAtomicSaveSlot`, which retains them in `quarantined-saves` or refuses the write.
 *
 * @param root                          Startup-resolved MM6 profile root.
 * @param slotName                      Slot of the profile, see `isMM6SaveSlot`.
 * @param candidate                     Encoded save.
 * @param title                         Must be MM6.
 * @param validate                      Full semantic validator for one candidate.
 * @param fault                         Fault injection for tests, empty otherwise.
 * @return                              Atomic outcome. Anything but `Committed` leaves the slot for read-only
 *                                      preflight before a retry. Throws when refused before writing.
 */
V5FirstMapSaveOutcome writeNumberedSlotCandidate(
    const V5FirstMapNativeRoot &root, std::string_view slotName,
    std::span<const std::uint8_t> candidate, GameTitle title,
    const SaveCandidateValidator &validate,
    const detail::AtomicSaveFault &fault = {});

/**
 * Captures the live first-map session and commits it to one slot of the profile. The capture, title and slot checks
 * all run before the first file change, and throw on refusal.
 *
 * @param root                          Startup-resolved MM6 profile root.
 * @param slotName                      Slot of the profile, see `isMM6SaveSlot`.
 * @param sourceV4                      First-map v4 anchor of the running session.
 * @param displayName                   Title shown in the save list.
 * @param boundary                      Where the capture runs, the idle paused Save menu or settled input.
 * @param title                         Must be MM6.
 * @param validate                      Full semantic validator for the candidate and the files of the slot.
 * @param fault                         Fault injection for tests, empty otherwise.
 * @param captureThumbnail              Optional viewport capture, invoked after gameplay capture. Empty yields no preview.
 * @return                              Written candidate and the atomic outcome. Anything but `Committed` leaves
 *                                      the slot for read-only preflight before a retry.
 */
V5FirstMapSaveAttempt writeV5FirstMapNativeLiveSave(
    const V5FirstMapNativeRoot &root, std::string_view slotName,
    std::span<const std::uint8_t> sourceV4, std::string_view displayName, V5FirstMapCaptureBoundary boundary,
    GameTitle title, const SaveCandidateValidator &validate, const detail::AtomicSaveFault &fault = {},
    const SaveThumbnailCapture &captureThumbnail = {});

/**
 * Read-only list of the slots under the startup MM6 root. Disk is never repaired.
 *
 * @param root                          Startup-resolved MM6 profile root.
 * @param title                         Must be MM6.
 * @param validate                      Full semantic validator for one candidate.
 * @return                              Slots whose primary or backup is a v7 save, or a v5 save on the first map,
 *                                      and passes `validate`, sorted by file name. `needsRecovery` marks a slot
 *                                      that loads from its backup. Slots with neither are left out.
 */
std::vector<SaveSlotInfo> listV5FirstMapNativeSlots(
    const V5FirstMapNativeRoot &root, GameTitle title,
    const SaveCandidateValidator &validate);

/**
 * Read-only load selection for one slot. A slot whose primary fails loads from its valid backup. Disk is never
 * repaired.
 *
 * @param root                          Startup-resolved MM6 profile root.
 * @param slotName                      Slot of the profile, see `isMM6SaveSlot`.
 * @param title                         Must be MM6.
 * @param validate                      Full semantic validator for the candidate.
 * @return                              Primary or backup bytes that passed `validate`. Throws for a missing slot or
 *                                      one with neither.
 */
std::vector<std::uint8_t> readV5FirstMapNativeLoadSlot(
    const V5FirstMapNativeRoot &root, std::string_view slotName,
    GameTitle title, const SaveCandidateValidator &validate);

} // namespace mm6
