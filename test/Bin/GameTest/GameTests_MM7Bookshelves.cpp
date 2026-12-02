#include <array>
#include <initializer_list>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/Party.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Library/FileSystem/Interface/FileSystem.h"
#include "Engine/Timer.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIMonsterLoot.h"

#include "BookshelfForTest.h"

using bookshelf_test::pointAtBookshelf;
using bookshelf_test::ScopedBookshelfRng;

// These are the authored D07 event196 book edges, not a title-wide spellbook generator.
static constexpr std::array<ItemId, 6> shelfBooks = {
    static_cast<ItemId>(401), static_cast<ItemId>(412), static_cast<ItemId>(414),
    static_cast<ItemId>(479), static_cast<ItemId>(467), ITEM_NULL
};

static void openThunderfist(EngineController &game) {
    game.startNewGame();
    engine->config->debug.NoActors.setValue(true);
    engine->config->debug.NoDamage.setValue(true);
    game.teleportTo(MAP_THUNDERFIST_MOUNTAIN, Vec3f(), 0);
    ASSERT_EQ(engine->_currentLoadedMapId, MAP_THUNDERFIST_MOUNTAIN);
    ASSERT_TRUE(pointAtBookshelf(game, 196));
}

static ItemId offeredBook() {
    for (GUIWindow *window : lWindowList)
        if (auto *popup = dynamic_cast<GUIWindow_MonsterLoot *>(window))
            return popup->offer().item.itemId;
    return ITEM_NULL;
}

static void clickShelf(EngineController &game, std::initializer_list<int> choices) {
    ScopedBookshelfRng rng(choices);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(2);
    EXPECT_TRUE(rng.consumed());
}

GAME_TEST(MM7Bookshelves, NativeBookEdgesRerollWithoutRepeatingExhaustionAndPersistClaim) {
    if (!mm7::mods::monsterLootRerollEnabled(engine->gameTitle()))
        GTEST_SKIP() << "Set ENROTH_MM7_MONSTER_LOOT_REROLL=1";
    openThunderfist(game);
    engine->config->gameplay.OtherLootRerollInGame.setValue(true);
    engine->config->gameplay.MonsterLootRerollInGame.setValue(false);
    ASSERT_EQ(engine->_persistentVariables.mapVars[49], 0);
    auto exhaustion = tapes.custom([] { return int(engine->_persistentVariables.mapVars[49]); });
    auto generatedBefore = pParty->isArtifactGenerated;
    test.startTaping();
    game.tick();

    // Outer edge3 enters the native six-book lottery; edge0 selects401; tail0 exhausts once.
    clickShelf(game, {3, 0, 0});
    ASSERT_TRUE(monsterLootPopupOpen());
    EXPECT_EQ(offeredBook(), shelfBooks[0]);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_TRUE(gameTimer->isPaused());
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick();
    ASSERT_TRUE(monsterLootPopupOpen());
    for (int slot = 0; slot < 5; ++slot)
        EXPECT_FALSE(ufs->exists(fmt::format("saves/quicksave{}.mm7", slot)));
    for (int edge = 0; edge < 6; ++edge) {
        SCOPED_TRACE(edge);
        ScopedBookshelfRng rng({edge});
        game.pressGuiButton("MonsterLoot_Reroll");
        game.tick();
        EXPECT_TRUE(rng.consumed());
        EXPECT_EQ(offeredBook(), shelfBooks[edge]);
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        EXPECT_EQ(engine->_persistentVariables.mapVars[49], 1);
        EXPECT_EQ(pParty->isArtifactGenerated, generatedBefore);
    }
    // The empty edge remains a real result; choose a book again and claim exactly once.
    {
        ScopedBookshelfRng rng({4});
        game.pressGuiButton("MonsterLoot_Reroll");
        game.tick();
        EXPECT_TRUE(rng.consumed());
    }
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_EQ(pParty->pPickedItem.itemId, shelfBooks[4]);
    EXPECT_TRUE(pParty->pPickedItem.IsIdentified());
    EXPECT_EQ(exhaustion, tape(0, 1));
    test.stopTaping();

    const Blob saved = game.saveGame();
    game.loadGame(saved);
    EXPECT_EQ(pParty->pPickedItem.itemId, shelfBooks[4]);
    EXPECT_EQ(engine->_persistentVariables.mapVars[49], 1);
    EXPECT_FALSE(monsterLootPopupOpen());
    pParty->takeHoldingItem();
    ASSERT_TRUE(pointAtBookshelf(game, 196));
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(2);
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
}

