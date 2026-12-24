#include <cstdlib>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <initializer_list>
#include <limits>
#include <memory>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "ArtifactMinimapTestHelpers.h"
#include "MM8ChestTestHelpers.h"
#include "MM8DungeonFaceTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8MeleeTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8SessionRestore.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Evt/EvtInstruction.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/MM8/MM8ArcomageRules.h"
#include "Engine/MM8/MM8ArtifactCollection.h"
#include "Engine/MM8/MM8FortuneState.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Objects/CombinedSkillValue.h"
#include "Engine/Party.h"
#include "Engine/Random/Random.h"
#include "Engine/Snapshots/MM8ForkState.h"
#include "Engine/Snapshots/MM8ChestSnapshot.h"
#include "Engine/Snapshots/EntitySnapshots.h"
#include "Engine/Snapshots/MM8InventorySnapshot.h"
#include "Engine/Snapshots/MM8ItemSnapshot.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/MM8ChestLayout.h"

#include "Library/Environment/Interface/Environment.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Library/Snapshots/SnapshotSerialization.h"
#include "Utility/Math/TrigLut.h"
#include "Utility/Memory/Blob.h"
#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"
#include "Utility/ScopedRollback.h"

struct MM8FortuneChestFlag {
    std::unique_ptr<Environment> environment = Environment::createStandardEnvironment();
    std::string previous = std::getenv("ENROTH_MM8_CHEST_REROLL") ? std::getenv("ENROTH_MM8_CHEST_REROLL") : "";
    MM8FortuneChestFlag() { environment->setenv("ENROTH_MM8_CHEST_REROLL", "1"); }
    ~MM8FortuneChestFlag() { environment->setenv("ENROTH_MM8_CHEST_REROLL", previous); }
};

struct MM8AllArtifactsFlag {
    std::unique_ptr<Environment> environment = Environment::createStandardEnvironment();
    std::string previous = std::getenv("ENROTH_MM8_ALL_ARTIFACTS") ? std::getenv("ENROTH_MM8_ALL_ARTIFACTS") : "";
    explicit MM8AllArtifactsFlag(bool on = true) { environment->setenv("ENROTH_MM8_ALL_ARTIFACTS", on ? "1" : "0"); }
    ~MM8AllArtifactsFlag() { environment->setenv("ENROTH_MM8_ALL_ARTIFACTS", previous); }
};

struct MM8FortuneLaunchFlags {
    std::unique_ptr<Environment> environment = Environment::createStandardEnvironment();
    std::string chests = std::getenv("ENROTH_MM8_CHEST_REROLL") ? std::getenv("ENROTH_MM8_CHEST_REROLL") : "";
    std::string monsters = std::getenv("ENROTH_MM8_MONSTER_LOOT_REROLL") ? std::getenv("ENROTH_MM8_MONSTER_LOOT_REROLL") : "";
    explicit MM8FortuneLaunchFlags(bool on) {
        environment->setenv("ENROTH_MM8_CHEST_REROLL", on ? "1" : "0"); // Atlas always passes both, "1" or "0".
        environment->setenv("ENROTH_MM8_MONSTER_LOOT_REROLL", on ? "1" : "0");
    }
    ~MM8FortuneLaunchFlags() {
        environment->setenv("ENROTH_MM8_CHEST_REROLL", chests);
        environment->setenv("ENROTH_MM8_MONSTER_LOOT_REROLL", monsters);
    }
};

static constexpr int kLibraryChest = 0; // The Uplifted Library chest with an artifact marker, which MM8 always rolls into an artifact.
static constexpr ItemId kAmber = static_cast<ItemId>(180); // MM8's Amber, one inventory cell.
static constexpr ItemId kPowerStone = static_cast<ItemId>(618); // The authored item of the first Dagger Wound chest.

static void openFortuneChest(EngineController &game) {
    game.teleportTo(engine->_currentLoadedMapId, Vec3f(-19212, 4872, 640), 180);
    game.pointMouseAtFace(3391);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    ASSERT_EQ(chestWindow(), 0);
}

static void enterUpliftedLibrary(EngineController &game) {
    // Teleports into the Uplifted Library, with no monsters, and points the mouse at a side of its artifact chest.
    pParty->pCharacters[0].setSkillValue(SKILL_TRAP_DISARM, CombinedSkillValue(1, MASTERY_GRANDMASTER)); // Disarms every trap.
    engine->config->debug.NoActors.setValue(true);
    game.teleportTo(pMapTable->GetMapInfo("d40.blv"), Vec3f(0, 0, 1000), 0);
    game.goToGame();
    engine->config->debug.NoActors.setValue(false);
    const int event = 81 + kLibraryChest; // The chest's OpenChest event.
    float floor = std::numeric_limits<float>::max();
    for (const BLVFace &face : pIndoor->faces)
        if (face.eventId == event)
            for (int vertex : face.vertexIds)
                floor = std::min(floor, pIndoor->vertices[vertex].z); // The chest stands on the gallery floor.
    for (size_t i = 0; i < pIndoor->faces.size(); ++i) {
        const BLVFace &face = pIndoor->faces[i];
        if (face.eventId != event || face.polygonType != POLYGON_VerticalWall)
            continue;
        const Vec3f center = face.boundingBox.center();
        const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        const Vec3f stand(center.x + normal.x * 150, center.y + normal.y * 150, floor + 1);
        if (pIndoor->GetSector(stand) == 0)
            continue;
        const int yaw = std::lround(std::atan2(-normal.y, -normal.x) * 180 / std::numbers::pi);
        const int pitch = std::lround(std::atan2(center.z - stand.z - pParty->eyeLevel, 150.0f) * 180 / std::numbers::pi);
        game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch);
        try {
            game.pointMouseAtFace(i);
            return;
        } catch (const Exception &) {
            // Another side of the chest can cover this one from here.
        }
    }
    throw Exception("No side of Uplifted Library chest {} can be pointed at", kLibraryChest);
}

static bool rerollShown() {
    return pGUIWindow_CurrentChest &&
        std::ranges::find(pGUIWindow_CurrentChest->vButtons, "Chest_Reroll", &GUIButton::id) != pGUIWindow_CurrentChest->vButtons.end();
}

static std::optional<mm8::FortuneChest> chestReceipt(int chestId) {
    const std::string key = pMapTable->pInfos[engine->_currentLoadedMapId].fileName + ":chest:" + std::to_string(chestId);
    const auto found = pParty->mm8Fortune.chests.find(key);
    return found == pParty->mm8Fortune.chests.end() ? std::nullopt : std::optional(found->second);
}

static std::vector<int> chestLayout(int chestId) {
    // Every item of the chest with its grid cell.
    std::vector<int> result;
    for (InventoryEntry entry : vChests[chestId].inventory.entries())
        result.insert(result.end(), {std::to_underlying(entry->itemId), entry.geometry().x, entry.geometry().y});
    return result;
}

static std::vector<ItemId> chestArtifacts(int chestId) {
    // Every artifact in the chest, on any page, sorted.
    std::vector<ItemId> result;
    for (InventoryEntry entry : vChests[chestId].inventory.entries())
        if (mm8::artifactCollectionIndex(entry->itemId) >= 0)
            result.push_back(entry->itemId);
    std::ranges::sort(result);
    return result;
}

static Pointi artifactCell(int chestId) {
    // The top left cell of the first artifact on the chest's grid.
    for (InventoryEntry entry : vChests[chestId].inventory.entries())
        if (entry.zone() == INVENTORY_ZONE_GRID && mm8::artifactCollectionIndex(entry->itemId) >= 0)
            return entry.geometry().topLeft();
    throw Exception("Chest {} shows no artifact", chestId);
}

static Pointi freeCell(int chestId) {
    // The first empty cell of the chest's grid.
    const Sizei size = vChests[chestId].inventory.gridSize();
    for (int y = 0; y < size.h; ++y)
        for (int x = 0; x < size.w; ++x)
            if (vChests[chestId].inventory.canAdd(Pointi(x, y), Sizei(1, 1)))
                return Pointi(x, y);
    throw Exception("Chest {} has no empty cell", chestId);
}

static Pointi firstItemCell(int chestId) {
    // The top left cell of the first item on the chest's grid that is not a gold pile.
    for (InventoryEntry entry : vChests[chestId].inventory.entries())
        if (entry.zone() == INVENTORY_ZONE_GRID && !entry->isGold())
            return entry.geometry().topLeft();
    throw Exception("Chest {} shows no item", chestId);
}

static std::optional<Pointi> goldCell(int chestId) {
    // The top left cell of the first gold pile on the chest's grid.
    for (InventoryEntry entry : vChests[chestId].inventory.entries())
        if (entry.zone() == INVENTORY_ZONE_GRID && entry->isGold())
            return entry.geometry().topLeft();
    return std::nullopt;
}

static std::vector<int> groundItemsAt(Vec3f spot) {
    // Indices of the items lying on the ground under a spawn point, in the order of pSpriteObjects.
    std::vector<int> result;
    for (int i = 0; i < static_cast<int>(pSpriteObjects.size()); ++i) {
        const SpriteObject &sprite = pSpriteObjects[i];
        if (sprite.uObjectDescID && !(sprite.uAttributes & SPRITE_MISSILE) && sprite.containing_item.itemId != ITEM_NULL &&
            (sprite.vPosition.xy() - spot.xy()).length() < 64)
            result.push_back(i);
    }
    return result;
}

