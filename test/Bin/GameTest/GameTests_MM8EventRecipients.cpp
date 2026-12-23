#include <algorithm>
#include <array>
#include <cstddef>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8DungeonFaceTestHelpers.h"
#include "MM8GrayFaceOwnerTestHelpers.h"
#include "MM8LatchTestHelpers.h"
#include "MM8PartyDeathTestHelpers.h"

#include "Application/GameConfig.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtEnums.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnums.h"
#include "Engine/Party.h"
#include "Engine/Random/Random.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIProgressBar.h"
#include "GUI/UI/UIGame.h"

#include "Utility/ScopeGuard.h"

namespace owner = mm8_owner_test;

void MM7_LoadLods();

constexpr std::array<size_t, 5> occupiedRoster = {0, 7, 12, 28, 49};
constexpr size_t retainedRoster = 2; // A roster character waiting outside the party.

static void occupyFiveRosterBodies(EngineController &game, const std::array<size_t, 5> &roster = occupiedRoster) {
    // Fills the party with five roster characters, all ready to act, with the first one selected. Another roster
    // character stays outside the party, healthy.
    game.runGameRoutine([&] {
        pParty->pCharacters.setActiveRosterIds(roster);
        for (int slot = 0; slot < 5; ++slot) {
            Character &member = pParty->pCharacters[slot];
            member.conditions.resetAll();
            member.health = member.GetMaxHealth();
            member.timeToRecovery = 0_ticks;
            GameUI_ReloadPlayerPortraits(slot, member.uCurrentFace);
        }
        Character &retained = pParty->pCharacters.rosterAt(retainedRoster);
        retained.conditions.resetAll();
        retained.health = retained.GetMaxHealth();
        pParty->setActiveCharacterIndex(0);
    });
}

static void selectMember(EngineController &game, int slot) {
    // Presses the member's digit. Pressing the digit of the member who is already selected opens their screen instead.
    constexpr std::array keys = {PlatformKey::KEY_DIGIT_1, PlatformKey::KEY_DIGIT_2, PlatformKey::KEY_DIGIT_3,
                                 PlatformKey::KEY_DIGIT_4, PlatformKey::KEY_DIGIT_5};
    ASSERT_NE(pParty->activeCharacterIndex(), slot);
    game.pressAndReleaseKey(keys[slot]);
    game.tick();
}

class FixedDraw final : public RandomEngine {
    // Answers every draw among `among` with the same member, and every other integer draw with zero.
 public:
    explicit FixedDraw(int member, int among = 5) : _member(member), _among(among) {}
    float randomFloat() override { return 0.5f; }
    int random(int hi) override { return hi == _among ? _member : 0; }
    int peek(int hi) const override { return hi == _among ? _member : 0; }
    void seed(int) override {}

 private:
    int _member = 0;
    int _among = 5;
};

GAME_TEST(MM8EventRecipients, WellServesTheSelectedMemberAndNoOneElse) {
    // The Dagger Wound well gives its temporary intellect to the member whose portrait is selected, and it is that
    // member's bonus that the well checks before it gives. The other four members and a character waiting in the roster
    // get nothing.
    createDeathHero(game);
    occupyFiveRosterBodies(game);
    constexpr int intellectWell = 101;
    for (int slot = 0; slot < 5; ++slot)
        pParty->pCharacters[slot]._statBonuses[ATTRIBUTE_INTELLIGENCE] = 0;
    pParty->pCharacters.rosterAt(retainedRoster)._statBonuses[ATTRIBUTE_INTELLIGENCE] = 0;

    std::vector<TestTape<int>> bonusTapes;
    for (int slot = 0; slot < 5; ++slot)
        bonusTapes.push_back(charTapes.custom(slot, [](const Character &character) { return character._statBonuses[ATTRIBUTE_INTELLIGENCE]; }));
    auto retainedTape = tapes.custom([] { return pParty->pCharacters.rosterAt(retainedRoster)._statBonuses[ATTRIBUTE_INTELLIGENCE]; });
    auto activeTape = tapes.custom([] { return pParty->activeCharacterIndex(); });
    auto statusTape = tapes.statusBar();
    test.startTaping();
    game.tick();
    for (int slot : {2, 4, 2}) {
        selectMember(game, slot);
        clickEventFace(game, intellectWell);
    }
    test.stopTaping();

    const std::vector<std::string> texts = statusTexts(EVT_SOURCE_MAP, intellectWell);
    ASSERT_EQ(texts.size(), 2); // The gain, then the refusal.
    EXPECT_EQ(activeTape, tape(0, 2, 4, 2));
    for (int slot = 0; slot < 5; ++slot) {
        SCOPED_TRACE(slot);
        if (slot == 2 || slot == 4) {
            EXPECT_EQ(bonusTapes[slot], tape(0, 15));
        } else {
            EXPECT_EQ(bonusTapes[slot], tape(0));
        }
    }
    EXPECT_EQ(retainedTape, tape(0));
    EXPECT_CONTAINS(statusTape, texts[0]);
    EXPECT_EQ(statusTape.back(), texts[1]);
}

