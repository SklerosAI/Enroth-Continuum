#include <charconv>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <numbers>
#include <cstdint>
#include <string>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8BankTempleTestHelpers.h"
#include "MM8CampaignCheckpointTestHelpers.h"
#include "MM8ChestTestHelpers.h"
#include "MM8DungeonJourneyTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8MinotaurRecruitTestHelpers.h"

namespace early_quest_test {

constexpr ItemId letter = static_cast<ItemId>(741);
constexpr ItemId nextLetter = static_cast<ItemId>(742);
constexpr QuestBit offered = static_cast<QuestBit>(3);
constexpr QuestBit delivered = static_cast<QuestBit>(4);
constexpr QuestBit nextAssignment = static_cast<QuestBit>(9);
constexpr QuestBit nextJournalEntry = static_cast<QuestBit>(222);

static std::vector<uint64_t> experience() {
    std::vector<uint64_t> result;
    for (const Character &member : pParty->pCharacters)
        result.push_back(member.experience);
    return result;
}

static void resident(EngineController &game, std::string_view map, HouseId house, int npc) {
    // Owner-authorized campaign placement fixture. Native door picking and all quest transactions remain live.
    ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, map, house));
    ASSERT_NO_FATAL_FAILURE(journey_test::resident(game, npc));
}

static void recipient(EngineController &game) {
    // The native guild entrance speaks to Elgar until quest59 unlocks its interior. Location195 is its transition label.
    game.goToGame();
    game.teleportTo(pMapTable->GetMapInfo("out02.odm"), {0, 0, 1000}, 0);
    game.goToGame();
    ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(59)]);
    ASSERT_NO_FATAL_FAILURE(standAtEventFace(game, 503));
    pressSpace(game);
    ASSERT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
    ASSERT_EQ(speakingNpcId, 3);
}

static void offerLetter(EngineController &game, TestController &test, CommonTapeRecorder &tapes) {
    ASSERT_EQ(dungeon_journey_test::count(letter), 0);
    ASSERT_FALSE(pParty->_questBits[offered]);
    ASSERT_FALSE(pParty->_questBits[delivered]);
    ASSERT_NO_FATAL_FAILURE(resident(game, "out01.odm", static_cast<HouseId>(173), 2));
    ASSERT_EQ(pNPCStats->pNPCData[2].dialogue_1_evt_id, 20);
    const auto initialGold = pParty->GetGold();
    const auto initialExperience = experience();
    auto gold = tapes.custom([] { return pParty->GetGold(); });
    auto xp = tapes.custom(experience);
    auto owned = tapes.custom([] { return dungeon_journey_test::count(letter); });
    auto quest = tapes.questBit(offered);
    auto journal = tapes.questBit(static_cast<QuestBit>(221));
    test.startTaping();
    game.tick();
    journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_1);
    EXPECT_EQ(owned, tape(0, 1));
    EXPECT_EQ(quest, tape(false, true));
    EXPECT_EQ(journal, tape(false, true));
    EXPECT_EQ(gold, tape(initialGold));
    EXPECT_EQ(xp, tape(initialExperience));
    journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_1); // Native repeat reply must not issue another letter.
    EXPECT_EQ(owned, tape(0, 1));
    test.stopTaping();
    journey_test::closeToGame(game);
}

