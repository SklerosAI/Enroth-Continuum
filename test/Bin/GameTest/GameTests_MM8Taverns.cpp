#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <charconv>
#include <cstdlib>
#include <ranges>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "Application/Game.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8BountyTestHelpers.h"
#include "MM8BankTempleTestHelpers.h"

#include "Engine/Graphics/Image.h"
#include "Engine/Localization.h"
#include "OffscreenCaptureForTest.h"

#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/MM8/MM8ArcomageRules.h"
#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8PersonalBuffs.h"
#include "Engine/PriceCalculator.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/Resources/ResourceManager.h"
#include "GUI/UI/UIRest.h"
#include "GUI/UI/UIGame.h"
#include "Utility/ScopeGuard.h"

static std::map<HouseId, std::string> authoredTaverns() {
    std::map<HouseId, std::string> result;
    for (MapId map : pMapTable->pInfos.indices()) {
        const std::string &file = pMapTable->pInfos[map].fileName;
        if (!file.ends_with(".odm"))
            continue;
        auto events = EvtProgram::load(engine->resources()->eventsData(file.substr(0, file.size() - 4) + ".evt"), GameTitle::MM8);
        for (auto trigger : events.enumerateTriggers(EVENT_SpeakInHouse)) {
            const auto house = events.instruction(trigger.eventId, trigger.eventStep).data.house_id;
            if (!mm8::isArcomageTavern(house))
                continue;
            const auto [found, inserted] = result.emplace(house, file);
            ASSERT_TRUE(inserted || found->second == file);
        }
    }
    return result;
}

static void checkTavernRest(EngineController &game, TestController &test, CommonTapeRecorder &tapes,
                            const std::function<void(const char *)> &capture = {}) {
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    bounty_test::recruitDeliveryCleric(game);
    engine->config->debug.NoDamage.setValue(true); // Explicit protection for late-map door placement, not a combat claim.
    if (capture)
        engine->config->debug.NoVideo.setValue(false);
    const auto routes = authoredTaverns();
    auto quads = tapes.hudQuads();
    auto texts = tapes.drawnTexts();
    test.startTaping();
    ASSERT_EQ(routes.size(), 11);
    bool subMinuteClock = false;
    for (int id = mm8::kFirstArcomageTavern; id <= mm8::kLastArcomageTavern; ++id) {
        SCOPED_TRACE(id);
        const auto house = static_cast<HouseId>(id);
        ASSERT_TRUE(routes.contains(house));
        pack_test::enterOutdoorHouse(game, routes.at(house), house);
        ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
        if (currentHouseNpc == -1) {
            const auto owner = std::ranges::find(houseNpcs, HOUSE_PROPRIETOR, &HouseNpcDesc::type);
            ASSERT_NE(owner, houseNpcs.end());
            game.pressGuiButton(fmt::format("House_Npc{}", owner - houseNpcs.begin()));
            game.tick();
        }
        ASSERT_EQ(houseNpcs[currentHouseNpc].type, HOUSE_PROPRIETOR);
        const auto option = std::ranges::find(pDialogueWindow->vButtons, "HouseDialogue_Option0", &GUIButton::id);
        ASSERT_NE(option, pDialogueWindow->vButtons.end());
        const auto &label = (*option)->label;
        const auto digit = std::ranges::find_if(label, [](char c) { return c >= '0' && c <= '9'; });
        ASSERT_NE(digit, label.end());
        int price = 0;
        const auto parsed = std::from_chars(&*digit, label.data() + label.size(), price);
        ASSERT_EQ(parsed.ec, std::errc());
        ASSERT_GT(price, 0);
        const bool show = capture && id == 111;
        const Time before = pParty->GetPlayingTime();
        const auto clock = before.toCivilTime();
        const auto gold = pParty->GetGold();
        const auto food = pParty->GetFood();
        subMinuteClock |= before.ticks() % Duration::fromMinutes(1).ticks() != 0;
        // Wound and funds fixtures isolate the room's restoration and charge in its paused native service.
        pParty->SetGold(10000);
        pParty->pCharacters[0].health = 1;
        pParty->pCharacters[1].health = 1;
        pParty->pCharacters[1].mana = 0;
        if (show) {
            ASSERT_NE(pMovie_Track, nullptr);
            capture("offer");
        }
        game.pressGuiButton("HouseDialogue_Option0");
        for (int frame = 0; frame < 8 && current_screen_type != SCREEN_REST; ++frame)
            game.tick();
        ASSERT_EQ(current_screen_type, SCREEN_REST);
        ASSERT_EQ(currentRestType, REST_HEAL);
        EXPECT_EQ(foodRequiredToRest, 0); // A paid native room supplies the meal, including in its rest display.
        ASSERT_GT(remainingRestTime, 0_ticks);
        EXPECT_EQ(pParty->GetGold(), 10000 - price);
        const Time plannedEnd = pParty->GetPlayingTime() + remainingRestTime;
        EXPECT_EQ(plannedEnd.toCivilTime().hour, 6);
        EXPECT_EQ(plannedEnd.toCivilTime().minute, 0);
        EXPECT_EQ(plannedEnd.toDays(), before.toDays() + (clock.hour >= 5));
        EXPECT_EQ((plannedEnd - before).ticks() % Duration::fromMinutes(1).ticks(), 0);
        if (id == mm8::kFirstArcomageTavern) {
            EXPECT_CONTAINS(quads.flatten(), (DrawnQuad{"restmain", {0, 0}}));
            for (int y : {190, 222, 254})
                EXPECT_TRUE(std::ranges::any_of(texts.flatten(), [y](const DrawnText &text) {
                    return text.position == Pointi(464, y) && text.text.find("\r078") != std::string::npos;
                }));
            EXPECT_EQ(pButton_RestUI_Exit->rect, Recti(362, 300, 185, 43));
            EXPECT_EQ(pButton_RestUI_Main->rect, Recti(60, 156, 272, 42));
            EXPECT_EQ(pButton_RestUI_WaitUntilDawn->rect, Recti(99, 240, 188, 30));
            EXPECT_EQ(pButton_RestUI_Wait1Hour->rect, Recti(99, 272, 188, 30));
            EXPECT_EQ(pButton_RestUI_Wait5Minutes->rect, Recti(99, 304, 188, 30));
            EXPECT_EQ(pButton_RestUI_Main->vTextures[1]->name(), "r8hu");
            EXPECT_EQ(rest_ui_sky_frame_current->size(), Sizei(444, 108));
            EXPECT_EQ(rest_ui_sky_frame_current->name().size(), 9); // Native TERRA plus four digits.
            // A real native Exit hit completes the paid rest; the old MM7 hit region misses this pixel.
            game.pressAndReleaseButton(BUTTON_LEFT, {454, 321});
            for (int frame = 0; frame < 8 && current_screen_type == SCREEN_REST; ++frame)
                game.tick();
            ASSERT_EQ(current_screen_type, SCREEN_GAME);
        }
        if (show)
            capture("resting");
        for (int frame = 0; frame < 200 && current_screen_type == SCREEN_REST && remainingRestTime; ++frame)
            game.tick();
        ASSERT_EQ(remainingRestTime, 0_ticks);
        if (show && current_screen_type == SCREEN_REST)
            capture("morning");
        game.goToGame();
        EXPECT_EQ(pParty->GetPlayingTime().toCivilTime().hour, 6);
        EXPECT_EQ(pParty->GetFood(), food);
        EXPECT_TRUE(pParty->pCharacters[0].CanAct());
        EXPECT_TRUE(pParty->pCharacters[1].CanAct());
        EXPECT_EQ(pParty->pCharacters[0].health, pParty->pCharacters[0].GetMaxHealth());
        EXPECT_EQ(pParty->pCharacters[1].health, pParty->pCharacters[1].GetMaxHealth());
        EXPECT_EQ(pParty->pCharacters[1].mana, pParty->pCharacters[1].GetMaxMana());
        pParty->SetGold(gold); // Restore the payment fixture before the next original venue.
    }
    EXPECT_TRUE(subMinuteClock);
    EXPECT_EQ(pParty->uNumDeaths, 0);
}

