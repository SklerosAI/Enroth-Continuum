#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <string_view>

#include "Testing/Game/GameTest.h"

#include "MM8ClassPackTestHelpers.h"
#include "MM8DungeonFaceTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8LatchTestHelpers.h"
#include "MM8SeerTestHelpers.h"

#include "Application/GameConfig.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/QuestTable.h"
#include "GUI/UI/ItemGrid.h"
#include "Utility/ScopeGuard.h"
#include "Utility/ScopedRollback.h"

static constexpr ItemId fireHeart = static_cast<ItemId>(606);
static constexpr QuestBit fireLostBit = static_cast<QuestBit>(205);
static constexpr QuestBit rescueQuest = static_cast<QuestBit>(30);

static void startCampaignQuestHero(EngineController &game) {
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
}

static void expectCampaignJournal(EngineController &game, const TestMultiTape<std::string> &drawn, QuestBit bit, bool listed) {
    ASSERT_FALSE(pQuestTable[bit].empty());
    game.pressAndReleaseKey(PlatformKey::KEY_Q);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_BOOKS);
    EXPECT_EQ(drawn.back().contains(pQuestTable[bit]), listed);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
}

static void enterLairForRescue(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(startCampaignQuestHero(game));
    game.teleportTo(pMapTable->GetMapInfo("d24.blv"), Vec3f(1, -100, -85), 271); // The arrival from out08:501.
    clickEvent(game, 203);
    ASSERT_NO_FATAL_FAILURE(journey_test::resident(game, 70));
    ASSERT_NO_FATAL_FAILURE(journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_1));
    ASSERT_NO_FATAL_FAILURE(journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_1));
    ASSERT_NO_FATAL_FAILURE(journey_test::closeToGame(game));
}

static void followCampaignDoor(EngineController &game, int event, std::string_view destination) {
    const MapId source = engine->_currentLoadedMapId;
    useEventFace(game, event, [=] { return offersDungeonDialog(event) || leavesMap(source); });
    if (offersDungeonDialog(event))
        game.pressGuiButton("Transition_Yes");
    finishDungeonTransition(game, pMapTable->GetMapInfo(destination));
}

GAME_TEST(MM8CampaignQuestItems, SeerDoesNotReplaceADismissedRecruitsHeart) {
    // Dismissing the Heart's carrier let the party get a duplicate from the Seer.
    ASSERT_NO_FATAL_FAILURE(startCampaignQuestHero(game));
    constexpr std::array<size_t, 2> members = {0, 11};
    constexpr size_t carrier = members[1];
    pack_test::setOrder(members, 0);
    ASSERT_TRUE(mm8::addItemById(&pParty->pCharacters.rosterAt(carrier).inventory, fireHeart));
    pParty->_questBits.set(fireLostBit); // The party already carried the Heart out of its plane.
    ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(185)));

    auto active = tapes.custom([=] { return pParty->pCharacters.activeIndexForRoster(carrier).has_value(); });
    auto copies = tapes.custom([] { return seer_test::carriedCopies(fireHeart); });
    auto lost = tapes.questBit(fireLostBit);
    auto gold = tapes.gold();
    auto answer = tapes.custom([] { return current_npc_text; });
    test.startTaping();
    game.tick();
    game.pressGuiButton("Game_Character2");
    game.tick();
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
    ASSERT_EQ(active.back(), false);
    ASSERT_NO_FATAL_FAILURE(seer_test::visitSeer(game));
    ASSERT_NO_FATAL_FAILURE(seer_test::askSeer(game));
    test.stopTaping();

    EXPECT_EQ(active, tape(true, false));
    EXPECT_EQ(answer.back(), seer_test::refused());
    EXPECT_EQ(copies, tape(1));
    EXPECT_EQ(lost, tape(true));
    EXPECT_EQ(gold.delta(), 0);
}

