#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <cmath>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8FortuneTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtInterpreter.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/MM8/MM8RecruitCatalog.h"
#include "Engine/MM8/MM8RosterActions.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/NPC.h"
#include "Engine/Party.h"
#include "Engine/Snapshots/MM8BeaconResources.h"
#include "Engine/Snapshots/MM8SaveEnvelope.h"
#include "Engine/Spells/SpellEnums.h"
#include "Engine/Spells/Spells.h"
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

#include "Library/Image/Pcx.h"

#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"

// GF-E7 (turn-based hiring) and GF-E3 (Lloyd's Beacon images for roster records above ten) actual-input probes.
//
// Each case initializes one new game through ordinary creation. Observers are registered once per case. Every
// observed value carries the current row tag, so a row's evidence is sliced without dedup bleeding across rows.
// Declared prerequisites are labelled where they occur. They never establish hiring, turn mode or beacon input:
// those stay ordinary key, mouse, Inn, dialogue and spellbook input.

static int64_t gTurnHireBeaconRow = 0;

static std::vector<std::vector<int64_t>> turnHireBeaconRowSlice(const auto &tape, int64_t row) {
    std::vector<std::vector<int64_t>> result;
    for (const auto &value : tape)
        if (!value.empty() && value.front() == row)
            result.emplace_back(value.begin() + 1, value.end());
    return result;
}

static std::vector<std::string> turnHireBeaconRowStatuses(const auto &tape, int64_t row) {
    const std::string prefix = fmt::format("{}|", row);
    std::vector<std::string> result;
    for (const auto &value : tape)
        if (value.starts_with(prefix))
            result.push_back(value.substr(prefix.size()));
    return result;
}

static std::vector<int64_t> turnHireBeaconOrderNow() {
    std::vector<int64_t> result = {gTurnHireBeaconRow};
    for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
        result.push_back(static_cast<int64_t>(pParty->pCharacters.rosterIdAt(slot)));
    return result;
}

static std::vector<int64_t> turnHireBeaconTurnStateNow() {
    // Same native turn-engine fields as the existing Inn turn-input control, prefixed with the row tag.
    std::vector<int64_t> result = {gTurnHireBeaconRow, pParty->bTurnBasedModeOn, std::to_underlying(pTurnEngine->turn_stage),
        pTurnEngine->turns_count, pTurnEngine->turn_initiative, pTurnEngine->pending_actions,
        pTurnEngine->uActionPointsLeft, pTurnEngine->ai_turn_timer.ticks()};
    for (const auto &entry : pTurnEngine->pQueue)
        result.insert(result.end(), {std::to_underlying(entry.uPackedID.type()), entry.uPackedID.id(),
            entry.actor_initiative, entry.uActionLength.ticks(), std::to_underlying(entry.AI_action_type)});
    return result;
}

static std::string turnHireBeaconStatusNow() {
    return fmt::format("{}|{}", gTurnHireBeaconRow, engine->_statusBar->get());
}

static std::vector<int64_t> turnHireBeaconBankNow() {
    // Every present beacon on all retained records, keyed by retained roster index and beacon slot.
    std::vector<int64_t> result = {gTurnHireBeaconRow};
    for (size_t roster = 0; roster < pParty->pCharacters.rosterSize(); ++roster) {
        const auto &beacons = pParty->pCharacters.rosterAt(roster).vBeacons;
        for (size_t slot = 0; slot < beacons.size(); ++slot) {
            if (!beacons[slot])
                continue;
            result.insert(result.end(), {static_cast<int64_t>(roster), static_cast<int64_t>(slot),
                beacons[slot]->uBeaconTime.ticks(), static_cast<int64_t>(std::to_underlying(beacons[slot]->mapId)),
                static_cast<int64_t>(reinterpret_cast<intptr_t>(beacons[slot]->image.get()))});
        }
    }
    return result;
}

static std::vector<int64_t> turnHireBeaconLastOfRow(const auto &tape, int64_t row) {
    // Last observed untagged value of a taped row. An untaped row returns a single -1 sentinel, which never matches.
    const auto rows = turnHireBeaconRowSlice(tape, row);
    return rows.empty() ? std::vector<int64_t>{-1} : rows.back();
}

static std::vector<int64_t> turnHireBeaconUntagged(std::vector<int64_t> value) {
    value.erase(value.begin());
    return value;
}

static void turnHireBeaconPressTopic(EngineController &game, DialogueId topic) {
    // Street and house recruitment buttons, the same visible options the existing recruitment controls press.
    ASSERT_NE(pDialogueWindow, nullptr);
    std::string buttonId;
    for (GUIButton *button : pDialogueWindow->vButtons)
        if ((button->msg == UIMSG_SelectNPCDialogueOption || button->msg == UIMSG_SelectHouseNPCDialogueOption) &&
            button->msg_param == std::to_underlying(topic))
            buttonId = button->id;
    ASSERT_FALSE(buttonId.empty()) << std::to_underlying(topic);
    game.pressGuiButton(buttonId);
    game.tick();
}

