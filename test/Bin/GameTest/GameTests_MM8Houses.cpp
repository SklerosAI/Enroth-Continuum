#include <algorithm>
#include <array>
#include <charconv>
#include <cstdlib>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8BountyTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Engine/Engine.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/MM8/MM8EventFeedback.h"
#include "Engine/MM8/MM8MapNotes.h"
#include "Engine/MM8/MM8ServiceRules.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Tables/IconFrameTable.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIWindow.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/Houses/Shops.h"

#include "Media/MediaPlayer.h"

static void createHero(EngineController &game, Class classType) {
    // Creates a one-member MM8 party of the given starting class and enters Dagger Wound Island.
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (int face = 0; face < 24 && pParty->pCharacters[0].classType != classType; face++) {
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    ASSERT_EQ(pParty->pCharacters[0].classType, classType);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_A, PlatformKey::KEY_T, PlatformKey::KEY_L, PlatformKey::KEY_A, PlatformKey::KEY_S}) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    game.pressGuiButton("PartyCreation_Skill0");
    game.tick();
    game.pressGuiButton("PartyCreation_Skill1");
    game.tick();
    while (CharacterCreation_GetUnspentAttributePointCount() > 0) {
        const int before = CharacterCreation_GetUnspentAttributePointCount();
        for (Attribute stat : allStatAttributes()) {
            game.pressGuiButton(fmt::format("PartyCreation_Plus{}", std::to_underlying(stat)));
            game.tick();
            if (CharacterCreation_GetUnspentAttributePointCount() < before)
                break;
        }
        ASSERT_LT(CharacterCreation_GetUnspentAttributePointCount(), before);
    }
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick(2);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

static constexpr HouseId herbalElixirs = static_cast<HouseId>(42);

static std::string alchemistStockKind(const Item &item) {
    // Names the kind of item in an alchemist's slot. MM8's recipes are items 700 to 731.
    if (item.itemId == ITEM_NULL)
        return "";
    if (item.itemId == ITEM_POTION_BOTTLE)
        return "bottle";
    if (std::to_underlying(item.itemId) >= 700 && std::to_underlying(item.itemId) <= 731)
        return "recipe";
    if (pItemTable->items[item.itemId].type == ITEM_TYPE_REAGENT)
        return "reagent";
    if (pItemTable->items[item.itemId].type == ITEM_TYPE_POTION)
        return "potion";
    return fmt::format("item {}", std::to_underlying(item.itemId));
}

static void enterHouse(EngineController &game, Vec3f doorstep, int yaw) {
    // Teleports in front of a Dagger Wound Island door and presses Space.
    game.teleportTo(pMapTable->GetMapInfo("out01.odm"), doorstep, yaw);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
}

static constexpr HouseId hissHut = static_cast<HouseId>(224); // Hiss lives there, and teaches nothing.
static constexpr HouseId thadinsHouse = static_cast<HouseId>(227); // Thadin, the Expert Leather teacher.

using MapNoteList = std::vector<std::tuple<int, int, int, std::string>>;

static MapNoteList mapNotes() {
    // Id, position and text of every note on the current outdoor map.
    MapNoteList result;
    const mm8::MapNotes notes(pOutdoor->mm8MapNotes);
    for (size_t i = 0; i < mm8::MapNotes::kCapacity; i++)
        if (notes.at(i).active)
            result.emplace_back(notes.at(i).id, notes.at(i).x, notes.at(i).y, notes.at(i).text);
    return result;
}

GAME_TEST(MM8Houses, Boat) {
    // Entering the Dagger Wound Island boat read MM7's route table and crashed.
    auto mapTape = tapes.map();
    auto goldTape = tapes.gold();
    auto dayTape = tapes.custom([] { return pParty->GetPlayingTime().toDays(); });
    createHero(game, CLASS_MM8_KNIGHT);
    test.startTaping();
    enterHouse(game, Vec3f(17000, 21554, 192), 0); // The Windling's dock.
    game.pressGuiButton("HouseDialogue_Option0"); // Four days to Ravenshore.
    game.skipLoadingScreen(); // The boat sails once the captain's farewell ends.
    EXPECT_EQ(mapTape, tape(pMapTable->GetMapInfo("out01.odm"), pMapTable->GetMapInfo("out02.odm")));
    EXPECT_EQ(goldTape, tape(200, 125)); // 50 gold times the Windling's 1.5.
    EXPECT_EQ(dayTape, tape(0, 4));
    EXPECT_EQ(pParty->pos, Vec3f(8609, -15609, 265));
    EXPECT_EQ(pParty->_viewYaw, 0);
}

