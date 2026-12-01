#pragma once

#include <string_view>
#include <span>
#include <string>

class GUIWindow;

namespace mm8 {
/** Holds copied selected IDs only until the ordinary manual checkpoint menu completes or cancels. */
int beginRosterAdmissionCheckpoint(std::span<const std::string> requestedInstanceIds);
int rosterAdmissionCheckpointToken() noexcept;
bool takeRosterAdmissionCheckpointHandoff(int token) noexcept;
void cancelRosterAdmissionFromInn(const GUIWindow *inn) noexcept;
size_t pendingRosterAdmissionCount() noexcept;
void cancelRosterAdmissionCheckpoint() noexcept;

enum class SessionSaveBoundary { QuickInput, PausedSaveMenu, BeforeTransition };
/** Synchronous full capture/atomic publication. Returns success only after receipt and durable bytes agree. */
bool saveSession(std::string_view slot, std::string_view title, SessionSaveBoundary boundary);
/** Full preflight before publication. A failure after publication abandons the partial world to Main Menu. */
bool loadSession(std::string_view slot);
} // namespace mm8
