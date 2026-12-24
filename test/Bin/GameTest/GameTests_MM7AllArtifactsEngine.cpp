#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <memory>
#include <numbers>
#include <optional>
#include <ranges>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "ArtifactCorpseTestHelpers.h"
#include "ArtifactMinimapTestHelpers.h"
#include "MM8DungeonFaceTestHelpers.h"

#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/Interaction.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Localization.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Objects/ItemEnumFunctions.h"
#include "Engine/Objects/MonsterEnumFunctions.h"
#include "Engine/Objects/RefillArtifacts.h"
#include "Engine/Party.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/EntitySnapshots.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/ChestTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Timer.h"

#include "GUI/GUIWindow.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIFont.h"
#include "GUI/UI/UIChest.h"
#include "GUI/UI/UIMonsterLoot.h"
#include "GUI/UI/UIStatusBar.h"
#include "GUI/UI/Houses/TownHall.h"

#include "Utility/Exception.h"
#include "Utility/Math/TrigLut.h"
#include "Utility/ScopeGuard.h"
#include "Utility/ScopedRollback.h"

namespace {

bool allArtifactsEnabled() {
    return mm7::mods::allArtifactsStorageEnabled(engine->gameTitle());
}

Actor *deadGoblin() {
    const auto found = std::ranges::find_if(pActors, [](const Actor &actor) { return actor.aiState == Dead && actor.monsterInfo.id == MONSTER_GOBLIN_A; });
    return found == pActors.end() ? nullptr : &*found;
}

class ScopedEnv {
 public:
    // Sets a launch switch the way Atlas does, and puts it back when the test is done with it.
    ScopedEnv(const char *name, const char *value) : _name(name) {
        if (const char *original = std::getenv(name))
            _original = original;
        ::setenv(name, value, 1);
    }

    ~ScopedEnv() {
        if (_original)
            ::setenv(_name.c_str(), _original->c_str(), 1);
        else
            ::unsetenv(_name.c_str());
    }

 private:
    std::string _name;
    std::optional<std::string> _original;
};

void stashArtifactMarker(int chestId) {
    // Declared fixture: the chest holds one level 7 marker and rolls it, which gives an artifact on a map of treasure
    // level 3 and up.
    Chest &chest = vChests[chestId];
    chest.inventory = ChestInventory(chestTable[chest.chestTypeId].size);
    chest.inventory.stash(Item(ITEM_RANDOM_LEVEL_7));
    GenerateItemsInChest();
}

int chestNearestTheParty() {
    int result = -1;
    float distance = std::numeric_limits<float>::max();
    for (int i = 0; i < static_cast<int>(vChests.size()); ++i) {
        if (vChests[i].position && (*vChests[i].position - pParty->pos).length() < distance) {
            distance = (*vChests[i].position - pParty->pos).length();
            result = i;
        }
    }
    return result;
}

void faceActorFrom(EngineController &game, int actorId, Vec3f offset) {
    // Stands the party at the offset from the actor and turns its eye toward the actor's center.
    game.teleportTo(engine->_currentLoadedMapId, pActors[actorId].pos + offset, 0);
    const Vec3f delta = pActors[actorId].pos + Vec3f(0, 0, pActors[actorId].height / 2.0f) - pParty->pos - Vec3f(0, 0, pParty->eyeLevel);
    const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
    const int pitch = std::clamp<int>(std::lround(std::atan2(delta.z, delta.xy().length()) * 180 / std::numbers::pi), -40, 40);
    game.teleportTo(engine->_currentLoadedMapId, pParty->pos, yaw, pitch);
}

std::vector<ItemId> chestArtifacts(int chestId) {
    // Every artifact in the chest, sorted.
    std::vector<ItemId> result;
    for (InventoryConstEntry entry : vChests[chestId].inventory.entries())
        if (isSpawnableArtifact(entry->itemId))
            result.push_back(entry->itemId);
    std::ranges::sort(result);
    return result;
}

int groundItem(ItemId itemId) {
    // Index of the first item of the kind lying on the ground, -1 for none.
    for (int i = 0; i < static_cast<int>(pSpriteObjects.size()); ++i)
        if (pSpriteObjects[i].uObjectDescID && !(pSpriteObjects[i].uAttributes & SPRITE_MISSILE) && pSpriteObjects[i].containing_item.itemId == itemId)
            return i;
    return -1;
}

void pickUpGroundItem(EngineController &game, int sprite) {
    // Steps up to an item on the ground, looks at it and clicks it.
    const MapId map = engine->_currentLoadedMapId;
    const Vec3f item = pSpriteObjects[sprite].vPosition;
    for (int distance : {200, 120, 300}) {
        for (int heading = 0; heading < 360; heading += 45) {
            Vec3f stand = item + Vec3f::fromPolar(distance, heading * 512 / 90, 0);
            int sector = 0;
            int face = -1;
            const float floor = GetIndoorFloorZ(stand + Vec3f(0, 0, pParty->radius), &sector, &face);
            if (face < 0 || floor <= -29000 || Check_LOS_Obscurred_Indoors(item, Vec3f(stand.x, stand.y, floor + pParty->eyeLevel)))
                continue;
            stand.z = floor + 1;
            const Vec3f aim = item - stand - Vec3f(0, 0, pParty->eyeLevel);
            const int pitch = std::lround(std::atan2(aim.z, aim.xy().length()) * 180 / std::numbers::pi);
            pParty->velocity = {};
            game.teleportTo(map, stand, (heading + 180) % 360, pitch);
            try {
                game.pointMouseAtSprite(sprite);
            } catch (const Exception &) {
                continue; // The item is out of view from here.
            }
            game.pressAndReleaseButton(BUTTON_LEFT);
            game.tick();
            return;
        }
    }
    throw Exception("No spot near ground item {} lets the party pick it up", sprite);
}

void prepareCavesDragon() {
    // Declared fixture: the party already cleared the Dragon Caves' random dragons, and the cave's own red dragon fights
    // on the ground, in place and one hit from death.
    for (Actor &actor : pActors | std::views::drop(1))
        actor.aiState = Removed;
    Actor &dragon = pActors[0];
    dragon.hp = 1;
    dragon.monsterInfo.hp = 1;
    dragon.monsterInfo.ac = 0;
    dragon.monsterInfo.flying = false;
    dragon.monsterInfo.movementType = MONSTER_MOVEMENT_TYPE_STATIONARY;
    dragon.attributes |= ACTOR_HOSTILE;
    dragon.velocity = {};
}

std::optional<Pointi> pointAtCavesDragonInView(EngineController &game) {
    // Points the mouse at the first spot of the viewport that picks the Dragon Caves' red dragon, and returns that spot.
    auto viewport = std::ranges::find(pPrimaryWindow->vButtons, "Game_Viewport", &GUIButton::id);
    if (viewport == pPrimaryWindow->vButtons.end())
        return std::nullopt;
    const Recti bounds = (*viewport)->rect;
    const float reach = engine->config->gameplay.MouseInteractionDepth.value();
    for (int y = bounds.y; y < bounds.y + bounds.h; y += 10) {
        for (int x = bounds.x; x < bounds.x + bounds.w; x += 10) {
            if (engine->PickMouse(reach, x, y, &vis_anything_filter, &vis_face_filter).pid != Pid::actor(0))
                continue;
            game.moveMouse(Pointi(x, y));
            game.tick();
            if (engine->PickMouseForInteraction().pid == Pid::actor(0))
                return Pointi(x, y);
        }
    }
    return std::nullopt;
}

std::optional<Pointi> pointAtCavesDragon(EngineController &game) {
    // Stands next to the Dragon Caves' red dragon and points the mouse at it, and returns where the mouse points.
    const Actor &dragon = pActors[0];
    for (auto [direction, yaw] : {std::pair(Vec3f(0, -1, 0), 90), std::pair(Vec3f(-1, 0, 0), 0),
                                 std::pair(Vec3f(0, 1, 0), 270), std::pair(Vec3f(1, 0, 0), 180)}) {
        for (float distance : {250.0f, 350.0f}) {
            Vec3f stand = dragon.pos + distance * direction;
            int sector = 0;
            int floor = -1;
            const float floorZ = GetIndoorFloorZ(stand + Vec3f(0, 0, pParty->radius), &sector, &floor);
            if (floor == -1 || floorZ <= -29000)
                continue;
            stand.z = floorZ + 1;
            for (int pitch : {0, -20, 20}) {
                game.teleportTo(MAP_DRAGON_CAVES, stand, yaw, pitch);
                if (std::optional<Pointi> point = pointAtCavesDragonInView(game))
                    return point;
            }
        }
    }
    return std::nullopt;
}

}  // namespace

GAME_TEST(MM7AllArtifactsEngine, DisabledModeLeavesCollectionStateUntouched) {
    if (allArtifactsEnabled())
        GTEST_SKIP() << "Run without ENROTH_MM7_ALL_ARTIFACTS_STORAGE";
    game.startNewGame();

    constexpr ItemId target = ITEM_ARTIFACT_PUCK;
    pParty->setHoldingItem(Item(target));
    EXPECT_FALSE(pParty->artifactCollectionInitialized);
    EXPECT_FALSE(pParty->isArtifactCollected[target]);
    pParty->takeHoldingItem();
}