GAME_TEST(MM8Houses, Alchemist) {
    // Herbal Elixirs stocked MM7's recipe numbers, which are other items in MM8, and reagents of MM7's treasure level.
    auto goldTape = tapes.gold();
    auto itemsTape = tapes.custom([] {
        std::vector<int> result;
        for (auto entry : pParty->pCharacters[0].inventory.entries())
            result.push_back(std::to_underlying(entry->itemId));
        return result;
    });
    auto stockTape = tapes.custom([] {
        std::vector<std::string> result;
        for (const Item &item : pParty->standartItemsInShops[herbalElixirs])
            result.push_back(alchemistStockKind(item));
        for (const Item &item : pParty->specialItemsInShops[herbalElixirs])
            result.push_back(alchemistStockKind(item));
        return result;
    });
    createHero(game, CLASS_MM8_KNIGHT);
    test.startTaping();
    enterHouse(game, Vec3f(5688, 9168, 736), 180); // Herbal Elixirs.
    game.pressGuiButton("HouseDialogue_Option0"); // Buy Standard.
    game.tick();
    const std::array<Item, 12> &shelf = pParty->standartItemsInShops[herbalElixirs];
    const auto reagent = std::ranges::find_if(shelf.begin() + 6, shelf.end(), [](const Item &item) { return item.GetValue() * 2 <= pParty->GetGold(); });
    ASSERT_NE(reagent, shelf.end());
    const int slot = reagent - shelf.begin();
    const ItemId bought = reagent->itemId;
    const int price = reagent->GetValue() * 2; // Herbal Elixirs sells at twice an item's value.
    // The bottom shelf stands six items 75 pixels apart on y=352.
    game.pressAndReleaseButton(BUTTON_LEFT, 40 + 75 * (slot - 6), 352 - shop_ui_items_in_store[slot]->height() / 2);
    game.tick();
    std::vector<std::string> stocked;
    stocked.insert(stocked.end(), 6, "bottle");
    stocked.insert(stocked.end(), 6, "reagent");
    stocked.insert(stocked.end(), 6, "recipe");
    stocked.insert(stocked.end(), 6, "potion");
    std::vector<std::string> sold = stocked;
    sold[slot] = "";
    EXPECT_EQ(stockTape, tape(std::vector<std::string>(24), stocked, sold));
    EXPECT_EQ(goldTape, tape(200, 200 - price));
    EXPECT_FALSE(std::ranges::contains(itemsTape.front(), std::to_underlying(bought)));
    EXPECT_TRUE(std::ranges::contains(itemsTape.back(), std::to_underlying(bought)));
}

GAME_TEST(MM8Houses, Training) {
    // MM8 training charged by MM7's class tiers, so a Troll paid three times the price.
    auto goldTape = tapes.gold();
    auto levelTape = charTapes.level(0);
    auto dayTape = tapes.custom([] { return pParty->GetPlayingTime().toDays(); });
    createHero(game, CLASS_MM8_TROLL);
    pParty->pCharacters[0].experience = 1000;
    test.startTaping();
    enterHouse(game, Vec3f(12872, 4680, 736), 90); // Rites of Passage.
    game.pressGuiButton("HouseDialogue_Option0"); // Train to level 2.
    game.tick();
    EXPECT_EQ(goldTape, tape(200, 190));
    EXPECT_EQ(levelTape, tape(1, 2));
    EXPECT_EQ(dayTape, tape(0, 8)); // A week of training, from the next dawn.
}

GAME_TEST(MM8Houses, TempleDonation) {
    // A donation at an MM8 temple ran MM7's reputation rules and cast nothing, where MM8-Rel.exe casts Hour of Power.
    auto goldTape = tapes.gold();
    auto reputationTape = tapes.reputation();
    auto hasteTape = tapes.custom([] { return pParty->pPartyBuffs[PARTY_BUFF_HASTE].Active(); });
    createHero(game, CLASS_MM8_KNIGHT);
    test.startTaping();
    enterHouse(game, Vec3f(9316, 9386, 1792), 0); // Mystic Medicine.
    game.pressGuiButton("HouseDialogue_Option1"); // Donate.
    game.tick(2);
    EXPECT_EQ(goldTape, tape(200, 190));
    EXPECT_EQ(reputationTape, tape(0, -1));
    EXPECT_EQ(hasteTape, tape(false, true));
}

