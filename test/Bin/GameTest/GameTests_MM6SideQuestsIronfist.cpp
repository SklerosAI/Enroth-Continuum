#include <unistd.h>

#include <cstdint>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Localization.h"
#include "Engine/MM6/MM6FirstMapManualSave.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/NPC.h"
#include "Engine/Party.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"

#include "Library/Color/ColorTable.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIStatusBar.h"

#include "Utility/ScopeGuard.h"

#include "MM6CampaignChain.h"
#include "MM6SideQuests.h"

using Ids = std::vector<int>;

static constexpr int kCastleDoor = 43;
static constexpr int kHumphrey = 4;
static constexpr int kNicolai = 13;
static constexpr int kAndrewBesper = 77;
static constexpr int kSilvertongue = 304;
static constexpr int kSeer = 9;
static constexpr int kSeerDoor = 18;
static constexpr int kCircusInBlackshire = 84; // March 28, the first day Blackshire's circus door opens.
static constexpr int kFebruary = 29;

static std::filesystem::path createTempProfile() {
    // An owner-only mm6-restart- folder in the system temp folder, the only kind of profile a test saves into.
    const std::filesystem::path tempRoot = std::filesystem::canonical(std::filesystem::temp_directory_path());
    std::string created = (tempRoot / "mm6-restart-save-XXXXXX").string();
    if (!mkdtemp(created.data()))
        throw std::runtime_error("Can't create a temporary MM6 profile");
    return std::filesystem::canonical(created);
}

static void saveFromMenu(EngineController &game) {
    // Saves into the new slot from the Escape menu.
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(2);
    game.doubleClickGuiButton("SaveMenu_Slot0"); // The new save slot.
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_C);
    game.tick();
    game.pressGuiButton("SaveMenu_Save");
    game.tick(3); // The button animates for a frame, then posts the save for the next one.
}

static void loadFromEscapeMenu(EngineController &game, int slot) {
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_LoadGame");
    game.tick(3);
    game.pressGuiButton(fmt::format("LoadMenu_Slot{}", slot));
    game.tick(2);
    game.pressGuiButton("LoadMenu_Load");
    game.skipLoadingScreen();
    game.tick();
}

GAME_TEST(MM6SideQuestsIronfist, NicolaiComesHome) {
    // Prince Nicolai, who left the party for the circus while it rested, joins it again when the circus comes to
    // Blackshire at the end of March, and Castle Ironfist's door takes him home and gives experience for it.
    startMM6SideQuestGame(game);
    auto bitsTape = tapes.custom([] { return mm6SideQuestBits({90, 95}); });
    auto nicolaiTape = tapes.custom([] {
        return std::tuple(std::to_underlying(pNPCStats->pNPCData[kNicolai].house), pNPCStats->pNPCData[kNicolai].dialogue_1_evt_id,
                          isMM6SideQuestNpcHired(kNicolai));
    });
    auto experienceTape = charTapes.experience(3);
    auto screenTape = tapes.screen();
    test.startTaping();

    askMM6SideQuestNpc(game, "outd3.odm", kCastleDoor, kNicolai, 18); // Boredom, he joins the party.
    restMM6SideQuestPartyUntilDay(game, kCircusInBlackshire); // After the first rest, Nicolai is gone.
    ASSERT_EQ(pParty->GetPlayingTime().toCivilTime().month, 3);
    ASSERT_EQ(pParty->GetPlayingTime().toCivilTime().day, 28);
    askMM6SideQuestNpc(game, "outb2.odm", 30, kNicolai, 21); // The circus.
    useMM6SideQuestOutdoorEvent(game, "outd3.odm", kCastleDoor);
    ASSERT_EQ(current_screen_type, SCREEN_BRANCHLESS_NPC_DIALOG); // Nicolai's thanks wait for a key.
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_INPUT_BLV);
    game.pressGuiButton("Transition_Yes");
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    leaveMM6CampaignChainHouse(game);

    EXPECT_EQ(bitsTape, tape(Ids{}, Ids{90}, Ids{95}, Ids{}));
    EXPECT_EQ(nicolaiTape, tape(std::tuple(154, 18u, false), std::tuple(154, 19u, true), std::tuple(166, 21u, false),
                                std::tuple(166, 22u, true), std::tuple(154, 24u, false)));
    EXPECT_EQ(experienceTape.adjacentDeltas(), tape<int64_t>(7500));
    EXPECT_CONTAINS(screenTape, SCREEN_HOUSE);
}