GAME_TEST(MM7MonsterLootReroll, ClickedRandomScriptItemUsesSamePopup) {
    if (!mm7::mods::monsterLootRerollEnabled(engine->gameTitle()))
        GTEST_SKIP() << "Set ENROTH_MM7_MONSTER_LOOT_REROLL=1";
    game.startNewGame();
    engine->config->gameplay.OtherLootRerollInGame.setValue(true);
    ASSERT_FALSE(pLevelDecorations.empty());
    constexpr int eventId = 32000;
    pLevelDecorations[0].uEventID = eventId;
    EvtInstruction give(EVENT_GiveItem);
    give.step = 0;
    give.data.give_item_descr = {ITEM_TREASURE_LEVEL_2, RANDOM_ITEM_ANY, ITEM_NULL};
    engine->_localEventMap.add(eventId, give);
    EvtInstruction exit(EVENT_Exit);
    exit.step = 1;
    engine->_localEventMap.add(eventId, exit);
    pParty->takeHoldingItem();
    auto generatedBefore = pParty->isArtifactGenerated;

    DecorationInteraction(0, Pid::decoration(0));
    ASSERT_TRUE(monsterLootPopupOpen());
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_TRUE(gameTimer->isPaused());
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    DecorationInteraction(0, Pid::decoration(0));
    ASSERT_TRUE(monsterLootPopupOpen());
    game.pressGuiButton("MonsterLoot_Reroll");
    game.tick();
    EXPECT_EQ(pParty->isArtifactGenerated, generatedBefore);
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_NE(pParty->pPickedItem.itemId, ITEM_NULL);
    pParty->takeHoldingItem();

    give.data.give_item_descr.item_id = ITEM_CRUDE_LONGSWORD;
    constexpr int fixedEventId = eventId + 1;
    pLevelDecorations[0].uEventID = fixedEventId;
    engine->_localEventMap.add(fixedEventId, give);
    engine->_localEventMap.add(fixedEventId, exit);
    DecorationInteraction(0, Pid::decoration(0));
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_CRUDE_LONGSWORD);
    pParty->takeHoldingItem();

    engine->config->gameplay.OtherLootRerollInGame.setValue(false);
    pLevelDecorations[0].uEventID = eventId;
    DecorationInteraction(0, Pid::decoration(0));
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_NE(pParty->pPickedItem.itemId, ITEM_NULL);
    pParty->takeHoldingItem();
}

GAME_TEST(MM7MonsterLootReroll, ClosingOneClickedRewardKeepsTheNext) {
    // Closing the first of two clicked random rewards with Escape threw the second one away.
    if (!mm7::mods::monsterLootRerollEnabled(engine->gameTitle()))
        GTEST_SKIP() << "Set ENROTH_MM7_MONSTER_LOOT_REROLL=1";
    game.startNewGame();
    engine->config->gameplay.OtherLootRerollInGame.setValue(true);
    ASSERT_FALSE(pLevelDecorations.empty());
    constexpr int eventId = 32000;
    pLevelDecorations[0].uEventID = eventId;
    for (int step : {0, 1}) {
        EvtInstruction give(EVENT_GiveItem);
        give.step = step;
        give.data.give_item_descr = {ITEM_TREASURE_LEVEL_2, RANDOM_ITEM_ANY, ITEM_NULL};
        engine->_localEventMap.add(eventId, give);
    }
    EvtInstruction exit(EVENT_Exit);
    exit.step = 2;
    engine->_localEventMap.add(eventId, exit);
    pParty->takeHoldingItem();
    DecorationInteraction(0, Pid::decoration(0));
    ASSERT_TRUE(monsterLootPopupOpen());
    auto popupTape = tapes.custom([] { return monsterLootPopupOpen(); });
    auto holdingTape = tapes.custom([] { return pParty->pPickedItem.itemId != ITEM_NULL; });
    test.startTaping();

    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();

    EXPECT_EQ(popupTape, tape(true, false));
    EXPECT_EQ(holdingTape, tape(false, true));
    pParty->takeHoldingItem();
}

GAME_TEST(MM7ChestReroll, KeepsAuthoredChestAndStopsAfterClaim) {
    if (!mm7::mods::chestRerollEnabled(engine->gameTitle()))
        GTEST_SKIP() << "Set ENROTH_MM7_CHEST_REROLL=1";
    game.startNewGame();
    // Monster rerolls can be off while chest and other loot rerolls remain on.
    engine->config->gameplay.MonsterLootRerollInGame.setValue(false);

    constexpr int chestId = 0;
    Chest &chest = vChests[chestId];
    chest.chestTypeId = 0;
    chest.inventory = ChestInventory(chestTable[0].size);
    chest.inventory.stash(Item(ITEM_RANDOM_LEVEL_4));
    Item fixed(ITEM_CRUDE_LONGSWORD);
    fixed.SetIdentified();
    chest.inventory.stash(fixed);
    GenerateItemsInChest();
    Chest::PlaceItems(chestId);
    ASSERT_TRUE(Chest::canReroll(chestId));
    const ChestFlags originalFlags = chest.flags;

    auto wire = std::make_unique<Chest_MM7>();
    snapshot(chest, wire.get());
    reconstruct(*wire, &chest, tags::context<int>(chestId));
    ASSERT_TRUE(Chest::canReroll(chestId));
    GenerateItemsInChest(); // A normal map reload must not generate the retained marker again.
    ASSERT_TRUE(Chest::canReroll(chestId));

    pGUIWindow_CurrentChest = std::make_unique<GUIWindow_Chest>(chestId);
    ASSERT_EQ(current_screen_type, SCREEN_CHEST);
    auto rerollControl = std::ranges::find_if(pGUIWindow_CurrentChest->vButtons,
        [](const GUIButton *button) { return button->id == "Chest_Reroll"; });
    ASSERT_NE(rerollControl, pGUIWindow_CurrentChest->vButtons.end());
    const GUIButton *rerollButton = *rerollControl;
    EXPECT_LT(rerollButton->rect.x + rerollButton->rect.w, 469);
    EXPECT_GE(rerollButton->rect.y, 322);
    EXPECT_LT(rerollButton->rect.y + rerollButton->rect.h, 352);
    bool sawMarker = false;
    for (int attempt = 0; attempt < 3; ++attempt) {
        ASSERT_TRUE(Chest::reroll(chestId));
        EXPECT_EQ(chest.chestTypeId, 0);
        EXPECT_EQ(chest.flags, originalFlags);
        sawMarker = false;
        for (InventoryConstEntry entry : chest.inventory.entries())
            if (entry->chestRerollSource == 255) {
                EXPECT_EQ(entry->itemId, ITEM_RANDOM_LEVEL_4);
                EXPECT_EQ(entry.zone(), INVENTORY_ZONE_STASH);
                sawMarker = true;
            }
        EXPECT_TRUE(sawMarker);
        InventoryConstEntry authored = chest.inventory.find(ITEM_CRUDE_LONGSWORD);
        ASSERT_TRUE(authored);
        EXPECT_TRUE(authored->IsIdentified());
        EXPECT_EQ(authored->chestRerollSource, 0);
    }

    auto generatedItems = [&chest] {
        std::vector<std::pair<ItemId, int>> result;
        for (InventoryConstEntry entry : chest.inventory.entries())
            if (entry->chestRerollSource != 0 && entry->chestRerollSource != 255)
                result.emplace_back(entry->itemId, entry->goldAmount);
        std::ranges::sort(result);
        return result;
    };
    const auto beforeClick = generatedItems();
    bool changedByClick = false;
    for (int attempt = 0; attempt < 5 && !changedByClick; ++attempt) {
        game.pressGuiButton("Chest_Reroll");
        game.tick();
        changedByClick = generatedItems() != beforeClick;
    }
    EXPECT_TRUE(changedByClick);

    engine->config->gameplay.OtherLootRerollInGame.setValue(false);
    Chest::GrabItem(false);
    engine->config->gameplay.OtherLootRerollInGame.setValue(true);
    EXPECT_FALSE(Chest::canReroll(chestId));
    EXPECT_FALSE(Chest::reroll(chestId));
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
}

GAME_TEST(MM7ChestReroll, RerollsKeepEveryArtifactTheChestRolled) {
    // A chest reroll threw away the artifact the chest had rolled. Every artifact a roll puts into the chest should stay
    // through later rerolls and stay generated, so a chest whose marker always rolls an artifact holds one more after
    // every reroll.
    ScopedEnv reroll("ENROTH_MM7_CHEST_REROLL", "1");
    game.startNewGame();
    pParty->pos = Vec3f(8600, 5200, 1); // Next to an Emerald Island chest.
    game.tick();
    const int chestId = chestNearestTheParty();
    ASSERT_GE(chestId, 0);
    ScopedRollback level(&pMapTable->pInfos[MAP_EMERALD_ISLAND].mapTreasureLevel, MAP_TREASURE_LEVEL_7);
    stashArtifactMarker(chestId);
    auto artifactsTape = tapes.custom([=] { return chestArtifacts(chestId); });
    auto generatedTape = tapes.custom([] { return static_cast<int>(std::ranges::count(pParty->isArtifactGenerated, true)); });
    auto rerollTape = tapes.custom([=] { return Chest::canReroll(chestId); });
    auto windowTape = tapes.custom([] { return current_screen_type == SCREEN_CHEST ? pGUIWindow_CurrentChest->chestId() : -1; });
    test.startTaping();

    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    ASSERT_EQ(windowTape.back(), chestId);
    for (int i = 0; i < 3; ++i) {
        game.pressGuiButton("Chest_Reroll");
        game.tick();
    }

    ASSERT_EQ(artifactsTape.size(), 4); // The first artifact, then one more on each of the three rerolls.
    for (size_t i = 0; i < 4; ++i)
        EXPECT_EQ(artifactsTape[i].size(), i + 1) << i;
    for (size_t i = 1; i < 4; ++i)
        EXPECT_TRUE(std::ranges::includes(artifactsTape[i], artifactsTape[i - 1])) << i;
    EXPECT_EQ(generatedTape.adjacentDeltas(), tape(1, 1, 1));
    EXPECT_EQ(rerollTape, tape(true));
    EXPECT_EQ(windowTape, tape(chestId));
}

