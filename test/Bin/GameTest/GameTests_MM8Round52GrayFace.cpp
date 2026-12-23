#include <string>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8FortuneTestHelpers.h"

#include "Engine/Localization.h"

GAME_TEST(MM8Round52GrayFace, QuickReferenceShowsTheSelectedPriorityForConcurrentConditions) {
    // Quick Reference shows the priority winner when more than one condition is present.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    auto &hero = pParty->pCharacters[0];
    const Time onset = pParty->GetPlayingTime();
    hero.conditions.set(CONDITION_WEAK, onset);
    hero.conditions.set(CONDITION_POISON_SEVERE, onset);

    auto &priorities = engine->config->gameplay.AlternativeConditionPriorities;
    ASSERT_TRUE(priorities.value());
    auto screens = tapes.screen();
    auto texts = tapes.drawnTexts();
    auto stored = charTapes.custom(0, [](const Character &character) {
        return std::pair(character.conditions.get(CONDITION_WEAK), character.conditions.get(CONDITION_POISON_SEVERE));
    });
    test.startTaping();
    game.tick();
    game.pressAndReleaseKey(engine->config->keybindings.QuickReference.value());
    game.tick();
    ASSERT_EQ(screens.back(), SCREEN_QUICK_REFERENCE);

    priorities.setValue(false);
    game.tick();
    priorities.setValue(true);
    game.tick();
    test.stopTaping();

    const std::string weak = localization->characterConditionName(CONDITION_WEAK);
    const std::string poison = localization->characterConditionName(CONDITION_POISON_SEVERE);
    const auto displayed = texts.map([&](const AccessibleVector<DrawnText> &frame) {
        return frame.filter([&](const DrawnText &line) { return line.position.x == 102 && (line.text == weak || line.text == poison); })
            .map([](const DrawnText &line) { return line.text; });
    });
    EXPECT_EQ(displayed.unique(), tape(AccessibleVector<std::string>{}, tape(weak), tape(poison), tape(weak)));
    EXPECT_EQ(stored, tape(std::pair(onset, onset)));
    EXPECT_EQ(screens, tape(SCREEN_GAME, SCREEN_QUICK_REFERENCE));
}
