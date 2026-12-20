#include <algorithm>
#include <array>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Evt/Processor.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Party.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Tables/HouseTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIHouseEnums.h"
#include "GUI/UI/UIHouses.h"

#include "Utility/Memory/Blob.h"
#include "Utility/ScopeGuard.h"

// SERVICE-01 identity control: two NPC residents of ONE house window share the surface house, map, resource and
// session fences. Only the selected resident and its conversation generation tell their topics apart.
// Existing MM8NpcTopicContext forgery/staleness cases use the street surface, and house-surface promotion/question
// helpers select a single resident. This case switches residents inside the same window through real input.

struct IdentityResidents {
    HouseId house = HOUSE_INVALID;
    int first = 0;
    int second = 0;
    bool declaredPlacement = false;
};

static std::array<unsigned int, 6> identityTopicEvents(const NPCData &npc) {
    return {npc.dialogue_1_evt_id, npc.dialogue_2_evt_id, npc.dialogue_3_evt_id,
        npc.dialogue_4_evt_id, npc.dialogue_5_evt_id, npc.dialogue_6_evt_id};
}

static bool hasIdentityTopic(const NPCData &npc) {
    return std::ranges::any_of(identityTopicEvents(npc), [](unsigned int event) { return event > 0; });
}

static bool identityHouseOpen(HouseId house) {
    // Selection filter only. It mirrors enterHouse's opening window so no clock fixture is needed.
    const int openHours = houseTable[house].uOpenTime;
    const int closeHours = houseTable[house].uCloseTime;
    const Time now = pParty->GetPlayingTime();
    const Time day = Time::fromDays(now.toDays());
    const Time open = day + Duration::fromHours(openHours);
    const Time close = day + Duration::fromHours(closeHours);
    return closeHours > openHours ? now >= open && now <= close : now <= close || now >= open;
}

static std::vector<HouseId> identityDoorHouses() {
    // Reachable providers: interactive out01 SpeakInHouse doors, each house once, in authored trigger order.
    std::vector<HouseId> result;
    for (auto trigger : engine->_localEventMap.enumerateTriggers(EVENT_SpeakInHouse)) {
        if (!engine->_localEventMap.isInteractive(trigger.eventId))
            continue;
        const HouseId house = engine->_localEventMap.instruction(trigger.eventId, trigger.eventStep).data.house_id;
        if (!std::ranges::contains(result, house))
            result.push_back(house);
    }
    return result;
}

static bool plainResidentHouse(HouseId house) {
    // Rooms whose prepared occupants are only NPC residents: no proprietor, dungeon exit or Inn roster window.
    return houseAnimation(houseTable[house].uAnimationID).house_npc_id == 0 && houseTable[house].uExitPicID == 0 &&
        houseTable[house].uType != HOUSE_TYPE_ADVENTURERS_INN && identityHouseOpen(house);
}

static std::vector<int> unhiredResidents(HouseId house) {
    // Selection filter only, matching prepareHouse's authored membership rule. Real entry is asserted separately.
    std::vector<int> result;
    for (int i = 1; i < pNPCStats->uNumNewNPCs; ++i)
        if (pNPCStats->pNPCData[i].house == house && !(pNPCStats->pNPCData[i].flags & NPC_HIRED))
            result.push_back(i);
    return result;
}

static IdentityResidents findIdentityResidents() {
    const std::vector<HouseId> doors = identityDoorHouses();
    // Preferred: an authored plain room with two topic-bearing residents.
    for (HouseId house : doors) {
        if (!plainResidentHouse(house))
            continue;
        std::vector<int> speakers;
        for (int npc : unhiredResidents(house))
            if (hasIdentityTopic(pNPCStats->pNPCData[npc]))
                speakers.push_back(npc);
        if (speakers.size() >= 2)
            return {house, speakers[0], speakers[1], false};
    }
    // Otherwise a declared co-resident placement: an authored resident of another reachable out01 door joins an
    // authored single-speaker room. Both keep their original native identities and topic programs.
    for (HouseId house : doors) {
        if (!plainResidentHouse(house))
            continue;
        const auto residents = unhiredResidents(house);
        const auto first = std::ranges::find_if(residents, [](int npc) { return hasIdentityTopic(pNPCStats->pNPCData[npc]); });
        if (first == residents.end())
            continue;
        for (HouseId other : doors) {
            if (other == house)
                continue;
            for (int npc : unhiredResidents(other))
                if (hasIdentityTopic(pNPCStats->pNPCData[npc]))
                    return {house, *first, npc, true};
        }
    }
    return {};
}