GAME_TEST(MM7ChestReroll, RerollsNeverRollAnArtifactTwice) {
    // With All Artifacts on, a reroll could roll a second copy of an artifact the chest already held. With the mod on or
    // off, a chest whose marker always rolls an artifact should hold each of the last two artifacts once, and its later
    // rerolls should roll none.
    const std::vector<ItemId> lastTwo = {ITEM_ARTIFACT_PUCK, ITEM_ARTIFACT_IRON_FEATHER};
    for (bool allArtifacts : {false, true}) {
        SCOPED_TRACE(fmt::format("allArtifacts={}", allArtifacts));
        test.prepareForNextTest();
        ScopedEnv reroll("ENROTH_MM7_CHEST_REROLL", "1");
        ScopedEnv mod("ENROTH_MM7_ALL_ARTIFACTS_STORAGE", allArtifacts ? "1" : "0");
        game.startNewGame();
        engine->config->gameplay.ArtifactLimit.setValue(0); // No cap, so the mod off can roll the last two too.
        pParty->pos = Vec3f(8600, 5200, 1); // Next to an Emerald Island chest.
        game.tick();
        const int chestId = chestNearestTheParty();
        ASSERT_GE(chestId, 0);
        // Declared fixture: the party found every other artifact, collected with the mod on and generated with it off.
        pParty->initializeCollectedArtifactsFromOwnedItems();
        for (ItemId id : allSpawnableArtifacts())
            if (!std::ranges::contains(lastTwo, id))
                (allArtifacts ? pParty->isArtifactCollected : pParty->isArtifactGenerated)[id] = true;
        ScopedRollback level(&pMapTable->pInfos[MAP_EMERALD_ISLAND].mapTreasureLevel, MAP_TREASURE_LEVEL_7);
        stashArtifactMarker(chestId);
        auto artifactsTape = tapes.custom([=] { return chestArtifacts(chestId); });
        auto generatedTape = tapes.custom([] { return static_cast<int>(std::ranges::count(pParty->isArtifactGenerated, true)); });
        auto windowTape = tapes.custom([] { return current_screen_type == SCREEN_CHEST ? pGUIWindow_CurrentChest->chestId() : -1; });
        test.startTaping();

        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        game.tick();
        ASSERT_EQ(windowTape.back(), chestId);
        for (int i = 0; i < 3; ++i) {
            game.pressGuiButton("Chest_Reroll");
            game.tick();
        }

        ASSERT_EQ(artifactsTape.size(), 2); // One of the two, then both after the first reroll.
        EXPECT_EQ(artifactsTape.front().size(), 1);
        EXPECT_EQ(artifactsTape.back(), lastTwo);
        EXPECT_EQ(generatedTape.adjacentDeltas(), tape(1));
        EXPECT_EQ(windowTape, tape(chestId));
    }
}

GAME_TEST(MM7MonsterLootReroll, PopupDefersAwardAndLeavesFixedDropsAlone) {
    if (!mm7::mods::monsterLootRerollEnabled(engine->gameTitle()))
        GTEST_SKIP() << "Set ENROTH_MM7_MONSTER_LOOT_REROLL=1";
    game.startNewGame();
    engine->config->gameplay.MonsterLootRerollInGame.setValue(true);
    EXPECT_TRUE(std::ranges::any_of(pPrimaryWindow->vButtons,
                                    [](const GUIButton *button) { return button->id == "MonsterLoot_InGameToggle"; }));
    game.pressGuiButton("MonsterLoot_InGameToggle");
    game.tick();
    EXPECT_FALSE(engine->config->gameplay.MonsterLootRerollInGame.value());
    game.pressGuiButton("MonsterLoot_InGameToggle");
    game.tick();
    EXPECT_TRUE(engine->config->gameplay.MonsterLootRerollInGame.value());
    ASSERT_FALSE(pActors.empty());
    constexpr int actorId = 0;
    Actor &actor = pActors[actorId];
    actor.aiState = Dead;
    actor.attributes &= ~ACTOR_HAS_ITEM;
    actor.carriedItemId = ITEM_NULL;
    for (Item &item : actor.items)
        item.Reset();
    actor.monsterInfo.level = 10;
    actor.monsterInfo.treasureDropChance = 100;
    actor.monsterInfo.treasureLevel = ITEM_TREASURE_LEVEL_1;
    actor.monsterInfo.treasureType = RANDOM_ITEM_ANY;
    ASSERT_TRUE(actor.canRerollLoot());
    engine->config->gameplay.MonsterLootRerollInGame.setValue(false);
    EXPECT_FALSE(actor.canRerollLoot());
    engine->config->gameplay.MonsterLootRerollInGame.setValue(true);
    auto generatedBefore = pParty->isArtifactGenerated;

    actor.LootActor();
    ASSERT_TRUE(monsterLootPopupOpen());
    EXPECT_EQ(current_screen_type, SCREEN_MONSTER_LOOT);
    EXPECT_TRUE(gameTimer->isPaused());
    EXPECT_EQ(actor.aiState, Dead);
    game.pressGuiButton("MonsterLoot_Reroll");
    game.tick();
    EXPECT_EQ(pParty->isArtifactGenerated, generatedBefore);
    closeMonsterLootPopup();
    EXPECT_EQ(actor.aiState, Dead);
    EXPECT_EQ(current_screen_type, SCREEN_GAME);

    actor.LootActor();
    ASSERT_TRUE(monsterLootPopupOpen());
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    EXPECT_EQ(actor.aiState, Removed);
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_EQ(current_screen_type, SCREEN_GAME);

    pActors.emplace_back(pActors.size());
    Actor &fixed = pActors.back();
    fixed.aiState = Dead;
    fixed.attributes |= ACTOR_HAS_ITEM;
    fixed.items[3] = Item(ITEM_GOLD_SMALL);
    fixed.items[3].goldAmount = 10;
    fixed.monsterInfo.treasureDropChance = 100;
    fixed.monsterInfo.treasureLevel = ITEM_TREASURE_LEVEL_1;
    EXPECT_FALSE(fixed.canRerollLoot());
}

GAME_TEST(MM7MonsterLootReroll, PreviewShowsStatsAndDescriptionWithoutIdentifyingItem) {
    game.startNewGame();
    Item item(ITEM_BATTLE_AXE);
    item.specialEnchantment = ITEM_ENCHANTMENT_SWIFT;
    ASSERT_FALSE(item.IsIdentified());
    ASSERT_FALSE(pItemTable->items[item.itemId].description.empty());
    engine->_statusBar->clearAll();
    engine->_statusBar->setPermanent("Game Options");
    engine->_statusBar->setEvent("Background HUD event");
    const bool timerWasPaused = gameTimer->isPaused();
    auto popup = std::make_unique<GUIWindow_MonsterLoot>(ITEM_TREASURE_LEVEL_2, RANDOM_ITEM_ANY, item);
    auto textTape = tapes.drawnTexts();
    test.startTaping();

    game.tick();

    auto texts = textTape.flatten().map([](const DrawnText &text) { return text.text; });
    EXPECT_CONTAINS(texts, item.GetIdentifiedName());
    EXPECT_FALSE(texts.contains("Game Options"));
    EXPECT_FALSE(texts.contains("Background HUD event"));
    EXPECT_CONTAINS(texts, assets->pFontSmallnum->WrapText(
        pItemTable->items[item.itemId].description, 290, 1));
    EXPECT_TRUE(std::ranges::any_of(texts, [](const std::string &text) {
        return text.find(localization->str(LSTR_DAMAGE)) != std::string::npos;
    }));
    EXPECT_TRUE(std::ranges::any_of(texts, [](const std::string &text) {
        return text.find(localization->str(LSTR_SPECIAL)) != std::string::npos;
    }));
    EXPECT_FALSE(popup->offer().item.IsIdentified());
    popup.reset();
    current_screen_type = SCREEN_GAME;
    gameTimer->setPaused(timerWasPaused);
    game.tick();
    EXPECT_CONTAINS(textTape.back().map([](const DrawnText &text) { return text.text; }), "Background HUD event");
}

GAME_TEST(MM7MonsterLootReroll, NewGameEmeraldDragonIsReadyForLoot) {
    if (!mm7::mods::monsterLootRerollEnabled(engine->gameTitle()))
        GTEST_SKIP() << "Set ENROTH_MM7_MONSTER_LOOT_REROLL=1";
    game.startNewGame();
    game.teleportTo(MAP_DRAGONS_LAIR, Vec3f(), 0);
    int dragons = 0;
    int deadDragons = 0;
    for (const Actor &actor : pActors) {
        if (actor.monsterInfo.id < MONSTER_DRAGON_A || actor.monsterInfo.id > MONSTER_DRAGON_C)
            continue;
        dragons++;
        if (actor.aiState == Dead) {
            deadDragons++;
            EXPECT_TRUE(actor.canRerollLoot());
        }
    }
    EXPECT_GT(dragons, 0);
    EXPECT_GT(deadDragons, 0);
}

