#include <string>

#include "Testing/Game/GameTest.h"
#include "MM8JourneyTestHelpers.h"
#include "MM8QuestRepairsTestHelpers.h"

#include "Engine/Engine.h"
#include "Engine/Evt/EvtInstruction.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"
#include "GUI/UI/UIHouses.h"
#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"

namespace qr = quest_repairs_test;

static constexpr int councilLeader = 68;
static constexpr unsigned int oracleTopic = 139; // MM7's Oracle topic number, a council topic in MM8.

static std::string globalMessage(int eventId) {
    for (const EvtInstruction &instruction : engine->_globalEventMap.function(eventId))
        if (instruction.opcode == EVENT_ShowMessage)
            return pNPCTopics[instruction.data.text_id - 1].pText;
    throw Exception("Global event {} shows no message", eventId);
}

GAME_TEST(MM8InheritedAbsence, CouncilTopicNumberedLikeTheMM7OracleShowsItsOwnMessage) {
    // A council leader's topic that shares its event number with MM7's Oracle answered with the Oracle's lost-item
    // reply instead of the topic's own message.
    MM_AT_SCOPE_EXIT(qr::policies(true, true, true));
    ASSERT_NO_FATAL_FAILURE(qr::begin(game));
    pParty->_questBits.set(static_cast<QuestBit>(23)); // d24's leave script then seats the leader in the council.
    game.teleportTo(pMapTable->GetMapInfo("d24.blv"), Vec3f(1, -100, -85), 271);
    qr::isolate();
    ASSERT_NO_FATAL_FAILURE(qr::portalOut(game));
    ASSERT_EQ(pNPCStats->pNPCData[councilLeader].house, static_cast<HouseId>(175));
    pParty->_questBits.set(static_cast<QuestBit>(37)); // d09's council door then hands out the topic.
    game.teleportTo(pMapTable->GetMapInfo("d09.blv"), Vec3f(-1752, 1402, 449), 0);
    qr::isolate();
    ASSERT_NO_FATAL_FAILURE(qr::clickIndoorEvent(game, 171));
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    ASSERT_NE(window_SpeakInHouse, nullptr);
    ASSERT_EQ(window_SpeakInHouse->houseId(), static_cast<HouseId>(175));
    ASSERT_EQ(pNPCStats->pNPCData[councilLeader].dialogue_1_evt_id, oracleTopic);
    ASSERT_NO_FATAL_FAILURE(journey_test::resident(game, councilLeader));

    auto text = tapes.custom([] { return current_npc_text; });
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto topic = tapes.custom([] { return pNPCStats->pNPCData[councilLeader].dialogue_1_evt_id; });
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_1));
    test.stopTaping();
    EXPECT_CONTAINS(text, globalMessage(oracleTopic));
    EXPECT_EQ(held, tape(ITEM_NULL));
    EXPECT_EQ(topic, tape(oracleTopic));
}
