#include <algorithm>
#include <array>
#include <charconv>
#include <string>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8BankTempleTestHelpers.h"
#include "MM8SystemsActionLedger.h"

#include "Engine/Data/HouseEnumFunctions.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8ClassRules.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Tables/HouseTable.h"
#include "GUI/GUIDialogues.h"
#include "GUI/UI/UICharacter.h"

namespace systems_training {
// Each novice skill is a new physical paid-acquisition contract. Previously tested Bow, Earth and Regeneration
// purchases are excluded. Rank/mastery upgrades and spellbook reading are different, already accepted contracts.
struct Learn {
    int id;
    int nativeSkill;
    int house;
    const char *map;
    int nativeClass;
    int price;
};
constexpr std::array lessons = {
    Learn{41, 0, 1, "out01.odm", 0, 500},
    Learn{42, 1, 1, "out01.odm", 4, 500},
    Learn{43, 2, 2, "out02.odm", 0, 500},
    Learn{44, 3, 1, "out01.odm", 4, 500},
    Learn{45, 4, 2, "out02.odm", 4, 500},
    Learn{46, 6, 1, "out01.odm", 2, 500},
    Learn{47, 8, 15, "out01.odm", 2, 500},
    Learn{48, 9, 15, "out01.odm", 0, 500},
    Learn{49, 10, 16, "out02.odm", 2, 500},
    Learn{50, 11, 17, "out03.odm", 4, 500},
    Learn{51, 12, 139, "out01.odm", 0, 500},
    Learn{52, 13, 139, "out01.odm", 0, 500},
    Learn{53, 14, 139, "out01.odm", 0, 500},
    Learn{54, 16, 141, "out03.odm", 2, 1000},
    Learn{55, 17, 141, "out03.odm", 2, 1000},
    Learn{56, 18, 141, "out03.odm", 2, 1000},
    Learn{57, 19, 142, "out07.odm", 2, 1250},
    Learn{58, 20, 143, "out06.odm", 0, 500},
    Learn{59, 24, 29, "out01.odm", 0, 500},
    Learn{60, 25, 74, "out01.odm", 0, 500},
    Learn{61, 26, 29, "out01.odm", 2, 500},
    Learn{62, 27, 89, "out01.odm", 2, 500},
    Learn{63, 28, 141, "out03.odm", 0, 1000},
    Learn{64, 29, 107, "out01.odm", 0, 500},
    Learn{65, 31, 107, "out01.odm", 0, 500},
    Learn{66, 34, 42, "out01.odm", 0, 500},
    Learn{67, 35, 89, "out01.odm", 2, 500},
    Learn{68, 37, 42, "out01.odm", 0, 500},
    Learn{69, 38, 139, "out01.odm", 0, 500}
};
constexpr std::array<size_t, 5> order = {7, 0, 49, 12, 28};
struct Owner {
    Class clazz;
    uint64_t xp;
    int level;
    int points;
    std::array<CombinedSkillValue, mm8::kSkillCount> skills;
    bool operator==(const Owner &) const = default;
};
std::vector<Owner> owners() {
    std::vector<Owner> result;
    for (size_t roster = 0; roster < pParty->pCharacters.rosterSize(); ++roster) {
        const auto &body = pParty->pCharacters.rosterAt(roster);
        Owner value{body.classType, body.experience, body.uLevel, body.uSkillPoints, {}};
        for (int native = 0; native < mm8::kSkillCount; ++native)
            value.skills[native] = body.getSkillValue(*mm8::engineSkill(native));
        result.push_back(value);
    }
    return result;
}
void prerequisites(size_t selected, int nativeClass) {
    pack_test::setOrder(order, selected); // Declared occupancy, not recruitment or earned progression.
    for (auto &member : pParty->pCharacters) {
        member.conditions.resetAll();
        member.health = member.GetMaxHealth();
        member.mana = member.GetMaxMana();
    }
    auto &hero = pParty->pCharacters[selected];
    hero.classType = *mm8::engineClass(nativeClass);
    hero.mm8ClassForm.reset(); // Native eligibility fixture, no promotion credit.
    hero.inventory.clear(); // Remove item-derived Merchant/skill bonuses from this selected prerequisite body.
    for (int native = 0; native < mm8::kSkillCount; ++native)
        hero.setSkillValue(*mm8::engineSkill(native), CombinedSkillValue::none());
    hero.health = hero.GetMaxHealth();
    hero.mana = hero.GetMaxMana();
}
void purchase(EngineController &game, const Learn &at, size_t selected) {
    SCOPED_TRACE(at.id);
    game.goToGame();
    prerequisites(selected, at.nativeClass);
    const auto skill = *mm8::engineSkill(at.nativeSkill);
    auto &hero = pParty->pCharacters[selected];
    ASSERT_GT(hero.maxSkillMastery(skill), MASTERY_NONE);
    if (at.house >= 139 && at.house <= 143)
        hero._achievedAwardsBits[membershipAwardForGuild(static_cast<HouseId>(at.house))] = true; // Declared access only.
    ASSERT_NO_FATAL_FAILURE(enterVenue(game, at.map, static_cast<HouseId>(at.house)));
    currentLocationInfo().reputation = 0; // Explicit neutral local reputation, not a Merchant-discount test.
    ASSERT_EQ(pParty->GetPartyReputation(), 0);
    ASSERT_EQ(pParty->activeCharacterIndex(), selected);
    ASSERT_EQ(hero.getSkillValue(skill), CombinedSkillValue::none());
    pack_test::pressHouseDialogue(game, DIALOGUE_LEARN_SKILLS);
    const DialogueId choice = learningDialogueForSkill(skill);
    const auto option = std::ranges::find_if(pDialogueWindow->vButtons, [choice](const GUIButton *button) {
        return button->msg == UIMSG_SelectProprietorDialogueOption && button->msg_param == std::to_underlying(choice);
    });
    ASSERT_NE(option, pDialogueWindow->vButtons.end());
    const std::string button = (*option)->id;
    const auto before = owners();
    const auto when = pParty->GetPlayingTime();
    const auto hp = hero.health;
    const auto mana = hero.mana;
    pParty->SetGold(at.price - 1); // Declared one-short purse; source supplies no skill or reward.
    game.pressGuiButton(button);
    game.tick();
    EXPECT_EQ(owners(), before);
    EXPECT_EQ(pParty->GetGold(), at.price - 1);
    EXPECT_EQ(pParty->GetPlayingTime(), when);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    pParty->SetGold(at.price); // Exact native column13 *500 fee, no Merchant or reputation adjustment.
    pack_test::pressHouseDialogue(game, choice);
    game.tick();
    auto learned = before;
    learned[order[selected]].skills[at.nativeSkill] = CombinedSkillValue::novice();
    EXPECT_EQ(owners(), learned);
    EXPECT_EQ(pParty->GetGold(), 0);
    EXPECT_EQ(pParty->GetPlayingTime(), when);
    EXPECT_EQ(hero.health, hp);
    EXPECT_EQ(hero.mana, mana);
    pParty->SetGold(at.price); // Surplus purse makes duplicate-payment detection observable.
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    EXPECT_FALSE(std::ranges::any_of(pDialogueWindow->vButtons, [choice](const GUIButton *candidate) {
        return candidate->msg == UIMSG_SelectProprietorDialogueOption && candidate->msg_param == std::to_underlying(choice) && candidate->rect.h > 0;
    }));
    EXPECT_EQ(owners(), learned);
    EXPECT_EQ(pParty->GetGold(), at.price);
    EXPECT_EQ(pParty->GetPlayingTime(), when);
    game.goToGame();
}

struct Band { int id; int target; int awarded; int nativeClass; };
constexpr std::array bands = {
    Band{70, 20, 7, 1},
    Band{71, 30, 8, 3},
    Band{72, 40, 9, 5},
    Band{73, 50, 10, 7},
    Band{74, 100, 15, 9},
    Band{75, 200, 25, 15}
};
int quotedPrice() {
    const auto button = std::ranges::find(pDialogueWindow->vButtons, "HouseDialogue_Option0", &GUIButton::id);
    if (button == pDialogueWindow->vButtons.end())
        throw Exception("Native high-level lesson has no offer");
    const std::string &label = (*button)->label;
    const auto end = label.find_last_of("0123456789");
    if (end == std::string::npos)
        throw Exception("Native high-level lesson has no quoted fee");
    const auto delimiter = label.find_last_not_of("0123456789", end);
    if (delimiter == std::string::npos)
        throw Exception("Native high-level lesson has no fee delimiter");
    int price = 0;
    const auto parsed = std::from_chars(label.data() + delimiter + 1, label.data() + end + 1, price);
    if (parsed.ec != std::errc() || price <= 0)
        throw Exception("Native high-level lesson quote is invalid");
    return price;
}
void pointBand(EngineController &game, const Band &band, size_t selected) {
    SCOPED_TRACE(band.id);
    game.goToGame();
    prerequisites(selected, band.nativeClass);
    auto &hero = pParty->pCharacters[selected];
    hero.uLevel = band.target - 1;
    hero.uSkillPoints = 13;
    hero.experience = uint64_t(band.target) * (band.target - 1) / 2 * 1000; // Exact prerequisite, not earned XP.
    pParty->SetGold(100000);
    // Native Shadowspire house93 admits training through200; new entry resets its shared weekly counters.
    ASSERT_NO_FATAL_FAILURE(enterVenue(game, "out06.odm", static_cast<HouseId>(93)));
    currentLocationInfo().reputation = 0;
    ASSERT_EQ(pParty->GetPartyReputation(), 0);
    ASSERT_EQ(pParty->activeCharacterIndex(), selected);
    game.tick(); // Render the quote from the explicit level/neutral-reputation prerequisites.
    const int nativeFee = (band.target - 1) * 30 * 2; // Native house93 Val30; promoted-class factor2.
    ASSERT_EQ(quotedPrice(), nativeFee);
    const auto before = owners();
    const auto gold = pParty->GetGold();
    const auto when = pParty->GetPlayingTime();
    const auto civil = when.toCivilTime();
    const int minutes = (civil.hour < 5 ? 5 - civil.hour : 29 - civil.hour) * 60 - civil.minute;
    const auto expectedTime = when + Duration::fromMinutes(minutes + 4 * 60 + 7 * 24 * 60);
    game.pressGuiButton("HouseDialogue_Option0");
    game.tick(2);
    auto trained = before;
    trained[order[selected]].level = band.target;
    trained[order[selected]].points += band.awarded;
    EXPECT_EQ(owners(), trained);
    EXPECT_EQ(pParty->GetGold(), gold - nativeFee);
    EXPECT_EQ(pParty->GetPlayingTime(), expectedTime);
    EXPECT_EQ(hero.health, hero.GetMaxHealth());
    EXPECT_EQ(hero.mana, hero.GetMaxMana());
    game.goToGame();
}
} // namespace systems_training

GAME_TEST(MM8SystemsTraining, NewNovicePurchasesAndHighLevelPointBandsUseNativeInput) {
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game)); // One initialization for all35 outcomes.
    engine->config->debug.NoDamage.setValue(true); // Explicit cross-map placement protection; no combat/travel credit.
    for (size_t index = 0; index < systems_training::lessons.size(); ++index) {
        const auto &row = systems_training::lessons[index];
        ASSERT_NO_FATAL_FAILURE(systems_training::purchase(game, row, index % systems_training::order.size()));
        if (!::testing::Test::HasFailure())
            systemsAction(row.id, fmt::format("Paid novice native skill{} house{}", row.nativeSkill, row.house));
    }
    for (size_t index = 0; index < systems_training::bands.size(); ++index) {
        const auto &row = systems_training::bands[index];
        ASSERT_NO_FATAL_FAILURE(systems_training::pointBand(game, row, index % systems_training::order.size()));
        if (!::testing::Test::HasFailure())
            systemsAction(row.id, fmt::format("Paid native level{} grants{} points", row.target, row.awarded));
    }
    systemsActionsComplete({41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58,
                            59, 60, 61, 62, 63, 64, 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75});
}