GAME_TEST(MM7FortunesTurn, OreSmithConsumesOneOreAndUsesSharedItemPopup) {
    if (!mm7::mods::monsterLootRerollEnabled(engine->gameTitle()))
        GTEST_SKIP() << "Set ENROTH_MM7_MONSTER_LOOT_REROLL=1";
    game.startNewGame();
    engine->config->gameplay.OtherLootRerollInGame.setValue(true);
    ASSERT_TRUE(engine->_globalEventMap.hasEvent(501));
    pParty->setHoldingItem(Item(ITEM_STALT_LACED_ORE));
    current_screen_type = SCREEN_NPC_DIALOGUE;

    runEvent(EvtContext(EVT_SOURCE_GLOBAL, 501), 8);

    ASSERT_TRUE(monsterLootPopupOpen());
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_TRUE(gameTimer->isPaused());
    auto oreTexts = tapes.drawnTexts();
    test.startTaping();
    game.tick();
    EXPECT_CONTAINS(oreTexts.flatten().map([](const DrawnText &text) { return text.text; }), "Ore smith result");
    game.pressGuiButton("MonsterLoot_Reroll");
    game.tick();
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
    EXPECT_NE(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_NE(pParty->pPickedItem.itemId, ITEM_STALT_LACED_ORE);
    pParty->takeHoldingItem();

    pParty->setHoldingItem(Item(ITEM_STALT_LACED_ORE));
    runEvent(EvtContext(EVT_SOURCE_GLOBAL, 501), 8);
    ASSERT_TRUE(monsterLootPopupOpen());
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_NE(pParty->pPickedItem.itemId, ITEM_NULL);
    pParty->takeHoldingItem();

    engine->config->gameplay.OtherLootRerollInGame.setValue(false);
    pParty->setHoldingItem(Item(ITEM_STALT_LACED_ORE));
    runEvent(EvtContext(EVT_SOURCE_GLOBAL, 501), 8);
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_NE(pParty->pPickedItem.itemId, ITEM_NULL);
    pParty->takeHoldingItem();
    current_screen_type = SCREEN_GAME;
}

GAME_TEST(MM7FortunesTurn, BountyRerollKeepsMonthlyDeadlineAndHallPool) {
    if (!mm7::mods::monsterLootRerollEnabled(engine->gameTitle()))
        GTEST_SKIP() << "Set ENROTH_MM7_MONSTER_LOOT_REROLL=1";
    game.startNewGame();
    engine->config->gameplay.OtherLootRerollInGame.setValue(true);
    constexpr HouseId hall = HOUSE_TOWN_HALL_HARMONDALE;
    pParty->monster_id_for_hunting[hall] = GUIWindow_TownHall::randomMonsterForHunting(hall);
    pParty->monster_for_hunting_killed[hall] = false;
    pParty->PartyTimes.bountyHuntNextGenTime[hall] = Time::fromMonths(pParty->GetPlayingTime().toMonths() + 1);
    Time deadline = pParty->PartyTimes.bountyHuntNextGenTime[hall];
    current_screen_type = SCREEN_HOUSE;

    openBountyRerollPopup(hall);
    ASSERT_TRUE(monsterLootPopupOpen());
    auto bountyTexts = tapes.drawnTexts();
    test.startTaping();
    game.tick();
    auto displayedBounty = bountyTexts.flatten().map([](const DrawnText &text) { return text.text; });
    EXPECT_CONTAINS(displayedBounty, "Bounty hunt");
    EXPECT_TRUE(std::ranges::any_of(displayedBounty, [](const std::string &text) {
        return text.find("Reward:") != std::string::npos;
    }));
    for (int i = 0; i < 12; ++i) {
        game.pressGuiButton("MonsterLoot_Reroll");
        game.tick();
        EXPECT_TRUE(isBountyHuntable(monsterTypeForMonsterId(pParty->monster_id_for_hunting[hall]), hall));
        EXPECT_EQ(pParty->PartyTimes.bountyHuntNextGenTime[hall], deadline);
        EXPECT_FALSE(pParty->monster_for_hunting_killed[hall]);
    }
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_EQ(current_screen_type, SCREEN_HOUSE);
    pParty->monster_for_hunting_killed[hall] = true;
    openBountyRerollPopup(hall);
    EXPECT_FALSE(monsterLootPopupOpen());
    current_screen_type = SCREEN_GAME;
}

GAME_TEST(MM7FortunesTurn, WeaponEnchantRerollSpendsOneCastAndKeepsWeapon) {
    if (!mm7::mods::monsterLootRerollEnabled(engine->gameTitle()))
        GTEST_SKIP() << "Set ENROTH_MM7_MONSTER_LOOT_REROLL=1";
    game.startNewGame();
    engine->config->gameplay.OtherLootRerollInGame.setValue(true);
    Character &caster = pParty->pCharacters[3];
    caster.inventory.clear();
    Item &weapon = *caster.inventory.add(Pointi(0, 0), Item(ITEM_CHAMPION_SWORD));
    ASSERT_GE(weapon.GetValue(), 250);
    caster.pActiveSkills[SKILL_WATER] = CombinedSkillValue(10, MASTERY_GRANDMASTER);
    caster.bHaveSpell[SPELL_WATER_ENCHANT_ITEM] = true;
    int manaBefore = caster.mana;

    game.castSpell(3, SPELL_WATER_ENCHANT_ITEM);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, 30, 30);
    game.tick();
    ASSERT_NE(weapon.specialEnchantment, ITEM_ENCHANTMENT_NULL);
    EXPECT_EQ(caster.mana, manaBefore - 15);
    EXPECT_EQ(current_screen_type, SCREEN_CASTING);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    EXPECT_EQ(current_screen_type, SCREEN_MONSTER_LOOT);
    ASSERT_TRUE(monsterLootPopupOpen());
    auto enchantTexts = tapes.drawnTexts();
    test.startTaping();
    game.tick();
    auto displayedEnchant = enchantTexts.flatten().map([](const DrawnText &text) { return text.text; });
    EXPECT_CONTAINS(displayedEnchant, "Enchanted weapon");
    EXPECT_TRUE(std::ranges::any_of(displayedEnchant, [](const std::string &text) {
        return text.find(localization->str(LSTR_SPECIAL)) != std::string::npos;
    }));
    for (int i = 0; i < 8; ++i) {
        game.pressGuiButton("MonsterLoot_Reroll");
        game.tick();
        EXPECT_EQ(weapon.itemId, ITEM_CHAMPION_SWORD);
        EXPECT_NE(weapon.specialEnchantment, ITEM_ENCHANTMENT_NULL);
        EXPECT_EQ(caster.mana, manaBefore - 15);
    }
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
}

GAME_TEST(MM7FortunesTurn, QuickLoadDropsTheOpenOreReward) {
    // Quick loading with the ore smith's reward popup open put the reward on the loaded party's cursor.
    if (!mm7::mods::monsterLootRerollEnabled(engine->gameTitle()))
        GTEST_SKIP() << "Set ENROTH_MM7_MONSTER_LOOT_REROLL=1";
    game.startNewGame();
    engine->config->gameplay.OtherLootRerollInGame.setValue(true);
    game.pressAndReleaseKey(PlatformKey::KEY_F5); // Quicksave.
    game.tick();
    const std::string quickSave = getCurrentQuickSave();
    ASSERT_TRUE(engine->_globalEventMap.hasEvent(501));
    pParty->setHoldingItem(Item(ITEM_STALT_LACED_ORE));
    current_screen_type = SCREEN_NPC_DIALOGUE;
    runEvent(EvtContext(EVT_SOURCE_GLOBAL, 501), 8);
    ASSERT_TRUE(monsterLootPopupOpen());
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    auto holdingTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto popupTape = tapes.custom([] { return monsterLootPopupOpen(); });
    test.startTaping();

    game.tick(); // The reward popup is drawn.
    game.pressAndReleaseKey(PlatformKey::KEY_F9); // Quickload.
    game.skipLoadingScreen();

    EXPECT_EQ(engine->_lastLoadedSaveFileName, quickSave);
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_EQ(popupTape, tape(true, false));
    EXPECT_EQ(holdingTape, tape(ITEM_NULL));
}

GAME_TEST(MM7FortunesTurn, QuickLoadForgetsThePendingEnchantReroll) {
    // Quick loading during an Enchant Item cast kept its reroll pending, and the next cancelled cast in the loaded game
    // opened a free reroll of the weapon in that backpack slot.
    if (!mm7::mods::monsterLootRerollEnabled(engine->gameTitle()))
        GTEST_SKIP() << "Set ENROTH_MM7_MONSTER_LOOT_REROLL=1";
    game.startNewGame();
    engine->config->gameplay.OtherLootRerollInGame.setValue(true);
    Character &caster = pParty->pCharacters[3];
    caster.inventory.clear();
    caster.inventory.add(Pointi(0, 0), Item(ITEM_CHAMPION_SWORD))->specialEnchantment = ITEM_ENCHANTMENT_OF_FLAME;
    caster.pActiveSkills[SKILL_WATER] = CombinedSkillValue(10, MASTERY_GRANDMASTER);
    caster.bHaveSpell[SPELL_WATER_ENCHANT_ITEM] = true;
    game.pressAndReleaseKey(PlatformKey::KEY_F5); // Quicksave.
    game.tick();
    const std::string quickSave = getCurrentQuickSave();
    caster.inventory.entry(Pointi(0, 0))->specialEnchantment = ITEM_ENCHANTMENT_NULL;
    game.castSpell(3, SPELL_WATER_ENCHANT_ITEM);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, 30, 30);
    game.tick();
    ASSERT_NE(caster.inventory.entry(Pointi(0, 0))->specialEnchantment, ITEM_ENCHANTMENT_NULL);
    ASSERT_EQ(current_screen_type, SCREEN_CASTING);
    game.pressAndReleaseKey(PlatformKey::KEY_F9); // Quickload.
    game.skipLoadingScreen();
    ASSERT_EQ(engine->_lastLoadedSaveFileName, quickSave);
    auto popupTape = tapes.custom([] { return monsterLootPopupOpen(); });
    auto screenTape = tapes.screen();
    test.startTaping();

    game.castSpell(3, SPELL_WATER_ENCHANT_ITEM);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_CASTING);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();

    EXPECT_CONTAINS(screenTape, SCREEN_CASTING);
    EXPECT_EQ(screenTape.back(), SCREEN_GAME);
    EXPECT_EQ(popupTape, tape(false));
}

GAME_TEST(MM7AllArtifactsEngine, CollectsAllTwentyNineAndIgnoresVanillaCap) {
    if (!allArtifactsEnabled())
        GTEST_SKIP() << "Set ENROTH_MM7_ALL_ARTIFACTS_STORAGE=1";
    game.startNewGame();
    engine->config->gameplay.ArtifactLimit.setValue(1);

    std::set<ItemId> generatedIds;
    for (int i = 0; i < 29; ++i) {
        Item generated;
        ASSERT_TRUE(generated.GenerateArtifact());
        ASSERT_TRUE(isSpawnableArtifact(generated.itemId));
        EXPECT_TRUE(pParty->isArtifactGenerated[generated.itemId]);
        EXPECT_FALSE(pParty->isArtifactCollected[generated.itemId]);
        EXPECT_TRUE(generatedIds.insert(generated.itemId).second);

        pParty->setHoldingItem(generated);
        EXPECT_TRUE(pParty->isArtifactCollected[generated.itemId]);
        pParty->takeHoldingItem();
    }
    EXPECT_EQ(generatedIds.size(), 29);

    Item exhausted;
    EXPECT_FALSE(exhausted.GenerateArtifact());
    EXPECT_EQ(exhausted.itemId, ITEM_NULL);
}

