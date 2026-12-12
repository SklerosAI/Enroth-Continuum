#include <charconv>
#include <string>

#include "Testing/Game/GameTest.h"
#include "MM8BankTempleTestHelpers.h"
#include "MM8ChestBulkTestHelpers.h"

#include "Engine/Localization.h"
#include "GUI/GUIButton.h"

namespace training_profile {

inline constexpr int initialGold = 100000;
inline constexpr int initialPoints = 3;
inline constexpr int experience = 55000; // Enough for 9->10 and 10->11, insufficient for 11->12 (66000).

inline void open(EngineController &game) {
    engine->config->debug.NoDamage.setValue(true); // Door placement/protection fixture; no combat/travel claim.
    enterVenue(game, "out02.odm", static_cast<HouseId>(90));
    ASSERT_EQ(window_SpeakInHouse->currentDialogue(), DIALOGUE_MAIN);
    ASSERT_EQ(pParty->activeCharacterIndex(), 0);
}

inline int quote() {
    const auto found = std::ranges::find(pDialogueWindow->vButtons, "HouseDialogue_Option0", &GUIButton::id);
    if (found == pDialogueWindow->vButtons.end())
        throw Exception("Continued training has no visible offer");
    const std::string offer = (*found)->label;
    const auto end = offer.find_last_of("0123456789");
    if (end == std::string::npos)
        throw Exception("Continued training offer has no price");
    const auto begin = offer.find_last_not_of("0123456789", end);
    int result = 0;
    if (begin == std::string::npos)
        throw Exception("Continued training offer has no price delimiter");
    const auto parsed = std::from_chars(offer.data() + begin + 1, offer.data() + end + 1, result);
    if (parsed.ec != std::errc() || result <= 0)
        throw Exception("Continued training has an invalid price");
    EXPECT_EQ(offer, localization->format(LSTR_TRAIN_TO_LEVEL_D_FOR_D_GOLD,
        pParty->pCharacters[0].uLevel + 1, result));
    return result;
}

inline void pressLesson(EngineController &game) {
    game.pressGuiButton("HouseDialogue_Option0");
    game.tick(2); // Consume the native queued Escape before a second option can be sent.
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    ASSERT_NE(window_SpeakInHouse, nullptr);
    ASSERT_EQ(window_SpeakInHouse->currentDialogue(), DIALOGUE_MAIN);
}

inline void paidLesson(EngineController &game) {
    const auto &hero = pParty->pCharacters[0];
    const auto level = hero.uLevel;
    const auto points = hero.uSkillPoints;
    const auto xp = hero.experience;
    const auto owned = chest_bulk::inventory(*pParty);
    const int price = quote(); // Pay the displayed offer, rather than recomputing the implementation's price.
    const auto gold = pParty->GetGold();
    const Time before = pParty->GetPlayingTime();
    const CivilTime civil = before.toCivilTime();
    // Independent native 05:00 dawn boundary; retain the sub-minute ticks while advancing a whole paid week.
    const int minutes = (civil.hour < 5 ? 5 - civil.hour : 29 - civil.hour) * 60 - civil.minute;
    const Time expected = before + Duration::fromMinutes(minutes + 4 * 60 + 7 * 24 * 60);
    ASSERT_GT(gold, price);
    pressLesson(game);
    EXPECT_EQ(hero.uLevel, level + 1);
    EXPECT_EQ(hero.uSkillPoints, points + (level + 1) / 10 + 5);
    EXPECT_EQ(hero.experience, xp);
    EXPECT_EQ(pParty->GetGold(), gold - price);
    EXPECT_EQ(pParty->GetPlayingTime(), expected);
    EXPECT_EQ(hero.health, hero.GetMaxHealth());
    EXPECT_EQ(hero.mana, hero.GetMaxMana());
    EXPECT_EQ(chest_bulk::inventory(*pParty), owned);
}

inline void refuseNextLesson(EngineController &game) {
    const auto &hero = pParty->pCharacters[0];
    ASSERT_EQ(hero.uLevel, 11);
    ASSERT_EQ(hero.experience, experience);
    const auto points = hero.uSkillPoints;
    const auto gold = pParty->GetGold();
    const auto time = pParty->GetPlayingTime();
    const auto owned = chest_bulk::inventory(*pParty);
    const auto hp = hero.health;
    const auto mp = hero.mana;
    pressLesson(game);
    EXPECT_EQ(hero.uLevel, 11);
    EXPECT_EQ(hero.experience, experience);
    EXPECT_EQ(hero.uSkillPoints, points);
    EXPECT_EQ(pParty->GetGold(), gold);
    EXPECT_EQ(pParty->GetPlayingTime(), time);
    EXPECT_EQ(chest_bulk::inventory(*pParty), owned);
    EXPECT_EQ(hero.health, hp);
    EXPECT_EQ(hero.mana, mp);
}

inline void retained(const Party &party, int level, int points) {
    const auto &hero = party.pCharacters[0];
    EXPECT_EQ(hero.classType, CLASS_MM8_KNIGHT);
    EXPECT_EQ(hero.uLevel, level);
    EXPECT_EQ(hero.uSkillPoints, points);
    EXPECT_EQ(hero.experience, experience);
    EXPECT_GT(party.GetGold(), 0);
    EXPECT_LT(party.GetGold(), initialGold);
    EXPECT_EQ(hero.health, hero.GetMaxHealth());
    EXPECT_EQ(hero.mana, hero.GetMaxMana());
}

} // namespace training_profile