static void turnHireBeaconWaitForPartyAction(EngineController &game) {
    // Bounded ordinary frames until the native turn engine offers the party its action stage.
    for (int frame = 0; frame < 400 && (pTurnEngine->turn_stage != TE_ATTACK || !pParty->hasActiveCharacter()); ++frame)
        game.tick();
    ASSERT_EQ(pTurnEngine->turn_stage, TE_ATTACK);
    ASSERT_TRUE(pParty->hasActiveCharacter());
}

static void turnHireBeaconEnterTurnMode(EngineController &game) {
    game.goToGame();
    ASSERT_FALSE(pParty->bTurnBasedModeOn);
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN); // Ordinary turn-mode key, never pTurnEngine->Start().
    game.tick();
    ASSERT_TRUE(pParty->bTurnBasedModeOn);
    ASSERT_FALSE(pTurnEngine->pQueue.empty());
    ASSERT_NO_FATAL_FAILURE(turnHireBeaconWaitForPartyAction(game));
}

static void turnHireBeaconLeaveTurnMode(EngineController &game) {
    for (int attempt = 0; attempt < 4 && pParty->bTurnBasedModeOn; ++attempt) {
        game.goToGame();
        ASSERT_NO_FATAL_FAILURE(turnHireBeaconWaitForPartyAction(game));
        game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
        game.tick();
    }
    ASSERT_FALSE(pParty->bTurnBasedModeOn);
}

static bool turnHireBeaconHeroQueued() {
    return std::ranges::any_of(pTurnEngine->pQueue, [](const TurnBased_QueueElem &entry) {
        return entry.uPackedID.type() == OBJECT_Character && entry.uPackedID.id() == 0;
    });
}

static const mm8::RecruitCatalog &turnHireBeaconNativeRecruits() {
    static const mm8::RecruitCatalog catalog;
    return catalog;
}

static bool turnHireBeaconInnListed(int roster) {
    // Passive read of the same native Inn list-builder the Inn window consumes.
    const auto offers = mm8::availableInnRecruits(*pParty, turnHireBeaconNativeRecruits());
    return std::ranges::any_of(offers, [roster](const mm8::RecruitIdentity &identity) { return identity.nativeRosterIndex == roster; });
}

static int turnHireBeaconNativeRoster(int npc) {
    // Roster identity comes from the NPC's original first topic through the source recruit boundary.
    const auto identity = mm8::resolveNativeRecruitOffer(static_cast<int>(pNPCStats->pNPCData[npc].dialogue_1_evt_id));
    if (!identity || !identity->nativeRosterIndex)
        throw Exception("NPC {} has no native recruit offer on its first topic", npc);
    return *identity->nativeRosterIndex;
}

static int turnHireBeaconBindStreetRecruit(int npc) {
    // Declared surface fixture, identical to the existing street-recruit controls: the initial first map has no
    // actor linked to the recruit NPC, so a standing friendly actor carries that original NPC. Topic, roster
    // record, click and confirmation stay real.
    auto actor = std::ranges::find(pActors, npc, &Actor::npcId);
    if (actor == pActors.end()) {
        actor = std::ranges::find_if(pActors, [](const Actor &candidate) {
            return candidate.monsterInfo.hostilityType == HOSTILITY_FRIENDLY && candidate.aiState == Standing;
        });
        if (actor == pActors.end())
            throw Exception("No standing friendly actor can carry the declared recruit surface");
        actor->npcId = npc;
    }
    for (Actor &other : pActors)
        if (other.id != actor->id)
            other.aiState = Removed; // Declared combat isolation, as in the common-entry street surface.
    actor->aiState = Standing;
    actor->monsterInfo.movementType = MONSTER_MOVEMENT_TYPE_STATIONARY; // Turn-mode monster phases would walk it out of view.
    return actor->id;
}

static void turnHireBeaconClickHouseDoor(EngineController &game, HouseId house) {
    // Ordinary door click from the declared standing point, then the ordinary interaction key as a second route.
    const auto correct = [house] {
        return current_screen_type == SCREEN_HOUSE && window_SpeakInHouse && window_SpeakInHouse->houseId() == house;
    };
    for (size_t face = 0; face < pOutdoor->faces.size() && !correct(); ++face) {
        const auto &surface = pOutdoor->faces[face];
        if (!surface.Clickable() || !engine->_localEventMap.isInteractive(surface.eventId) ||
            !std::ranges::any_of(engine->_localEventMap.function(surface.eventId), [house](const EvtInstruction &instruction) {
                return instruction.opcode == EVENT_SpeakInHouse && instruction.data.house_id == house;
            }))
            continue;
        try {
            game.pointMouseAtFace(face);
            game.pressAndReleaseButton(BUTTON_LEFT);
            game.tick();
        } catch (const Exception &) {
            continue;
        }
    }
    if (!correct()) {
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        game.tick();
    }
    ASSERT_TRUE(correct()) << "stage: turn-mode house door input did not open house " << std::to_underlying(house);
}

