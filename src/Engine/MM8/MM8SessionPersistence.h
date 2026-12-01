#pragma once

#include <string_view>

namespace mm8 {
enum class SessionSaveBoundary { QuickInput, PausedSaveMenu, BeforeTransition };
/** Synchronous full capture/atomic publication. Returns success only after receipt and durable bytes agree. */
bool saveSession(std::string_view slot, std::string_view title, SessionSaveBoundary boundary);
/** Full preflight before publication. A failure after publication abandons the partial world to Main Menu. */
bool loadSession(std::string_view slot);
} // namespace mm8