static void deliverLetter(EngineController &game, TestController &test, CommonTapeRecorder &tapes, bool hasLetter) {
    ASSERT_EQ(dungeon_journey_test::count(letter), hasLetter ? 1 : 0);
    ASSERT_NO_FATAL_FAILURE(recipient(game));
    ASSERT_EQ(pNPCStats->pNPCData[3].dialogue_1_evt_id, 28);
    const auto initialGold = pParty->GetGold();
    const auto initialExperience = experience();
    auto rewarded = initialExperience;
    for (auto &value : rewarded)
        value += 7500; // Native global28 uses party-wide event XP, independent of combat Learning.
    auto gold = tapes.custom([] { return pParty->GetGold(); });
    auto xp = tapes.custom(experience);
    auto owned = tapes.custom([] { return dungeon_journey_test::count(letter); });
    test.startTaping();
    game.tick();
    journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_1);
    EXPECT_EQ(owned, hasLetter ? tape(1, 0) : tape(0));
    EXPECT_EQ(gold, hasLetter ? tape(initialGold, initialGold + 2500) : tape(initialGold));
    EXPECT_EQ(xp, hasLetter ? tape(initialExperience, rewarded) : tape(initialExperience));
    test.stopTaping();
    EXPECT_EQ(bool(pParty->_questBits[delivered]), hasLetter);
    EXPECT_EQ(pNPCStats->pNPCData[3].dialogue_1_evt_id, hasLetter ? 29 : 28);
    if (hasLetter) {
        EXPECT_FALSE(pParty->_questBits[offered]);
        EXPECT_FALSE(pParty->_questBits[static_cast<QuestBit>(221)]);
        for (const Character &member : pParty->pCharacters)
            EXPECT_TRUE(member._achievedAwardsBits[static_cast<AwardId>(4)]);
    }
    journey_test::closeToGame(game);
}

static void paidLesson(EngineController &game) {
    journey_test::tap(game, PlatformKey::KEY_DIGIT_1);
    ASSERT_NO_FATAL_FAILURE(enterVenue(game, "out02.odm", static_cast<HouseId>(90)));
    const auto button = std::ranges::find(pDialogueWindow->vButtons, "HouseDialogue_Option0", &GUIButton::id);
    ASSERT_NE(button, pDialogueWindow->vButtons.end());
    const std::string offer = (*button)->label;
    const auto end = offer.find_last_of("0123456789");
    ASSERT_NE(end, std::string::npos);
    const auto delimiter = offer.find_last_not_of("0123456789", end);
    ASSERT_NE(delimiter, std::string::npos);
    int price = 0;
    const auto parsed = std::from_chars(offer.data() + delimiter + 1, offer.data() + end + 1, price);
    ASSERT_EQ(parsed.ec, std::errc());
    ASSERT_GT(price, 0);
    ASSERT_GE(pParty->GetGold(), price);
    const auto &hero = pParty->pCharacters[0];
    const auto level = hero.uLevel;
    const auto points = hero.uSkillPoints;
    const auto xp = experience();
    const auto gold = pParty->GetGold();
    const auto before = pParty->GetPlayingTime();
    const auto civil = before.toCivilTime();
    const int minutes = (civil.hour < 5 ? 5 - civil.hour : 29 - civil.hour) * 60 - civil.minute;
    const auto expected = before + Duration::fromMinutes(minutes + 4 * 60 + 7 * 24 * 60);
    game.pressGuiButton("HouseDialogue_Option0");
    game.tick(2);
    EXPECT_EQ(hero.uLevel, level + 1);
    EXPECT_EQ(hero.uSkillPoints, points + (level + 1) / 10 + 5);
    EXPECT_EQ(experience(), xp);
    EXPECT_EQ(pParty->GetGold(), gold - price);
    EXPECT_EQ(pParty->GetPlayingTime(), expected);
    EXPECT_EQ(hero.health, hero.GetMaxHealth());
    journey_test::closeToGame(game);
}

static void load(EngineController &game) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto saved = journey_test::saved("save000.mm8");
    loadClassProfile(game, "save000.mm8");
    ASSERT_NO_FATAL_FAILURE(dungeon_journey_test::expectLoaded(*saved));
}

static void regionalCheckpoint(EngineController &game, std::string_view label) {
    ASSERT_NO_FATAL_FAILURE(dungeon_journey_test::checkpoint(game, label));
    ASSERT_NO_FATAL_FAILURE(campaign_checkpoint_test::quitWithSaves(game));
}

} // namespace early_quest_test

GAME_TEST(MM8EarlyQuest, MissingLetterRefusesReward) {
    journey_test::createJourneyHero(game);
    ASSERT_NO_FATAL_FAILURE(early_quest_test::deliverLetter(game, test, tapes, false));
}

