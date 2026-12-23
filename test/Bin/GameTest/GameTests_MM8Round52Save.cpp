#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "MM8JourneyTestHelpers.h"
#include "MM8ProfileTestHelpers.h"

#include "Arcomage/Arcomage.h"
#include "Engine/AttackList.h"
#include "Engine/mm7_data.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8SessionPersistence.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/Party.h"
#include "Engine/PartyPlacement.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/SaveLoad.h"
#include "Engine/Spells/CastSpellInfo.h"
#include "Engine/Timer.h"
#include "Engine/TurnEngine/TurnEngine.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIChest.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UIRest.h"
#include "GUI/UI/UISaveLoad.h"
#include "GUI/UI/UISpell.h"
#include "GUI/UI/UIStatusBar.h"
#include "Io/Mouse.h"
#include "Utility/ScopeGuard.h"

namespace save_state_test {

enum class Refusal { TURN_BASED, UNFINISHED_ACTION, UNSETTLED };

struct RefusedState {
    std::string_view predicate; // The requireSessionBoundary condition this state makes true, spelled as in the source.
    Refusal refusal;
    std::function<void()> enter;
    std::function<void()> leave;
};

static std::string_view refusalText(Refusal refusal) {
    switch (refusal) {
    case Refusal::TURN_BASED: return mm8::turnBasedSaveRefusal;
    case Refusal::UNFINISHED_ACTION: return mm8::unfinishedActionSaveRefusal;
    case Refusal::UNSETTLED: return "MM8 save could not be confirmed.";
    }
    return {};
}

static std::vector<RefusedState> refusedStates(CastSpellInfo *targeted) {
    return {
        {"engine->config->debug.NoActors.value()", Refusal::UNSETTLED,
            [] { engine->config->debug.NoActors.setValue(true); }, [] { engine->config->debug.NoActors.setValue(false); }},
        {"engine->config->debug.NoDecorations.value()", Refusal::UNSETTLED,
            [] { engine->config->debug.NoDecorations.setValue(true); }, [] { engine->config->debug.NoDecorations.setValue(false); }},
        {"engine->_pendingTransition", Refusal::UNSETTLED,
            [] { engine->_pendingTransition = MapDestination(engine->_currentLoadedMapId, MAP_START_POINT_PARTY); },
            [] { engine->_pendingTransition.reset(); }},
        {"pParty->bTurnBasedModeOn", Refusal::TURN_BASED,
            [] { pParty->bTurnBasedModeOn = true; }, [] { pParty->bTurnBasedModeOn = false; }},
        {"gameTimer->isTurnBased()", Refusal::TURN_BASED,
            [] { gameTimer->setTurnBased(true); }, [] { gameTimer->setTurnBased(false); }},
        {"pTurnEngine->turn_stage != TE_NONE", Refusal::TURN_BASED,
            [] { pTurnEngine->turn_stage = TE_WAIT; }, [] { pTurnEngine->turn_stage = TE_NONE; }},
        {"!pTurnEngine->pQueue.empty()", Refusal::TURN_BASED,
            [] { pTurnEngine->pQueue.emplace_back(); }, [] { pTurnEngine->pQueue.clear(); }},
        {"(pTurnEngine->flags & TE_HAVE_PENDING_ACTIONS)", Refusal::TURN_BASED,
            [] { pTurnEngine->flags |= TE_HAVE_PENDING_ACTIONS; }, [] { pTurnEngine->flags &= ~TE_HAVE_PENDING_ACTIONS; }},
        {"CastSpellInfoHelpers::hasPendingSpellCastForSave()", Refusal::UNFINISHED_ACTION,
            [] { ASSERT_TRUE(pushSpellOrRangedAttack(SPELL_FIRE_FIRE_BOLT, 0, CombinedSkillValue(1, MASTERY_NOVICE), {})); },
            [] { CastSpellInfoHelpers::cancelSpellCastInProgress(); }},
        {"pGUIWindow_CastTargetedSpell", Refusal::UNFINISHED_ACTION,
            [targeted] { pGUIWindow_CastTargetedSpell = std::make_unique<TargetedSpellUI_Actor>(Pointi(), Sizei(640, 480), targeted); },
            [] {
                pGUIWindow_CastTargetedSpell.reset();
                mouse->SetCursorImage("MICON1");
                gameTimer->setPaused(false);
            }},
        {"IsEnchantingInProgress", Refusal::UNFINISHED_ACTION,
            [] { IsEnchantingInProgress = true; }, [] { IsEnchantingInProgress = false; }},
        {"enchantingActiveCharacter != -1", Refusal::UNFINISHED_ACTION,
            [] { enchantingActiveCharacter = 0; }, [] { enchantingActiveCharacter = -1; }},
        {"AfterEnchClickEventId != UIMSG_0", Refusal::UNFINISHED_ACTION,
            [] { AfterEnchClickEventId = UIMSG_Attack; }, [] { AfterEnchClickEventId = UIMSG_0; }},
        {"engine->_messageQueue->hasPendingForSave()", Refusal::UNFINISHED_ACTION,
            [] { engine->_messageQueue->addMessageCurrentFrame(UIMSG_Attack, 17, 23); }, [] { engine->_messageQueue->clearAll(); }},
        {"engine->_messageQueue->hasPendingForSave()", Refusal::UNFINISHED_ACTION,
            [] { engine->_messageQueue->addMessageNextFrame(UIMSG_Attack, 29, 31); }, [] { engine->_messageQueue->clearAll(); }},
        {"currentRestType != REST_NONE", Refusal::UNFINISHED_ACTION,
            [] { currentRestType = REST_WAIT; }, [] { currentRestType = REST_NONE; }},
        {"remainingRestTime != 0_ticks", Refusal::UNFINISHED_ACTION,
            [] { remainingRestTime = Duration::fromHours(1); }, [] { remainingRestTime = 0_ticks; }},
        {"!attackList.empty()", Refusal::UNFINISHED_ACTION,
            [] { attackList.emplace_back(); }, [] { attackList.clear(); }},
        {"(pArcomageGame && pArcomageGame->_gameInProgress)", Refusal::UNFINISHED_ACTION,
            [] { pArcomageGame->_gameInProgress = true; }, [] { pArcomageGame->_gameInProgress = false; }},
        {"gameTimer->isPaused()", Refusal::UNSETTLED,
            [] { gameTimer->setPaused(true); }, [] { gameTimer->setPaused(false); }},
        {"current_screen_type != SCREEN_GAME", Refusal::UNSETTLED,
            [] { current_screen_type = SCREEN_BOOKS; }, [] { current_screen_type = SCREEN_GAME; }},
        {"pDialogueWindow", Refusal::UNSETTLED,
            [] { pDialogueWindow = std::make_unique<GUIWindow>(WINDOW_DIALOGUE, Pointi(), Sizei(20, 20)); }, [] { pDialogueWindow.reset(); }},
        {"pGUIWindow_CurrentChest", Refusal::UNSETTLED,
            [] { pGUIWindow_CurrentChest = std::make_unique<GUIWindow_Chest>(0); }, [] {
                pGUIWindow_CurrentChest.reset();
                current_screen_type = SCREEN_GAME;
                gameTimer->setPaused(false);
            }},
        {"pGUIWindow_CurrentMenu", Refusal::UNSETTLED,
            [] { pGUIWindow_CurrentMenu = std::make_unique<GUIWindow>(WINDOW_GAME_MENU, Pointi(), Sizei(20, 20)); },
            [] { pGUIWindow_CurrentMenu.reset(); }},
    };
}

static void refuseThenSave(EngineController &game, const RefusedState &state) {
    // The quick save consumer is called on the game thread, because no input holds these states at an F5 boundary.
    SCOPED_TRACE(state.predicate);
    game.tick(); // The clock moves, so this row's save can't repeat the bytes of the save five rows back.
    game.runGameRoutine([&] {
        ASSERT_FALSE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
        ASSERT_FALSE(engine->_messageQueue->hasPendingForSave());
        ASSERT_EQ(currentRestType, REST_NONE);
        ASSERT_TRUE(attackList.empty());
        ASSERT_FALSE(gameTimer->isPaused());
        ASSERT_EQ(current_screen_type, SCREEN_GAME);
        const auto before = profileSaveFiles();
        const std::string selection = engine->_lastLoadedSaveFileName;
        const int counter = engine->config->gameplay.QuickSavesCount.value();
        {
            MM_AT_SCOPE_EXIT(state.leave());
            ASSERT_NO_FATAL_FAILURE(state.enter());
            quickSaveGame();
            EXPECT_EQ(engine->_statusBar->get(), refusalText(state.refusal));
            EXPECT_EQ(engine->config->gameplay.QuickSavesCount.value(), counter);
            EXPECT_EQ(engine->_lastLoadedSaveFileName, selection);
            EXPECT_EQ(profileSaveFiles(), before);
        }
        quickSaveGame();
        EXPECT_EQ(engine->_statusBar->get(), localization->str(LSTR_GAME_SAVED));
        EXPECT_NE(engine->config->gameplay.QuickSavesCount.value(), counter);
        EXPECT_EQ(engine->_lastLoadedSaveFileName, getCurrentQuickSave());
        EXPECT_NE(profileSaveFiles(), before);
        EXPECT_EQ(journey_test::saved(getCurrentQuickSave())->party().playing_time, pParty->GetPlayingTime());
    });
}

static void loadLatestQuickSave(EngineController &game, int gold) {
    const std::string quick = getCurrentQuickSave();
    ASSERT_TRUE(ufs->exists(fmt::format("saves/{}", quick)));
    const auto before = profileSaveFiles();
    loadClassProfile(game, quick);
    EXPECT_EQ(pParty->GetGold(), gold);
    EXPECT_EQ(profileSaveFiles(), before); // Loading leaves every save as it was.
}

} // namespace save_state_test