static std::optional<std::vector<std::vector<ItemId>>> hoard(MapId map, std::span<const Vec3f> spots) {
    // The items on the ground under each spawn point of a hoard, while the party is on its map.
    if (engine->_currentLoadedMapId != map)
        return std::nullopt;
    std::vector<std::vector<ItemId>> result;
    for (Vec3f spot : spots) {
        std::vector<ItemId> &items = result.emplace_back();
        for (int sprite : groundItemsAt(spot))
            items.push_back(pSpriteObjects[sprite].containing_item.itemId);
    }
    return result;
}

static std::vector<ItemId> partyArtifacts() {
    // The artifacts the party holds, in packs, on bodies and on the cursor, sorted.
    std::vector<ItemId> result;
    for (const Character &character : pParty->pCharacters)
        for (InventoryConstEntry entry : character.inventory.entries())
            if (mm8::artifactCollectionIndex(entry->itemId) >= 0)
                result.push_back(entry->itemId);
    if (mm8::artifactCollectionIndex(pParty->pPickedItem.itemId) >= 0)
        result.push_back(pParty->pPickedItem.itemId);
    std::ranges::sort(result);
    return result;
}

static void saveAndQuickLoad(EngineController &game) {
    // Saves the game where the party stands and quick-loads that save. The test harness keeps no MM8 save slots, so
    // the quick load reads the captured session.
    Blob bytes;
    game.runGameRoutine([&] {
        const auto rng = application->component<EngineRandomComponent>()->captureGameplayState();
        const auto maps = captureMM8MapDeltas(pParty->GetPlayingTime());
        const auto dates = snapshotMM8DateSchedule();
        const MM8FreshSessionSource source{*pParty, *gameTimer, *pActiveOverlayList, *pNPCStats, rng, maps,
            engine->_globalEventMap, engine->_localEventMap, pMapTable->pInfos[engine->_currentLoadedMapId].fileName, "Hoard", dates};
        serialize(captureMM8FreshSession(source, engine->_mm8SessionResources->view()), &bytes);
        mm8::testing::setLoadGameOverride([&bytes](std::string_view slot) {
            mm8::beginSessionRestore(bytes, engine->_mm8SessionResources->view(), slot);
            return true;
        });
    });
    ScopeGuard reset([] { mm8::testing::setLoadGameOverride({}); });
    game.pressAndReleaseKey(PlatformKey::KEY_F9);
    game.skipLoadingScreen();
    game.tick();
    game.goToGame();
}

static void standInViewOfGroundItem(EngineController &game, int sprite, std::initializer_list<int> distances, int minDepth) {
    // Steps up to an item on the ground from one of the distances and points the mouse at it, from where the mouse
    // picks it at least minDepth away.
    const MapId map = engine->_currentLoadedMapId;
    const Vec3f item = pSpriteObjects[sprite].vPosition;
    for (int distance : distances) {
        for (int heading = 0; heading < 360; heading += 45) {
            Vec3f stand = item + Vec3f::fromPolar(distance, heading * 512 / 90, 0);
            int sector = 0;
            int face = -1;
            stand.z = GetIndoorFloorZ(stand + Vec3f(0, 0, pParty->radius), &sector, &face) + 1;
            if (face < 0 || !hasIndoorFloor(stand) || pIndoor->faces[face].Pressure_Plate() ||
                Check_LOS_Obscurred_Indoors(item, stand + Vec3f(0, 0, pParty->eyeLevel)))
                continue;
            const Vec3f aim = item - stand - Vec3f(0, 0, pParty->eyeLevel);
            const int pitch = std::lround(std::atan2(aim.z, aim.xy().length()) * 180 / std::numbers::pi);
            pParty->velocity = {};
            game.teleportTo(map, stand, (heading + 180) % 360, pitch);
            try {
                game.pointMouseAtSprite(sprite);
            } catch (const Exception &) {
                continue; // The item is out of view from here, or behind a wall.
            }
            const Vis_PIDAndDepth picked = engine->PickMouseForTargeting();
            if (picked.pid != Pid::sprite(sprite) || picked.depth < minDepth)
                continue;
            return;
        }
    }
    throw Exception("No spot near ground item {} lets the party pick it up", sprite);
}

static void pickUpGroundItem(EngineController &game, int sprite) {
    // Steps up to an item on the ground, looks at it and clicks it.
    standInViewOfGroundItem(game, sprite, {200, 120, 300}, 0);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
}

static void castTelekinesisAtGroundItem(EngineController &game, int sprite) {
    // Stands too far from an item on the ground to pick it up by hand and casts Telekinesis at it.
    standInViewOfGroundItem(game, sprite, {800, 1000, 1200, 1500}, engine->config->gameplay.MouseInteractionDepth.value());
    game.castSpell(0, SPELL_EARTH_TELEKINESIS);
    game.pointMouseAtSprite(sprite);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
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
    if (const char *path = std::getenv("MM8_FORTUNE_CHEST_CAPTURE_PATH")) {
        ASSERT_TRUE(isOffscreenCapturePath(path));
        ASSERT_FALSE(window->isVisible());
        ASSERT_FALSE(window->grabsMouse());
        game.hoverGuiButton("Chest_Reroll");
        game.tick();
        const auto frame = drawOffscreenGameFrame(game, true);
        ASSERT_EQ(frame.size(), Sizei(640, 480));
        const auto button = std::ranges::find(pGUIWindow_CurrentChest->vButtons, "Chest_Reroll", &GUIButton::id);
        ASSERT_NE(button, pGUIWindow_CurrentChest->vButtons.end());
        EXPECT_EQ((*button)->rect, mm8ChestRerollRect);
        EXPECT_FALSE((*button)->rect.intersects(mm8ChestExitRect));
        EXPECT_LT((*button)->rect.y + (*button)->rect.h, mm8HudBaseBar.position.y);
        writeOffscreenCapture(path, frame);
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

GAME_TEST(MM8FortuneChests, SessionModsShowsEffectiveTitleOwnedSwitchesAndReturnsToMenu) {
    MM8FortuneChestFlag flag;
    createClassProfileHero(game);
    auto text = tapes.drawnTexts();
    test.startTaping();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SessionMods");
    game.tick(2); // Pause-menu messages are handled after their first draw.
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_MM7_SESSION_MODS);
    const auto hasLine = [&](std::string_view line) {
        return std::ranges::any_of(text.back(), [&](const DrawnText &draw) { return draw.text == line; });
    };
    EXPECT_TRUE(hasLine("Active in this MM8 session"));
    EXPECT_TRUE(hasLine("Chests & other loot: On"));
    engine->config->gameplay.MM8OtherLootRerollInGame.setValue(false);
    game.tick();
    EXPECT_TRUE(hasLine("Chests & other loot: Off"));
    engine->config->gameplay.MM8OtherLootRerollInGame.setValue(true);
    const char *capture = std::getenv("MM8_FORTUNE_SESSION_CAPTURE_PATH");
    if (capture) {
        ASSERT_TRUE(isOffscreenCapturePath(capture));
        ASSERT_FALSE(window->isVisible());
        writeOffscreenCapture(capture, drawOffscreenGameFrame(game, true));
    }
    game.pressGuiButton("SessionMods_Back");
    game.tick(2);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_GAME_MENU);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
}

GAME_TEST(MM8FortuneChests, AuthoredChampionshipRewardNeverBecomesARerollPreview) {
    MM8FortuneChestFlag flag;
    createClassProfileHero(game);
    game.teleportTo(pMapTable->GetMapInfo("out02.odm"), Vec3f(8609, -15609, 265), 0);
    ASSERT_TRUE(mm8::isArcomageRewardChest(static_cast<int>(engine->_currentLoadedMapId), 18, engine->_localEventMap));
    ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(mm8::kArcomageRewardQuest)]);
    ASSERT_FALSE(pParty->pCharacters[0]._achievedAwardsBits[static_cast<AwardId>(mm8::kArcomageChampionAward)]);
    // Declared completed-championship quest fixture, not a claim that matches were played here.
    // The native Tonk hand-in grants Award41; reward event99 checks that award before opening the chest.
    pParty->_questBits.set(static_cast<QuestBit>(mm8::kArcomageActiveQuest));
    pParty->_questBits.set(static_cast<QuestBit>(mm8::kArcomageChampionQuest));
    const auto venueWins = pParty->mm8ArcomageWins;
    const auto experience = pParty->pCharacters[0].experience;
    game.runGameRoutine([] { runEvent(EvtContext(EVT_SOURCE_GLOBAL, 597)); });
    game.tick();
    ASSERT_TRUE(pParty->_questBits[static_cast<QuestBit>(mm8::kArcomageRewardQuest)]);
    ASSERT_TRUE(pParty->pCharacters[0]._achievedAwardsBits[static_cast<AwardId>(mm8::kArcomageChampionAward)]);
    EXPECT_EQ(pParty->pCharacters[0].experience, experience + 50000);
    EXPECT_EQ(pParty->mm8ArcomageWins, venueWins);
    game.runGameRoutine([] { runEvent(EvtContext(EVT_SOURCE_MAP, 99)); });
    game.tick();
    ASSERT_EQ(chestWindow(), 18);
    ASSERT_TRUE(vChests[18].inventory.find(ITEM_MM8_WARLORDS_RING));
    const auto gold = pParty->GetGold();
    EXPECT_FALSE(Chest::canReroll(18));
    EXPECT_FALSE(Chest::reroll(18));
    EXPECT_EQ(std::ranges::distance(vChests[18].inventory.entries(ITEM_MM8_WARLORDS_RING)), 1);
    EXPECT_EQ(pParty->GetGold(), gold);
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(mm8::kArcomageRewardQuest)]);
    EXPECT_FALSE(pParty->warlordRingClaimed);
}