GAME_TEST(MM7AllArtifactsEngine, NativeGeneratedFlagExcludesBeforeAcquisition) {
    // With All Artifacts on, an artifact that was generated but never collected rolled a second copy.
    if (!allArtifactsEnabled())
        GTEST_SKIP() << "Set ENROTH_MM7_ALL_ARTIFACTS_STORAGE=1";
    game.startNewGame();
    pParty->initializeCollectedArtifactsFromOwnedItems();
    pParty->isArtifactCollected.fill(true);

    constexpr ItemId target = ITEM_ARTIFACT_PUCK;
    pParty->isArtifactCollected[target] = false;
    pParty->isArtifactGenerated[target] = true;
    engine->config->gameplay.ArtifactLimit.setValue(1);

    Item duplicate;
    EXPECT_FALSE(duplicate.GenerateArtifact());
    pParty->isArtifactGenerated[target] = false; // Declared fixture: the generated copy is gone.

    Item generated;
    ASSERT_TRUE(generated.GenerateArtifact());
    EXPECT_EQ(generated.itemId, target);
    EXPECT_FALSE(pParty->isArtifactCollected[target]);

    Item acquired(target);
    ASSERT_TRUE(pParty->addItemToParty(&acquired, true));
    EXPECT_EQ(acquired.itemId, ITEM_NULL);
    EXPECT_TRUE(pParty->isArtifactCollected[target]);

    Item exhausted;
    EXPECT_FALSE(exhausted.GenerateArtifact());
}

GAME_TEST(MM7AllArtifactsEngine, TierSixUsesUncollectedPoolAndExhaustsSafely) {
    if (!allArtifactsEnabled())
        GTEST_SKIP() << "Set ENROTH_MM7_ALL_ARTIFACTS_STORAGE=1";
    game.startNewGame();
    pParty->initializeCollectedArtifactsFromOwnedItems();
    pParty->isArtifactCollected.fill(true);

    constexpr ItemId target = ITEM_ARTIFACT_IRON_FEATHER;
    pParty->isArtifactCollected[target] = false;
    engine->config->gameplay.ArtifactLimit.setValue(1);

    bool generatedTarget = false;
    for (int attempt = 0; attempt < 500 && !generatedTarget; ++attempt) {
        Item item;
        pItemTable->generateItem(ITEM_TREASURE_LEVEL_6, RANDOM_ITEM_ANY, &item);
        generatedTarget = item.itemId == target;
    }
    EXPECT_TRUE(generatedTarget);
    EXPECT_FALSE(pParty->isArtifactCollected[target]);

    pParty->isArtifactCollected[target] = true;
    for (int attempt = 0; attempt < 100; ++attempt) {
        Item item;
        pItemTable->generateItem(ITEM_TREASURE_LEVEL_6, RANDOM_ITEM_ANY, &item);
        EXPECT_FALSE(isSpawnableArtifact(item.itemId));
    }
}

GAME_TEST(MM7AllArtifactsEngine, RefillKeepsAnArtifactLeftInAChest) {
    // An artifact a chest rolled and the party left there was thrown away when the map refilled. With All Artifacts on
    // it should still be in the chest after the refill, and with the mod off it is gone. Either way it stays generated.
    for (bool allArtifacts : {false, true}) {
        SCOPED_TRACE(fmt::format("allArtifacts={}", allArtifacts));
        test.prepareForNextTest();
        ScopedEnv mod("ENROTH_MM7_ALL_ARTIFACTS_STORAGE", allArtifacts ? "1" : "0");
        game.startNewGame();
        pParty->pos = Vec3f(8600, 5200, 1); // Next to an Emerald Island chest.
        game.tick();
        const int chestId = chestNearestTheParty();
        ASSERT_GE(chestId, 0);
        {
            ScopedRollback level(&pMapTable->pInfos[MAP_EMERALD_ISLAND].mapTreasureLevel, MAP_TREASURE_LEVEL_7);
            stashArtifactMarker(chestId);
        }
        ScopedRollback refill(&pMapTable->pInfos[MAP_EMERALD_ISLAND].respawnIntervalDays, 0u); // The island refills on every visit.
        auto artifactsTape = tapes.custom([=] {
            return engine->_currentLoadedMapId == MAP_EMERALD_ISLAND ? std::optional(chestArtifacts(chestId)) : std::nullopt;
        });
        auto generatedTape = tapes.custom([] { return static_cast<int>(std::ranges::count(pParty->isArtifactGenerated, true)); });
        auto mapTape = tapes.map();
        auto screenTape = tapes.screen();
        test.startTaping();

        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_F5); // Quicksave, which stores the island with the chest.
        game.tick();
        game.teleportTo(MAP_HARMONDALE, Vec3f(-17331, 12547, 465), 0);
        game.teleportTo(MAP_EMERALD_ISLAND, Vec3f(8600, 5200, 1), 0);

        EXPECT_EQ(mapTape, tape(MAP_EMERALD_ISLAND, MAP_HARMONDALE, MAP_EMERALD_ISLAND));
        EXPECT_CONTAINS(screenTape, SCREEN_CHEST);
        ASSERT_EQ(artifactsTape.size(), 3);
        ASSERT_EQ(artifactsTape.front()->size(), 1);
        EXPECT_EQ(artifactsTape.back(), allArtifacts ? artifactsTape.front() : std::vector<ItemId>());
        EXPECT_EQ(generatedTape.size(), 1);
    }
}

GAME_TEST(MM7AllArtifactsEngine, DragonLairRefillKeepsArtifactsOnTheGroundAndOnADragonCorpse) {
    // A refill used to discard the corpse holding an artifact. The corpse keeps it in either mode, and All
    // Artifacts keeps the separate ground relic.
    for (bool allArtifacts : {false, true}) {
        SCOPED_TRACE(fmt::format("allArtifacts={}", allArtifacts));
        test.prepareForNextTest();
        ScopedEnv mod("ENROTH_MM7_ALL_ARTIFACTS_STORAGE", allArtifacts ? "1" : "0");
        engine->config->debug.NoDamage.setValue(true); // The lair's own dragons may attack the party.
        game.startNewGame();
        game.teleportTo(MAP_DRAGONS_LAIR, Vec3f(-3375, 2124, -49), 270);
        ScopedRollback refill(&pMapTable->pInfos[MAP_DRAGONS_LAIR].respawnIntervalDays, 0u); // The lair refills on every visit.
        for (ItemId item : {ITEM_ARTIFACT_PUCK, ITEM_RELIC_OLD_NICK})
            pParty->isArtifactGenerated[item] = true; // Declared fixture: rolls made both.
        auto corpseTape = tapes.custom([] {
            return std::ranges::count_if(pActors, [](const Actor &actor) {
                return actor.aiState == Dead && actor.carriedItemId == ITEM_ARTIFACT_PUCK;
            });
        });
        auto puckTape = tapes.mapItemCount(ITEM_ARTIFACT_PUCK);
        auto nickTape = tapes.mapItemCount(ITEM_RELIC_OLD_NICK);
        auto mapTape = tapes.map();
        test.startTaping();
        game.tick();

        pParty->setHoldingItem(Item(ITEM_RELIC_OLD_NICK)); // Declared fixture: the party holds a relic.
        game.pressAndReleaseButton(BUTTON_LEFT, pViewport.center()); // Throws it.
        game.tick();
        const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
        Actor *dragon = game.spawnMonster(pParty->pos + ahead * 300, MONSTER_DRAGON_C, SPAWN_DUMMY);
        dragon->hp = 1;
        dragon->carriedItemId = ITEM_ARTIFACT_PUCK; // Declared fixture: the dragon carries an artifact, as the Dragon Caves' red dragon carries Hermes' Sandals.
        for (int frame = 0; frame < 300 && dragon->aiState != Dead; frame++) { // Blows can miss, then the dragon falls.
            game.pressAndReleaseKey(PlatformKey::KEY_A);
            game.tick();
        }
        game.pressAndReleaseKey(PlatformKey::KEY_F5); // Quicksave, which stores the lair with the relic and the corpse.
        game.tick();
        game.teleportTo(MAP_EMERALD_ISLAND, Vec3f(8600, 5200, 1), 0);
        game.teleportTo(MAP_DRAGONS_LAIR, Vec3f(-3375, 2124, -49), 270);

        EXPECT_EQ(mapTape, tape(MAP_DRAGONS_LAIR, MAP_EMERALD_ISLAND, MAP_DRAGONS_LAIR));
        EXPECT_EQ(corpseTape, tape(0, 1, 0, 1));
        EXPECT_EQ(puckTape, tape(0));
        EXPECT_EQ(nickTape, allArtifacts ? tape(0, 1, 0, 1) : tape(0, 1, 0));
    }
}