GAME_TEST(MM8Taverns, EveryAuthoredInnUsesNativeRoomClockWithoutMM7VenueShifts) {
    checkTavernRest(game, test, tapes);
}

GAME_TEST(MM8Taverns, DISABLED_NativeRoomClockCapture) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *stem = std::getenv("MM8_TAVERN_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    checkTavernRest(game, test, tapes, [&](const char *name) {
        const auto path = fmt::format("{}-{}.png", stem, name);
        ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
        writeOffscreenCapture(path.c_str(), drawOffscreenGameFrame(game, true));
    });
}

static std::vector<int> quoteNumbers(std::string_view text) {
    std::vector<int> result;
    for (const char *next = text.data(), *end = next + text.size(); next != end;) {
        if (*next < '0' || *next > '9') {
            ++next;
            continue;
        }
        int value = 0;
        const auto parsed = std::from_chars(next, end, value);
        ASSERT_EQ(parsed.ec, std::errc());
        result.push_back(value);
        next = parsed.ptr;
    }
    return result;
}

static void selectTavernProprietor(EngineController &game) {
    if (currentHouseNpc == -1) {
        const auto owner = std::ranges::find(houseNpcs, HOUSE_PROPRIETOR, &HouseNpcDesc::type);
        ASSERT_NE(owner, houseNpcs.end());
        game.pressGuiButton(fmt::format("House_Npc{}", owner - houseNpcs.begin()));
        game.tick();
    }
    ASSERT_EQ(houseNpcs[currentHouseNpc].type, HOUSE_PROPRIETOR);
}

static int originalFoodPrice(const HouseData &house, int merchant) {
    const auto &exe = mm8::executable();
    const float percent = std::bit_cast<float>(static_cast<uint32_t>(exe.i32(0x4EA9EC)));
    const float square = house.fPriceMultiplier * house.fPriceMultiplier; // Native spills the square to float.
    const int base = static_cast<int>(static_cast<long double>(square) * house.fPriceMultiplier * percent);
    return std::max(1, std::max(base * (100 - merchant) / 100, base / 3));
}