GAME_TEST(MM8TurnHireBeaconInput, ActualTurnModeRecruitConfirmationsEndTurnModeThenJoinTheParty) {
    // GF-E7 exact oracle: pinned FixTurnBasedHire runs after the common routine's turn-mode comparison.
    // It ends the turn engine with sound, clears the party turn flag, and forces the normal hire path.
    // Native1.0 common hire0x48DC48 returns-2 in turn mode; its street/house callers still register Inn availability.
    // Two actual Return-key entry / topic-confirmation rows share one New Game. This case tests successful native
    // street and house joins; full/duplicate/off/custom membership policies retain their separate controls.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ::testing::Test::RecordProperty("initialized_games", 1);
    // Existing declared clock prerequisite: the authored 10:00 greeting completes before turn rows can be interrupted.
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    gTurnHireBeaconRow = 0;
    const bool oldNoDamage = engine->config->debug.NoDamage.value();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoDamage.setValue(oldNoDamage));
    engine->config->debug.NoDamage.setValue(true); // Declared isolation: nearby hostile turns cannot kill the party.

    constexpr int streetNpc = 451;
    constexpr int houseNpc = 457;
    const int streetRoster = turnHireBeaconNativeRoster(streetNpc);
    const int houseRoster = turnHireBeaconNativeRoster(houseNpc);
    // Cross-check against the existing recruitment controls' independent expectations (quest bits 402 and 408).
    ASSERT_EQ(streetRoster, 2);
    ASSERT_EQ(houseRoster, 8);
    ASSERT_EQ(pParty->pCharacters.size(), 1u);
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(0), 0u);
    for (const auto [npc, roster] : {std::pair{streetNpc, streetRoster}, std::pair{houseNpc, houseRoster}}) {
        ASSERT_FALSE(pNPCStats->pNPCData[npc].Hired());
        ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(400 + roster)]);
        ASSERT_FALSE(pParty->pCharacters.activeIndexForRoster(roster));
        ASSERT_FALSE(turnHireBeaconInnListed(roster));
    }

    auto order = tapes.custom(&turnHireBeaconOrderNow);
    auto turns = tapes.custom(&turnHireBeaconTurnStateNow);
    auto statuses = tapes.custom(&turnHireBeaconStatusNow);

    // Shared row confirmation. The offer must already be open through ordinary input.
    const auto confirmRow = [&](int64_t row, std::string_view name, int npc, int roster) {
        SCOPED_TRACE(name);
        Character *const body = &pParty->pCharacters.rosterAt(roster);
        const int health = body->health;
        const std::string bodyName = body->name;
        ASSERT_TRUE(pParty->bTurnBasedModeOn);
        ASSERT_TRUE(turnHireBeaconHeroQueued());
        auto expectedOrder = turnHireBeaconUntagged(turnHireBeaconOrderNow());
        expectedOrder.push_back(roster);
        gTurnHireBeaconRow = row;
        test.startTaping();
        game.tick();
        turnHireBeaconPressTopic(game, DIALOGUE_MM8_RECRUIT_JOIN);
        game.tick();
        test.stopTaping();
        gTurnHireBeaconRow = 0;
        ASSERT_FALSE(::testing::Test::HasFatalFailure()) << "stage: turn-mode JOIN button was not displayed";

        const auto rowOrders = turnHireBeaconRowSlice(order, row);
        const auto rowTurns = turnHireBeaconRowSlice(turns, row);
        const auto rowStatuses = turnHireBeaconRowStatuses(statuses, row);
        ASSERT_FALSE(rowOrders.empty());
        ASSERT_FALSE(rowTurns.empty());

        // Invariants that hold for native, current and any corrected outcome.
        for (const auto &members : rowOrders) {
            ASSERT_FALSE(members.empty());
            EXPECT_EQ(members.front(), 0); // The first occupied record is never displaced.
            EXPECT_LE(members.size(), 5u);
            auto sorted = members;
            std::ranges::sort(sorted);
            EXPECT_EQ(std::ranges::adjacent_find(sorted), sorted.end()) << "duplicate retained record in the party";
        }
        // The hook ends TB before membership publication; preserving the old queue would contradict its intent.
        EXPECT_EQ(rowTurns.front().front(), 1); // Actual input-created entry was observed before the confirmation.
        EXPECT_EQ(rowTurns.back().front(), 0);
        EXPECT_FALSE(pParty->bTurnBasedModeOn);
        EXPECT_EQ(pTurnEngine->turn_stage, TE_NONE);
        EXPECT_TRUE(pTurnEngine->pQueue.empty());
        EXPECT_FALSE(gameTimer->isTurnBased());
        EXPECT_FALSE(turnHireBeaconHeroQueued());
        EXPECT_EQ(&pParty->pCharacters.rosterAt(roster), body);
        EXPECT_EQ(body->health, health);
        EXPECT_EQ(body->name, bodyName);

        // Observe the complete result before asserting the independently sourced corrected policy.
        const bool active = pParty->pCharacters.activeIndexForRoster(roster).has_value();
        const bool questBit = pParty->_questBits[static_cast<QuestBit>(400 + roster)];
        const bool hired = pNPCStats->pNPCData[npc].Hired();
        const bool innListed = turnHireBeaconInnListed(roster);
        const bool refusalShown = std::ranges::contains(rowStatuses, std::string(pNPCTopics[198 + 2 * roster].pText));
        const bool queueUnchanged = rowTurns.size() == 1;
        ::testing::Test::RecordProperty(fmt::format("{}_active", name), active ? 1 : 0);
        ::testing::Test::RecordProperty(fmt::format("{}_quest_bit", name), questBit ? 1 : 0);
        ::testing::Test::RecordProperty(fmt::format("{}_npc_hired", name), hired ? 1 : 0);
        ::testing::Test::RecordProperty(fmt::format("{}_inn_listed", name), innListed ? 1 : 0);
        ::testing::Test::RecordProperty(fmt::format("{}_refusal_status", name), refusalShown ? 1 : 0);
        ::testing::Test::RecordProperty(fmt::format("{}_turn_state_unchanged", name), queueUnchanged ? 1 : 0);

        // Exact corrected successful outcome. Registration is retained, while the active member is omitted from Inn offers.
        EXPECT_EQ(rowOrders.back(), expectedOrder);
        EXPECT_TRUE(active);
        EXPECT_TRUE(questBit);
        EXPECT_TRUE(hired);
        EXPECT_FALSE(innListed);
        EXPECT_FALSE(refusalShown);
    };

    // Row 1: street recruit. Declared surface fixture and placement, then ordinary turn key, click and topics.
    {
        const int actorId = turnHireBeaconBindStreetRecruit(streetNpc);
        game.teleportTo(engine->_currentLoadedMapId, pActors[actorId].pos - Vec3f(180, 0, 0), 0); // Declared placement.
        ASSERT_NO_FATAL_FAILURE(turnHireBeaconEnterTurnMode(game));
        ASSERT_NO_THROW(game.pointMouseAtActor(actorId)) << "stage: recruit actor not visible after turn-mode entry";
        game.pressAndReleaseButton(BUTTON_LEFT);
        for (int frame = 0; frame < 3 && current_screen_type != SCREEN_NPC_DIALOGUE; ++frame)
            game.tick();
        ASSERT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE) << "stage: turn-mode street talk";
        ASSERT_EQ(speakingNpcId, streetNpc);
        turnHireBeaconPressTopic(game, DIALOGUE_SCRIPTED_LINE_1);
        ASSERT_EQ(static_cast<GUIWindow_Dialogue *>(pDialogueWindow.get())->displayedDialogueType(), DIALOGUE_MM8_RECRUIT_OFFER);
        EXPECT_EQ(current_npc_text, pNPCTopics[197 + 2 * streetRoster].pText);
        ASSERT_NO_FATAL_FAILURE(confirmRow(1, "street", streetNpc, streetRoster));
        ASSERT_NO_FATAL_FAILURE(turnHireBeaconLeaveTurnMode(game));
        // Native red cleanup can leave TB by key; corrected confirmation has already ended it. Record final Inn visibility.
        ::testing::Test::RecordProperty("street_inn_listed_after_turn_mode",
            turnHireBeaconInnListed(streetRoster) && !pParty->pCharacters.activeIndexForRoster(streetRoster) ? 1 : 0);
    }
    const auto streetState = [&] {
        return std::array<bool, 4>{pParty->pCharacters.activeIndexForRoster(streetRoster).has_value(),
            static_cast<bool>(pParty->_questBits[static_cast<QuestBit>(400 + streetRoster)]),
            pNPCStats->pNPCData[streetNpc].Hired(), turnHireBeaconInnListed(streetRoster)};
    };
    const auto streetAfterRow1 = streetState();
    ASSERT_FALSE(pNPCStats->pNPCData[houseNpc].Hired()); // Row 1 left the house row's recruit untouched.
    ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(400 + houseRoster)]);

    // Row 2: house resident. Declared residence and standing point, both with precedent in the existing house
    // recruitment control; door, resident, topic and confirmation are ordinary input inside real turn mode.
    {
        pNPCStats->pNPCData[houseNpc].house = static_cast<HouseId>(42);
        game.teleportTo(engine->_currentLoadedMapId, Vec3f(5688, 9168, 736), 180); // Declared placement.
        ASSERT_NO_FATAL_FAILURE(turnHireBeaconEnterTurnMode(game));
        ASSERT_NO_FATAL_FAILURE(turnHireBeaconClickHouseDoor(game, static_cast<HouseId>(42)));
        const auto resident = std::ranges::find(houseNpcs, &pNPCStats->pNPCData[houseNpc], &HouseNpcDesc::npc);
        ASSERT_NE(resident, houseNpcs.end()) << "stage: declared resident absent from the house list";
        if (currentHouseNpc == -1) {
            game.pressGuiButton(fmt::format("House_Npc{}", resident - houseNpcs.begin()));
            game.tick();
        }
        ASSERT_GE(currentHouseNpc, 0);
        ASSERT_EQ(houseNpcs[currentHouseNpc].npc, &pNPCStats->pNPCData[houseNpc]);
        turnHireBeaconPressTopic(game, DIALOGUE_SCRIPTED_LINE_1);
        EXPECT_EQ(current_npc_text, pNPCTopics[197 + 2 * houseRoster].pText);
        ASSERT_NO_FATAL_FAILURE(confirmRow(2, "house", houseNpc, houseRoster));
        ::testing::Test::RecordProperty("house_resident_listed_after_confirmation",
            std::ranges::find(houseNpcs, &pNPCStats->pNPCData[houseNpc], &HouseNpcDesc::npc) != houseNpcs.end() ? 1 : 0);
        game.goToGame();
        ASSERT_NO_FATAL_FAILURE(turnHireBeaconLeaveTurnMode(game));
    }

    // Row isolation: the house row did not change the street row's recruit state.
    EXPECT_EQ(streetState(), streetAfterRow1);
}