GAME_TEST(MM7AllArtifactsEngine, RefilledRedDragonComesBackWithoutTheSandalsThePartyTook) {
    // A refill of the Dragon Caves brought the red dragon back carrying Hermes' Sandals after the party had taken them
    // from its corpse, a second pair. It should come back without them, with the mod on or off.
    for (bool allArtifacts : {false, true}) {
        SCOPED_TRACE(fmt::format("allArtifacts={}", allArtifacts));
        test.prepareForNextTest();
        ScopedEnv mod("ENROTH_MM7_ALL_ARTIFACTS_STORAGE", allArtifacts ? "1" : "0");
        engine->config->debug.NoDamage.setValue(true); // The dragons breathe on the party.
        game.startNewGame();
        game.teleportTo(MAP_DRAGON_CAVES, Vec3f(), 0);
        ASSERT_EQ(pActors[0].monsterInfo.id, MONSTER_DRAGON_C); // The cave's own red dragon, ahead of the dragons its spawn points add.
        ScopedRollback refill(&pMapTable->pInfos[MAP_DRAGON_CAVES].respawnIntervalDays, 0u); // The cave refills on every visit.
        auto sandalsTape = tapes.custom([] {
            return engine->_currentLoadedMapId == MAP_DRAGON_CAVES ? std::optional(pActors[0].carriedItemId == ITEM_ARTIFACT_HERMES_SANDALS) : std::nullopt;
        });
        auto aliveTape = tapes.custom([] {
            return engine->_currentLoadedMapId == MAP_DRAGON_CAVES ? std::optional(!pActors[0].IsNotAlive()) : std::nullopt;
        });
        auto takenTape = tapes.custom([] {
            return pParty->hasItem(ITEM_ARTIFACT_HERMES_SANDALS) || pParty->pPickedItem.itemId == ITEM_ARTIFACT_HERMES_SANDALS;
        });
        auto generatedTape = tapes.custom([] { return static_cast<int>(std::ranges::count(pParty->isArtifactGenerated, true)); });
        auto mapTape = tapes.map();
        test.startTaping();
        game.tick();

        prepareCavesDragon();
        ASSERT_TRUE(pointAtCavesDragon(game));
        ASSERT_NO_FATAL_FAILURE(artifact_corpse_test::killMonster(game, 0));
        ASSERT_TRUE(pointAtCavesDragon(game));
        game.pressAndReleaseButton(BUTTON_LEFT); // Loots the corpse.
        game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_F5); // Quicksave, which stores the cave with the looted corpse.
        game.tick();
        game.teleportTo(MAP_HARMONDALE, Vec3f(-17331, 12547, 465), 0);
        game.teleportTo(MAP_DRAGON_CAVES, Vec3f(), 0);

        EXPECT_EQ(mapTape, tape(MAP_DRAGON_CAVES, MAP_HARMONDALE, MAP_DRAGON_CAVES));
        EXPECT_EQ(aliveTape, tape<std::optional<bool>>(true, false, std::nullopt, true));
        EXPECT_EQ(sandalsTape, tape<std::optional<bool>>(true, false, std::nullopt, false));
        EXPECT_EQ(takenTape, tape(false, true));
        EXPECT_EQ(generatedTape.size(), 1);
    }
}

GAME_TEST(MM7AllArtifactsEngine, TelepathyOnTheSandalsDragonRollsNoTreasureItsCorpseWithholds) {
    // Telepathy on the Dragon Caves' red dragon rolled its tier-six treasure, which its corpse never hands over because
    // Hermes' Sandals take its place, so an artifact rolled there was lost.
    for (bool fix : {true, false}) {
        SCOPED_TRACE(fix);
        test.prepareForNextTest();
        engine->config->gameplay.FixPersistentArtifactLoot.setValue(fix);
        engine->config->debug.NoDamage.setValue(true); // The dragons breathe on the party.
        engine->config->debug.AllMagic.setValue(true);
        game.startNewGame();
        game.teleportTo(MAP_DRAGON_CAVES, Vec3f(), 0);
        ASSERT_EQ(pActors[0].carriedItemId, ITEM_ARTIFACT_HERMES_SANDALS);
        ASSERT_EQ(pActors[0].monsterInfo.treasureLevel, ITEM_TREASURE_LEVEL_6);
        ASSERT_EQ(pActors[0].monsterInfo.treasureDropChance, 100);
        auto treasureTape = actorTapes.custom(0, [](const Actor &actor) { return actor.items[2].itemId; });
        auto sandalsTape = tapes.custom([] {
            return pParty->hasItem(ITEM_ARTIFACT_HERMES_SANDALS) || pParty->pPickedItem.itemId == ITEM_ARTIFACT_HERMES_SANDALS;
        });
        test.startTaping();
        game.tick();

        prepareCavesDragon();
        const std::optional<Pointi> dragon = pointAtCavesDragon(game);
        ASSERT_TRUE(dragon);
        game.castSpell(0, SPELL_MIND_TELEPATHY);
        game.moveMouse(*dragon);
        game.tick(); // The targeting cursor comes up.
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick();
        ASSERT_NO_FATAL_FAILURE(artifact_corpse_test::killMonster(game, 0));
        ASSERT_TRUE(pointAtCavesDragon(game));
        game.pressAndReleaseButton(BUTTON_LEFT); // Loots the corpse.
        game.tick();

        EXPECT_EQ(sandalsTape, tape(false, true));
        if (fix) {
            EXPECT_EQ(treasureTape, tape(ITEM_NULL));
        } else {
            ASSERT_EQ(treasureTape.size(), 2); // The corpse keeps the hidden roll.
            EXPECT_NE(treasureTape.back(), ITEM_NULL);
        }
    }
}

GAME_TEST(MM7AllArtifactsEngine, SandalsDragonInAnOlderSaveHandsOverItsTelepathyTreasure) {
    // A save made with fix_persistent_artifact_loot off held the tier-six treasure Telepathy had rolled on the Dragon
    // Caves' red dragon, and with the flag on its corpse paid Hermes' Sandals and never that treasure.
    engine->config->gameplay.FixPersistentArtifactLoot.setValue(false);
    engine->config->debug.NoDamage.setValue(true); // The dragons breathe on the party.
    engine->config->debug.AllMagic.setValue(true);
    game.startNewGame();
    game.teleportTo(MAP_DRAGON_CAVES, Vec3f(), 0);
    ASSERT_EQ(pActors[0].carriedItemId, ITEM_ARTIFACT_HERMES_SANDALS);
    ASSERT_EQ(pActors[0].monsterInfo.treasureDropChance, 100);
    auto treasureTape = tapes.custom([] { return pActors.empty() ? ITEM_NULL : pActors[0].items[2].itemId; });
    auto itemsTape = tapes.custom([] {
        std::vector<ItemId> result;
        for (const Character &character : pParty->pCharacters)
            for (InventoryConstEntry entry : character.inventory.entries())
                result.push_back(entry->itemId);
        if (pParty->pPickedItem.itemId != ITEM_NULL)
            result.push_back(pParty->pPickedItem.itemId);
        std::ranges::sort(result);
        return result;
    });
    test.startTaping();
    game.tick();

    prepareCavesDragon();
    const std::optional<Pointi> dragon = pointAtCavesDragon(game);
    ASSERT_TRUE(dragon);
    game.castSpell(0, SPELL_MIND_TELEPATHY);
    game.moveMouse(*dragon);
    game.tick(); // The targeting cursor comes up.
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    ASSERT_NO_FATAL_FAILURE(artifact_corpse_test::killMonster(game, 0));
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick();
    const std::string save = getCurrentQuickSave();
    engine->config->gameplay.FixPersistentArtifactLoot.setValue(true);
    game.pressAndReleaseKey(PlatformKey::KEY_F9);
    game.skipLoadingScreen();
    ASSERT_EQ(engine->_lastLoadedSaveFileName, save);
    ASSERT_TRUE(pointAtCavesDragon(game));
    game.pressAndReleaseButton(BUTTON_LEFT); // Loots the corpse.
    game.tick();

    const auto rolled = treasureTape.filter([](ItemId item) { return item != ITEM_NULL; }).unique();
    ASSERT_EQ(rolled.size(), 1);
    EXPECT_EQ(treasureTape.front(), ITEM_NULL);
    EXPECT_EQ(treasureTape.back(), ITEM_NULL);
    std::vector<ItemId> looted = itemsTape.front();
    looted.push_back(ITEM_ARTIFACT_HERMES_SANDALS);
    looted.push_back(rolled.front());
    std::ranges::sort(looted);
    EXPECT_EQ(itemsTape.back(), looted);
}

GAME_TEST(MM7AllArtifactsEngine, NighonTunnelsRefillBringsZokarrsAxeBackOnlyWhileItLiesThere) {
    // A Nighon Tunnels refill put Zokarr's Axe back on the tunnel floor after the party had taken it, a second axe. An
    // axe the party left there should still be there after the refill, and a taken one should not come back.
    for (bool taken : {false, true}) {
        SCOPED_TRACE(taken);
        test.prepareForNextTest();
        engine->config->debug.NoActors.setValue(true); // The tunnels' monsters would attack the party.
        game.startNewGame();
        game.teleportTo(MAP_NIGHON_TUNNELS, Vec3f(18816, 14592, 1), 0); // Where the axe lies.
        ScopedRollback refill(&pMapTable->pInfos[MAP_NIGHON_TUNNELS].respawnIntervalDays, 0u); // The tunnels refill on every visit.
        auto axeTape = tapes.mapItemCount(ITEM_SPECIAL_ZOKARRS_AXE);
        auto heldTape = tapes.totalItemCount(ITEM_SPECIAL_ZOKARRS_AXE);
        auto mapTape = tapes.map();
        test.startTaping();
        game.tick();

        if (taken) {
            const int axe = groundItem(ITEM_SPECIAL_ZOKARRS_AXE);
            ASSERT_GE(axe, 0);
            pickUpGroundItem(game, axe);
        }
        game.pressAndReleaseKey(PlatformKey::KEY_F5); // Quicksave, which stores the tunnels as the party leaves them.
        game.tick();
        game.teleportTo(MAP_EMERALD_ISLAND, Vec3f(8600, 5200, 1), 0);
        game.teleportTo(MAP_NIGHON_TUNNELS, Vec3f(18816, 14592, 1), 0);

        EXPECT_EQ(mapTape, tape(MAP_NIGHON_TUNNELS, MAP_EMERALD_ISLAND, MAP_NIGHON_TUNNELS));
        EXPECT_EQ(axeTape, taken ? tape(1, 0) : tape(1, 0, 1));
        EXPECT_EQ(heldTape, taken ? tape(0, 1) : tape(0));
    }
}

