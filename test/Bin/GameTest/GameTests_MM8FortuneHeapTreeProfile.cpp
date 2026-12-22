#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8EnvironmentTestHelpers.h"
#include "MM8MissileDataTestHelpers.h"
#include "MM8ProfileTestHelpers.h"

#include "Engine/Engine.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/MM8/MM8FortuneState.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "Engine/Tables/MapTable.h"
#include "GUI/UI/MM8FortunesTurn.h"
#include "GUI/UI/UIMonsterLoot.h"
#include "GUI/UI/UIStatusBar.h"

#include "Utility/Exception.h"

namespace md = missile_data_test;

static constexpr ItemId topaz = static_cast<ItemId>(182);
static constexpr char enableOtherLoot[] = "Enable Fortune's Turn other loot to claim this pending reward.";

static void beginHeapTreeProcess() {
    // Both Fortune's Turn switches on and no damage from the monsters left standing. An MM8 save or load refuses a
    // world without its actors, so they stay loaded.
    engine->config->debug.NoActors.setValue(false);
    engine->config->debug.NoDamage.setValue(true);
    engine->config->gameplay.MM8MonsterLootRerollInGame.setValue(true);
    engine->config->gameplay.MM8OtherLootRerollInGame.setValue(true);
}

static int standAtTree(EngineController &game) {
    // Stands where the Temple of the Sun's exit arrives in Murmurwoods, sends the monsters away and returns the tree
    // that trades a Topaz.
    game.teleportTo(pMapTable->GetMapInfo("out07.odm"), Vec3f(-9754, -10226, 1890), 0);
    for (Actor &actor : pActors)
        actor.aiState = Removed;
    const auto found = std::ranges::find(pLevelDecorations, 455, &LevelDecoration::uEventID);
    if (found == pLevelDecorations.end())
        throw Exception("Murmurwoods has no Topaz tree");
    return found - pLevelDecorations.begin();
}

static std::optional<int> heapEvent() {
    // The global event the Ravenshore trash heap runs on its next click, while Ravenshore is loaded.
    if (engine->_currentLoadedMapId != pMapTable->GetMapInfo("out02.odm") || uCurrentlyLoadedLevelType != LEVEL_OUTDOOR ||
        pLevelDecorations.size() <= md::trashIndex)
        return std::nullopt;
    return md::trashEvent();
}

static std::string heapStatus() {
    // The status bar while Ravenshore is loaded, so the tree's own text can't stand in for the heap's.
    return engine->_currentLoadedMapId == pMapTable->GetMapInfo("out02.odm") ? engine->_statusBar->get() : std::string();
}

static std::string popupKey() {
    GUIWindow_MonsterLoot *popup = ore_test::popup();
    return popup ? popup->mm8ReceiptKey() : std::string();
}

static std::vector<std::string> pendingKeys(const Party &party) {
    std::vector<std::string> result;
    for (const auto &[key, offer] : party.mm8Fortune.offers)
        if (!offer.consumed)
            result.push_back(key);
    return result;
}

static int savedHeapEvent(const MM8StagedSession &session) {
    // The heap's event in a save made in Ravenshore, read with the live map's decoration layout.
    if (!session.outdoorDelta())
        throw Exception("Heap proof expects a save made in Ravenshore");
    return decorationGlobalEvent(session.outdoorDelta()->eventVariables.decorVars[pLevelDecorations[md::trashIndex].eventVarId]);
}

