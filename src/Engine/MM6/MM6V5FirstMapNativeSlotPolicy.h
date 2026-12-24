#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <span>
#include <string>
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

/**
 * Checks write admission under `atomic_save::writeAtomicSaveSlot` without changing the slot.
 *
 * @param root                          Startup-resolved MM6 profile root.
 * @param slotName                      Slot of the profile, see `isMM6SaveSlot`.
 * @param candidate                     Encoded v7 or first-map v5 save.
 * @param title                         Must be MM6.
 * @param validate                      Full semantic validator for one candidate.
 * @return                              Current primary and backup bytes, if present. Throws on refusal.
 */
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

/** Slot a write went into and its atomic outcome. */
struct V5FirstMapSlotWrite {
    std::string slotName; // Empty when a new save failed before it got a slot.
    V5FirstMapSaveOutcome outcome = V5FirstMapSaveOutcome::IndeterminateNeedsPreflight;
};

/**
 * Commits a v7 or first-map v5 candidate using the retention and backup rules of
 * `atomic_save::writeAtomicSaveSlot`.
 *
 * @param root                          Startup-resolved MM6 profile root.
 * @param slotName                      Slot of the profile, see `isMM6SaveSlot`. Empty for a new save into the first
 *                                      free numbered slot, picked as `atomic_save::writeNewAtomicSaveSlot` does.
 * @param candidate                     Encoded save.
 * @param title                         Must be MM6.
 * @param validate                      Full semantic validator for one candidate.
 * @param fault                         Fault injection for tests, empty otherwise.
 * @return                              Slot and atomic outcome. Anything but `Committed` leaves the slot for
 *                                      read-only preflight before a retry. Throws when refused before writing.
 */
V5FirstMapSlotWrite writeNumberedSlotCandidate(
    const V5FirstMapNativeRoot &root, std::string_view slotName,
    std::span<const std::uint8_t> candidate, GameTitle title,
    const SaveCandidateValidator &validate,
    const detail::AtomicSaveFault &fault = {});

/**
 * Captures the live first-map session and commits it to one slot of the profile. The capture, title and slot checks
 * all run before the first file change, and throw on refusal.
 *
 * @param root                          Startup-resolved MM6 profile root.
 * @param slotName                      Slot of the profile, see `isMM6SaveSlot`, or empty for a new save as in
 *                                      `writeNumberedSlotCandidate`.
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
 * @return                              Loadable slots in file name order. `needsRecovery` marks slots that load
 *                                      from a backup.
 */
std::vector<SaveSlotInfo> listV5FirstMapNativeSlots(
    const V5FirstMapNativeRoot &root, GameTitle title,
    const SaveCandidateValidator &validate);

/**
 * Selects a load candidate without changing the files on disk.
 *
 * @param root                          Startup-resolved MM6 profile root.
 * @param slotName                      Slot of the profile, see `isMM6SaveSlot`.
 * @param title                         Must be MM6.
 * @param validate                      Full semantic validator for the candidate.
 * @return                              Valid primary bytes, or valid backup bytes if the primary cannot load.
 *                                      Throws if neither can load.
 */
std::vector<std::uint8_t> readV5FirstMapNativeLoadSlot(
    const V5FirstMapNativeRoot &root, std::string_view slotName,
    GameTitle title, const SaveCandidateValidator &validate);

} // namespace mm6
