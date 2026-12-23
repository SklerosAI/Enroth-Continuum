#pragma once

#include <algorithm>

#include "Application/GameConfig.h"
#include "Engine/Components/Control/EngineController.h"
#include "Engine/Engine.h"
#include "Engine/Objects/Actor.h"
#include "Library/Geometry/Vec.h"
#include "Library/Random/RandomEngine.h"

class SummonAttemptCounter : public RandomEngine {
 public:
    explicit SummonAttemptCounter(RandomEngine *base) : _base(base) {}

    float randomFloat() override {
        _lastBound = 0;
        return _base->randomFloat();
    }

    int random(int hi) override {
        const int result = _base->random(hi);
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
    int _lastBound = 0;
    int _lastResult = 0;
    int _attempts = 0;
};

inline int freeActorSlots() {
    const int removed = static_cast<int>(std::ranges::count(pActors, Removed, &Actor::aiState));
    return engine->config->gameplay.MaxActors.value() - static_cast<int>(pActors.size()) + removed;
}

inline void fillActorSlots(EngineController &game, const Vec3f &position, MonsterId monster, int keepFree) {
    while (freeActorSlots() > keepFree)
        game.spawnMonster(position, monster)->aiState = Disabled; // A monster elsewhere on the map, off the field.
}