GAME_TEST(MM8CampaignQuestItems, SeerDoesNotReplaceAHeartLeftOnAnotherMap) {
    // The Seer gave away a second Heart even while the first lay where the party threw it.
    auto &fix = engine->config->gameplay.FixMM8SeerQuestItemOwnership;
    const bool initial = fix.value();
    ScopeGuard restoreFix([&] { fix.setValue(initial); });
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        fix.setValue(fixed);
        ASSERT_NO_FATAL_FAILURE(startCampaignQuestHero(game));
        ASSERT_TRUE(mm8::addItemById(&pParty->pCharacters[0].inventory, fireHeart));
        pParty->_questBits.set(fireLostBit); // The party already carried the Heart out of its plane.

        const MapId island = engine->_currentLoadedMapId;
        auto maps = tapes.map();
        auto ground = tapes.custom([=] {
            return engine->_currentLoadedMapId == island ? seer_test::droppedCopies(fireHeart) : -1;
        });
        auto copies = tapes.custom([] { return seer_test::carriedCopies(fireHeart); });
        auto answer = tapes.custom([] { return current_npc_text; });
        auto lost = tapes.questBit(fireLostBit);
        test.startTaping();
        game.tick();
        ASSERT_NO_FATAL_FAILURE(seer_test::pickUp(game, fireHeart));
        ASSERT_NO_FATAL_FAILURE(seer_test::throwHeldOntoOpenGround(game));
        ASSERT_NO_FATAL_FAILURE(seer_test::visitSeer(game));
        ASSERT_NO_FATAL_FAILURE(seer_test::askSeer(game));
        test.stopTaping();

        EXPECT_EQ(maps, tape(island, pMapTable->GetMapInfo("out02.odm")));
        EXPECT_EQ(ground, tape(0, 1, -1));
        EXPECT_EQ(copies, fixed ? tape(1, 0) : tape(1, 0, 1));
        EXPECT_EQ(lost, tape(true));
        EXPECT_EQ(answer.back(), fixed ? seer_test::refused() : seer_test::recovered());
    }
}

GAME_TEST(MM8CampaignQuestItems, WeaponsMerchantRefusesTheQuestSword) {
    // A weapon shop refuses a compatible zero-value quest weapon and leaves it in the hero's pack.
    ASSERT_NO_FATAL_FAILURE(startCampaignQuestHero(game));
    constexpr ItemId sword = static_cast<ItemId>(539);
    auto entry = mm8::addItemById(&pParty->pCharacters[0].inventory, sword);
    ASSERT_TRUE(entry);
    const Pointi pixel = mapFromInventoryGrid(entry.geometry().topLeft(), characterInventoryGridOrigin(GameTitle::MM8)) + Pointi(16, 16);
    ASSERT_NO_FATAL_FAILURE(seer_test::enterHouse(game, "out01.odm", seer_test::weaponShop));
    if (currentHouseNpc == -1) {
        const auto owner = std::ranges::find(houseNpcs, HOUSE_PROPRIETOR, &HouseNpcDesc::type);
        ASSERT_NE(owner, houseNpcs.end());
        game.pressGuiButton(fmt::format("House_Npc{}", owner - houseNpcs.begin()));
        game.tick();
    }
    ASSERT_EQ(houseNpcs[currentHouseNpc].type, HOUSE_PROPRIETOR);
    auto swordCount = tapes.totalItemCount(sword);
    auto gold = tapes.gold();
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    test.startTaping();
    game.tick();
    game.pressGuiButton("HouseDialogue_Option2");
    game.tick();
    game.pressGuiButton("HouseDialogue_Option0");
    game.tick();
    game.moveMouse(pixel);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, pixel);
    game.tick();
    test.stopTaping();

    EXPECT_EQ(swordCount, tape(1));
    EXPECT_EQ(gold.delta(), 0);
    EXPECT_EQ(held, tape(ITEM_NULL));
}

