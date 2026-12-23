#pragma once

#include <chrono>
#include <thread>

/**
 * Runs one fatal-crash action after the crash reason is printed and before the trace, with a watchdog created
 * while the process is healthy. The deadline starts before the crash reason is printed, and the watchdog stands
 * down once the action returns.
 */
class BoundedCrashAction {
 public:
    /**
     * @param action                    Process-lifetime function called on the crashing thread.
     * @param timeout                   How long the action may run before the process exits immediately.
     */
    explicit BoundedCrashAction(void (*action)(), std::chrono::milliseconds timeout);
    ~BoundedCrashAction();

    BoundedCrashAction(const BoundedCrashAction &) = delete;
    BoundedCrashAction &operator=(const BoundedCrashAction &) = delete;

    /**
     * Starts the armed callback's deadline without running the callback, so that whatever a crash handler does
     * before `invokeCurrent()` is bounded by the same deadline. Async-signal-safe.
     */
    static void startCurrentDeadline() noexcept;

    /** Invokes the armed callback once, starting its deadline if it hasn't started. Its pre-created watchdog bounds a blocked callback. */
    static void invokeCurrent() noexcept;

 private:
    std::thread _watchdog;
};
