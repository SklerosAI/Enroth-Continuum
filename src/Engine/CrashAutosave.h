#pragma once

#include <memory>
#include <string>
#include <string_view>

class BoundedCrashAction;

/** Native save headers retain a short language-neutral marker. Load menus compute their localized label. */
inline constexpr std::string_view crashAutosaveStoredTitle = "(!)";

/** Current localized autosave label with a distinct warning marker for the dedicated crash slot. */
std::string crashAutosaveTitle();

/**
 * @return                              File name of the running title's crash autosave, `crashsave.mm7`,
 *                                      `crashsave.ec6` or `crashsave.mm8`.
 */
std::string crashAutosaveFileName();

/**
 * @param fileName                      Save file name.
 * @return                              Whether it names the crash autosave of any title.
 */
bool isCrashAutosaveSlot(std::string_view fileName);

enum class CrashAutosaveOutcome {
    CRASH_AUTOSAVE_WRITTEN,
    CRASH_AUTOSAVE_SKIPPED, // Turned off, already in progress, or the game is not on a screen it saves from.
    CRASH_AUTOSAVE_FAILED,  // The title's save code refused or couldn't write, the previous crash autosave is kept.
};
using enum CrashAutosaveOutcome;

/**
 * The crash autosave is off until the game turns it on, so trace playback and game tests never write it for an
 * exception of their own.
 *
 * @param enabled                       Whether `writeCrashAutosave` may save.
 */
void setCrashAutosaveEnabled(bool enabled);

/**
 * Saves the running game into the title's crash autosave slot through the title's own save path. The slot is
 * replaced and no other slot is touched. Call it after the game loop unwinds, or from a fatal handler only with
 * the pre-armed bounded watchdog.
 *
 * @return                              What happened. Never throws.
 */
CrashAutosaveOutcome writeCrashAutosave();

/**
 * Calls `body`. An exception that escapes it writes the crash autosave and then goes on. The save runs once the
 * exception has unwound out of `body`, so no lock that `body` took is still held.
 *
 * @param body                          Code that runs the game, the game loop.
 * @return                              What `body` returns.
 */
template<class Body>
auto callWithCrashAutosave(Body &&body) {
    try {
        return body();
    } catch (...) {
        writeCrashAutosave();
        throw;
    }
}

/**
 * Arms the optional fatal-exit crash save after the engine has initialized. The owner stops and joins the
 * watchdog on normal return. The action is bounded to five seconds on a fatal exit.
 *
 * @return                              Guard for an enabled fatal-crash save, or null when the fix is off.
 */
std::unique_ptr<BoundedCrashAction> makeFatalCrashAutosave();
