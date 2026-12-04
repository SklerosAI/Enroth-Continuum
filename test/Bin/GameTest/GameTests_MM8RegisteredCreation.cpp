#include <algorithm>
#include <array>
#include <string>
#include <charconv>
#include <string_view>
#include <system_error>
#include <cstdlib>
#include <memory>
#include <initializer_list>
#include <utility>

#include "Testing/Game/GameTest.h"

#include "MM8CreationTestHelpers.h"
#include "MM8PaperdollAuditHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8CharacterClass.h"
#include "Engine/MM8/MM8Portraits.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/Resources/ResourceManager.h"

#include "GUI/UI/MM8PartyCreation.h"
#include "GUI/UI/MM8Paperdoll.h"
#include "GUI/UI/UIPopup.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIFont.h"

#include "Io/KeyboardInputHandler.h"

static void enterNativeKnightCreation(EngineController &game) {
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_PARTY_CREATION);
    ASSERT_EQ(pParty->pCharacters.rosterAt(0).classType, CLASS_MM8_KNIGHT);
    ASSERT_FALSE(pParty->pCharacters.rosterAt(0).mm8ClassForm);
    ASSERT_FALSE(pParty->pCharacters.rosterAt(0).mm8Appearance);
}

GAME_TEST(MM8CreationLayout, NativeLongSkillLabelsRemainCompleteInAvailableAndSelectedSlots) {
    enterNativeKnightCreation(game);
    auto lines = tapes.titleLines();
    test.startTaping();
    game.tick();
    const auto completeLabel = [&](Pointi origin) {
        std::string text;
        auto font = GUIFont::LoadFont("create.fnt");
        for (const auto &line : lines.back()) {
            if (line.position.y < origin.y || line.position.y >= origin.y + 34 ||
                line.position.x < origin.x || line.position.x >= origin.x + 100)
                continue;
            EXPECT_LE(line.position.x + font->GetLineWidth(line.text), origin.x + 100);
            if (!text.empty())
                text += ' ';
            text += line.text;
        }
        return text;
    };
    auto &hero = pParty->pCharacters.rosterAt(0);
    int row = -1;
    for (int index = 0; index < 9; ++index)
        if (hero.GetSkillIdxByOrder(4 + index) == SKILL_BODYBUILDING)
            row = index;
    ASSERT_GE(row, 0);
    EXPECT_EQ(completeLabel(row == 8 ? Pointi(274, 370) : Pointi(228 + row % 2 * 100, 234 + row / 2 * 34)),
        localization->skillName(SKILL_BODYBUILDING));
    game.pressGuiButton(fmt::format("PartyCreation_Skill{}", row));
    game.tick();
    EXPECT_EQ(completeLabel({226, 142}), localization->skillName(SKILL_BODYBUILDING));
    EXPECT_TRUE(hero.getSkillValue(SKILL_BODYBUILDING));
    game.pressAndReleaseButton(BUTTON_LEFT, {260, 163}); // The wrapped second line remains inside its remove target.
    game.tick();
    EXPECT_FALSE(hero.getSkillValue(SKILL_BODYBUILDING));
}

GAME_TEST(MM8CreationLayout, DISABLED_NativeSkillLayoutCapture) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *stem = std::getenv("MM8_NATIVE_CREATION_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    enterNativeKnightCreation(game);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_A, PlatformKey::KEY_T, PlatformKey::KEY_L, PlatformKey::KEY_A, PlatformKey::KEY_S}) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick(2);
    const auto capture = [&](const char *name) {
        const auto path = fmt::format("{}-{}.png", stem, name);
        ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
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
        writeOffscreenCapture(path.c_str(), frame);
    };
    capture("knight");
    for (Skill skill : {SKILL_BODYBUILDING, SKILL_REPAIR}) {
        for (int row = 0; row < 9; ++row)
            if (pParty->pCharacters.rosterAt(0).GetSkillIdxByOrder(4 + row) == skill) {
                game.pressGuiButton(fmt::format("PartyCreation_Skill{}", row));
                game.tick();
                break;
            }
    }
    capture("selected");
    game.pressGuiButton("PartyCreation_FacePrev");
    game.tick();
    ASSERT_EQ(pParty->pCharacters.rosterAt(0).uCurrentFace, 0);
    capture("male");
}

GAME_TEST(MM8RegisteredCreation, NativeCreationPanelKeysItsPlaceholderWithoutErasingTheFrame) {
    const RgbaImage background = engine->resources()->localizedIcon("makeme.pcx");
    ASSERT_EQ(background.size(), Sizei(640, 480));
    EXPECT_EQ(background[60][460].a, 0); // Exposed above the native room art, even after the body key is applied.
    EXPECT_EQ(std::ranges::count(background.pixels(), Color(0, 255, 255)), 0);
    EXPECT_GT(std::ranges::count(background.pixels(), 0, &Color::a), 0);
    EXPECT_GT(std::ranges::count(background.pixels(), 255, &Color::a), 640 * 300); // Preserve the authored frame/text.
}

