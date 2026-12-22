#pragma once

#include <chrono>
#include <thread>

/** Runs one fatal-crash action before tracing, with a watchdog created while the process is healthy. */
class BoundedCrashAction {
 public:
    /**
     * @param action                    Process-lifetime function called on the crashing thread.
     * @param timeout                   Maximum time before immediate process exit once the action starts.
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