GAME_TEST(MM8EventRecipients, KeyHoleChecksTheWholePartyButOnlyTheSelectedMemberShakesTheirHead) {
    // A Prison Key hole in the Ogre Fortress looks for the key on every member. Without it, only the member whose
    // portrait is selected shakes their head and says the door is locked, not all five members the key check went
    // through.
    const bool oldActors = engine->config->debug.NoActors.value();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoActors.setValue(oldActors));
    createDeathHero(game);
    engine->config->debug.NoActors.setValue(true);
    game.teleportTo(pMapTable->GetMapInfo("d12.blv"), Vec3f(-3424, 32, 0), 91); // Where the Alvar door puts the party.
    game.goToGame();
    occupyFiveRosterBodies(game);
    constexpr int keyHole = 11;
    constexpr ItemId prisonKey = static_cast<ItemId>(620);
    for (const Character &member : pParty->pCharacters)
        ASSERT_FALSE(member.inventory.find(prisonKey));
    ASSERT_NE(pParty->pPickedItem.itemId, prisonKey);
    selectMember(game, 3);
    ASSERT_EQ(pParty->activeCharacterIndex(), 3);

    std::vector<TestTape<PortraitId>> portraitTapes;
    for (int slot = 0; slot < 5; ++slot)
        portraitTapes.push_back(charTapes.portrait(slot));
    auto speechTape = tapes.speeches();
    test.startTaping();
    game.tick();
    clickEvent(game, keyHole);
    test.stopTaping();

    for (int slot = 0; slot < 5; ++slot) {
        SCOPED_TRACE(slot);
        if (slot == 3) {
            EXPECT_CONTAINS(portraitTapes[slot], PORTRAIT_NO);
        } else {
            EXPECT_MISSES(portraitTapes[slot], PORTRAIT_NO);
        }
    }
    EXPECT_EQ(std::ranges::count(speechTape.flatten(), SPEECH_DOOR_LOCKED), 1);
}

