#pragma once

#include <algorithm>
#include <optional>

#include "Application/GameConfig.h"
#include "Engine/Engine.h"
#include "Engine/Objects/Actor.h"
#include "Library/Random/RandomEngine.h"

class SummonAttemptCounter : public RandomEngine {
 public:
    explicit SummonAttemptCounter(RandomEngine *base, std::optional<int> forcedPercentile = std::nullopt)
        : _base(base), _forcedPercentile(forcedPercentile) {}

    float randomFloat() override {
        _lastBound = 0;
        return _base->randomFloat();
    }

    int random(int hi) override {
        const int drawn = _base->random(hi);
        const int result = hi == 100 && !_attempts ? _forcedPercentile.value_or(drawn) : drawn;
        if (hi == 2048 && _lastBound == 100 && _lastResult < 5)
            ++_attempts; // A summoner's passing 5% roll, then the angle Actor::SummonMinion places its minion at.
        _lastBound = hi;
        _lastResult = result;
        return result;
    }

    int peek(int hi) const override {
        return _base->peek(hi);
    }

    void seed(int seed) override {
        _base->seed(seed);
    }

    int attempts() const {
        return _attempts;
    }

 private:
    RandomEngine *_base = nullptr;
    std::optional<int> _forcedPercentile;
    int _lastBound = 0;
    int _lastResult = 0;
    int _attempts = 0;
};

inline int freeActorSlots() {
    const int removed = static_cast<int>(std::ranges::count(pActors, Removed, &Actor::aiState));
    return engine->config->gameplay.MaxActors.value() - static_cast<int>(pActors.size()) + removed;
}

inline void fillActorSlots(int keepFree) {
    while (freeActorSlots() > keepFree)
        AllocateActor()->aiState = Disabled;
}