namespace long_session_test {

constexpr HouseId tavern = static_cast<HouseId>(107);
constexpr HouseId bank = static_cast<HouseId>(128);
constexpr int nights = 3;

static void proprietor(EngineController &game) {
    if (currentHouseNpc == -1) {
        const auto found = std::ranges::find(houseNpcs, HOUSE_PROPRIETOR, &HouseNpcDesc::type);
        ASSERT_NE(found, houseNpcs.end());
        game.pressGuiButton(fmt::format("House_Npc{}", found - houseNpcs.begin()));
        game.tick();
    }
    ASSERT_GE(currentHouseNpc, 0);
    ASSERT_EQ(houseNpcs[currentHouseNpc].type, HOUSE_PROPRIETOR);
}

static void stayOneNight(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(journey_test::enterHouse(game, tavern));
    ASSERT_NO_FATAL_FAILURE(proprietor(game));
    const int64_t gold = pParty->GetGold();
    const Time before = pParty->GetPlayingTime();
    journey_test::topic(game, DIALOGUE_TAVERN_REST);
    for (int frame = 0; frame < 8 && current_screen_type != SCREEN_REST; ++frame)
        game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_REST);
    ASSERT_EQ(currentRestType, REST_HEAL);
    EXPECT_LT(pParty->GetGold(), gold);
    const Time planned = pParty->GetPlayingTime() + remainingRestTime;
    EXPECT_EQ(planned.toCivilTime().hour, 6);
    EXPECT_GT(planned, before);
    for (int frame = 0; frame < 200 && remainingRestTime; ++frame)
        game.tick(); // The party sleeps until six in the morning.
    ASSERT_EQ(remainingRestTime, 0_ticks);
    EXPECT_EQ(pParty->GetPlayingTime(), planned);
    ASSERT_NO_FATAL_FAILURE(journey_test::closeToGame(game));
}

