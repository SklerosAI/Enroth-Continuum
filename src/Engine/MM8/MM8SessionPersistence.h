#pragma once

#include <filesystem>
#include <optional>
#include <string_view>
#include <span>
#include <string>

#include "Engine/MM8/MM8SessionFile.h"

class GUIWindow;

namespace mm8 {
/** Holds copied selected IDs only until the ordinary manual checkpoint menu completes or cancels. */
int beginRosterAdmissionCheckpoint(std::span<const std::string> requestedInstanceIds);
int rosterAdmissionCheckpointToken() noexcept;
bool takeRosterAdmissionCheckpointHandoff(int token) noexcept;
void cancelRosterAdmissionFromInn(const GUIWindow *inn) noexcept;
size_t pendingRosterAdmissionCount() noexcept;
void cancelRosterAdmissionCheckpoint() noexcept;

/** Status line shown when a save is refused because the party is in turn-based mode. */
inline constexpr std::string_view turnBasedSaveRefusal = "Saving is unavailable in turn-based mode.";
/** Status line shown when a save is refused because a spell, rest, attack or other action hasn't finished. */
inline constexpr std::string_view unfinishedActionSaveRefusal = "Saving is unavailable until the current action finishes.";
/** Status line shown when a save is refused because the save already in its slot needs mods that are off or missing. */
inline constexpr std::string_view incompatibleSlotSaveRefusal = "Not saved. The save in this slot needs mods that are off or missing.";

/** Crash admits what QuickInput admits and leaves the Save menu's preselected slot alone. */
enum class SessionSaveBoundary { QuickInput, PausedSaveMenu, BeforeTransition, Crash };
/** Synchronous full capture/atomic publication. Returns success only after receipt and durable bytes agree. */
bool saveSession(std::string_view slot, std::string_view title, SessionSaveBoundary boundary);
/**
 * Full preflight before publication. A failure after publication abandons the partial world to Main Menu. A save
 * that needs the Dragoon class turns the Dragoon option on for the rest of the process before it is restored.
 */
bool loadSession(std::string_view slot);

struct SessionSlotCandidate {
    SessionFileCandidate file;
    bool needsDragoonClass = false; // The Dragoon option is off and only resources with the Dragoon class stage the slot.
};

/**
 * Reads a save slot for the Load menu or for loading. While the Dragoon option is off, a slot that the live
 * resources refuse is read again against resources that add the Dragoon class, built the first time one is needed.
 * When those refuse it too, the live resources' refusal propagates.
 *
 * @param profile                       Startup session profile.
 * @param slot                          Save file name.
 * @return                              The staged slot, or nothing when the slot doesn't exist.
 */
std::optional<SessionSlotCandidate> readSessionSlot(const std::filesystem::path &profile, std::string_view slot);
} // namespace mm8
