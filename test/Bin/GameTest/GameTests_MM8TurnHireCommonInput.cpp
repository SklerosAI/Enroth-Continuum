#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8GrayFaceOwnerTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Engine/Engine.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Evt/Processor.h"
#include "Engine/MM8/MM8RecruitCatalog.h"
#include "Engine/MM8/MM8RosterActions.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/NPC.h"
#include "Engine/Party.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/Timer.h"
#include "Engine/TurnEngine/TurnEngine.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/Houses/MM8AdventurersInn.h"
#include "GUI/UI/UIDialogue.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UIStatusBar.h"

#include "Library/Config/AnyConfigEntry.h"
#include "Utility/ScopeGuard.h"

// GF-E7 source-only complements. Independent oracle: pinned FixTurnBasedHire ends TB at the common native
// entry before full/duplicate decisions. Decline bypasses that entry and retains native Inn registration.
// Original mode is preserved in the three existing control bodies by a separate explicit-off wrapper patch.
// These three matrices initialize once each and use actual combat key, Inn/actor/topic/face input. Occupancy,
// quest eligibility, body readiness and mod-EVT placement are declared fixtures, not natural acquisition.

namespace native_hire_input {
namespace owner = mm8_owner_test;
constexpr size_t recruit = 2;
constexpr int recruitNpc = 451;
constexpr QuestBit receipt = static_cast<QuestBit>(402);
constexpr std::array<size_t, 1> solo = {0};
constexpr std::array<size_t, 2> duplicate = {0, recruit};
constexpr std::array<size_t, 5> full = {0, 7, 12, 28, 49};

class DefaultCorrection {
 public:
    DefaultCorrection() : _entry(engine->config->gameplay.entry("fix_mm8_turn_based_hiring")), _old(_entry ? _entry->string() : "") {
        if (_entry)
            _entry->setString("true");
    }
    ~DefaultCorrection() {
        if (_entry)
            _entry->setString(_old);
    }
 private:
    AnyConfigEntry *_entry;
    std::string _old;
};

std::vector<size_t> order() {
    std::vector<size_t> result;
    for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
        result.push_back(pParty->pCharacters.rosterIdAt(slot));
    return result;
}

bool innListed() {
    static const mm8::RecruitCatalog catalog;
    const auto offers = mm8::availableInnRecruits(*pParty, catalog);
    return std::ranges::any_of(offers, [](const mm8::RecruitIdentity &identity) { return identity.nativeRosterIndex == recruit; });
}

std::vector<int64_t> mode() {
    // Observe active mode/phase and queue ownership; do not demand unchanged initiative after ordinary frames.
    std::vector<int64_t> result = {pParty->bTurnBasedModeOn, std::to_underlying(pTurnEngine->turn_stage),
        gameTimer->isTurnBased(), static_cast<int64_t>(pTurnEngine->pQueue.size())};
    for (const auto &entry : pTurnEngine->pQueue)
        result.insert(result.end(), {std::to_underlying(entry.uPackedID.type()), entry.uPackedID.id()});
    return result;
}

void waitPartyTurn(EngineController &game) {
    for (int frame = 0; frame < 400 && (pTurnEngine->turn_stage != TE_ATTACK || !pParty->hasActiveCharacter()); ++frame)
        game.tick();
    ASSERT_EQ(pTurnEngine->turn_stage, TE_ATTACK);
    ASSERT_TRUE(pParty->hasActiveCharacter());
}

void cleanPreviousRow(EngineController &game) {
    // Cleanup only, including after old-source expected red. A manual exit never counts as corrected hire behavior.
    game.goToGame();
    if (pParty->bTurnBasedModeOn) {
        ASSERT_NO_FATAL_FAILURE(waitPartyTurn(game));
        game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
        game.tick();
    }
    ASSERT_FALSE(pParty->bTurnBasedModeOn);
    ASSERT_TRUE(pTurnEngine->pQueue.empty());
}

void fixture(EngineController &game, std::span<const size_t> members, bool eligible) {
    ASSERT_NO_FATAL_FAILURE(cleanPreviousRow(game));
    pack_test::setOrder(members, 0); // Declared occupied native identities, never credited as earned recruitment.
    pParty->playerAlreadyPicked.fill(false);
    pParty->pTurnBasedCharacterRecoveryTimes.fill(0_ticks);
    for (auto &body : pParty->pCharacters.roster()) {
        body.conditions.resetAll();
        body.timeToRecovery = 0_ticks;
    }
    for (auto &member : pParty->pCharacters)
        member.health = member.GetMaxHealth();
    pParty->pCharacters.rosterAt(recruit).health = 7; // Nondefault retained-body canary survives every attempted hire.
    for (int roster = 1; roster < 50; ++roster)
        pParty->_questBits.reset(static_cast<QuestBit>(400 + roster));
    if (eligible)
        pParty->_questBits.set(receipt); // Native Inn's declared offer prerequisite, not an earned receipt.
    pNPCStats->pNPCData[recruitNpc].flags &= ~NPC_HIRED; // Street rows explicitly reset the untouched offer fixture.
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
}

void enter(EngineController &game) {
    game.goToGame();
    ASSERT_FALSE(pParty->bTurnBasedModeOn);
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN); // Actual default Combat binding, never Start() or a forced flag.
    game.tick();
    ASSERT_TRUE(pParty->bTurnBasedModeOn);
    ASSERT_NO_FATAL_FAILURE(waitPartyTurn(game));
    ASSERT_FALSE(pTurnEngine->pQueue.empty());
}