static void turnHireBeaconSetBeacon(EngineController &game, size_t roster, int beaconSlot) {
    // Ordinary spellbook cast by the occupied retained record, then the Lloyd book's Set tab and slot buttons.
    const auto active = pParty->pCharacters.activeIndexForRoster(roster);
    ASSERT_TRUE(active);
    const Character &caster = pParty->pCharacters.rosterAt(roster);
    for (int frame = 0; frame < 1000 && caster.timeToRecovery; ++frame)
        game.tick();
    ASSERT_EQ(caster.timeToRecovery, 0_ticks);
    game.castSpell(static_cast<int>(*active), SPELL_WATER_LLOYDS_BEACON);
    game.tick(2);
    ASSERT_TRUE(pGUIWindow_CurrentMenu);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_LLOYDS_BEACON);
    game.pressGuiButton("LloydsBook_SetTab");
    game.tick();
    game.pressGuiButton(fmt::format("LloydsBook_Slot{}", beaconSlot));
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

static void turnHireBeaconExpectNativeKeys(std::string_view stage, std::span<const size_t> owners, int beaconSlot,
                                           std::span<const std::shared_ptr<GraphicsImage>> images) {
    // Passive observation through the production capture owner consumed by captureMM8FreshParty. It reads the
    // live retained records without mutation; it is not used to create, cast or publish anything.
    SCOPED_TRACE(stage);
    std::vector<MM8SaveEnvelopeFile> files;
    ASSERT_NO_THROW(files = captureMM8BeaconResources(pParty->pCharacters));
    ASSERT_EQ(files.size(), owners.size());
    std::vector<std::string> names;
    for (size_t i = 0; i < owners.size(); ++i) {
        // Independent expectation: zero-based retained roster index, two digits, then the beacon slot
        // (tracked source authority: mm8NativeBeaconImageName and the Native412EA7 unit note), never a party slot.
        const std::string expected = fmt::format("lloyd{:02}{}.pcx", owners[i], beaconSlot);
        names.push_back(expected);
        const auto file = std::ranges::find(files, expected, &MM8SaveEnvelopeFile::name);
        ASSERT_NE(file, files.end()) << expected;
        const auto &beacon = pParty->pCharacters.rosterAt(owners[i]).vBeacons[beaconSlot];
        ASSERT_TRUE(beacon);
        EXPECT_EQ(beacon->image, images[i]) << expected;
        const Blob encoded = pcx::encode(images[i]->rgba());
        EXPECT_EQ(file->bytes.str(), encoded.str()) << expected;
    }
    std::ranges::sort(names);
    EXPECT_EQ(std::ranges::adjacent_find(names), names.end());
}