GAME_TEST(MM7Bookshelves, NativeScrollAndOuterEmptyBranchesKeepTheirOwnBehavior) {
    if (!mm7::mods::monsterLootRerollEnabled(engine->gameTitle()))
        GTEST_SKIP() << "Set ENROTH_MM7_MONSTER_LOOT_REROLL=1";
    openThunderfist(game);
    engine->config->gameplay.OtherLootRerollInGame.setValue(true);
    clickShelf(game, {0, 0}); // Existing GiveItem scroll capture, then native exhaustion.
    ASSERT_TRUE(monsterLootPopupOpen());
    EXPECT_TRUE(Item(offeredBook()).isSpellScroll());
    EXPECT_EQ(engine->_persistentVariables.mapVars[49], 1);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);

    // Reset the fixture's native shelf counter to independently select each authored outer empty path.
    for (int edge : {4, 5}) {
        SCOPED_TRACE(edge);
        engine->_persistentVariables.mapVars[49] = 0;
        ASSERT_TRUE(pointAtBookshelf(game, 196));
        clickShelf(game, {edge});
        EXPECT_FALSE(monsterLootPopupOpen());
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        EXPECT_EQ(engine->_persistentVariables.mapVars[49], edge == 4 ? 1 : 0);
    }
}

GAME_TEST(MM7Bookshelves, EscapeDeclinesBookWithoutUndoingNativeExhaustion) {
    if (!mm7::mods::monsterLootRerollEnabled(engine->gameTitle()))
        GTEST_SKIP() << "Set ENROTH_MM7_MONSTER_LOOT_REROLL=1";
    openThunderfist(game);
    engine->config->gameplay.OtherLootRerollInGame.setValue(true);
    const bool pausedBefore = gameTimer->isPaused();
    clickShelf(game, {3, 4, 0});
    ASSERT_TRUE(monsterLootPopupOpen());
    EXPECT_EQ(offeredBook(), shelfBooks[4]);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_EQ(engine->_persistentVariables.mapVars[49], 1);
    EXPECT_EQ(gameTimer->isPaused(), pausedBefore);
}

GAME_TEST(MM7Bookshelves, DiceOffLeavesNativeFixedBookGrantImmediate) {
    if (!mm7::mods::monsterLootRerollEnabled(engine->gameTitle()))
        GTEST_SKIP() << "Set ENROTH_MM7_MONSTER_LOOT_REROLL=1";
    openThunderfist(game);
    engine->config->gameplay.OtherLootRerollInGame.setValue(false);
    clickShelf(game, {3, 2, 0});
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_EQ(pParty->pPickedItem.itemId, shelfBooks[2]);
    EXPECT_TRUE(pParty->pPickedItem.IsIdentified());
    EXPECT_EQ(engine->_persistentVariables.mapVars[49], 1);
}

GAME_TEST(MM7Bookshelves, LaunchDisabledLeavesNativeFixedBookGrantImmediate) {
    if (mm7::mods::monsterLootRerollEnabled(engine->gameTitle()))
        GTEST_SKIP() << "Run without ENROTH_MM7_MONSTER_LOOT_REROLL";
    openThunderfist(game);
    engine->config->gameplay.OtherLootRerollInGame.setValue(true);
    clickShelf(game, {3, 2, 0});
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_EQ(pParty->pPickedItem.itemId, shelfBooks[2]);
    EXPECT_EQ(engine->_persistentVariables.mapVars[49], 1);
}

GAME_TEST(MM7Bookshelves, TakeWithFullInventoriesPreservesHeldItemOnGround) {
    // A shelf claim must use native cursor relocation, even when every backpack is full.
    if (!mm7::mods::monsterLootRerollEnabled(engine->gameTitle()))
        GTEST_SKIP() << "Set ENROTH_MM7_MONSTER_LOOT_REROLL=1";
    openThunderfist(game);
    engine->config->gameplay.OtherLootRerollInGame.setValue(true);
    Item ring;
    for (ItemId id : pItemTable->items.indices()) {
        if (pItemTable->items[id].type == ITEM_TYPE_RING) {
            ring.itemId = id;
            break;
        }
    }
    ASSERT_NE(ring.itemId, ITEM_NULL);
    for (Character &character : pParty->pCharacters)
        while (character.inventory.tryAdd(ring)) {}
    pParty->setHoldingItem(ring);
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto ground = tapes.custom([id = ring.itemId] {
        int count = 0;
        for (const SpriteObject &sprite : pSpriteObjects)
            if (sprite.uObjectDescID && sprite.containing_item.itemId == id)
                ++count;
        return count;
    });
    test.startTaping();
    clickShelf(game, {3, 1, 0});
    ASSERT_TRUE(monsterLootPopupOpen());
    EXPECT_EQ(held, tape(ring.itemId));
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    EXPECT_EQ(held, tape(ring.itemId, shelfBooks[1]));
    EXPECT_EQ(ground.delta(), 1);
    EXPECT_FALSE(monsterLootPopupOpen());
}