void expectEnded() {
    EXPECT_FALSE(pParty->bTurnBasedModeOn);
    EXPECT_EQ(pTurnEngine->turn_stage, TE_NONE);
    EXPECT_TRUE(pTurnEngine->pQueue.empty());
    EXPECT_FALSE(gameTimer->isTurnBased());
}

void pressTopic(EngineController &game, DialogueId topic) {
    ASSERT_NE(pDialogueWindow, nullptr);
    const auto button = std::ranges::find_if(pDialogueWindow->vButtons, [topic](const GUIButton *button) {
        return (button->msg == UIMSG_SelectNPCDialogueOption || button->msg == UIMSG_SelectHouseNPCDialogueOption) &&
            button->msg_param == std::to_underlying(topic);
    });
    ASSERT_NE(button, pDialogueWindow->vButtons.end());
    const std::string id = (*button)->id;
    game.pressGuiButton(id);
    game.tick();
}

int streetSurface() {
    auto actor = std::ranges::find(pActors, recruitNpc, &Actor::npcId);
    if (actor == pActors.end()) {
        actor = std::ranges::find_if(pActors, [](const Actor &candidate) {
            return candidate.monsterInfo.hostilityType == HOSTILITY_FRIENDLY && candidate.aiState == Standing;
        });
        if (actor == pActors.end())
            throw Exception("No native standing friendly actor for the declared street-recruit surface");
        actor->npcId = recruitNpc;
    }
    for (Actor &other : pActors)
        if (other.id != actor->id)
            other.aiState = Removed; // Declared combat isolation; keep the real recruit actor surface.
    actor->aiState = Standing;
    actor->monsterInfo.movementType = MONSTER_MOVEMENT_TYPE_STATIONARY; // Turn-mode monster phases would walk it out of view.
    return actor->id;
}
} // namespace native_hire_input

GAME_TEST(MM8TurnHireCommonInput, StreetDialogueUsesThePlaceholderForAnEmptyNativePortrait) {
    // A street NPC with Pic 1 requested a portrait absent from MM8's archives.
    auto &portraitFallback = engine->config->gameplay.FixMM8MissingPortraitFallbacks;
    const bool initial = portraitFallback.value();
    ScopeGuard restoreFix([&] { portraitFallback.setValue(initial); });
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        portraitFallback.setValue(fixed);
        namespace h = native_hire_input;
        ASSERT_NO_FATAL_FAILURE(h::owner::create(game));
        const int actor = h::streetSurface();
        ASSERT_EQ(pNPCStats->pNPCData[h::recruitNpc].portraitId, 1);
        game.teleportTo(engine->_currentLoadedMapId, pActors[actor].pos - Vec3f(180, 0, 0), 0);
        auto screens = tapes.screen();
        auto textures = tapes.hudTextures();
        auto speaker = tapes.custom([] { return current_screen_type == SCREEN_NPC_DIALOGUE ? speakingNpcId : -1; });
        test.startTaping();
        game.tick();
        game.pointMouseAtActor(actor);
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick();
        EXPECT_EQ(screens, tape(SCREEN_GAME, SCREEN_NPC_DIALOGUE));
        EXPECT_EQ(speaker, tape(-1, h::recruitNpc));
        EXPECT_CONTAINS(textures.flatten(), fixed ? "pending" : "npc0001");
        EXPECT_FALSE(textures.flatten().contains(fixed ? "npc0001" : "pending"));
        test.stopTaping();
    }
}

