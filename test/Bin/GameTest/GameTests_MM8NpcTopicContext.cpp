#include <algorithm>
#include <array>
#include <cstdlib>
#include <initializer_list>
#include <limits>
#include <stdexcept>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "OffscreenCaptureForTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Objects/NPC.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Timer.h"
#include "Engine/Tables/HostilityTable.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/Tables/OverlayTable.h"
#include "Engine/Tables/PortraitFrameTable.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/NPCTopics.h"
#include "GUI/UI/UIBranchlessDialogue.h"
#include "GUI/UI/UITransition.h"
#include "GUI/UI/UIDialogue.h"
#include "GUI/UI/UIStatusBar.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"
#include "Utility/ScopeGuard.h"

static void createTopicContextHero(EngineController &game) {
    game.goToMainMenu();
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    game.pressGuiButton("PartyCreation_Skill0");
    game.tick();
    game.pressGuiButton("PartyCreation_Skill1");
    game.tick();
    while (CharacterCreation_GetUnspentAttributePointCount() > 0) {
        const int before = CharacterCreation_GetUnspentAttributePointCount();
        for (Attribute stat : allStatAttributes()) {
            game.pressGuiButton(fmt::format("PartyCreation_Plus{}", std::to_underlying(stat)));
            game.tick();
            if (CharacterCreation_GetUnspentAttributePointCount() < before)
                break;
        }
        ASSERT_LT(CharacterCreation_GetUnspentAttributePointCount(), before);
    }
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick(11); // Finish the authored arrival before another NPC input can take ownership of the conversation.
    game.goToGame();
}

static std::array<unsigned int, 6> contextNpcEvents(const NPCData &npc) {
    return {npc.dialogue_1_evt_id, npc.dialogue_2_evt_id, npc.dialogue_3_evt_id,
        npc.dialogue_4_evt_id, npc.dialogue_5_evt_id, npc.dialogue_6_evt_id};
}

static Actor *nativeTopicActor() {
    const auto found = std::ranges::find_if(pActors, [](Actor &actor) {
        if (actor.monsterInfo.hostilityType != HOSTILITY_FRIENDLY || !actor.CanAct() || !actor.ActorFriend() ||
            actor.GetActorsRelation(nullptr) != HOSTILITY_FRIENDLY || actor.npcId <= 0 ||
            std::cmp_greater_equal(actor.npcId, pNPCStats->pNPCData.size()))
            return false;
        return std::ranges::any_of(contextNpcEvents(pNPCStats->pNPCData[actor.npcId]), [](int event) { return event > 0; });
    });
    return found == pActors.end() ? nullptr : &*found;
}

static void talkToContextActor(EngineController &game, Actor *actor) {
    const int npcId = actor->npcId;
    game.teleportTo(engine->_currentLoadedMapId, actor->pos - Vec3f(180, 0, 0), 0);
    game.pointMouseAtActor(actor->id);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
    ASSERT_EQ(speakingNpcId, npcId);
}

static std::string contextEventRecord(int event, int step, EvtOpcode opcode, std::initializer_list<int> payload) {
    std::string bytes;
    for (int value : {static_cast<int>(payload.size()) + 4, event & 255, event >> 8, step, static_cast<int>(std::to_underlying(opcode))})
        bytes.push_back(static_cast<char>(value));
    for (int value : payload)
        bytes.push_back(static_cast<char>(value));
    return bytes;
}

static EvtProgram topicContextProgram() {
    // Synthetic ordinary global topic, kept separate from real quest IDs and rewards.
    const std::string source = contextEventRecord(500, 0, EVENT_Set, {0x7D, 0, 71, 0, 0, 0}) +
        contextEventRecord(500, 1, EVENT_Exit, {0});
    return EvtProgram::load(Blob::fromString(source), GameTitle::MM8);
}

static void configureContextTopic(NPCData *npc) {
    npc->canJoin = false;
    npc->dialogue_1_evt_id = 500;
    npc->dialogue_2_evt_id = npc->dialogue_3_evt_id = npc->dialogue_4_evt_id = npc->dialogue_5_evt_id = npc->dialogue_6_evt_id = 0;
}