static void overwritePrimary(EngineController &game) {
    journey_test::tap(game, PlatformKey::KEY_ESCAPE, 2);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_SAVEGAME);
    const auto &slots = saveLoadMenu()->slots();
    const auto found = std::ranges::find(slots, "save000.mm8", &SavegameSlot::fileName);
    ASSERT_NE(found, slots.end());
    game.pressGuiButton(fmt::format("SaveMenu_Slot{}", found - slots.begin()));
    game.tick(2);
    ASSERT_EQ(saveLoadMenu()->selectedSlot().fileName, "save000.mm8");
    game.pressGuiButton("SaveMenu_Save");
    game.tick(8);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(engine->_lastLoadedSaveFileName, "save000.mm8");
}

static void expectSameStory(const Party &actual, const Party &expected) {
    EXPECT_EQ(actual._questBits, expected._questBits);
    EXPECT_EQ(actual.uNumDeaths, expected.uNumDeaths);
    ASSERT_EQ(actual.pCharacters.size(), expected.pCharacters.size());
    for (size_t active = 0; active < actual.pCharacters.size(); ++active) {
        EXPECT_EQ(actual.pCharacters.rosterIdAt(active), expected.pCharacters.rosterIdAt(active));
        EXPECT_EQ(actual.pCharacters[active].experience, expected.pCharacters[active].experience);
        EXPECT_EQ(journey_test::inventoryReceipt(actual.pCharacters[active]), journey_test::inventoryReceipt(expected.pCharacters[active]));
    }
}