GAME_TEST(MM8EventRecipients, TemplePitKillsTheFiveMembersButNotARetainedCharacter) {
    // The trapped pit room in the Abandoned Temple kills the whole party. All five members die and are revived
    // on Dagger Wound, and a character waiting in the roster stays alive with its health untouched.
    createDeathHero(game);
    enterDeathDungeon(game);
    owner::quiesceOriginalActors(game);
    occupyFiveRosterBodies(game);
    const MapId temple = engine->_currentLoadedMapId;
    constexpr int westGateFromTheCorridor = 62;
    constexpr int gateFromThePitRoom = 63;
    constexpr float clickReach = 420; // Within the default interaction depth, with room for the walk to overshoot.
    const int retainedHealth = pParty->pCharacters.rosterAt(retainedRoster).health;

    std::vector<TestTape<bool>> deadTapes;
    for (int slot = 0; slot < 5; ++slot)
        deadTapes.push_back(charTapes.custom(slot, [](const Character &character) { return character.conditions.has(CONDITION_DEAD); }));
    auto retainedDeadTape = tapes.custom([] { return pParty->pCharacters.rosterAt(retainedRoster).conditions.has(CONDITION_DEAD); });
    auto retainedHealthTape = tapes.custom([] { return pParty->pCharacters.rosterAt(retainedRoster).health; });
    auto deathsTape = tapes.deaths();
    auto mapTape = tapes.map();
    test.startTaping();
    game.tick();
    clickEvent(game, westGateFromTheCorridor);
    const auto eastGate = std::ranges::find_if(pIndoor->faces, [](const BLVFace &face) {
        if (face.eventId != gateFromThePitRoom || face.facePlane.normal.x > -0.5f)
            return false;
        const auto ys = face.vertexIds | std::views::transform([](int vertex) { return pIndoor->vertices[vertex].y; });
        const auto [low, high] = std::ranges::minmax(ys);
        return low <= pParty->pos.y && pParty->pos.y <= high;
    });
    ASSERT_NE(eastGate, pIndoor->faces.end());
    const int eastGateFace = static_cast<int>(eastGate - pIndoor->faces.begin());
    game.pressKey(PlatformKey::KEY_UP);
    for (int frame = 0; frame < 300 && indoorFaceCenter(eastGateFace).x - pParty->pos.x > clickReach; ++frame)
        game.tick(); // The west gate rises, and the party walks under it onto the closed floor of the pit room.
    game.releaseKey(PlatformKey::KEY_UP);
    ASSERT_TRUE(pointMouseAtIndoorFace(game, eastGateFace));
    game.pressAndReleaseButton(BUTTON_LEFT);
    for (int frame = 0; frame < 1000; ++frame) { // The floor slides open, and the party drops, dies and is carried to the island.
        if (pParty->uNumDeaths == 1 && uGameState == GAME_STATE_PLAYING && current_screen_type == SCREEN_GAME &&
            !pGameLoadingUI_ProgressBar->IsActive() && !(engineFlags & ENGINE_SKIP_NEXT_USER_INPUT))
            break;
        if (current_screen_type == SCREEN_NPC_DIALOGUE)
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
    }
    test.stopTaping();

    EXPECT_EQ(deathsTape, tape(0, 1));
    EXPECT_EQ(mapTape, tape(temple, pMapTable->GetMapInfo("out01.odm")));
    for (int slot = 0; slot < 5; ++slot) {
        SCOPED_TRACE(slot);
        EXPECT_EQ(deadTapes[slot], tape(false, true, false));
    }
    EXPECT_EQ(retainedDeadTape, tape(false));
    EXPECT_EQ(retainedHealthTape, tape(retainedHealth));
}

GAME_TEST(MM8EventRecipients, ExplicitRandomSelectorPrefersFirstOccupiedMember) {
    // A random script reward could pass over the party leader while they were able to act.
    const bool oldActors = engine->config->debug.NoActors.value();
    const bool oldFix = engine->config->gameplay.FixMM8RandomEventTargets.value();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoActors.setValue(oldActors);
        engine->config->gameplay.FixMM8RandomEventTargets.setValue(oldFix));
    ASSERT_NO_FATAL_FAILURE(owner::create(game));
    engine->config->debug.NoActors.setValue(true);
    occupyFiveRosterBodies(game, {7, 0, 12, 28, 49});
    ASSERT_NO_FATAL_FAILURE(selectMember(game, 2));
    game.runGameRoutine([] {
        for (int slot = 0; slot < 5; ++slot)
            pParty->pCharacters[slot]._stats[ATTRIBUTE_MIGHT] = 20;
        pParty->pCharacters.rosterAt(retainedRoster)._stats[ATTRIBUTE_MIGHT] = 20;
        pParty->pCharacters[0].timeToRecovery = Duration::fromMinutes(10);
        pParty->pCharacters[3].conditions.set(CONDITION_UNCONSCIOUS, pParty->GetPlayingTime());
        pParty->pCharacters[3].health = 0;
    });
    constexpr int randomSelector = 6; // MM8's raw selector byte, see mm8EvtTarget.
    owner::LocalProgram program(game, owner::record(501, 0, EVENT_ForPartyMember, {randomSelector}) +
        owner::variable(501, 1, EVENT_Add, std::to_underlying(VAR_BaseMight), 1) + owner::exit(501, 2));

    auto mightTape = charTapes.custom([](const Character &character) { return character._stats[ATTRIBUTE_MIGHT]; });
    auto retainedTape = tapes.custom([] { return pParty->pCharacters.rosterAt(retainedRoster)._stats[ATTRIBUTE_MIGHT]; });
    auto conditionsTape = charTapes.conditions();
    auto activeTape = tapes.activeCharacterIndex();
    test.startTaping();
    game.tick();
    const auto clickWithDraw = [&](int member, int among) {
        FixedDraw draw(member, among);
        RandomEngine *previous = grng;
        ScopeGuard restore([&] { grng = previous; });
        grng = &draw;
        clickEventFace(game, 501);
    };
    engine->config->gameplay.FixMM8RandomEventTargets.setValue(true);
    clickWithDraw(3, 4);
    pParty->pCharacters[0].conditions.set(CONDITION_PARALYZED, pParty->GetPlayingTime());
    clickWithDraw(2, 3);
    engine->config->gameplay.FixMM8RandomEventTargets.setValue(false);
    clickWithDraw(3, 5);
    test.stopTaping();

    EXPECT_EQ(mightTape, tape({20, 20, 20, 20, 20}, {21, 20, 20, 20, 20}, {21, 20, 20, 20, 21}, {21, 20, 20, 21, 21}));
    EXPECT_EQ(retainedTape, tape(20));
    EXPECT_EQ(conditionsTape, tape({CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD, CONDITION_UNCONSCIOUS, CONDITION_GOOD},
                                   {CONDITION_PARALYZED, CONDITION_GOOD, CONDITION_GOOD, CONDITION_UNCONSCIOUS, CONDITION_GOOD}));
    EXPECT_EQ(activeTape, tape(2));
}

