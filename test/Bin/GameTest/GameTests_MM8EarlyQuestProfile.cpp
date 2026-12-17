#include <charconv>
#include <cstdint>
#include <string>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8BankTempleTestHelpers.h"
#include "MM8DungeonJourneyTestHelpers.h"

namespace early_quest_test {

constexpr ItemId letter = static_cast<ItemId>(741);
constexpr QuestBit offered = static_cast<QuestBit>(3);
constexpr QuestBit delivered = static_cast<QuestBit>(4);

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
    // Elgar's location number labels the indoor guild, not a SpeakInHouse door. Pick its original actor.
    game.goToGame();
    const MapId guild = pMapTable->GetMapInfo("d09.blv");
    game.teleportTo(guild, {320, -1290, 513}, 90);
    game.goToGame();
    const auto actor = std::ranges::find(pActors, 3, &Actor::npcId);
    ASSERT_NE(actor, pActors.end());
    const int id = actor->id;
    const Vec3f center = actor->pos;
    for (Vec3f offset : {Vec3f(-150, 0, 0), Vec3f(150, 0, 0), Vec3f(0, -150, 0), Vec3f(0, 150, 0)}) {
        Vec3f stand = center + offset;
        int sector = 0;
        stand.z = GetIndoorFloorZ(stand + Vec3f(0, 0, 40), &sector);
        if (stand.z == -30000)
            continue;
        const int yaw = std::lround(std::atan2(-offset.y, -offset.x) * 180 / std::numbers::pi);
        game.teleportTo(guild, stand, yaw);
        try {
            game.pointMouseAtActor(id);
            game.pressAndReleaseButton(BUTTON_LEFT);
            game.tick();
        } catch (const Exception &) {
            continue; // Another bounded placement side can expose the original actor without replacing it.
        }
        if (current_screen_type == SCREEN_NPC_DIALOGUE && speakingNpcId == 3)
            return;
        game.goToGame();
    }
    throw Exception("No checkpoint placement reached native guild NPC 3");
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
    test.startTaping();
    game.tick();
    journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_1);
    EXPECT_EQ(owned, tape(0, 1));
    EXPECT_EQ(gold, tape(initialGold));
    EXPECT_EQ(xp, tape(initialExperience));
    test.stopTaping();
    EXPECT_TRUE(pParty->_questBits[offered]);
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(221)]);
    journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_1); // Native repeat reply must not issue another letter.
    EXPECT_EQ(dungeon_journey_test::count(letter), 1);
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