GAME_TEST(MM8CampaignQuestItems, SeerReplacesAnErrandItemAfterAMapRefillRemovesIt) {
    // The Seer refuses while a discarded report still lies on the island and replaces it once the island refills.
    ASSERT_NO_FATAL_FAILURE(startCampaignQuestHero(game));
    constexpr ItemId report = static_cast<ItemId>(602);
    constexpr QuestBit open = static_cast<QuestBit>(117);
    constexpr QuestBit lost = static_cast<QuestBit>(282);
    ASSERT_TRUE(mm8::addItemById(&pParty->pCharacters[0].inventory, report));
    pParty->_questBits.set(open);
    pParty->_questBits.set(lost); // The party already accepted the report from Arion.
    const MapId island = engine->_currentLoadedMapId;
    auto maps = tapes.map();
    auto ground = tapes.custom([=] {
        return engine->_currentLoadedMapId == island ? seer_test::droppedCopies(report) : -1;
    });
    auto copies = tapes.custom([] { return seer_test::carriedCopies(report); });
    auto answer = tapes.custom([] { return current_npc_text; });
    auto active = tapes.questBit(open);
    auto eligibility = tapes.questBit(lost);
    auto gold = tapes.gold();
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(seer_test::pickUp(game, report));
    ASSERT_NO_FATAL_FAILURE(seer_test::throwHeldOntoOpenGround(game));
    ASSERT_NO_FATAL_FAILURE(seer_test::visitSeer(game));
    ASSERT_NO_FATAL_FAILURE(seer_test::askSeer(game));
    EXPECT_EQ(answer.back(), seer_test::refused());
    ASSERT_NO_FATAL_FAILURE(journey_test::closeToGame(game));
    autoSave();
    {
        ScopedRollback refill(&pMapTable->pInfos[island].respawnIntervalDays, 0u); // Due on the next visit.
        game.teleportTo(island, Vec3f(3560, 7696, 0), 0);
        game.goToGame();
    }
    ASSERT_EQ(ground.back(), 0);
    ASSERT_NO_FATAL_FAILURE(seer_test::visitSeer(game));
    ASSERT_NO_FATAL_FAILURE(seer_test::askSeer(game));
    test.stopTaping();

    const MapId ravenshore = pMapTable->GetMapInfo("out02.odm");
    EXPECT_EQ(maps, tape(island, ravenshore, island, ravenshore));
    EXPECT_EQ(ground, tape(0, 1, -1, 0, -1));
    EXPECT_EQ(copies, tape(1, 0, 1));
    EXPECT_EQ(active, tape(true));
    EXPECT_EQ(eligibility, tape(true));
    EXPECT_EQ(gold.delta(), 0);
    EXPECT_EQ(answer.back(), seer_test::recovered());
}

GAME_TEST(MM8CampaignQuestItems, LairRescueOpensTheGrateAndDrainsThePassage) {
    // Thanys's rescue quest ends when the lever opens the grate and makes the flooded passage passable.
    auto &noDamage = engine->config->debug.NoDamage;
    const bool previous = noDamage.value();
    ScopeGuard restore([&] { noDamage.setValue(previous); });
    noDamage.setValue(true);
    ASSERT_NO_FATAL_FAILURE(enterLairForRescue(game));
    auto journal = tapes.allGUIWindowsText();
    auto rescue = tapes.questBit(rescueQuest);
    auto grate = tapes.custom([] {
        const auto door = std::ranges::find(pIndoor->doors, 12u, &BLVDoor::doorId);
        return door == pIndoor->doors.end() ? std::nullopt : std::optional(door->state);
    });
    auto passage = tapes.custom([] {
        const auto face = std::ranges::find(pIndoor->faces, 1, &BLVFace::cogNumber);
        return face == pIndoor->faces.end() ? std::nullopt : std::optional(std::pair(face->Invisible(), face->Ethereal()));
    });
    auto pulled = tapes.custom([] { return engine->_persistentVariables.mapVars[9]; });
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(expectCampaignJournal(game, journal, rescueQuest, true));
    clickEvent(game, 22);
    for (int frame = 0; frame < 90 && grate.back() == DOOR_OPENING; ++frame)
        game.tick(); // The grate completes its upward travel.
    ASSERT_NO_FATAL_FAILURE(expectCampaignJournal(game, journal, rescueQuest, false));
    test.stopTaping();

    EXPECT_EQ(grate, tape(std::optional(DOOR_CLOSED), std::optional(DOOR_OPENING), std::optional(DOOR_OPEN)));
    EXPECT_EQ(passage, tape(std::optional(std::pair(false, false)), std::optional(std::pair(true, true))));
    EXPECT_EQ(pulled, tape(0, 1));
    EXPECT_EQ(rescue, tape(true, false));
}