GAME_TEST(MM8EventRecipients, TempleLeaveRandomCheckPrefersRecoveringLeader) {
    // The original temple exit could miss the Prophecies in the leader's pack while everyone was recovering.
    auto &config = engine->config->gameplay;
    const bool oldProphecies = config.FixMM8TempleProphecies.value();
    const bool oldInactive = config.FixInactivePartyEvents.value();
    const bool oldRandom = config.FixMM8RandomEventTargets.value();
    MM_AT_SCOPE_EXIT({
        config.FixMM8TempleProphecies.setValue(oldProphecies);
        config.FixInactivePartyEvents.setValue(oldInactive);
        config.FixMM8RandomEventTargets.setValue(oldRandom);
        MM7_LoadLods();
    });
    const MapId island = pMapTable->GetMapInfo("out01.odm");
    const MapId temple = pMapTable->GetMapInfo("d05.blv");
    constexpr ItemId prophecies = static_cast<ItemId>(652);
    constexpr QuestBit asked = static_cast<QuestBit>(135);
    constexpr QuestBit found = static_cast<QuestBit>(136);

    for (bool fixed : {false, true}) {
        SCOPED_TRACE(fixed);
        if (fixed)
            test.prepareForNextTest();
        config.FixMM8TempleProphecies.setValue(false);
        config.FixInactivePartyEvents.setValue(false);
        config.FixMM8RandomEventTargets.setValue(fixed);
        if (!fixed)
            MM7_LoadLods();
        ASSERT_NO_FATAL_FAILURE(owner::create(game));
        occupyFiveRosterBodies(game);
        pParty->_questBits.set(asked);
        ASSERT_TRUE(mm8::addItemById(&pParty->pCharacters.front().inventory, prophecies));

        ASSERT_NO_FATAL_FAILURE(walkThroughTempleDoor(game, temple));
        useDungeonFace(game, 501);
        for (Character &member : pParty->pCharacters)
            member.timeToRecovery = Duration::fromMinutes(10);
        pParty->setActiveCharacterIndex(-1);

        auto maps = tapes.map();
        auto books = tapes.totalItemCount(prophecies);
        auto askedTape = tapes.questBit(asked);
        auto foundTape = tapes.questBit(found);
        auto selection = tapes.activeCharacterIndex();
        auto recovering = charTapes.isRecovering(0);
        test.startTaping();
        game.tick();
        ASSERT_EQ(selection.back(), -1);
        ASSERT_TRUE(recovering.back());

        {
            FixedDraw draw(4);
            RandomEngine *previous = grng;
            ScopeGuard restore([&] { grng = previous; });
            grng = &draw;
            game.pressGuiButton("Transition_Yes");
            finishDungeonTransition(game, island);
        }
        test.stopTaping();

        EXPECT_EQ(maps, tape(temple, island));
        EXPECT_EQ(books, tape(1));
        EXPECT_EQ(askedTape, fixed ? tape(true, false) : tape(true));
        EXPECT_EQ(foundTape, fixed ? tape(false, true) : tape(false));
    }
}