GAME_TEST(MM8FortuneChests, FailedNativeGenerationRestoresChestArtifactLedgerAndConsumedRng) {
    MM8FortuneChestFlag flag;
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(openFortuneChest(game));
    ASSERT_TRUE(Chest::canReroll(0));
    const auto context = mm8::liveInventoryContext();
    Chest_MM7 before{};
    captureMM8Chest(vChests[0], context, &before);
    const auto receipts = pParty->mm8Fortune;
    const auto artifacts = pParty->mm8GeneratedArtifacts;
    auto *random = application->component<EngineRandomComponent>();
    const auto rng = random->captureGameplayState();
    game.runGameRoutine([&] {
        auto &level = pMapTable->pInfos[engine->_currentLoadedMapId].mapTreasureLevel;
        const auto original = level;
        MM_AT_SCOPE_EXIT(level = original);
        // Declared malformed-provider fixture: native generation draws the carry choice and marker count
        // before rejecting this unsupported map level. No production-only fault hook is needed.
        level = static_cast<MapTreasureLevel>(7);
        EXPECT_THROW(Chest::reroll(0), Exception);
    });
    Chest_MM7 after{};
    captureMM8Chest(vChests[0], context, &after);
    EXPECT_EQ(std::memcmp(&before, &after, sizeof(before)), 0);
    EXPECT_EQ(pParty->mm8Fortune, receipts);
    EXPECT_EQ(pParty->mm8GeneratedArtifacts, artifacts);
    EXPECT_EQ(random->captureGameplayState(), rng);
    EXPECT_TRUE(Chest::canReroll(0));
}

GAME_TEST(MM8FortuneChests, RerolledLootOfAChestThatIdentifiesItsLootIsIdentified) {
    // Rerolling the first Dagger Wound chest, which ships with the flag that identifies its loot, left rerolled items
    // that need identification unidentified. MM8 clears that flag once the chest's first loot is laid out.
    MM8FortuneChestFlag flag;
    createClassProfileHero(game);
    auto flagsTape = tapes.custom([] { return static_cast<int>(std::to_underlying(vChests[0].flags)); });
    auto needingTape = tapes.custom([] { return gridItemsNeedingIdentification(0); });
    auto unidentifiedTape = tapes.custom([] { return gridItemsNeedingIdentification(0, false); });
    auto layoutTape = tapes.custom([] { return chestLayout(0); });
    auto receiptTape = tapes.custom([] { return chestReceipt(0); });
    test.startTaping();
    game.tick();

    ASSERT_NO_FATAL_FAILURE(openFortuneChest(game));
    game.pressGuiButton("Chest_Reroll");
    game.tick();
    for (int i = 0; i < 20 && gridItemsNeedingIdentification(0) == 0; ++i) {
        game.pressGuiButton("Chest_Reroll");
        game.tick();
    }

    ASSERT_GT(needingTape.back(), 0);
    EXPECT_EQ(flagsTape, tape(std::to_underlying(CHEST_OPENED), std::to_underlying(CHEST_ITEMS_PLACED)));
    EXPECT_EQ(unidentifiedTape, tape(0));
    EXPECT_GE(layoutTape.size(), 3u); // Shipped, laid out and rerolled at least once.
    ASSERT_EQ(receiptTape.size(), 1);
    EXPECT_NE(receiptTape.front(), std::nullopt);
}

GAME_TEST(MM8FortuneChests, RerolledLootOfAChestThatLeavesItsLootUnidentifiedStaysUnidentified) {
    // The temple chest doesn't identify its loot. Rerolling it should leave every item that needs identification
    // unidentified, as the first loot was.
    MM8FortuneChestFlag flag;
    enterAbandonedTemple(game);
    pParty->pCharacters[0].setSkillValue(SKILL_TRAP_DISARM, CombinedSkillValue(2, MASTERY_NOVICE)); // Twice the temple's lock.
    auto flagsTape = tapes.custom([] { return static_cast<int>(std::to_underlying(vChests[kTempleChest].flags)); });
    auto needingTape = tapes.custom([] { return gridItemsNeedingIdentification(kTempleChest); });
    auto identifiedTape = tapes.custom([] { return gridItemsNeedingIdentification(kTempleChest, true); });
    auto layoutTape = tapes.custom([] { return chestLayout(kTempleChest); });
    auto windowTape = tapes.custom([] { return chestWindow(); });
    test.startTaping();
    game.tick();

    pressSpace(game);
    ASSERT_EQ(chestWindow(), kTempleChest);
    game.pressGuiButton("Chest_Reroll");
    game.tick();
    for (int i = 0; i < 20 && gridItemsNeedingIdentification(kTempleChest) == 0; ++i) {
        game.pressGuiButton("Chest_Reroll");
        game.tick();
    }

    ASSERT_GT(needingTape.back(), 0);
    EXPECT_EQ(windowTape, tape(-1, kTempleChest));
    EXPECT_EQ(flagsTape, tape(std::to_underlying(CHEST_TRAPPED), std::to_underlying(CHEST_ITEMS_PLACED)));
    EXPECT_EQ(identifiedTape, tape(0));
    EXPECT_GE(layoutTape.size(), 3u); // Shipped, laid out and rerolled at least once.
}

GAME_TEST(MM8FortuneChests, SprungTrapStaysGoneThroughRerollsAndATripAway) {
    // The temple chest's trap should go off once. Rerolling the chest and a trip out of the temple and back should
    // neither arm the trap again nor take the chest's Reroll button away, and the rerolled loot should still be there.
    MM8FortuneChestFlag flag;
    enterAbandonedTemple(game);
    pParty->pCharacters[0].setSkillValue(SKILL_TRAP_DISARM, CombinedSkillValue(1, MASTERY_NOVICE)); // Below twice the temple's lock.
    const MapId temple = engine->_currentLoadedMapId;
    auto flagsTape = tapes.custom([=] {
        return engine->_currentLoadedMapId == temple ? std::optional(static_cast<int>(std::to_underlying(vChests[kTempleChest].flags))) : std::nullopt;
    });
    auto layoutTape = tapes.custom([=] { return engine->_currentLoadedMapId == temple ? std::optional(chestLayout(kTempleChest)) : std::nullopt; });
    auto receiptTape = tapes.custom([=] {
        using Receipt = std::optional<mm8::FortuneChest>;
        return engine->_currentLoadedMapId == temple ? std::optional<Receipt>(chestReceipt(kTempleChest)) : std::nullopt;
    });
    auto windowTape = tapes.custom([] { return chestWindow(); });
    auto rerollTape = tapes.custom([] { return rerollShown(); });
    auto trapTape = tapes.custom([] { return trapSprites(); });
    auto hpTape = charTapes.hp(0);
    test.startTaping();
    game.tick();

    pressSpace(game); // The trap goes off.
    ASSERT_GT(pParty->pCharacters[0].health, 0);
    ASSERT_TRUE(pParty->hasActiveCharacter());
    waitForTrapEffect(game);
    standAtEventFace(game, 85);
    pressSpace(game);
    ASSERT_EQ(chestWindow(), kTempleChest);
    game.pressGuiButton("Chest_Reroll");
    game.tick();
    game.pressGuiButton("Chest_Reroll");
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    travel(game, 501); // The temple's exit to the island.
    travel(game, 501);
    standAtEventFace(game, 85);
    pressSpace(game);

    EXPECT_EQ(windowTape, tape(-1, kTempleChest, -1, kTempleChest));
    EXPECT_EQ(rerollTape, tape(false, true, false, true));
    EXPECT_EQ(flagsTape, tape<std::optional<int>>(std::to_underlying(CHEST_TRAPPED), std::to_underlying(CHEST_ITEMS_PLACED),
                                                  std::nullopt, std::to_underlying(CHEST_ITEMS_PLACED)));
    EXPECT_EQ(trapTape.front(), 0);
    EXPECT_EQ(trapTape.max(), 1);
    EXPECT_EQ(trapTape.back(), 0);
    EXPECT_LT(hpTape.min(), hpTape.front());
    ASSERT_EQ(layoutTape.size(), 6); // Shipped, laid out, rerolled twice, away on the island, back.
    EXPECT_EQ(layoutTape[5], layoutTape[3]);
    ASSERT_EQ(receiptTape.size(), 3); // The temple's receipt, away on the island, the same receipt back.
    EXPECT_NE(*receiptTape[0], std::nullopt);
    EXPECT_EQ(receiptTape[2], receiptTape[0]);
}

GAME_TEST(MM8FortuneChests, TheHudChestSwitchHidesRerollsWithoutEndingThem) {
    // Switching the HUD chest switch off should hide a chest's reroll and switching it on should bring it back. Taking
    // an item while the switch is off should still end the chest's rerolls.
    MM8FortuneChestFlag flag;
    createClassProfileHero(game);
    auto rerollTape = tapes.custom([] { return rerollShown(); });
    auto receiptTape = tapes.custom([] { return chestReceipt(0).has_value(); });
    auto switchTape = tapes.config(engine->config->gameplay.MM8OtherLootRerollInGame);
    auto windowTape = tapes.custom([] { return chestWindow(); });
    test.startTaping();
    game.tick();

    auto toggleAndOpen = [&] {
        game.pressGuiButton("OtherLoot_InGameToggle");
        game.tick();
        ASSERT_NO_FATAL_FAILURE(openFortuneChest(game));
    };
    auto close = [&] {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
        ASSERT_EQ(current_screen_type, SCREEN_GAME);
    };
    ASSERT_NO_FATAL_FAILURE(toggleAndOpen()); // Off.
    ASSERT_NO_FATAL_FAILURE(close());
    ASSERT_NO_FATAL_FAILURE(toggleAndOpen()); // On.
    ASSERT_NO_FATAL_FAILURE(close());
    ASSERT_NO_FATAL_FAILURE(toggleAndOpen()); // Off.
    clickChestCell(game, 0, firstItemCell(0));
    ASSERT_NE(pParty->pPickedItem.itemId, ITEM_NULL);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_NO_FATAL_FAILURE(close());
    ASSERT_NO_FATAL_FAILURE(toggleAndOpen()); // On.

    EXPECT_EQ(switchTape, tape(true, false, true, false, true));
    EXPECT_EQ(windowTape, tape(-1, 0, -1, 0, -1, 0, -1, 0));
    EXPECT_EQ(rerollTape, tape(false, true, false));
    EXPECT_EQ(receiptTape, tape(true, false));
}