GAME_TEST(MM8TurnHireCommonInput, NativeInnActualHireEndsTurnModeBeforeJoiningOrFullRefusal) {
    // An Inn hire in turn-based mode should end combat before the roster changes.
    namespace h = native_hire_input;
    auto &fix = engine->config->gameplay.FixMM8TurnBasedHiring;
    const bool initial = fix.value();
    ScopeGuard restore([&] { fix.setValue(initial); });
    ASSERT_NO_FATAL_FAILURE(h::owner::create(game));
    ASSERT_NO_FATAL_FAILURE(h::owner::quiesceOriginalActors(game));
    engine->config->debug.NoDamage.setValue(true);
    auto orders = tapes.custom(&h::order);
    auto modes = tapes.custom(&h::mode);
    auto eligibility = tapes.custom([] { return pParty->_questBits.test(h::receipt); });
    int rows = 0;
    for (const auto &[fixed, capacity] : {std::pair(true, true), std::pair(false, true), std::pair(true, false)}) {
        SCOPED_TRACE(fmt::format("fixed={} capacity={}", fixed, capacity));
        fix.setValue(fixed);
        const std::span<const size_t> members = capacity ? std::span<const size_t>(h::solo) : std::span<const size_t>(h::full);
        ASSERT_NO_FATAL_FAILURE(h::fixture(game, members, true));
        Character *const body = &pParty->pCharacters.rosterAt(h::recruit);
        const std::string name = body->name;
        const int gold = pParty->GetGold();
        ASSERT_TRUE(h::innListed());
        ASSERT_NO_FATAL_FAILURE(h::enter(game));
        ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(185)));
        ASSERT_NE(dynamic_cast<GUIWindow_MM8AdventurersInn *>(window_SpeakInHouse.get()), nullptr);
        ASSERT_TRUE(pParty->bTurnBasedModeOn); // The door did not supply the desired EndTB result.
        ASSERT_NO_FATAL_FAILURE(pack_test::selectRetained(game, name));
        ASSERT_TRUE(std::ranges::any_of(window_SpeakInHouse->vButtons, [](const GUIButton *button) { return button->id == "MM8Inn_Hire"; }));
        test.startTaping();
        game.tick();
        game.pressGuiButton("MM8Inn_Hire");
        game.tick();
        test.stopTaping();
        auto expected = std::vector<size_t>(members.begin(), members.end());
        const bool joined = fixed && capacity;
        if (joined)
            expected.push_back(h::recruit);
        EXPECT_EQ(orders.back(), expected);
        EXPECT_EQ(modes.back().front(), fixed ? 0 : 1);
        if (fixed)
            h::expectEnded();
        EXPECT_EQ(h::order(), expected);
        EXPECT_EQ(pParty->pCharacters.activeIndexForRoster(h::recruit).has_value(), joined);
        EXPECT_EQ(h::innListed(), !joined);
        EXPECT_TRUE(eligibility.back());
        EXPECT_FALSE(pNPCStats->pNPCData[h::recruitNpc].Hired()); // Inn common entry does not forge NPC-topic confirmation.
        EXPECT_EQ(&pParty->pCharacters.rosterAt(h::recruit), body);
        EXPECT_EQ(body->name, name);
        EXPECT_EQ(body->health, 7);
        EXPECT_EQ(pParty->GetGold(), gold);
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        ++rows;
    }
    ASSERT_NO_FATAL_FAILURE(h::cleanPreviousRow(game));
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_Inn_hire_attempts", rows);
}