static void createTurnHireBeaconInput(EngineController &game, TestController &test, CommonTapeRecorder &tapes) {
    // GF-E3: "Lloyd's Beacon images weren't saved for roster indexes above 10". One new game, four rows:
    // Inn hire, spellbook beacon casts, Inn dismissal, Inn rehire. The high record 11 first occupies party slot 1
    // and the low record 1 slot 2, so a party-slot key for record 11 would equal record 1's correct native key
    // ("lloyd011.pcx"). After dismissal record 1 moves into slot 1 and record 11 is inactive; after rehire record
    // 11 occupies slot 2. Each row therefore discriminates retained-record keys from visual-slot keys.
    //
    // Stage: expected green under current source at the capture-owner layer. Ordinary save publication and reload
    // require an isolated native session profile (MM8SessionPersistence.cpp saveSession) and remain a parent gate.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ::testing::Test::RecordProperty("initialized_games", 1);
    // Existing declared clock prerequisite: the authored 10:00 greeting cannot open during recovery waits.
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    gTurnHireBeaconRow = 0;
    constexpr size_t high = 11;
    constexpr size_t low = 1;
    constexpr int beaconSlot = 1;
    constexpr std::array<size_t, 2> casters = {high, low};

    // Declared eligibility: native Inn availability is quest bit 400+roster (availableInnRecruits). Other recruit
    // bits are cleared so the two offers are visible without scrolling; precedent: MM8MembershipTransactions.
    for (int roster = 1; roster < 50; ++roster)
        pParty->_questBits.reset(static_cast<QuestBit>(400 + roster));
    for (size_t roster : casters) {
        pParty->_questBits.set(static_cast<QuestBit>(400 + roster));
        // Declared class/skill/spell/mana prerequisites, not acquisition; same precedent as the roster-49 caster.
        Character &body = pParty->pCharacters.rosterAt(roster);
        body.classType = CLASS_MM8_LICH;
        body.mm8ClassForm.reset();
        body.setSkillValue(SKILL_WATER, CombinedSkillValue(10, MASTERY_GRANDMASTER));
        body.setSpellKnown(SPELL_WATER_LLOYDS_BEACON);
        body.conditions.resetAll();
        body.timeToRecovery = 0_ticks;
        body.mana = 1000;
    }
    const std::string highName = pParty->pCharacters.rosterAt(high).name;
    const std::string lowName = pParty->pCharacters.rosterAt(low).name;
    ASSERT_NE(highName, lowName);
    Character *const highBody = &pParty->pCharacters.rosterAt(high);
    Character *const lowBody = &pParty->pCharacters.rosterAt(low);
    ASSERT_NE(highBody, lowBody);
    const auto highBinding = pParty->pCharacters.mm8BindingForRoster(high);
    ASSERT_EQ(highBinding.rosterIndex, high);
    ASSERT_FALSE(highBinding.instanceId.empty());
    ASSERT_EQ(turnHireBeaconUntagged(turnHireBeaconBankNow()), std::vector<int64_t>{});
    ASSERT_TRUE(captureMM8BeaconResources(pParty->pCharacters).empty());

    auto order = tapes.custom(&turnHireBeaconOrderNow);
    auto bank = tapes.custom(&turnHireBeaconBankNow);

    // Row 1: ordinary Inn hire of record 11, then record 1. Declared door placement, actual door/Inn input.
    ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(185)));
    ASSERT_NE(dynamic_cast<GUIWindow_MM8AdventurersInn *>(window_SpeakInHouse.get()), nullptr);
    gTurnHireBeaconRow = 1;
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(pack_test::selectRetained(game, highName));
    game.pressGuiButton("MM8Inn_Hire");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(pack_test::selectRetained(game, lowName));
    game.pressGuiButton("MM8Inn_Hire");
    game.tick();
    test.stopTaping();
    EXPECT_EQ(turnHireBeaconLastOfRow(order, 1), (std::vector<int64_t>{0, static_cast<int64_t>(high), static_cast<int64_t>(low)}));
    ASSERT_EQ(pParty->pCharacters.activeIndexForRoster(high), std::optional<size_t>(1));
    ASSERT_EQ(pParty->pCharacters.activeIndexForRoster(low), std::optional<size_t>(2));
    EXPECT_EQ(&pParty->pCharacters[1], highBody);
    EXPECT_EQ(turnHireBeaconRowSlice(bank, 1), std::vector<std::vector<int64_t>>(1)); // One empty bank, no beacons.

    // Row 2: ordinary spellbook casts. A declared view change separates the two previews.
    game.goToGame();
    gTurnHireBeaconRow = 2;
    test.startTaping();
    game.tick();
    const int highManaBefore = highBody->mana;
    const int lowManaBefore = lowBody->mana;
    ASSERT_NO_FATAL_FAILURE(turnHireBeaconSetBeacon(game, high, beaconSlot));
    EXPECT_LT(highBody->mana, highManaBefore) << "cost must be charged to the retained caster record";
    EXPECT_GE(lowBody->mana, lowManaBefore) << "cost must not be charged to another record";
    ::testing::Test::RecordProperty("high_cast_mana_cost", highManaBefore - highBody->mana);
    const int lowManaBeforeCast = lowBody->mana;
    const int highManaAfterCast = highBody->mana;
    game.teleportTo(engine->_currentLoadedMapId, pParty->pos, pParty->_viewYaw * 90 / 512 + 180, 0); // Declared view change.
    ASSERT_NO_FATAL_FAILURE(turnHireBeaconSetBeacon(game, low, beaconSlot));
    EXPECT_LT(lowBody->mana, lowManaBeforeCast);
    EXPECT_GE(highBody->mana, highManaAfterCast);
    test.stopTaping();
    ASSERT_TRUE(highBody->vBeacons[beaconSlot]);
    ASSERT_TRUE(lowBody->vBeacons[beaconSlot]);
    const std::array<std::shared_ptr<GraphicsImage>, 2> images = {highBody->vBeacons[beaconSlot]->image, lowBody->vBeacons[beaconSlot]->image};
    ASSERT_TRUE(images[0]);
    ASSERT_TRUE(images[1]);
    EXPECT_NE(images[0], images[1]);
    const bool pixelsDistinct = pcx::encode(images[0]->rgba()).str() != pcx::encode(images[1]->rgba()).str();
    ::testing::Test::RecordProperty("preview_pixels_distinct", pixelsDistinct ? 1 : 0);
    EXPECT_TRUE(pixelsDistinct) << "fixture discriminability: identical previews cannot prove pixel ownership";
    const auto castBank = turnHireBeaconUntagged(turnHireBeaconBankNow());
    EXPECT_EQ(castBank.size(), 10u) << "exactly two beacons, five fields each";
    ASSERT_NO_FATAL_FAILURE(turnHireBeaconExpectNativeKeys("active slots 1/2", casters, beaconSlot, images));

    // Row 3: ordinary Inn dismissal of record 11 (portrait selection plus the two-press confirmation).
    ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(185)));
    gTurnHireBeaconRow = 3;
    test.startTaping();
    game.tick();
    game.pressGuiButton(fmt::format("Game_Character{}", *pParty->pCharacters.activeIndexForRoster(high) + 1));
    game.tick();
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
    test.stopTaping();
    EXPECT_EQ(turnHireBeaconLastOfRow(order, 3), (std::vector<int64_t>{0, static_cast<int64_t>(low)}));
    ASSERT_FALSE(pParty->pCharacters.activeIndexForRoster(high));
    EXPECT_EQ(&pParty->pCharacters[1], lowBody); // Record 1 now occupies the slot record 11 used to occupy.
    EXPECT_EQ(turnHireBeaconRowSlice(bank, 3), std::vector<std::vector<int64_t>>(1, castBank));
    ASSERT_NO_FATAL_FAILURE(turnHireBeaconExpectNativeKeys("record 11 inactive", casters, beaconSlot, images));

    // Row 4: ordinary Inn rehire of record 11, which now takes party slot 2.
    gTurnHireBeaconRow = 4;
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(pack_test::selectRetained(game, highName));
    game.pressGuiButton("MM8Inn_Hire");
    game.tick();
    test.stopTaping();
    gTurnHireBeaconRow = 0;
    EXPECT_EQ(turnHireBeaconLastOfRow(order, 4), (std::vector<int64_t>{0, static_cast<int64_t>(low), static_cast<int64_t>(high)}));
    ASSERT_EQ(pParty->pCharacters.activeIndexForRoster(high), std::optional<size_t>(2));
    EXPECT_EQ(&pParty->pCharacters[2], highBody);
    const auto &rehired = pParty->pCharacters.mm8BindingForRoster(high);
    EXPECT_EQ(rehired.instanceId, highBinding.instanceId);
    EXPECT_EQ(rehired.definitionId, highBinding.definitionId);
    EXPECT_EQ(rehired.definitionVersion, highBinding.definitionVersion);
    EXPECT_EQ(rehired.rosterIndex, high);
    EXPECT_EQ(turnHireBeaconRowSlice(bank, 4), std::vector<std::vector<int64_t>>(1, castBank));
    ASSERT_NO_FATAL_FAILURE(turnHireBeaconExpectNativeKeys("record 11 in slot 2", casters, beaconSlot, images));
    game.goToGame();
}

