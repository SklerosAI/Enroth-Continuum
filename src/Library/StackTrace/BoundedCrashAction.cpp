#include "BoundedCrashAction.h"

#include <atomic>
#include <cstdlib>
#include <stdexcept>

namespace {
enum class CrashActionState { Stopped, Starting, Armed, Triggered };
std::atomic<CrashActionState> state = CrashActionState::Stopped;
std::atomic<bool> owned = false;
std::atomic<void (*)()> action = nullptr;
static_assert(decltype(state)::is_always_lock_free);
static_assert(decltype(action)::is_always_lock_free);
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
            for (;;) {
                const auto current = state.load();
                if (current == CrashActionState::Stopped)
                    return;
                if (current == CrashActionState::Triggered)
                    break;
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            const auto deadline = std::chrono::steady_clock::now() + timeout;
            while (std::chrono::steady_clock::now() < deadline)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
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
    auto expected = CrashActionState::Armed;
    state.compare_exchange_strong(expected, CrashActionState::Stopped);
    if (_watchdog.joinable())
        _watchdog.join();
    action.store(nullptr);
    owned.store(false);
}

void BoundedCrashAction::invokeCurrent() noexcept {
    auto expected = CrashActionState::Armed;
    if (state.compare_exchange_strong(expected, CrashActionState::Triggered)) {
        try {
            action.load()();
        } catch (...) {
        }
    }
}