static int selectedResident() {
    if (current_screen_type != SCREEN_HOUSE || !window_SpeakInHouse || currentHouseNpc < 0 ||
        std::cmp_greater_equal(currentHouseNpc, houseNpcs.size()) || !houseNpcs[currentHouseNpc].npc)
        return -1;
    return static_cast<int>(houseNpcs[currentHouseNpc].npc - &pNPCStats->pNPCData[0]);
}

static void selectResident(EngineController &game, int npc) {
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    ASSERT_EQ(currentHouseNpc, -1);
    const auto found = std::ranges::find(houseNpcs, &pNPCStats->pNPCData[npc], &HouseNpcDesc::npc);
    ASSERT_NE(found, houseNpcs.end());
    game.pressGuiButton(fmt::format("House_Npc{}", found - houseNpcs.begin()));
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    ASSERT_EQ(selectedResident(), npc);
}

static void backToResidents(EngineController &game) {
    // A multi-resident room backs out to its portrait menu before the house itself closes.
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    ASSERT_EQ(currentHouseNpc, -1);
}

static void leaveIdentityHouse(EngineController &game) {
    for (int press = 0; press < 3 && current_screen_type == SCREEN_HOUSE; ++press) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
    }
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(window_SpeakInHouse, nullptr);
}

static void expectHouseProvenance(const EvtContext &context, int npc, int slot, HouseId house) {
    ASSERT_TRUE(context.mm8NpcTopic);
    const auto &proof = *context.mm8NpcTopic;
    EXPECT_EQ(context.source, EVT_SOURCE_GLOBAL);
    EXPECT_EQ(context.eventId, static_cast<int>(identityTopicEvents(pNPCStats->pNPCData[npc])[slot]));
    EXPECT_EQ(proof.nativeNpcId, npc);
    EXPECT_EQ(proof.surface, MM8NpcTopicSurface::HOUSE);
    EXPECT_EQ(proof.surfaceHouseId, std::to_underlying(house));
    EXPECT_EQ(proof.npcHouseId, std::to_underlying(pNPCStats->pNPCData[npc].house));
    EXPECT_EQ(proof.loadedMapId, std::to_underlying(engine->_currentLoadedMapId));
    EXPECT_EQ(proof.topicSlot, slot);
    EXPECT_EQ(proof.expectedEventId, context.eventId);
    EXPECT_EQ(proof.resourceGeneration, engine->_mm8SessionResources->generation());
    EXPECT_EQ(proof.sessionGeneration, mm8SessionBackingGeneration());
    EXPECT_EQ(proof.conversationGeneration, currentMM8NpcConversationGeneration());
    EXPECT_TRUE(isCurrentMM8NpcTopicContext(context));
}

static std::vector<EvtContext> selectedContexts(int npc, HouseId house) {
    // Read-only identity queries for every authored nonzero slot. No authored topic event is executed.
    std::vector<EvtContext> result;
    const auto events = identityTopicEvents(pNPCStats->pNPCData[npc]);
    for (int slot = 0; slot < 6; ++slot) {
        if (!events[slot])
            continue;
        SCOPED_TRACE(fmt::format("npc={} slot={} event={}", npc, slot, events[slot]));
        const auto context = makeMM8NpcTopicContext(pNPCStats->pNPCData[npc], slot);
        EXPECT_TRUE(context);
        if (!context)
            continue;
        expectHouseProvenance(*context, npc, slot, house);
        result.push_back(*context);
    }
    return result;
}