GAME_TEST(MM8RegisteredCreation, RightClickOnTheFirstStatShowsItsDescriptionRatherThanTheCharacterClass) {
    creation_test::Fixture fixture(game);
    creation_test::chooseStarting(game);
    auto text = tapes.drawnTexts();
    auto titles = tapes.titleLines();
    test.startTaping();
    game.pressButton(BUTTON_RIGHT, {35, 304});
    game.tick();
    EXPECT_TRUE(std::ranges::any_of(titles.flatten(), [](const DrawnLine &line) {
        return line.text.find(localization->attributeName(ATTRIBUTE_MIGHT)) != std::string::npos;
    }));
    const auto &description = localization->attributeDescription(ATTRIBUTE_MIGHT);
    ASSERT_FALSE(description.empty());
    EXPECT_TRUE(std::ranges::any_of(text.flatten(), [&](const DrawnText &line) {
        return line.text.find(description.substr(0, 16)) != std::string::npos;
    }));
    game.releaseButton(BUTTON_RIGHT, {35, 304});
    game.tick();
}

GAME_TEST(MM8RegisteredCreation, HelpUsesEveryStatAndTheCurrentClassSkillPageAndSelectedRowsWithoutEditingTheHero) {
    creation_test::Fixture fixture(game);
    creation_test::chooseStarting(game);
    auto &hero = pParty->pCharacters.rosterAt(0);
    const auto before = hero;
    auto text = tapes.drawnTexts();
    auto titles = tapes.titleLines();
    test.startTaping();
    const auto hint = [&](Pointi point, const std::string &title, const std::string &description) {
        game.pressButton(BUTTON_RIGHT, point);
        game.tick();
        EXPECT_TRUE(std::ranges::any_of(titles.back(), [&](const DrawnLine &line) {
            return line.text.find(title) != std::string::npos;
        })) << title;
        EXPECT_TRUE(std::ranges::any_of(text.back(), [&](const DrawnText &line) {
            return line.text.find(description.substr(0, 16)) != std::string::npos;
        })) << title;
        game.releaseButton(BUTTON_RIGHT, point);
        game.tick();
        EXPECT_FALSE(std::ranges::any_of(titles.back(), [](const DrawnLine &line) {
            return line.position.y < 100; // Help headings are above the creation skill labels.
        }));
    };
    for (Attribute stat : allStatAttributes()) {
        const auto id = fmt::format("PartyCreation_Stat{}", std::to_underlying(stat));
        const auto row = std::ranges::find(pGUIWindow_CurrentMenu->vButtons, id, &GUIButton::id);
        ASSERT_NE(row, pGUIWindow_CurrentMenu->vButtons.end());
        hint((*row)->rect.center(), localization->attributeName(stat), localization->attributeDescription(stat));
        hint({144, (*row)->rect.center().y}, localization->attributeName(stat), localization->attributeDescription(stat));
    }
    const auto &rules = mm8::characterClassForm(hero).rules;
    hint({125, 130}, rules.name, rules.description);
    for (int order = 0; order < 2; ++order) {
        const auto skill = hero.GetSkillIdxByOrder(order);
        hint({245 + order * 104, 116}, localization->skillName(skill), localization->skillDescription(skill));
    }
    const auto first = hero.GetSkillIdxByOrder(4);
    hint({245, 245}, localization->skillName(first), localization->skillDescription(first));
    game.pressGuiButton("PartyCreation_SkillsNext");
    game.tick();
    const auto paged = hero.GetSkillIdxByOrder(13);
    ASSERT_NE(paged, SKILL_INVALID);
    ASSERT_NE(paged, first);
    hint({245, 245}, localization->skillName(paged), localization->skillDescription(paged));
    game.pressButton(BUTTON_RIGHT, {245, 280}); // The second page has no second available row.
    game.tick();
    EXPECT_FALSE(std::ranges::any_of(titles.back(), [](const DrawnLine &line) { return line.position.y < 100; }));
    game.releaseButton(BUTTON_RIGHT, {245, 280});
    game.tick();
    EXPECT_EQ(hero._stats, before._stats);
    EXPECT_EQ(hero.uCurrentFace, before.uCurrentFace);
    EXPECT_EQ(hero.uVoiceID, before.uVoiceID);
    EXPECT_EQ(mm8::characterClassIdentity(hero), mm8::characterClassIdentity(before));
    for (int index = 0; index < mm8::kSkillCount; ++index) {
        const auto skill = *mm8::engineSkill(index);
        EXPECT_EQ(hero.getSkillValue(skill), before.getSkillValue(skill));
    }
    game.pressGuiButton("PartyCreation_Skill0");
    game.tick();
    hint({245, 150}, localization->skillName(paged), localization->skillDescription(paged));
    EXPECT_TRUE(hero.getSkillValue(paged));
}

