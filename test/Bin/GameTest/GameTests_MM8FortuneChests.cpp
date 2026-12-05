#include <cstdlib>
#include <algorithm>
#include <cstring>
#include <memory>
#include <string>

#include "Testing/Game/GameTest.h"
#include "MM8ChestTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/Evt/Processor.h"
#include "Engine/MM8/MM8ArcomageRules.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Snapshots/MM8ForkState.h"
#include "Engine/Snapshots/MM8ChestSnapshot.h"
#include "Engine/Snapshots/EntitySnapshots.h"
#include "Engine/Snapshots/MM8LiveItems.h"

#include "GUI/GUIButton.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/MM8ChestLayout.h"

#include "Library/Environment/Interface/Environment.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Utility/Memory/Blob.h"
#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"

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