GAME_TEST(MM8EarlyQuestProfile, DISABLED_AcceptLetter) {
    ASSERT_NO_FATAL_FAILURE(early_quest_test::load(game));
    ASSERT_EQ(pParty->pCharacters.size(), 5);
    ASSERT_EQ(pParty->pCharacters[0].uLevel, 2);
    ASSERT_TRUE(pParty->_questBits[dungeon_journey_test::acquiredQuest]);
    ASSERT_NO_FATAL_FAILURE(early_quest_test::offerLetter(game, test, tapes));
    ASSERT_NO_FATAL_FAILURE(dungeon_journey_test::checkpoint(game, "letter-accepted"));
}

GAME_TEST(MM8EarlyQuestProfile, DISABLED_DeliverLetter) {
    ASSERT_NO_FATAL_FAILURE(early_quest_test::load(game));
    ASSERT_NO_FATAL_FAILURE(early_quest_test::deliverLetter(game, test, tapes, true));
    ASSERT_NO_FATAL_FAILURE(dungeon_journey_test::checkpoint(game, "letter-reward"));
    ASSERT_NO_FATAL_FAILURE(early_quest_test::paidLesson(game));
    ASSERT_EQ(pParty->pCharacters[0].uLevel, 3);
    ASSERT_NO_FATAL_FAILURE(dungeon_journey_test::checkpoint(game, "reward-earned-level-three"));
}

GAME_TEST(MM8EarlyQuestProfile, DISABLED_TrainProgress) {
    ASSERT_NO_FATAL_FAILURE(early_quest_test::load(game));
    ASSERT_EQ(pParty->pCharacters[0].uLevel, 3);
    ASSERT_TRUE(pParty->_questBits[early_quest_test::delivered]);
    ASSERT_NO_FATAL_FAILURE(early_quest_test::paidLesson(game));
    ASSERT_EQ(pParty->pCharacters[0].uLevel, 4);
    ASSERT_NO_FATAL_FAILURE(dungeon_journey_test::checkpoint(game, "reward-earned-level-four"));
}

GAME_TEST(MM8EarlyQuestProfile, DISABLED_VerifyProgress) {
    ASSERT_NO_FATAL_FAILURE(early_quest_test::load(game));
    ASSERT_EQ(pParty->pCharacters[0].uLevel, 4);
    ASSERT_EQ(dungeon_journey_test::count(early_quest_test::letter), 0);
    ASSERT_TRUE(pParty->_questBits[early_quest_test::delivered]);
    const auto retained = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto gold = pParty->GetGold();
    const auto xp = early_quest_test::experience();
    ASSERT_NO_FATAL_FAILURE(early_quest_test::recipient(game));
    ASSERT_EQ(pNPCStats->pNPCData[3].dialogue_1_evt_id, 29); // Original completion replaces the reward topic.
    journey_test::closeToGame(game);
    EXPECT_EQ(pParty->GetGold(), gold);
    EXPECT_EQ(early_quest_test::experience(), xp);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), retained.str());
    ASSERT_NO_FATAL_FAILURE(dungeon_journey_test::requireOrdinaryWorld());
}

GAME_TEST(MM8EarlyQuestProfile, DISABLED_WriteRegionalCheckpoint) {
    // The Dagger Wound party can save its changed roster and the letter to Ravenshore after the temple quest.
    namespace cp = campaign_checkpoint_test;
    namespace eq = early_quest_test;
    namespace inn = minotaur_recruit_test;
    ASSERT_NO_FATAL_FAILURE(eq::load(game));
    ASSERT_NO_FATAL_FAILURE(inn::enterInn(game, "out01.odm"));
    auto roster = tapes.custom([] { return cp::activeRoster(*pParty); });
    auto alliances = tapes.custom(cp::alliances);
    auto temple = tapes.questBit(dungeon_journey_test::acquiredQuest);
    auto letterOffered = tapes.questBit(eq::offered);
    test.startTaping();
    game.tick();
    const auto leaving = pParty->pCharacters.activeIndexForRoster(3);
    ASSERT_TRUE(leaving);
    ASSERT_NO_FATAL_FAILURE(inn::dismissAtInn(game, *leaving));
    journey_test::closeToGame(game);
    test.stopTaping();
    ASSERT_NO_FATAL_FAILURE(eq::offerLetter(game, test, tapes));
    EXPECT_EQ(roster, tape(std::vector<size_t>{0, 2, 1, 7, 3}, std::vector<size_t>{0, 2, 1, 7}));
    EXPECT_EQ(alliances, tape(cp::Alliances{}));
    EXPECT_EQ(temple, tape(true));
    EXPECT_EQ(letterOffered, tape(false, true));
    ASSERT_NO_FATAL_FAILURE(eq::regionalCheckpoint(game, "regional-letter-and-roster"));
}

