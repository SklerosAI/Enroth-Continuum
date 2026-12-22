#include <algorithm>
#include <array>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

#ifndef _WIN32
#include <unistd.h>
#endif

#include "Testing/Game/GameTest.h"

#include "MM8ClassPackTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8ProfileTestHelpers.h"

#include "Arcomage/Arcomage.h"
#include "Engine/AttackList.h"
#include "Engine/mm7_data.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/CrashAutosave.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionPersistence.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8SessionRestore.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Party.h"
#include "Engine/PartyPlacement.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Snapshots/MM8ItemSnapshot.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Snapshots/MM8SessionHeader.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "Engine/Spells/CastSpellInfo.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Timer.h"
#include "Engine/TurnEngine/TurnEngine.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/GUIProgressBar.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/MM8SaveLoadMenu.h"
#include "GUI/UI/UIRest.h"
#include "GUI/UI/UIChest.h"
#include "GUI/UI/UISpell.h"
#include "GUI/UI/UIMainMenu.h"
#include "GUI/UI/UIStatusBar.h"
#include "Io/Mouse.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Utility/Exception.h"
#include "Utility/Math/TrigLut.h"
#include "Utility/ScopeGuard.h"

// Exact disabled filters run only against the harness's marked disposable native profile. File copies below
// are explicit collision fixtures derived from an actual UI save, never fabricated gameplay packets.
namespace save_boundary_test {

static bool runsAsRoot() {
#ifdef _WIN32
    return false;
#else
    return geteuid() == 0;
#endif
}

static std::map<std::string, std::string> files() {
    const auto profile = mm8::startupSessionProfile();
    if (!profile)
        throw Exception("MM8 save boundary control requires its admitted disposable profile");
    std::map<std::string, std::string> result;
    for (const auto &entry : std::filesystem::directory_iterator(*profile / "saves")) {
        if (!entry.is_regular_file())
            throw Exception("Disposable save fixture contains a non-file endpoint");
        const std::string name = entry.path().filename().string();
        result.emplace(name, std::string(ufs->read("saves/" + name).str()));
    }
    return result;
}

static std::string crashAutosaveBytes() {
    // Bytes of the crash autosave, empty while there is none.
    const auto all = files();
    const auto found = all.find("crashsave.mm8");
    return found == all.end() ? std::string() : found->second;
}

static std::map<std::string, std::string> otherSaves() {
    // Every file in the saves folder but the crash autosave and its backup, with its bytes.
    auto result = files();
    std::erase_if(result, [](const auto &file) { return file.first.starts_with("crashsave."); });
    return result;
}

static void crashGame(EngineController &game) {
    // An exception leaves the code that runs the game, the way one leaves the game loop when the game crashes.
    game.runGameRoutine([] {
        EXPECT_THROW(callWithCrashAutosave([] { throw Exception("Test crash"); }), Exception);
    });
}

static std::string onlyQuickSave() {
    std::string result;
    for (const auto &[name, bytes] : files()) {
        if (!name.starts_with("quicksave") || !name.ends_with(".mm8"))
            continue;
        if (!result.empty())
            throw Exception("Expected one quick save in the disposable profile, found {} and {}", result, name);
        result = name;
    }
    if (result.empty())
        throw Exception("Expected a quick save in the disposable profile");
    return result;
}

static std::string receiptBytes() {
    const auto receipt = retainMM8SessionPacket(*pParty);
    if (!receipt)
        throw Exception("Boundary control requires a retained complete packet");
    Blob bytes;
    serialize(*receipt, &bytes);
    return std::string(bytes.str());
}

static std::unique_ptr<MM8StagedSession> saved(std::string_view name) {
    auto value = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), name, engine->_mm8SessionResources->view());
    if (!value || value->fromBackup)
        throw Exception("Expected a complete primary at {}", name);
    return std::move(value->session);
}

