#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <ranges>
#include <functional>
#include <map>
#include <string>

#include "Testing/Game/GameTest.h"
#include "MM8BountyTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/MM8/MM8ArcomageRules.h"
#include "Engine/Resources/ResourceManager.h"
#include "GUI/UI/UIRest.h"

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
