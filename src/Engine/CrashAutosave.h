#pragma once

#include <string>
#include <string_view>

/** Title stored in the crash autosave, which the Load menu shows, in every language. */
inline constexpr std::string_view crashAutosaveTitle = "Crash autosave";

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
 * replaced and no other slot is touched. Call it on the game thread after an exception has unwound out of the game
 * loop, never from a signal handler.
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