GAME_TEST(MM8Houses, TavernRoom) {
    // An MM8 tavern room cost a gold too much with a discount, which MM7's rules take off the fractional price.
    auto goldTape = tapes.gold();
    auto reputationTape = tapes.reputation();
    auto dayTape = tapes.custom([] { return pParty->GetPlayingTime().toDays(); });
    createHero(game, CLASS_MM8_KNIGHT);
    test.startTaping();
    enterHouse(game, Vec3f(9316, 9386, 1792), 0); // Mystic Medicine, where a donation earns a reputation of -1.
    game.pressGuiButton("HouseDialogue_Option1"); // Donate.
    game.tick(2);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    enterHouse(game, Vec3f(2648, 11200, 736), 0); // The Grog and Grub.
    game.pressGuiButton("HouseDialogue_Option0"); // Rent a room.
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE); // Sleeps until morning.
    game.tick();
    EXPECT_EQ(goldTape, tape(200, 190, 188));
    EXPECT_EQ(dayTape, tape(0, 1));
    EXPECT_EQ(reputationTape, tape(0, -1));
}

GAME_TEST(MM8Houses, HouseScreenFillsTheView) {
    // A house movie hid its top rows under the top bar and left the world showing beside and below it.
    engine->config->debug.NoVideo.setValue(false);
    createHero(game, CLASS_MM8_KNIGHT);
    auto quadsTape = tapes.hudQuads();
    auto boundsTape = tapes.textBounds();
    test.startTaping();
    pack_test::enterOutdoorHouse(game, "out01.odm", thadinsHouse);
    ASSERT_NE(pMovie_Track, nullptr);
    const auto &quads = quadsTape.back();
    EXPECT_TRUE(quads.contains(DrawnQuad("", {8, 23}))); // The movie, 460x344, down to the base bar.
    EXPECT_TRUE(quads.contains(DrawnQuad("ib-8pxbar", {0, 21})));
    EXPECT_TRUE(quads.contains(DrawnQuad("topbar2", {0, 0})));
    EXPECT_FALSE(quads.contains([](const DrawnQuad &quad) { return quad.texture == "topbar"; }));
    // Thadin's greeting sits on the base bar.
    EXPECT_TRUE(boundsTape.back().contains([](const DrawnTextBounds &bounds) { return bounds.frame == Recti(0, 0, 468, 367); }));
}

GAME_TEST(MM8Houses, TeacherHouseGetsABluePin) {
    // Entering a teacher's house didn't pin it on the map.
    createHero(game, CLASS_MM8_KNIGHT);
    auto notesTape = tapes.custom([] { return mapNotes(); });
    auto quadsTape = tapes.hudQuads();
    test.startTaping();
    for (HouseId house : {hissHut, thadinsHouse, thadinsHouse}) {
        pack_test::enterOutdoorHouse(game, "out01.odm", house);
        game.goToGame();
    }
    game.pressGuiButton("Game_MapBook");
    game.tick();
    EXPECT_EQ(notesTape, tape(MapNoteList(), MapNoteList{{227, 12196, 12304, "Expert Leather"}})); // Where the party stood at the door.
    EXPECT_TRUE(quadsTape.back().contains(DrawnQuad("map-pin2", {349, 183})));
}

GAME_TEST(MM8Houses, KnownAutonoteIsSilent) {
    // A script that set an autonote the party already had played the reward sound again.
    createHero(game, CLASS_MM8_KNIGHT);
    pack_test::enterOutdoorHouse(game, "out01.odm", thadinsHouse);
    ASSERT_FALSE(pParty->hasAutonote(156));
    auto noteTape = tapes.custom([] { return pParty->hasAutonote(156); });
    auto soundsTape = tapes.sounds();
    auto speechesTape = tapes.speeches();
    test.startTaping();
    for (int click = 0; click < 2; click++) {
        pack_test::pressHouseDialogue(game, DIALOGUE_SCRIPTED_LINE_2); // Shamus Hollyfield, who notes down where he teaches.
        game.tick(); // A quiet frame keeps the two clicks' sounds apart on the tape.
    }
    EXPECT_EQ(noteTape, tape(true));
    EXPECT_EQ(soundsTape.flatten().count(mm8::kEventRewardSound), 1);
    EXPECT_EQ(speechesTape.flatten().count(SPEECH_AWARD_GOT), 1);
}

