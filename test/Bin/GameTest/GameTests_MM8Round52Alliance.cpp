#include <algorithm>
#include <string_view>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8LatchTestHelpers.h"
#include "MM8ProfileTestHelpers.h"

#include "Application/GameConfig.h"
#include "Engine/Engine.h"
#include "Engine/Objects/CharacterEnums.h"
#include "Engine/Party.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIDialogues.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIHouses.h"
#include "Utility/ScopeGuard.h"

static constexpr int oskar = 37;
static constexpr int leaderDoor = 201; // The Guild's and the Temple's door into their leader's room.
static constexpr int exitDoor = 501;
static constexpr ItemId brazier = static_cast<ItemId>(604);

static void beginAlliance(EngineController &game) {
    // A new hero sent by Bastian to win the Necromancers' Guild or the Temple of the Sun. Monsters stay out.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    engine->config->debug.NoActors.setValue(true);
    pParty->_questBits.set(static_cast<QuestBit>(14)); // Fixture: Bastian's two alliance quests.
    pParty->_questBits.set(static_cast<QuestBit>(15));
}

static void enterTemple(EngineController &game) {
    // Walks into the Temple of the Sun through its door in Murmurwoods.
    game.teleportTo(pMapTable->GetMapInfo("out07.odm"), Vec3f(-9754, -10226, 1890), 0); // Where the temple's exit puts the party.
    game.goToGame();
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, exitDoor, pMapTable->GetMapInfo("d22.blv")));
}

static void enterGuild(EngineController &game) {
    // Walks into the Necromancers' Guild through its door in Shadowspire.
    game.teleportTo(pMapTable->GetMapInfo("out06.odm"), Vec3f(), 0);
    game.goToGame();
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, exitDoor, pMapTable->GetMapInfo("d19.blv")));
}

static void leave(EngineController &game, std::string_view outside) {
    game.goToGame();
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, exitDoor, pMapTable->GetMapInfo(outside)));
}

static void askOskar(EngineController &game) {
    // Picks Oskar in his room and asks about his first topic.
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    const auto found = std::ranges::find(houseNpcs, &pNPCStats->pNPCData[oskar], &HouseNpcDesc::npc);
    ASSERT_NE(found, houseNpcs.end());
    if (currentHouseNpc == -1) {
        game.pressGuiButton(fmt::format("House_Npc{}", found - houseNpcs.begin()));
        game.tick();
    }
    ASSERT_EQ(houseNpcs[currentHouseNpc].npc, &pNPCStats->pNPCData[oskar]);
    ASSERT_NE(pDialogueWindow, nullptr);
    const auto button = std::ranges::find_if(pDialogueWindow->vButtons, [](const GUIButton *candidate) {
        return candidate->msg == UIMSG_SelectHouseNPCDialogueOption &&
            candidate->msg_param == std::to_underlying(DIALOGUE_SCRIPTED_LINE_1);
    });
    ASSERT_NE(button, pDialogueWindow->vButtons.end());
    game.pressGuiButton((*button)->id);
    game.tick();
}

