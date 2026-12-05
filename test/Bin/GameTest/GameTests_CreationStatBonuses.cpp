#include <algorithm>
#include <array>
#include <cstdlib>
#include <string>
#include <string_view>
#include <utility>

#include "Testing/Game/GameTest.h"

#include "OffscreenCaptureForTest.h"

#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"

#include "GUI/GUIFont.h"
#include "GUI/UI/UIPartyCreation.h"

static Recti firstCreationStatValueBounds() {
    switch (engine->gameTitle()) {
    case GameTitle::MM6: return {112, 160, 35, assets->pFontCreate->GetHeight()};
    case GameTitle::MM7: return {112, 169, 35, assets->pFontCreate->GetHeight()};
    case GameTitle::MM8: return {127, 296, 38, assets->pFontCreate->GetHeight()};
    }
    return {};
}

static void creationBonusThresholds(EngineController &game, TestController &test, CommonTapeRecorder &tapes) {
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_PARTY_CREATION);
    auto &hero = pParty->pCharacters[0];
    const auto originalStats = hero._stats;
    const Recti bounds = firstCreationStatValueBounds();
    auto text = tapes.drawnTexts();
    test.startTaping();
    const auto expectValue = [&](int value, std::string_view annotation) {
        const auto inCell = [&](const DrawnText &line) { return bounds.contains(line.position); };
        EXPECT_TRUE(std::ranges::any_of(text.back(), [&](const DrawnText &line) {
            return inCell(line) && line.text == std::to_string(value);
        }));
        auto found = std::ranges::find_if(text.back(), [&](const DrawnText &line) {
            return inCell(line) && line.text == annotation;
        });
        ASSERT_NE(found, text.back().end()) << annotation;
        EXPECT_LE(found->position.x + assets->pFontSmallnum->GetLineWidth(found->text), bounds.x + bounds.w);
    };
    // Fixed threshold examples exercise the actual rendered value/annotation, including the compact three-digit case.
    for (const auto &[value, annotation] : std::array{
            std::pair{12, "(-1)"}, std::pair{13, "(0)"}, std::pair{14, "(0)"}, std::pair{15, "(+1)"},
            std::pair{16, "(+1)"}, std::pair{17, "(+2)"}, std::pair{20, "(+3)"}, std::pair{21, "(+4)"},
            std::pair{24, "(+4)"}, std::pair{25, "(+5)"}, std::pair{127, "(+12)"}}) {
        hero._stats[ATTRIBUTE_MIGHT] = value;
        game.tick();
        ASSERT_EQ(hero.GetActualMight(), value);
        ASSERT_NO_FATAL_FAILURE(expectValue(value, annotation));
    }
    hero._stats = originalStats;
    game.tick();
    const int originalMight = hero.GetActualMight();
    const int unspent = CharacterCreation_GetUnspentAttributePointCount();
    if (engine->gameTitle() == GameTitle::MM8)
        game.pressGuiButton("PartyCreation_Plus0");
    else
        game.pressAndReleaseKey(PlatformKey::KEY_ADD);
    game.tick();
    EXPECT_GT(hero.GetActualMight(), originalMight);
    EXPECT_LT(CharacterCreation_GetUnspentAttributePointCount(), unspent);
    const int bonus = hero.GetParameterBonus(hero.GetActualMight());
    ASSERT_NO_FATAL_FAILURE(expectValue(hero.GetActualMight(), bonus > 0 ? fmt::format("(+{})", bonus) : fmt::format("({})", bonus)));
    if (engine->gameTitle() == GameTitle::MM8)
        game.pressGuiButton("PartyCreation_Minus0");
    else
        game.pressAndReleaseKey(PlatformKey::KEY_SUBTRACT);
    game.tick();
    EXPECT_EQ(hero.GetActualMight(), originalMight);
    EXPECT_EQ(CharacterCreation_GetUnspentAttributePointCount(), unspent);
}

GAME_TEST(MM6CreationStatBonuses, SignedThresholdValuesStayInsideTheCreationNumberCell) {
    creationBonusThresholds(game, test, tapes);
}

GAME_TEST(MM7CreationStatBonuses, SignedThresholdValuesStayInsideTheCreationNumberCell) {
    creationBonusThresholds(game, test, tapes);
}

GAME_TEST(MM8CreationStatBonuses, SignedThresholdValuesStayInsideTheCreationNumberCell) {
    creationBonusThresholds(game, test, tapes);
}

static void creationBonusCapture(EngineController &game) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *path = std::getenv("ENROTH_CREATION_BONUS_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_PARTY_CREATION);
    // A declared display fixture makes negative, neutral and positive thresholds visible without changing rules.
    constexpr std::array values = {12, 13, 15, 17, 21, 25, 127};
    for (Attribute stat : allStatAttributes())
        pParty->pCharacters[0]._stats[stat] = values[std::to_underlying(stat)];
    game.moveMouse({630, 475});
    game.tick();
    RgbaImage frame;
    game.runGameRoutine([&] {
        render->ClearTarget(Color(0, 0, 0));
        render->BeginScene2D();
        pGUIWindow_CurrentMenu->Update();
        render->flushAndScale();
        frame = render->MakeFullScreenshot();
        for (auto &pixel : frame.pixels())
            pixel.a = 255;
    });
    ASSERT_EQ(frame.size(), Sizei(640, 480));
    writeOffscreenCapture(path, frame);
}

GAME_TEST(MM6CreationStatBonuses, DISABLED_OffscreenCapture) {
    creationBonusCapture(game);
}

GAME_TEST(MM7CreationStatBonuses, DISABLED_OffscreenCapture) {
    creationBonusCapture(game);
}

GAME_TEST(MM8CreationStatBonuses, DISABLED_OffscreenCapture) {
    creationBonusCapture(game);
}