GAME_TEST(MM8CampaignQuestItems, MasulTakesHisCouncilSeatAfterTheLairAlliance) {
    // Agreeing to the alliance and leaving the lair sends Masul to the council and closes the rescue journal entry.
    auto &noDamage = engine->config->debug.NoDamage;
    const bool previous = noDamage.value();
    ScopeGuard restore([&] { noDamage.setValue(previous); });
    noDamage.setValue(true);
    ASSERT_NO_FATAL_FAILURE(enterLairForRescue(game));
    pParty->_questBits.set(static_cast<QuestBit>(18));
    pParty->_questBits.set(static_cast<QuestBit>(59));
    pNPCStats->pNPCData[13].dialogue_1_evt_id = 65; // The previous council stage arms this topic in out03:197.
    auto journal = tapes.allGUIWindowsText();
    auto rescue = tapes.questBit(rescueQuest);
    auto allied = tapes.questBit(static_cast<QuestBit>(23));
    auto experience = tapes.totalExperience();
    auto lairMasul = tapes.custom([] { return pNPCStats->pNPCData[13].house; });
    auto councilMasul = tapes.custom([] { return pNPCStats->pNPCData[68].house; });
    auto resident = tapes.custom([] {
        return current_screen_type == SCREEN_HOUSE && currentHouseNpc >= 0 &&
            houseNpcs[currentHouseNpc].npc == &pNPCStats->pNPCData[68];
    });
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(expectCampaignJournal(game, journal, rescueQuest, true));
    clickEvent(game, 22);
    clickEvent(game, 201);
    ASSERT_NO_FATAL_FAILURE(journey_test::resident(game, 13));
    ASSERT_NO_FATAL_FAILURE(journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_1));
    ASSERT_EQ(allied.back(), true);
    ASSERT_NO_FATAL_FAILURE(journey_test::closeToGame(game));
    ASSERT_NO_FATAL_FAILURE(followCampaignDoor(game, 501, "out08.odm"));
    ASSERT_NO_FATAL_FAILURE(expectCampaignJournal(game, journal, rescueQuest, false));
    game.teleportTo(pMapTable->GetMapInfo("out02.odm"), Vec3f(12894, -12153, 257), 270);
    ASSERT_NO_FATAL_FAILURE(followCampaignDoor(game, 503, "d09.blv"));
    clickEvent(game, 171);
    ASSERT_NO_FATAL_FAILURE(journey_test::resident(game, 68));
    test.stopTaping();

    EXPECT_EQ(rescue, tape(true, false));
    EXPECT_EQ(allied, tape(false, true));
    EXPECT_EQ(experience.adjacentDeltas(), tape(int64_t{20000}));
    EXPECT_EQ(lairMasul, tape(static_cast<HouseId>(183), static_cast<HouseId>(0)));
    EXPECT_EQ(councilMasul, tape(static_cast<HouseId>(0), static_cast<HouseId>(175)));
    EXPECT_EQ(resident, tape(false, true));
}

GAME_TEST(MM8CampaignQuestItems, ConfluxTradeReplacesTheHeartsJournalAndOpensTheCrystal) {
    // The four-Hearts trade replaces their journal entries with the Crystal quest and opens the way into the Crystal.
    ASSERT_NO_FATAL_FAILURE(startCampaignQuestHero(game));
    constexpr QuestBit heartQuest = static_cast<QuestBit>(41);
    constexpr QuestBit crystalQuest = static_cast<QuestBit>(46);
    constexpr ItemId key = static_cast<ItemId>(610);
    for (int number : {606, 607, 608, 609})
        ASSERT_TRUE(mm8::addItemById(&pParty->pCharacters[0].inventory, static_cast<ItemId>(number)));
    for (int bit : {41, 42, 43, 44, 205, 206, 207, 208})
        pParty->_questBits.set(static_cast<QuestBit>(bit)); // The four plane trips precede this hand-in.
    auto oldQuest = tapes.questBit(heartQuest);
    auto newQuest = tapes.questBit(crystalQuest);
    auto journal = tapes.allGUIWindowsText();
    auto keyCount = tapes.totalItemCount(key);
    auto experience = tapes.totalExperience();
    auto map = tapes.map();
    const MapId island = engine->_currentLoadedMapId;
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(expectCampaignJournal(game, journal, heartQuest, true));
    ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, "out02.odm", static_cast<HouseId>(276), 75));
    ASSERT_NO_FATAL_FAILURE(journey_test::closeToGame(game));
    ASSERT_NO_FATAL_FAILURE(expectCampaignJournal(game, journal, heartQuest, false));
    ASSERT_NO_FATAL_FAILURE(expectCampaignJournal(game, journal, crystalQuest, true));
    ASSERT_NO_FATAL_FAILURE(followCampaignDoor(game, 504, "d10.blv"));
    test.stopTaping();

    EXPECT_EQ(oldQuest, tape(true, false));
    EXPECT_EQ(newQuest, tape(false, true));
    EXPECT_EQ(keyCount, tape(0, 1));
    EXPECT_EQ(experience.adjacentDeltas(), tape(int64_t{250000}));
    EXPECT_EQ(map, tape(island, pMapTable->GetMapInfo("out02.odm"), pMapTable->GetMapInfo("d10.blv")));
}