// Exact disposable-profile phases run through the guarded hidden OpenGL path. NullRenderer intentionally supplies
// constant black screenshots, so it cannot distinguish swapped image owners. No synthetic beacon is installed.
static void turnHireBeaconCheckFileImages(const MM8StagedSession &saved, const Party &live) {
    constexpr std::array<size_t, 2> owners = {11, 1};
    std::array<std::string, 2> encoded;
    size_t named = 0;
    for (const auto &entry : saved.originalPacket().entries())
        if (entry.name.starts_with("lloyd"))
            ++named;
    EXPECT_EQ(named, owners.size());
    for (size_t i = 0; i < owners.size(); ++i) {
        const auto roster = owners[i];
        const auto &beacon = live.pCharacters.rosterAt(roster).vBeacons[1];
        const auto &retained = saved.party().pCharacters.rosterAt(roster).vBeacons[1];
        ASSERT_TRUE(beacon);
        ASSERT_TRUE(retained);
        ASSERT_TRUE(beacon->image);
        ASSERT_TRUE(retained->image);
        const std::string name = fmt::format("lloyd{:02}1.pcx", roster); // Independent native name; not the formatter under test.
        encoded[i] = std::string(saved.originalPacket().read(name).str());
        EXPECT_EQ(encoded[i], pcx::encode(beacon->image->rgba()).str()) << name;
        EXPECT_EQ(encoded[i], pcx::encode(retained->image->rgba()).str()) << name;
        EXPECT_EQ(Vec3f(std::round(beacon->_partyPos.x), std::round(beacon->_partyPos.y), std::round(beacon->_partyPos.z)), retained->_partyPos);
        EXPECT_EQ(beacon->_partyViewYaw, retained->_partyViewYaw);
        EXPECT_EQ(beacon->_partyViewPitch, retained->_partyViewPitch);
        EXPECT_EQ(beacon->mapId, retained->mapId);
        EXPECT_EQ(beacon->uBeaconTime, retained->uBeaconTime);
    }
    EXPECT_NE(encoded[0], encoded[1]); // Actual rendered previews differ; a swapped or shared file cannot satisfy both.
}