GAME_TEST(MM8Houses, TeacherConversationNotesTheTeacher) {
    // Talking to a teacher didn't note down where the teacher lives.
    createHero(game, CLASS_MM8_KNIGHT);
    const int id = pIconsFrameTable->animationId("spboost1");
    std::set<std::string> sparkleFrames;
    for (Duration time = 0_ticks; time < pIconsFrameTable->animationLength(id); time += 1_ticks)
        sparkleFrames.insert(pIconsFrameTable->animationFrame(id, time)->name());
    auto noteTape = tapes.custom([] { return pParty->hasAutonote(155); }); // Thadin teaches Expert Leather.
    auto soundsTape = tapes.sounds();
    auto speechesTape = tapes.speeches();
    auto quadsTape = tapes.hudQuads();
    test.startTaping();
    for (int visit = 0; visit < 2; visit++) {
        pack_test::enterOutdoorHouse(game, "out01.odm", thadinsHouse);
        game.goToGame();
    }
    EXPECT_EQ(noteTape, tape(false, true));
    EXPECT_EQ(soundsTape.flatten().count(mm8::kEventRewardSound), 1);
    EXPECT_EQ(speechesTape.flatten().count(SPEECH_AWARD_GOT), 1);
    EXPECT_TRUE(quadsTape.flatten().contains([&](const DrawnQuad &quad) {
        return sparkleFrames.contains(quad.texture) && quad.position == mm8HudPortraitPosition(0);
    }));
}

static void openTrainingHall(EngineController &game, std::string_view map, HouseId house) {
    pack_test::enterOutdoorHouse(game, map, house);
    if (currentHouseNpc == -1) {
        const auto owner = std::ranges::find(houseNpcs, HOUSE_PROPRIETOR, &HouseNpcDesc::type);
        ASSERT_NE(owner, houseNpcs.end());
        game.pressGuiButton(fmt::format("House_Npc{}", owner - houseNpcs.begin()));
        game.tick();
    }
    ASSERT_EQ(houseNpcs[currentHouseNpc].type, HOUSE_PROPRIETOR);
}

static std::string trainingOffer() {
    const auto button = std::ranges::find(pDialogueWindow->vButtons, "HouseDialogue_Option0", &GUIButton::id);
    if (button == pDialogueWindow->vButtons.end())
        throw Exception("No training offer");
    return (*button)->label;
}

static int trainingQuotedPrice() {
    const std::string offer = trainingOffer();
    const auto lastDigit = offer.find_last_of("0123456789");
    if (lastDigit == std::string::npos)
        throw Exception("Training offer has no price");
    const auto firstDigit = offer.find_last_not_of("0123456789", lastDigit);
    if (firstDigit == std::string::npos)
        throw Exception("Training offer has no price delimiter");
    int price = 0;
    const auto parsed = std::from_chars(offer.data() + firstDigit + 1, offer.data() + lastDigit + 1, price);
    if (parsed.ec != std::errc() || price <= 0)
        throw Exception("Training offer has an invalid price");
    return price;
}

static void trainSelectedMember(EngineController &game) {
    game.pressGuiButton("HouseDialogue_Option0");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
}

