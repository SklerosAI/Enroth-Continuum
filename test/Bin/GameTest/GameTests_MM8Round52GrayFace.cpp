#include <algorithm>
#include <string>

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

    auto screens = tapes.custom([] { return current_screen_type; });
    auto texts = tapes.drawnTexts();
    test.startTaping();
    game.tick();
    game.pressAndReleaseKey(engine->config->keybindings.QuickReference.value());
    game.tick();
    ASSERT_EQ(screens.back(), SCREEN_QUICK_REFERENCE);

    const std::string weak = localization->characterConditionName(CONDITION_WEAK);
    const std::string poison = localization->characterConditionName(CONDITION_POISON_SEVERE);
    const auto shows = [&](const std::string &condition) {
        return std::ranges::any_of(texts.back(), [&](const DrawnText &line) { return line.position.x == 102 && line.text == condition; });
    };
    EXPECT_TRUE(shows(weak));
    EXPECT_FALSE(shows(poison));

    engine->config->gameplay.AlternativeConditionPriorities.setValue(false);
    game.tick();
    EXPECT_TRUE(shows(poison));
    EXPECT_FALSE(shows(weak));
    EXPECT_EQ(screens, tape(SCREEN_GAME, SCREEN_QUICK_REFERENCE));
}