GAME_TEST(MM8TurnHireCommonInput, NativePlayersEventFaceEndsTurnModeBeforeJoinFullAndDuplicateDecisions) {
    namespace h = native_hire_input;
    h::DefaultCorrection correction;
    ASSERT_NO_FATAL_FAILURE(h::owner::create(game));
    ASSERT_NO_FATAL_FAILURE(h::owner::quiesceOriginalActors(game));
    engine->config->debug.NoDamage.setValue(true);
    const auto oldMarker = engine->_persistentVariables.mapVars[74];
    MM_AT_SCOPE_EXIT(engine->_persistentVariables.mapVars[74] = oldMarker);
    auto orders = tapes.custom(&h::order);
    auto modes = tapes.custom(&h::mode);
    auto eligibility = tapes.custom([] { return pParty->_questBits.test(h::receipt); });
    int rows = 0;
    for (int outcome = 0; outcome < 3; ++outcome) { // join, full refusal, already-active duplicate.
        SCOPED_TRACE(outcome);
        const std::span<const size_t> members = outcome == 0 ? std::span<const size_t>(h::solo) :
            outcome == 1 ? std::span<const size_t>(h::full) : std::span<const size_t>(h::duplicate);
        ASSERT_NO_FATAL_FAILURE(h::fixture(game, members, false));
        const int gold = pParty->GetGold();
        Character *const body = &pParty->pCharacters.rosterAt(h::recruit);
        const std::string name = body->name;
        ASSERT_FALSE(pParty->_questBits[h::receipt]);
        ASSERT_NO_FATAL_FAILURE(h::enter(game));
        engine->_persistentVariables.mapVars[74] = 0;
        // Declared mod script on original face501, raw Players0x13E. The following map marker proves real dispatch
        // returned after the production Add consumer; no direct runEvent/executeInstruction/recruit helper is called.
        h::owner::LocalProgram program(game, h::owner::variable(501, 0, EVENT_Add, 0x13E, h::recruit) +
            h::owner::variable(501, 1, EVENT_Set, 0xC7, 30 + outcome) + h::owner::exit(501, 2));
        const uint64_t revision = mm8EventExecutionRevision();
        test.startTaping();
        game.tick();
        ASSERT_NO_FATAL_FAILURE(clickEventFace(game, 501));
        test.stopTaping();
        EXPECT_EQ(mm8EventExecutionRevision(), revision + 1);
        EXPECT_EQ(engine->_persistentVariables.mapVars[74], 30 + outcome);
        auto expected = std::vector<size_t>(members.begin(), members.end());
        if (outcome == 0)
            expected.push_back(h::recruit);
        EXPECT_EQ(orders.back(), expected);
        EXPECT_EQ(modes.back().front(), 0);
        h::expectEnded();
        EXPECT_EQ(h::order(), expected);
        EXPECT_TRUE(eligibility.back()); // Add's native registration survives join/full/duplicate outcomes.
        EXPECT_EQ(h::innListed(), outcome == 1);
        EXPECT_FALSE(pNPCStats->pNPCData[h::recruitNpc].Hired()); // Event registration is not an NPC-topic flag write.
        EXPECT_EQ(&pParty->pCharacters.rosterAt(h::recruit), body);
        EXPECT_EQ(body->name, name);
        EXPECT_EQ(body->health, 7);
        EXPECT_EQ(pParty->GetGold(), gold);
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        ++rows;
    }
    ASSERT_NO_FATAL_FAILURE(h::cleanPreviousRow(game));
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_Add_Players_face_attempts", rows);
}