GAME_TEST(MM8Taverns, NativeFoodReferenceUsesOriginalMerchantRefillAndVoiceDispatch) {
    const auto &exe = mm8::executable();
    ASSERT_EQ(exe.u8(0x491F98), 0x8B); // Raw mastery multiplies the learned rank before actual rank and seven are added.
    EXPECT_EQ(exe.u8(0x491F9F), 0x48);
    EXPECT_EQ(exe.u8(0x491FA3), 0x0F);
    EXPECT_EQ(exe.u8(0x491FA4), 0xAF);
    EXPECT_EQ(exe.u8(0x491FA8), 0x8D);
    EXPECT_EQ(exe.u8(0x491FAB), 7);
    EXPECT_EQ(exe.i32(0x4B8D97), 0x4EA9EC); // Original food-price scale.
    EXPECT_EQ(exe.u8(0x4B90BD), 0xA3);
    EXPECT_EQ(exe.i32(0x4B90BE), 0xB214C8); // Successful purchase replaces food with the venue capacity.
    EXPECT_EQ(exe.u8(0x4B90BC), 3); // Successful food-purchase house speech.
    EXPECT_EQ(exe.u8(0x4B915A), 4); // Insufficient-gold house speech.
    EXPECT_EQ(exe.u8(0x4B9081), 67); // Packs-full character reaction.
}

GAME_TEST(MM8Taverns, GlamourAddsMerchantBonusOnceAtEachMasteryAndClearsWithoutChangingLearnedRank) {
    createClassProfileHero(game);
    auto &hero = pParty->pCharacters[0];
    const int reputation = currentLocationInfo().reputation;
    ScopeGuard restore([&] { currentLocationInfo().reputation = reputation; });
    currentLocationInfo().reputation = 0;
    // Learned ranks and long-lived Glamour are explicit fixtures, not trainer/spell acquisition claims.
    for (const auto &[skill, expected] : std::array{
            std::pair{CombinedSkillValue(), 13}, std::pair{CombinedSkillValue(8, MASTERY_NOVICE), 21},
            std::pair{CombinedSkillValue(8, MASTERY_EXPERT), 29}, std::pair{CombinedSkillValue(8, MASTERY_MASTER), 37},
            std::pair{CombinedSkillValue(8, MASTERY_GRANDMASTER), 100}}) {
        SCOPED_TRACE(expected);
        hero.setSkillValue(SKILL_MERCHANT, skill);
        auto &glamour = hero.mm8CharacterBuffs[CHARACTER_BUFF_MM8_GLAMOUR];
        ASSERT_TRUE(mm8::applyPersonalBuff(&glamour, pParty->GetPlayingTime() + Duration::fromDays(20), MASTERY_EXPERT, 6));
        EXPECT_EQ(PriceCalculator::playerMerchant(&hero), expected);
        EXPECT_EQ(hero.getSkillValue(SKILL_MERCHANT), skill);
        glamour.Reset();
        const int without = !skill ? 0 : skill.mastery() == MASTERY_GRANDMASTER ? 100 : skill.level() * std::to_underlying(skill.mastery()) + 7;
        EXPECT_EQ(PriceCalculator::playerMerchant(&hero), without);
        EXPECT_EQ(hero.getSkillValue(SKILL_MERCHANT), skill);
    }
}

static void checkTavernFood(EngineController &game, TestController &test, CommonTapeRecorder &tapes,
                            const std::function<void(const char *)> &capture = {}) {
    createClassProfileHero(game);
    bounty_test::recruitDeliveryCleric(game);
    const bool noDamage = engine->config->debug.NoDamage.value();
    const bool noVideo = engine->config->debug.NoVideo.value();
    ScopeGuard restore([&] {
        engine->config->debug.NoDamage.setValue(noDamage);
        engine->config->debug.NoVideo.setValue(noVideo);
    });
    engine->config->debug.NoDamage.setValue(true);
    if (capture)
        engine->config->debug.NoVideo.setValue(false);
    auto &hero = pParty->pCharacters[0];
    hero.setSkillValue(SKILL_MERCHANT, CombinedSkillValue(8, MASTERY_EXPERT));
    ASSERT_TRUE(mm8::applyPersonalBuff(&hero.mm8CharacterBuffs[CHARACTER_BUFF_MM8_GLAMOUR],
        pParty->GetPlayingTime() + Duration::fromDays(20), MASTERY_EXPERT, 6));
    const auto routes = authoredTaverns();
    ASSERT_EQ(routes.size(), 11);
    auto sounds = tapes.sounds();
    auto status = tapes.statusBar();
    test.startTaping();
    int sensitiveQuotes = 0;
    for (const auto &[house, map] : routes) {
        SCOPED_TRACE(std::to_underlying(house));
        pack_test::enterOutdoorHouse(game, map, house);
        selectTavernProprietor(game);
        ASSERT_EQ(&pParty->activeCharacter(), &hero);
        currentLocationInfo().reputation = 0; // Explicit per-map reputation fixture for the native price oracle.
        game.tick();
        const int capacity = houseTable[house].fPriceMultiplier;
        const int price = originalFoodPrice(houseTable[house], 29);
        sensitiveQuotes += price != originalFoodPrice(houseTable[house], 35); // The old multiplied Glamour changes this quote.
        const auto fill = std::ranges::find(pDialogueWindow->vButtons, "HouseDialogue_Option1", &GUIButton::id);
        ASSERT_NE(fill, pDialogueWindow->vButtons.end());
        EXPECT_EQ(quoteNumbers((*fill)->label), (std::vector<int>{capacity, price}));
        const auto time = pParty->GetPlayingTime();
        const auto health = hero.health;
        const auto mana = hero.mana;
        const auto exp = hero.experience;
        const auto clericHealth = pParty->pCharacters[1].health;
        const bool show = capture && std::to_underlying(house) == 111;
        pParty->SetFood(0);
        pParty->SetGold(price - 1);
        if (show)
            capture("offer");
        game.pressGuiButton("HouseDialogue_Option1");
        game.tick(2);
        EXPECT_EQ(pParty->GetGold(), price - 1);
        EXPECT_EQ(pParty->GetFood(), 0);
        EXPECT_EQ(status.back(), localization->str(LSTR_YOU_DONT_HAVE_ENOUGH_GOLD));
        EXPECT_EQ(current_screen_type, SCREEN_HOUSE);
        if (show)
            capture("refused");
        pParty->SetGold(price);
        game.pressGuiButton("HouseDialogue_Option1");
        game.tick(2);
        EXPECT_EQ(pParty->GetGold(), 0);
        EXPECT_EQ(pParty->GetFood(), capacity);
        const int room = houseAnimation(houseTable[house].uAnimationID).uRoomSoundId;
        EXPECT_CONTAINS(sounds.flatten(), static_cast<SoundId>(30000 + room * 100 + 3));
        EXPECT_CONTAINS(sounds.flatten(), static_cast<SoundId>(30000 + room * 100 + 4));
        if (show) {
            game.tick(160); // Let the prior two-second refusal message expire naturally before the filled capture.
            capture("filled");
        }
        for (int food : {capacity, capacity + 2}) {
            pParty->SetFood(food);
            game.pressGuiButton("HouseDialogue_Option1");
            game.tick(2);
            EXPECT_EQ(pParty->GetFood(), food);
            EXPECT_EQ(pParty->GetGold(), 0);
            EXPECT_EQ(status.back(), localization->str(LSTR_YOUR_PACKS_ARE_ALREADY_FULL));
        }
        EXPECT_EQ(pParty->GetPlayingTime(), time);
        EXPECT_EQ(hero.health, health);
        EXPECT_EQ(hero.mana, mana);
        EXPECT_EQ(hero.experience, exp);
        EXPECT_EQ(pParty->pCharacters[1].health, clericHealth);
        game.goToGame();
    }
    EXPECT_GT(sensitiveQuotes, 0);
}