static void openSave(EngineController &game, bool shortcut = false) {
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    if (shortcut)
        game.pressAndReleaseKey(PlatformKey::KEY_S);
    else
        game.pressGuiButton("GameMenu_SaveGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_SAVEGAME);
}

static int row(std::string_view name) {
    const auto &slots = saveLoadMenu()->slots();
    const auto found = std::ranges::find(slots, name, &SavegameSlot::fileName);
    if (found == slots.end() || found - slots.begin() >= 10)
        throw Exception("Expected visible disposable save row {}", name);
    return static_cast<int>(found - slots.begin());
}

static void typeName(EngineController &game, std::initializer_list<PlatformKey> keys, bool replace) {
    if (replace) {
        for (int i = 0; i < 19; ++i) {
            game.pressAndReleaseKey(PlatformKey::KEY_BACKSPACE);
            game.tick();
        }
    }
    for (PlatformKey key : keys) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick(8);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

static void newSave(EngineController &game, std::initializer_list<PlatformKey> keys, bool shortcut = false) {
    ASSERT_NO_FATAL_FAILURE(openSave(game, shortcut));
    game.pressGuiButton("SaveMenu_Slot0");
    game.tick(2);
    ASSERT_TRUE(saveLoadMenu()->selectedSlot().fileName.empty());
    game.pressGuiButton("SaveMenu_Save");
    game.tick(3);
    ASSERT_EQ(pGUIWindow_CurrentMenu->keyboard_input_status, WINDOW_INPUT_IN_PROGRESS);
    ASSERT_NO_FATAL_FAILURE(typeName(game, keys, false));
}

static void overwrite(EngineController &game, std::string_view name) {
    ASSERT_NO_FATAL_FAILURE(openSave(game));
    game.pressGuiButton(fmt::format("SaveMenu_Slot{}", row(name)));
    game.tick(2);
    ASSERT_EQ(saveLoadMenu()->selectedSlot().fileName, name);
    game.pressGuiButton("SaveMenu_Save");
    game.tick(8);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_EQ(engine->_lastLoadedSaveFileName, name);
}

static void expectLoaded(EngineController &game, int gold, std::string_view name) {
    finishClassProfileLoad(game);
    ASSERT_FALSE(mm8::testing::hasLoadGameOverride());
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_EQ(pParty->GetGold(), gold);
    EXPECT_EQ(engine->_lastLoadedSaveFileName, name);
    EXPECT_EQ(pParty->pCharacters.rosterSize(), 50);
    EXPECT_FALSE(engineFlags & ENGINE_LOADING_SAVEGAME);
    EXPECT_NO_THROW(retainMM8ImportedSessionBacking(*pParty));
}

static void quickLoad(EngineController &game, int gold, std::string_view name) {
    const auto before = files();
    game.pressAndReleaseKey(PlatformKey::KEY_F9);
    ASSERT_NO_FATAL_FAILURE(expectLoaded(game, gold, name));
    EXPECT_EQ(files(), before); // Loading may not repair, rewrite or rotate either endpoint.
}

// Full represented physical item bytes and placement plus lifecycle/progression for all50 owners. The receipt,
// maps, RNG and resources are checked separately. This signature performs no writes or live-state normalization.
static std::string owners() {
    std::string result = fmt::format("{}:{}:{}:{}:{}:{}:{}", pParty->GetGold(), pParty->GetBankGold(), pParty->GetFood(),
        pParty->GetPlayingTime().ticks(), pParty->pos.x, pParty->pos.y, pParty->pos.z);
    const auto context = mm8::liveInventoryContext();
    const auto itemBytes = [&](const Item &item) {
        const auto record = item.mm8RawRecord ? captureMM8WorldItem(item, context) : captureMM8DefaultNullItem(item);
        Blob bytes;
        serialize(record, &bytes);
        return std::string(bytes.str());
    };
    result += itemBytes(pParty->pPickedItem);
    for (size_t owner = 0; owner < pParty->pCharacters.rosterSize(); ++owner) {
        const Character &body = pParty->pCharacters.rosterAt(owner);
        result += fmt::format("{}:{}:{}:{}:{}:{}:{}", owner, body.health, body.mana, body.uLevel,
            body.uSkillPoints, body.experience, body.timeToRecovery.ticks());
        for (int condition = std::to_underlying(CONDITION_FIRST); condition <= std::to_underlying(CONDITION_LAST); ++condition)
            result += fmt::format(":{}", body.conditions.get(static_cast<Condition>(condition)).ticks());
        for (const auto entry : body.inventory.entries()) {
            const Recti rect = entry.geometry();
            result += fmt::format("[{}:{}:{}:{}:{}:{}:{}]", entry.index(), std::to_underlying(entry.zone()),
                std::to_underlying(entry.slot()), rect.x, rect.y, rect.w, rect.h);
            result += itemBytes(*entry);
        }
    }
    return result;
}

static void refusalMatrix(EngineController &game) {
    // Each row supplies one otherwise inaccessible transient boundary, calls the real quicksave consumer on
    // the game thread, and observes without ticking/settling away the pending operation. No admission bypass.
    const auto refusal = [](std::string_view label) -> std::string_view {
        constexpr std::array<std::string_view, 8> unsettled = {"destructive-actor-filter", "destructive-decoration-filter",
            "pending-map-transition", "paused-clock", "other-screen", "chest-window", "dialogue-window", "menu-window"};
        if (label.starts_with("turn-") || label.ends_with("-turn-mode"))
            return mm8::turnBasedSaveRefusal;
        return std::ranges::contains(unsettled, label) ? "MM8 save could not be confirmed." : mm8::unfinishedActionSaveRefusal;
    };
    const auto guard = [&](std::string_view label, const std::function<void()> &prepare,
                           const std::function<void()> &expectPending, const std::function<void()> &clear) {
        SCOPED_TRACE(label);
        game.runGameRoutine([&] {
            ASSERT_FALSE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
            ASSERT_FALSE(engine->_messageQueue->hasPendingForSave());
            ASSERT_EQ(pPartyActionQueue->uNumActions, 0u);
            ASSERT_EQ(currentRestType, REST_NONE);
            ASSERT_EQ(remainingRestTime, 0_ticks);
            ASSERT_TRUE(attackList.empty());
            ASSERT_FALSE(gameTimer->isPaused());
            ASSERT_EQ(current_screen_type, SCREEN_GAME);
            MM_AT_SCOPE_EXIT(clear());
            ASSERT_NO_FATAL_FAILURE(prepare());
            const auto before = files();
            const auto live = owners();
            const auto random = application->component<EngineRandomComponent>()->captureGameplayState();
            const auto maps = captureMM8MapDeltas(pParty->GetPlayingTime());
            const auto receipt = receiptBytes();
            const auto selection = engine->_lastLoadedSaveFileName;
            const int counter = engine->config->gameplay.QuickSavesCount.value();
            quickSaveGame();
            expectPending();
            EXPECT_EQ(engine->_statusBar->get(), refusal(label));
            EXPECT_EQ(engine->config->gameplay.QuickSavesCount.value(), counter);
            EXPECT_EQ(engine->_lastLoadedSaveFileName, selection);
            EXPECT_EQ(receiptBytes(), receipt);
            EXPECT_EQ(owners(), live);
            EXPECT_EQ(files(), before);
            EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), random);
            const auto after = captureMM8MapDeltas(pParty->GetPlayingTime());
            ASSERT_EQ(after.size(), maps.size());
            for (const auto &[name, bytes] : maps)
                EXPECT_EQ(after.at(name).str(), bytes.str());
        });
    };
    guard("destructive-actor-filter", [] { engine->config->debug.NoActors.setValue(true); },
        [] { EXPECT_TRUE(engine->config->debug.NoActors.value()); }, [] { engine->config->debug.NoActors.setValue(false); });
    guard("destructive-decoration-filter", [] { engine->config->debug.NoDecorations.setValue(true); },
        [] { EXPECT_TRUE(engine->config->debug.NoDecorations.value()); }, [] { engine->config->debug.NoDecorations.setValue(false); });
    guard("pending-map-transition", [] { engine->_pendingTransition = MapDestination(engine->_currentLoadedMapId, MAP_START_POINT_PARTY); },
        [] { EXPECT_TRUE(engine->_pendingTransition); }, [] { engine->_pendingTransition.reset(); });
    guard("current-message", [] { engine->_messageQueue->addMessageCurrentFrame(UIMSG_Attack, 17, 23); }, [] {
        UIMessageType type; int param, param2;
        engine->_messageQueue->peekMessage(&type, &param, &param2);
        EXPECT_EQ(type, UIMSG_Attack); EXPECT_EQ(param, 17); EXPECT_EQ(param2, 23);
    }, [] { engine->_messageQueue->clearAll(); });
    guard("next-message", [] { engine->_messageQueue->addMessageNextFrame(UIMSG_Attack, 29, 31); }, [] {
        EXPECT_FALSE(engine->_messageQueue->haveMessages());
        EXPECT_TRUE(engine->_messageQueue->hasPendingForSave());
    }, [] { engine->_messageQueue->clearAll(); });
    guard("party-turn-mode", [] { pParty->bTurnBasedModeOn = true; }, [] { EXPECT_TRUE(pParty->bTurnBasedModeOn); }, [] { pParty->bTurnBasedModeOn = false; });
    guard("clock-turn-mode", [] { gameTimer->setTurnBased(true); }, [] { EXPECT_TRUE(gameTimer->isTurnBased()); }, [] { gameTimer->setTurnBased(false); });
    guard("turn-phase", [] { pTurnEngine->turn_stage = TE_WAIT; }, [] { EXPECT_EQ(pTurnEngine->turn_stage, TE_WAIT); }, [] { pTurnEngine->turn_stage = TE_NONE; });
    guard("turn-queue", [] { pTurnEngine->pQueue.emplace_back(); }, [] { EXPECT_EQ(pTurnEngine->pQueue.size(), 1u); }, [] { pTurnEngine->pQueue.clear(); });
    guard("turn-pending", [] { pTurnEngine->flags |= TE_HAVE_PENDING_ACTIONS; }, [] { EXPECT_TRUE(pTurnEngine->flags & TE_HAVE_PENDING_ACTIONS); },
        [] { pTurnEngine->flags &= ~TE_HAVE_PENDING_ACTIONS; });
    guard("rest-mode", [] { currentRestType = REST_WAIT; }, [] { EXPECT_EQ(currentRestType, REST_WAIT); }, [] { currentRestType = REST_NONE; });
    guard("rest-time", [] { remainingRestTime = Duration::fromHours(1); }, [] { EXPECT_EQ(remainingRestTime, Duration::fromHours(1)); }, [] { remainingRestTime = 0_ticks; });
    guard("attack-queue", [] { attackList.emplace_back(); }, [] { EXPECT_EQ(attackList.size(), 1u); }, [] { attackList.clear(); });
    guard("paused-clock", [] { gameTimer->setPaused(true); }, [] { EXPECT_TRUE(gameTimer->isPaused()); }, [] { gameTimer->setPaused(false); });
    guard("other-screen", [] { current_screen_type = SCREEN_BOOKS; }, [] { EXPECT_EQ(current_screen_type, SCREEN_BOOKS); }, [] { current_screen_type = SCREEN_GAME; });
    guard("enchantment-in-progress", [] { IsEnchantingInProgress = true; }, [] { EXPECT_TRUE(IsEnchantingInProgress); }, [] { IsEnchantingInProgress = false; });
    guard("enchantment-owner", [] { enchantingActiveCharacter = 0; }, [] { EXPECT_EQ(enchantingActiveCharacter, 0); }, [] { enchantingActiveCharacter = -1; });
    guard("delayed-enchantment-message", [] { AfterEnchClickEventId = UIMSG_Attack; }, [] { EXPECT_EQ(AfterEnchClickEventId, UIMSG_Attack); },
        [] { AfterEnchClickEventId = UIMSG_0; });
    guard("pending-cast", [] { ASSERT_TRUE(pushSpellOrRangedAttack(SPELL_FIRE_FIRE_BOLT, 0, CombinedSkillValue(1, MASTERY_NOVICE), {})); },
        [] { EXPECT_TRUE(CastSpellInfoHelpers::hasPendingSpellCastForSave()); }, [] {
            CastSpellInfoHelpers::cancelSpellCastInProgress();
            EXPECT_FALSE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
        });
    CastSpellInfo targeted;
    guard("targeted-window", [&] { pGUIWindow_CastTargetedSpell = std::make_unique<TargetedSpellUI_Actor>(Pointi(), Sizei(640, 480), &targeted); },
        [] { EXPECT_NE(pGUIWindow_CastTargetedSpell, nullptr); }, [] {
            pGUIWindow_CastTargetedSpell.reset();
            mouse->SetCursorImage("MICON1");
            gameTimer->setPaused(false);
        });
    guard("chest-window", [] { pGUIWindow_CurrentChest = std::make_unique<GUIWindow_Chest>(0); },
        [] { EXPECT_NE(pGUIWindow_CurrentChest, nullptr); EXPECT_EQ(current_screen_type, SCREEN_CHEST); }, [] {
            pGUIWindow_CurrentChest.reset();
            current_screen_type = SCREEN_GAME;
            gameTimer->setPaused(false);
        });
    ASSERT_NE(pArcomageGame, nullptr);
    guard("arcomage-match", [] { pArcomageGame->_gameInProgress = true; }, [] { EXPECT_TRUE(pArcomageGame->_gameInProgress); },
        [] { pArcomageGame->_gameInProgress = false; });
    guard("dialogue-window", [] { pDialogueWindow = std::make_unique<GUIWindow>(WINDOW_DIALOGUE, Pointi(), Sizei(20, 20)); },
        [] { EXPECT_NE(pDialogueWindow, nullptr); }, [] { pDialogueWindow.reset(); });
    guard("menu-window", [] { pGUIWindow_CurrentMenu = std::make_unique<GUIWindow>(WINDOW_GAME_MENU, Pointi(), Sizei(20, 20)); },
        [] { EXPECT_NE(pGUIWindow_CurrentMenu, nullptr); }, [] { pGUIWindow_CurrentMenu.reset(); });
}

