#include <charconv>
#include <string>
#include <vector>

#include "MM8BankTempleTestHelpers.h"
#include "MM8CampaignActionLedger.h"
#include "MM8ChestTestHelpers.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8DungeonJourneyTestHelpers.h"
#include "MM8QuestRepairsTestHelpers.h"
#include "Testing/Game/GameTest.h"
namespace earned250 {
inline std::vector<uint64_t> xp() {
    std::vector<uint64_t> result;
    for (const Character &c : pParty->pCharacters)
        result.push_back(c.experience);
    return result;
}
inline void load(EngineController &game) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto saved = journey_test::saved("save000.mm8");
    loadClassProfile(game, "save000.mm8");
    ASSERT_NO_FATAL_FAILURE(dungeon_journey_test::expectLoaded(*saved));
    ASSERT_EQ(pParty->pCharacters.size(), 5);
    ASSERT_NO_FATAL_FAILURE(dungeon_journey_test::requireOrdinaryWorld());
}
inline void done(std::initializer_list<std::pair<int, const char *>> records) {
    if (!::testing::Test::HasFailure())
        for (const auto &[id, text] : records)
            campaign250::record(id, text);
}
inline void speak(EngineController &game, int expected) {
    ASSERT_EQ(pNPCStats->pNPCData[speakingNpcId].dialogue_1_evt_id, expected);
    journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_1);
}
inline void elgar(EngineController &game) {
    journey_test::closeToGame(game);
    game.teleportTo(pMapTable->GetMapInfo("out02.odm"), {0, 0, 1000}, 0);
    game.goToGame();
    ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(59)]);
    ASSERT_NO_FATAL_FAILURE(standAtEventFace(game, 503));
    pressSpace(game);
    ASSERT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
    ASSERT_EQ(speakingNpcId, 3);
}
inline void house(EngineController &game, const char *map, int h, int door, int npc) {
    journey_test::closeToGame(game);
    ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, map, static_cast<HouseId>(h), door));
    ASSERT_NO_FATAL_FAILURE(journey_test::resident(game, npc));
}
inline void arion(EngineController &game) {
    journey_test::closeToGame(game);
    const MapId cove = pMapTable->GetMapInfo("d07.blv");
    if (engine->_currentLoadedMapId != cove) {
        ASSERT_NO_FATAL_FAILURE(quest_repairs_test::enterCove(game));
        game.pressGuiButton("Transition_Yes");
        game.tick();
        game.skipLoadingScreen();
        game.goToGame();
        ASSERT_EQ(engine->_currentLoadedMapId, cove);
    }
    ASSERT_NO_FATAL_FAILURE(quest_repairs_test::clickIndoorEvent(game, 201));
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    ASSERT_NO_FATAL_FAILURE(journey_test::resident(game, 4));
}
inline void stable(std::vector<uint64_t> before, int gold) {
    EXPECT_EQ(xp(), before);
    EXPECT_EQ(pParty->GetGold(), gold);
}
inline void checkpoint(EngineController &game, const char *label) {
    journey_test::closeToGame(game);
    ASSERT_NO_FATAL_FAILURE(dungeon_journey_test::checkpoint(game, label));
}
inline void lesson(EngineController &game, int member) {
    journey_test::closeToGame(game);
    journey_test::tap(game, static_cast<PlatformKey>(std::to_underlying(PlatformKey::KEY_DIGIT_1) + member));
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
    const auto &c = pParty->pCharacters[member];
    const int level = c.uLevel;
    const auto points = c.uSkillPoints;
    ASSERT_GE(c.experience, uint64_t(level) * (level + 1) / 2 * 1000);
    const auto before = xp();
    const auto gold = pParty->GetGold();
    const auto clock = pParty->GetPlayingTime();
    const auto civil = clock.toCivilTime();
    const int minutes = (civil.hour < 5 ? 5 - civil.hour : 29 - civil.hour) * 60 - civil.minute;
    const auto expected = clock + Duration::fromMinutes(minutes + 4 * 60 + 7 * 24 * 60);
    game.pressGuiButton("HouseDialogue_Option0");
    game.tick(2);
    EXPECT_EQ(c.uLevel, level + 1);
    EXPECT_EQ(c.uSkillPoints, points + (level + 1) / 10 + 5);
    EXPECT_EQ(xp(), before);
    EXPECT_EQ(pParty->GetGold(), gold - price);
    EXPECT_EQ(pParty->GetPlayingTime(), expected);
    // The retained party may carry native poison/disease. Paid training rests but does not cure those conditions.
    int healthDivisor = 1;
    if (c.conditions.has(CONDITION_ZOMBIE))
        healthDivisor = 2;
    else if (c.conditions.hasAny({CONDITION_POISON_SEVERE, CONDITION_DISEASE_SEVERE}))
        healthDivisor = 4;
    else if (c.conditions.hasAny({CONDITION_POISON_MEDIUM, CONDITION_DISEASE_MEDIUM}))
        healthDivisor = 3;
    else if (c.conditions.hasAny({CONDITION_POISON_WEAK, CONDITION_DISEASE_WEAK}))
        healthDivisor = 2;
    EXPECT_EQ(c.health, c.GetMaxHealth() / healthDivisor);
    journey_test::closeToGame(game);
}
}  // namespace earned250
GAME_TEST(MM8CampaignEarnedProfile, DISABLED_A_BlackmailOffer) {
    ASSERT_NO_FATAL_FAILURE(earned250::load(game));
    ASSERT_EQ(pParty->pCharacters[0].uLevel, 4);
    ASSERT_TRUE(pParty->_questBits[static_cast<QuestBit>(4)]);
    ASSERT_EQ(dungeon_journey_test::count(static_cast<ItemId>(742)), 0);
    const auto before = earned250::xp();
    const auto gold = pParty->GetGold();
    ASSERT_NO_FATAL_FAILURE(earned250::elgar(game));
    ASSERT_NO_FATAL_FAILURE(earned250::speak(game, 29));
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(9)]);
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(222)]);
    EXPECT_EQ(dungeon_journey_test::count(static_cast<ItemId>(742)), 1);
    earned250::stable(before, gold);
    ASSERT_NO_FATAL_FAILURE(earned250::speak(game, 29));
    EXPECT_EQ(dungeon_journey_test::count(static_cast<ItemId>(742)), 1);
    earned250::stable(before, gold);
    ASSERT_NO_FATAL_FAILURE(earned250::checkpoint(game, "blackmail-offered"));
    earned250::done({{1, "Native blackmail offer"}, {2, "Offer repeat cannot duplicate letter"}});
}
GAME_TEST(MM8CampaignEarnedProfile, DISABLED_B_BlackmailHandin) {
    ASSERT_NO_FATAL_FAILURE(earned250::load(game));
    ASSERT_TRUE(pParty->_questBits[static_cast<QuestBit>(9)]);
    ASSERT_EQ(dungeon_journey_test::count(static_cast<ItemId>(742)), 1);
    const auto before = earned250::xp();
    const auto gold = pParty->GetGold();
    ASSERT_NO_FATAL_FAILURE(earned250::arion(game));
    ASSERT_EQ(pNPCStats->pNPCData[4].dialogue_1_evt_id, 32);
    journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_1);
    EXPECT_EQ(dungeon_journey_test::count(static_cast<ItemId>(742)), 0);
    EXPECT_FALSE(pParty->_questBits[static_cast<QuestBit>(9)]);
    EXPECT_FALSE(pParty->_questBits[static_cast<QuestBit>(222)]);
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(10)]);
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(284)]);
    EXPECT_EQ(pNPCStats->pNPCData[4].dialogue_1_evt_id, 33);
    earned250::stable(before, gold);
    ASSERT_NO_FATAL_FAILURE(earned250::arion(game));
    journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_1);
    earned250::stable(before, gold);
    EXPECT_EQ(dungeon_journey_test::count(static_cast<ItemId>(742)), 0);
    ASSERT_NO_FATAL_FAILURE(earned250::checkpoint(game, "blackmail-handed"));
    earned250::done({{3, "Offered letter fresh process retention"}, {4, "Native Arion hand-in"}, {5, "Completed Arion replay no reward"}});
}
GAME_TEST(MM8CampaignEarnedProfile, DISABLED_C_BlackmailReward) {
    ASSERT_NO_FATAL_FAILURE(earned250::load(game));
    ASSERT_TRUE(pParty->_questBits[static_cast<QuestBit>(10)]);
    ASSERT_EQ(dungeon_journey_test::count(static_cast<ItemId>(742)), 0);
    auto expected = earned250::xp();
    for (auto &v : expected)
        v += 12000;
    const auto gold = pParty->GetGold();
    ASSERT_NO_FATAL_FAILURE(earned250::elgar(game));
    ASSERT_NO_FATAL_FAILURE(earned250::speak(game, 29));
    EXPECT_EQ(earned250::xp(), expected);
    EXPECT_EQ(pParty->GetGold(), gold);
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(24)]);
    EXPECT_FALSE(pParty->_questBits[static_cast<QuestBit>(284)]);
    for (const Character &c : pParty->pCharacters)
        EXPECT_TRUE(c._achievedAwardsBits[static_cast<AwardId>(3)]);
    ASSERT_NO_FATAL_FAILURE(earned250::speak(game, 29));
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(11)]);
    earned250::stable(expected, gold);
    ASSERT_NO_FATAL_FAILURE(earned250::speak(game, 29));
    earned250::stable(expected, gold);
    ASSERT_NO_FATAL_FAILURE(earned250::checkpoint(game, "alvar-report-earned"));
    earned250::done({{6, "Hand-in fresh process retention"}, {7, "Native blackmail report reward"}, {8, "Native Alvar report offer"}, {9, "Report repeat preserves reward"}});
}
GAME_TEST(MM8CampaignEarnedProfile, DISABLED_D_AlvarReport) {
    ASSERT_NO_FATAL_FAILURE(earned250::load(game));
    ASSERT_TRUE(pParty->_questBits[static_cast<QuestBit>(11)]);
    ASSERT_FALSE(pParty->pCharacters.activeIndexForRoster(4));  // Prevent unrelated earned Overdune return.
    auto expected = earned250::xp();
    for (auto &v : expected)
        v += 15000;
    const auto gold = pParty->GetGold();
    ASSERT_NO_FATAL_FAILURE(earned250::house(game, "out03.odm", 176, 197, 5));
    ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(59)]);
    ASSERT_EQ(pNPCStats->pNPCData[5].dialogue_1_evt_id, 41);
    journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_1);
    EXPECT_EQ(earned250::xp(), expected);
    EXPECT_EQ(pParty->GetGold(), gold + 2000);
    EXPECT_FALSE(pParty->_questBits[static_cast<QuestBit>(11)]);
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(12)]);
    EXPECT_EQ(pNPCStats->pNPCData[5].dialogue_1_evt_id, 42);
    journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_1);
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(25)]);
    EXPECT_EQ(pNPCStats->pNPCData[7].house, static_cast<HouseId>(177));
    EXPECT_EQ(pNPCStats->pNPCData[60].house, static_cast<HouseId>(177));
    earned250::stable(expected, gold + 2000);
    journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_1);
    earned250::stable(expected, gold + 2000);
    ASSERT_NO_FATAL_FAILURE(earned250::checkpoint(game, "witness-request-earned"));
    earned250::done({{10, "Alvar report fresh process retention"}, {11, "Native Bastian report reward"}, {12, "Native witness request moves owners"}, {13, "Witness request repeat stable"}});
}
GAME_TEST(MM8CampaignEarnedProfile, DISABLED_E_WitnessErrand) {
    ASSERT_NO_FATAL_FAILURE(earned250::load(game));
    ASSERT_TRUE(pParty->_questBits[static_cast<QuestBit>(25)]);
    ASSERT_EQ(pNPCStats->pNPCData[7].house, static_cast<HouseId>(177));
    ASSERT_EQ(pNPCStats->pNPCData[60].house, static_cast<HouseId>(177));
    const auto before = earned250::xp();
    const auto gold = pParty->GetGold();
    ASSERT_NO_FATAL_FAILURE(earned250::house(game, "out04.odm", 177, 11, 7));
    ASSERT_EQ(pNPCStats->pNPCData[7].dialogue_1_evt_id, 45);
    journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_1);
    EXPECT_EQ(pNPCStats->pNPCData[7].dialogue_1_evt_id, 46);
    journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_1);
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(61)]);
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(202)]);
    EXPECT_EQ(dungeon_journey_test::count(static_cast<ItemId>(603)), 1);
    earned250::stable(before, gold);
    journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_1);
    EXPECT_EQ(dungeon_journey_test::count(static_cast<ItemId>(603)), 1);
    earned250::stable(before, gold);
    ASSERT_NO_FATAL_FAILURE(earned250::checkpoint(game, "witness-errand-earned"));
    earned250::done({{14, "Moved witness fresh process retention"},
                     {15, "Relocated witness real room input"},
                     {16, "Native witness introduction changes topic"},
                     {17, "Native remains errand supplies603"},
                     {18, "Remains errand repeat stable"}});
}
GAME_TEST(MM8CampaignEarnedProfile, DISABLED_F_VerifyWitnessErrand) {
    ASSERT_NO_FATAL_FAILURE(earned250::load(game));
    ASSERT_TRUE(pParty->_questBits[static_cast<QuestBit>(61)]);
    EXPECT_EQ(dungeon_journey_test::count(static_cast<ItemId>(603)), 1);
    EXPECT_EQ(pNPCStats->pNPCData[7].dialogue_1_evt_id, 46);
    earned250::done({{19, "Witness errand ordinary file retained"}});
}
GAME_TEST(MM8CampaignEarnedProfile, DISABLED_G_EarnedLessons) {
    ASSERT_NO_FATAL_FAILURE(earned250::load(game));
    ASSERT_TRUE(pParty->_questBits[static_cast<QuestBit>(12)]);
    for (int lesson = 0; lesson < 21; ++lesson) {
        int member = -1;
        for (int i = 0; i < 5; ++i) {
            const auto &c = pParty->pCharacters[i];
            const uint64_t target = uint64_t(c.uLevel) * (c.uLevel + 1) / 2 * 1000;
            if (c.CanAct() && c.uLevel < 15 && c.experience >= target && (member < 0 || c.uLevel < pParty->pCharacters[member].uLevel))
                member = i;
        }
        ASSERT_GE(member, 0) << "Insufficient EARNED XP for21 lessons; do not inject XP";
        ASSERT_NO_FATAL_FAILURE(earned250::lesson(game, member));
        // A later failure invalidates the whole case in the receipt. No fixture XP/gold is supplied.
        if (!::testing::Test::HasFailure())
            campaign250::record(31 + lesson, fmt::format("Native paid earned lesson{} member{} level{}", lesson + 1, member + 1, pParty->pCharacters[member].uLevel));
    }
    ASSERT_NO_FATAL_FAILURE(earned250::checkpoint(game, "twenty-one-earned-lessons"));
}
// Eleven genuine native offers fill20..30 with NO item/quest/XP/gold prerequisites injected.
// Run after F and before G on earned clone (breadth cases still need separate ORIGINAL donor clones).
GAME_TEST(MM8CampaignEarnedProfile, DISABLED_H_ElevenNativeOffers) {
    ASSERT_NO_FATAL_FAILURE(earned250::load(game));
    struct Offer {
        const char *name, *map;
        int house, door, npc, event, quest, next;
    };
    constexpr Offer offers[] = {{"antidote", "out01.odm", 229, 21, 79, 177, 109, 178},
                                {"idol recovery", "out01.odm", 224, 11, 89, 182, 111, 183},
                                {"epidemic", "out01.odm", 241, 45, 78, 175, 101, 176},
                                {"Pure Speed recipe", "out01.odm", 230, 23, 88, 179, 113, 0},
                                {"Pure Luck recipe", "out03.odm", 325, 69, 99, 201, 115, 0},
                                {"Pure Endurance recipe", "out04.odm", 333, 21, 160, 210, 121, 212},
                                {"Pure Intellect recipe", "out06.odm", 374, 51, 185, 232, 123, 0},
                                {"Pure Personality recipe", "out07.odm", 393, 21, 232, 238, 125, 0},
                                {"Pure Accuracy recipe", "out08.odm", 401, 19, 124, 244, 133, 0},
                                {"dire wolf extermination", "out02.odm", 283, 461, 91, 184, 139, 186},
                                {"ogre extermination", "out03.odm", 327, 73, 123, 198, 129, 198}};
    for (size_t i = 0; i < std::size(offers); ++i) {
        const auto &o = offers[i];
        SCOPED_TRACE(o.name);
        ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(o.quest)]);
        const auto before = earned250::xp();
        const auto gold = pParty->GetGold();
        const auto cureCount = dungeon_journey_test::count(static_cast<ItemId>(373));
        ASSERT_NO_FATAL_FAILURE(earned250::house(game, o.map, o.house, o.door, o.npc));
        if (o.event == 175) {  // Hear real request174 first; no topic-table fixture.
            ASSERT_EQ(pNPCStats->pNPCData[o.npc].dialogue_1_evt_id, 174);
            journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_1);
        }
        ASSERT_EQ(pNPCStats->pNPCData[o.npc].dialogue_1_evt_id, o.event);
        journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_1);
        EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(o.quest)]);
        EXPECT_EQ(pNPCStats->pNPCData[o.npc].dialogue_1_evt_id, o.next);
        earned250::stable(before, gold);
        EXPECT_EQ(dungeon_journey_test::count(static_cast<ItemId>(373)), cureCount + (o.event == 175 ? 3 : 0));
        ASSERT_NO_FATAL_FAILURE(earned250::checkpoint(game, fmt::format("native-offer-{}", o.event).c_str()));
        if (!::testing::Test::HasFailure())
            campaign250::record(20 + i, fmt::format("Native {} offer", o.name));
    }
}

GAME_TEST(MM8CampaignEarnedProfile, DISABLED_I_VerifyEarnedLessons) {
    const auto before = Blob::copy(ufs->read("saves/save000.mm8"));
    ASSERT_NO_FATAL_FAILURE(earned250::load(game));
    for (const Character &member : pParty->pCharacters)
        EXPECT_EQ(member.uLevel, 9);
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(12)]);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), before.str());
}