GAME_TEST(MM8RegisteredCreation, ReplacedResourcesCannotDescribeTheOldClassOrSkillPage) {
    creation_test::Fixture fixture(game);
    creation_test::chooseStarting(game);
    game.pressGuiButton("PartyCreation_SkillsNext");
    game.tick();
    const auto skill = pParty->pCharacters.rosterAt(0).GetSkillIdxByOrder(13);
    auto text = tapes.drawnTexts();
    auto titles = tapes.titleLines();
    engine->_mm8SessionResources = creation_test::provider();
    test.startTaping();
    for (Pointi position : {Pointi(125, 130), Pointi(245, 245)}) {
        game.pressButton(BUTTON_RIGHT, position);
        game.tick();
        EXPECT_FALSE(std::ranges::any_of(titles.back(), [&](const DrawnLine &line) {
            return line.text.find("Runebinder") != std::string::npos || line.text.find(localization->skillName(skill)) != std::string::npos;
        }));
        EXPECT_FALSE(std::ranges::any_of(text.back(), [](const DrawnText &line) {
            return line.text.find("An independently authored starting class") != std::string::npos;
        }));
        game.releaseButton(BUTTON_RIGHT, position);
        game.tick();
    }
}

GAME_TEST(MM8RegisteredCreation, EveryCreationFaceHasItsNativeBodyAndBothRelaxedArms) {
    creation_test::Fixture fixture(game);
    auto storage = std::make_unique<Character>(pParty->pCharacters.rosterAt(0));
    auto &hero = *storage;
    for (int face = 0; face < mm8::kStartingFaceCount; ++face) {
        SCOPED_TRACE(face);
        hero.uCurrentFace = face;
        const auto bare = makeMM8BarePaperdollLayers(face);
        const auto inventory = makeMM8PaperdollLayers(hero, false);
        ASSERT_EQ(bare.size(), 3u);
        EXPECT_EQ(bare[0].appearancePose, "body");
        EXPECT_EQ(bare[1].appearancePose, "right-free");
        EXPECT_EQ(bare[2].appearancePose, "left-free");
        for (const auto &part : bare) {
            const auto found = std::ranges::find(inventory, part.appearancePose, &MM8PaperdollLayer::appearancePose);
            ASSERT_NE(found, inventory.end());
            EXPECT_EQ(found->image, part.image);
            EXPECT_EQ(found->position, part.position);
            EXPECT_TRUE(engine->resources()->icon(part.image));
        }
    }
    EXPECT_THROW(makeMM8BarePaperdollLayers(24), Exception);
    EXPECT_THROW(makeMM8BarePaperdollLayers(29), Exception);
}

GAME_TEST(MM8RegisteredCreation, NativeStatAndSkillPixelsChangeOnlyTheirDisplayedOwners) {
    creation_test::Fixture fixture(game);
    creation_test::chooseStarting(game);
    auto &hero = pParty->pCharacters.rosterAt(0);
    const auto before = hero._stats;
    game.pressAndReleaseButton(BUTTON_LEFT, {172, 304}); // Native Might plus, beside the centered number.
    game.tick();
    EXPECT_EQ(hero._stats[ATTRIBUTE_MIGHT], before[ATTRIBUTE_MIGHT] + 1);
    for (Attribute stat : allStatAttributes())
        if (stat != ATTRIBUTE_MIGHT)
            EXPECT_EQ(hero._stats[stat], before[stat]);
    game.pressAndReleaseButton(BUTTON_LEFT, {110, 304});
    game.tick();
    EXPECT_EQ(hero._stats, before);
    const Skill left = hero.GetSkillIdxByOrder(4), right = hero.GetSkillIdxByOrder(5);
    ASSERT_NE(left, SKILL_INVALID);
    ASSERT_NE(right, SKILL_INVALID);
    game.pressAndReleaseButton(BUTTON_LEFT, {350, 245}); // First available row, right column.
    game.tick();
    EXPECT_TRUE(hero.getSkillValue(right));
    EXPECT_FALSE(hero.getSkillValue(left));
    game.pressAndReleaseButton(BUTTON_LEFT, {245, 150}); // First selected optional skill, left column.
    game.tick();
    EXPECT_FALSE(hero.getSkillValue(right));
    EXPECT_EQ(hero.GetSkillIdxByOrder(2), SKILL_INVALID);
}