// Reuse the same admitted owner boundary for manual-save and failed-load observations. Status-bar diagnostics
// are the intended refusal feedback; every gameplay/file/receipt/selection endpoint remains independently checked.
struct RefusalObservation {
    std::map<std::string, std::string> stored = files();
    std::string live = owners();
    std::string receipt = receiptBytes();
    GameplayRandomState random = application->component<EngineRandomComponent>()->captureGameplayState();
    std::unordered_map<std::string, Blob> maps = captureMM8MapDeltas(pParty->GetPlayingTime());
    std::string selection = engine->_lastLoadedSaveFileName;
    int counter = engine->config->gameplay.QuickSavesCount.value();
    MapId map = engine->_currentLoadedMapId;
    EngineFlags flags = engineFlags;

    void expectUnchanged() const {
        EXPECT_EQ(files(), stored);
        EXPECT_EQ(owners(), live);
        EXPECT_EQ(receiptBytes(), receipt);
        EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), random);
        EXPECT_EQ(engine->_lastLoadedSaveFileName, selection);
        EXPECT_EQ(engine->config->gameplay.QuickSavesCount.value(), counter);
        EXPECT_EQ(engine->_currentLoadedMapId, map);
        EXPECT_EQ(engineFlags, flags);
        EXPECT_EQ(engine->_mm8SessionRestore, nullptr);
        EXPECT_FALSE(engine->_pendingTransition);
        const auto after = captureMM8MapDeltas(pParty->GetPlayingTime());
        ASSERT_EQ(after.size(), maps.size());
        for (const auto &[name, bytes] : maps)
            EXPECT_EQ(after.at(name).str(), bytes.str()) << name;
    }
};