GAME_TEST(MM8Taverns, FoodRefillAtEveryAuthoredInnUsesNativeGlamourQuoteAndRefusesFullPacksOrInsufficientGold) {
    checkTavernFood(game, test, tapes);
}

GAME_TEST(MM8Taverns, DISABLED_FoodPurchaseCapture) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *stem = std::getenv("MM8_TAVERN_FOOD_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    checkTavernFood(game, test, tapes, [&](const char *name) {
        const auto path = fmt::format("{}-{}.png", stem, name);
        ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
        writeOffscreenCapture(path.c_str(), drawOffscreenGameFrame(game, true));
    });
}

GAME_TEST(MM8Taverns, FoodBoughtAtATavernPaysForTheNextOutdoorRest) {
    // Food the party buys at a tavern is what the next rest outside eats, and that rest heals and takes eight hours.
    const HouseId tavern = static_cast<HouseId>(108); // Ravenshore's tavern, whose packs hold more than a new party carries.
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    const bool noActors = engine->config->debug.NoActors.value();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoActors.setValue(noActors));
    engine->config->debug.NoActors.setValue(true); // Without map actors no rest encounter can interrupt the rest.
    pack_test::enterOutdoorHouse(game, "out02.odm", tavern);
    ASSERT_NO_FATAL_FAILURE(selectTavernProprietor(game));
    const auto fill = std::ranges::find(pDialogueWindow->vButtons, "HouseDialogue_Option1", &GUIButton::id);
    ASSERT_NE(fill, pDialogueWindow->vButtons.end());
    const std::vector<int> quote = quoteNumbers((*fill)->label);
    ASSERT_EQ(quote.size(), 2);
    ASSERT_EQ(quote[0], 10);
    pParty->pCharacters[0].health = 1; // Wound fixture, so that the rest has something to heal.
    auto food = tapes.food();
    auto gold = tapes.gold();
    auto hp = charTapes.hp(0);
    auto hour = tapes.custom([] { return pParty->GetPlayingTime().toHours(); });
    test.startTaping();
    game.tick(); // The tavern dialogue, before the packs are filled.
    game.pressGuiButton("HouseDialogue_Option1");
    game.tick();
    game.goToGame();
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_REST);
    const int meal = foodRequiredToRest;
    ASSERT_GT(meal, 0);
    game.pressAndReleaseButton(BUTTON_LEFT, {190, 177});
    game.tick();
    for (int frame = 0; frame < 200 && remainingRestTime; ++frame) // The rest screen runs the clock in steps.
        game.tick();
    ASSERT_EQ(remainingRestTime, 0_ticks);
    game.goToGame();
    test.stopTaping();
    EXPECT_EQ(food, tape(7, 10, 10 - meal));
    EXPECT_EQ(gold, tape(200, 200 - quote[1]));
    EXPECT_EQ(hp.front(), 1);
    EXPECT_EQ(hp.back(), pParty->pCharacters[0].GetMaxHealth());
    EXPECT_EQ(hour.back() - hour.front(), 8);
}