GAME_TEST(MM8RegisteredCreation, VoiceControlsKeepTheSelectedFaceClassAndAttributes) {
    creation_test::Fixture fixture(game);
    creation_test::chooseStarting(game);
    auto &hero = pParty->pCharacters.rosterAt(0);
    const auto before = hero;
    game.pressAndReleaseButton(BUTTON_LEFT, {175, 195});
    game.tick();
    EXPECT_NE(hero.uVoiceID, before.uVoiceID);
    EXPECT_EQ(hero.GetSexByVoice(), before.GetSexByVoice());
    EXPECT_EQ(hero.uCurrentFace, before.uCurrentFace);
    EXPECT_EQ(mm8::characterClassIdentity(hero), mm8::characterClassIdentity(before));
    EXPECT_EQ(hero._stats, before._stats);
    game.pressAndReleaseButton(BUTTON_LEFT, {110, 225});
    game.tick();
    EXPECT_EQ(hero.uVoiceID, before.uVoiceID);
    game.pressAndReleaseButton(BUTTON_LEFT, {75, 195});
    game.tick();
    EXPECT_NE(hero.uVoiceID, before.uVoiceID);
    game.pressAndReleaseButton(BUTTON_LEFT, {175, 195});
    game.tick();
    EXPECT_EQ(hero.uVoiceID, before.uVoiceID);
    for (int face : {static_cast<int>(hero.uCurrentFace), 0}) {
        if (hero.uCurrentFace != face) {
            game.pressGuiButton("PartyCreation_FacePrev");
            game.tick();
        }
        ASSERT_EQ(hero.uCurrentFace, face);
        const auto voice = hero.uVoiceID;
        const auto sex = hero.GetSexByVoice();
        int count = 0;
        for (int candidate = 0; candidate < mm8::kStartingFaceCount; ++candidate)
            count += mm8::portraitRules().sexes[candidate] == sex;
        for (int step = 0; step < count; ++step) {
            game.pressGuiButton("PartyCreation_VoiceNext");
            game.tick();
            EXPECT_LT(hero.uVoiceID, mm8::kStartingFaceCount);
            EXPECT_EQ(hero.GetSexByVoice(), sex);
            EXPECT_EQ(hero.uCurrentFace, face);
            EXPECT_EQ(mm8::characterClassIdentity(hero), mm8::characterClassIdentity(before));
            EXPECT_EQ(hero._stats, before._stats);
        }
        EXPECT_EQ(hero.uVoiceID, voice);
    }
}

GAME_TEST(MM8RegisteredCreation, ClassCycleFiltersOptInsAndClearAndFaceKeepTheChosenForm) {
    creation_test::Fixture fixture(game);
    auto &hero = pParty->pCharacters.rosterAt(0);
    ASSERT_FALSE(hero.mm8ClassForm);
    const int face = hero.uCurrentFace;
    creation_test::chooseStarting(game);
    EXPECT_EQ(hero.uCurrentFace, face);
    EXPECT_EQ(hero._stats[ATTRIBUTE_MIGHT], 17);
    EXPECT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 15);
    game.pressGuiButton("PartyCreation_Plus0");
    game.tick();
    EXPECT_EQ(hero._stats[ATTRIBUTE_MIGHT], 18);
    EXPECT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 13); // Form's two-point cost, not its shadow.
    game.pressGuiButton("PartyCreation_Clear");
    game.tick();
    EXPECT_EQ(mm8::characterClassIdentity(hero), creation_test::starting());
    EXPECT_EQ(hero._stats[ATTRIBUTE_MIGHT], 17);
    game.pressGuiButton("PartyCreation_FaceNext");
    game.tick();
    EXPECT_EQ(mm8::characterClassIdentity(hero), creation_test::starting());
    EXPECT_NE(hero.uCurrentFace, face);
    game.pressGuiButton("PartyCreation_ClassNext");
    game.tick();
    EXPECT_EQ(mm8::characterClassIdentity(hero), creation_test::second());
    game.pressGuiButton("PartyCreation_ClassNext");
    game.tick();
    EXPECT_FALSE(hero.mm8ClassForm); // The promoted form never appeared in the starting choices.
    EXPECT_EQ(*mm8::nativeClass(hero.classType), mm8::portraitRules().nativeClasses.at(hero.uCurrentFace));
}

GAME_TEST(MM8RegisteredCreation, PagedOptionalSkillsAndStartingGrantsUseTheSelectedRulesInTheFirstMap) {
    creation_test::Fixture fixture(game);
    creation_test::chooseStarting(game);
    const int face = pParty->pCharacters.rosterAt(0).uCurrentFace;
    creation_test::finish(game);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(pParty->pCharacters.size(), 1u);
    const auto &hero = pParty->pCharacters.rosterAt(0);
    EXPECT_EQ(mm8::characterClassIdentity(hero), creation_test::starting());
    EXPECT_EQ(hero.uCurrentFace, face);
    EXPECT_TRUE(hero.getSkillValue(*mm8::engineSkill(3)));
    EXPECT_TRUE(hero.getSkillValue(*mm8::engineSkill(12)));
    EXPECT_TRUE(hero.getSkillValue(*mm8::engineSkill(13))); // Second page is not a repeat of page one's first rows.
    EXPECT_TRUE(hero.getSkillValue(*mm8::engineSkill(14)));
    EXPECT_FALSE(hero.getSkillValue(*mm8::engineSkill(0)));
    EXPECT_FALSE(hero.getSkillValue(SKILL_SWORD));
    EXPECT_TRUE(hero.knowsSpell(*mm8::engineSpell(1)));
    EXPECT_GT(hero.inventory.size(), 0);
    EXPECT_EQ(hero.health, hero.GetMaxHealth());
    EXPECT_EQ(hero.mana, hero.GetMaxMana());
}