static void manualRefusalMatrix(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(openSave(game));
    game.pressGuiButton(fmt::format("SaveMenu_Slot{}", row("save002.mm8")));
    game.tick(2);
    GUIWindow_SaveLoad *menu = saveLoadMenu();
    ASSERT_EQ(menu->selectedSlot().fileName, "save002.mm8");
    ASSERT_EQ(menu->keyboard_input_status, WINDOW_INPUT_NONE);
    const auto guard = [&](std::string_view label, const std::function<void()> &prepare,
                           const std::function<void()> &expectContext, const std::function<void()> &clear) {
        SCOPED_TRACE(label);
        game.runGameRoutine([&] {
            ASSERT_TRUE(gameTimer->isPaused());
            ASSERT_EQ(current_screen_type, SCREEN_SAVEGAME);
            ASSERT_EQ(pGUIWindow_CurrentMenu.get(), menu);
            ASSERT_EQ(menu->eWindowType, WINDOW_SAVE);
            ASSERT_EQ(menu->keyboard_input_status, WINDOW_INPUT_NONE);
            ASSERT_FALSE(engine->_messageQueue->hasPendingForSave());
            const auto slot = menu->selectedSlot().fileName;
            const auto title = menu->selectedSlot().header.name;
            MM_AT_SCOPE_EXIT(clear());
            ASSERT_NO_FATAL_FAILURE(prepare());
            const RefusalObservation before;
            mm8SaveFromMenu(slot, "Refused checkpoint"); // Real manual-save consumer, no mocked writer.
            ASSERT_NO_FATAL_FAILURE(before.expectUnchanged());
            EXPECT_EQ(menu->selectedSlot().fileName, slot);
            EXPECT_EQ(menu->selectedSlot().header.name, title);
            EXPECT_EQ(pPartyActionQueue->uNumActions, 0u);
            EXPECT_FALSE(engine->_messageQueue->hasPendingForSave());
            ASSERT_NO_FATAL_FAILURE(expectContext());
        });
    };
    guard("manual-running-clock", [] { gameTimer->setPaused(false); }, [] { EXPECT_FALSE(gameTimer->isPaused()); },
        [] { gameTimer->setPaused(true); });
    guard("manual-wrong-screen", [] { current_screen_type = SCREEN_MENU; }, [] { EXPECT_EQ(current_screen_type, SCREEN_MENU); },
        [] { current_screen_type = SCREEN_SAVEGAME; });
    std::unique_ptr<GUIWindow> retainedMenu;
    guard("manual-absent-window", [&] { retainedMenu = std::move(pGUIWindow_CurrentMenu); }, [] { EXPECT_EQ(pGUIWindow_CurrentMenu, nullptr); },
        [&] { pGUIWindow_CurrentMenu = std::move(retainedMenu); });
    guard("manual-wrong-window-type", [&] { menu->eWindowType = WINDOW_LOAD; }, [&] { EXPECT_EQ(menu->eWindowType, WINDOW_LOAD); },
        [&] { menu->eWindowType = WINDOW_SAVE; });
    // These are the only two non-idle values in WindowInputStatus, not invented keyboard states.
    for (WindowInputStatus status : {WINDOW_INPUT_IN_PROGRESS, WINDOW_INPUT_CONFIRMED}) {
        guard(fmt::format("manual-keyboard-{}", std::to_underlying(status)), [&] { menu->keyboard_input_status = status; },
            [&] { EXPECT_EQ(menu->keyboard_input_status, status); }, [&] { menu->keyboard_input_status = WINDOW_INPUT_NONE; });
    }
    game.pressGuiButton("SaveMenu_Cancel");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_MENU);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

static void malformedQuickLoadRefusal(EngineController &game) {
    ASSERT_FALSE(mm8::testing::hasLoadGameOverride());
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    const std::string name = "saves/" + getCurrentQuickSave();
    const std::string primary(ufs->read(name).str());
    const std::string backup(ufs->read(name + ".bak").str());
    // Explicit corrupt-file fixture, derived slot names only. Both endpoints must fail so no valid backup loads.
    // Restore them after the observation; this corruption is never presented as a naturally produced save.
    MM_AT_SCOPE_EXIT(ufs->write(name, Blob::fromString(primary)); ufs->write(name + ".bak", Blob::fromString(backup));
                     pPartyActionQueue->Reset(); gameTimer->setPaused(false));
    game.runGameRoutine([&] {
        ufs->write(name, Blob::fromString("declared malformed primary"));
        ufs->write(name + ".bak", Blob::fromString("declared malformed backup"));
        ASSERT_EQ(pPartyActionQueue->uNumActions, 0u);
        ASSERT_FALSE(engine->_messageQueue->hasPendingForSave());
        // Pausing isolates the exact load-admission boundary from unrelated live AI/recovery/time progression.
        // The queued walk is a declared pending operation; actual F9 refusal must neither execute nor discard it.
        gameTimer->setPaused(true);
        pPartyActionQueue->Add(PARTY_WalkForward);
        engine->_statusBar->clearAll();
    });
    const RefusalObservation before;
    game.pressAndReleaseKey(PlatformKey::KEY_F9);
    game.tick(3);
    game.runGameRoutine([&] {
        ASSERT_NO_FATAL_FAILURE(before.expectUnchanged());
        EXPECT_EQ(current_screen_type, SCREEN_GAME);
        EXPECT_EQ(uGameState, GAME_STATE_PLAYING);
        EXPECT_EQ(engine->_statusBar->get(), "MM8 save could not be loaded."); // Proves F9 reached real file admission.
        EXPECT_TRUE(gameTimer->isPaused());
        ASSERT_EQ(pPartyActionQueue->uNumActions, 1u);
        EXPECT_EQ(pPartyActionQueue->pActions[0], PARTY_WalkForward);
        EXPECT_FALSE(engine->_messageQueue->hasPendingForSave());
        EXPECT_FALSE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
        EXPECT_FALSE(engineFlags & ENGINE_LOADING_SAVEGAME);
    });
}

static void quarantine(EngineController &game, bool completion) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(mm8::testing::hasLoadGameOverride());
    const auto before = files();
    bool seen = false;
    game.runGameRoutine([&] {
        engine->_lastLoadedSaveFileName = "quicksave0.mm8"; // Existing selection must not publish the failed slot.
        const auto fail = [&] {
            seen = true;
            EXPECT_TRUE(gameTimer->isPaused());
            EXPECT_FALSE(engineFlags & ENGINE_LOADING_SAVEGAME); // Builder retires the one-map flag before callbacks.
            EXPECT_EQ(pParty->GetGold(), 2345); // The saved Party really replaced initial live owners.
            EXPECT_NE(engine->_mm8SessionRestore, nullptr);
            EXPECT_THROW(retainMM8ImportedSessionBacking(*pParty), Exception);
            // A save attempted during this genuine partial restore cannot change the published Party or arm
            // capture authority. The loading transaction itself remains pending until the injected failure.
            const auto live = owners();
            const auto selection = engine->_lastLoadedSaveFileName;
            const int counter = engine->config->gameplay.QuickSavesCount.value();
            const auto *restore = engine->_mm8SessionRestore.get();
            quickSaveGame();
            EXPECT_EQ(owners(), live);
            EXPECT_EQ(files(), before);
            EXPECT_EQ(engine->_lastLoadedSaveFileName, selection);
            EXPECT_EQ(engine->config->gameplay.QuickSavesCount.value(), counter);
            EXPECT_EQ(engine->_mm8SessionRestore.get(), restore);
            EXPECT_THROW(retainMM8ImportedSessionBacking(*pParty), Exception);
            pDialogueWindow = std::make_unique<GUIWindow>(WINDOW_DIALOGUE, Pointi(), Sizei(20, 20));
            pPartyActionQueue->Add(PARTY_WalkForward);
            engine->_messageQueue->addMessageCurrentFrame(UIMSG_MainMenu_ShowPartyCreationWnd);
            engine->_messageQueue->addMessageNextFrame(UIMSG_MainMenu_ShowPartyCreationWnd);
            throw Exception("Declared post-publication save-boundary fault");
        };
        if (completion)
            mm8::testing::setRestoreCompletionCheckpoint(fail);
        else
            mm8::testing::setRestorePreEventCheckpoint(fail);
    });
    MM_AT_SCOPE_EXIT(mm8::testing::setRestorePreEventCheckpoint({}); mm8::testing::setRestoreCompletionCheckpoint({}));
    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(3);
    game.pressGuiButton(fmt::format("LoadMenu_Slot{}", row("save002.mm8")));
    game.tick(2);
    game.pressGuiButton("LoadMenu_Load");
    for (int frame = 0; frame < 600 && (!seen || GetCurrentMenuID() != MENU_MAIN); ++frame)
        game.tick();
    ASSERT_TRUE(seen);
    game.tick(8); // Stale current/next-frame creation messages must not escape quarantine.
    EXPECT_EQ(GetCurrentMenuID(), MENU_MAIN);
    EXPECT_TRUE(gameTimer->isPaused());
    EXPECT_TRUE(animTimer->isPaused());
    EXPECT_FALSE(engine->_pendingTransition);
    EXPECT_EQ(engine->_mm8SessionRestore, nullptr);
    EXPECT_FALSE(engineFlags & (ENGINE_LOADING_SAVEGAME | ENGINE_SKIP_NEXT_WORLD_UPDATE | ENGINE_SKIP_NEXT_USER_INPUT));
    EXPECT_EQ(pPartyActionQueue->uNumActions, 0u);
    EXPECT_FALSE(engine->_messageQueue->hasPendingForSave());
    EXPECT_EQ(pDialogueWindow, nullptr);
    EXPECT_TRUE(std::ranges::none_of(lWindowList, [](GUIWindow *window) { return window->eWindowType == WINDOW_DIALOGUE; }));
    EXPECT_THROW(retainMM8ImportedSessionBacking(*pParty), Exception);
    EXPECT_THROW(retainMM8NewSessionBacking(*pParty), Exception);
    EXPECT_EQ(engine->_lastLoadedSaveFileName, "quicksave0.mm8");
    EXPECT_EQ(files(), before);
}