GAME_TEST(MM8Taverns, EveryAuthoredInnRefusesARoomOneGoldShortAndRentsItForTheExactQuote) {
    // An inn refuses a room to a party one gold short of its quote and changes nothing. The exact quote rents the room,
    // and the party wakes at six with full hit and spell points and its packs untouched. MM8 inns serve no drinks.
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    bounty_test::recruitDeliveryCleric(game);
    const bool noDamage = engine->config->debug.NoDamage.value();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoDamage.setValue(noDamage));
    engine->config->debug.NoDamage.setValue(true); // Monsters near late-map doors could otherwise wound the party.
    const auto routes = authoredTaverns();
    ASSERT_EQ(routes.size(), 11);
    auto &knight = pParty->pCharacters[0];
    auto &cleric = pParty->pCharacters[1];
    const auto since = [](const auto &tape, size_t from) {
        return AccessibleVector<std::ranges::range_value_t<decltype(tape)>>(std::next(tape.begin(), from), tape.end());
    };
    auto goldTape = tapes.gold();
    auto foodTape = tapes.food();
    auto timeTape = tapes.time();
    auto screenTape = tapes.screen();
    auto statusTape = tapes.statusBar();
    auto soundsTape = tapes.sounds();
    auto knightHpTape = charTapes.hp(0);
    auto clericHpTape = charTapes.hp(1);
    auto clericMpTape = charTapes.mp(1);
    test.startTaping();
    for (const auto &[house, map] : routes) {
        SCOPED_TRACE(std::to_underlying(house));
        pack_test::enterOutdoorHouse(game, map, house);
        ASSERT_NO_FATAL_FAILURE(selectTavernProprietor(game));
        std::vector<std::string> labels;
        for (const GUIButton *button : pDialogueWindow->vButtons)
            if (button->id.starts_with("HouseDialogue_Option") && !button->label.empty())
                labels.push_back(button->label);
        ASSERT_EQ(labels.size(), 4);
        const std::vector<int> quote = quoteNumbers(labels[0]);
        ASSERT_EQ(quote.size(), 1);
        const int price = quote[0];
        ASSERT_GT(price, 0);
        EXPECT_EQ(labels[0], localization->format(LSTR_RENT_ROOM_FOR_D_GOLD, price));
        const std::vector<int> packs = quoteNumbers(labels[1]);
        ASSERT_EQ(packs.size(), 2);
        EXPECT_EQ(packs[0], static_cast<int>(houseTable[house].fPriceMultiplier));
        EXPECT_EQ(labels[1], localization->format(LSTR_FILL_PACKS_TO_D_DAYS_FOR_D_GOLD, packs[0], packs[1]));
        EXPECT_EQ(labels[2], localization->str(LSTR_LEARN_SKILLS));
        EXPECT_EQ(labels[3], localization->str(LSTR_PLAY_ARCOMAGE));
        pParty->SetGold(price - 1); // Purse fixture, one gold short of the quote.
        knight.health = 1; // Wound and drained-mana fixtures, so that a room has something to restore.
        cleric.health = 1;
        cleric.mana = 0;
        const int room = houseAnimation(houseTable[house].uAnimationID).uRoomSoundId;
        const SoundId rentSound = static_cast<SoundId>(30000 + room * 100 + std::to_underlying(HOUSE_SOUND_TAVERN_RENT_ROOM));
        const SoundId refusalSound = static_cast<SoundId>(30000 + room * 100 + std::to_underlying(HOUSE_SOUND_TAVERN_NOT_ENOUGH_GOLD));
        game.tick(); // The quote, before the click.
        const size_t from = goldTape.size() - 1;
        const size_t foodFrom = foodTape.size() - 1, timeFrom = timeTape.size() - 1, screenFrom = screenTape.size() - 1;
        const size_t statusFrom = statusTape.size() - 1, soundsFrom = soundsTape.size() - 1;
        const size_t knightFrom = knightHpTape.size() - 1, clericFrom = clericHpTape.size() - 1, manaFrom = clericMpTape.size() - 1;
        const auto gold = [&] { return since(goldTape, from); };
        const auto food = [&] { return since(foodTape, foodFrom); };
        const auto time = [&] { return since(timeTape, timeFrom); };
        const auto screen = [&] { return since(screenTape, screenFrom); };
        const auto status = [&] { return since(statusTape, statusFrom); };
        const auto sounds = [&] { return since(soundsTape, soundsFrom); };
        const auto knightHp = [&] { return since(knightHpTape, knightFrom); };
        const auto clericHp = [&] { return since(clericHpTape, clericFrom); };
        const auto clericMp = [&] { return since(clericMpTape, manaFrom); };
        game.pressGuiButton("HouseDialogue_Option0");
        game.tick(2); // The refusal, then the return to the inn's menu that it queues.
        EXPECT_EQ(gold(), tape(price - 1));
        EXPECT_EQ(food().size(), 1);
        EXPECT_EQ(time().size(), 1);
        EXPECT_EQ(screen(), tape(SCREEN_HOUSE));
        EXPECT_EQ(knightHp(), tape(1));
        EXPECT_EQ(clericHp(), tape(1));
        EXPECT_EQ(clericMp(), tape(0));
        EXPECT_EQ(status().back(), localization->str(LSTR_YOU_DONT_HAVE_ENOUGH_GOLD));
        EXPECT_CONTAINS(sounds().flatten(), refusalSound);
        EXPECT_MISSES(sounds().flatten(), rentSound);
        pParty->SetGold(price);
        game.pressGuiButton("HouseDialogue_Option0");
        for (int frame = 0; frame < 8 && current_screen_type != SCREEN_REST; ++frame)
            game.tick();
        ASSERT_EQ(current_screen_type, SCREEN_REST);
        for (int frame = 0; frame < 200 && remainingRestTime; ++frame) // The rest screen runs the clock in steps.
            game.tick();
        ASSERT_EQ(remainingRestTime, 0_ticks);
        game.goToGame();
        EXPECT_EQ(gold(), tape(price - 1, 0)); // The exact-quote purse is set and spent before a frame shows it.
        EXPECT_EQ(food().size(), 1); // A paid room supplies the meal.
        EXPECT_EQ(time().back().toCivilTime().hour, 6);
        EXPECT_CONTAINS(screen(), SCREEN_REST);
        EXPECT_EQ(screen().back(), SCREEN_GAME);
        EXPECT_EQ(knightHp().front(), 1);
        EXPECT_EQ(knightHp().back(), knight.GetMaxHealth());
        EXPECT_EQ(clericHp().back(), cleric.GetMaxHealth());
        EXPECT_EQ(clericMp().front(), 0);
        EXPECT_EQ(clericMp().back(), cleric.GetMaxMana());
        EXPECT_CONTAINS(sounds().flatten(), rentSound);
        EXPECT_EQ(std::ranges::count(sounds().flatten(), refusalSound), 1);
    }
    EXPECT_EQ(pParty->uNumDeaths, 0);
}