static void replaceContextProviderAtSameAddress() {
    const auto &view = engine->_mm8SessionResources->view();
    const Blob games = dfs->read("data/games.lod");
    MM8SessionResourceInputs inputs{games, view.portraits, *pItemTable, *pMapTable, *pPortraitFrameTable, *pNPCStats,
        *pOverlayTable, *pMonsterStats, *pMonsterList, *pObjectTable, *pSpriteFrameTable, *pSpellStats, *pHostilityTable};
    inputs.additionalNpcDomains = view.additionalNpcDomains;
    inputs.forkContext = view.forkContext;
    inputs.customRecruits = view.customRecruits;
    inputs.classForms = view.classForms;
    // Independent owned resources must remain alive throughout reconstruction of the selected bundle.
    auto copy = std::make_unique<MM8SessionResourceBundle>(GameTitle::MM8, inputs);
    const auto &copied = copy->view();
    // ResourceInputs holds references, so use a fresh aggregate for the independent portrait lifetime.
    MM8SessionResourceInputs finalInputs{games, copied.portraits, *pItemTable, *pMapTable, *pPortraitFrameTable, *pNPCStats,
        *pOverlayTable, *pMonsterStats, *pMonsterList, *pObjectTable, *pSpriteFrameTable, *pSpellStats, *pHostilityTable};
    finalInputs.additionalNpcDomains = copied.additionalNpcDomains;
    finalInputs.forkContext = copied.forkContext;
    finalInputs.customRecruits = copied.customRecruits;
    finalInputs.classForms = copied.classForms;
    auto *address = engine->_mm8SessionResources.release();
    std::destroy_at(address);
    try {
        engine->_mm8SessionResources.reset(std::construct_at(address, GameTitle::MM8, finalInputs));
    } catch (...) {
        ::operator delete(address);
        throw;
    }
    EXPECT_EQ(engine->_mm8SessionResources.get(), address);
}

GAME_TEST(MM8NpcNamespace, NativeStreetLookupAndTypeShareOwnedTableAndDistinctRefusals) {
    createTopicContextHero(game); // One initialization for all admitted IDs and refusal boundaries.
    ASSERT_EQ(pNPCStats->pNPCData.size(), 551u);
    ASSERT_EQ(pNPCStats->uNumNewNPCs, 551);
    for (int id = 0; id <= 550; ++id) {
        SCOPED_TRACE(id);
        EXPECT_EQ(getNPCData(id), &pNPCStats->pNPCData[id]);
        EXPECT_EQ(getNPCType(id), NPC_TYPE_QUEST);
    }
    const auto expectRefusal = [](int id, std::string_view reason) {
        SCOPED_TRACE(id);
        for (bool typeOnly : {true, false}) {
            try {
                if (typeOnly)
                    (void) getNPCType(id);
                else
                    (void) getNPCData(id);
                FAIL() << "Unowned NPC link admitted";
            } catch (const std::out_of_range &error) {
                EXPECT_NE(std::string_view(error.what()).find(reason), std::string_view::npos);
            }
        }
    };
    for (int id : {std::numeric_limits<int>::min(), -5000, -1, 551, 999, 4999})
        expectRefusal(id, "outside the authored and generated namespaces");
    for (int id : {5000, 5099, 5100, 32767, std::numeric_limits<int>::max()})
        expectRefusal(id, "no owned generated-record source");
    {
        // A sibling scratch record is not a generated MM8 source, even when its encoded index fits that array.
        const auto original = pNPCStats->pAdditionalNPC[0];
        ScopeGuard restore([&] { pNPCStats->pAdditionalNPC[0] = original; });
        pNPCStats->pAdditionalNPC[0].name = "Foreign scratch owner";
        pNPCStats->pAdditionalNPC[0].canJoin = true;
        expectRefusal(5000, "no owned generated-record source");
    }
    {
        auto *original = pNPCStats;
        ScopeGuard restore([&] { pNPCStats = original; });
        pNPCStats = nullptr; // Missing native owner, not an empty authored record.
        expectRefusal(0, "native551-row table");
        expectRefusal(550, "native551-row table");
    }
    {
        const auto original = pNPCStats->uNumNewNPCs;
        ScopeGuard restore([&] { pNPCStats->uNumNewNPCs = original; });
        for (int count : {0, 501, 550, 552}) {
            pNPCStats->uNumNewNPCs = count;
            expectRefusal(550, "native551-row table");
        }
    }
    {
        pNPCStats->pNPCData.push_back(pNPCStats->pNPCData.back());
        ScopeGuard restore([&] { pNPCStats->pNPCData.pop_back(); });
        expectRefusal(550, "native551-row table");
        expectRefusal(551, "native551-row table");
    }
    Actor *actor = nativeTopicActor();
    ASSERT_NE(actor, nullptr);
    const int nativeNpcId = actor->npcId;
    ASSERT_NO_FATAL_FAILURE(talkToContextActor(game, actor)); // Actual click reaches the authored street record.
    EXPECT_EQ(speakingNpcId, nativeNpcId);
    EXPECT_EQ(getNPCData(speakingNpcId), &pNPCStats->pNPCData[nativeNpcId]);
    EXPECT_EQ(getNPCType(speakingNpcId), NPC_TYPE_QUEST);
    game.goToGame();
}