static constexpr MonsterId cyclops = static_cast<MonsterId>(91);

static void standOutsideTheFirstHouse(EngineController &game) {
    // No hostile monster stands near this door of the first map, so the rest key opens the rest screen here.
    pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(107));
    game.goToGame();
}

static void spawnCyclopsBehind(EngineController &game) {
    const Vec3f forward(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    game.spawnMonster(pParty->pos - forward * 600, cyclops, SPAWN_DUMMY);
}

static auto hostileCyclopes(CommonTapeRecorder &tapes) {
    return tapes.custom([] {
        return static_cast<int>(std::ranges::count_if(pActors, [](const Actor &actor) {
            return actor.monsterId == cyclops && actor.aiState != Dead && actor.ActorEnemy();
        }));
    });
}

} // namespace save_boundary_test

GAME_TEST(MM8SaveBoundaries, DISABLED_WriteProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(mm8::testing::hasLoadGameOverride());
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    engine->config->debug.NoDamage.setValue(true); // Declared scene protection, not earned combat.
    pParty->SetGold(1234); // Distinct supplied save-state marker, not an earned campaign reward.
    ASSERT_NO_FATAL_FAILURE(save_boundary_test::newSave(game, {PlatformKey::KEY_A, PlatformKey::KEY_L, PlatformKey::KEY_P, PlatformKey::KEY_H, PlatformKey::KEY_A}));
    const std::string first(ufs->read("saves/save000.mm8").str());
    std::filesystem::copy_file(*mm8::startupSessionProfile() / "saves/save000.mm8", *mm8::startupSessionProfile() / "saves/save001.mm8.bak");
    ASSERT_NO_FATAL_FAILURE(save_boundary_test::newSave(game, {PlatformKey::KEY_B, PlatformKey::KEY_E, PlatformKey::KEY_T, PlatformKey::KEY_A}, true));
    EXPECT_TRUE(ufs->exists("saves/save002.mm8"));
    EXPECT_FALSE(ufs->exists("saves/save001.mm8"));
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), first);
    EXPECT_EQ(ufs->read("saves/save001.mm8.bak").str(), first);
    EXPECT_EQ(save_boundary_test::saved("save002.mm8")->header().title(), "beta");
    const std::string beta(ufs->read("saves/save002.mm8").str());
    ASSERT_NO_FATAL_FAILURE(save_boundary_test::openSave(game));
    game.doubleClickGuiButton(fmt::format("SaveMenu_Slot{}", save_boundary_test::row("save002.mm8")));
    game.tick(2);
    ASSERT_EQ(pGUIWindow_CurrentMenu->keyboard_input_status, WINDOW_INPUT_IN_PROGRESS);
    ASSERT_NO_FATAL_FAILURE(save_boundary_test::typeName(game,
        {PlatformKey::KEY_G, PlatformKey::KEY_A, PlatformKey::KEY_M, PlatformKey::KEY_M, PlatformKey::KEY_A}, true));
    EXPECT_EQ(save_boundary_test::saved("save002.mm8")->header().title(), "gamma");
    EXPECT_EQ(ufs->read("saves/save002.mm8.bak").str(), beta);
    const std::string gamma(ufs->read("saves/save002.mm8").str());
    ASSERT_NO_FATAL_FAILURE(save_boundary_test::overwrite(game, "save002.mm8"));
    EXPECT_EQ(ufs->read("saves/save002.mm8.bak").str(), gamma);
    engine->config->gameplay.QuickSavesCount.setValue(4); // Native five-slot wrap fixture.
    std::string firstQuick;
    for (int count = 0; count < 6; ++count) {
        game.pressAndReleaseKey(PlatformKey::KEY_F5);
        game.tick(8);
        EXPECT_EQ(engine->config->gameplay.QuickSavesCount.value(), count % 5);
        EXPECT_EQ(engine->_lastLoadedSaveFileName, fmt::format("quicksave{}.mm8", count % 5));
        EXPECT_EQ(save_boundary_test::saved(getCurrentQuickSave())->party().GetGold(), 1234);
        if (!count)
            firstQuick = ufs->read("saves/quicksave0.mm8").str();
    }
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8.bak").str(), firstQuick);
    // Named in-game load uses the real row double-click route, independently of the Load action button.
    const auto beforeNamedLoad = save_boundary_test::files();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressAndReleaseKey(PlatformKey::KEY_L);
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_LOADGAME);
    game.doubleClickGuiButton(fmt::format("LoadMenu_Slot{}", save_boundary_test::row("save002.mm8")));
    ASSERT_NO_FATAL_FAILURE(save_boundary_test::expectLoaded(game, 1234, "save002.mm8"));
    EXPECT_EQ(save_boundary_test::files(), beforeNamedLoad);
    ASSERT_NO_FATAL_FAILURE(save_boundary_test::refusalMatrix(game));
    ASSERT_NO_FATAL_FAILURE(save_boundary_test::manualRefusalMatrix(game));
    ASSERT_NO_FATAL_FAILURE(save_boundary_test::malformedQuickLoadRefusal(game));
    ASSERT_NO_FATAL_FAILURE(save_boundary_test::quickLoad(game, 1234, "quicksave0.mm8")); // Playing.
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_MENU);
    ASSERT_NO_FATAL_FAILURE(save_boundary_test::quickLoad(game, 1234, "quicksave0.mm8")); // Game menu.
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressAndReleaseKey(PlatformKey::KEY_L);
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_LOADGAME);
    ASSERT_NO_FATAL_FAILURE(save_boundary_test::quickLoad(game, 1234, "quicksave0.mm8")); // Load menu.
    game.goToMainMenu();
    ASSERT_NO_FATAL_FAILURE(save_boundary_test::quickLoad(game, 1234, "quicksave0.mm8")); // Main Menu.
}