GAME_TEST(MM8Taverns, PacksFilledAtATavernLastFiveRestsAndEmptyPacksRefuseTheSixth) {
    // Packs a tavern fills last until the rests outside have eaten all of them. A rest with empty packs is refused,
    // and it heals nobody and passes no time.
    const HouseId tavern = static_cast<HouseId>(108); // Ravenshore's tavern, whose packs hold ten days.
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    const bool noActors = engine->config->debug.NoActors.value();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoActors.setValue(noActors));
    engine->config->debug.NoActors.setValue(true); // Without map actors no rest encounter can interrupt the rests.
    pack_test::enterOutdoorHouse(game, "out02.odm", tavern);
    ASSERT_NO_FATAL_FAILURE(selectTavernProprietor(game));
    auto &hero = pParty->pCharacters[0];
    auto food = tapes.food();
    auto time = tapes.time();
    auto hp = charTapes.hp(0);
    auto status = tapes.statusBar();
    auto speeches = tapes.speeches();
    test.startTaping();
    game.tick(); // The tavern dialogue, before the packs are filled.
    game.pressGuiButton("HouseDialogue_Option1");
    game.tick();
    game.goToGame();
    for (int rest = 0; rest < 5; ++rest) {
        SCOPED_TRACE(rest);
        game.pressAndReleaseKey(PlatformKey::KEY_R);
        game.tick();
        ASSERT_EQ(current_screen_type, SCREEN_REST);
        ASSERT_EQ(foodRequiredToRest, 2); // The ground outside the tavern takes two food a rest.
        game.pressAndReleaseButton(BUTTON_LEFT, {190, 177});
        game.tick();
        ASSERT_EQ(currentRestType, REST_HEAL);
        for (int frame = 0; frame < 200 && remainingRestTime; ++frame) // The rest screen runs the clock in steps.
            game.tick();
        ASSERT_EQ(remainingRestTime, 0_ticks);
        game.goToGame();
    }
    const Duration rested = time.back() - time.front();
    EXPECT_GE(rested, Duration::fromHours(40));
    EXPECT_LT(rested, Duration::fromHours(41)); // Plus the few seconds the walks between the rest screens take.
    EXPECT_EQ(food, tape(7, 10, 8, 6, 4, 2, 0));
    EXPECT_MISSES(status, localization->str(LSTR_YOU_DONT_HAVE_ENOUGH_FOOD_TO_REST));
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_REST);
    hero.health = 1; // Wound fixture, applied while the rest screen pauses the world.
    auto clock = tapes.time();
    auto restType = tapes.custom([] { return currentRestType; });
    game.tick(); // The rest screen, before the click.
    game.pressAndReleaseButton(BUTTON_LEFT, {190, 177});
    game.tick();
    EXPECT_EQ(restType, tape(REST_NONE));
    EXPECT_EQ(clock.size(), 1);
    EXPECT_EQ(food.back(), 0);
    EXPECT_EQ(hp.back(), 1);
    EXPECT_EQ(status.back(), localization->str(LSTR_YOU_DONT_HAVE_ENOUGH_FOOD_TO_REST));
    EXPECT_EQ(std::ranges::count(speeches.flatten(), SPEECH_NOT_ENOUGH_FOOD), 1);
}

static void checkMM8ConversationExit(EngineController &game, TestController &test, const TestMultiTape<DrawnLine> &lines,
                                     std::string_view id) {
    ASSERT_NE(pDialogueWindow, nullptr);
    const auto found = std::ranges::find(pDialogueWindow->vButtons, id, &GUIButton::id);
    ASSERT_NE(found, pDialogueWindow->vButtons.end());
    const GUIButton *button = *found;
    EXPECT_EQ(button->rect, MM8_DIALOGUE_EXIT_RECT);
    EXPECT_EQ(button->msg, UIMSG_Escape);
    ASSERT_EQ(button->vTextures.size(), 1);
    const RgbaImage &background = button->vTextures[0]->rgba();
    EXPECT_EQ(background.size(), MM8_DIALOGUE_EXIT_RECT.size());
    EXPECT_TRUE(std::ranges::all_of(background.pixels(), [](Color pixel) { return pixel.a == 255; }));
    test.startTaping();
    game.tick();
    test.stopTaping();
    ASSERT_GT(lines.size(), 0u);
    EXPECT_TRUE(std::ranges::any_of(lines.back(), [](const DrawnLine &line) {
        return line.text == localization->str(LSTR_EXIT_DIALOGUE) && MM8_DIALOGUE_EXIT_RECT.contains(line.position);
    }));
}

