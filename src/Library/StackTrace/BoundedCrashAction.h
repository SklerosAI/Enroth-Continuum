#pragma once

#include <chrono>
#include <thread>

/**
 * Runs one fatal-crash action after the crash reason is printed and before the trace, with a watchdog created
 * while the process is healthy. The watchdog stands down once the action returns.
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

    /** Invokes the armed callback once. Its pre-created watchdog bounds a blocked callback. */
    static void invokeCurrent() noexcept;

 private:
    std::thread _watchdog;
};
