#include <unistd.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Application/GameConfig.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Localization.h"
#include "Engine/MM6/MM6Arena.h"
#include "Engine/MM6/MM6FirstMapManualSave.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Party.h"
#include "Engine/Tables/MapTable.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIDialogue.h"
#include "GUI/UI/UISaveLoad.h"
#include "Utility/ScopeGuard.h"

#include "MM6SideQuests.h"
#include "OffscreenCaptureForTest.h"

static DialogueId arenaDialogueType() {
    auto *dialogue = dynamic_cast<GUIWindow_Dialogue *>(pDialogueWindow.get());
    return dialogue ? dialogue->displayedDialogueType() : DIALOGUE_NULL;
}

static void speakToArenaMaster(EngineController &game) {
    useMM6SideQuestIndoorEvent(game, 5);
    ASSERT_NE(pDialogueWindow, nullptr);
    ASSERT_EQ(speakingNpcId, 307);
    const auto topic = std::ranges::find_if(pDialogueWindow->vButtons, [](const GUIButton *button) {
        return button->id == "NpcDialogue_Option0";
    });
    ASSERT_NE(topic, pDialogueWindow->vButtons.end());
    ASSERT_FALSE((*topic)->label.empty());
    ASSERT_GT((*topic)->rect.h, 0);
    selectMM6SideQuestDialogueTopic(game, 400);
}

static mm6::ArenaWins arenaWins() {
    mm6::ArenaWins result;
    for (ArenaLevel level : pParty->uNumArenaWins.indices())
        result[std::to_underlying(level) - 1] = pParty->uNumArenaWins[level];
    return result;
}

static void leaveArena(EngineController &game) {
    useMM6SideQuestIndoorEvent(game, 1);
    ASSERT_EQ(current_screen_type, SCREEN_INPUT_BLV);
    game.pressGuiButton("Transition_Yes");
    game.tick();
    game.skipLoadingScreen();
    game.tick();
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("outd3.odm"));
}

static void passArenaRefillDay(EngineController &game) {
    const MapId arena = pMapTable->GetMapInfo("zarena.blv");
    ASSERT_EQ(pMapTable->pInfos[arena].respawnIntervalDays, 1);
    // Fixture: the next Arena visit is on a later day. An ordinary Sunday coach return exceeds this one-day refill.
    pParty->GetPlayingTime() += Duration::fromDays(1);
    game.tick();
}

static void loadArenaQuicksave(EngineController &game) {
    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(4);
    const auto &slots = saveLoadMenu()->slots();
    for (const auto &slot : slots)
        EXPECT_NE(slot.header.locationName, "zarena.blv"); // Leaving the Arena must not create a resumable fight autosave.
    const auto quick = std::ranges::find(slots, "quicksave0.ec6", &SavegameSlot::fileName);
    ASSERT_NE(quick, slots.end());
    game.pressGuiButton(fmt::format("LoadMenu_Slot{}", quick - slots.begin()));
    game.tick(2);
    game.pressGuiButton("LoadMenu_Load");
    game.skipLoadingScreen();
    game.tick();
}

GAME_TEST(MM6Arena, NativeDifficultyAndPendingFight) {
    // The Arena Master's engine-owned topic was guarded as though it were a missing script.
    for (int rank = 0; rank < 4; ++rank) {
        SCOPED_TRACE(rank);
        test.prepareForNextTest();
        startMM6SideQuestGame(game);
        for (Character &character : pParty->pCharacters)
            character.uLevel = 21;
        game.teleportTo(pMapTable->GetMapInfo("zarena.blv"), Vec3f(3849, 2810, 193), 270);
        auto dialogue = tapes.dialogueType();
        auto screens = tapes.screen();
        auto state = tapes.custom([] { return pParty->arenaState; });
        auto wins = tapes.custom(arenaWins);
        auto gold = tapes.gold();
        auto opponents = tapes.custom([] {
            std::vector<std::pair<int, int>> result;
            for (const Actor &actor : pActors)
                result.emplace_back(std::to_underlying(actor.monsterId), actor.monsterInfo.level);
            return result;
        });
        auto status = tapes.statusBar();
        test.startTaping();
        speakToArenaMaster(game);
        ASSERT_EQ(dialogue.back(), DIALOGUE_ARENA_WELCOME);
        game.pressGuiButton(fmt::format("NpcDialogue_Option{}", rank));
        game.tick(2); // Fight selection closes the dialogue after it summons the opponents.
        EXPECT_EQ(state, tape(ARENA_STATE_INITIAL, ARENA_STATE_FIGHTING));
        ASSERT_FALSE(opponents.back().empty());
        const auto &spawned = opponents.back();
        EXPECT_GE(spawned.size(), rank < 2 ? 6 : rank == 2 ? 10 : 20);
        EXPECT_LE(spawned.size(), rank == 0 ? 8 : rank == 1 ? 12 : rank == 2 ? 20 : 20);
        for (auto [id, level] : spawned) {
            EXPECT_GE(id, 1);
            EXPECT_LE(id, 171);
            EXPECT_GE(level, rank == 3 ? 21 : 10);
            EXPECT_LE(level, rank == 0 ? 21 : rank == 1 ? 31 : 42);
        }
        game.pressAndReleaseKey(PlatformKey::KEY_F5);
        game.tick();
        EXPECT_CONTAINS(status, localization->str(LSTR_NO_SAVING_IN_THE_ARENA));
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick(2);
        game.pressGuiButton("GameMenu_SaveGame");
        game.tick(2);
        EXPECT_MISSES(screens, SCREEN_SAVEGAME);
        game.goToGame();
        speakToArenaMaster(game); // A fight still in progress pays nothing and returns the party to the floor.
        game.tick();
        EXPECT_EQ(wins, tape(mm6::ArenaWins()));
        EXPECT_EQ(gold.delta(), 0);
        EXPECT_EQ(screens.back(), SCREEN_GAME);
    }
}