GAME_TEST(MM8FortuneChests, PuttingAnItemIntoTheChestClosesEligibility) {
    // A reroll replaces everything but the authored items. Putting the party's own item into a Fortune chest should
    // end its rerolls, as taking an item out does, so the item can never be rerolled away.
    MM8FortuneChestFlag flag;
    createClassProfileHero(game);
    auto rerollTape = tapes.custom([] { return rerollShown(); });
    auto receiptTape = tapes.custom([] { return chestReceipt(0).has_value(); });
    auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto amberTape = tapes.custom([] { return static_cast<int>(std::ranges::distance(vChests[0].inventory.entries(kAmber))); });
    test.startTaping();
    game.tick();

    ASSERT_NO_FATAL_FAILURE(openFortuneChest(game));
    game.runGameRoutine([] {
        Item amber;
        mm8::setItemIdIntoNull(&amber, kAmber);
        pParty->setHoldingItem(amber); // The hero's own item on the cursor.
    });
    game.tick();
    clickChestCell(game, 0, freeCell(0));

    EXPECT_EQ(heldTape, tape(ITEM_NULL, kAmber, ITEM_NULL));
    EXPECT_EQ(amberTape.size(), 2);
    EXPECT_EQ(amberTape.delta(), 1);
    EXPECT_EQ(receiptTape, tape(true, false));
    EXPECT_EQ(rerollTape, tape(false, true, false));
}

GAME_TEST(MM8FortuneChests, RefillArmsTheTrapAndOffersRerollsAgain) {
    // Taking an item out of the temple chest ends its rerolls. When the temple refills, the chest should be trapped
    // again and its fresh loot should be rerollable again.
    MM8FortuneChestFlag flag;
    enterAbandonedTemple(game);
    pParty->pCharacters[0].setSkillValue(SKILL_TRAP_DISARM, CombinedSkillValue(2, MASTERY_NOVICE)); // Twice the temple's lock.
    const MapId temple = engine->_currentLoadedMapId;
    ScopedRollback refill(&pMapTable->pInfos[temple].respawnIntervalDays, 0u); // The temple refills on every visit.
    auto trappedTape = tapes.custom([=] {
        return engine->_currentLoadedMapId == temple ? std::optional(vChests[kTempleChest].Trapped()) : std::nullopt;
    });
    auto receiptTape = tapes.custom([=] { return engine->_currentLoadedMapId == temple ? std::optional(chestReceipt(kTempleChest).has_value()) : std::nullopt; });
    auto windowTape = tapes.custom([] { return chestWindow(); });
    auto rerollTape = tapes.custom([] { return rerollShown(); });
    test.startTaping();
    game.tick();

    pressSpace(game);
    ASSERT_EQ(chestWindow(), kTempleChest);
    clickChestCell(game, kTempleChest, firstItemCell(kTempleChest));
    ASSERT_NE(pParty->pPickedItem.itemId, ITEM_NULL);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    travel(game, 501); // The temple's exit to the island.
    travel(game, 501);
    standAtEventFace(game, 85);
    pressSpace(game);

    EXPECT_EQ(windowTape, tape(-1, kTempleChest, -1, kTempleChest));
    EXPECT_EQ(trappedTape, tape<std::optional<bool>>(true, false, std::nullopt, true, false));
    EXPECT_EQ(receiptTape, tape<std::optional<bool>>(true, false, std::nullopt, false, true)); // The refilled chest's receipt starts when it opens.
    EXPECT_EQ(rerollTape, tape(false, true, false, true));
}

GAME_TEST(MM8FortuneChests, RerollsKeepEveryArtifactTheChestRolled) {
    // A Fortune reroll threw away the artifact a chest had rolled. Every artifact a roll puts into the chest should stay
    // through later rerolls and stay reserved, so the library chest's artifact marker adds one more on every reroll.
    // Taking one of them should end the chest's rerolls and leave the others in the chest.
    MM8FortuneChestFlag flag;
    createClassProfileHero(game);
    enterUpliftedLibrary(game);
    auto artifactsTape = tapes.custom([] { return chestArtifacts(kLibraryChest); });
    auto chestReservedTape = tapes.custom([] {
        return std::ranges::all_of(chestArtifacts(kLibraryChest), [](ItemId id) {
            return pParty->mm8GeneratedArtifacts[mm8::artifactCollectionIndex(id)];
        });
    });
    auto reservedTape = tapes.custom([] { return static_cast<int>(std::ranges::count(pParty->mm8GeneratedArtifacts, true)); });
    auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto rerollTape = tapes.custom([] { return rerollShown(); });
    auto windowTape = tapes.custom([] { return chestWindow(); });
    test.startTaping();
    game.tick();

    ASSERT_TRUE(pParty->hasActiveCharacter());
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    ASSERT_EQ(chestWindow(), kLibraryChest);
    for (int i = 0; i < 3; ++i) {
        game.pressGuiButton("Chest_Reroll");
        game.tick();
    }
    clickChestCell(game, kLibraryChest, artifactCell(kLibraryChest));

    ASSERT_EQ(artifactsTape.size(), 5); // The first artifact, one more on each of the three rerolls, then one taken.
    EXPECT_EQ(artifactsTape[0].size(), 1);
    for (size_t i = 1; i < 4; ++i) {
        EXPECT_EQ(artifactsTape[i].size(), artifactsTape[i - 1].size() + 1) << i;
        EXPECT_TRUE(std::ranges::includes(artifactsTape[i], artifactsTape[i - 1])) << i;
    }
    ASSERT_EQ(heldTape.size(), 2);
    EXPECT_EQ(heldTape.front(), ITEM_NULL);
    std::vector<ItemId> left = artifactsTape[3];
    std::erase(left, heldTape.back());
    EXPECT_EQ(artifactsTape[4], left);
    EXPECT_EQ(chestReservedTape, tape(true));
    EXPECT_EQ(reservedTape.adjacentDeltas(), tape(1, 1, 1));
    EXPECT_EQ(rerollTape, tape(false, true, false));
    EXPECT_EQ(windowTape, tape(-1, kLibraryChest));
}

GAME_TEST(MM8FortuneChests, AnArtifactShownInAChestIsCollectedOnlyWhenTaken) {
    // With All Artifacts on, laying out and rerolling a chest's artifacts should collect nothing. Taking one of them
    // should collect it once and end the chest's rerolls.
    MM8FortuneChestFlag flag;
    MM8AllArtifactsFlag allArtifacts;
    createClassProfileHero(game);
    enterUpliftedLibrary(game);
    auto artifactsTape = tapes.custom([] { return chestArtifacts(kLibraryChest); });
    auto collectedTape = tapes.custom([] { return static_cast<int>(std::ranges::count(pParty->mm8ArtifactCollection.collected, true)); });
    auto heldCollectedTape = tapes.custom([] {
        const int index = mm8::artifactCollectionIndex(pParty->pPickedItem.itemId);
        return index >= 0 && pParty->mm8ArtifactCollection.collected[index];
    });
    auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto receiptTape = tapes.custom([] { return chestReceipt(kLibraryChest).has_value(); });
    auto rerollTape = tapes.custom([] { return rerollShown(); });
    test.startTaping();
    game.tick();

    ASSERT_TRUE(pParty->hasActiveCharacter());
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    ASSERT_EQ(chestWindow(), kLibraryChest);
    for (int i = 0; i < 2; ++i) {
        game.pressGuiButton("Chest_Reroll");
        game.tick();
    }
    clickChestCell(game, kLibraryChest, artifactCell(kLibraryChest));

    ASSERT_EQ(artifactsTape.size(), 4); // The first artifact, one more on each of the two rerolls, then one taken.
    ASSERT_EQ(heldTape.size(), 2);
    EXPECT_EQ(heldTape.front(), ITEM_NULL);
    EXPECT_TRUE(std::ranges::contains(artifactsTape[2], heldTape.back()));
    EXPECT_EQ(collectedTape.adjacentDeltas(), tape(1));
    EXPECT_EQ(heldCollectedTape, tape(false, true));
    EXPECT_EQ(receiptTape, tape(true, false));
    EXPECT_EQ(rerollTape, tape(false, true, false));
}

