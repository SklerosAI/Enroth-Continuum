#pragma once

#include <gtest/gtest.h>

#include "Engine/Components/Control/EngineController.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Random/Random.h"

namespace artifact_corpse_test {

class LowestRandom final : public RandomEngine {
 public:
    virtual float randomFloat() override { return 0.0f; }
    virtual int random(int) override { return 0; }
    virtual int peek(int) const override { return 0; }
    virtual void seed(int) override {}
};

inline void killMonster(EngineController &game, int id) {
    // The party attacks the monster until it dies and waits for it to fall.
    Actor &actor = pActors.at(id);
    for (int frame = 0; frame < 300 && actor.CanAct(); ++frame) {
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
    }
    for (int frame = 0; frame < 100 && actor.aiState == Dying; ++frame)
        game.tick();
    ASSERT_EQ(actor.aiState, Dead);
}

} // namespace artifact_corpse_test