GAME_TEST(MM7AllArtifactsEngine, SchoolOfSorceryRefillDoesNotPutClankersAmuletBackInItsChest) {
    // Clanker's Amulet, which the School of Sorcery keeps in a chest, was back in the chest after the party had taken
    // it and the school refilled, a second amulet.
    constexpr int amuletChest = 1;
    constexpr int amuletChestEvent = 176;
    auto &fix = engine->config->gameplay.FixPersistentArtifactLoot;
    const bool initial = fix.value();
    ScopeGuard restore([&] { fix.setValue(initial); });
    for (const auto &[fixed, allArtifacts] : {std::pair(true, false), std::pair(true, true), std::pair(false, false)}) {
        SCOPED_TRACE(fmt::format("fixed={} allArtifacts={}", fixed, allArtifacts));
        test.prepareForNextTest();
        fix.setValue(fixed);
        ScopedEnv mod("ENROTH_MM7_ALL_ARTIFACTS_STORAGE", allArtifacts ? "1" : "0");
        engine->config->debug.NoActors.setValue(true); // The school's monsters would get in the way.
        engine->config->debug.NoDamage.setValue(true); // A trapped chest that hurts the party stays shut.
        game.startNewGame();
        game.teleportTo(MAP_SCHOOL_OF_SORCERY, Vec3f(), 0);
        ScopedRollback refill(&pMapTable->pInfos[MAP_SCHOOL_OF_SORCERY].respawnIntervalDays, 0u); // The school refills on every visit.
        auto chestTape = tapes.custom([] { // Amulets in the chest while the party is in the school.
            if (engine->_currentLoadedMapId != MAP_SCHOOL_OF_SORCERY)
                return std::optional<int>();
            return std::optional<int>(std::ranges::count_if(std::as_const(vChests[amuletChest].inventory).entries(),
                                                            [](InventoryConstEntry entry) { return entry->itemId == ITEM_SPECIAL_CLANKERS_AMULET; }));
        });
        auto amuletTape = tapes.totalItemCount(ITEM_SPECIAL_CLANKERS_AMULET);
        auto mapTape = tapes.map();
        test.startTaping();
        game.tick();

        const auto openChest = [&] {
            useEventFace(game, amuletChestEvent, [] {
                return current_screen_type == SCREEN_CHEST && pGUIWindow_CurrentChest && pGUIWindow_CurrentChest->chestId() == amuletChest;
            });
        };
        openChest();
        const InventoryEntry entry = vChests[amuletChest].inventory.find(ITEM_SPECIAL_CLANKERS_AMULET);
        ASSERT_TRUE(entry);
        game.pressAndReleaseButton(BUTTON_LEFT, chestTable[vChests[amuletChest].chestTypeId].inventoryOffset + entry.geometry().topLeft() * 32 + Pointi(16, 16));
        game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
        game.pressGuiButton("Game_Character1"); // Into the first character's backpack.
        game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_F5); // Quicksave, which stores the school as the party leaves it.
        game.tick();
        game.teleportTo(MAP_EMERALD_ISLAND, Vec3f(8600, 5200, 1), 0);
        game.teleportTo(MAP_SCHOOL_OF_SORCERY, Vec3f(), 0);
        openChest();

        EXPECT_EQ(mapTape, tape(MAP_SCHOOL_OF_SORCERY, MAP_EMERALD_ISLAND, MAP_SCHOOL_OF_SORCERY));
        EXPECT_EQ(amuletTape, tape(0, 1));
        EXPECT_EQ(chestTape, tape<std::optional<int>>(1, 0, std::nullopt, fixed ? 0 : 1));
    }
}

GAME_TEST(MM7AllArtifactsEngine, WizardEyeShowsArtifactsInPurple) {
    // With All Artifacts on, Wizard Eye at Normal shows an artifact in a chest, a relic on the ground and an artifact on
    // a corpse as purple dots on the minimap, and none for a monster that still carries its artifact. With the mod off
    // the minimap shows no purple.
    for (bool allArtifacts : {false, true}) {
        SCOPED_TRACE(fmt::format("allArtifacts={}", allArtifacts));
        test.prepareForNextTest();
        ScopedEnv mod("ENROTH_MM7_ALL_ARTIFACTS_STORAGE", allArtifacts ? "1" : "0");
        engine->config->debug.NoDamage.setValue(true); // The dragon breathes on the party.
        game.startNewGame();
        pParty->pos = Vec3f(8600, 5200, 1); // Next to an Emerald Island chest.
        game.tick();
        const int chestId = chestNearestTheParty();
        ASSERT_GE(chestId, 0);
        game.teleportTo(MAP_EMERALD_ISLAND, pParty->pos, pParty->_viewYaw * 360 / 2048 + 180); // Back to the chest, so a click throws.
        pParty->isArtifactGenerated[ITEM_ARTIFACT_PUCK] = true; // Declared fixture: a roll made the dragon's artifact.
        pParty->pPartyBuffs[PARTY_BUFF_WIZARD_EYE].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_NOVICE, 0, 0, -1);
        auto segments = tapes.lineSegments();
        auto purple = [&] { // Purple lines in each distinct frame.
            return segments.map([](const AccessibleVector<DrawnSegment> &frame) {
                return static_cast<int>(frame.count([](const DrawnSegment &segment) { return segment.color == ui_game_minimap_artifact_color; }));
            }).unique();
        };
        test.startTaping();

        const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
        Actor *dragon = game.spawnMonster(pParty->pos + ahead * 300, MONSTER_DRAGON_C, SPAWN_DUMMY);
        dragon->hp = 1;
        dragon->carriedItemId = ITEM_ARTIFACT_PUCK; // Declared fixture: the dragon carries an artifact.
        game.tick();
        {
            ScopedRollback level(&pMapTable->pInfos[MAP_EMERALD_ISLAND].mapTreasureLevel, MAP_TREASURE_LEVEL_7);
            stashArtifactMarker(chestId);
        }
        game.tick();
        pParty->setHoldingItem(Item(ITEM_RELIC_OLD_NICK)); // Declared fixture: the party holds a relic.
        game.pressAndReleaseButton(BUTTON_LEFT, pViewport.center()); // Throws it.
        game.tick();
        for (int frame = 0; frame < 300 && dragon->aiState != Dead; frame++) { // Blows can miss, then the dragon falls.
            game.pressAndReleaseKey(PlatformKey::KEY_A);
            game.tick();
        }

        if (allArtifacts) {
            ASSERT_EQ(purple().size(), 4); // The chest, then the ground item, then the corpse add a dot each.
            EXPECT_EQ(purple().front(), 0);
            EXPECT_TRUE(std::ranges::all_of(purple().adjacentDeltas(), [](int delta) { return delta > 0; }));
        } else {
            EXPECT_EQ(purple(), tape(0));
        }
    }
}

GAME_TEST(MM7AllArtifactsEngine, WizardEyeShowsPotentialArtifactsInLilac) {
    // A chest with unresolved tier-six treasure shows lilac until opened. A direct artifact marker takes precedence.
    using artifact_minimap_test::artifactDotAt;
    using artifact_minimap_test::checkCorpse;
    using artifact_minimap_test::hasArtifact;
    for (bool modOn : {false, true}) {
        SCOPED_TRACE(modOn);
        test.prepareForNextTest();
        ScopedEnv mod("ENROTH_MM7_ALL_ARTIFACTS_STORAGE", modOn ? "1" : "0");
        ScopedEnv chestReroll("ENROTH_MM7_CHEST_REROLL", "1");
        engine->config->debug.NoDamage.setValue(true);
        game.startNewGame();
        const auto lines = tapes.lineSegments();
        ASSERT_NO_FATAL_FAILURE(checkCorpse(game, test, tapes, lines, MONSTER_DRAGON_C, ITEM_RELIC_OLD_NICK, modOn));

        pParty->pos = Vec3f(8600, 5200, 1);
        game.tick();
        const int chestId = chestNearestTheParty();
        ASSERT_GE(chestId, 0);
        const Vec3f position = *vChests[chestId].position;
        ScopedRollback level(&pMapTable->pInfos[MAP_EMERALD_ISLAND].mapTreasureLevel, MAP_TREASURE_LEVEL_7);
        game.runGameRoutine([&] {
            Chest &chest = vChests[chestId];
            chest.inventory.clear();
            chest.SetInitialized(false);
            chest.flags &= ~CHEST_TRAPPED;
            chest.inventory.stash(Item(ITEM_RANDOM_LEVEL_6));
            GenerateItemsInChest();
        });
        const auto artifact = tapes.custom([=] { return hasArtifact(vChests[chestId]); });
        const auto screen = tapes.screen();
        test.startTaping();
        game.tick();
        EXPECT_EQ(artifactDotAt(lines.back(), position), modOn ? std::optional(colorTable.Lilac) : std::nullopt);
        if (modOn) {
            const InventoryEntry direct = vChests[chestId].inventory.stash(Item(ITEM_RANDOM_LEVEL_7));
            game.tick();
            EXPECT_EQ(artifactDotAt(lines.back(), position), std::optional(ui_game_minimap_artifact_color));
            EXPECT_EQ(artifact, tape(false));
            vChests[chestId].inventory.take(direct);
        }

        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        game.tick();
        ASSERT_EQ(screen.back(), SCREEN_CHEST);
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
        EXPECT_EQ(screen, tape(SCREEN_GAME, SCREEN_CHEST, SCREEN_GAME));
        EXPECT_EQ(artifactDotAt(lines.back(), position), modOn && artifact.back() ? std::optional(ui_game_minimap_artifact_color) : std::nullopt);
    }
}