GAME_TEST(MM8RegisteredCreation, ReplacedDefinitionsCannotApplyQueuedClassChoicesOrStartTheOldCharacter) {
    creation_test::Fixture fixture(game);
    creation_test::chooseStarting(game);
    const auto before = pParty->pCharacters.rosterAt(0);
    auto replacement = creation_test::provider();
    engine->_mm8SessionResources = std::move(replacement); // Same definitions, new owning generation.
    game.pressGuiButton("PartyCreation_ClassNext");
    game.pressGuiButton("PartyCreation_OK");
    game.tick();
    const auto &hero = pParty->pCharacters.rosterAt(0);
    EXPECT_EQ(mm8::characterClassIdentity(hero), mm8::characterClassIdentity(before));
    EXPECT_EQ(hero._stats, before._stats);
    EXPECT_EQ(hero.mm8ActiveSkills, before.mm8ActiveSkills);
    EXPECT_EQ(current_screen_type, SCREEN_PARTY_CREATION);
}

GAME_TEST(MM8RegisteredCreation, ResetSessionCannotApplyOldClassChoicesOrFinishThePreviousCharacter) {
    creation_test::Fixture fixture(game);
    creation_test::chooseStarting(game);
    game.runGameRoutine([] { pParty->Reset(); }); // Same Party address and definitions, different body/session owner.
    const auto before = pParty->pCharacters.rosterAt(0);
    game.pressGuiButton("PartyCreation_ClassNext");
    game.tick();
    const auto &hero = pParty->pCharacters.rosterAt(0);
    EXPECT_EQ(mm8::characterClassIdentity(hero), mm8::characterClassIdentity(before));
    EXPECT_EQ(hero._stats, before._stats);
    EXPECT_EQ(hero.mm8ActiveSkills, before.mm8ActiveSkills);
    EXPECT_FALSE(static_cast<GUIWindow_MM8PartyCreation *>(pGUIWindow_CurrentMenu.get())->completeCreation());
}

GAME_TEST(MM8RegisteredCreation, DISABLED_StartingFormAndSkillPageCapture) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *path = std::getenv("MM8_OFFSCREEN_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));
    creation_test::Fixture fixture(game);
    creation_test::chooseStarting(game);
    if (const char *value = std::getenv("MM8_CREATION_CAPTURE_FACE")) {
        const std::string_view text(value);
        int face = -1;
        const auto parsed = std::from_chars(text.data(), text.data() + text.size(), face);
        ASSERT_EQ(parsed.ec, std::errc());
        ASSERT_EQ(parsed.ptr, text.data() + text.size());
        ASSERT_GE(face, 0);
        ASSERT_LT(face, mm8::kStartingFaceCount);
        for (int steps = 0; pParty->pCharacters.rosterAt(0).uCurrentFace != face && steps < mm8::kStartingFaceCount; ++steps) {
            game.pressGuiButton("PartyCreation_FaceNext");
            game.tick();
        }
        ASSERT_EQ(pParty->pCharacters.rosterAt(0).uCurrentFace, face);
        ASSERT_EQ(mm8::characterClassIdentity(pParty->pCharacters.rosterAt(0)), creation_test::starting());
    }
    game.pressGuiButton("PartyCreation_SkillsNext");
    game.tick();
    RgbaImage frame;
    game.runGameRoutine([&] {
        ASSERT_EQ(current_screen_type, SCREEN_PARTY_CREATION);
        ASSERT_TRUE(pGUIWindow_CurrentMenu);
        render->ClearTarget(Color(0, 0, 0));
        render->BeginScene2D();
        render->FillRect({0, 0, 640, 480}, Color(255, 0, 255)); // Simulate unrelated previous-frame pixels.
        pGUIWindow_CurrentMenu->Update(); // Same concrete creation window used by the normal UI loop.
        render->flushAndScale();
        frame = render->MakeFullScreenshot();
        for (auto &pixel : frame.pixels())
            pixel.a = 255;
    });
    if (pParty->pCharacters.rosterAt(0).uCurrentFace == 1)
        EXPECT_EQ(frame[60][460], Color(0, 0, 0)); // Female room has a transparent top corner.
    EXPECT_NE(frame[60][460], Color(255, 0, 255)); // Other rooms keep their own authored backdrop colors.
    EXPECT_NE(frame[60][460], Color(0, 255, 255));
    writeOffscreenCapture(path, frame);
}

