#include <algorithm>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8BountyTestHelpers.h"

#include "Application/GameConfig.h"
#include "Engine/Engine.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8ServiceFeedback.h"
#include "Engine/Party.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Tables/HouseTable.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/UI/UIHouseEnums.h"
#include "GUI/UI/UIHouses.h"

#include "Utility/Exception.h"

static constexpr HouseId daggerWoundBank = static_cast<HouseId>(128);
static constexpr HouseId sanctum = static_cast<HouseId>(75);

static std::map<HouseId, std::string> authoredVenues(HouseType type) {
    // The houses of this type that an outdoor map's EVT opens, each with its map.
    std::map<HouseId, std::string> result;
    for (MapId map : pMapTable->pInfos.indices()) {
        const std::string &file = pMapTable->pInfos[map].fileName;
        if (!file.ends_with(".odm"))
            continue;
        auto events = EvtProgram::load(engine->resources()->eventsData(file.substr(0, file.size() - 4) + ".evt"), GameTitle::MM8);
        for (auto trigger : events.enumerateTriggers(EVENT_SpeakInHouse)) {
            const HouseId house = events.instruction(trigger.eventId, trigger.eventStep).data.house_id;
            if (std::to_underlying(house) > std::to_underlying(HOUSE_LAST))
                continue; // Ravenshore's throne room ending is a house past 2DEvents.txt.
            if (houseTable[house].uType == type)
                result.emplace(house, file);
        }
    }
    return result;
}

static std::vector<int> houseIds(const std::map<HouseId, std::string> &venues) {
    std::vector<int> result;
    for (const auto &[house, map] : venues)
        result.push_back(std::to_underlying(house));
    return result;
}

static void enterVenue(EngineController &game, std::string_view map, HouseId house) {
    // Presses Space at the venue's authored door and turns to its proprietor.
    pack_test::enterOutdoorHouse(game, map, house);
    if (currentHouseNpc == -1) {
        const auto owner = std::ranges::find(houseNpcs, HOUSE_PROPRIETOR, &HouseNpcDesc::type);
        ASSERT_NE(owner, houseNpcs.end());
        game.pressGuiButton(fmt::format("House_Npc{}", owner - houseNpcs.begin()));
        game.tick();
    }
    ASSERT_EQ(houseNpcs[currentHouseNpc].type, HOUSE_PROPRIETOR);
}

static void transfer(EngineController &game, DialogueId option, std::string_view amount) {
    // Picks Deposit or Withdraw, types the amount and confirms it with Enter.
    pack_test::pressHouseDialogue(game, option);
    for (char digit : amount) {
        game.pressAndReleaseKey(static_cast<PlatformKey>(std::to_underlying(PlatformKey::KEY_DIGIT_0) + digit - '0'));
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick(3);
}

static void heal(EngineController &game) {
    game.pressGuiButton("HouseDialogue_Option0");
    game.tick(2);
}

static void donate(EngineController &game) {
    game.pressGuiButton("HouseDialogue_Option1");
    game.tick(2);
}

static SoundId notEnoughGoldSound(HouseId house) {
    const int room = houseAnimation(houseTable[house].uAnimationID).uRoomSoundId;
    return static_cast<SoundId>(30000 + room * 100 + std::to_underlying(HOUSE_SOUND_GENERAL_NOT_ENOUGH_GOLD));
}

static std::string balanceLine(int balance) {
    return fmt::format("{}: {}", localization->str(LSTR_BALANCE), balance);
}

static bool hasted() {
    return pParty->pPartyBuffs[PARTY_BUFF_HASTE].Active();
}

static void restAtDaggerWoundTavern(EngineController &game) {
    // Rents a room at the Dagger Wound tavern and sleeps until the next dawn.
    for (const auto &[house, map] : authoredVenues(HOUSE_TYPE_TAVERN)) {
        if (pMapTable->GetMapInfo(map) != pMapTable->GetMapInfo("out01.odm"))
            continue;
        enterVenue(game, map, house);
        const auto day = pParty->GetPlayingTime().toDays();
        game.pressGuiButton("HouseDialogue_Option0"); // Rent a room.
        game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE); // Finish sleeping until the next dawn.
        game.tick();
        game.goToGame();
        ASSERT_EQ(pParty->GetPlayingTime().toDays(), day + 1);
        return;
    }
    throw Exception("No authored Dagger Wound tavern");
}