GAME_TEST(MM6SideQuestsIronfist, AndrewBesperHarp) {
    // Andrew Besper in Castle Ironfist pays for his harp, which the Dragoons stole, and tells a flute from a harp.
    // Fixtures: the flute and the harp, found in the Dragoons' Caverns.
    startMM6SideQuestGame(game);
    auto bitsTape = tapes.custom([] { return mm6SideQuestBits({128}); });
    auto awardTape = tapes.custom([] { return mm6SideQuestAwardHolders(40); });
    auto harpTape = tapes.hasItem(static_cast<ItemId>(479));
    auto fluteTape = tapes.hasItem(static_cast<ItemId>(478));
    auto goldTape = tapes.gold();
    auto experienceTape = charTapes.experience(3);
    auto reputationTape = tapes.custom([] { return pParty->mm6Reputation; });
    auto topicTape = tapes.custom([] { return mm6SideQuestTopics(kAndrewBesper)[0]; });
    test.startTaping();

    askMM6SideQuestNpc(game, "outd3.odm", 72, kAndrewBesper, 303);
    putMM6SideQuestItemInBackpack(static_cast<ItemId>(478));
    game.tick();
    askMM6SideQuestNpc(game, "outd3.odm", 72, kAndrewBesper, 304); // A flute is not a harp.
    putMM6SideQuestItemInBackpack(static_cast<ItemId>(479));
    game.tick();
    askMM6SideQuestNpc(game, "outd3.odm", 72, kAndrewBesper, 304);

    EXPECT_EQ(bitsTape, tape(Ids{}, Ids{128}, Ids{}));
    EXPECT_EQ(awardTape, tape(Ids{}, Ids{0, 1, 2, 3}));
    EXPECT_EQ(harpTape, tape(false, true, false));
    EXPECT_EQ(fluteTape, tape(false, true)); // He keeps only the harp.
    EXPECT_EQ(goldTape.adjacentDeltas(), tape(5000));
    EXPECT_EQ(experienceTape.adjacentDeltas(), tape<int64_t>(10000));
    EXPECT_EQ(reputationTape, tape(0, 50));
    EXPECT_EQ(topicTape, tape(303u, 304u, 0u));
}

GAME_TEST(MM6SideQuestsIronfist, SilvertongueLetterThroughHumphrey) {
    // Wilbur Humphrey hears of Slicker Silvertongue's refusal, sends the party for a cure with the Cloak of Baa, takes
    // the letter from Zenofex as proof of treason, and the letter exposes Silvertongue at the High Council. Fixtures:
    // the award for Lord Kilburn's shield, which Silvertongue wants to see, and the letter, found in the Temple of Baa.
    startMM6SideQuestGame(game);
    for (Character &character : pParty->pCharacters)
        character._achievedAwardsBits.set(static_cast<AwardId>(2));
    auto bitsTape = tapes.custom([] { return mm6SideQuestBits({168, 200, 201}); });
    auto awardTape = tapes.custom([] { return mm6SideQuestAwardHolders(32); });
    auto cloakTape = tapes.hasItem(static_cast<ItemId>(485));
    auto letterTape = tapes.hasItem(static_cast<ItemId>(502));
    auto reputationTape = tapes.custom([] { return pParty->mm6Reputation; });
    auto humphreyTape = tapes.custom([] { return mm6SideQuestTopics(kHumphrey)[0]; });
    auto silvertongueTape = tapes.custom([] { return std::to_underlying(pNPCStats->pNPCData[kSilvertongue].house); });
    test.startTaping();

    askMM6SideQuestNpc(game, "outc2.odm", 49, kSilvertongue, 380); // He refuses his vote.
    askMM6SideQuestNpc(game, "outd3.odm", kCastleDoor, kHumphrey, 101);
    game.pressGuiButton("Game_Character1"); // The cloak comes in hand and goes into the first character's backpack.
    game.tick();
    putMM6SideQuestItemInBackpack(static_cast<ItemId>(502));
    game.tick();
    askMM6SideQuestNpc(game, "outd3.odm", kCastleDoor, kHumphrey, 102);
    askMM6SideQuestNpc(game, "outc2.odm", 49, kSilvertongue, 380); // The letter exposes him.

    EXPECT_EQ(bitsTape, tape(Ids{}, Ids{200}, Ids{201}, Ids{168}));
    EXPECT_EQ(awardTape, tape(Ids{}, Ids{0, 1, 2, 3}));
    EXPECT_EQ(cloakTape, tape(false, true));
    EXPECT_EQ(letterTape, tape(false, true, false));
    EXPECT_EQ(reputationTape, tape(0, 800)); // 200 for each character.
    EXPECT_EQ(humphreyTape, tape(9u, 101u, 102u, 103u));
    EXPECT_EQ(silvertongueTape, tape(165, 0));
}