static void checkParallelTraining(EngineController &game, TestController &test, CommonTapeRecorder &tapes,
                                   const std::function<void(const char *)> &capture = {}) {
    // Original training uses whole minutes and shares each training week across the occupied party for this visit.
    createHero(game, CLASS_MM8_TROLL);
    bounty_test::recruitDeliveryCleric(game);
    if (capture)
        engine->config->debug.NoVideo.setValue(false);
    openTrainingHall(game, "out01.odm", static_cast<HouseId>(89));
    auto &hero = pParty->pCharacters[0];
    auto &cleric = pParty->pCharacters[1];
    // Explicit progression, wounds, clock and balance fixtures isolate the native training transaction.
    for (auto &member : pParty->pCharacters) {
        member.uLevel = 1;
        member.experience = 3000;
        member.health = 1;
        member.mana = 0;
    }
    pParty->SetGold(100);
    pParty->GetPlayingTime() = Time::fromDays(pParty->GetPlayingTime().toDays()) +
        Duration::fromHours(11) + Duration::fromMinutes(37) + 17_ticks;
    const Time before = pParty->GetPlayingTime();
    const auto points = std::array{hero.uSkillPoints, cleric.uSkillPoints};
    const auto food = pParty->GetFood();
    auto levels = tapes.custom([] {
        std::vector<int> result;
        for (const auto &member : pParty->pCharacters)
            result.push_back(member.uLevel);
        return result;
    });
    auto times = tapes.custom([] { return pParty->GetPlayingTime(); });
    auto text = tapes.allGUIWindowsText();
    test.startTaping();
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
    game.tick();
    EXPECT_TRUE(text.back().contains(localization->format(LSTR_TRAIN_TO_LEVEL_D_FOR_D_GOLD, 2, 10)));
    EXPECT_TRUE(text.back().contains(localization->str(LSTR_LEARN_SKILLS)));
    if (capture)
        capture("offer");
    trainSelectedMember(game);
    const Time firstWeek = before + Duration::fromMinutes(11363);
    EXPECT_EQ(pParty->GetPlayingTime(), firstWeek);
    EXPECT_EQ(pParty->GetPlayingTime().toCivilTime().hour, 9);
    EXPECT_EQ(pParty->GetPlayingTime().toDurationSinceSilence().ticks() % Duration::fromMinutes(1).ticks(), 17);
    EXPECT_EQ(hero.uSkillPoints, points[0] + 5);
    EXPECT_EQ(hero.health, hero.GetMaxHealth());
    EXPECT_EQ(cleric.health, cleric.GetMaxHealth());
    if (capture)
        capture("trained");
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_2);
    game.tick();
    const int companionFirstPrice = trainingQuotedPrice();
    trainSelectedMember(game);
    EXPECT_EQ(pParty->GetPlayingTime(), firstWeek);
    EXPECT_EQ(cleric.uSkillPoints, points[1] + 5);
    EXPECT_EQ(pParty->GetGold(), 90 - companionFirstPrice);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
    game.tick();
    const int heroSecondPrice = trainingQuotedPrice();
    trainSelectedMember(game);
    const Time secondWeek = firstWeek + Duration::fromDays(8);
    EXPECT_EQ(pParty->GetPlayingTime(), secondWeek);
    EXPECT_EQ(hero.uSkillPoints, points[0] + 10);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_2);
    game.tick();
    const int companionSecondPrice = trainingQuotedPrice();
    trainSelectedMember(game);
    EXPECT_EQ(pParty->GetPlayingTime(), secondWeek);
    EXPECT_EQ(pParty->GetGold(), 90 - companionFirstPrice - heroSecondPrice - companionSecondPrice);
    EXPECT_EQ(pParty->GetFood(), food);
    EXPECT_EQ(levels, tape({1, 1}, {2, 1}, {2, 2}, {3, 2}, {3, 3}));
    EXPECT_EQ(times, tape(before, firstWeek, secondWeek));
    if (capture)
        capture("party");
}

GAME_TEST(MM8Training, NativeMinuteClockAndParallelMemberWeeks) {
    checkParallelTraining(game, test, tapes);
}