GAME_TEST(MM8BankTemple, EveryOutdoorBankMovesTypedGoldThroughOneAccount) {
    // Gold typed in at the Dagger Wound bank sits in one party account that every later outdoor bank pays out of.
    createClassProfileHero(game);
    engine->config->debug.NoDamage.setValue(true); // Monsters near late-map doors could otherwise wound the party.
    const auto banks = authoredVenues(HOUSE_TYPE_BANK);
    ASSERT_EQ(houseIds(banks), (std::vector<int>{128, 129, 130, 131}));
    ASSERT_TRUE(pParty->hasActiveCharacter());
    pParty->SetGold(150); // Purse fixture.
    auto gold = tapes.goldWord();
    auto bank = tapes.bankGoldWord();
    auto text = tapes.allGUIWindowsText();
    auto speeches = tapes.speeches();
    auto sounds = tapes.sounds();
    test.startTaping();
    game.tick(); // Record the initial state before input.
    for (const auto &[house, map] : banks) {
        SCOPED_TRACE(std::to_underlying(house));
        enterVenue(game, map, house);
        if (house == daggerWoundBank)
            transfer(game, DIALOGUE_BANK_PUT_GOLD, "150");
        else
            transfer(game, DIALOGUE_BANK_GET_GOLD, "50");
        game.goToGame();
    }
    EXPECT_EQ(gold, tape(150u, 0u, 50u, 100u, 150u));
    EXPECT_EQ(bank, tape(0u, 150u, 100u, 50u, 0u));
    for (int balance : {150, 100, 50})
        EXPECT_CONTAINS(text.flatten(), balanceLine(balance));
    EXPECT_EQ(std::ranges::count(speeches.flatten(), SPEECH_BANK_DEPOSIT), 1);
    for (const auto &[house, map] : banks)
        EXPECT_MISSES(sounds.flatten(), notEnoughGoldSound(house));
}

GAME_TEST(MM8BankTemple, OverdrawnTransfersMoveWhatIsThereAndEmptyOrZeroOnesMoveNothing) {
    // An MM8 bank said the party lacked gold on every overdraft, where MM8-Rel.exe says it only for an empty account.
    // A bank moves at most what the purse or account holds, and an empty source or a typed zero moves nothing.
    createClassProfileHero(game);
    enterVenue(game, authoredVenues(HOUSE_TYPE_BANK).at(daggerWoundBank), daggerWoundBank);
    ASSERT_NE(houseAnimation(houseTable[daggerWoundBank].uAnimationID).uRoomSoundId, 0);
    ASSERT_TRUE(pParty->hasActiveCharacter());
    pParty->SetGold(70); // Purse fixture.
    auto gold = tapes.goldWord();
    auto bank = tapes.bankGoldWord();
    auto time = tapes.time();
    auto speeches = tapes.speeches();
    auto sounds = tapes.sounds();
    test.startTaping();
    game.tick(); // Record the initial state before input.
    transfer(game, DIALOGUE_BANK_GET_GOLD, "100"); // The account is empty.
    EXPECT_EQ(std::ranges::count(sounds.flatten(), notEnoughGoldSound(daggerWoundBank)), 1);
    transfer(game, DIALOGUE_BANK_PUT_GOLD, "0");
    transfer(game, DIALOGUE_BANK_PUT_GOLD, "100"); // More than the purse holds.
    transfer(game, DIALOGUE_BANK_PUT_GOLD, "30"); // The purse is empty.
    transfer(game, DIALOGUE_BANK_GET_GOLD, "100"); // More than the account holds.
    EXPECT_EQ(gold, tape(70u, 0u, 70u));
    EXPECT_EQ(bank, tape(0u, 70u, 0u));
    EXPECT_EQ(time.size(), 1);
    EXPECT_EQ(std::ranges::count(speeches.flatten(), SPEECH_BANK_DEPOSIT), 1);
    EXPECT_EQ(std::ranges::count(sounds.flatten(), notEnoughGoldSound(daggerWoundBank)), 1);
}