GAME_TEST(MM6SideQuestsIronfist, SeerSendsOnMonthlyPilgrimages) {
    // The Seer's pilgrimage topic showed its text with %s left in it and was replaced for good by a topic that says to
    // wait for the next month. MM6 names the month and its shrine, and a new month sends the party on a new
    // pilgrimage.
    startMM6SideQuestGame(game);
    auto textTape = tapes.custom([] { return current_npc_text; });
    auto statusTape = tapes.statusBar();
    auto bitsTape = tapes.custom([] { return mm6SideQuestBits({205, 206, 207, 208}); });
    auto mightTape = tapes.custom([] { return pParty->pCharacters[0]._stats[ATTRIBUTE_MIGHT]; });
    auto intellectTape = tapes.custom([] { return pParty->pCharacters[0]._stats[ATTRIBUTE_INTELLIGENCE]; });
    test.startTaping();

    askMM6SideQuestNpc(game, "outd3.odm", kSeerDoor, kSeer, 41);
    useMM6SideQuestOutdoorEvent(game, "outd2.odm", 261); // The Shrine of Might.
    useMM6SideQuestOutdoorEvent(game, "outd2.odm", 261);
    askMM6SideQuestNpc(game, "outd3.odm", kSeerDoor, kSeer, 41);
    restMM6SideQuestPartyUntilDay(game, kFebruary);
    ASSERT_EQ(pParty->GetPlayingTime().toCivilTime().month, 2);
    askMM6SideQuestNpc(game, "outd3.odm", kSeerDoor, kSeer, 41);
    useMM6SideQuestOutdoorEvent(game, "oute2.odm", 261); // The Shrine of Intellect.

    EXPECT_CONTAINS(textTape, std::string("This is January, the month of Might.  Journey to the Shrine of Might and pray there to be rewarded."));
    EXPECT_CONTAINS(textTape, std::string("You must wait until the new month to undergo a pilgrimage."));
    EXPECT_CONTAINS(textTape, std::string("This is February, the month of Intellect.  Journey to the Shrine of Intellect and pray there to be rewarded."));
    EXPECT_CONTAINS(statusTape, std::string("You pray at the shrine."));
    EXPECT_EQ(bitsTape, tape(Ids{}, Ids{206, 207}, Ids{207}, Ids{206, 207, 208}));
    EXPECT_EQ(mightTape.delta(), 10);
    EXPECT_EQ(intellectTape.delta(), 10);
}

GAME_TEST(MM6SideQuestsIronfist, SeerPilgrimageSurvivesSave) {
    // The Seer keeps the start of the next month in a day counter. A save from the menu and a load carry it, so a party
    // that prayed at this month's shrine before the save is still told to wait for the new month after the load.
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT(std::filesystem::remove_all(profile));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });
    MM_AT_SCOPE_EXIT(game.runGameRoutine([] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    }));
    startMM6SideQuestGame(game);
    auto textTape = tapes.custom([] { return current_npc_text; });
    auto counterTape = tapes.custom([] { return pParty->PartyTimes.CounterEventValues[6]; });
    auto statusTape = tapes.statusBar();
    test.startTaping();

    askMM6SideQuestNpc(game, "outd3.odm", kSeerDoor, kSeer, 41);
    useMM6SideQuestOutdoorEvent(game, "outd2.odm", 261); // The Shrine of Might.
    saveFromMenu(game);
    game.goToMainMenu();
    startMM6SideQuestGame(game);
    loadFromEscapeMenu(game, 1);
    askMM6SideQuestNpc(game, "outd3.odm", kSeerDoor, kSeer, 41);

    EXPECT_CONTAINS(statusTape, localization->str(LSTR_GAME_SAVED));
    ASSERT_EQ(counterTape.size(), 4); // Unset, the pilgrimage, a new game, the load.
    EXPECT_NE(counterTape[1], Time());
    EXPECT_EQ(counterTape[2], Time());
    EXPECT_EQ(counterTape[3], counterTape[1]);
    EXPECT_CONTAINS(textTape, std::string("This is January, the month of Might.  Journey to the Shrine of Might and pray there to be rewarded."));
    EXPECT_CONTAINS(textTape, std::string("You must wait until the new month to undergo a pilgrimage."));
}

GAME_TEST(MM6SideQuestsIronfist, SeerReturnsLostQuestItem) {
    // The Seer's "I lost it" topic did nothing. MM6 puts a quest item the party found and lost back in its hands.
    // Fixture: the quest bit that Lord Kilburn's chest sets for his shield, which the party then lost.
    startMM6SideQuestGame(game);
    pParty->_questBits.set(static_cast<QuestBit>(182));
    auto textTape = tapes.custom([] { return current_npc_text; });
    auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto shieldTape = tapes.hasItem(static_cast<ItemId>(499));
    test.startTaping();

    askMM6SideQuestNpc(game, "outd3.odm", kSeerDoor, kSeer, 45);
    game.pressGuiButton("Game_Character1"); // The shield goes into the first character's backpack.
    game.tick();
    askMM6SideQuestNpc(game, "outd3.odm", kSeerDoor, kSeer, 45);

    EXPECT_CONTAINS(textTape, fmt::format("Here is the {::}Lord Kilburn's Shield\f00000 you have misplaced.  You must be more careful in the future.",
                                       colorTable.Sunflower.tag()));
    EXPECT_CONTAINS(textTape, std::string("You never found it."));
    EXPECT_EQ(heldTape, tape(ITEM_NULL, static_cast<ItemId>(499), ITEM_NULL));
    EXPECT_EQ(shieldTape, tape(false, true));
}