GAME_TEST(MM8NpcTopicContext, NativeStreetVisibilityMatchesTheUnscopedNativeControl) {
    createTopicContextHero(game);
    Actor *actor = nativeTopicActor();
    ASSERT_NE(actor, nullptr);
    const int nativeNpcId = actor->npcId;
    talkToContextActor(game, actor);
    const auto &npc = pNPCStats->pNPCData[nativeNpcId];
    const auto events = contextNpcEvents(npc);
    int checked = 0;
    for (int slot = 0; slot < 6; ++slot) {
        if (!events[slot])
            continue;
        const auto context = makeMM8NpcTopicContext(npc, slot);
        ASSERT_TRUE(context);
        EXPECT_EQ(context->source, EVT_SOURCE_GLOBAL);
        EXPECT_EQ(context->eventId, events[slot]);
        EXPECT_EQ(context->mm8NpcTopic->nativeNpcId, nativeNpcId);
        EXPECT_EQ(context->mm8NpcTopic->surface, MM8NpcTopicSurface::STREET);
        EXPECT_EQ(context->mm8NpcTopic->surfaceHouseId, 0);
        EXPECT_EQ(context->mm8NpcTopic->topicSlot, slot);
        EXPECT_EQ(context->mm8NpcTopic->loadedMapId, std::to_underlying(engine->_currentLoadedMapId));
        EXPECT_TRUE(isCurrentMM8NpcTopicContext(*context));
        EXPECT_EQ(canShowTopic(*context), canShowTopic(events[slot]));
        ++checked;
    }
    EXPECT_GT(checked, 0);
}

GAME_TEST(MM8NpcTopicContext, OrdinaryNpcTopicInputExecutesThroughItsConcreteContext) {
    createTopicContextHero(game);
    Actor *actor = nativeTopicActor();
    ASSERT_NE(actor, nullptr);
    auto &npc = pNPCStats->pNPCData[actor->npcId];
    const NPCData originalNpc = npc;
    const auto originalProgram = engine->_globalEventMap;
    const auto originalLabel = pNPCTopics[500];
    const int originalVariable = engine->_persistentVariables.mapVars[0];
    ScopeGuard restore([&] {
        npc = originalNpc;
        engine->_globalEventMap = originalProgram;
        pNPCTopics[500] = originalLabel;
        engine->_persistentVariables.mapVars[0] = originalVariable;
    });
    configureContextTopic(&npc);
    pNPCTopics[500].pTopic = "Context fixture";
    engine->_globalEventMap = topicContextProgram();
    engine->_persistentVariables.mapVars[0] = 0;
    talkToContextActor(game, actor);
    const auto context = makeMM8NpcTopicContext(npc, 0);
    ASSERT_TRUE(context);
    ASSERT_TRUE(canShowTopic(*context));
    ASSERT_NE(pDialogueWindow, nullptr);
    const auto button = std::ranges::find_if(pDialogueWindow->vButtons, [](const GUIButton *candidate) {
        return candidate->msg == UIMSG_SelectNPCDialogueOption && candidate->msg_param == std::to_underlying(DIALOGUE_SCRIPTED_LINE_1);
    });
    ASSERT_NE(button, pDialogueWindow->vButtons.end());
    game.pressGuiButton((*button)->id);
    game.tick();
    EXPECT_EQ(engine->_persistentVariables.mapVars[0], 71);
    EXPECT_EQ(speakingNpcId, context->mm8NpcTopic->nativeNpcId);
}

