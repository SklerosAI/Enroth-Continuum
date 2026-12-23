#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "MM8FortuneTestHelpers.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/RefillArtifacts.h"
#include "Engine/Random/Random.h"
#include "Engine/Tables/ItemTable.h"
#include "GUI/UI/MM8FortunesTurn.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Utility/Math/TrigLut.h"
#include "Utility/ScopedRollback.h"
#include "Utility/ScopeGuard.h"

namespace artifact_test {
using Source = std::pair<std::string, mm8::FortuneOffer>;

inline GameplayRandomState artifactInput() {
    return {RANDOM_ENGINE_SEQUENTIAL, {}, UINT32_MAX};
}

inline GameplayRandomState artifactEndpoint() {
    // Zero gold dice, drop roll0, ANY artifact roll1, available-artifact index2.
    return {RANDOM_ENGINE_SEQUENTIAL, {}, 2};
}

inline int expectedArtifact(const std::array<bool, 43> &ledger) {
    // A generated artifact never rolls again, whatever else the ledger says.
    std::vector<int> available;
    for (int ordinal = 0; ordinal < 43; ++ordinal)
        if (!ledger[ordinal] && !pParty->mm8GeneratedArtifacts[ordinal] &&
            !isPreplacedRandomArtifact(GameTitle::MM8, static_cast<ItemId>(500 + ordinal)))
            available.push_back(500 + ordinal);
    if (available.empty())
        throw Exception("Artifact input fixture requires an available native artifact");
    return available[2 % available.size()];
}

inline std::array<int, 2> prepareCorpses(EngineController &game) {
    // Declared encounter/acquisition fixture. Both deaths still use ordinary physical attack input.
    const bool fix = engine->config->gameplay.FixPersistentArtifactLoot.value();
    engine->config->gameplay.FixPersistentArtifactLoot.setValue(false);
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixPersistentArtifactLoot.setValue(fix));
    for (Actor &actor : pActors)
        actor.aiState = Removed;
    std::array<int, 2> actors;
    for (size_t source = 0; source < actors.size(); ++source) {
        const Vec3f forward(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
        Actor *actor = game.spawnMonster(pParty->pos + forward * 400, static_cast<MonsterId>(4), SPAWN_DUMMY);
        ASSERT_NE(actor, nullptr);
        actors[source] = actor->id;
        actor->hp = 1;
        actor->monsterInfo.hp = 1;
        actor->monsterInfo.ac = 0;
        actor->attributes &= ~ACTOR_HAS_ITEM;
        actor->carriedItemId = ITEM_NULL;
        for (Item &item : actor->items)
            item.Reset();
        actor->monsterInfo.goldDiceRolls = 0;
        actor->monsterInfo.goldDiceSides = 6;
        actor->monsterInfo.treasureDropChance = 100;
        actor->monsterInfo.treasureLevel = ITEM_TREASURE_LEVEL_6;
        actor->monsterInfo.treasureType = RANDOM_ITEM_ANY;
        for (int frame = 0; frame < 300 && !pActors[actors[source]].IsNotAlive(); ++frame) {
            game.pressAndReleaseKey(PlatformKey::KEY_A);
            game.tick();
        }
        for (int frame = 0; frame < 100 && pActors[actors[source]].aiState != Dead; ++frame)
            game.tick();
        ASSERT_EQ(pActors[actors[source]].aiState, Dead);
    }
    return actors;
}

inline void pointAtCorpse(EngineController &game, int actor) {
    game.goToGame();
    ASSERT_EQ(pActors.at(actor).aiState, Dead);
    game.teleportTo(engine->_currentLoadedMapId, pActors[actor].pos - Vec3f(300, 0, 0), 0);
    game.pointMouseAtActor(actor);
    const auto picked = engine->PickMouseForTargeting();
    ASSERT_EQ(picked.pid, Pid::actor(actor));
    ASSERT_LT(picked.depth, engine->config->gameplay.MouseInteractionDepth.value());
}

inline Source preview(EngineController &game, int actor, const std::array<bool, 43> &unavailable) {
    ASSERT_NO_FATAL_FAILURE(pointAtCorpse(game, actor));
    const auto ledger = pParty->mm8GeneratedArtifacts;
    const int artifact = expectedArtifact(unavailable);
    gameTimer->setPaused(true); // Isolate the input transaction from unrelated world draws.
    auto *random = application->component<EngineRandomComponent>();
    random->setType(RANDOM_ENGINE_SEQUENTIAL);
    random->restoreGameplayState(artifactInput()); // Controlled native RNG input, never a forged reward or receipt.
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(2);
    ASSERT_NE(ore_test::popup(), nullptr);
    const auto key = ore_test::popup()->mm8ReceiptKey();
    const auto receipt = pParty->mm8Fortune.offers.at(key);
    EXPECT_EQ(receipt.kind, mm8::FortuneSource::Corpse);
    EXPECT_EQ(receipt.currentOffer.rawDword(MM8ItemDword::NUMBER), artifact);
    EXPECT_EQ(random->captureGameplayState(), artifactEndpoint());
    EXPECT_EQ(pParty->mm8GeneratedArtifacts, ledger);
    EXPECT_FALSE(unavailable[artifact - 500]);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_EQ(pActors[actor].aiState, Dead);
    return {key, receipt};
}

inline Source preview(EngineController &game, int actor) {
    const auto unavailable = pParty->mm8GeneratedArtifacts;
    return preview(game, actor, unavailable);
}

inline void closePreview(EngineController &game) {
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_FALSE(monsterLootPopupOpen());
    game.goToGame();
    gameTimer->setPaused(false); // Restore the world clock explicitly paused by the transaction fixture.
}

inline std::vector<Source> sources(const Party &party) {
    std::vector<Source> result;
    for (const auto &[key, offer] : party.mm8Fortune.offers)
        if (offer.kind == mm8::FortuneSource::Corpse)
            result.emplace_back(key, offer);
    std::ranges::sort(result, {}, [](const Source &source) { return source.second.objectPid; });
    return result;
}

inline int actorFor(const Source &source) {
    const Pid pid = Pid::fromPacked(source.second.objectPid);
    if (pid.type() != OBJECT_Actor)
        throw Exception("Artifact continuation requires its native corpse owner");
    return pid.id();
}

inline void resume(EngineController &game, const Source &source, bool enabled) {
    ASSERT_NO_FATAL_FAILURE(pointAtCorpse(game, actorFor(source)));
    gameTimer->setPaused(true);
    const auto random = application->component<EngineRandomComponent>()->captureGameplayState();
    const auto ledger = pParty->mm8GeneratedArtifacts;
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(2);
    EXPECT_EQ(monsterLootPopupOpen(), enabled);
    EXPECT_EQ(pParty->mm8Fortune.offers.at(source.first), source.second);
    EXPECT_EQ(pParty->mm8GeneratedArtifacts, ledger);
    EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), random);
    if (enabled) {
        ASSERT_NE(ore_test::popup(), nullptr);
        EXPECT_EQ(ore_test::popup()->mm8ReceiptKey(), source.first);
    } else {
        gameTimer->setPaused(false);
    }
}
} // namespace artifact_test