GAME_TEST(MM8TrainingProfile, DISABLED_WriteProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    createClassProfileHero(game);
    auto &hero = pParty->pCharacters[0];
    // Declared progression/purse fixture before the first service. Neither continuation grants more XP or gold.
    hero.uLevel = 9;
    hero.experience = training_profile::experience;
    hero.uSkillPoints = training_profile::initialPoints;
    pParty->SetGold(training_profile::initialGold);
    training_profile::open(game);
    hero.health = hero.GetMaxHealth() - 3; // The paid lesson must also publish its native full-health refill.
    pParty->GetPlayingTime() = Time::fromDays(pParty->GetPlayingTime().toDays()) +
        Duration::fromHours(4) + Duration::fromMinutes(30) + 17_ticks;
    training_profile::paidLesson(game);
    training_profile::retained(*pParty, 10, training_profile::initialPoints + 6);
    game.goToGame();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    saveClassProfile(game, true);
    const auto saved = chest_bulk::saved("save000.mm8");
    training_profile::retained(saved->party(), 10, training_profile::initialPoints + 6);
    chest_bulk::expectLoadedParty(saved->party());
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8TrainingProfile, DISABLED_ContinueProfile) {
    const auto saved = chest_bulk::saved("save000.mm8");
    training_profile::retained(saved->party(), 10, training_profile::initialPoints + 6);
    const auto files = chest_bulk::files();
    loadClassProfile(game, "save000.mm8");
    chest_bulk::expectLoadedParty(saved->party());
    training_profile::open(game); // Genuine new visit after load, not retained in-memory training counters.
    training_profile::paidLesson(game);
    training_profile::retained(*pParty, 11, training_profile::initialPoints + 12);
    training_profile::refuseNextLesson(game); // No XP for another lesson: no fee, points, healing or extra week.
    game.goToGame();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    chest_bulk::expectFiles(files);
    chest_bulk::quicksave(game);
    const auto quick = chest_bulk::saved("quicksave0.mm8");
    training_profile::retained(quick->party(), 11, training_profile::initialPoints + 12);
    chest_bulk::expectLoadedParty(quick->party());
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), *files.at("saves/save000.mm8"));
}

GAME_TEST(MM8TrainingProfile, DISABLED_VerifyRetainedProfile) {
    const auto saved = chest_bulk::saved("quicksave0.mm8");
    training_profile::retained(saved->party(), 11, training_profile::initialPoints + 12);
    const auto files = chest_bulk::files();
    loadClassProfile(game, "quicksave0.mm8");
    chest_bulk::expectLoadedParty(saved->party());
    training_profile::open(game);
    training_profile::refuseNextLesson(game);
    game.goToGame();
    chest_bulk::expectFiles(files);
}