GAME_TEST(MM8RegisteredCreation, DISABLED_CreationHelpCapture) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *stem = std::getenv("MM8_CREATION_HELP_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    creation_test::Fixture fixture(game);
    creation_test::chooseStarting(game);
    game.pressGuiButton("PartyCreation_SkillsNext");
    game.tick();
    RgbaImage baseline;
    game.runGameRoutine([&] {
        render->ClearTarget(Color(0, 0, 0));
        render->BeginScene2D();
        pGUIWindow_CurrentMenu->Update();
        render->flushAndScale();
        baseline = render->MakeFullScreenshot();
        for (auto &pixel : baseline.pixels())
            pixel.a = 255;
    });
    for (const auto &[name, position] : std::array{
            std::pair{"stat", Pointi(35, 304)}, std::pair{"class", Pointi(125, 130)}, std::pair{"skill-page", Pointi(245, 245)}}) {
        const auto path = fmt::format("{}-{}.png", stem, name);
        ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
        game.pressButton(BUTTON_RIGHT, position);
        game.tick();
        RgbaImage frame;
        game.runGameRoutine([&] {
            render->ClearTarget(Color(0, 0, 0));
            render->BeginScene2D();
            pGUIWindow_CurrentMenu->Update();
            UI_OnMouseRightClick(position); // Same final overlay dispatch as GUI_UpdateWindows while right is held.
            render->flushAndScale();
            frame = render->MakeFullScreenshot();
            for (auto &pixel : frame.pixels())
                pixel.a = 255;
        });
        int changedStatPixels = 0;
        for (int y = 296; y < 432; ++y)
            for (int x = 0; x < 128; ++x)
                changedStatPixels += frame[y][x] != baseline[y][x];
        EXPECT_EQ(changedStatPixels, 0) << name; // Help must not clip away the uncovered creation labels.
        writeOffscreenCapture(path.c_str(), frame);
        game.releaseButton(BUTTON_RIGHT, position);
        game.tick();
    }
}

GAME_TEST(MM8RegisteredCreation, DISABLED_AllCreationBodiesAudit) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    creation_test::Fixture fixture(game);
    creation_test::chooseStarting(game);
    Json report = {{"faces", Json::array()}};
    const RgbaImage background = engine->resources()->localizedIcon("makeme.pcx");
    std::array<RgbaImage, 4> sheets;
    for (auto &sheet : sheets)
        sheet = RgbaImage::solid(Color(0, 0, 0), 3 * 172, 2 * 402);
    for (int step = 0; step < mm8::kStartingFaceCount; ++step) {
        const int face = pParty->pCharacters.rosterAt(0).uCurrentFace;
        pParty->pCharacters.rosterAt(0).name = fmt::format("Audit {:02}", face);
        EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters.rosterAt(0)), creation_test::starting());
        game.pressGuiButton("PartyCreation_SkillsNext");
        game.tick();
        RgbaImage frame;
        game.runGameRoutine([&] {
            render->ClearTarget(Color(0, 0, 0));
            render->BeginScene2D();
            render->FillRect({0, 0, 640, 480}, Color(255, 0, 255));
            pGUIWindow_CurrentMenu->Update();
            render->flushAndScale();
            frame = render->MakeFullScreenshot();
            for (Color &pixel : frame.pixels()) pixel.a = 255;
        });
        int borderMismatches = 0;
        const auto checkBorder = [&](int x, int y) {
            const Color expected = background[y][x].a ? background[y][x] : Color(0, 0, 0);
            const Color actual = frame[y][x];
            borderMismatches += std::abs(int(actual.r) - expected.r) > 1 || std::abs(int(actual.g) - expected.g) > 1 ||
                std::abs(int(actual.b) - expected.b) > 1;
        };
        for (int y = 55; y < 433; ++y) {
            checkBorder(453, y);
            checkBorder(627, y);
        }
        for (int x = 454; x < 626; ++x) {
            checkBorder(x, 54);
            checkBorder(x, 433);
        }
        EXPECT_EQ(borderMismatches, 0) << "Creation body overlaps its panel border for face " << face;
        const std::string path = mm8PaperdollAuditPath(fmt::format("creation-{:02}.png", face));
        writeOffscreenCapture(path.c_str(), frame);
        RgbaImage &sheet = sheets[face / 6];
        const Pointi tile(face % 3 * 172, face % 6 / 3 * 402);
        mm8AuditPaste(&sheet, tile, frame, {70, 74, 128, 24});
        mm8AuditPaste(&sheet, tile + Pointi(0, 24), frame, {454, 55, 172, 378});
        report["faces"].push_back({{"face", face}, {"capture", path}, {"bare_layers", makeMM8BarePaperdollLayers(face).size()}, {"panel_border_mismatches", borderMismatches}});
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    for (int sheet = 0; sheet < sheets.size(); ++sheet) {
        const std::string path = mm8PaperdollAuditPath(fmt::format("creation-sheet-{}.png", sheet));
        writeOffscreenCapture(path.c_str(), sheets[sheet]);
    }
    mm8AuditWriteReport("creation", report);
    EXPECT_EQ(report["faces"].size(), 24u);
}