GAME_TEST(MM6Arena, WinSurvivesOrdinaryFileContinuation) {
    // Winning the native Arena had no reachable topic or durable MM6 win counters.
    const char *configuredProfile = std::getenv("ENROTH_MM6_ARENA_PROFILE");
    const char *configuredPhase = std::getenv("ENROTH_MM6_ARENA_PHASE");
    const std::string phase = configuredPhase ? configuredPhase : "";
    ASSERT_TRUE(phase.empty() || phase == "write" || phase == "read");
    const bool external = configuredProfile && *configuredProfile;
    ASSERT_EQ(external, !phase.empty());
    const auto profile = external ? std::filesystem::canonical(configuredProfile) :
        std::filesystem::canonical(std::filesystem::temp_directory_path()) / fmt::format("mm6-restart-arena-{}", getpid());
    if (!external) {
        ASSERT_TRUE(std::filesystem::create_directory(profile));
        std::filesystem::permissions(profile, std::filesystem::perms::owner_all);
    }
    ASSERT_EQ(std::filesystem::canonical(profile.parent_path()), std::filesystem::canonical(std::filesystem::temp_directory_path()));
    ASSERT_TRUE(profile.filename().string().starts_with("mm6-restart-arena-"));
    ASSERT_EQ(std::filesystem::status(profile).permissions() &
        (std::filesystem::perms::group_all | std::filesystem::perms::others_all), std::filesystem::perms::none);
    MM_AT_SCOPE_EXIT(
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
        if (!external) std::filesystem::remove_all(profile);
    );
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });
    auto wins = tapes.custom(arenaWins);
    auto awards = tapes.custom([] {
        std::vector<bool> result;
        for (const Character &character : pParty->pCharacters)
            result.push_back(character._achievedAwardsBits[static_cast<AwardId>(87)]);
        return result;
    });
    auto gold = tapes.gold();
    test.startTaping();
    if (phase != "read") {
        startMM6SideQuestGame(game);
        for (Character &character : pParty->pCharacters) {
            character.uLevel = 21;
            character.health = 10000;
        }
        game.teleportTo(pMapTable->GetMapInfo("zarena.blv"), Vec3f(3849, 2810, 193), 270);
        speakToArenaMaster(game);
        ASSERT_NE(pDialogueWindow, nullptr);
        ASSERT_EQ(arenaDialogueType(), DIALOGUE_ARENA_WELCOME);
        game.pressGuiButton("NpcDialogue_Option3");
        game.tick(2);
        ASSERT_EQ(pActors.size(), 20);
        // Fixture: nineteen opponents are already defeated, and the last one falls to an ordinary attack.
        for (Actor &actor : pActors)
            actor.aiState = Dead;
        Actor &last = pActors.back();
        last.aiState = Standing;
        last.moveSpeed = 1;
        last.hp = 1;
        last.monsterInfo.ac = 0;
        game.teleportTo(engine->_currentLoadedMapId, last.pos - Vec3f(0, 120, 0), 90);
        game.tick();
        game.pointMouseAtActor(last.id);
        for (int attack = 0; attack < 1000 && last.aiState != Dead; ++attack) {
            game.pressAndReleaseKey(PlatformKey::KEY_A);
            game.tick();
        }
        ASSERT_EQ(last.aiState, Dead);
        for (int frame = 0; frame < 100 && !pParty->hasActiveCharacter(); ++frame)
            game.tick();
        speakToArenaMaster(game);
        ASSERT_EQ(arenaDialogueType(), DIALOGUE_ARENA_REWARD);
        EXPECT_EQ(wins.back(), (mm6::ArenaWins{0, 0, 0, 1}));
        EXPECT_EQ(gold.back(), 10700);
        EXPECT_EQ(awards.back(), (std::vector<bool>{true, true, true, true}));
        closeMM6SideQuestDialogue(game);
        speakToArenaMaster(game);
        EXPECT_EQ(arenaDialogueType(), DIALOGUE_ARENA_ALREADY_WON);
        EXPECT_EQ(gold.back(), 10700);
        closeMM6SideQuestDialogue(game);
        leaveArena(game);
        engine->config->gameplay.QuickSavesCount.setValue(4); // Quick saves go into quicksave0.ec6.
        game.pressAndReleaseKey(PlatformKey::KEY_F5);
        game.tick();
        ASSERT_TRUE(std::filesystem::is_regular_file(profile / "saves/quicksave0.ec6"));
        passArenaRefillDay(game);
        game.teleportTo(pMapTable->GetMapInfo("zarena.blv"), Vec3f(3849, 2810, 193), 270);
        EXPECT_EQ(pParty->arenaState, ARENA_STATE_INITIAL);
        EXPECT_EQ(pParty->arenaLevel, ARENA_LEVEL_INVALID);
        EXPECT_TRUE(pActors.empty());
        speakToArenaMaster(game);
        auto *revisitedDialogue = dynamic_cast<GUIWindow_Dialogue *>(pDialogueWindow.get());
        ASSERT_NE(revisitedDialogue, nullptr);
        ASSERT_EQ(revisitedDialogue->displayedDialogueType(), DIALOGUE_ARENA_WELCOME);
        game.pressGuiButton("NpcDialogue_Option0");
        game.tick(2);
        EXPECT_GE(pActors.size(), 6);
        EXPECT_LE(pActors.size(), 8);
        EXPECT_EQ(wins.back(), (mm6::ArenaWins{0, 0, 0, 1}));
        leaveArena(game); // Abandon this second fight without changing the completed-win quicksave.
        if (phase == "write")
            return;
        game.goToMainMenu();
        startMM6SideQuestGame(game);
        EXPECT_EQ(wins.back(), mm6::ArenaWins());
        game.goToMainMenu();
    }
    loadArenaQuicksave(game);
    EXPECT_EQ(wins.back(), (mm6::ArenaWins{0, 0, 0, 1}));
    EXPECT_EQ(gold.back(), 10700);
    EXPECT_EQ(awards.back(), (std::vector<bool>{true, true, true, true}));
    EXPECT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("outd3.odm"));
    passArenaRefillDay(game);
    game.teleportTo(pMapTable->GetMapInfo("zarena.blv"), Vec3f(3849, 2810, 193), 270);
    EXPECT_TRUE(pActors.empty()); // The native one-day refill discards the previous visit's parked opponents.
    speakToArenaMaster(game);
    ASSERT_EQ(arenaDialogueType(), DIALOGUE_ARENA_WELCOME);
    game.pressGuiButton("NpcDialogue_Option0");
    game.tick(2);
    EXPECT_GE(pActors.size(), 6);
    EXPECT_LE(pActors.size(), 8);
    EXPECT_EQ(wins.back(), (mm6::ArenaWins{0, 0, 0, 1}));
}