static void quitWithSavesIntact(EngineController &game, TestController &test, CommonTapeRecorder &tapes) {
    const auto before = profileSaveFiles();
    auto menu = tapes.custom([] { return GetCurrentMenuID(); });
    auto screen = tapes.screen();
    test.startTaping();
    game.tick();
    game.goToMainMenu();
    game.tick();
    EXPECT_EQ(menu, tape(MENU_NONE, MENU_MAIN));
    EXPECT_CONTAINS(screen, SCREEN_MENU);
    EXPECT_EQ(profileSaveFiles(), before);
}

} // namespace long_session_test

GAME_TEST(MM8SaveStateProfile, DISABLED_WriteProfile) {
    // Every state that refuses a save lets the same quick save through once the state ends. A refusal never outlives
    // what caused it, and never touches a save file.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(mm8::testing::hasLoadGameOverride());
    createClassProfileHero(game);
    pParty->SetGold(1357); // Declared marker for the saves of this chain.
    ASSERT_NE(pArcomageGame, nullptr);
    CastSpellInfo targeted;
    for (const auto &state : save_state_test::refusedStates(&targeted))
        ASSERT_NO_FATAL_FAILURE(save_state_test::refuseThenSave(game, state));
    saveClassProfile(game, true);
    EXPECT_EQ(profileSlotRefusal("save000.mm8"), "");
    EXPECT_EQ(journey_test::saved(getCurrentQuickSave())->party().GetGold(), 1357);
}

GAME_TEST(MM8SaveStateProfile, DISABLED_ContinueProfile) {
    // The quick save written after the last refused state ended loads in a new process, the party walks on and the
    // next quick save goes through.
    ASSERT_FALSE(mm8::testing::hasLoadGameOverride());
    const std::string primary(ufs->read("saves/save000.mm8").str());
    ASSERT_NO_FATAL_FAILURE(save_state_test::loadLatestQuickSave(game, 1357));
    const Vec3f position = pParty->pos;
    journey_test::tap(game, PlatformKey::KEY_UP, 4);
    EXPECT_GT((pParty->pos - position).xy().length(), 1);
    pParty->SetGold(2468);
    const std::string previous = getCurrentQuickSave();
    journey_test::tap(game, PlatformKey::KEY_F5);
    EXPECT_NE(getCurrentQuickSave(), previous);
    EXPECT_EQ(journey_test::saved(getCurrentQuickSave())->party().GetGold(), 2468);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary);
}

GAME_TEST(MM8SaveStateProfile, DISABLED_VerifyRetainedProfile) {
    // The quick save made after walking on loads in a third process, and so does the primary saved before it.
    ASSERT_FALSE(mm8::testing::hasLoadGameOverride());
    ASSERT_NO_FATAL_FAILURE(save_state_test::loadLatestQuickSave(game, 2468));
    const auto before = profileSaveFiles();
    loadClassProfile(game, "save000.mm8");
    EXPECT_EQ(pParty->GetGold(), 1357);
    EXPECT_EQ(profileSaveFiles(), before);
}

