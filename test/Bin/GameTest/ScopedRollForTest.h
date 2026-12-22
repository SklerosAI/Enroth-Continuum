#pragma once

#include <functional>
#include <utility>

#include "Engine/Random/Random.h"

#include "Library/Random/RandomEngine.h"

// Answers the first game RNG draw whose bound isn't 100 with `answer(bound)`, and passes every other draw on to the
// RNG it replaces. Percent chance rolls, which have a bound of 100, go through.
class ScopedRollForTest : public RandomEngine {
 public:
    explicit ScopedRollForTest(std::function<int(int)> answer) : _previous(grng), _answer(std::move(answer)) {
        grng = this;
    }
    ~ScopedRollForTest() override { grng = _previous; }
    ScopedRollForTest(const ScopedRollForTest &) = delete;
    ScopedRollForTest &operator=(const ScopedRollForTest &) = delete;

    float randomFloat() override { return _previous->randomFloat(); }
    int random(int hi) override {
        if (_answered || hi == 100)
            return _previous->random(hi);
        _answered = true;
        return _answer(hi);
    }
    int peek(int hi) const override { return _answered || hi == 100 ? _previous->peek(hi) : _answer(hi); }
    void seed(int seedValue) override { _previous->seed(seedValue); }
    bool answered() const { return _answered; }

 private:
    RandomEngine *_previous = nullptr;
    std::function<int(int)> _answer;
    bool _answered = false;
};