GAME_TEST(MM8FortuneChests, RerollsNeverRollAnArtifactTwice) {
    // With All Artifacts on, a reroll could roll a second copy of an artifact the chest already held. With the mod on or
    // off, the library chest's artifact marker should roll each of the last two artifacts once, and its later rerolls
    // should roll none.
    for (bool allArtifacts : {false, true}) {
        SCOPED_TRACE(fmt::format("allArtifacts={}", allArtifacts));
        test.prepareForNextTest();
        MM8FortuneChestFlag flag;
        MM8AllArtifactsFlag mod(allArtifacts);
        createClassProfileHero(game);
        std::vector<ItemId> lastTwo;
        for (int index = 0; index < 43 && lastTwo.size() < 2; ++index)
            if (!pParty->mm8GeneratedArtifacts[index])
                lastTwo.push_back(static_cast<ItemId>(500 + index));
        ASSERT_EQ(lastTwo.size(), 2);
        // Declared fixture: the party found every other artifact, collected with the mod on and generated with it off.
        if (allArtifacts)
            mm8::initializeArtifactCollection(pParty);
        auto &found = allArtifacts ? pParty->mm8ArtifactCollection.collected : pParty->mm8GeneratedArtifacts;
        for (int index = 0; index < 43; ++index)
            if (!std::ranges::contains(lastTwo, static_cast<ItemId>(500 + index)))
                found[index] = true;
        enterUpliftedLibrary(game);
        auto artifactsTape = tapes.custom([] { return chestArtifacts(kLibraryChest); });
        auto reservedTape = tapes.custom([] { return static_cast<int>(std::ranges::count(pParty->mm8GeneratedArtifacts, true)); });
        auto windowTape = tapes.custom([] { return chestWindow(); });
        test.startTaping();
        game.tick();

        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick();
        ASSERT_EQ(chestWindow(), kLibraryChest);
        for (int i = 0; i < 3; ++i) {
            game.pressGuiButton("Chest_Reroll");
            game.tick();
        }

        ASSERT_EQ(artifactsTape.size(), 2); // One of the two, then both after the first reroll.
        EXPECT_EQ(artifactsTape.front().size(), 1);
        EXPECT_EQ(artifactsTape.back(), lastTwo);
        EXPECT_EQ(reservedTape.adjacentDeltas(), tape(1));
        EXPECT_EQ(windowTape, tape(-1, kLibraryChest));
    }
}

GAME_TEST(MM8FortuneChests, RefillKeepsAnArtifactLeftInAChest) {
    // An artifact a chest rolled and the party left there was thrown away when the map refilled. With All Artifacts on
    // it should still be in the chest after the refill, and with the mod off it is gone. Either way it stays reserved.
    const MapId island = pMapTable->GetMapInfo("out01.odm");
    for (bool allArtifacts : {false, true}) {
        SCOPED_TRACE(fmt::format("allArtifacts={}", allArtifacts));
        test.prepareForNextTest();
        MM8AllArtifactsFlag mod(allArtifacts);
        enterAbandonedTemple(game);
        const MapId temple = engine->_currentLoadedMapId;
        ScopedRollback refill(&pMapTable->pInfos[temple].respawnIntervalDays, 0u); // The temple refills on every visit.
        ItemId artifact = ITEM_NULL;
        game.runGameRoutine([&] {
            // Declared fixture: a roll put an artifact into the temple chest, and the party never took it.
            Item item;
            ASSERT_TRUE(item.GenerateArtifact());
            artifact = item.itemId;
            ASSERT_TRUE(vChests[kTempleChest].inventory.tryStash(item));
        });
        const int index = mm8::artifactCollectionIndex(artifact);
        ASSERT_GE(index, 0);
        auto artifactsTape = tapes.custom([=] {
            return engine->_currentLoadedMapId == temple ? std::optional(chestArtifacts(kTempleChest)) : std::nullopt;
        });
        auto reservedTape = tapes.custom([=] { return pParty->mm8GeneratedArtifacts[index]; });
        auto mapTape = tapes.map();
        test.startTaping();
        game.tick();

        travel(game, 501); // The temple's exit to the island.
        travel(game, 501); // The temple entrance.

        EXPECT_EQ(mapTape, tape(temple, island, temple));
        ASSERT_EQ(artifactsTape.size(), 3);
        EXPECT_EQ(artifactsTape.front(), std::optional(std::vector{artifact}));
        EXPECT_EQ(std::ranges::contains(*artifactsTape.back(), artifact), allArtifacts);
        EXPECT_EQ(reservedTape, tape(true));
    }
}

GAME_TEST(MM8FortuneChests, DragonCaveRefillKeepsArtifactsOnTheGroundAndOnADragonCorpse) {
    // A refill used to discard the corpse holding an artifact. All Artifacts also keeps the separate ground relic.
    constexpr ItemId artifact = ITEM_ARTIFACT_PUCK; // An artifact in MM8 too.
    constexpr ItemId relic = static_cast<ItemId>(524);
    const MapId cave = pMapTable->GetMapInfo("d17.blv");
    const MapId gorge = pMapTable->GetMapInfo("out05.odm");
    auto &fix = engine->config->gameplay.FixPersistentArtifactLoot;
    const bool initial = fix.value();
    ScopeGuard restore([&] { fix.setValue(initial); });
    for (const auto &[fixed, allArtifacts] : {std::pair(true, false), std::pair(false, false), std::pair(true, true)}) {
        SCOPED_TRACE(fmt::format("fixed={} allArtifacts={}", fixed, allArtifacts));
        test.prepareForNextTest();
        fix.setValue(fixed);
        MM8AllArtifactsFlag mod(allArtifacts);
        engine->config->debug.NoDamage.setValue(true); // Garrote Gorge's dragons may attack the party.
        createClassProfileHero(game);
        ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
        game.teleportTo(cave, Vec3f(223, -8, 170), 191); // Where the Garrote Gorge door puts the party, facing into the cave.
        for (ItemId item : {artifact, relic})
            pParty->mm8GeneratedArtifacts[mm8::artifactCollectionIndex(item)] = true; // Declared fixture: rolls made both.
        ScopedRollback refill(&pMapTable->pInfos[cave].respawnIntervalDays, 0u); // The cave refills on every visit.
        auto corpseTape = tapes.custom([=] {
            return std::ranges::count_if(pActors, [=](const Actor &actor) {
                return actor.aiState == Dead && actor.carriedItemId == artifact;
            });
        });
        auto artifactTape = tapes.mapItemCount(artifact);
        auto relicTape = tapes.mapItemCount(relic);
        auto mapTape = tapes.map();
        test.startTaping();
        game.tick();

        Item held;
        mm8::setItemIdIntoNull(&held, relic); // A native relic record, which the cave's saved delta can store.
        pParty->setHoldingItem(held); // Declared fixture: the party holds a relic.
        game.pressAndReleaseButton(BUTTON_LEFT, pViewport.center()); // Throws it.
        game.tick();
        std::vector<MonsterId> caveDragons;
        for (const EvtInstruction &check : engine->_localEventMap.function(9)) // The cave's slain dragons check.
            if (check.opcode == EVENT_IsActorKilled && check.data.actor_descr.policy == KILL_CHECK_MONSTERID)
                caveDragons.push_back(static_cast<MonsterId>(check.data.actor_descr.param));
        auto dragon = std::ranges::find_if(pActors, [&](Actor &actor) {
            return std::ranges::contains(caveDragons, actor.monsterInfo.id) && !actor.IsNotAlive();
        });
        ASSERT_NE(dragon, pActors.end());
        dragon->pos = dragon->initialPosition;
        dragon->velocity = {};
        dragon->monsterInfo.flying = false;
        dragon->monsterInfo.movementType = MONSTER_MOVEMENT_TYPE_STATIONARY;
        dragon->moveSpeed = 1;
        dragon->hp = dragon->monsterInfo.hp = 1;
        dragon->monsterInfo.level = 1;
        dragon->monsterInfo.ac = 0;
        dragon->carriedItemId = artifact;
        pParty->pCharacters[0].setSkillValue(SKILL_SWORD, CombinedSkillValue(60, MASTERY_GRANDMASTER));
        const Vec3f center = dragon->pos + Vec3f(0, 0, dragon->height / 2.0f);
        bool aimed = false;
        for (int heading = 0; heading < 360; heading += 45) {
            Vec3f stand = dragon->pos + Vec3f::fromPolar(480, heading * 512 / 90, 0);
            int sector = 0;
            int face = -1;
            stand.z = GetIndoorFloorZ(stand + Vec3f(0, 0, pParty->radius), &sector, &face) + 1;
            if (face < 0 || !hasIndoorFloor(stand) || (pIndoor->faces[face].Pressure_Plate() && pIndoor->faces[face].eventId != 452))
                continue; // The chamber's plate 452 sets a quest bit without opening dialogue.
            const Vec3f aim = center - stand - Vec3f(0, 0, pParty->eyeLevel);
            if (Check_LOS_Obscurred_Indoors(center, stand + Vec3f(0, 0, pParty->eyeLevel)))
                continue;
            const int pitch = std::lround(std::atan2(aim.z, aim.xy().length()) * 180 / std::numbers::pi);
            pParty->velocity = {};
            game.teleportTo(cave, stand, (heading + 180) % 360, pitch);
            if (current_screen_type == SCREEN_GAME && pointAtMeleeActor(game, dragon->id)) {
                aimed = true;
                break;
            }
            game.goToGame();
        }
        ASSERT_TRUE(aimed);
        for (int frame = 0; frame < 300 && !dragon->IsNotAlive(); ++frame) {
            if (!pParty->pCharacters[0].timeToRecovery)
                game.pressAndReleaseKey(PlatformKey::KEY_A);
            game.tick();
        }
        for (int frame = 0; frame < 100 && dragon->aiState == Dying; ++frame)
            game.tick();
        ASSERT_EQ(corpseTape.back(), 1);
        ASSERT_EQ(relicTape.back(), 1);
        for (int frame = 0; frame < 100 && pParty->pCharacters[0].timeToRecovery; ++frame)
            game.tick();
        useDungeonFace(game, 501);
        game.pressGuiButton("Transition_Yes");
        finishDungeonTransition(game, gorge);
        useDungeonFace(game, 502);
        game.pressGuiButton("Transition_Yes");
        finishDungeonTransition(game, cave);

        EXPECT_EQ(mapTape, tape(cave, gorge, cave));
        EXPECT_EQ(corpseTape, fixed ? tape(0, 1, 0, 1) : tape(0, 1, 0));
        EXPECT_EQ(artifactTape, tape(0));
        EXPECT_EQ(relicTape, allArtifacts ? tape(0, 1, 0, 1) : tape(0, 1, 0));
    }
}