static void pressCreationNameKeys(EngineController &game, std::initializer_list<PlatformKey> keys) {
    for (PlatformKey key : keys) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
}

static void expectNativeCreationNameIdentity() {
    ASSERT_EQ(pParty->pCharacters.size(), 1u);
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(0), 0u);
    EXPECT_EQ(pParty->pCharacters.mm8BindingForRoster(0).instanceId, "mm8:roster-0");
    EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters.rosterAt(0)), (mm8::ClassFormIdentity{4, std::nullopt}));
    EXPECT_FALSE(pParty->pCharacters.rosterAt(0).mm8Appearance);
}

static void prepareNativeCreationChoicesWithoutAName(EngineController &game) {
    game.pressGuiButton("PartyCreation_Skill0");
    game.tick();
    game.pressGuiButton("PartyCreation_Skill1");
    game.tick();
    for (int attempt = 0; attempt < 40 && CharacterCreation_GetUnspentAttributePointCount(); ++attempt) {
        const int before = CharacterCreation_GetUnspentAttributePointCount();
        for (Attribute stat : allStatAttributes()) {
            game.pressGuiButton(fmt::format("PartyCreation_Plus{}", std::to_underlying(stat)));
            game.tick();
            if (CharacterCreation_GetUnspentAttributePointCount() < before)
                break;
        }
        ASSERT_LT(CharacterCreation_GetUnspentAttributePointCount(), before);
    }
    ASSERT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 0);
    ASSERT_NE(pParty->pCharacters.rosterAt(0).GetSkillIdxByOrder(3), SKILL_INVALID);
}

GAME_TEST(MM8CreationNames, EditingUsesAFreshBufferAndBackspaceAndCommitsOnlyOnReturn) {
    enterNativeKnightCreation(game);
    auto &hero = pParty->pCharacters.rosterAt(0);
    ASSERT_TRUE(hero.name.empty()); // The port starts its protagonist unnamed.
    const auto stats = hero._stats;
    const auto face = hero.uCurrentFace;
    auto names = tapes.custom([] { return pParty->pCharacters.rosterAt(0).name; });
    test.startTaping();
    game.tick();
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    ASSERT_EQ(pGUIWindow_CurrentMenu->keyboard_input_status, WINDOW_INPUT_IN_PROGRESS);
    ASSERT_TRUE(keyboardInputHandler->GetTextInput().empty());
    pressCreationNameKeys(game, {PlatformKey::KEY_A, PlatformKey::KEY_B, PlatformKey::KEY_C});
    EXPECT_EQ(keyboardInputHandler->GetTextInput(), "abc");
    EXPECT_TRUE(hero.name.empty()); // The editing buffer is not the committed retained name.
    pressCreationNameKeys(game, {PlatformKey::KEY_BACKSPACE});
    EXPECT_EQ(keyboardInputHandler->GetTextInput(), "ab");
    pressCreationNameKeys(game, {PlatformKey::KEY_RETURN});
    EXPECT_EQ(names, tape(std::string(), std::string("ab")));
    EXPECT_EQ(pGUIWindow_CurrentMenu->keyboard_input_status, WINDOW_INPUT_NONE);
    EXPECT_EQ(current_screen_type, SCREEN_PARTY_CREATION);
    EXPECT_EQ(hero._stats, stats);
    EXPECT_EQ(hero.uCurrentFace, face);
    expectNativeCreationNameIdentity();

    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    EXPECT_TRUE(keyboardInputHandler->GetTextInput().empty()); // Explicit port policy: editing starts empty rather than prefilled as the original widget does.
    EXPECT_EQ(hero.name, "ab");
    pressCreationNameKeys(game, {PlatformKey::KEY_D, PlatformKey::KEY_RETURN});
    EXPECT_EQ(hero.name, "d");
    expectNativeCreationNameIdentity();
}

GAME_TEST(MM8CreationNames, EmptyAndSpaceOnlyNamesCannotFinishAnOtherwiseReadyHero) {
    enterNativeKnightCreation(game);
    ASSERT_NO_FATAL_FAILURE(prepareNativeCreationChoicesWithoutAName(game));
    ASSERT_TRUE(pParty->pCharacters.rosterAt(0).name.empty());
    const auto face = pParty->pCharacters.rosterAt(0).uCurrentFace;
    game.pressGuiButton("PartyCreation_OK");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_PARTY_CREATION);
    expectNativeCreationNameIdentity();

    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    pressCreationNameKeys(game, {PlatformKey::KEY_RETURN});
    EXPECT_TRUE(pParty->pCharacters.rosterAt(0).name.empty());
    game.pressGuiButton("PartyCreation_OK");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_PARTY_CREATION);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    pressCreationNameKeys(game, {PlatformKey::KEY_SPACE, PlatformKey::KEY_SPACE, PlatformKey::KEY_SPACE, PlatformKey::KEY_RETURN});
    EXPECT_TRUE(pParty->pCharacters.rosterAt(0).name.empty());
    game.pressGuiButton("PartyCreation_OK");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_PARTY_CREATION);
    expectNativeCreationNameIdentity();

    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    pressCreationNameKeys(game, {PlatformKey::KEY_A, PlatformKey::KEY_R, PlatformKey::KEY_I, PlatformKey::KEY_RETURN});
    ASSERT_EQ(pParty->pCharacters.rosterAt(0).name, "ari");
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    for (int frame = 0; frame < 30 && current_screen_type != SCREEN_NPC_DIALOGUE; ++frame)
        game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
    pressCreationNameKeys(game, {PlatformKey::KEY_ESCAPE});
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_EQ(pParty->pCharacters.rosterAt(0).name, "ari");
    EXPECT_EQ(pParty->pCharacters.rosterAt(0).uCurrentFace, face);
    expectNativeCreationNameIdentity();
}