GAME_TEST(MM8NpcTopicContext, ForgedOrStaleSuppliedProvenanceRefusesBeforeAnyEventWrite) {
    createTopicContextHero(game);
    Actor *actor = nativeTopicActor();
    ASSERT_NE(actor, nullptr);
    auto &npc = pNPCStats->pNPCData[actor->npcId];
    const NPCData originalNpc = npc;
    const auto originalProgram = engine->_globalEventMap;
    const auto originalLabel = pNPCTopics[500];
    const int originalVariable = engine->_persistentVariables.mapVars[0];
    ScopeGuard restore([&] {
        npc = originalNpc;
        engine->_globalEventMap = originalProgram;
        pNPCTopics[500] = originalLabel;
        engine->_persistentVariables.mapVars[0] = originalVariable;
    });
    configureContextTopic(&npc);
    pNPCTopics[500].pTopic = "Context fixture";
    engine->_globalEventMap = topicContextProgram();
    talkToContextActor(game, actor);
    const auto current = makeMM8NpcTopicContext(npc, 0);
    ASSERT_TRUE(current);
    game.runGameRoutine([&] {
        const auto refuses = [&](const EvtContext &context) {
            engine->_persistentVariables.mapVars[0] = 0;
            EXPECT_FALSE(isCurrentMM8NpcTopicContext(context));
            EXPECT_FALSE(canShowTopic(context));
            runEvent(context);
            EXPECT_EQ(engine->_persistentVariables.mapVars[0], 0);
        };
        for (int invalid = 0; invalid < 13; ++invalid) {
            SCOPED_TRACE(invalid);
            auto forged = *current;
            auto &proof = *forged.mm8NpcTopic;
            if (invalid == 0) forged.source = EVT_SOURCE_MAP;
            if (invalid == 1) ++forged.eventId;
            if (invalid == 2) proof.nativeNpcId = -1;
            if (invalid == 3) proof.nativeNpcId = pNPCStats->pNPCData.size();
            if (invalid == 4) ++proof.surfaceHouseId;
            if (invalid == 5) proof.surface = MM8NpcTopicSurface::HOUSE;
            if (invalid == 6) ++proof.loadedMapId;
            if (invalid == 7) proof.topicSlot = -1;
            if (invalid == 8) proof.topicSlot = 6;
            if (invalid == 9) ++proof.expectedEventId;
            if (invalid == 10) ++proof.resourceGeneration;
            if (invalid == 11) ++proof.sessionGeneration;
            if (invalid == 12) ++proof.conversationGeneration;
            refuses(forged);
        }
        const int otherId = current->mm8NpcTopic->nativeNpcId == 0 ? 1 : 0;
        auto &otherNpc = pNPCStats->pNPCData[otherId];
        const NPCData originalOther = otherNpc;
        otherNpc = npc; // Matching display data/topic numbers do not alias a different concrete native ID.
        auto otherContext = *current;
        otherContext.mm8NpcTopic->nativeNpcId = otherId;
        refuses(otherContext);
        EXPECT_FALSE(makeMM8NpcTopicContext(otherNpc, 0));
        otherNpc = originalOther;
        engine->_persistentVariables.mapVars[0] = 0;
        runEvent(*current, 1);
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], 0); // Only an opaque pending owner may enter a later NPC step.
        const NPCData detached = npc;
        EXPECT_FALSE(makeMM8NpcTopicContext(detached, 0));
        engine->_persistentVariables.mapVars[0] = 0;
        auto detachedForDispatch = detached;
        EXPECT_EQ(handleScriptedNPCTopicSelection(DIALOGUE_SCRIPTED_LINE_1, &detachedForDispatch), DIALOGUE_MAIN);
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], 0); // The actual NPC path must not fall back to an unscoped event.
        npc.dialogue_1_evt_id = 501;
        refuses(*current);
        npc.dialogue_1_evt_id = 500;
        const HouseId house = npc.house;
        npc.house = static_cast<HouseId>(std::to_underlying(house) + 1);
        refuses(*current);
        npc.house = house;
        const MapId map = engine->_currentLoadedMapId;
        engine->_currentLoadedMapId = MAP_INVALID;
        refuses(*current);
        engine->_currentLoadedMapId = map;
        const auto generation = engine->_mm8SessionResources->generation();
        replaceContextProviderAtSameAddress();
        EXPECT_GT(engine->_mm8SessionResources->generation(), generation);
        refuses(*current);
        // Non-NPC global events keep the prior unscoped path and integer visibility wrapper.
        EXPECT_TRUE(canShowTopic(500));
        runEvent(EvtContext(EVT_SOURCE_GLOBAL, 500));
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], 71);
    });
}

static std::string markerContextProgram() {
    return contextEventRecord(500, 0, EVENT_Set, {0x7D, 0, 71, 0, 0, 0}) + contextEventRecord(500, 1, EVENT_Exit, {0});
}