GAME_TEST(MM8FortuneChests, DragonCaveRefillKeepsItsFloorHoardUntilThePartyTakesIt) {
    // A Dragon Cave refill rolled a new artifact on each of the three floor spots of its hoard. With All Artifacts off
    // the artifacts the party left there were gone, and with the mod on each spot held two. The refill should leave
    // every untaken artifact where it lay, and a spot the party emptied stays empty.
    const std::array<Vec3f, 3> spots = {Vec3f(-15616, -6016, 2800), Vec3f(-15872, -6528, 2800), Vec3f(-16256, -6784, 2800)};
    const MapId cave = pMapTable->GetMapInfo("d17.blv");
    const MapId gorge = pMapTable->GetMapInfo("out05.odm");
    auto &fix = engine->config->gameplay.FixPersistentArtifactLoot;
    const bool initial = fix.value();
    ScopeGuard restore([&] { fix.setValue(initial); });
    for (const auto &[fixed, allArtifacts] : {std::pair(true, false), std::pair(true, true), std::pair(false, false)}) {
        SCOPED_TRACE(fmt::format("fixed={} allArtifacts={}", fixed, allArtifacts));
        test.prepareForNextTest();
        fix.setValue(fixed);
        MM8AllArtifactsFlag mod(allArtifacts);
        engine->config->debug.NoActors.setValue(true); // The cave's dragons would attack the party.
        createClassProfileHero(game);
        ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
        game.teleportTo(cave, Vec3f(223, -8, 170), 191); // Where the Garrote Gorge door puts the party.
        ScopedRollback refill(&pMapTable->pInfos[cave].respawnIntervalDays, 0u); // The cave refills on every visit.
        auto hoardTape = tapes.custom([&] { return hoard(cave, spots); });
        auto partyTape = tapes.custom([] { return partyArtifacts(); });
        auto mapTape = tapes.map();
        test.startTaping();
        game.tick();

        const std::vector<std::vector<ItemId>> rolled = *hoardTape.back();
        for (const std::vector<ItemId> &spot : rolled)
            ASSERT_EQ(spot.size(), 1);
        const auto refillCave = [&] {
            useDungeonFace(game, 501);
            game.pressGuiButton("Transition_Yes");
            finishDungeonTransition(game, gorge);
            useDungeonFace(game, 502);
            game.pressGuiButton("Transition_Yes");
            finishDungeonTransition(game, cave);
        };
        refillCave();
        const std::vector<std::vector<ItemId>> refilled = *hoardTape.back();
        ASSERT_EQ(refilled[0].size(), 1);
        pickUpGroundItem(game, groundItemsAt(spots[0]).front());
        refillCave();

        EXPECT_EQ(mapTape, tape(cave, gorge, cave, gorge, cave));
        EXPECT_EQ(partyTape, tape(std::vector<ItemId>(), refilled[0]));
        if (fixed) {
            const std::vector<std::vector<ItemId>> taken = {{}, rolled[1], rolled[2]};
            EXPECT_EQ(hoardTape, tape<std::optional<std::vector<std::vector<ItemId>>>>(rolled, std::nullopt, rolled, taken, std::nullopt, taken));
        } else {
            // Every refill rolls each spot again, the emptied one too.
            using Hoard = std::vector<std::vector<ItemId>>;
            const auto item = [](int id) { return static_cast<ItemId>(id); };
            const Hoard first = {{item(532)}, {item(513)}, {item(534)}};
            EXPECT_EQ(hoardTape, tape<std::optional<Hoard>>(Hoard{{item(514)}, {item(528)}, {item(512)}}, std::nullopt, first,
                                                            Hoard{{}, first[1], first[2]}, std::nullopt,
                                                            Hoard{{item(510)}, {item(537)}, {item(536)}}));
            EXPECT_EQ(grng->peek(1000000), 275286);
        }
    }
}

GAME_TEST(MM8FortuneChests, FullPackPickupLeavesNoCopyOnTheFloor) {
    // An artifact picked up from the Dragon Cave floor with full packs went to the cursor but showed on the floor again
    // when the party came back, a second copy.
    const std::array<Vec3f, 3> spots = {Vec3f(-15616, -6016, 2800), Vec3f(-15872, -6528, 2800), Vec3f(-16256, -6784, 2800)};
    const MapId cave = pMapTable->GetMapInfo("d17.blv");
    const MapId gorge = pMapTable->GetMapInfo("out05.odm");
    for (const auto &[fix, full] : {std::pair(true, false), std::pair(true, true), std::pair(false, true)}) {
        SCOPED_TRACE(fmt::format("fix={} full={}", fix, full));
        test.prepareForNextTest();
        engine->config->gameplay.FixPersistentArtifactLoot.setValue(fix);
        engine->config->debug.NoActors.setValue(true); // The cave's dragons would attack the party.
        createClassProfileHero(game);
        ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
        game.teleportTo(cave, Vec3f(223, -8, 170), 191); // Where the Garrote Gorge door puts the party.
        if (full)
            while (mm8::addItemById(&pParty->pCharacters[0].inventory, kAmber)) {} // Declared fixture: the packs are full.
        auto hoardTape = tapes.custom([&] { return hoard(cave, spots); });
        auto partyTape = tapes.custom([] { return partyArtifacts(); });
        auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
        auto mapTape = tapes.map();
        test.startTaping();
        game.tick();

        const std::vector<std::vector<ItemId>> rolled = *hoardTape.back();
        ASSERT_EQ(rolled[0].size(), 1);
        pickUpGroundItem(game, groundItemsAt(spots[0]).front());
        useDungeonFace(game, 501);
        game.pressGuiButton("Transition_Yes");
        finishDungeonTransition(game, gorge);
        useDungeonFace(game, 502);
        game.pressGuiButton("Transition_Yes");
        finishDungeonTransition(game, cave);

        const std::vector<std::vector<ItemId>> taken = {{}, rolled[1], rolled[2]};
        EXPECT_EQ(mapTape, tape(cave, gorge, cave));
        EXPECT_EQ(hoardTape, tape<std::optional<std::vector<std::vector<ItemId>>>>(rolled, taken, std::nullopt, fix ? taken : rolled));
        EXPECT_EQ(partyTape, tape(std::vector<ItemId>(), rolled[0]));
        EXPECT_EQ(heldTape, full ? tape(ITEM_NULL, rolled[0][0]) : tape(ITEM_NULL));
    }
}

GAME_TEST(MM8FortuneChests, DragonHuntersCampRefillDoesNotPutTheSnakeBackInItsChest) {
    // The Snake, the artifact the Dragon Hunter's Camp keeps in a chest, was back in the chest after the party had
    // taken it and the camp refilled, a second Snake.
    constexpr ItemId snake = static_cast<ItemId>(523);
    constexpr int snakeChest = 7;
    constexpr int snakeChestEvent = 88;
    const MapId camp = pMapTable->GetMapInfo("d16.blv");
    const MapId gorge = pMapTable->GetMapInfo("out05.odm");
    auto &fix = engine->config->gameplay.FixPersistentArtifactLoot;
    const bool initial = fix.value();
    ScopeGuard restore([&] { fix.setValue(initial); });
    for (const auto &[fixed, allArtifacts] : {std::pair(true, false), std::pair(true, true), std::pair(false, false)}) {
        SCOPED_TRACE(fmt::format("fixed={} allArtifacts={}", fixed, allArtifacts));
        test.prepareForNextTest();
        fix.setValue(fixed);
        MM8AllArtifactsFlag mod(allArtifacts);
        engine->config->debug.NoActors.setValue(true); // The camp's monsters would get in the way.
        engine->config->debug.NoDamage.setValue(true); // A trapped chest that hurts the party stays shut.
        createClassProfileHero(game);
        ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
        game.teleportTo(gorge, Vec3f(), 0);
        const auto enterCamp = [&] {
            useDungeonFace(game, 501);
            game.pressGuiButton("Transition_Yes");
            finishDungeonTransition(game, camp);
        };
        const auto leaveCamp = [&] {
            useDungeonFace(game, 501);
            game.pressGuiButton("Transition_Yes");
            finishDungeonTransition(game, gorge);
        };
        const auto openChest = [&] { useEventFace(game, snakeChestEvent, [] { return chestWindow() == snakeChest; }); };
        enterCamp();
        ScopedRollback refill(&pMapTable->pInfos[camp].respawnIntervalDays, 0u); // The camp refills on every visit.
        auto chestTape = tapes.custom([&] {
            return engine->_currentLoadedMapId == camp ? std::optional(chestArtifacts(snakeChest)) : std::nullopt;
        });
        auto partyTape = tapes.custom([] { return partyArtifacts(); });
        auto mapTape = tapes.map();
        test.startTaping();
        game.tick();

        openChest();
        const InventoryEntry entry = vChests[snakeChest].inventory.find(snake);
        ASSERT_TRUE(entry);
        clickChestCell(game, snakeChest, entry.geometry().topLeft());
        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1); // Into the hero's pack.
        game.tick();
        game.goToGame();
        leaveCamp();
        enterCamp();
        openChest();

        EXPECT_EQ(mapTape, tape(camp, gorge, camp));
        EXPECT_EQ(partyTape, tape(std::vector<ItemId>(), std::vector{snake}));
        EXPECT_EQ(chestTape, tape<std::optional<std::vector<ItemId>>>(std::vector{snake}, std::vector<ItemId>(), std::nullopt,
                                                                      fixed ? std::vector<ItemId>() : std::vector{snake}));
    }
}