GAME_TEST(MM8TurnHireCommonInput, NativeStreetDeclineKeepsTurnModeAndFullJoinEndsItWithoutLosingInnRegistration) {
    namespace h = native_hire_input;
    h::DefaultCorrection correction;
    ASSERT_NO_FATAL_FAILURE(h::owner::create(game));
    engine->config->debug.NoDamage.setValue(true);
    const int actor = h::streetSurface();
    auto orders = tapes.custom(&h::order);
    auto modes = tapes.custom(&h::mode);
    auto eligibility = tapes.custom([] { return pParty->_questBits.test(h::receipt); });
    auto hired = tapes.custom([] { return pNPCStats->pNPCData[h::recruitNpc].Hired(); });
    int rows = 0;
    for (bool decline : {true, false}) {
        SCOPED_TRACE(decline);
        const std::span<const size_t> members = decline ? std::span<const size_t>(h::solo) : std::span<const size_t>(h::full);
        ASSERT_NO_FATAL_FAILURE(h::fixture(game, members, false));
        const int gold = pParty->GetGold();
        Character *const body = &pParty->pCharacters.rosterAt(h::recruit);
        const std::string name = body->name;
        pActors[actor].aiState = Standing; // Reusable declared actor surface, not a second natural recruit spawn.
        game.teleportTo(engine->_currentLoadedMapId, pActors[actor].pos - Vec3f(180, 0, 0), 0);
        ASSERT_NO_FATAL_FAILURE(h::enter(game));
        game.pointMouseAtActor(actor);
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick();
        ASSERT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
        ASSERT_EQ(speakingNpcId, h::recruitNpc);
        ASSERT_NO_FATAL_FAILURE(h::pressTopic(game, DIALOGUE_SCRIPTED_LINE_1));
        ASSERT_TRUE(pParty->bTurnBasedModeOn); // Opening the offer must not supply the EndTB result.
        test.startTaping();
        game.tick();
        ASSERT_NO_FATAL_FAILURE(h::pressTopic(game, decline ? DIALOGUE_MM8_RECRUIT_DECLINE : DIALOGUE_MM8_RECRUIT_JOIN));
        game.tick();
        test.stopTaping();
        EXPECT_EQ(orders.back(), std::vector<size_t>(members.begin(), members.end()));
        EXPECT_TRUE(eligibility.back());
        EXPECT_TRUE(hired.back());
        EXPECT_TRUE(h::innListed()); // Both legitimate native outcomes preserve the inactive Inn offer.
        EXPECT_FALSE(pParty->pCharacters.activeIndexForRoster(h::recruit));
        EXPECT_EQ(modes.back().front(), decline ? 1 : 0);
        if (decline) {
            EXPECT_TRUE(pParty->bTurnBasedModeOn); // No common hire call, so the GrayFace hook does not run.
            EXPECT_TRUE(gameTimer->isTurnBased());
            EXPECT_FALSE(pTurnEngine->pQueue.empty());
            for (const auto &entry : pTurnEngine->pQueue)
                if (entry.uPackedID.type() == OBJECT_Character)
                    EXPECT_LT(entry.uPackedID.id(), pParty->pCharacters.size()); // Valid current queue, not a frozen-initiative assertion.
        } else {
            h::expectEnded();
            EXPECT_EQ(engine->_statusBar->get(), pNPCTopics[202].pText); // Native roster2 full refusal, not an absent transaction.
        }
        EXPECT_EQ(&pParty->pCharacters.rosterAt(h::recruit), body);
        EXPECT_EQ(body->name, name);
        EXPECT_EQ(body->health, 7);
        EXPECT_EQ(pParty->GetGold(), gold);
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        ++rows;
    }
    ASSERT_NO_FATAL_FAILURE(h::cleanPreviousRow(game));
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_street_decline_or_full_confirmations", rows);
}

GAME_TEST(MM8TurnHireCommonInput, DISABLED_CaptureTurnModeStreetJoin) {
    // Frames for review: the street recruit's offer while turn mode is on, then the party after JOIN.
    namespace h = native_hire_input;
    ASSERT_FALSE(window->isVisible());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *path = std::getenv("MM8_SYSTEMS_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));
    const std::string base = std::string(path).substr(0, std::string_view(path).size() - 4);
    const std::string offerPath = base + "-offer.png";
    const std::string joinedPath = base + "-joined.png";
    ASSERT_NO_FATAL_FAILURE(h::owner::create(game));
    const int actor = h::streetSurface();
    ASSERT_NO_FATAL_FAILURE(h::fixture(game, h::solo, false));
    game.teleportTo(engine->_currentLoadedMapId, pActors[actor].pos - Vec3f(180, 0, 0), 0);
    ASSERT_NO_FATAL_FAILURE(h::enter(game));
    game.pointMouseAtActor(actor);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
    ASSERT_NO_FATAL_FAILURE(h::pressTopic(game, DIALOGUE_SCRIPTED_LINE_1));
    ASSERT_TRUE(pParty->bTurnBasedModeOn);
    writeOffscreenCapture(offerPath.c_str(), drawOffscreenGameFrame(game, true));
    ASSERT_NO_FATAL_FAILURE(h::pressTopic(game, DIALOGUE_MM8_RECRUIT_JOIN));
    game.tick();
    game.goToGame();
    ASSERT_FALSE(pParty->bTurnBasedModeOn);
    ASSERT_TRUE(pParty->pCharacters.activeIndexForRoster(h::recruit));
    writeOffscreenCapture(joinedPath.c_str(), drawOffscreenGameFrame(game));
}
