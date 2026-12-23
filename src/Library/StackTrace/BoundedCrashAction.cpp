#include "BoundedCrashAction.h"

#include <atomic>
#include <condition_variable>
#include <cstdlib>
#include <mutex>
#include <stdexcept>

namespace {
enum class CrashActionState { Stopped, Starting, Armed, Triggered, Running, Finished };
std::atomic<CrashActionState> state = CrashActionState::Stopped;
std::atomic<bool> owned = false;
std::atomic<void (*)()> action = nullptr;
std::mutex stopMutex;
std::condition_variable stopRequested;
static_assert(decltype(state)::is_always_lock_free);
static_assert(decltype(action)::is_always_lock_free);

constexpr auto armedPollInterval = std::chrono::milliseconds(100); // A crash handler can only store to an atomic, so the armed watchdog polls.
constexpr auto triggeredPollInterval = std::chrono::milliseconds(1);
} // namespace

BoundedCrashAction::BoundedCrashAction(void (*callback)(), std::chrono::milliseconds timeout) {
    if (!callback || timeout <= std::chrono::milliseconds::zero())
        throw std::invalid_argument("A bounded crash action needs an action and a positive deadline");
    bool expected = false;
    if (!owned.compare_exchange_strong(expected, true))
        throw std::logic_error("Only one bounded crash action may be armed");
    state.store(CrashActionState::Starting);
    action.store(callback);
    try {
        _watchdog = std::thread([timeout] {
            {
                std::unique_lock lock(stopMutex);
                while (state.load() == CrashActionState::Starting || state.load() == CrashActionState::Armed)
                    stopRequested.wait_for(lock, armedPollInterval);
            }
            if (state.load() != CrashActionState::Triggered && state.load() != CrashActionState::Running)
                return;
            const auto deadline = std::chrono::steady_clock::now() + timeout;
            while (std::chrono::steady_clock::now() < deadline) {
                if (state.load() == CrashActionState::Finished)
                    return;
                std::this_thread::sleep_for(triggeredPollInterval);
            }
            if (state.load() != CrashActionState::Finished)
                std::_Exit(EXIT_FAILURE);
        });
    } catch (...) {
        action.store(nullptr);
        state.store(CrashActionState::Stopped);
        owned.store(false);
        throw;
    }
    state.store(CrashActionState::Armed);
}

BoundedCrashAction::~BoundedCrashAction() {
    {
        std::lock_guard lock(stopMutex);
        auto expected = CrashActionState::Armed;
        state.compare_exchange_strong(expected, CrashActionState::Stopped);
    }
    stopRequested.notify_all();
    if (_watchdog.joinable())
        _watchdog.join();
    action.store(nullptr);
    owned.store(false);
}

void BoundedCrashAction::startCurrentDeadline() noexcept {
    auto expected = CrashActionState::Armed;
    state.compare_exchange_strong(expected, CrashActionState::Triggered);
}

void BoundedCrashAction::invokeCurrent() noexcept {
    startCurrentDeadline();
    auto expected = CrashActionState::Triggered;
    if (state.compare_exchange_strong(expected, CrashActionState::Running)) {
        try {
            action.load()();
        } catch (...) {
        }
        state.store(CrashActionState::Finished);
    }
}