GAME_TEST(MM8FortuneChests, FullPackTelekinesisLeavesNoCopyOnTheFloor) {
    // An artifact pulled off the Dragon Cave floor with Telekinesis and full packs went to the cursor but showed on the
    // floor again when the party came back, a second copy.
    const std::array<Vec3f, 3> spots = {Vec3f(-15616, -6016, 2800), Vec3f(-15872, -6528, 2800), Vec3f(-16256, -6784, 2800)};
    const MapId cave = pMapTable->GetMapInfo("d17.blv");
    const MapId gorge = pMapTable->GetMapInfo("out05.odm");
    for (bool fix : {true, false}) {
        SCOPED_TRACE(fix);
        test.prepareForNextTest();
        engine->config->gameplay.FixPersistentArtifactLoot.setValue(fix);
        engine->config->debug.NoActors.setValue(true); // The cave's dragons would attack the party.
        createClassProfileHero(game);
        ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
        Character &hero = pParty->pCharacters[0];
        // Declared fixture: the knight knows Telekinesis and has the spell points for it.
        hero.setSkillValue(SKILL_EARTH, CombinedSkillValue(7, MASTERY_MASTER));
        hero.setSpellKnown(SPELL_EARTH_TELEKINESIS);
        hero.mana = 100;
        game.teleportTo(cave, Vec3f(223, -8, 170), 191); // Where the Garrote Gorge door puts the party.
        while (mm8::addItemById(&hero.inventory, kAmber)) {} // Declared fixture: the packs are full.
        auto hoardTape = tapes.custom([&] { return hoard(cave, spots); });
        auto partyTape = tapes.custom([] { return partyArtifacts(); });
        auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
        auto manaTape = charTapes.mp(0);
        auto mapTape = tapes.map();
        test.startTaping();
        game.tick();

        const std::vector<std::vector<ItemId>> rolled = *hoardTape.back();
        ASSERT_EQ(rolled[0].size(), 1);
        castTelekinesisAtGroundItem(game, groundItemsAt(spots[0]).front());
        useDungeonFace(game, 501);
        game.pressGuiButton("Transition_Yes");
        finishDungeonTransition(game, gorge);
        useDungeonFace(game, 502);
        game.pressGuiButton("Transition_Yes");
        finishDungeonTransition(game, cave);

        const std::vector<std::vector<ItemId>> taken = {{}, rolled[1], rolled[2]};
        EXPECT_EQ(mapTape, tape(cave, gorge, cave));
        EXPECT_EQ(hoardTape, tape<std::optional<std::vector<std::vector<ItemId>>>>(rolled, taken, std::nullopt, fix ? taken : rolled));
        EXPECT_EQ(partyTape, tape(std::vector<ItemId>(), rolled[0]));
        EXPECT_EQ(heldTape, tape(ITEM_NULL, rolled[0][0]));
        ASSERT_EQ(manaTape.size(), 2); // The spell takes its spell points.
        EXPECT_LT(manaTape.back(), manaTape.front());
    }
}

GAME_TEST(MM8FortuneChests, EscatonsPalaceHoardSurvivesTwoRefillsAndAReload) {
    // An Escaton's Palace refill rolled a new artifact on each of its seven floor spots, the emptied ones too. With
    // three taken, two refills and a save and reload in between should leave the other four where they lay and the
    // emptied spots empty.
    const std::array<Vec3f, 7> spots = {Vec3f(-1216, 4048, 0), Vec3f(-1376, 4496, 0), Vec3f(128, -3072, 0), Vec3f(1280, -3072, 0),
                                        Vec3f(3712, 3584, 0), Vec3f(96, -2016, 0), Vec3f(-32, -1792, 0)};
    const MapId palace = pMapTable->GetMapInfo("d35.blv");
    const MapId plane = pMapTable->GetMapInfo("pbp.odm");
    engine->config->debug.NoDamage.setValue(true); // The palace's guards attack the party.
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    game.teleportTo(palace, Vec3f(-704, -5312, 1), 90); // Where the Plane Between Planes door leaves the party.
    ScopedRollback refill(&pMapTable->pInfos[palace].respawnIntervalDays, 0u); // The palace refills on every visit.
    auto hoardTape = tapes.custom([&] { return hoard(palace, spots); });
    auto partyTape = tapes.custom([] { return partyArtifacts(); });
    auto mapTape = tapes.map();
    test.startTaping();
    game.tick();

    const std::vector<std::vector<ItemId>> rolled = *hoardTape.back();
    for (const std::vector<ItemId> &spot : rolled)
        ASSERT_EQ(spot.size(), 1);
    for (int spot : {0, 2, 4}) {
        ASSERT_EQ(groundItemsAt(spots[spot]).size(), 1);
        pickUpGroundItem(game, groundItemsAt(spots[spot]).front());
    }
    const auto refillPalace = [&] {
        useDungeonFace(game, 501);
        game.pressGuiButton("Transition_Yes");
        finishDungeonTransition(game, plane);
        useDungeonFace(game, 501);
        game.pressGuiButton("Transition_Yes");
        finishDungeonTransition(game, palace);
    };
    refillPalace();
    saveAndQuickLoad(game);
    refillPalace();

    std::vector<std::vector<ItemId>> left = rolled;
    std::vector<ItemId> taken;
    for (int spot : {0, 2, 4}) {
        taken.push_back(rolled[spot][0]);
        left[spot].clear();
    }
    std::ranges::sort(taken);
    std::vector<std::vector<ItemId>> afterFirst = rolled;
    afterFirst[0].clear();
    std::vector<std::vector<ItemId>> afterSecond = afterFirst;
    afterSecond[2].clear();
    std::vector<ItemId> heldFirst = {rolled[0][0]};
    std::vector<ItemId> heldSecond = {rolled[0][0], rolled[2][0]};
    std::ranges::sort(heldSecond);
    EXPECT_EQ(mapTape, tape(palace, plane, palace, plane, palace));
    EXPECT_EQ(hoardTape, tape<std::optional<std::vector<std::vector<ItemId>>>>(rolled, afterFirst, afterSecond, left, std::nullopt, left,
                                                                                std::nullopt, left));
    EXPECT_EQ(partyTape, tape(std::vector<ItemId>(), heldFirst, heldSecond, taken));
}