static void dismissHighBeaconOwner(EngineController &game) {
    const auto slot = pParty->pCharacters.activeIndexForRoster(11);
    ASSERT_TRUE(slot);
    ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(185)));
    game.pressGuiButton(fmt::format("Game_Character{}", *slot + 1));
    game.tick();
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
    ASSERT_FALSE(pParty->pCharacters.activeIndexForRoster(11));
    game.goToGame();
}

GAME_TEST(MM8BeaconImagesProfile, DISABLED_WriteProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    ASSERT_NO_FATAL_FAILURE(createTurnHireBeaconInput(game, test, tapes));
    ASSERT_NO_FATAL_FAILURE(dismissHighBeaconOwner(game));
    ASSERT_EQ(pParty->pCharacters.size(), 2);
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(1), 1u);
    ASSERT_TRUE(pParty->pCharacters.rosterAt(11).vBeacons[1]);
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true)); // Actual Save menu writes the inactive record11 preview.
    const auto saved = fortune_test::saved("save000.mm8");
    ASSERT_FALSE(saved->party().pCharacters.activeIndexForRoster(11));
    ASSERT_NO_FATAL_FAILURE(turnHireBeaconCheckFileImages(*saved, *pParty));
    testing::Test::RecordProperty("input_created_distinct_preview_owners", 2);
    testing::Test::RecordProperty("ordinary_manual_save_high_roster_inactive", 11);
}