GAME_TEST(MM8BankTemple, EveryOutdoorTempleHealsAWoundForItsOwnPrice) {
    // Each outdoor temple heals a wounded member for the price 2DEvents.txt gives it.
    createClassProfileHero(game);
    engine->config->debug.NoDamage.setValue(true); // Monsters near late-map doors could otherwise wound the party.
    const auto temples = authoredVenues(HOUSE_TYPE_TEMPLE);
    ASSERT_EQ(houseIds(temples), (std::vector<int>{74, 75, 76, 77, 78, 80}));
    auto &hero = pParty->pCharacters[0];
    pParty->SetGold(1000); // Purse fixture.
    auto gold = tapes.gold();
    auto health = charTapes.hp(0);
    auto sounds = tapes.sounds();
    test.startTaping();
    game.tick(); // Record the initial state before input.
    for (const auto &[house, map] : temples) {
        SCOPED_TRACE(std::to_underlying(house));
        enterVenue(game, map, house);
        hero.health = hero.GetMaxHealth() - 5; // Wound fixture, applied while the house pauses world updates.
        game.tick(); // Draw the updated healing offer before clicking it.
        heal(game);
        game.goToGame();
    }
    EXPECT_EQ(gold, tape(1000, 990, 965, 935, 905, 865, 815)); // 10, 25, 30, 30, 40 and 50 gold, in house order.
    EXPECT_EQ(health.size(), 13);
    EXPECT_EQ(health.minMax(), tape(hero.GetMaxHealth() - 5, hero.GetMaxHealth()));
    EXPECT_EQ(health.back(), hero.GetMaxHealth());
    EXPECT_EQ(std::ranges::count(sounds.flatten(), mm8::kTempleHealingSound), 6);
}

GAME_TEST(MM8BankTemple, DonationsCastHourOfPowerOnTheWeekdaysTurnCountedPerVisit) {
    // A donation casts Hour of Power once the member's earlier donations this visit reach the weekday number.
    createClassProfileHero(game);
    restAtDaggerWoundTavern(game);
    ASSERT_EQ(pParty->uCurrentDayOfMonth % 7, 1);
    const std::string map = authoredVenues(HOUSE_TYPE_TEMPLE).at(sanctum);
    enterVenue(game, map, sanctum);
    pParty->SetGold(75); // Purse fixture for three donations.
    using Donation = std::pair<int64_t, bool>;
    auto donations = tapes.custom([] { return Donation(pParty->GetGold(), hasted()); });
    auto reputation = tapes.reputation();
    test.startTaping();
    game.tick(); // Record the initial state before input.
    donate(game);
    game.goToGame();
    enterVenue(game, map, sanctum);
    donate(game);
    donate(game);
    EXPECT_EQ(donations, tape(Donation(75, false), Donation(50, false), Donation(25, false), Donation(0, false), Donation(0, true)));
    EXPECT_EQ(reputation.adjacentDeltas(), tape(-1, -1, -1));
}

GAME_TEST(MM8BankTemple, RefusedDonationKeepsPurseReputationBuffAndClock) {
    // A refused MM8 donation was silent, where MM8-Rel.exe plays the temple's not-enough-gold line.
    // Refusal changes nothing else, and paying the exact price afterwards is accepted.
    createClassProfileHero(game);
    enterVenue(game, authoredVenues(HOUSE_TYPE_TEMPLE).at(sanctum), sanctum);
    ASSERT_EQ(pParty->uCurrentDayOfMonth % 7, 0);
    ASSERT_NE(houseAnimation(houseTable[sanctum].uAnimationID).uRoomSoundId, 0);
    pParty->SetGold(24); // One short of the Sanctum's price.
    auto gold = tapes.gold();
    auto reputation = tapes.reputation();
    auto haste = tapes.custom(hasted);
    auto time = tapes.time();
    auto status = tapes.statusBar();
    auto speeches = tapes.speeches();
    auto sounds = tapes.sounds();
    test.startTaping();
    game.tick(); // Record the initial state before input.
    donate(game);
    EXPECT_EQ(std::ranges::count(sounds.flatten(), notEnoughGoldSound(sanctum)), 1);
    EXPECT_EQ(gold, tape(24));
    EXPECT_EQ(reputation.size(), 1);
    EXPECT_EQ(haste, tape(false));
    EXPECT_EQ(status.back(), localization->str(LSTR_YOU_DONT_HAVE_ENOUGH_GOLD));
    EXPECT_MISSES(speeches.flatten(), SPEECH_TEMPLE_DONATE);
    pParty->SetGold(25);
    game.tick(); // Record the exact-payment retry before it is spent.
    donate(game);
    EXPECT_EQ(gold, tape(24, 25, 0));
    EXPECT_EQ(reputation.adjacentDeltas(), tape(-1));
    EXPECT_EQ(haste, tape(false, true));
    EXPECT_EQ(time.size(), 1);
    EXPECT_EQ(status.back(), localization->str(LSTR_THANK_YOU));
    EXPECT_EQ(std::ranges::count(speeches.flatten(), SPEECH_TEMPLE_DONATE), 1);
    EXPECT_EQ(std::ranges::count(sounds.flatten(), notEnoughGoldSound(sanctum)), 1);
}