GAME_TEST(MM8LongSessionProfile, DISABLED_StayNights) {
    // A session carried through the six journey processes stays three nights at the Dagger Wound tavern, then saves
    // over its primary.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(engine->config->debug.NoActors.value());
    ASSERT_FALSE(engine->config->debug.InfiniteGold.value());
    const std::string primaryBytes(ufs->read("saves/save000.mm8").str());
    const std::string quickBytes(ufs->read("saves/quicksave0.mm8").str());
    const auto start = journey_test::saved("quicksave0.mm8");
    loadClassProfile(game, "quicksave0.mm8");
    ASSERT_NO_FATAL_FAILURE(journey_test::expectLoaded(*start));
    const int64_t gold = pParty->GetGold();
    for (Vec2f point : {Vec2f(4352, 13056), Vec2f(2816, 13056), Vec2f(2816, 11520)})
        ASSERT_NO_FATAL_FAILURE(journey_test::walkTo(game, point));
    for (int night = 0; night < long_session_test::nights; ++night)
        ASSERT_NO_FATAL_FAILURE(long_session_test::stayOneNight(game));
    ASSERT_EQ(pParty->uNumDeaths, start->party().uNumDeaths);
    ASSERT_NO_FATAL_FAILURE(long_session_test::overwritePrimary(game));
    const auto stayed = journey_test::saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(long_session_test::expectSameStory(stayed->party(), start->party()));
    EXPECT_EQ(stayed->party().GetBankGold(), start->party().GetBankGold());
    EXPECT_LT(stayed->party().GetGold(), gold);
    EXPECT_GE(stayed->party().playing_time, start->party().playing_time + Duration::fromDays(long_session_test::nights - 1));
    EXPECT_EQ(stayed->party().playing_time.toCivilTime().hour, 6);
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), primaryBytes);
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quickBytes);
    long_session_test::quitWithSavesIntact(game, test, tapes);
}

GAME_TEST(MM8LongSessionProfile, DISABLED_ContinueStay) {
    // The primary saved after the nights at the tavern loads in a new process. The party walks to the bank, takes one
    // gold out and quick saves.
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto before = profileSaveFiles();
    const auto stayed = journey_test::saved("save000.mm8");
    loadClassProfile(game, "save000.mm8");
    ASSERT_NO_FATAL_FAILURE(journey_test::expectLoaded(*stayed));
    EXPECT_EQ(profileSaveFiles(), before); // Loading leaves every save as it was.
    for (Vec2f point : {Vec2f(2816, 11520), Vec2f(2816, 13056), Vec2f(4352, 13056)})
        ASSERT_NO_FATAL_FAILURE(journey_test::walkTo(game, point));
    ASSERT_NO_FATAL_FAILURE(journey_test::enterHouse(game, long_session_test::bank));
    ASSERT_NO_FATAL_FAILURE(long_session_test::proprietor(game));
    const int64_t gold = pParty->GetGold();
    const int banked = pParty->GetBankGold();
    ASSERT_GT(banked, 0);
    journey_test::topic(game, DIALOGUE_BANK_GET_GOLD);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick(3);
    EXPECT_EQ(pParty->GetGold(), gold + 1);
    EXPECT_EQ(pParty->GetBankGold(), banked - 1);
    ASSERT_NO_FATAL_FAILURE(journey_test::closeToGame(game));
    game.tick(8); // Flush the closed dialogue before the quick save key.
    const std::string previous = getCurrentQuickSave();
    journey_test::tap(game, PlatformKey::KEY_F5);
    game.tick(16);
    ASSERT_NE(getCurrentQuickSave(), previous);
    const auto quick = journey_test::saved(getCurrentQuickSave());
    ASSERT_NO_FATAL_FAILURE(long_session_test::expectSameStory(quick->party(), stayed->party()));
    EXPECT_EQ(quick->party().GetGold(), stayed->party().GetGold() + 1);
    EXPECT_EQ(quick->party().GetBankGold(), stayed->party().GetBankGold() - 1);
    EXPECT_GT(quick->party().playing_time, stayed->party().playing_time);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), before.at("save000.mm8"));
    long_session_test::quitWithSavesIntact(game, test, tapes);
}

GAME_TEST(MM8LongSessionProfile, DISABLED_VerifyStay) {
    // Both saves of the stay load again in a further new process and no save file changes.
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto before = profileSaveFiles();
    const std::string quickName = getCurrentQuickSave();
    const auto stayed = journey_test::saved("save000.mm8");
    const auto quick = journey_test::saved(quickName);
    loadClassProfile(game, "save000.mm8");
    ASSERT_NO_FATAL_FAILURE(journey_test::expectLoaded(*stayed));
    loadClassProfile(game, quickName);
    ASSERT_NO_FATAL_FAILURE(journey_test::expectLoaded(*quick));
    EXPECT_EQ(pParty->GetGold(), stayed->party().GetGold() + 1);
    const int yaw = pParty->_viewYaw;
    journey_test::tap(game, PlatformKey::KEY_LEFT, 3);
    EXPECT_NE(pParty->_viewYaw, yaw);
    EXPECT_EQ(profileSaveFiles(), before);
}
