#pragma once

#include <gtest/gtest.h>

#include <algorithm>

#include "Engine/Components/Control/EngineController.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Random/Random.h"

#include "Utility/ScopedRollback.h"

namespace artifact_corpse_test {

class DeathLootRandom final : public RandomEngine {
 public:
    explicit DeathLootRandom(const Actor &target) : _target(target) {}

    virtual float randomFloat() override { return 0.5f; }
    virtual int random(int hi) override { return peek(hi); }
    virtual int peek(int hi) const override { return _target.aiState == Dying ? 0 : hi - 1; }
    virtual void seed(int) override {}

 private:
    const Actor &_target;
};

inline void killForFirstLootRoll(EngineController &game, int id) {
    // The highest hit roll lands the attack. The first draw in each treasure range picks the first available artifact.
    Actor &actor = pActors.at(id);
    DeathLootRandom random(actor);
    ScopedRollback<RandomEngine *> rng(&grng, &random);
    for (int frame = 0; frame < 300 && actor.CanAct(); ++frame) {
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
    }
    for (int frame = 0; frame < 100 && actor.aiState == Dying; ++frame)
        game.tick();
    ASSERT_EQ(actor.aiState, Dead);
}

inline int corpseWithLoot(ItemId item) {
    const auto found = std::ranges::find_if(pActors, [item](const Actor &actor) {
        return actor.aiState == Dead && actor.items[2].itemId == item;
    });
    return found == pActors.end() ? -1 : found->id;
}

} // namespace artifact_corpse_test