static std::string promptContextProgram() {
    return contextEventRecord(500, 0, EVENT_PressAnyKey, {0}) +
        contextEventRecord(500, 1, EVENT_Set, {0x7D, 0, 71, 0, 0, 0}) + contextEventRecord(500, 2, EVENT_Exit, {0});
}

template<class Program, class Check>
static void withNpcContextFixture(EngineController &game, Program program, Check check) {
    createTopicContextHero(game);
    Actor *actor = nativeTopicActor();
    ASSERT_NE(actor, nullptr);
    auto &npc = pNPCStats->pNPCData[actor->npcId];
    const NPCData originalNpc = npc;
    const auto originalProgram = engine->_globalEventMap;
    const auto originalLabel = pNPCTopics[500];
    const int originalVariable = engine->_persistentVariables.mapVars[0];
    ScopeGuard restore([&] {
        npc = originalNpc;
        engine->_globalEventMap = originalProgram;
        pNPCTopics[500] = originalLabel;
        engine->_persistentVariables.mapVars[0] = originalVariable;
    });
    configureContextTopic(&npc);
    pNPCTopics[500].pTopic = "Context fixture";
    engine->_globalEventMap = EvtProgram::load(Blob::fromString(program(actor->npcId)), GameTitle::MM8);
    engine->_persistentVariables.mapVars[0] = 0;
    talkToContextActor(game, actor);
    const auto context = makeMM8NpcTopicContext(npc, 0);
    ASSERT_TRUE(context);
    check(npc, *context, actor);
    game.goToGame();
}

static void chooseContextTopic(EngineController &game) {
    ASSERT_NE(pDialogueWindow, nullptr);
    const auto button = std::ranges::find_if(pDialogueWindow->vButtons, [](const GUIButton *candidate) {
        return candidate->msg == UIMSG_SelectNPCDialogueOption && candidate->msg_param == std::to_underlying(DIALOGUE_SCRIPTED_LINE_1);
    });
    ASSERT_NE(button, pDialogueWindow->vButtons.end());
    game.pressGuiButton((*button)->id);
    game.tick();
}

GAME_TEST(MM8NpcTopicContext, OrdinaryContextExpiresOnCloseReopenAndSessionReplacement) {
    withNpcContextFixture(game, [](int) { return markerContextProgram(); }, [&](NPCData &npc, const EvtContext &context, Actor *actor) {
        game.goToGame();
        EXPECT_FALSE(isCurrentMM8NpcTopicContext(context));
        runEvent(context);
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], 0);
        talkToContextActor(game, actor);
        const auto reopened = makeMM8NpcTopicContext(npc, 0);
        ASSERT_TRUE(reopened);
        EXPECT_NE(reopened->mm8NpcTopic->conversationGeneration, context.mm8NpcTopic->conversationGeneration);
        EXPECT_FALSE(isCurrentMM8NpcTopicContext(context));
        EXPECT_TRUE(isCurrentMM8NpcTopicContext(*reopened));
        const auto newer = beginMM8NpcConversation();
        endMM8NpcConversation(reopened->mm8NpcTopic->conversationGeneration);
        EXPECT_TRUE(makeMM8NpcTopicContext(npc, 0)); // An older owner cannot close the newer epoch.
        endMM8NpcConversation(newer);
        EXPECT_FALSE(makeMM8NpcTopicContext(npc, 0));
        game.goToGame();
        talkToContextActor(game, actor);
        const auto beforeLoad = makeMM8NpcTopicContext(npc, 0);
        ASSERT_TRUE(beforeLoad);
        clearMM8SessionBacking();
        EXPECT_FALSE(isCurrentMM8NpcTopicContext(*beforeLoad));
        runEvent(*beforeLoad);
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], 0);
    });
}