GAME_TEST(MM8FortuneHeapTreeProfile, DISABLED_WriteProfile) {
    // A Topaz trade at the Murmurwoods tree and a Ravenshore trash heap offer left pending must both reach an ordinary
    // Save menu save, with the emptied heap in Ravenshore's saved map.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_TRUE(mm8::mods::monsterLootRerollEnabled(GameTitle::MM8));
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    beginHeapTreeProcess();
    const int tree = standAtTree(game);
    ASSERT_NO_FATAL_FAILURE(ore_test::supplyHeldOre(game, std::to_underlying(topaz)));
    auto keys = tapes.custom(popupKey);
    auto pending = tapes.custom([] { return pendingKeys(*pParty); });
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto topazes = tapes.custom([] { return ore_test::countItem(*pParty, topaz); });
    auto heap = tapes.custom(heapEvent);
    test.startTaping();
    game.tick(); // Record the initial state.
    ASSERT_NO_FATAL_FAILURE(clickDecoration(game, tree));
    ASSERT_NE(ore_test::popup(), nullptr);
    game.pressGuiButton("MonsterLoot_Close");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(md::trashMap(game));
    ASSERT_NO_FATAL_FAILURE(md::clickTrash(game));
    ASSERT_NE(ore_test::popup(), nullptr);
    game.pressGuiButton("MonsterLoot_Close");
    game.tick();
    test.stopTaping();
    ASSERT_EQ(keys.size(), 5); // None, the trade, none, the heap's offer, none.
    EXPECT_EQ(pending, tape(std::vector<std::string>(), std::vector{keys[1]}, std::vector{keys[3], keys[1]})); // Ravenshore's key sorts first.
    EXPECT_EQ(held, tape(topaz, ITEM_NULL));
    EXPECT_EQ(topazes, tape(1, 0));
    EXPECT_EQ(heap, tape<std::optional<int>>(std::nullopt, 282, 284));
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
    const auto saved = fortune_test::saved("save000.mm8");
    EXPECT_EQ(pendingKeys(saved->party()), (std::vector{keys[3], keys[1]}));
    EXPECT_EQ(ore_test::countItem(saved->party(), topaz), 0);
    EXPECT_EQ(savedHeapEvent(*saved), 284);
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8FortuneHeapTreeProfile, DISABLED_VerifyDisabledProfile) {
    // Without the Fortune's Turn launch flag a fresh process keeps both pending offers but claims neither. The emptied
    // heap and the tree should only ask for the switch, the tree should leave a second Topaz in hand, and no save
    // should change.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(mm8::mods::monsterLootRerollEnabled(GameTitle::MM8));
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto saved = fortune_test::saved("save000.mm8");
    beginHeapTreeProcess();
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "save000.mm8", *saved));
    ASSERT_NO_FATAL_FAILURE(md::trashMap(game));
    auto keys = tapes.custom(popupKey);
    auto offers = tapes.custom([] { return pParty->mm8Fortune.offers; });
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto topazes = tapes.custom([] { return ore_test::countItem(*pParty, topaz); });
    auto heap = tapes.custom(heapEvent);
    auto heapText = tapes.custom(heapStatus);
    auto status = tapes.statusBar();
    test.startTaping();
    game.tick(); // Record the initial state.
    ASSERT_NO_FATAL_FAILURE(md::clickTrash(game));
    const int tree = standAtTree(game);
    ASSERT_NO_FATAL_FAILURE(ore_test::supplyHeldOre(game, std::to_underlying(topaz))); // A second Topaz, which a repeated trade would take.
    ASSERT_NO_FATAL_FAILURE(clickDecoration(game, tree));
    test.stopTaping();
    EXPECT_EQ(keys, tape(std::string()));
    EXPECT_EQ(offers, tape(saved->party().mm8Fortune.offers));
    EXPECT_EQ(held, tape(ITEM_NULL, topaz));
    EXPECT_EQ(topazes, tape(0, 1));
    EXPECT_EQ(heap, tape<std::optional<int>>(284, std::nullopt));
    EXPECT_CONTAINS(heapText, enableOtherLoot);
    EXPECT_EQ(status.back(), enableOtherLoot);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8FortuneHeapTreeProfile, DISABLED_ContinueProfile) {
    // With the launch flag back, a fresh process reopens both saved offers without running either source again. Take
    // hands each item over once, and the claimed state quicksaves on the same timeline.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_TRUE(mm8::mods::monsterLootRerollEnabled(GameTitle::MM8));
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto saved = fortune_test::saved("save000.mm8");
    const auto savedPending = pendingKeys(saved->party());
    ASSERT_EQ(savedPending.size(), 2u); // The heap's offer, then the tree's.
    beginHeapTreeProcess();
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "save000.mm8", *saved));
    ASSERT_NO_FATAL_FAILURE(md::trashMap(game));
    auto keys = tapes.custom(popupKey);
    auto shown = tapes.custom([] {
        GUIWindow_MonsterLoot *popup = ore_test::popup();
        return popup ? std::optional(popup->offer().item.itemId) : std::nullopt;
    });
    auto pending = tapes.custom([] { return pendingKeys(*pParty); });
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto topazes = tapes.custom([] { return ore_test::countItem(*pParty, topaz); });
    auto heap = tapes.custom(heapEvent);
    test.startTaping();
    game.tick(); // Record the initial state.
    ASSERT_NO_FATAL_FAILURE(md::clickTrash(game));
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(ore_test::stashHeld(game));
    const int tree = standAtTree(game);
    ASSERT_NO_FATAL_FAILURE(clickDecoration(game, tree));
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(ore_test::stashHeld(game));
    test.stopTaping();
    EXPECT_EQ(keys, tape(std::string(), savedPending[0], std::string(), savedPending[1], std::string()));
    ASSERT_EQ(shown.size(), 5);
    EXPECT_EQ(held, tape(ITEM_NULL, *shown[1], ITEM_NULL, *shown[3], ITEM_NULL));
    EXPECT_EQ(pending, tape(savedPending, std::vector{savedPending[1]}, std::vector<std::string>()));
    EXPECT_EQ(topazes, tape(0));
    EXPECT_EQ(heap, tape<std::optional<int>>(284, std::nullopt));
    ASSERT_NO_FATAL_FAILURE(fortune_test::quicksave(game));
    const auto quick = fortune_test::saved("quicksave0.mm8");
    EXPECT_TRUE(pendingKeys(quick->party()).empty());
    EXPECT_EQ(ore_test::ownedItems(quick->party()), ore_test::ownedItems(*pParty));
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
}

GAME_TEST(MM8FortuneHeapTreeProfile, DISABLED_VerifyRetainedProfile) {
    // Another fresh process loads the quicksave and finds both items kept and nothing pending. The emptied heap gives
    // nothing more, and no save changes.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_TRUE(mm8::mods::monsterLootRerollEnabled(GameTitle::MM8));
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto quickBytes = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    const auto quick = fortune_test::saved("quicksave0.mm8");
    ASSERT_TRUE(pendingKeys(quick->party()).empty());
    beginHeapTreeProcess();
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "quicksave0.mm8", *quick));
    ASSERT_NO_FATAL_FAILURE(md::trashMap(game));
    auto keys = tapes.custom(popupKey);
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto owned = tapes.custom([] { return ore_test::ownedItems(*pParty); });
    auto heap = tapes.custom(heapEvent);
    test.startTaping();
    game.tick(); // Record the initial state.
    ASSERT_NO_FATAL_FAILURE(md::clickTrash(game));
    test.stopTaping();
    EXPECT_EQ(keys, tape(std::string()));
    EXPECT_EQ(held, tape(ITEM_NULL));
    EXPECT_EQ(owned, tape(ore_test::ownedItems(quick->party())));
    EXPECT_EQ(heap, tape<std::optional<int>>(284));
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quickBytes.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}