GAME_TEST(MM8FortuneChests, WizardEyeShowsArtifactsInPurple) {
    // With All Artifacts on, Wizard Eye at Normal shows an artifact in a chest, a relic on the ground and an artifact on
    // a corpse as purple dots on the minimap, and none for a monster that still carries its artifact. With the mod off
    // the minimap shows no purple.
    for (bool allArtifacts : {false, true}) {
        SCOPED_TRACE(fmt::format("allArtifacts={}", allArtifacts));
        test.prepareForNextTest();
        MM8AllArtifactsFlag mod(allArtifacts);
        engine->config->debug.NoDamage.setValue(true); // The temple's monsters attack the party.
        enterAbandonedTemple(game);
        game.teleportTo(engine->_currentLoadedMapId, pParty->pos, pParty->_viewYaw * 360 / 2048 + 180); // Back to the chest, so a click throws.
        pParty->mm8GeneratedArtifacts[mm8::artifactCollectionIndex(ITEM_ARTIFACT_PUCK)] = true; // Declared fixture: a roll made the monster's artifact.
        pParty->pPartyBuffs[PARTY_BUFF_WIZARD_EYE].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_NOVICE, 0, 0, -1);
        auto segments = tapes.lineSegments();
        auto purple = [&] { // Purple lines in each distinct frame.
            return segments.map([](const AccessibleVector<DrawnSegment> &frame) {
                return static_cast<int>(frame.count([](const DrawnSegment &segment) { return segment.color == ui_game_minimap_artifact_color; }));
            }).unique();
        };
        test.startTaping();

        const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
        Actor *monster = game.spawnMonster(pParty->pos + ahead * 250, static_cast<MonsterId>(4), SPAWN_DUMMY);
        monster->hp = 1;
        monster->carriedItemId = ITEM_ARTIFACT_PUCK; // Declared fixture: the monster carries an artifact.
        game.tick();
        game.runGameRoutine([&] {
            Item item; // Declared fixture: a roll put an artifact into the temple chest.
            ASSERT_TRUE(item.GenerateArtifact());
            ASSERT_TRUE(vChests[kTempleChest].inventory.tryStash(item));
        });
        game.tick();
        pParty->setHoldingItem(Item(ITEM_RELIC_PHYNAXIAN_CROWN)); // Declared fixture: the party holds a relic.
        game.pressAndReleaseButton(BUTTON_LEFT, pViewport.center()); // Throws it.
        game.tick();
        for (int frame = 0; frame < 300 && monster->aiState != Dead; frame++) { // Blows can miss, then the monster falls.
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

GAME_TEST(MM8FortuneChests, WizardEyeShowsPotentialArtifactsInLilac) {
    // Wizard Eye shows the unopened chest's tier-six treasure and unlooted tier-six corpses with All Artifacts enabled.
    using artifact_minimap_test::artifactDotAt;
    using artifact_minimap_test::checkCorpse;
    using artifact_minimap_test::hasArtifact;
    using artifact_minimap_test::hasTierSixMarker;
    auto &potential = engine->config->gameplay.FixPotentialArtifactMinimap;
    const bool initial = potential.value();
    ScopeGuard restoreFix([&] { potential.setValue(initial); });
    for (const auto &[modOn, fixed] : {std::pair{false, true}, std::pair{true, true}, std::pair{true, false}}) {
        SCOPED_TRACE(fmt::format("modOn={} fixed={}", modOn, fixed));
        test.prepareForNextTest();
        potential.setValue(fixed);
        MM8AllArtifactsFlag mod(modOn);
        engine->config->debug.NoDamage.setValue(true);
        createClassProfileHero(game);
        ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
        const auto lines = tapes.lineSegments();
        ASSERT_NO_FATAL_FAILURE(checkCorpse(game, test, tapes, lines, static_cast<MonsterId>(4), ITEM_RELIC_PHYNAXIAN_CROWN, modOn, fixed));

        ASSERT_TRUE(vChests[0].position);
        const Vec3f position = *vChests[0].position;
        game.teleportTo(engine->_currentLoadedMapId, Vec3f(-19212, 4872, 640), 180);
        ScopedRollback level(&pMapTable->pInfos[engine->_currentLoadedMapId].mapTreasureLevel, MAP_TREASURE_LEVEL_7);
        game.runGameRoutine([&] {
            Chest &chest = vChests[0];
            chest.flags &= ~CHEST_TRAPPED;
            chest.SetInitialized(false);
            Item marker;
            MM8ItemRecord rawMarker;
            rawMarker.setRawDword(MM8ItemDword::NUMBER, static_cast<uint32_t>(std::to_underlying(ITEM_RANDOM_LEVEL_6)));
            applyMM8WorldItem(rawMarker, MM8InventoryContext({}), &marker);
            chest.inventory.stash(marker);
            GenerateMM8ItemsInChest();
        });
        const auto marker = tapes.custom([] { return hasTierSixMarker(vChests[0]); });
        const auto artifact = tapes.custom([] { return hasArtifact(vChests[0]); });
        const auto window = tapes.custom(chestWindow);
        test.startTaping();
        game.tick();
        EXPECT_EQ(marker.back(), modOn && fixed);
        if (modOn && fixed) {
            EXPECT_EQ(artifactDotAt(lines.back(), position), colorTable.Lilac);
        } else {
            EXPECT_EQ(artifactDotAt(lines.back(), position), modOn && artifact.back() ? std::optional(ui_game_minimap_artifact_color) : std::nullopt);
        }

        game.pointMouseAtFace(3391);
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick();
        ASSERT_EQ(window.back(), 0);
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
        EXPECT_EQ(window, tape(-1, 0, -1));
        EXPECT_EQ(marker, modOn && fixed ? tape(true, false) : tape(false));
        EXPECT_EQ(artifactDotAt(lines.back(), position), modOn && artifact.back() ? std::optional(ui_game_minimap_artifact_color) : std::nullopt);
    }
}

GAME_TEST(MM8FortuneChests, RerollLaysOutWhatMM8ChestGenerationMakesOfTheShippedRandomSlots) {
    // A reroll of the first Dagger Wound chest should lay out exactly what MM8's own chest generation makes of the
    // chest's shipped random slots from the same random state, and use up the same random numbers.
    MM8FortuneChestFlag flag;
    createClassProfileHero(game);
    auto *random = application->component<EngineRandomComponent>();
    auto layoutTape = tapes.custom([] { return chestLayout(0); });
    test.startTaping();
    game.tick();

    ASSERT_NO_FATAL_FAILURE(openFortuneChest(game));
    const std::optional<mm8::FortuneChest> receipt = chestReceipt(0);
    ASSERT_TRUE(receipt);
    std::vector<int> nativeLayout;
    GameplayRandomState nativeRandom;
    game.runGameRoutine([&] {
        const Chest opened = vChests[0];
        const mm8::FortuneState fortune = pParty->mm8Fortune;
        const GameplayRandomState start = random->captureGameplayState();
        MM_AT_SCOPE_EXIT(vChests[0] = opened; pParty->mm8Fortune = fortune; random->restoreGameplayState(start));
        // The chest as Dagger Wound Island ships it, its authored Power Stone and its random slots.
        std::vector<int> rolled;
        for (InventoryConstEntry entry : vChests[0].inventory.entries())
            if (std::ranges::find(receipt->fixedSlots, static_cast<uint32_t>(entry.index())) == receipt->fixedSlots.end())
                rolled.push_back(entry.index());
        for (int index : rolled)
            vChests[0].inventory.take(vChests[0].inventory.entry(index));
        for (const mm8::FortuneChestMarker &marker : receipt->markers) {
            Item item;
            applyMM8WorldItem(marker.original, MM8InventoryContext({}), &item);
            ASSERT_TRUE(vChests[0].inventory.tryRestoreStashAt(marker.slot, item));
        }
        GenerateMM8ItemsInChest();
        vChests[0].flags |= CHEST_OPENED; // Dagger Wound's chests ship with the flag that identifies their loot as it's laid out.
        Chest::PlaceItems(0);
        nativeLayout = chestLayout(0);
        nativeRandom = random->captureGameplayState();
    });
    game.pressGuiButton("Chest_Reroll");
    game.tick();

    ASSERT_EQ(layoutTape.size(), 3); // Generated, laid out and rerolled.
    EXPECT_EQ(layoutTape.back(), nativeLayout);
    EXPECT_EQ(random->captureGameplayState(), nativeRandom);
}

GAME_TEST(MM8FortuneChests, PickingUpAGoldPileEndsTheChestsRerolls) {
    // Picking up a gold pile from a Fortune chest should pay its gold once and end the chest's rerolls, as taking an
    // item does, so a reroll can't lay out another pile to pick up.
    MM8FortuneChestFlag flag;
    createClassProfileHero(game);
    auto goldTape = tapes.gold();
    auto pilesTape = tapes.custom([] {
        return static_cast<int>(std::ranges::count_if(vChests[0].inventory.entries(), [](InventoryEntry entry) { return entry->isGold(); }));
    });
    auto receiptTape = tapes.custom([] { return chestReceipt(0).has_value(); });
    auto rerollTape = tapes.custom([] { return rerollShown(); });
    test.startTaping();
    game.tick();

    ASSERT_NO_FATAL_FAILURE(openFortuneChest(game));
    for (int i = 0; i < 20 && !goldCell(0); ++i) {
        game.pressGuiButton("Chest_Reroll");
        game.tick();
    }
    ASSERT_TRUE(goldCell(0));
    clickChestCell(game, 0, *goldCell(0));

    EXPECT_EQ(goldTape.size(), 2);
    EXPECT_GT(goldTape.delta(), 0);
    EXPECT_EQ(pilesTape.adjacentDeltas().back(), -1);
    EXPECT_EQ(receiptTape, tape(true, false));
    EXPECT_EQ(rerollTape, tape(false, true, false));
}

GAME_TEST(MM8FortuneChests, ChestOpensWithItsNativeLootAndNoRerollWhileFortunesTurnIsOff) {
    // With Fortune's Turn off at launch, the first Dagger Wound chest should open with the loot it shows with the mod on,
    // offer no Reroll, keep no receipt and give up its Power Stone as usual.
    std::vector<std::vector<int>> layouts;
    for (bool launched : {true, false}) {
        SCOPED_TRACE(launched);
        test.prepareForNextTest();
        MM8FortuneLaunchFlags flags(launched);
        createClassProfileHero(game);
        auto rerollTape = tapes.custom([] { return rerollShown(); });
        auto receiptTape = tapes.custom([] { return chestReceipt(0).has_value(); });
        auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
        test.startTaping();
        game.tick();

        ASSERT_NO_FATAL_FAILURE(openFortuneChest(game));
        layouts.push_back(chestLayout(0));
        const auto powerStone = vChests[0].inventory.find(kPowerStone);
        ASSERT_TRUE(powerStone);
        clickChestCell(game, 0, powerStone.geometry().topLeft());
        test.stopTaping();

        EXPECT_EQ(rerollTape, launched ? tape(false, true, false) : tape(false));
        EXPECT_EQ(receiptTape, launched ? tape(true, false) : tape(false));
        EXPECT_EQ(heldTape, tape(ITEM_NULL, kPowerStone));
    }
    ASSERT_EQ(layouts.size(), 2u);
    EXPECT_EQ(layouts[1], layouts[0]);
}

GAME_TEST(MM8FortuneChests, AuthoredAndStartingReservationsExhaustRandomArtifacts) {
    // An unvisited fixed carrier could leave its artifact eligible for a second copy from random treasure.
    MM8AllArtifactsFlag mod;
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    for (int item : mm8::nativeReservedArtifacts)
        ASSERT_TRUE(pParty->mm8GeneratedArtifacts[item - 500]);
    pParty->mm8GeneratedArtifacts.fill(true); // Declared fixture: the party already knows all other candidates.
    for (int item : {510, 512, 532})
        pParty->mm8GeneratedArtifacts[item - 500] = false;

    Item offer;
    auto generated = tapes.custom([] { return std::ranges::count(pParty->mm8GeneratedArtifacts, true); });
    test.startTaping();
    game.tick();
    game.runGameRoutine([&] { EXPECT_FALSE(offer.GenerateArtifact()); });
    game.tick();

    EXPECT_EQ(offer.itemId, ITEM_NULL);
    EXPECT_EQ(generated, tape(std::ptrdiff_t{40}));
}