static void checkMM8DialogueComposition(EngineController &game, TestController &test, CommonTapeRecorder &tapes,
                                       const std::function<void(const std::string &)> &capture = {}) {
    auto lines = tapes.titleLines(); // One observer registration shared by every surface in this matrix.
    createClassProfileHero(game);
    engine->config->debug.NoDamage.setValue(true); // Explicit map-door protection; this exercises presentation/input.
    if (capture)
        engine->config->debug.NoVideo.setValue(false);
    // Open the actual authored opening greeting with the existing declared clock fixture.
    pParty->playing_time = Time::fromHours(10);
    for (int frame = 0; frame < 40 && current_screen_type != SCREEN_NPC_DIALOGUE; ++frame)
        game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
    ASSERT_EQ(speakingNpcId, 31);
    ASSERT_NO_FATAL_FAILURE(checkMM8ConversationExit(game, test, lines, "NpcDialogue_Exit"));
    for (const GUIButton *button : pDialogueWindow->vButtons) {
        if (!button->id.starts_with("NpcDialogue_Option") || button->label.empty())
            continue;
        EXPECT_GE(button->rect.y, SIDE_TEXT_BOX_BODY_TEXT_OFFSET);
        EXPECT_LE(button->rect.y + button->rect.h, 368);
    }
    if (capture)
        capture("street-npc");
    game.pressGuiButton("NpcDialogue_Exit");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);

    // Every native service composition with an authored outdoor door gets a representative.
    // MM8's bounty providers are house NPCs, not MM7 town-hall proprietors (covered below).
    constexpr std::array types = {HOUSE_TYPE_WEAPON_SHOP, HOUSE_TYPE_ARMOR_SHOP, HOUSE_TYPE_MAGIC_SHOP,
        HOUSE_TYPE_ALCHEMY_SHOP, HOUSE_TYPE_LIGHT_GUILD, HOUSE_TYPE_DARK_GUILD, HOUSE_TYPE_ELEMENTAL_GUILD,
        HOUSE_TYPE_SELF_GUILD, HOUSE_TYPE_TAVERN, HOUSE_TYPE_BANK, HOUSE_TYPE_TEMPLE, HOUSE_TYPE_STABLE,
        HOUSE_TYPE_BOAT, HOUSE_TYPE_TRAINING_GROUND};
    int visited = 0;
    for (HouseType type : types) {
        const auto venues = authoredVenues(type);
        if (venues.empty())
            continue; // An unused native type has no entry surface to claim as covered.
        SCOPED_TRACE(std::to_underlying(type));
        const auto &[house, map] = *venues.begin();
        // Choose the venue's native opening hour rather than bypassing its closed-door logic.
        pParty->playing_time = Time::fromHours(houseTable[house].uOpenTime);
        ASSERT_NO_FATAL_FAILURE(enterVenue(game, map, house));
        ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
        ASSERT_NO_FATAL_FAILURE(checkMM8ConversationExit(game, test, lines, "House_Exit"));
        for (const GUIButton *button : pDialogueWindow->vButtons) {
            if (!button->id.starts_with("HouseDialogue_Option") || button->label.empty())
                continue;
            EXPECT_GE(button->rect.y, SIDE_TEXT_BOX_BODY_TEXT_OFFSET);
            EXPECT_LE(button->rect.y + button->rect.h, 368);
        }
        if (capture)
            capture(fmt::format("service-{}", std::to_underlying(type)));
        game.pressGuiButton("House_Exit");
        game.tick(3);
        game.goToGame(); // Some houses back out of the proprietor before closing.
        ASSERT_EQ(current_screen_type, SCREEN_GAME);
        ++visited;
    }
    EXPECT_GE(visited, 10);
    ASSERT_NO_FATAL_FAILURE(bounty_test::enterProvider(game));
    ASSERT_NO_FATAL_FAILURE(checkMM8ConversationExit(game, test, lines, "House_Exit"));
    if (capture)
        capture("house-npc-bounty");
    game.pressGuiButton("House_Exit");
    game.tick(3);
    game.goToGame();
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
}

GAME_TEST(MM8DialogueLayout, NativeStreetAndEveryServiceHaveOpaqueLocalizedExitAndBoundedTopics) {
    checkMM8DialogueComposition(game, test, tapes);
}

GAME_TEST(MM8DialogueLayout, DISABLED_NativeStreetAndServiceCaptureMatrix) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *stem = std::getenv("MM8_DIALOGUE_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    checkMM8DialogueComposition(game, test, tapes, [&](const std::string &name) {
        const std::string path = fmt::format("{}-{}.png", stem, name);
        ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
        const RgbaImage frame = drawOffscreenGameFrame(game, true);
        // These two authored proprietors have a nonempty blue name at native y113. An option-scissor leak
        // previously clipped both to a bottom sliver despite the text observer seeing the full strings.
        if (name == "service-21" || name == "service-30") {
            int namePixels = 0;
            for (int y = 116; y < 132; ++y)
                for (int x = SIDE_TEXT_BOX_POS_X; x < SIDE_TEXT_BOX_POS_X + SIDE_TEXT_BOX_WIDTH; ++x) {
                    const Color pixel = frame[y][x];
                    if (pixel.b > 160 && pixel.g > 90 && pixel.r < 70)
                        ++namePixels;
                }
            EXPECT_GT(namePixels, 20) << name;
        }
        writeOffscreenCapture(path.c_str(), frame);
    });
}


