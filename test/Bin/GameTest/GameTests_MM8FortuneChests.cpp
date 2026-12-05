#include <cstdlib>
#include <memory>
#include <string>

#include "Testing/Game/GameTest.h"
#include "MM8ChestTestHelpers.h"

#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Snapshots/MM8ForkState.h"
#include "Engine/Snapshots/MM8LiveItems.h"

#include "Library/Environment/Interface/Environment.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Utility/Memory/Blob.h"

struct MM8FortuneChestFlag {
    std::unique_ptr<Environment> environment = Environment::createStandardEnvironment();
    std::string previous = std::getenv("ENROTH_MM8_CHEST_REROLL") ? std::getenv("ENROTH_MM8_CHEST_REROLL") : "";
    MM8FortuneChestFlag() { environment->setenv("ENROTH_MM8_CHEST_REROLL", "1"); }
    ~MM8FortuneChestFlag() { environment->setenv("ENROTH_MM8_CHEST_REROLL", previous); }
};

static void openFortuneChest(EngineController &game) {
    game.teleportTo(engine->_currentLoadedMapId, Vec3f(-19212, 4872, 640), 180);
    game.pointMouseAtFace(3391);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    ASSERT_EQ(chestWindow(), 0);
}

GAME_TEST(MM8FortuneChests, RerollKeepsAuthoredItemsAndTakeClosesEligibility) {
    MM8FortuneChestFlag flag;
    createClassProfileHero(game);
    ASSERT_TRUE(pParty->mm8Fortune.chests.contains("out01.odm:chest:0"));
    const auto receipts = pParty->mm8Fortune;
    ASSERT_NO_FATAL_FAILURE(openFortuneChest(game));
    ASSERT_TRUE(Chest::canReroll(0));
    const ItemId powerStone = static_cast<ItemId>(618);
    const auto authored = vChests[0].inventory.find(powerStone);
    ASSERT_TRUE(authored);
    const int fixedIndex = authored.index();
    const auto fixedPosition = authored.geometry();
    const auto fixed = captureMM8WorldItem(*authored, mm8::liveInventoryContext());
    const auto gold = pParty->GetGold();
    for (int i = 0; i < 3; ++i) {
        game.pressGuiButton("Chest_Reroll");
        game.tick();
        ASSERT_TRUE(Chest::canReroll(0));
        ASSERT_TRUE(vChests[0].inventory.entry(fixedIndex));
        EXPECT_EQ(vChests[0].inventory.entry(fixedIndex).geometry(), fixedPosition);
        EXPECT_EQ(captureMM8WorldItem(*vChests[0].inventory.entry(fixedIndex), mm8::liveInventoryContext()), fixed);
        EXPECT_EQ(pParty->GetGold(), gold);
        EXPECT_EQ(pParty->mm8Fortune, receipts);
    }
    clickChestCell(game, 0, fixedPosition.topLeft());
    EXPECT_EQ(pParty->pPickedItem.itemId, powerStone);
    EXPECT_FALSE(Chest::canReroll(0));
    EXPECT_FALSE(pParty->mm8Fortune.chests.contains("out01.odm:chest:0"));
}

GAME_TEST(MM8FortuneChests, OccupiedCursorAndDisabledSessionRefuseWithoutConsumingRng) {
    MM8FortuneChestFlag flag;
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(openFortuneChest(game));
    ASSERT_TRUE(Chest::canReroll(0));
    // Declared occupied-cursor fixture. The authored chest item stays in its actual source.
    pParty->setHoldingItem(*vChests[0].inventory.find(static_cast<ItemId>(618)));
    auto *random = application->component<EngineRandomComponent>();
    const auto rng = random->captureGameplayState();
    const auto receipts = pParty->mm8Fortune;
    game.pressGuiButton("Chest_Reroll");
    game.tick();
    EXPECT_EQ(random->captureGameplayState(), rng);
    EXPECT_EQ(pParty->mm8Fortune, receipts);
    pParty->takeHoldingItem(); // Remove only the declared cursor fixture.
    engine->config->gameplay.MM8OtherLootRerollInGame.setValue(false);
    EXPECT_FALSE(Chest::canReroll(0));
    EXPECT_FALSE(Chest::reroll(0));
    EXPECT_EQ(random->captureGameplayState(), rng);
    EXPECT_EQ(pParty->mm8Fortune, receipts);
    engine->config->gameplay.MM8OtherLootRerollInGame.setValue(true);
    EXPECT_TRUE(Chest::canReroll(0));
}

GAME_TEST(MM8FortuneChests, ForkCapturePreservesOpenEligibilityAndRestoresInertWithModOff) {
    MM8FortuneChestFlag flag;
    createClassProfileHero(game);
    const auto context = makeMM8NativeForkContext();
    const auto source = captureMM8ForkState(*pParty, context);
    ASSERT_FALSE(source.fortune.chests.empty());
    Blob bytes;
    encodeMM8ForkState(source, GameTitle::MM8, &bytes);
    MM8ForkState restored;
    decodeMM8ForkState(bytes, GameTitle::MM8, &restored);
    pParty->mm8Fortune = {};
    applyMM8ForkState(restored, context, pParty);
    EXPECT_EQ(pParty->mm8Fortune, source.fortune);
    engine->config->gameplay.MM8OtherLootRerollInGame.setValue(false);
    EXPECT_FALSE(Chest::canReroll(0));
    engine->config->gameplay.MM8OtherLootRerollInGame.setValue(true);
    EXPECT_TRUE(Chest::canReroll(0));
}