GAME_TEST(MM8EarlyQuestProfile, DISABLED_ResumeRegionalCheckpoint) {
    // The retained party can hand the letter to Elgar and keep the result in its manual slot.
    namespace cp = campaign_checkpoint_test;
    namespace eq = early_quest_test;
    ASSERT_NO_FATAL_FAILURE(eq::load(game));
    auto roster = tapes.custom([] { return cp::activeRoster(*pParty); });
    auto alliances = tapes.custom(cp::alliances);
    auto temple = tapes.questBit(dungeon_journey_test::acquiredQuest);
    auto letterOffered = tapes.questBit(eq::offered);
    auto letterDelivered = tapes.questBit(eq::delivered);
    test.startTaping();
    game.tick();
    test.stopTaping();
    ASSERT_NO_FATAL_FAILURE(eq::deliverLetter(game, test, tapes, true));
    EXPECT_EQ(roster, tape(std::vector<size_t>{0, 2, 1, 7}));
    EXPECT_EQ(alliances, tape(cp::Alliances{}));
    EXPECT_EQ(temple, tape(true));
    EXPECT_EQ(letterOffered, tape(true, false));
    EXPECT_EQ(letterDelivered, tape(false, true));
    ASSERT_NO_FATAL_FAILURE(eq::regionalCheckpoint(game, "regional-letter-delivered"));
}

GAME_TEST(MM8EarlyQuestProfile, DISABLED_ImportAndAcceptLetter) {
    // The two pre-offer originals can still accept the letter through the native dialogue.
    ASSERT_TRUE(mm8::startupSessionProfile());
    const char *directory = std::getenv("ENROTH_MM8_NATIVE_SAVE_DIR");
    ASSERT_TRUE(directory && *directory) << "Set ENROTH_MM8_NATIVE_SAVE_DIR to the private original-save directory";
    const std::filesystem::path root(directory);
    ASSERT_TRUE(root.is_absolute());
    for (const char *name : {"autosave.dod", "save002.dod"}) {
        SCOPED_TRACE(name);
        const auto source = root / name;
        ASSERT_TRUE(std::filesystem::is_regular_file(std::filesystem::symlink_status(source)));
        const Blob original = Blob::fromFile(source.string());
        const std::string staged = fmt::format("saves/{}", name);
        ASSERT_FALSE(ufs->exists(staged));
        ufs->write(staged, original);

        ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, name));
        ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
        ASSERT_NO_FATAL_FAILURE(early_quest_test::offerLetter(game, test, tapes));
        EXPECT_TRUE(ufs->read(staged).str() == original.str());
        EXPECT_TRUE(Blob::fromFile(source.string()).str() == original.str());
    }
}