GAME_TEST(MM8VideoOptions, NativeControlsDrawAndRouteGammaTogglesReturnAndEscape) {
    const int originalGamma = engine->config->graphics.Gamma.value();
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    game.moveMouse(0, 0);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_MENU);
    game.pressGuiButton("GameMenu_Controls");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_OPTIONS);
    auto quads = tapes.hudQuads();
    auto help = tapes.allGUIWindowsText();
    test.startTaping();
    game.pressGuiButton("Controls_Video");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_VIDEO_OPTIONS);
    ASSERT_NE(dynamic_cast<GUIWindow_GameVideoOptions *>(pGUIWindow_CurrentMenu.get()), nullptr);
    ASSERT_NE(gamma_preview_image, nullptr);
    EXPECT_EQ(gamma_preview_image->size(), Sizei(276, 174));
    ASSERT_EQ(pGUIWindow_CurrentMenu->vButtons.size(), 7u);
    const auto drawn = quads.flatten();
    for (const DrawnQuad &quad : {DrawnQuad{"optvid", {0, 0}}, DrawnQuad{"bl_brite", {69, 153}},
                                 DrawnQuad{"bl_prevu", {350, 153}}, DrawnQuad{"bt_rtrnu", {354, 386}}})
        EXPECT_TRUE(drawn.contains(quad)) << quad.texture;
    EXPECT_TRUE(help.flatten().contains(std::string(localization->str(LSTR_GAMMA_CONTROLS_THE_RELATIVE_BRIGHTNESS))));
    for (const GUIButton *button : pGUIWindow_CurrentMenu->vButtons) {
        EXPECT_TRUE(Recti(0, 0, 640, 480).contains(button->rect));
        for (GraphicsImage *texture : button->vTextures)
            EXPECT_GT(texture->width(), 8); // Reject missing-asset placeholder controls.
    }
    EXPECT_EQ(pBtn_SliderLeft->rect, Recti(65, 202, 17, 18));
    EXPECT_EQ(pBtn_SliderRight->rect, Recti(284, 202, 17, 18));
    // Every value is selected through its visible native cell; no config assignment substitutes for input.
    for (int level = 0; level < 10; ++level) {
        SCOPED_TRACE(level);
        game.pressAndReleaseButton(BUTTON_LEFT, {84 + 20 * level + 10, 211});
        game.tick(2);
        EXPECT_EQ(engine->config->graphics.Gamma.value(), level);
        ASSERT_NE(gamma_preview_image, nullptr);
        EXPECT_EQ(gamma_preview_image->size(), Sizei(276, 174));
        const std::string texture = level == 9 ? "convol00" : fmt::format("convol{}0", level + 1);
        EXPECT_TRUE(quads.flatten().contains(DrawnQuad{texture, {84 + 20 * level, 202}}));
    }
    game.pressGuiButton("Video_GammaIncrease");
    game.tick(2);
    EXPECT_EQ(engine->config->graphics.Gamma.value(), 9);
    game.pressGuiButton("Video_GammaDecrease");
    game.tick(2);
    EXPECT_EQ(engine->config->graphics.Gamma.value(), 8);
    game.pressAndReleaseButton(BUTTON_LEFT, {84, 211});
    game.tick(2);
    EXPECT_EQ(engine->config->graphics.Gamma.value(), 0);
    game.pressGuiButton("Video_GammaDecrease");
    game.tick(2);
    EXPECT_EQ(engine->config->graphics.Gamma.value(), 0);
    game.pressGuiButton("Video_GammaIncrease");
    game.tick(2);
    EXPECT_EQ(engine->config->graphics.Gamma.value(), 1);

    const auto toggle = [&](const char *id, const char *stem, int y, auto &setting) {
        const bool before = setting.value();
        const auto control = std::ranges::find(pGUIWindow_CurrentMenu->vButtons, std::string(id), &GUIButton::id);
        ASSERT_NE(control, pGUIWindow_CurrentMenu->vButtons.end());
        EXPECT_EQ((*control)->rect, Recti(65, y, 236, 25));
        game.pressGuiButton(id);
        game.tick(2);
        EXPECT_EQ(setting.value(), !before);
        EXPECT_TRUE(quads.flatten().contains(DrawnQuad{fmt::format("{}{}", stem, before ? "d" : "u"), {65, y}}));
        game.pressGuiButton(id);
        game.tick(2);
        EXPECT_EQ(setting.value(), before);
    };
    toggle("Video_BloodSplats", "bl_blsp", 354, engine->config->graphics.BloodSplats);
    toggle("Video_ColoredLights", "bl_colt", 383, engine->config->graphics.ColoredLights);
    toggle("Video_Tinting", "bl_tint", 411, engine->config->graphics.Tinting);
    test.stopTaping();
    game.pressGuiButton("Video_Return");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_MENU);
    game.pressGuiButton("GameMenu_Controls");
    game.tick(2);
    game.pressGuiButton("Controls_Video");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_VIDEO_OPTIONS);
    EXPECT_EQ(engine->config->graphics.Gamma.value(), 1);
    game.pressAndReleaseButton(BUTTON_LEFT, {84 + 20 * originalGamma + 10, 211});
    game.tick(2);
    EXPECT_EQ(engine->config->graphics.Gamma.value(), originalGamma);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_MENU);
    game.pressGuiButton("GameMenu_Resume");
    game.tick(2);
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
}
