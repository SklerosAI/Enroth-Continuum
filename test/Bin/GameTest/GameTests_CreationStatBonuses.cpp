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
#include "Engine/Graphics/Image.h"
#include "Engine/Localization.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"

#include "GUI/GUIFont.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIPartyCreation.h"

static GUIButton *creationStatControl(std::string_view name, int stat) {
    const auto found = std::ranges::find(pGUIWindow_CurrentMenu->vButtons, fmt::format("PartyCreation_{}{}", name, stat), &GUIButton::id);
    return found == pGUIWindow_CurrentMenu->vButtons.end() ? nullptr : *found;
}

static Recti creationStatValueBounds(int stat = 0) {
    switch (engine->gameTitle()) {
    case GameTitle::MM6: return {108, 160 + stat * (assets->pFontCreate->GetHeight() - 2), 48, assets->pFontCreate->GetHeight()};
    case GameTitle::MM7: return {108, 169 + stat * (assets->pFontCreate->GetHeight() - 2), 48, assets->pFontCreate->GetHeight()};
    case GameTitle::MM8: {
        const auto *minus = creationStatControl("Minus", stat);
        const auto *plus = creationStatControl("Plus", stat);
        if (!minus || !plus)
            return {};
        const int left = minus->rect.x + minus->vTextures[1]->width() + 2;
        return {left, minus->rect.y - 2, plus->rect.x - 2 - left, assets->pFontCreate->GetHeight()};
    }
    }
    return {};
}

static void creationBonusThresholds(EngineController &game, TestController &test, CommonTapeRecorder &tapes) {
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_PARTY_CREATION);
    auto &hero = pParty->pCharacters[0];
    const auto originalStats = hero._stats;
    auto text = tapes.drawnTexts();
    test.startTaping();
    const auto expectValue = [&](int value, std::string_view annotation, int stat = 0) {
        const Recti bounds = creationStatValueBounds(stat);
        ASSERT_GT(bounds.w, 0);
        const auto inCell = [&](const DrawnText &line) { return bounds.contains(line.position); };
        const auto number = std::ranges::find_if(text.back(), [&](const DrawnText &line) {
            return inCell(line) && line.text == std::to_string(value);
        });
        ASSERT_NE(number, text.back().end()) << value;
        auto found = std::ranges::find_if(text.back(), [&](const DrawnText &line) {
            return inCell(line) && line.text == annotation;
        });
        ASSERT_NE(found, text.back().end()) << annotation;
        const int annotationWidth = (assets->pFontSmallnum->GetLineWidth(found->text) * 5 + 7) / 8;
        GUIFont *numberFont = assets->pFontCreate.get();
        if (numberFont->GetLineWidth(number->text) + 2 + annotationWidth > bounds.w)
            numberFont = assets->pFontSmallnum.get();
        EXPECT_LE(number->position.x + numberFont->GetLineWidth(number->text) + 2, found->position.x);
        EXPECT_LE(found->position.x + annotationWidth, bounds.x + bounds.w);
        EXPECT_LE(found->position.y + (assets->pFontSmallnum->GetHeight() * 5 + 7) / 8, bounds.y + bounds.h);
        const auto label = std::ranges::find_if(text.back(), [&](const DrawnText &line) {
            return line.text == localization->attributeName(static_cast<Attribute>(stat)) && line.position.y == bounds.y;
        });
        ASSERT_NE(label, text.back().end());
        EXPECT_LE(label->position.x + assets->pFontCreate->GetLineWidth(label->text) + 2, number->position.x);
        if (engine->gameTitle() == GameTitle::MM8) {
            const auto *minus = creationStatControl("Minus", stat);
            const auto *plus = creationStatControl("Plus", stat);
            ASSERT_NE(minus, nullptr);
            ASSERT_NE(plus, nullptr);
            EXPECT_GE(number->position.x, minus->rect.x + minus->vTextures[1]->width() + 2);
            EXPECT_LE(found->position.x + annotationWidth, plus->rect.x - 2);
            EXPECT_LE(plus->rect.x + plus->vTextures[1]->width(), 203); // Entire painted control stays inside the left pane.
            EXPECT_EQ(plus->rect.y, minus->rect.y);
        }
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
    if (engine->gameTitle() == GameTitle::MM8) {
        for (Attribute stat : allStatAttributes())
            hero._stats[stat] = 127;
        game.tick();
        for (Attribute stat : allStatAttributes())
            ASSERT_NO_FATAL_FAILURE(expectValue(127, "(+12)", std::to_underlying(stat)));
    }
    hero._stats = originalStats;
    game.tick();
    for (Attribute stat : allStatAttributes()) {
        const int value = hero.GetActualStat(stat);
        const int bonus = hero.GetParameterBonus(value);
        ASSERT_NO_FATAL_FAILURE(expectValue(value, bonus > 0 ? fmt::format("(+{})", bonus) : fmt::format("({})", bonus), std::to_underlying(stat)));
    }
    const int originalMight = hero.GetActualMight();
    const int unspent = CharacterCreation_GetUnspentAttributePointCount();
    // MM7's native party has spent its points and starts this stat at its cap.
    // Refund first in that case, then spend the same amount to restore it.
    const bool refundFirst = unspent == 0;
    const auto click = [&](bool increase) {
        if (engine->gameTitle() == GameTitle::MM8)
            game.pressGuiButton(increase ? "PartyCreation_Plus0" : "PartyCreation_Minus0");
        else
            game.pressAndReleaseKey(increase ? PlatformKey::KEY_ADD : PlatformKey::KEY_SUBTRACT);
        game.tick();
    };
    click(!refundFirst);
    if (refundFirst) {
        EXPECT_LT(hero.GetActualMight(), originalMight);
        EXPECT_GT(CharacterCreation_GetUnspentAttributePointCount(), unspent);
    } else {
        EXPECT_GT(hero.GetActualMight(), originalMight);
        EXPECT_LT(CharacterCreation_GetUnspentAttributePointCount(), unspent);
    }
    const int bonus = hero.GetParameterBonus(hero.GetActualMight());
    ASSERT_NO_FATAL_FAILURE(expectValue(hero.GetActualMight(), bonus > 0 ? fmt::format("(+{})", bonus) : fmt::format("({})", bonus)));
    click(refundFirst);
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
    // MM8 stresses every widened row; the other titles retain negative, neutral and positive display thresholds.
    constexpr std::array values = {12, 13, 15, 17, 21, 25, 127};
    for (Attribute stat : allStatAttributes())
        pParty->pCharacters[0]._stats[stat] = engine->gameTitle() == GameTitle::MM8 ? 127 : values[std::to_underlying(stat)];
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

GAME_TEST(MM7PartyCreation, DefaultClericIsAddressedAsLady) {
    // Serena in the default party took her sex from the sorcerer slot's cleared voice and was addressed as sir.
    game.startNewGame();
    ASSERT_EQ(pParty->pCharacters[2].name, localization->str(LSTR_NAME_SERENA));
    EXPECT_EQ(pParty->pCharacters[2].uSex, SEX_FEMALE);
    EXPECT_EQ(BuildDialogueString("%07", 2, nullptr, nullptr, HOUSE_INVALID, SHOP_SCREEN_INVALID, nullptr),
              localization->str(LSTR_LADY_CAPITALIZED));
}