static void expectUnavailable(int npc) {
    // An unselected co-resident cannot mint a topic context in the same room.
    const auto events = identityTopicEvents(pNPCStats->pNPCData[npc]);
    for (int slot = 0; slot < 6; ++slot)
        if (events[slot])
            EXPECT_FALSE(makeMM8NpcTopicContext(pNPCStats->pNPCData[npc], slot)) << fmt::format("npc={} slot={}", npc, slot);
}

static void expectRetired(const std::vector<EvtContext> &contexts) {
    for (const EvtContext &context : contexts) {
        EXPECT_FALSE(isCurrentMM8NpcTopicContext(context)) << context.eventId;
        EXPECT_FALSE(canShowTopic(context)) << context.eventId;
    }
}

static std::string identityEventRecord(int event, int step, EvtOpcode opcode, std::initializer_list<int> payload) {
    std::string bytes;
    for (int value : {static_cast<int>(payload.size()) + 4, event & 255, event >> 8, step, static_cast<int>(std::to_underlying(opcode))})
        bytes.push_back(static_cast<char>(value));
    for (int value : payload)
        bytes.push_back(static_cast<char>(value));
    return bytes;
}

static EvtProgram identityMarkerProgram() {
    // Synthetic ordinary global topics, separate from authored quest IDs and rewards.
    // Event500 adds one and event501 adds ten to the same map variable, so any stale replay is visible.
    const std::string source = identityEventRecord(500, 0, EVENT_Add, {0x7D, 0, 1, 0, 0, 0}) + identityEventRecord(500, 1, EVENT_Exit, {0}) +
        identityEventRecord(501, 0, EVENT_Add, {0x7D, 0, 10, 0, 0, 0}) + identityEventRecord(501, 1, EVENT_Exit, {0});
    return EvtProgram::load(Blob::fromString(source), GameTitle::MM8);
}

static void configureIdentityTopic(NPCData *npc, unsigned int event) {
    npc->canJoin = false;
    npc->dialogue_1_evt_id = event;
    npc->dialogue_2_evt_id = npc->dialogue_3_evt_id = npc->dialogue_4_evt_id = npc->dialogue_5_evt_id = npc->dialogue_6_evt_id = 0;
}

static std::vector<std::string> scriptedButtons() {
    std::vector<std::string> result;
    if (!pDialogueWindow)
        return result;
    for (const GUIButton *button : pDialogueWindow->vButtons)
        if (button->msg == UIMSG_SelectHouseNPCDialogueOption && button->msg_param >= std::to_underlying(DIALOGUE_SCRIPTED_LINE_1) &&
            button->msg_param <= std::to_underlying(DIALOGUE_SCRIPTED_LINE_6))
            result.push_back(button->id);
    return result;
}

static void pressOnlyScriptedTopic(EngineController &game) {
    const auto buttons = scriptedButtons();
    ASSERT_EQ(buttons.size(), 1u);
    const auto button = std::ranges::find_if(pDialogueWindow->vButtons, [](const GUIButton *candidate) {
        return candidate->msg == UIMSG_SelectHouseNPCDialogueOption && candidate->msg_param == std::to_underlying(DIALOGUE_SCRIPTED_LINE_1);
    });
    ASSERT_NE(button, pDialogueWindow->vButtons.end());
    game.pressGuiButton((*button)->id);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
}