GAME_TEST(MM8NpcTopicContext, OwnedPromptResumeCanTransformANativeClassAndContinueAtTheGameScreen) {
    // Synthetic event on a real selected street NPC. The opaque prompt receipt, close and resume use actual input.
    withNpcContextFixture(game, [](int) {
        return contextEventRecord(500, 0, EVENT_PressAnyKey, {0}) +
            contextEventRecord(500, 1, EVENT_ForPartyMember, {0}) +
            contextEventRecord(500, 2, EVENT_Set, {2, 0, 1, 0, 0, 0}) +
            contextEventRecord(500, 3, EVENT_Set, {0x7D, 0, 71, 0, 0, 0}) +
            contextEventRecord(500, 4, EVENT_Exit, {0});
    }, [&](NPCData &, const EvtContext &context, Actor *) {
        const int originalFace = pParty->pCharacters[0].uCurrentFace;
        const int originalVoice = pParty->pCharacters[0].uVoiceID;
        chooseContextTopic(game);
        ASSERT_NE(pGUIWindow_BranchlessDialogue, nullptr);
        const auto receipt = pGUIWindow_BranchlessDialogue->continuation();
        ASSERT_TRUE(receipt);
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], 0);
        game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
        game.tick(2);
        EXPECT_EQ(pGUIWindow_BranchlessDialogue, nullptr);
        EXPECT_EQ(current_screen_type, SCREEN_GAME);
        EXPECT_FALSE(isCurrentMM8NpcTopicContext(context));
        EXPECT_EQ(pParty->pCharacters[0].classType, CLASS_MM8_LICH);
        EXPECT_EQ(pParty->pCharacters[0].uPrevFace, originalFace);
        EXPECT_EQ(pParty->pCharacters[0].uPrevVoiceID, originalVoice);
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], 71); // A settled owned resume must run its suffix.
        runEvent(receipt->context, receipt->step);
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], 71); // Copied origin still cannot replay the receipt.
        // Replaying Set-Lich would replace these with 26/27 even though the marker stayed 71.
        EXPECT_EQ(pParty->pCharacters[0].uPrevFace, originalFace);
        EXPECT_EQ(pParty->pCharacters[0].uPrevVoiceID, originalVoice);
    });
}

GAME_TEST(MM8NpcTopicContext, ChainedPressAnyKeyKeepsImmutableOriginAndSnapshotsAuthoredUpdatesAtEachYield) {
    withNpcContextFixture(game, [](int npc) {
        return contextEventRecord(500, 0, EVENT_SetNPCTopic, {npc & 255, npc >> 8, 0, 0, 0, 245, 1, 0, 0}) +
            contextEventRecord(500, 1, EVENT_MoveNPC, {npc & 255, npc >> 8, 0, 0, 1, 0, 0, 0}) +
            contextEventRecord(500, 2, EVENT_PressAnyKey, {0}) +
            contextEventRecord(500, 3, EVENT_Set, {0x7D, 0, 11, 0, 0, 0}) +
            contextEventRecord(500, 4, EVENT_PressAnyKey, {0}) +
            contextEventRecord(500, 5, EVENT_Add, {0x7D, 0, 7, 0, 0, 0}) + contextEventRecord(500, 6, EVENT_Exit, {0});
    }, [&](NPCData &npc, const EvtContext &context, Actor *) {
        chooseContextTopic(game);
        ASSERT_NE(pGUIWindow_BranchlessDialogue, nullptr);
        const auto first = pGUIWindow_BranchlessDialogue->continuation();
        ASSERT_TRUE(first);
        EXPECT_EQ(first->context.mm8NpcTopic->expectedEventId, 500); // Origin remains the topic selected by real input.
        EXPECT_EQ(first->context.mm8NpcTopic->npcHouseId, context.mm8NpcTopic->npcHouseId);
        EXPECT_EQ(npc.dialogue_1_evt_id, 501u);
        EXPECT_EQ(npc.house, static_cast<HouseId>(1));
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], 0);
        game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
        game.tick(2);
        ASSERT_NE(pGUIWindow_BranchlessDialogue, nullptr);
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], 11);
        game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
        game.tick(2);
        EXPECT_EQ(pGUIWindow_BranchlessDialogue, nullptr);
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], 18);
        runEvent(first->context, first->step);
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], 18); // A copied ordinary context cannot replay a lease.
    });
}