GAME_TEST(MM8SaveBoundaries, DISABLED_ContinueProfile) {
    ASSERT_FALSE(mm8::testing::hasLoadGameOverride());
    const auto before = save_boundary_test::files();
    loadClassProfile(game, "save002.mm8");
    EXPECT_EQ(pParty->GetGold(), 1234);
    EXPECT_EQ(save_boundary_test::files(), before);
    engine->config->debug.NoDamage.setValue(true);
    pParty->SetGold(2345); // Declared changed-state marker for the next ordinary save, not reward credit.
    ASSERT_NO_FATAL_FAILURE(save_boundary_test::overwrite(game, "save002.mm8"));
    EXPECT_EQ(ufs->read("saves/save002.mm8.bak").str(), before.at("save002.mm8"));
    EXPECT_EQ(save_boundary_test::saved("save002.mm8")->party().GetGold(), 2345);
}

GAME_TEST(MM8SaveBoundaries, DISABLED_VerifyProfile) {
    ASSERT_FALSE(mm8::testing::hasLoadGameOverride());
    const auto before = save_boundary_test::files();
    loadClassProfile(game, "save002.mm8");
    EXPECT_EQ(pParty->GetGold(), 2345);
    EXPECT_EQ(save_boundary_test::saved("save002.mm8")->header().title(), "gamma");
    EXPECT_EQ(save_boundary_test::files(), before);
    EXPECT_NO_THROW(retainMM8ImportedSessionBacking(*pParty));
}

GAME_TEST(MM8SaveBoundaries, DISABLED_WorldFaultQuarantinesToMainMenu) {
    ASSERT_NO_FATAL_FAILURE(save_boundary_test::quarantine(game, false));
}

GAME_TEST(MM8SaveBoundaries, DISABLED_CompletionFaultQuarantinesToMainMenu) {
    ASSERT_NO_FATAL_FAILURE(save_boundary_test::quarantine(game, true));
}

GAME_TEST(MM8SaveBoundaries, DISABLED_UnreadableSavesRefuseQuickSave) {
    // Quick saving into an unreadable saves folder reported an unconfirmed save instead of naming the folder.
    if (save_boundary_test::runsAsRoot())
        GTEST_SKIP() << "Root reads folders whatever their permissions.";
    createClassProfileHero(game);
    saveClassProfile(game, true);
    const auto saved = save_boundary_test::files();
    const auto saves = *mm8::startupSessionProfile() / "saves";
    auto screen = tapes.screen();
    auto status = tapes.statusBar();
    auto quickSaves = tapes.config(engine->config->gameplay.QuickSavesCount);
    test.startTaping();
    std::filesystem::permissions(saves, std::filesystem::perms::none);
    MM_AT_SCOPE_EXIT(std::error_code error; std::filesystem::permissions(saves, std::filesystem::perms::owner_all, error));
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick();
    EXPECT_EQ(screen, tape(SCREEN_GAME));
    EXPECT_CONTAINS(status, std::string("The MM8 saves folder cannot be read."));
    EXPECT_EQ(quickSaves.size(), 1);
    std::filesystem::permissions(saves, std::filesystem::perms::owner_all);
    EXPECT_EQ(save_boundary_test::files(), saved); // The folder can't be taped while it's unreadable.
}

GAME_TEST(MM8SaveBoundaries, DISABLED_UnreadableSavesRefuseSaveMenu) {
    // Opening the Save menu over an unreadable saves folder crashed the game with a filesystem exception.
    if (save_boundary_test::runsAsRoot())
        GTEST_SKIP() << "Root reads folders whatever their permissions.";
    createClassProfileHero(game);
    saveClassProfile(game, true);
    const auto saved = save_boundary_test::files();
    const auto saves = *mm8::startupSessionProfile() / "saves";
    auto screen = tapes.screen();
    auto status = tapes.statusBar();
    test.startTaping();
    game.tick();
    std::filesystem::permissions(saves, std::filesystem::perms::none);
    MM_AT_SCOPE_EXIT(std::error_code error; std::filesystem::permissions(saves, std::filesystem::perms::owner_all, error));
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressAndReleaseKey(PlatformKey::KEY_S);
    game.tick(3);
    EXPECT_EQ(screen, tape(SCREEN_GAME, SCREEN_MENU));
    EXPECT_CONTAINS(status, std::string("The MM8 saves folder cannot be read."));
    std::filesystem::permissions(saves, std::filesystem::perms::owner_all);
    EXPECT_EQ(save_boundary_test::files(), saved); // The folder can't be taped while it's unreadable.
}

GAME_TEST(MM8SaveBoundaries, DISABLED_UnreadableSavesRefuseLoadMenu) {
    // Opening the Load menu over an unreadable saves folder crashed the game with a filesystem exception.
    if (save_boundary_test::runsAsRoot())
        GTEST_SKIP() << "Root reads folders whatever their permissions.";
    createClassProfileHero(game);
    saveClassProfile(game, true);
    const auto saved = save_boundary_test::files();
    const auto saves = *mm8::startupSessionProfile() / "saves";
    auto screen = tapes.screen();
    auto status = tapes.statusBar();
    test.startTaping();
    game.tick();
    std::filesystem::permissions(saves, std::filesystem::perms::none);
    MM_AT_SCOPE_EXIT(std::error_code error; std::filesystem::permissions(saves, std::filesystem::perms::owner_all, error));
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressAndReleaseKey(PlatformKey::KEY_L);
    game.tick(3);
    EXPECT_EQ(screen, tape(SCREEN_GAME, SCREEN_MENU));
    EXPECT_CONTAINS(status, std::string("The MM8 saves folder cannot be read."));
    std::filesystem::permissions(saves, std::filesystem::perms::owner_all);
    EXPECT_EQ(save_boundary_test::files(), saved); // The folder can't be taped while it's unreadable.
}

GAME_TEST(MM8SaveBoundaries, DISABLED_QuickSaveWhileWalking) {
    // Quick saving while walking was refused and reported as an unconfirmed save.
    createClassProfileHero(game);
    auto position = tapes.custom([] { return pParty->pos; });
    auto status = tapes.statusBar();
    auto quickSaves = tapes.config(engine->config->gameplay.QuickSavesCount);
    auto selection = tapes.custom([] { return engine->_lastLoadedSaveFileName; });
    test.startTaping();
    game.pressKey(PlatformKey::KEY_UP);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick();
    game.releaseKey(PlatformKey::KEY_UP);
    EXPECT_EQ(position.size(), 2); // The party also moved on the frame it saved.
    EXPECT_CONTAINS(status, localization->str(LSTR_GAME_SAVED));
    EXPECT_EQ(quickSaves.size(), 2);
    EXPECT_EQ(selection.back(), getCurrentQuickSave());
}