GAME_TEST(MM6Arena, DISABLED_OffscreenCapture) {
    // Hidden views of the native Arena difficulty choices, active fight and reward dialogue.
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_FALSE(window->isMouseRelative());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *configuredPath = std::getenv("MM6_OFFSCREEN_CAPTURE_PATH");
    ASSERT_NE(configuredPath, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(configuredPath));
    const std::filesystem::path path(configuredPath);
    auto capture = [&](std::string_view suffix) {
        const auto frame = drawOffscreenGameFrame(game, true);
        EXPECT_EQ(frame.size(), Sizei(640, 480));
        const auto output = path.parent_path() / (path.stem().string() + "-" + std::string(suffix) + ".png");
        ASSERT_FALSE(std::filesystem::exists(output));
        writeOffscreenCapture(output.c_str(), frame);
        EXPECT_FALSE(window->isVisible());
        EXPECT_FALSE(window->grabsMouse());
        EXPECT_FALSE(window->isMouseRelative());
    };
    startMM6SideQuestGame(game);
    for (Character &character : pParty->pCharacters)
        character.uLevel = 21;
    game.teleportTo(pMapTable->GetMapInfo("zarena.blv"), Vec3f(3849, 2810, 193), 270);
    speakToArenaMaster(game);
    ASSERT_EQ(arenaDialogueType(), DIALOGUE_ARENA_WELCOME);
    capture("welcome");
    game.pressGuiButton("NpcDialogue_Option3");
    game.tick(2);
    ASSERT_EQ(pParty->arenaState, ARENA_STATE_FIGHTING);
    ASSERT_EQ(pActors.size(), 20);
    capture("fight");
    // Fixture: the reward frame starts after all opponents have been defeated.
    for (Actor &actor : pActors)
        actor.aiState = Dead;
    speakToArenaMaster(game);
    ASSERT_EQ(arenaDialogueType(), DIALOGUE_ARENA_REWARD);
    capture("reward");
}