GAME_TEST(MM8NpcTopicContext, ForgedCopiedTamperedAndReplayedPromptLeasesCannotAdvanceTheEvent) {
    withNpcContextFixture(game, [](int) { return promptContextProgram(); }, [&](NPCData &, const EvtContext &context, Actor *) {
        const bool paused = gameTimer->isPaused();
        const auto forged = makeEvtContinuation(context, 1); // No active validated dispatch here.
        EXPECT_THROW(GUIWindow_BranchlessDialogue(EVENT_PressAnyKey, forged), Exception);
        EXPECT_EQ(gameTimer->isPaused(), paused);
        EXPECT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
        chooseContextTopic(game);
        ASSERT_NE(pGUIWindow_BranchlessDialogue, nullptr);
        const auto continuation = pGUIWindow_BranchlessDialogue->continuation();
        ASSERT_TRUE(continuation);
        EXPECT_THROW(GUIWindow_BranchlessDialogue(EVENT_PressAnyKey, continuation), Exception); // Already claimed by the real prompt.
        auto owner = pGUIWindow_BranchlessDialogue->takeNpcContinuationOwner();
        ASSERT_NE(owner, nullptr);
        auto changedStep = *continuation;
        ++changedStep.step;
        EXPECT_FALSE(owner->consume(changedStep));
        EXPECT_FALSE(owner->consume(*continuation));
        releaseBranchlessDialogue();
        EXPECT_FALSE(owner->resume());
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], 0);
        EXPECT_THROW(GUIWindow_BranchlessDialogue(EVENT_PressAnyKey, continuation), Exception);
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], 0);
    });
    withNpcContextFixture(game, [](int) { return promptContextProgram(); }, [&](NPCData &, const EvtContext &, Actor *) {
        chooseContextTopic(game);
        ASSERT_NE(pGUIWindow_BranchlessDialogue, nullptr);
        const auto continuation = pGUIWindow_BranchlessDialogue->continuation();
        ASSERT_TRUE(continuation);
        auto owner = pGUIWindow_BranchlessDialogue->takeNpcContinuationOwner();
        ASSERT_NE(owner, nullptr);
        EXPECT_TRUE(owner->consume(*continuation));
        EXPECT_FALSE(owner->consume(*continuation));
        releaseBranchlessDialogue(); // The owner was transferred, so this close cannot resume it independently.
        EXPECT_TRUE(owner->resume());
        EXPECT_FALSE(owner->resume());
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], 71);
    });
}

GAME_TEST(MM8NpcTopicContext, PendingPromptRevalidatesExternalTopicHouseResourceAndSessionChanges) {
    for (int stale = 0; stale < 4; ++stale) {
        SCOPED_TRACE(stale);
        withNpcContextFixture(game, [](int) { return promptContextProgram(); }, [&](NPCData &npc, const EvtContext &, Actor *) {
            chooseContextTopic(game);
            ASSERT_NE(pGUIWindow_BranchlessDialogue, nullptr);
            if (stale == 0) npc.dialogue_1_evt_id = 501;
            if (stale == 1) npc.house = static_cast<HouseId>(std::to_underlying(npc.house) + 1);
            if (stale == 2) replaceContextProviderAtSameAddress();
            if (stale == 3) clearMM8SessionBacking();
            game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
            game.tick(2);
            EXPECT_EQ(pGUIWindow_BranchlessDialogue, nullptr);
            EXPECT_EQ(engine->_persistentVariables.mapVars[0], 0);
        });
    }
}

static std::string transitionContextProgram(std::string destination, bool placement) {
    std::string payload(27, '\0'); // Six32-bit coordinates/angles, native16 house, native8 exit picture.
    if (placement) {
        const std::array<int, 3> coordinates = {1234, 4321, 1000};
        for (int axis = 0; axis < 3; ++axis)
            for (int byte = 0; byte < 4; ++byte)
                payload[axis * 4 + byte] = static_cast<char>(coordinates[axis] >> (byte * 8));
    }
    payload[26] = 8; // Existing native outside icon, no house movie or authored reward data.
    payload += destination;
    payload += '\0';
    std::string record;
    for (int value : {static_cast<int>(payload.size()) + 4, 244, 1, 0, static_cast<int>(std::to_underlying(EVENT_MoveToMap))})
        record.push_back(static_cast<char>(value));
    record += payload;
    return record + contextEventRecord(500, 1, EVENT_Set, {0x7D, 0, 71, 0, 0, 0}) + contextEventRecord(500, 2, EVENT_Exit, {0});
}