GAME_TEST(MM8Alliances, TempleOfTheSunShutsOskarsDoorToAnAllyOfTheNecromancers) {
    // A party that heard Oskar out and then brought the Nightshade Brazier to the Necromancers' Guild finds Oskar's
    // door locked, so the Temple of the Sun's alliance can't follow the Guild's.
    const bool noActors = engine->config->debug.NoActors.value();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoActors.setValue(noActors));
    ASSERT_NO_FATAL_FAILURE(beginAlliance(game));
    auto necromancers = tapes.questBit(static_cast<QuestBit>(19));
    auto sun = tapes.questBit(static_cast<QuestBit>(20));
    auto transformerQuest = tapes.questBit(static_cast<QuestBit>(26));
    auto oskarsTopic = tapes.custom([] { return pNPCStats->pNPCData[oskar].dialogue_1_evt_id; });
    auto house = tapes.house();
    auto braziers = tapes.totalItemCount(brazier);
    auto gold = tapes.gold();
    auto speech = tapes.speeches();
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(enterTemple(game));
    clickEvent(game, leaderDoor);
    ASSERT_NO_FATAL_FAILURE(askOskar(game));
    ASSERT_NO_FATAL_FAILURE(leave(game, "out07.odm"));
    ASSERT_NO_FATAL_FAILURE(enterGuild(game));
    ASSERT_TRUE(mm8::addItemById(&pParty->pCharacters[0].inventory, brazier)); // Fixture: the brazier the party took from the Temple of the Sun.
    clickEvent(game, leaderDoor);
    ASSERT_NO_FATAL_FAILURE(leave(game, "out06.odm"));
    ASSERT_NO_FATAL_FAILURE(enterTemple(game));
    clickEvent(game, leaderDoor);
    test.stopTaping();

    EXPECT_EQ(necromancers, tape(false, true));
    EXPECT_EQ(sun, tape(false));
    EXPECT_EQ(transformerQuest, tape(false));
    EXPECT_EQ(oskarsTopic, tape(102u, 103u)); // Oskar's next topic is the one that pays the Temple's alliance.
    EXPECT_EQ(house, tape(HOUSE_INVALID, static_cast<HouseId>(182), HOUSE_INVALID, static_cast<HouseId>(180), HOUSE_INVALID));
    EXPECT_EQ(braziers, tape(0, 1, 0));
    EXPECT_EQ(gold.adjacentDeltas(), tape(8000)); // The Guild's reward alone.
    EXPECT_EQ(std::ranges::count(speech.flatten(), SPEECH_DOOR_LOCKED), 1);
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
}

GAME_TEST(MM8Alliances, NecromancersGuildRefusesTheBrazierFromAnAllyOfTheSun) {
    // A party that won the Temple of the Sun's alliance finds the Necromancers' Guild leader's door locked, and keeps
    // the Nightshade Brazier.
    const bool noActors = engine->config->debug.NoActors.value();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoActors.setValue(noActors));
    ASSERT_NO_FATAL_FAILURE(beginAlliance(game));
    pParty->_questBits.set(static_cast<QuestBit>(27)); // Fixture: the party destroyed the Skeleton Transformer with Dyson.
    auto necromancers = tapes.questBit(static_cast<QuestBit>(19));
    auto sun = tapes.questBit(static_cast<QuestBit>(20));
    auto oskarsTopic = tapes.custom([] { return pNPCStats->pNPCData[oskar].dialogue_1_evt_id; });
    auto house = tapes.house();
    auto braziers = tapes.totalItemCount(brazier);
    auto gold = tapes.gold();
    auto speech = tapes.speeches();
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(enterTemple(game));
    clickEvent(game, leaderDoor);
    ASSERT_NO_FATAL_FAILURE(askOskar(game));
    ASSERT_NO_FATAL_FAILURE(askOskar(game));
    pParty->_questBits.reset(static_cast<QuestBit>(27)); // Fixture: isolate the Sun alliance from the separate Transformer refusal.
    ASSERT_NO_FATAL_FAILURE(leave(game, "out07.odm"));
    ASSERT_NO_FATAL_FAILURE(enterGuild(game));
    ASSERT_TRUE(mm8::addItemById(&pParty->pCharacters[0].inventory, brazier)); // Fixture: the brazier the party took from the Temple of the Sun.
    clickEvent(game, leaderDoor);
    test.stopTaping();

    EXPECT_EQ(sun, tape(false, true));
    EXPECT_EQ(necromancers, tape(false));
    EXPECT_EQ(oskarsTopic, tape(102u, 103u, 0u));
    EXPECT_EQ(house, tape(HOUSE_INVALID, static_cast<HouseId>(182), HOUSE_INVALID));
    EXPECT_EQ(braziers, tape(0, 1));
    EXPECT_EQ(gold.adjacentDeltas(), tape(10000)); // The Temple's reward alone.
    EXPECT_EQ(std::ranges::count(speech.flatten(), SPEECH_DOOR_LOCKED), 1);
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
}