GAME_TEST(MM8CreationNames, NativeThirtyOneCharacterLimitAndPortBlankConfirmsPreserveTheChosenBody) {
    enterNativeKnightCreation(game);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (int key = 0; key < 31; ++key)
        pressCreationNameKeys(game, {PlatformKey::KEY_A});
    ASSERT_EQ(keyboardInputHandler->GetTextInput(), std::string(31, 'a'));
    pressCreationNameKeys(game, {PlatformKey::KEY_B});
    EXPECT_EQ(keyboardInputHandler->GetTextInput(), std::string(31, 'a')); // The active native creation widget refuses the thirty-second input character.
    pressCreationNameKeys(game, {PlatformKey::KEY_BACKSPACE, PlatformKey::KEY_C, PlatformKey::KEY_RETURN});
    const std::string accepted = std::string(30, 'a') + 'c';
    ASSERT_EQ(pParty->pCharacters.rosterAt(0).name, accepted);
    const auto face = pParty->pCharacters.rosterAt(0).uCurrentFace;

    // Explicit port policy: empty/all-space confirmation preserves the accepted name; it does not erase it.
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    pressCreationNameKeys(game, {PlatformKey::KEY_RETURN});
    EXPECT_EQ(pParty->pCharacters.rosterAt(0).name, accepted);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    pressCreationNameKeys(game, {PlatformKey::KEY_SPACE, PlatformKey::KEY_RETURN});
    EXPECT_EQ(pParty->pCharacters.rosterAt(0).name, accepted);
    game.pressGuiButton("PartyCreation_FaceNext");
    game.tick();
    game.pressGuiButton("PartyCreation_FacePrev");
    game.tick();
    EXPECT_EQ(pParty->pCharacters.rosterAt(0).uCurrentFace, face);
    EXPECT_EQ(pParty->pCharacters.rosterAt(0).name, accepted);
    game.pressGuiButton("PartyCreation_Clear");
    game.tick();
    EXPECT_EQ(pParty->pCharacters.rosterAt(0).name, accepted);
    expectNativeCreationNameIdentity();
}

GAME_TEST(MM8CreationNames, LeavingCreationWithAnActiveNameEditClearsItsTextSession) {
    for (bool escape : {false, true}) {
        SCOPED_TRACE(escape ? "Native Escape exits whole creation" : "Creation Cancel button exits creation");
        test.prepareForNextTest();
        enterNativeKnightCreation(game);
        game.pressGuiButton("PartyCreation_Name");
        game.tick();
        pressCreationNameKeys(game, {PlatformKey::KEY_A, PlatformKey::KEY_R, PlatformKey::KEY_I, PlatformKey::KEY_RETURN});
        ASSERT_EQ(pParty->pCharacters.rosterAt(0).name, "ari");
        game.pressGuiButton("PartyCreation_Name");
        game.tick();
        pressCreationNameKeys(game, {PlatformKey::KEY_Z});
        ASSERT_EQ(keyboardInputHandler->GetTextInput(), "z");
        ASSERT_EQ(pParty->pCharacters.rosterAt(0).name, "ari");
        if (escape)
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        else
            game.pressGuiButton("PartyCreation_Cancel");
        game.tick(2);
        ASSERT_EQ(GetCurrentMenuID(), MENU_MAIN);
        // Fail safely before posting another key if the handler still retains the retired window's input state.
        ASSERT_TRUE(keyboardInputHandler->GetTextInput().empty());
        enterNativeKnightCreation(game);
        EXPECT_TRUE(pParty->pCharacters.rosterAt(0).name.empty());
        EXPECT_EQ(pGUIWindow_CurrentMenu->keyboard_input_status, WINDOW_INPUT_NONE);
        expectNativeCreationNameIdentity();
        game.pressGuiButton("PartyCreation_Name");
        game.tick();
        pressCreationNameKeys(game, {PlatformKey::KEY_B, PlatformKey::KEY_RETURN});
        EXPECT_EQ(pParty->pCharacters.rosterAt(0).name, "b");
    }
}