GAME_TEST(MM8ServiceIdentity, ResidentSwitchInsideOneHouseRetiresTheEarlierResidentsTopicIdentity) {
    // Declared prerequisites: the first-map greeting clock fixture, damage protection during door placement and,
    // only when out01 has no authored two-speaker room, one co-resident placement. Every selection uses real input.
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    const bool noDamage = engine->config->debug.NoDamage.value();
    ScopeGuard restoreDamage([&] { engine->config->debug.NoDamage.setValue(noDamage); });
    engine->config->debug.NoDamage.setValue(true);
    testing::Test::RecordProperty("initialized_games", 1);

    const IdentityResidents pair = findIdentityResidents();
    ASSERT_NE(pair.house, HOUSE_INVALID) << "No reachable out01 room or authored co-resident supplies two topic speakers";
    NPCData &first = pNPCStats->pNPCData[pair.first];
    NPCData &second = pNPCStats->pNPCData[pair.second];
    const HouseId secondHome = second.house;
    ScopeGuard restorePlacement([&] { second.house = secondHome; });
    if (pair.declaredPlacement)
        second.house = pair.house; // Declared co-resident placement; identity and program are unchanged.
    testing::Test::RecordProperty("declared_co_resident", pair.declaredPlacement ? 1 : 0);

    // Phase 1: authored topic identities, queried read-only around real resident switches.
    ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, "out01.odm", pair.house));
    ASSERT_EQ(window_SpeakInHouse->houseId(), pair.house);
    ASSERT_GE(houseNpcs.size(), 2u);
    for (const HouseNpcDesc &desc : houseNpcs)
        ASSERT_EQ(desc.type, HOUSE_NPC);
    ASSERT_EQ(currentHouseNpc, -1);
    expectUnavailable(pair.first);
    expectUnavailable(pair.second);
    const GUIWindow *room = window_SpeakInHouse.get();

    auto screens = tapes.screen();
    auto houses = tapes.house();
    auto selected = tapes.custom(&selectedResident);
    auto gold = tapes.gold();
    auto homes = tapes.custom([&] { return std::pair(first.house, second.house); });
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(selectResident(game, pair.first));
    const uint64_t firstEpoch = currentMM8NpcConversationGeneration();
    EXPECT_NE(firstEpoch, 0u);
    const auto firstContexts = selectedContexts(pair.first, pair.house);
    ASSERT_FALSE(firstContexts.empty());
    expectUnavailable(pair.second);

    ASSERT_NO_FATAL_FAILURE(backToResidents(game));
    EXPECT_EQ(window_SpeakInHouse.get(), room); // The same window survives the portrait return.
    expectRetired(firstContexts);
    expectUnavailable(pair.first);

    ASSERT_NO_FATAL_FAILURE(selectResident(game, pair.second));
    const uint64_t secondEpoch = currentMM8NpcConversationGeneration();
    EXPECT_NE(secondEpoch, 0u);
    EXPECT_NE(secondEpoch, firstEpoch);
    const auto secondContexts = selectedContexts(pair.second, pair.house);
    ASSERT_FALSE(secondContexts.empty());
    expectRetired(firstContexts);
    expectUnavailable(pair.first);

    ASSERT_NO_FATAL_FAILURE(backToResidents(game));
    ASSERT_NO_FATAL_FAILURE(selectResident(game, pair.first));
    const uint64_t reselectedEpoch = currentMM8NpcConversationGeneration();
    EXPECT_NE(reselectedEpoch, 0u);
    EXPECT_NE(reselectedEpoch, firstEpoch);
    EXPECT_NE(reselectedEpoch, secondEpoch);
    const auto reselectedContexts = selectedContexts(pair.first, pair.house);
    EXPECT_EQ(reselectedContexts.size(), firstContexts.size());
    expectRetired(firstContexts); // The same resident and slot in the same room still needs the new epoch.
    expectRetired(secondContexts);
    expectUnavailable(pair.second);

    ASSERT_NO_FATAL_FAILURE(leaveIdentityHouse(game));
    test.stopTaping();
    EXPECT_EQ(currentMM8NpcConversationGeneration(), 0u); // No resident conversation outlives its house window.
    expectRetired(reselectedContexts);
    EXPECT_EQ(screens, tape(SCREEN_HOUSE, SCREEN_GAME));
    EXPECT_EQ(houses, tape(pair.house, HOUSE_INVALID));
    EXPECT_EQ(selected, tape(-1, pair.first, -1, pair.second, -1, pair.first, -1));
    EXPECT_EQ(gold, tape(gold.front()));
    EXPECT_EQ(homes, tape(homes.front()));
    testing::Test::RecordProperty("authored_topic_contexts", static_cast<int>(firstContexts.size() + secondContexts.size()));

    // Phase 2: the same slot-0 button dispatches only the selected resident's topic. Declared synthetic topics
    // replace both residents' program fields and the global program for this phase only.
    const NPCData originalFirst = first;
    const NPCData originalSecond = second;
    const auto originalProgram = engine->_globalEventMap;
    const auto originalLabels = std::pair(pNPCTopics[500], pNPCTopics[501]);
    const int originalMarker = engine->_persistentVariables.mapVars[0];
    ScopeGuard restoreTopics([&] {
        first = originalFirst;
        second = originalSecond;
        engine->_globalEventMap = originalProgram;
        pNPCTopics[500] = originalLabels.first;
        pNPCTopics[501] = originalLabels.second;
        engine->_persistentVariables.mapVars[0] = originalMarker;
    });
    configureIdentityTopic(&first, 500);
    configureIdentityTopic(&second, 501);
    pNPCTopics[500].pTopic = "Identity fixture first";
    pNPCTopics[501].pTopic = "Identity fixture second";
    engine->_globalEventMap = identityMarkerProgram();
    engine->_persistentVariables.mapVars[0] = 0;
    ASSERT_TRUE(identityHouseOpen(pair.house));
    ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, "out01.odm", pair.house));
    ASSERT_EQ(currentHouseNpc, -1);

    auto marker = tapes.custom([] { return engine->_persistentVariables.mapVars[0]; });
    auto dispatchSelected = tapes.custom(&selectedResident);
    auto dispatchGold = tapes.gold();
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(selectResident(game, pair.first));
    const auto staleFirst = makeMM8NpcTopicContext(first, 0);
    ASSERT_TRUE(staleFirst);
    ASSERT_NO_FATAL_FAILURE(expectHouseProvenance(*staleFirst, pair.first, 0, pair.house));
    ASSERT_NO_FATAL_FAILURE(pressOnlyScriptedTopic(game));
    EXPECT_EQ(engine->_persistentVariables.mapVars[0], 1);
    ASSERT_EQ(selectedResident(), pair.first); // The same room owner keeps its rebuilt menu.

    ASSERT_NO_FATAL_FAILURE(backToResidents(game));
    ASSERT_NO_FATAL_FAILURE(selectResident(game, pair.second));
    expectRetired({*staleFirst});
    runEvent(*staleFirst); // Direct gateway probe of the retired value; ordinary input never reaches this context.
    EXPECT_EQ(engine->_persistentVariables.mapVars[0], 1);
    ASSERT_NO_FATAL_FAILURE(pressOnlyScriptedTopic(game));
    EXPECT_EQ(engine->_persistentVariables.mapVars[0], 11);

    ASSERT_NO_FATAL_FAILURE(backToResidents(game));
    ASSERT_NO_FATAL_FAILURE(selectResident(game, pair.first));
    ASSERT_NO_FATAL_FAILURE(pressOnlyScriptedTopic(game));
    EXPECT_EQ(engine->_persistentVariables.mapVars[0], 12);
    ASSERT_NO_FATAL_FAILURE(leaveIdentityHouse(game));
    test.stopTaping();
    EXPECT_EQ(marker, tape(0, 1, 11, 12));
    EXPECT_EQ(dispatchSelected, tape(-1, pair.first, -1, pair.second, -1, pair.first, -1));
    EXPECT_EQ(dispatchGold, tape(dispatchGold.front()));
    EXPECT_EQ(first.house, pair.house);
    EXPECT_EQ(second.house, pair.house);
    testing::Test::RecordProperty("resident_switch_dispatches", 3);
}
