#include <algorithm>
#include <array>
#include <cstdlib>
#include <functional>
#include <vector>
#include <string>

#include "Testing/Game/GameTest.h"
#include "MM8GFPresentationTestHelpers.h"
#include "OffscreenCaptureForTest.h"
#include "Engine/MM8/MM8PersonalBuffs.h"
#include "Engine/Snapshots/MM8CharacterBuffs.h"
#include "GUI/MM8HudLayout.h"
#include "Utility/ScopeGuard.h"

namespace {
struct View { Duration duration; bool fixed; const char *name; };
std::string unit(int value, LstrId singular, LstrId plural) {
    return fmt::format("{} {}", value, localization->str(value == 1 ? singular : plural));
}
void expectPopup(const std::vector<DrawnText> &text, const CivilDuration &left, bool fixed) {
    const auto label = std::ranges::find_if(text, [](const DrawnText &line) {
        return line.text == localization->characterBuffName(CHARACTER_BUFF_STRENGTH);
    });
    ASSERT_NE(label, text.end());
    const auto row = std::ranges::find_if(text, [&](const DrawnText &line) {
        return line.position.y == label->position.y && line.text.starts_with("\r020");
    });
    ASSERT_NE(row, text.end());
    // Explicit input scenes isolate each zero-middle-unit boundary, independently of the production formatter.
    std::string expected;
    if (left.days) {
        ASSERT_EQ(left.days, 1);
        ASSERT_EQ(left.hours, 0);
        ASSERT_EQ(left.minutes, 3);
        expected = unit(1, LSTR_DAY_CAPITALIZED, LSTR_DAYS);
        if (fixed) expected += " " + unit(3, LSTR_MINUTE, LSTR_MINUTES);
        else if (left.seconds) expected += " " + unit(left.seconds, LSTR_SECOND, LSTR_SECONDS); // Literal native day/seconds fallback.
    } else if (left.hours) {
        ASSERT_EQ(left.hours, 2);
        ASSERT_EQ(left.minutes, 0);
        ASSERT_GT(left.seconds, 0);
        expected = unit(2, LSTR_HOUR, LSTR_HOURS);
        if (fixed) expected += " " + unit(left.seconds, LSTR_SECOND, LSTR_SECONDS);
    } else {
        ASSERT_EQ(left.minutes, 5);
        ASSERT_GT(left.seconds, 0);
        expected = unit(5, LSTR_MINUTE, LSTR_MINUTES) + " " + unit(left.seconds, LSTR_SECOND, LSTR_SECONDS);
    }
    EXPECT_EQ(row->text, "\r020" + expected);
}
void show(EngineController &game, const View &view, const std::function<void()> &drawn) {
    game.releaseButton(BUTTON_RIGHT);
    game.tick();
    game.goToGame();
    auto &hero = pParty->pCharacters[0];
    engine->config->gameplay.FixMM8BuffDurationText.setValue(view.fixed);
    hero.pCharacterBuffs[CHARACTER_BUFF_STRENGTH].Reset(); // Each duration is an independent supplied buff prerequisite.
    ASSERT_TRUE(mm8::applyPersonalBuff(&hero.pCharacterBuffs[CHARACTER_BUFF_STRENGTH],
        pParty->GetPlayingTime() + view.duration, MASTERY_MASTER, 7)); // Explicit buff prerequisite, not acquisition.
    const auto before = captureMM8CharacterBuffs(hero);
    game.pressButton(BUTTON_RIGHT, mm8HudPortraitPosition(0) + Pointi(31, 40)); // Native held portrait RMB opens its actual quick-record popup and pauses time.
    game.tick(2);
    ASSERT_TRUE(gameTimer->isPaused());
    if (drawn) drawn();
    EXPECT_EQ(captureMM8CharacterBuffs(hero), before); // Presentation never changes expiry or native metadata.
}
std::array<View, 6> views() {
    const auto days = Duration::fromDays(1) + Duration::fromMinutes(3) + Duration::fromSeconds(30);
    const auto hours = Duration::fromHours(2) + Duration::fromSeconds(40);
    const auto minutes = Duration::fromMinutes(5) + Duration::fromSeconds(30);
    return {View{days, true, "day-minutes-fixed"}, View{days, false, "day-seconds-native"},
            View{hours, true, "hour-seconds-fixed"}, View{hours, false, "hour-native"},
            View{minutes, true, "minute-seconds-fixed"}, View{minutes, false, "minute-seconds-native"}};
}
} // namespace

GAME_TEST(MM8BuffDuration, ActualHeldPortraitPopupShowsTwoNonzeroUnitsWithoutChangingBuffsAndNativeOffRemainsAvailable) {
    ASSERT_NO_FATAL_FAILURE(gf_mm8_test::create(game));
    const bool old = engine->config->gameplay.FixMM8BuffDurationText.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8BuffDurationText.setValue(old));
    auto text = tapes.drawnTexts();
    test.startTaping();
    for (const auto &view : views()) {
        SCOPED_TRACE(view.name);
        ASSERT_NO_FATAL_FAILURE(show(game, view, [&] {
            const auto left = (pParty->pCharacters[0].pCharacterBuffs[CHARACTER_BUFF_STRENGTH].expireTime - pParty->GetPlayingTime()).toCivilDuration();
            ASSERT_NO_FATAL_FAILURE(expectPopup(text.back(), left, view.fixed));
        }));
    }
    game.releaseButton(BUTTON_RIGHT);
    game.tick();
}

GAME_TEST(MM8BuffDuration, DISABLED_PortraitBuffCapture) {
    const char *capture = std::getenv("ENROTH_MM8_BUFF_DURATION_CAPTURE");
    ASSERT_NE(capture, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(capture));
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    ASSERT_FALSE(application->window()->isVisible());
    ASSERT_NO_FATAL_FAILURE(gf_mm8_test::create(game)); // Ordinary world entry precedes the whole gameplay draw loop.
    const bool old = engine->config->gameplay.FixMM8BuffDurationText.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8BuffDurationText.setValue(old));
    auto text = tapes.drawnTexts();
    test.startTaping();
    for (const auto &view : views()) {
        ASSERT_NO_FATAL_FAILURE(show(game, view, [&] {
            const auto left = (pParty->pCharacters[0].pCharacterBuffs[CHARACTER_BUFF_STRENGTH].expireTime - pParty->GetPlayingTime()).toCivilDuration();
            ASSERT_NO_FATAL_FAILURE(expectPopup(text.back(), left, view.fixed));
            const auto frame = drawOffscreenGameFrame(game, true);
            EXPECT_EQ(frame.size(), Sizei(640, 480));
            const Path path = Path(capture).parent() / (std::string(Path(capture).stem()) + "-" + view.name + ".png");
            ASSERT_TRUE(isOffscreenCapturePath(path.str().c_str()));
            writeOffscreenCapture(path.str().c_str(), frame);
        }));
    }
    game.releaseButton(BUTTON_RIGHT);
    game.tick();
}