GAME_TEST(MM8BeaconImagesProfile, DISABLED_ContinueProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const auto incoming = fortune_test::saved("save000.mm8");
    const std::string manualBytes(ufs->read("saves/save000.mm8").str());
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "save000.mm8", *incoming)); // Fresh process, ordinary Load menu.
    ASSERT_FALSE(pParty->pCharacters.activeIndexForRoster(11));
    ASSERT_NO_FATAL_FAILURE(turnHireBeaconCheckFileImages(*incoming, *pParty));
    const std::string name = pParty->pCharacters.rosterAt(11).name;
    ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(185)));
    ASSERT_NO_FATAL_FAILURE(pack_test::selectRetained(game, name));
    game.pressGuiButton("MM8Inn_Hire");
    game.tick();
    ASSERT_EQ(pParty->pCharacters.activeIndexForRoster(11), std::optional<size_t>(2));
    game.goToGame();
    const auto &caster = pParty->pCharacters.rosterAt(11);
    for (int frame = 0; frame < 1000 && caster.timeToRecovery; ++frame)
        game.tick(); // Ordinary readiness after rehire; retained recovery was intentionally saved, not reset.
    ASSERT_EQ(caster.timeToRecovery, 0_ticks);
    const auto destination = *pParty->pCharacters.rosterAt(11).vBeacons[1];
    const int mana = pParty->pCharacters.rosterAt(11).mana;
    const int cost = pSpellDatas[SPELL_WATER_LLOYDS_BEACON].mana_per_skill[MASTERY_GRANDMASTER];
    game.castSpell(2, SPELL_WATER_LLOYDS_BEACON);
    game.tick(2);
    ASSERT_TRUE(pGUIWindow_CurrentMenu);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_LLOYDS_BEACON);
    game.pressGuiButton("LloydsBook_RecallTab");
    game.tick();
    if (const char *path = std::getenv("MM8_BEACON_IMAGES_CAPTURE_PATH")) {
        ASSERT_TRUE(isOffscreenCapturePath(path));
        writeOffscreenCapture(path, drawOffscreenGameFrame(game, true));
    }
    game.pressGuiButton("LloydsBook_Slot1");
    game.tick(2);
    EXPECT_EQ(engine->_currentLoadedMapId, destination.mapId);
    EXPECT_EQ(pParty->pos.xy(), destination._partyPos.xy());
    EXPECT_EQ(pParty->_viewYaw, destination._partyViewYaw);
    EXPECT_EQ(pParty->pCharacters.rosterAt(11).mana, mana - cost);
    ASSERT_NO_FATAL_FAILURE(turnHireBeaconCheckFileImages(*incoming, *pParty));
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(pGUIWindow_CurrentMenu, nullptr);
    ASSERT_NO_FATAL_FAILURE(fortune_test::quicksave(game));
    const auto saved = fortune_test::saved("quicksave0.mm8");
    ASSERT_EQ(saved->party().pCharacters.activeIndexForRoster(11), std::optional<size_t>(2));
    ASSERT_NO_FATAL_FAILURE(turnHireBeaconCheckFileImages(*saved, *pParty));
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), manualBytes);
    testing::Test::RecordProperty("fresh_load_retained_preview_and_actual_recall", 11);
}

GAME_TEST(MM8BeaconImagesProfile, DISABLED_VerifyRetainedProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    for (std::string_view name : {"save000.mm8", "quicksave0.mm8"}) {
        const auto saved = fortune_test::saved(name);
        const std::string bytes(ufs->read("saves/" + std::string(name)).str());
        ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, name, *saved));
        ASSERT_NO_FATAL_FAILURE(turnHireBeaconCheckFileImages(*saved, *pParty));
        game.tick(4);
        EXPECT_EQ(ufs->read("saves/" + std::string(name)).str(), bytes);
    }
    testing::Test::RecordProperty("fresh_process_file_variants", 2);
}