GAME_TEST(MM8SaveBoundaries, DISABLED_TurnBasedModeRefusesSaving) {
    // Saving in turn-based mode reported an unconfirmed save, and the Save menu refused only after a name was typed.
    const std::string refusal(mm8::turnBasedSaveRefusal);
    for (bool turnBased : {false, true}) {
        SCOPED_TRACE(turnBased);
        test.prepareForNextTest();
        createClassProfileHero(game);
        auto turnMode = tapes.turnBasedMode();
        auto screen = tapes.screen();
        auto status = tapes.statusBar();
        auto quickSaves = tapes.config(engine->config->gameplay.QuickSavesCount);
        test.startTaping();
        if (turnBased)
            game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
        game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_F5);
        game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick(2);
        game.pressAndReleaseKey(PlatformKey::KEY_S);
        game.tick(3);
        EXPECT_EQ(turnMode, tape(turnBased));
        EXPECT_EQ(quickSaves.size(), turnBased ? 1 : 2);
        if (turnBased) {
            EXPECT_EQ(screen, tape(SCREEN_GAME, SCREEN_MENU));
            EXPECT_CONTAINS(status, refusal);
        } else {
            EXPECT_EQ(screen, tape(SCREEN_GAME, SCREEN_MENU, SCREEN_SAVEGAME));
            EXPECT_MISSES(status, refusal);
        }
    }
}

GAME_TEST(MM8SaveBoundaries, DISABLED_ModalScreensIgnoreQuickSave) {
    // F5 saves only from the game screen. Over the character screen, the quest book, the rest screen and the game menu
    // it does nothing at all, as in MM8.
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(save_boundary_test::standOutsideTheFirstHouse(game));
    auto screen = tapes.screen();
    auto status = tapes.statusBar();
    auto quickSaves = tapes.config(engine->config->gameplay.QuickSavesCount);
    test.startTaping();
    for (PlatformKey key : {PlatformKey::KEY_I, PlatformKey::KEY_Q, PlatformKey::KEY_R, PlatformKey::KEY_ESCAPE}) {
        game.pressAndReleaseKey(key);
        game.tick(2);
        game.pressAndReleaseKey(PlatformKey::KEY_F5);
        game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick(2);
    }
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick();
    EXPECT_EQ(screen, tape(SCREEN_GAME, SCREEN_CHARACTERS, SCREEN_GAME, SCREEN_BOOKS, SCREEN_GAME, SCREEN_REST, SCREEN_GAME,
        SCREEN_MENU, SCREEN_GAME));
    EXPECT_EQ(quickSaves.size(), 2);
    EXPECT_MISSES(status, std::string("MM8 save could not be confirmed."));
    EXPECT_CONTAINS(status, localization->str(LSTR_GAME_SAVED));
}

GAME_TEST(MM8SaveBoundaries, DISABLED_TargetedSpellRefusesQuickSave) {
    // F5 while a spell waits for its target refuses with a message and leaves the spell waiting. Once the spell is
    // cast F5 saves.
    createClassProfileHero(game);
    Character &caster = pParty->pCharacters[0];
    caster.setSkillValue(SKILL_BODY, CombinedSkillValue(5, MASTERY_NOVICE)); // Declared caster fixture.
    caster.setSpellKnown(SPELL_BODY_FIRST_AID);
    caster.mana = 100;
    caster.health = 1;
    auto status = tapes.statusBar();
    auto quickSaves = tapes.config(engine->config->gameplay.QuickSavesCount);
    auto health = charTapes.hp(0);
    auto mana = charTapes.mp(0);
    test.startTaping();
    game.castSpell(0, SPELL_BODY_FIRST_AID);
    game.tick();
    ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick();
    ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
    game.tick();
    ASSERT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick();
    EXPECT_CONTAINS(status, std::string(mm8::unfinishedActionSaveRefusal));
    EXPECT_CONTAINS(status, localization->str(LSTR_GAME_SAVED));
    EXPECT_EQ(quickSaves.size(), 2);
    EXPECT_EQ(health.size(), 2); // First Aid healed once.
    EXPECT_EQ(health.front(), 1);
    EXPECT_EQ(mana.size(), 2);
}

GAME_TEST(MM8SaveBoundaries, DISABLED_CrashAutosaveWritesOnlyItsOwnSlot) {
    // A crash in play saves into the crash autosave, which the Load menu shows. A crash off the game screen, or while
    // the crash autosave is off as it is for tests, saves nothing. No other save changes.
    MM_AT_SCOPE_EXIT(setCrashAutosaveEnabled(false));
    createClassProfileHero(game);
    auto screen = tapes.screen();
    auto crashSlot = tapes.custom([] { return save_boundary_test::crashAutosaveBytes(); });
    auto others = tapes.custom([] { return save_boundary_test::otherSaves(); });
    auto selection = tapes.custom([] { return engine->_lastLoadedSaveFileName; });
    auto texts = tapes.drawnTexts();
    test.startTaping();

    save_boundary_test::crashGame(game);
    game.tick(100); // Five game minutes pass.
    setCrashAutosaveEnabled(true);
    save_boundary_test::crashGame(game);
    game.tick(100);
    game.pressAndReleaseKey(PlatformKey::KEY_I);
    game.tick(2); // The key queues the character screen for the next frame.
    save_boundary_test::crashGame(game);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(100); // The character screen closes and five more game minutes pass.
    save_boundary_test::crashGame(game);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_LoadGame");
    game.tick(3);

    EXPECT_EQ(screen, tape(SCREEN_GAME, SCREEN_CHARACTERS, SCREEN_GAME, SCREEN_MENU, SCREEN_LOADGAME));
    EXPECT_EQ(crashSlot.size(), 3); // None, then the first crash on, then the last one replaced it.
    EXPECT_TRUE(crashSlot.front().empty());
    EXPECT_EQ(save_boundary_test::saved("crashsave.mm8")->header().title(), crashAutosaveStoredTitle);
    EXPECT_EQ(others.size(), 1);
    EXPECT_TRUE(others.front().contains("autosave.mm8")); // The new game's autosave.
    EXPECT_EQ(selection.size(), 1); // The Save menu still preselects what it did.
    EXPECT_CONTAINS(texts.flatten(), [](const DrawnText &text) { return text.text == crashAutosaveTitle(); });
}