GAME_TEST(MM8EarlyQuestProfile, DISABLED_ImportAndDeliverLetter) {
    // The original party can turn in its outstanding letter and save the earned reward in a new slot.
    ASSERT_TRUE(mm8::startupSessionProfile());
    const char *directory = std::getenv("ENROTH_MM8_NATIVE_SAVE_DIR");
    if (!directory || !*directory)
        GTEST_SKIP() << "Set ENROTH_MM8_NATIVE_SAVE_DIR to the private original-save directory";
    const std::filesystem::path root(directory);
    ASSERT_TRUE(root.is_absolute());
    const auto source = root / "save000.dod";
    ASSERT_TRUE(std::filesystem::is_regular_file(std::filesystem::symlink_status(source)));
    const Blob original = Blob::fromFile(source.string());
    constexpr std::string_view staged = "saves/save000.dod";
    ASSERT_FALSE(ufs->exists(staged));
    ufs->write(staged, original);

    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "save000.dod"));
    ASSERT_TRUE(pParty->_questBits[early_quest_test::offered]);
    ASSERT_FALSE(pParty->_questBits[early_quest_test::delivered]);
    ASSERT_NO_FATAL_FAILURE(early_quest_test::deliverLetter(game, test, tapes, true));
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
    const auto saved = journey_test::saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(dungeon_journey_test::expectLoaded(*saved));
    EXPECT_TRUE(ufs->read(staged).str() == original.str());
    ufs->remove(staged);
    const auto files = profileSaveFiles();
    game.goToMainMenu();
    EXPECT_TRUE(profileSaveFiles() == files);
}

GAME_TEST(MM8EarlyQuestProfile, DISABLED_ContinueImportedLetterReward) {
    // A fresh process keeps the letter reward and Elgar offers the next assignment.
    ASSERT_NO_FATAL_FAILURE(early_quest_test::load(game));
    ASSERT_NO_FATAL_FAILURE(early_quest_test::recipient(game));
    ASSERT_EQ(pNPCStats->pNPCData[3].dialogue_1_evt_id, 29);

    const auto retained = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto delivered = tapes.questBit(early_quest_test::delivered);
    const auto nextOffer = tapes.questBit(early_quest_test::nextAssignment);
    const auto journal = tapes.questBit(early_quest_test::nextJournalEntry);
    const auto nextItem = tapes.totalItemCount(early_quest_test::nextLetter);
    const auto letter = tapes.custom([] { return dungeon_journey_test::count(early_quest_test::letter); });
    const auto gold = tapes.custom([] { return pParty->GetGold(); });
    const auto xp = tapes.custom(early_quest_test::experience);
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_1));
    test.stopTaping();
    EXPECT_EQ(delivered, tape(true));
    EXPECT_EQ(nextOffer, tape(false, true));
    EXPECT_EQ(journal, tape(false, true));
    EXPECT_EQ(letter, tape(0));
    EXPECT_EQ(nextItem, tape(0, 1));
    EXPECT_EQ(gold, tape(gold.front()));
    EXPECT_EQ(xp, tape(xp.front()));
    EXPECT_TRUE(ufs->read("saves/save000.mm8").str() == retained.str());
    journey_test::closeToGame(game);
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, false));
    EXPECT_TRUE(ufs->read("saves/save000.mm8.bak").str() == retained.str());
    const auto files = profileSaveFiles();
    game.goToMainMenu();
    EXPECT_TRUE(profileSaveFiles() == files);
}

GAME_TEST(MM8EarlyQuestProfile, DISABLED_VerifyImportedAssignment) {
    // Elgar's next assignment stays open after a relaunch and his repeat topic gives no second letter.
    const auto files = profileSaveFiles();
    ASSERT_NO_FATAL_FAILURE(early_quest_test::load(game));
    ASSERT_NO_FATAL_FAILURE(early_quest_test::recipient(game));
    ASSERT_EQ(pNPCStats->pNPCData[3].dialogue_1_evt_id, 29);
    const auto delivered = tapes.questBit(early_quest_test::delivered);
    const auto assignment = tapes.questBit(early_quest_test::nextAssignment);
    const auto journal = tapes.questBit(early_quest_test::nextJournalEntry);
    const auto nextItem = tapes.totalItemCount(early_quest_test::nextLetter);
    const auto gold = tapes.goldWord();
    const auto xp = tapes.custom(early_quest_test::experience);
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_1));
    test.stopTaping();
    EXPECT_EQ(delivered, tape(true));
    EXPECT_EQ(assignment, tape(true));
    EXPECT_EQ(journal, tape(true));
    EXPECT_EQ(nextItem, tape(1));
    EXPECT_EQ(gold, tape(gold.front()));
    EXPECT_EQ(xp, tape(xp.front()));
    EXPECT_TRUE(profileSaveFiles() == files);
}