GAME_TEST(MM8Training, AuthoredHallQuotesChargeExactlyAndRefuseExperienceGoldAndCap) {
    // Every original outdoor training hall accepts its displayed price and rejects incomplete prerequisites atomically.
    createHero(game, CLASS_MM8_TROLL);
    engine->config->debug.NoDamage.setValue(true); // Protection and door placement are fixtures, not walked acquisition.
    std::map<HouseId, std::string> halls;
    for (MapId map : pMapTable->pInfos.indices()) {
        const auto &file = pMapTable->pInfos[map].fileName;
        if (!file.ends_with(".odm"))
            continue;
        auto events = EvtProgram::load(engine->resources()->eventsData(file.substr(0, file.size() - 4) + ".evt"), GameTitle::MM8);
        for (auto trigger : events.enumerateTriggers(EVENT_SpeakInHouse)) {
            const HouseId house = events.instruction(trigger.eventId, trigger.eventStep).data.house_id;
            if (houseTable[house].uType == HOUSE_TYPE_TRAINING_GROUND)
                halls.emplace(house, file);
        }
    }
    ASSERT_EQ(halls.size(), 5);
    for (const auto &[house, map] : halls) {
        SCOPED_TRACE(std::to_underlying(house));
        openTrainingHall(game, map, house);
        auto &hero = pParty->pCharacters[0];
        hero.uLevel = 1;
        hero.experience = 999;
        pParty->SetGold(10000);
        game.tick();
        const Time before = pParty->GetPlayingTime();
        const auto points = hero.uSkillPoints;
        trainSelectedMember(game);
        EXPECT_EQ(hero.uLevel, 1);
        EXPECT_EQ(hero.uSkillPoints, points);
        EXPECT_EQ(pParty->GetGold(), 10000);
        EXPECT_EQ(pParty->GetPlayingTime(), before);
        hero.experience = 1000;
        game.tick();
        const std::string offer = trainingOffer();
        const int price = trainingQuotedPrice();
        EXPECT_EQ(offer, localization->format(LSTR_TRAIN_TO_LEVEL_D_FOR_D_GOLD, 2, price));
        pParty->SetGold(price - 1);
        trainSelectedMember(game);
        EXPECT_EQ(hero.uLevel, 1);
        EXPECT_EQ(pParty->GetGold(), price - 1);
        EXPECT_EQ(pParty->GetPlayingTime(), before);
        pParty->SetGold(price);
        trainSelectedMember(game);
        EXPECT_EQ(hero.uLevel, 2);
        EXPECT_EQ(hero.uSkillPoints, points + 5);
        EXPECT_EQ(pParty->GetGold(), 0);
        EXPECT_GT(pParty->GetPlayingTime(), before);
        const Time after = pParty->GetPlayingTime();
        hero.uLevel = mm8::serviceRules().trainingMaxLevels.at(std::to_underlying(house));
        hero.experience = 1000000000;
        pParty->SetGold(10000);
        trainSelectedMember(game);
        EXPECT_EQ(hero.uLevel, mm8::serviceRules().trainingMaxLevels.at(std::to_underlying(house)));
        EXPECT_EQ(pParty->GetGold(), 10000);
        EXPECT_EQ(pParty->GetPlayingTime(), after);
    }
}

GAME_TEST(MM8Training, ReentryResetsWeeksAndTenthLevelGrantsSixSkillPoints) {
    // Leaving a training hall starts a new paid week, and native level ten grants six skill points.
    createHero(game, CLASS_MM8_TROLL);
    openTrainingHall(game, "out02.odm", static_cast<HouseId>(90));
    auto &hero = pParty->pCharacters[0];
    hero.uLevel = 9;
    hero.experience = 45000;
    pParty->SetGold(10000);
    pParty->GetPlayingTime() = Time::fromDays(pParty->GetPlayingTime().toDays()) +
        Duration::fromHours(4) + Duration::fromMinutes(30) + 17_ticks;
    const auto points = hero.uSkillPoints;
    const Time before = pParty->GetPlayingTime();
    trainSelectedMember(game);
    EXPECT_EQ(hero.uLevel, 10);
    EXPECT_EQ(hero.uSkillPoints, points + 6);
    const Time after = before + Duration::fromMinutes(10350);
    EXPECT_EQ(pParty->GetPlayingTime(), after);
    openTrainingHall(game, "out02.odm", static_cast<HouseId>(90));
    hero.experience = 55000;
    const Time reentered = pParty->GetPlayingTime();
    EXPECT_EQ(reentered.toCivilTime().hour, 9);
    EXPECT_EQ(reentered.toCivilTime().minute, 0);
    trainSelectedMember(game);
    EXPECT_EQ(hero.uLevel, 11);
    EXPECT_EQ(hero.uSkillPoints, points + 12);
    EXPECT_EQ(pParty->GetPlayingTime(), reentered + Duration::fromDays(8));
}

GAME_TEST(MM8Training, DISABLED_TrainingCapture) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *stem = std::getenv("MM8_TRAINING_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    checkParallelTraining(game, test, tapes, [&](const char *name) {
        const auto path = fmt::format("{}-{}.png", stem, name);
        ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
        writeOffscreenCapture(path.c_str(), drawOffscreenGameFrame(game, true));
    });
}