GAME_TEST(MM7AllArtifactsEngine, ChestGrabMarksDirectInventoryAcquisition) {
    if (!allArtifactsEnabled())
        GTEST_SKIP() << "Set ENROTH_MM7_ALL_ARTIFACTS_STORAGE=1";
    game.startNewGame();
    pParty->initializeCollectedArtifactsFromOwnedItems();
    for (Character &character : pParty->pCharacters)
        character.inventory.clear();

    constexpr int chestId = 0;
    constexpr ItemId target = ITEM_ARTIFACT_WALLACE;
    ASSERT_LT(chestId, vChests.size());
    // This also models a legacy artifact left in storage: migration cannot see it, but withdrawal can.
    vChests[chestId].inventory.clear();
    vChests[chestId].inventory.add(Item(target));
    EXPECT_FALSE(pParty->isArtifactCollected[target]);

    pGUIWindow_CurrentChest = std::make_unique<GUIWindow_Chest>(chestId);
    EXPECT_FALSE(pParty->isArtifactCollected[target]);
    Chest::GrabItem(false);
    EXPECT_TRUE(pParty->isArtifactCollected[target]);
    EXPECT_TRUE(pParty->activeCharacter().inventory.find(target));

    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
}

GAME_TEST(MM7AllArtifactsEngine, LegacyOwnershipMigratesAndNewLedgerRoundTrips) {
    if (!allArtifactsEnabled())
        GTEST_SKIP() << "Set ENROTH_MM7_ALL_ARTIFACTS_STORAGE=1";
    game.startNewGame();
    for (Character &character : pParty->pCharacters)
        character.inventory.clear();

    constexpr ItemId backpackArtifact = ITEM_ARTIFACT_GOVERNORS_ARMOR;
    constexpr ItemId equippedArtifact = ITEM_ARTIFACT_GHOULSBANE;
    constexpr ItemId cursorArtifact = ITEM_RELIC_MASH;
    constexpr ItemId generatedOnlyArtifact = ITEM_RELIC_ETHRICS_STAFF;
    pParty->pCharacters[0].inventory.add(Item(backpackArtifact));
    pParty->pCharacters[1].inventory.equip(ITEM_SLOT_MAIN_HAND, Item(equippedArtifact));
    pParty->pPickedItem = Item(cursorArtifact);
    pParty->isArtifactGenerated[generatedOnlyArtifact] = true;
    pParty->isArtifactCollected.fill(false);
    pParty->artifactCollectionInitialized = false;
    pParty->artifactCollectionVersion = 0;

    auto legacyWire = std::make_unique<Party_MM7>();
    snapshot(*pParty, legacyWire.get());
    EXPECT_TRUE(std::ranges::all_of(legacyWire->field_7d7, [](char value) { return value == 0; }));

    auto migrated = std::make_unique<Party>();
    reconstruct(*legacyWire, migrated.get());
    EXPECT_TRUE(migrated->artifactCollectionInitialized);
    EXPECT_EQ(migrated->artifactCollectionVersion, 1);
    EXPECT_TRUE(migrated->isArtifactCollected[backpackArtifact]);
    EXPECT_TRUE(migrated->isArtifactCollected[equippedArtifact]);
    EXPECT_TRUE(migrated->isArtifactCollected[cursorArtifact]);
    // Legacy generated flags cannot prove acquisition, and stored/world artifacts are discovered on withdrawal.
    EXPECT_FALSE(migrated->isArtifactCollected[generatedOnlyArtifact]);

    auto currentWire = std::make_unique<Party_MM7>();
    snapshot(*migrated, currentWire.get());
    EXPECT_FALSE(std::ranges::all_of(currentWire->field_7d7, [](char value) { return value == 0; }));

    auto restored = std::make_unique<Party>();
    reconstruct(*currentWire, restored.get());
    EXPECT_TRUE(restored->artifactCollectionInitialized);
    EXPECT_EQ(restored->artifactCollectionVersion, 1);
    for (ItemId itemId : allSpawnableArtifacts())
        EXPECT_EQ(restored->isArtifactCollected[itemId], migrated->isArtifactCollected[itemId]);
}

GAME_TEST(MM7MonsterLootReroll, SavedRolledCorpseLoadsAndGivesItsItemOnce) {
    // Saves keep corpses whose loot was rolled when the monster died. After a quick load such a corpse still holds its
    // item, gives it once on a click and offers no reroll.
    std::optional<ScopedEnv> off(std::in_place, "ENROTH_MM7_MONSTER_LOOT_REROLL", "0"); // A new game with the mod kills a lair dragon.
    game.startNewGame();
    off.reset();
    ScopedEnv mod("ENROTH_MM7_MONSTER_LOOT_REROLL", "1");
    engine->config->debug.NoDamage.setValue(true);
    game.teleportTo(MAP_DRAGONS_LAIR, Vec3f(-3375, 2124, -49), 270);
    const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    Actor *goblin = game.spawnMonster(pParty->pos + ahead * 250, MONSTER_GOBLIN_A, SPAWN_DUMMY);
    ASSERT_NE(goblin, nullptr);
    goblin->hp = 1;
    goblin->monsterInfo.ac = 0;
    goblin->monsterInfo.treasureDropChance = 100;
    goblin->monsterInfo.treasureLevel = ITEM_TREASURE_LEVEL_6;
    goblin->monsterInfo.treasureType = RANDOM_ITEM_ANY;
    constexpr ItemId artifact = ITEM_ARTIFACT_PUCK;
    const int id = goblin->id;
    auto owned = tapes.totalItemCount(artifact);
    auto popupShown = tapes.custom([] { return monsterLootPopupOpen(); });
    test.startTaping();
    game.tick();

    ASSERT_NO_FATAL_FAILURE(artifact_corpse_test::killMonster(game, id));
    pActors[id].attributes |= ACTOR_CORPSE_LOOT_ROLLED; // Declared fixture: the corpse as such a save holds it.
    pActors[id].items[2] = Item(artifact);
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick();
    const std::string save = getCurrentQuickSave();
    ASSERT_FALSE(save.empty());
    game.pressAndReleaseKey(PlatformKey::KEY_F9);
    game.skipLoadingScreen();
    game.tick();
    ASSERT_EQ(engine->_lastLoadedSaveFileName, save);
    Actor *restored = deadGoblin();
    ASSERT_NE(restored, nullptr);
    EXPECT_TRUE(restored->attributes & ACTOR_CORPSE_LOOT_ROLLED);
    EXPECT_FALSE(restored->canRerollLoot());
    faceActorFrom(game, restored->id, Vec3f(0, 450, 0)); // The mouse aims at half the standing height, which a lying corpse covers only from this far.
    game.pointMouseAtActor(restored->id);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();

    EXPECT_EQ(owned, tape(0, 1));
    EXPECT_EQ(popupShown, tape(false));
    EXPECT_EQ(restored->aiState, Removed);
}

GAME_TEST(MM7MonsterLootReroll, RetainedTierSixCorpseRerollsAfterRefill) {
    // A tier-six monster's corpse whose loot nobody looked at stays through a refill. Its popup still rolls the loot
    // when the party opens it, rerolls to an artifact and gives it once.
    std::optional<ScopedEnv> off(std::in_place, "ENROTH_MM7_MONSTER_LOOT_REROLL", "0"); // A new game with the mod kills a lair dragon.
    game.startNewGame();
    off.reset();
    ScopedEnv mod("ENROTH_MM7_MONSTER_LOOT_REROLL", "1");
    engine->config->debug.NoDamage.setValue(true);
    game.teleportTo(MAP_DRAGONS_LAIR, Vec3f(-3375, 2124, -49), 270);
    const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    Actor *goblin = game.spawnMonster(pParty->pos + ahead * 250, MONSTER_GOBLIN_A, SPAWN_DUMMY);
    ASSERT_NE(goblin, nullptr);
    goblin->hp = 1;
    goblin->monsterInfo.ac = 0;
    goblin->monsterInfo.treasureDropChance = 100;
    goblin->monsterInfo.treasureLevel = ITEM_TREASURE_LEVEL_6;
    goblin->monsterInfo.treasureType = RANDOM_ITEM_ANY;
    const int id = goblin->id;
    auto offer = [] {
        for (GUIWindow *window : lWindowList)
            if (const auto *popup = dynamic_cast<const GUIWindow_MonsterLoot *>(window))
                return std::optional(popup->offer().item.itemId);
        return std::optional<ItemId>();
    };
    auto corpseTape = tapes.custom([] { return engine->_currentLoadedMapId == MAP_DRAGONS_LAIR ? std::optional(deadGoblin() != nullptr) : std::nullopt; });
    auto offerTape = tapes.custom(offer);
    auto artifactsOwned = tapes.custom([] {
        int result = isArtifactOrRelicItem(pParty->pPickedItem.itemId);
        for (const Character &character : pParty->pCharacters)
            for (InventoryConstEntry item : character.inventory.entries())
                result += isArtifactOrRelicItem(item->itemId);
        return result;
    });
    test.startTaping();
    game.tick();

    ASSERT_NO_FATAL_FAILURE(artifact_corpse_test::killMonster(game, id));
    game.pressAndReleaseKey(PlatformKey::KEY_F5); // Quicksave, which stores the lair with the corpse.
    game.tick();
    ScopedRollback refill(&pMapTable->pInfos[MAP_DRAGONS_LAIR].respawnIntervalDays, 0u);
    game.teleportTo(MAP_EMERALD_ISLAND, Vec3f(8600, 5200, 1), 0);
    game.teleportTo(MAP_DRAGONS_LAIR, Vec3f(-3375, 2124, -49), 270);
    Actor *restored = deadGoblin();
    ASSERT_NE(restored, nullptr);
    faceActorFrom(game, restored->id, Vec3f(0, 450, 0)); // The mouse aims at half the standing height, which a lying corpse covers only from this far.
    game.pointMouseAtActor(restored->id);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    ASSERT_TRUE(offer());
    for (int i = 0; i < 300 && !isArtifactOrRelicItem(*offer()); ++i) {
        game.pressGuiButton("MonsterLoot_Reroll");
        game.tick();
    }
    ASSERT_TRUE(isArtifactOrRelicItem(*offer()));
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();

    EXPECT_EQ(corpseTape, tape<std::optional<bool>>(false, true, std::nullopt, true, false));
    EXPECT_EQ(offerTape.front(), std::nullopt);
    EXPECT_EQ(offerTape.back(), std::nullopt);
    EXPECT_EQ(artifactsOwned, tape(0, 1));
}