GAME_TEST(MM8WalkingSaveProfile, DISABLED_WriteProfile) {
    // A quick save taken while walking loads in a new process. This process takes it with the forward key held.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(mm8::testing::hasLoadGameOverride());
    createClassProfileHero(game);
    pParty->SetGold(1234);
    auto position = tapes.custom([] { return pParty->pos; });
    auto time = tapes.time();
    auto status = tapes.statusBar();
    test.startTaping();
    game.tick(); // Record the party standing before the input changes it.
    game.pressKey(PlatformKey::KEY_UP);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick();
    game.releaseKey(PlatformKey::KEY_UP);
    test.stopTaping();
    EXPECT_CONTAINS(status, localization->str(LSTR_GAME_SAVED));
    ASSERT_EQ(position.size(), 3); // Standing, a step on the frame before the save, and one on the frame of the save.
    ASSERT_EQ(time.size(), 3);
    const auto quick = save_boundary_test::saved(save_boundary_test::onlyQuickSave());
    EXPECT_EQ(quick->party().pos, position[1]); // F5 is handled before the frame's movement.
    EXPECT_EQ(quick->party().playing_time, time[1]);
    EXPECT_EQ(quick->party().GetGold(), 1234);
    EXPECT_EQ(quick->header().mapName(), "out01.odm");
    saveClassProfile(game, true); // The reader processes require an ordinary primary save.
}

GAME_TEST(MM8WalkingSaveProfile, DISABLED_ContinueProfile) {
    // The quick save taken while walking loads where it was taken, and the party walks on and saves again.
    ASSERT_FALSE(mm8::testing::hasLoadGameOverride());
    const auto before = save_boundary_test::files();
    const std::string quickName = save_boundary_test::onlyQuickSave();
    const auto quick = save_boundary_test::saved(quickName);
    auto position = tapes.custom([] { return pParty->pos; });
    auto time = tapes.time();
    auto gold = tapes.gold();
    auto map = tapes.map();
    test.startTaping();
    loadClassProfile(game, quickName);
    game.pressKey(PlatformKey::KEY_UP);
    game.tick();
    game.releaseKey(PlatformKey::KEY_UP);
    test.stopTaping();
    EXPECT_CONTAINS(position, quick->party().pos);
    EXPECT_CONTAINS(time, quick->party().playing_time);
    EXPECT_EQ(gold.back(), 1234);
    EXPECT_EQ(map.back(), pMapTable->GetMapInfo(quick->header().mapName()));
    EXPECT_NE(position.back(), quick->party().pos);
    EXPECT_EQ(save_boundary_test::files(), before); // Loading leaves every save as it was.
    pParty->SetGold(2345);
    saveClassProfile(game, false);
    EXPECT_EQ(save_boundary_test::saved("save000.mm8")->party().GetGold(), 2345);
    EXPECT_EQ(save_boundary_test::saved(quickName)->party().pos, quick->party().pos);
}

GAME_TEST(MM8WalkingSaveProfile, DISABLED_VerifyProfile) {
    // The save written after walking on from the quick save loads in a third process, and the party walks on.
    ASSERT_FALSE(mm8::testing::hasLoadGameOverride());
    const auto before = save_boundary_test::files();
    const auto quick = save_boundary_test::saved(save_boundary_test::onlyQuickSave());
    const auto resumed = save_boundary_test::saved("save000.mm8");
    auto position = tapes.custom([] { return pParty->pos; });
    auto gold = tapes.gold();
    auto map = tapes.map();
    test.startTaping();
    loadClassProfile(game, "save000.mm8");
    game.pressKey(PlatformKey::KEY_UP);
    game.tick();
    game.releaseKey(PlatformKey::KEY_UP);
    test.stopTaping();
    EXPECT_CONTAINS(position, resumed->party().pos);
    EXPECT_NE(position.back(), resumed->party().pos);
    EXPECT_EQ(gold.back(), 2345);
    EXPECT_EQ(map.back(), pMapTable->GetMapInfo(resumed->header().mapName()));
    EXPECT_NE(resumed->party().pos, quick->party().pos);
    EXPECT_GT(resumed->party().playing_time, quick->party().playing_time);
    EXPECT_EQ(save_boundary_test::files(), before); // Loading leaves every save as it was.
}

GAME_TEST(MM8CombatSaveProfile, DISABLED_WriteProfile) {
    // A quick save taken with a hostile monster near the party loads in a new process with the monster still there and
    // hostile. This process takes the quick save right after the rest key was refused for that monster.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(mm8::testing::hasLoadGameOverride());
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(save_boundary_test::standOutsideTheFirstHouse(game));
    engine->config->debug.NoDamage.setValue(true); // Declared scene protection, the fight itself is not under test.
    save_boundary_test::spawnCyclopsBehind(game);
    auto status = tapes.statusBar();
    auto cyclopes = save_boundary_test::hostileCyclopes(tapes);
    test.startTaping();
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick();
    test.stopTaping();
    EXPECT_EQ(cyclopes, tape(1));
    EXPECT_CONTAINS(status, localization->str(LSTR_THERE_ARE_HOSTILE_ENEMIES_NEAR));
    EXPECT_CONTAINS(status, localization->str(LSTR_GAME_SAVED));
    EXPECT_EQ(save_boundary_test::saved(save_boundary_test::onlyQuickSave())->header().mapName(), "out01.odm");
    saveClassProfile(game, true); // The reader processes require an ordinary primary save.
}

GAME_TEST(MM8CombatSaveProfile, DISABLED_ContinueProfile) {
    // The quick save taken next to the hostile monster loads with the monster still hostile, and the party saves again
    // through the Save menu while the monster stands there.
    ASSERT_FALSE(mm8::testing::hasLoadGameOverride());
    const auto before = save_boundary_test::files();
    engine->config->debug.NoDamage.setValue(true);
    loadClassProfile(game, save_boundary_test::onlyQuickSave());
    auto status = tapes.statusBar();
    auto cyclopes = save_boundary_test::hostileCyclopes(tapes);
    test.startTaping();
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    test.stopTaping();
    EXPECT_EQ(cyclopes, tape(1));
    EXPECT_CONTAINS(status, localization->str(LSTR_THERE_ARE_HOSTILE_ENEMIES_NEAR));
    EXPECT_EQ(save_boundary_test::files(), before); // Loading leaves every save as it was.
    saveClassProfile(game, false);
    EXPECT_NE(save_boundary_test::files().at("save000.mm8"), before.at("save000.mm8"));
}

GAME_TEST(MM8CombatSaveProfile, DISABLED_VerifyProfile) {
    // The Save menu save made next to the hostile monster loads in a third process with the monster still hostile.
    ASSERT_FALSE(mm8::testing::hasLoadGameOverride());
    const auto before = save_boundary_test::files();
    engine->config->debug.NoDamage.setValue(true);
    loadClassProfile(game, "save000.mm8");
    auto status = tapes.statusBar();
    auto cyclopes = save_boundary_test::hostileCyclopes(tapes);
    test.startTaping();
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    test.stopTaping();
    EXPECT_EQ(cyclopes, tape(1));
    EXPECT_CONTAINS(status, localization->str(LSTR_THERE_ARE_HOSTILE_ENEMIES_NEAR));
    EXPECT_EQ(save_boundary_test::files(), before); // Loading leaves every save as it was.
}