GAME_TEST(MM8NpcTopicContext, EntryExitConsumesBeforeStalePlacementOrMapEffectsAndCancellationRetiresTheLease) {
    for (int path = 0; path < 3; ++path) {
        SCOPED_TRACE(path);
        withNpcContextFixture(game, [&](int) { return transitionContextProgram(path == 2 ? "out02.odm" : "0", path == 1); },
            [&](NPCData &npc, const EvtContext &, Actor *) {
                chooseContextTopic(game);
                ASSERT_NE(pDialogueWindow, nullptr);
                ASSERT_EQ(pDialogueWindow->eWindowType, WINDOW_INDOOR_ENTRY_EXIT);
                auto *window = static_cast<GUIWindow_IndoorEntryExit *>(pDialogueWindow.get());
                const auto continuation = window->continuation();
                const auto map = engine->_currentLoadedMapId;
                const auto position = pParty->pos;
                npc.dialogue_1_evt_id = 501;
                game.pressGuiButton("Transition_Yes");
                game.tick();
                EXPECT_EQ(engine->_currentLoadedMapId, map);
                EXPECT_EQ(pParty->pos, position);
                EXPECT_EQ(engine->_persistentVariables.mapVars[0], 0);
                ASSERT_NE(pDialogueWindow, nullptr);
                EXPECT_EQ(pDialogueWindow->eWindowType, WINDOW_INDOOR_ENTRY_EXIT);
                game.pressGuiButton("Transition_No");
                game.tick();
                EXPECT_THROW(GUIWindow_IndoorEntryExit(HOUSE_INVALID, 8, MapDestination(), "0", continuation), Exception);
                EXPECT_EQ(engine->_persistentVariables.mapVars[0], 0);
            });
    }
    withNpcContextFixture(game, [](int) { return transitionContextProgram("0", false); }, [&](NPCData &, const EvtContext &, Actor *) {
        chooseContextTopic(game);
        ASSERT_NE(pDialogueWindow, nullptr);
        ASSERT_EQ(pDialogueWindow->eWindowType, WINDOW_INDOOR_ENTRY_EXIT);
        const auto continuation = static_cast<GUIWindow_IndoorEntryExit *>(pDialogueWindow.get())->continuation();
        game.pressGuiButton("Transition_No");
        game.tick();
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], 0);
        EXPECT_THROW(GUIWindow_IndoorEntryExit(HOUSE_INVALID, 8, MapDestination(), "0", continuation), Exception);
    });
}

GAME_TEST(MM8NpcTopicContext, ValidEntryExitResumesOnlyWhenStayingPutAndDiscardsTheOldMapContinuation) {
    withNpcContextFixture(game, [](int) { return transitionContextProgram("0", false); }, [&](NPCData &, const EvtContext &, Actor *) {
        chooseContextTopic(game);
        ASSERT_NE(pDialogueWindow, nullptr);
        ASSERT_EQ(pDialogueWindow->eWindowType, WINDOW_INDOOR_ENTRY_EXIT);
        const auto continuation = static_cast<GUIWindow_IndoorEntryExit *>(pDialogueWindow.get())->continuation();
        game.pressGuiButton("Transition_Yes");
        game.tick(2);
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], 71);
        EXPECT_THROW(GUIWindow_IndoorEntryExit(HOUSE_INVALID, 8, MapDestination(), "0", continuation), Exception);
    });
    withNpcContextFixture(game, [](int) { return transitionContextProgram("out02.odm", false); }, [&](NPCData &, const EvtContext &, Actor *) {
        chooseContextTopic(game);
        ASSERT_NE(pDialogueWindow, nullptr);
        ASSERT_EQ(pDialogueWindow->eWindowType, WINDOW_INDOOR_ENTRY_EXIT);
        const auto continuation = static_cast<GUIWindow_IndoorEntryExit *>(pDialogueWindow.get())->continuation();
        game.pressGuiButton("Transition_Yes");
        game.tick();
        game.skipLoadingScreen();
        game.tick(2);
        EXPECT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out02.odm"));
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], 0); // Step1 belongs to the old map and must never resume here.
        EXPECT_THROW(GUIWindow_IndoorEntryExit(HOUSE_INVALID, 8, MapDestination(), "0", continuation), Exception);
    });
}

GAME_TEST(MM8NpcNamespace, DISABLED_CaptureNativeStreetAdmission) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *path = std::getenv("MM8_SYSTEMS_CAPTURE_PATH");
    ASSERT_TRUE(isOffscreenCapturePath(path));
    createTopicContextHero(game);
    Actor *actor = nativeTopicActor();
    ASSERT_NE(actor, nullptr);
    const int id = actor->npcId;
    ASSERT_EQ(getNPCData(id), &pNPCStats->pNPCData[id]);
    ASSERT_EQ(getNPCType(id), NPC_TYPE_QUEST);
    ASSERT_NO_FATAL_FAILURE(talkToContextActor(game, actor));
    ASSERT_EQ(speakingNpcId, id);
    game.tick(2);
    writeOffscreenCapture(path, drawOffscreenGameFrame(game, true));
    testing::Test::RecordProperty("initialized_games", 1);
}
