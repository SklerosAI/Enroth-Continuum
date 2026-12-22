#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8ItemEffectTestHelpers.h"
#include "MM8JourneyTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "MM8QuestRepairsTestHelpers.h"

#include "Engine/Engine.h"
#include "Engine/Evt/EvtInstruction.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Party.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"
#include "GUI/UI/UIHouses.h"
#include "Utility/ScopeGuard.h"

namespace qr = quest_repairs_test;

static constexpr int masul = 68;
static constexpr int ironRations = 141;
static constexpr HouseId councilChamber = static_cast<HouseId>(175);

static std::vector<std::string> globalMessages(int eventId) {
    std::vector<std::string> result;
    for (const EvtInstruction &instruction : engine->_globalEventMap.function(eventId))
        if (instruction.opcode == EVENT_ShowMessage)
            result.push_back(pNPCTopics[instruction.data.text_id - 1].pText);
    return result;
}

GAME_TEST(MM8Jail, FinedPartyMeetsTheDungeonLordsAndKeepsItsFine) {
    // MM8 has no jail. A fined party that walks into a throne room meets whoever sits there and keeps its fine.
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    const bool noActors = engine->config->debug.NoActors.value();
    const bool noDamage = engine->config->debug.NoDamage.value();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoActors.setValue(noActors); engine->config->debug.NoDamage.setValue(noDamage));
    engine->config->debug.NoActors.setValue(true);
    engine->config->debug.NoDamage.setValue(true);
    // The throne rooms of the Necromancers' Guild and the Temple of the Sun. Their doors run event 201.
    for (const auto &[map, house] : {std::pair("d19.blv", 180), std::pair("d22.blv", 182)}) {
        SCOPED_TRACE(map);
        game.teleportTo(pMapTable->GetMapInfo(map), Vec3f(), 0);
        pParty->uFine = 100; // Fixture, because nothing in MM8 fines the party.
        auto entered = tapes.house();
        auto fine = tapes.custom([] { return pParty->uFine; });
        auto terms = tapes.custom([] { return pParty->uNumPrisonTerms; });
        auto year = tapes.custom([] { return pParty->GetPlayingTime().toYears(); });
        test.startTaping();
        ASSERT_NO_FATAL_FAILURE(qr::clickIndoorEvent(game, 201));
        test.stopTaping();
        EXPECT_EQ(entered, tape(HOUSE_INVALID, static_cast<HouseId>(house)));
        EXPECT_EQ(fine, tape(100));
        EXPECT_EQ(terms, tape(0));
        EXPECT_EQ(year, tape(year.front()));
        game.goToGame();
    }
}

GAME_TEST(MM8Council, MasulGivesIronRationsOnlyOnce) {
    // Once the hearts are traded for the Conflux Key, Masul in the council chamber gives the party twenty food, once.
    MM_AT_SCOPE_EXIT(qr::policies(true, true, true));
    ASSERT_NO_FATAL_FAILURE(qr::begin(game));
    pParty->_questBits.set(static_cast<QuestBit>(23)); // Minotaur quest fixture. d24's leave script then seats Masul.
    game.teleportTo(pMapTable->GetMapInfo("d24.blv"), Vec3f(1, -100, -85), 271);
    qr::isolate();
    ASSERT_NO_FATAL_FAILURE(qr::portalOut(game));
    ASSERT_EQ(pNPCStats->pNPCData[masul].house, councilChamber);
    for (int heart : {606, 607, 608, 609}) // Fixture for the four elemental plane quests.
        ASSERT_TRUE(pParty->pCharacters[0].inventory.add(effect_test::nativeItem(static_cast<ItemId>(heart))));
    ASSERT_NO_FATAL_FAILURE(qr::selectReadyHero(game)); // The door ignores a hero still recovering from Town Portal.
    pack_test::enterOutdoorHouse(game, "out02.odm", static_cast<HouseId>(276), 75); // The door that makes the key.
    game.goToGame();
    ASSERT_EQ(pNPCStats->pNPCData[masul].dialogue_1_evt_id, ironRations);
    game.teleportTo(pMapTable->GetMapInfo("d09.blv"), Vec3f(-1752, 1402, 449), 0);
    qr::isolate();
    ASSERT_NO_FATAL_FAILURE(qr::clickIndoorEvent(game, 171));
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    ASSERT_EQ(window_SpeakInHouse->houseId(), councilChamber);
    ASSERT_NO_FATAL_FAILURE(journey_test::resident(game, masul));
    const std::vector<std::string> messages = globalMessages(ironRations);
    ASSERT_EQ(messages.size(), 2); // The gift, then the reply once it is given.

    auto food = tapes.food();
    auto given = tapes.questBit(static_cast<QuestBit>(99));
    auto text = tapes.custom([] { return current_npc_text; });
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_1));
    ASSERT_NO_FATAL_FAILURE(journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_1));
    test.stopTaping();
    EXPECT_EQ(food, tape(7, 27));
    EXPECT_EQ(given, tape(false, true));
    EXPECT_CONTAINS(text, messages[0]);
    EXPECT_CONTAINS(text, messages[1]);
}
