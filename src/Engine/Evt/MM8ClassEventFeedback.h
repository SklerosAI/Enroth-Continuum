#pragma once

#include <cstddef>
#include <memory>
#include <span>

struct EvtContext;

namespace mm8 {
class CharacterClassTransaction;
}

/**
 * Captures presentation ownership before native class publication. No body pointers survive a callback.
 * A changed invocation, conversation, map, UI or committed transaction stops the old instruction's tail.
 */
class MM8ClassEventFeedback {
 public:
    explicit MM8ClassEventFeedback(const EvtContext *context = nullptr);
    ~MM8ClassEventFeedback();

    /** Gameplay has already committed. False requires the interpreter to stop, without retry or rollback. */
    bool deliver(const mm8::CharacterClassTransaction &transaction, std::span<const size_t> selected,
                 bool set, bool reloadLich) const noexcept;

 private:
    struct State;
    std::unique_ptr<State> _state;
};
