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

#include "Engine/EngineGlobals.h"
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

#include "Library/LodFormats/LodFont.h"

#include "Io/KeyboardInputHandler.h"

#include "Library/Platform/Application/PlatformApplication.h"
#include "Library/Platform/Interface/PlatformEvents.h"
#include "Library/Platform/Interface/PlatformWindow.h"
#include "Library/Platform/Null/NullPlatform.h"

#include "Utility/ScopeGuard.h"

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
    const auto capture = [&](const char *name, bool visibleCaret = false) {
        const auto path = fmt::format("{}-{}.png", stem, name);
        ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
        RgbaImage frame;
        game.runGameRoutine([&] {
            if (visibleCaret)
                ASSERT_GT(platform->tickCount() % 1000, 500); // Same predicate as DrawFlashingInputCursor.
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
    if (const char *mode = std::getenv("MM8_NATIVE_CREATION_CAPTURE_MODE");
        mode && (std::string_view(mode) == "name-caret" || std::string_view(mode) == "name-caret-null")) {
        // Declared long ASCII name and actual edit keys; no OK, first-map or saved-profile claim.
        constexpr std::string_view full = "ABCDEFGHIJKLMNOPQRSTUVWXYZ12345";
        static_assert(full.size() == 31);
        auto &hero = pParty->pCharacters.rosterAt(0);
        const auto identity = mm8::characterClassIdentity(hero);
        const auto instance = pParty->pCharacters.mm8BindingForRoster(0).instanceId;
        const auto stats = hero._stats;
        const auto skills = hero.pActiveSkills;
        const auto face = hero.uCurrentFace;
        const auto voice = hero.uVoiceID;
        // Native 0x4C6A48 sums every glyph's two bearings and image width. Read the owned metrics directly,
        // independently of the port's GUIFont::GetLineWidth/padded measurement callback and handler state.
        const LodFont nativeFont = engine->resources()->font("create.fnt");
        const auto width = [&](size_t begin, size_t end) {
            ASSERT_LE(begin, end);
            ASSERT_LE(end, full.size());
            int pixels = 0;
            for (size_t index = begin; index < end; ++index) {
                const auto &metric = nativeFont.metrics(full[index]);
                pixels += metric.leftSpacing + metric.width + metric.rightSpacing;
            }
            return pixels;
        };
        ASSERT_EQ(width(0, 31), 306);
        ASSERT_EQ(width(10, 21), 116); // Right20: view10 fits through caret+1; prior five-byte boundary does not.
        ASSERT_EQ(width(5, 21), 159);
        ASSERT_EQ(width(19, 31), 119); // End: first native suffix strictly below the120-pixel field.
        ASSERT_EQ(width(18, 31), 128);
        const auto press = [&](PlatformKey key) {
            game.pressAndReleaseKey(key);
            game.tick();
        };
        ASSERT_EQ(hero.name, "atlas");
        game.pressGuiButton("PartyCreation_Name");
        game.tick(2);
        ASSERT_TRUE(keyboardInputHandler->UsesTextInputEvents());
        ASSERT_EQ(keyboardInputHandler->GetTextInput(), "atlas");
        for (int key = 0; key < 5; ++key)
            press(PlatformKey::KEY_BACKSPACE);
        ASSERT_TRUE(keyboardInputHandler->GetTextInput().empty());
        auto text = std::make_unique<PlatformTextInputEvent>();
        text->type = EVENT_TEXT_INPUT;
        text->window = window; // The active platform window; production validates its leaf identity.
        text->text = full;
        game.postEvent(std::move(text));
        game.tick();
        ASSERT_EQ(keyboardInputHandler->GetTextInput(), full);
        press(PlatformKey::KEY_RETURN);
        game.tick();
        ASSERT_EQ(hero.name, full); // Full31 bytes are retained, not replaced by the visible suffix.
        game.pressGuiButton("PartyCreation_Name");
        game.tick(2);
        ASSERT_TRUE(keyboardInputHandler->UsesTextInputEvents());
        ASSERT_EQ(keyboardInputHandler->GetTextInput(), full);
        const auto expect = [&](size_t cursor, size_t viewStart) {
            ASSERT_EQ(current_screen_type, SCREEN_PARTY_CREATION);
            ASSERT_EQ(pGUIWindow_CurrentMenu->keyboard_input_status, WINDOW_INPUT_IN_PROGRESS);
            ASSERT_TRUE(keyboardInputHandler->UsesTextInputEvents());
            ASSERT_EQ(keyboardInputHandler->GetTextInput(), full);
            ASSERT_EQ(hero.name, full);
            ASSERT_EQ(keyboardInputHandler->GetTextInputCursor(), cursor);
            ASSERT_EQ(keyboardInputHandler->GetTextInputViewStart(), viewStart);
            ASSERT_TRUE(keyboardInputHandler->IsTextInputInsertMode());
            EXPECT_EQ(hero._stats, stats);
            EXPECT_EQ(hero.pActiveSkills, skills);
            EXPECT_EQ(hero.uCurrentFace, face);
            EXPECT_EQ(hero.uVoiceID, voice);
            EXPECT_EQ(mm8::characterClassIdentity(hero), identity);
            EXPECT_EQ(pParty->pCharacters.mm8BindingForRoster(0).instanceId, instance);
        };
        const auto progress = [&](const char *name, size_t cursor, size_t viewStart) {
            ASSERT_NO_FATAL_FAILURE(expect(cursor, viewStart));
            const bool wasTaping = test.isTaping();
            if (wasTaping)
                test.stopTaping();
            bool visible = false;
            for (int frame = 0; frame < 128; ++frame) {
                game.runGameRoutine([&] { visible = platform->tickCount() % 1000 > 500; });
                if (visible)
                    break;
                game.tick(); // Advance ordinary game frames; never change the platform clock or blink state.
            }
            ASSERT_TRUE(visible) << "Caret blink never reached its visible phase in128 ordinary frames";
            capture(name, true); // The screenshot routine rechecks the exact phase before drawing the cursor.
            if (wasTaping)
                test.startTaping();
            ASSERT_NO_FATAL_FAILURE(expect(cursor, viewStart));
        };
        press(PlatformKey::KEY_HOME);
        progress("caret-home", 0, 0);
        for (int key = 0; key < 20; ++key)
            press(PlatformKey::KEY_RIGHT);
        progress("caret-middle", 20, 10);
        press(PlatformKey::KEY_END);
        progress("caret-end", 31, 19);
        if (std::string_view(mode) == "name-caret-null") {
            for (int key = 0; key < 31; ++key)
                press(PlatformKey::KEY_BACKSPACE);
            ASSERT_TRUE(keyboardInputHandler->GetTextInput().empty());
            ASSERT_EQ(keyboardInputHandler->GetTextInputCursor(), 0u);
            ASSERT_EQ(keyboardInputHandler->GetTextInputViewStart(), 0u);
            ASSERT_EQ(hero.name, full); // Deleting the draft does not publish until Return.
            auto literal = std::make_unique<PlatformTextInputEvent>();
            literal->type = EVENT_TEXT_INPUT;
            literal->window = window;
            literal->text = "null";
            game.postEvent(std::move(literal));
            game.tick();
            ASSERT_EQ(keyboardInputHandler->GetTextInput(), "null");
            ASSERT_EQ(hero.name, full);
            press(PlatformKey::KEY_RETURN);
            game.tick();
            const auto expectNull = [&] {
                ASSERT_EQ(current_screen_type, SCREEN_PARTY_CREATION);
                ASSERT_EQ(pGUIWindow_CurrentMenu->keyboard_input_status, WINDOW_INPUT_NONE);
                ASSERT_FALSE(keyboardInputHandler->UsesTextInputEvents());
                ASSERT_EQ(hero.name, "null");
                ASSERT_EQ(keyboardInputHandler->GetTextInput(), "null");
                ASSERT_EQ(keyboardInputHandler->GetTextInputCursor(), 4u);
                ASSERT_EQ(keyboardInputHandler->GetTextInputViewStart(), 0u);
                EXPECT_EQ(hero._stats, stats);
                EXPECT_EQ(hero.pActiveSkills, skills);
                EXPECT_EQ(hero.uCurrentFace, face);
                EXPECT_EQ(hero.uVoiceID, voice);
                EXPECT_EQ(mm8::characterClassIdentity(hero), identity);
                EXPECT_EQ(pParty->pCharacters.mm8BindingForRoster(0).instanceId, instance);
            };
            ASSERT_NO_FATAL_FAILURE(expectNull());
            const bool wasTaping = test.isTaping();
            if (wasTaping)
                test.stopTaping();
            capture("name-null"); // Actual committed literal name; no editor caret or render/model substitution here.
            if (wasTaping)
                test.startTaping();
            ASSERT_NO_FATAL_FAILURE(expectNull());
        }
        return;
    }
    if (const char *mode = std::getenv("MM8_NATIVE_CREATION_CAPTURE_MODE")) {
        ASSERT_EQ(std::string_view(mode), "name-edit");
        // Real native editor views, not an OK/first-map, natural acquisition or saved-profile proof.
        auto &hero = pParty->pCharacters.rosterAt(0);
        const auto identity = mm8::characterClassIdentity(hero);
        const auto instance = pParty->pCharacters.mm8BindingForRoster(0).instanceId;
        const auto stats = hero._stats;
        const auto face = hero.uCurrentFace;
        const auto press = [&](std::initializer_list<PlatformKey> keys) {
            for (PlatformKey key : keys) {
                game.pressAndReleaseKey(key);
                game.tick();
            }
        };
        const auto progress = [&](const char *name) {
            const bool wasTaping = test.isTaping();
            if (wasTaping)
                test.stopTaping();
            capture(name);
            if (wasTaping)
                test.startTaping();
        };
        ASSERT_EQ(hero.name, "atlas"); // Existing capture setup reached this committed name through real keys.
        game.pressGuiButton("PartyCreation_Name");
        game.tick(2);
        ASSERT_EQ(keyboardInputHandler->GetTextInput(), "atlas");
        for (int key = 0; key < 5; ++key)
            press({PlatformKey::KEY_BACKSPACE});
        press({PlatformKey::KEY_A, PlatformKey::KEY_R, PlatformKey::KEY_I, PlatformKey::KEY_RETURN});
        ASSERT_EQ(hero.name, "ari");
        game.pressGuiButton("PartyCreation_Name");
        game.tick(2);
        ASSERT_EQ(keyboardInputHandler->GetTextInput(), "ari");
        press({PlatformKey::KEY_A});
        ASSERT_EQ(pGUIWindow_CurrentMenu->keyboard_input_status, WINDOW_INPUT_IN_PROGRESS);
        ASSERT_EQ(keyboardInputHandler->GetTextInput(), "aria");
        ASSERT_EQ(hero.name, "ari");
        progress("name-draft"); // Native name field and cursor draw the uncommitted current draft.
        ASSERT_EQ(hero.name, "ari");
        ASSERT_EQ(keyboardInputHandler->GetTextInput(), "aria");
        press({PlatformKey::KEY_RETURN});
        ASSERT_EQ(hero.name, "aria");
        game.pressGuiButton("PartyCreation_Name");
        game.tick(2);
        ASSERT_EQ(keyboardInputHandler->GetTextInput(), "aria");
        for (int key = 0; key < 4; ++key)
            press({PlatformKey::KEY_BACKSPACE});
        ASSERT_TRUE(keyboardInputHandler->GetTextInput().empty());
        press({PlatformKey::KEY_RETURN});
        ASSERT_EQ(pGUIWindow_CurrentMenu->keyboard_input_status, WINDOW_INPUT_NONE);
        ASSERT_TRUE(hero.name.empty());
        progress("name-blank"); // Return retained a native blank; no invented validation text or placeholder.
        EXPECT_TRUE(hero.name.empty());
        EXPECT_EQ(current_screen_type, SCREEN_PARTY_CREATION);
        EXPECT_EQ(hero._stats, stats);
        EXPECT_EQ(hero.uCurrentFace, face);
        EXPECT_EQ(mm8::characterClassIdentity(hero), identity);
        EXPECT_EQ(pParty->pCharacters.mm8BindingForRoster(0).instanceId, instance);
        return;
    }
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

static void eraseCreationNameThroughInput(EngineController &game) {
    ASSERT_EQ(current_screen_type, SCREEN_PARTY_CREATION);
    ASSERT_EQ(pGUIWindow_CurrentMenu->keyboard_input_status, WINDOW_INPUT_IN_PROGRESS);
    const size_t length = keyboardInputHandler->GetTextInput().size();
    ASSERT_LE(length, 31u);
    for (size_t index = 0; index < length; ++index)
        pressCreationNameKeys(game, {PlatformKey::KEY_BACKSPACE});
    ASSERT_TRUE(keyboardInputHandler->GetTextInput().empty());
}

static void finishNameCreationThroughInput(EngineController &game) {
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen(); // Existing bounded helper fails rather than waiting indefinitely on a refused OK.
    for (int frame = 0; frame < 30 && current_screen_type != SCREEN_NPC_DIALOGUE; ++frame)
        game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
    pressCreationNameKeys(game, {PlatformKey::KEY_ESCAPE});
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_TRUE(keyboardInputHandler->GetTextInput().empty());
    ASSERT_NO_FATAL_FAILURE(expectNativeCreationNameIdentity());
}

GAME_TEST(MM8CreationNames, EditingPrefillsTheRetainedNameAndPreservesItsDraftOnRefocus) {
    ASSERT_NO_FATAL_FAILURE(enterNativeKnightCreation(game));
    auto &hero = pParty->pCharacters.rosterAt(0);
    const std::string initial = hero.name;
    const auto stats = hero._stats;
    const auto skills = hero.pActiveSkills;
    const auto racialSkills = hero.mm8ActiveSkills;
    const int face = hero.uCurrentFace;
    const int voice = hero.uVoiceID;
    auto names = tapes.custom([] { return pParty->pCharacters.rosterAt(0).name; });
    test.startTaping();
    game.tick();
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    ASSERT_EQ(pGUIWindow_CurrentMenu->keyboard_input_status, WINDOW_INPUT_IN_PROGRESS);
    ASSERT_EQ(keyboardInputHandler->GetTextInput(), initial);
    ASSERT_NO_FATAL_FAILURE(eraseCreationNameThroughInput(game));
    pressCreationNameKeys(game, {PlatformKey::KEY_A, PlatformKey::KEY_B, PlatformKey::KEY_C});
    EXPECT_EQ(keyboardInputHandler->GetTextInput(), "abc");
    EXPECT_EQ(hero.name, initial);
    pressCreationNameKeys(game, {PlatformKey::KEY_BACKSPACE});
    EXPECT_EQ(keyboardInputHandler->GetTextInput(), "ab");
    pressCreationNameKeys(game, {PlatformKey::KEY_RETURN});
    EXPECT_EQ(names, tape(initial, std::string("ab")));
    EXPECT_EQ(pGUIWindow_CurrentMenu->keyboard_input_status, WINDOW_INPUT_NONE);

    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    ASSERT_EQ(keyboardInputHandler->GetTextInput(), "ab");
    pressCreationNameKeys(game, {PlatformKey::KEY_D});
    ASSERT_EQ(keyboardInputHandler->GetTextInput(), "abd");
    ASSERT_EQ(hero.name, "ab");
    game.pressGuiButton("PartyCreation_Name"); // Repeated focus must not replace the in-progress widget draft.
    game.tick();
    ASSERT_EQ(keyboardInputHandler->GetTextInput(), "abd");
    EXPECT_EQ(hero.name, "ab");
    pressCreationNameKeys(game, {PlatformKey::KEY_RETURN});
    EXPECT_EQ(names, tape(initial, std::string("ab"), std::string("abd")));
    EXPECT_EQ(hero.name, "abd");
    EXPECT_EQ(current_screen_type, SCREEN_PARTY_CREATION);
    EXPECT_EQ(hero._stats, stats);
    EXPECT_EQ(hero.pActiveSkills, skills);
    EXPECT_EQ(hero.mm8ActiveSkills, racialSkills);
    EXPECT_EQ(hero.uCurrentFace, face);
    EXPECT_EQ(hero.uVoiceID, voice);
    ASSERT_NO_FATAL_FAILURE(expectNativeCreationNameIdentity());
}

GAME_TEST(MM8CreationNames, EmptyAndSpaceOnlyNamesCanFinishAnOtherwiseReadyHero) {
    for (bool spaceOnly : {false, true}) {
        SCOPED_TRACE(spaceOnly ? "Native literal spaces" : "Native empty name");
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(enterNativeKnightCreation(game));
        ASSERT_NO_FATAL_FAILURE(prepareNativeCreationChoicesWithoutAName(game));
        game.pressGuiButton("PartyCreation_Name");
        game.tick();
        ASSERT_NO_FATAL_FAILURE(eraseCreationNameThroughInput(game));
        if (spaceOnly)
            pressCreationNameKeys(game, {PlatformKey::KEY_SPACE, PlatformKey::KEY_SPACE, PlatformKey::KEY_SPACE});
        pressCreationNameKeys(game, {PlatformKey::KEY_RETURN});
        const std::string expected = spaceOnly ? "   " : "";
        ASSERT_EQ(pParty->pCharacters.rosterAt(0).name, expected);
        const auto stats = pParty->pCharacters.rosterAt(0)._stats;
        const auto skills = pParty->pCharacters.rosterAt(0).pActiveSkills;
        const auto racialSkills = pParty->pCharacters.rosterAt(0).mm8ActiveSkills;
        const int face = pParty->pCharacters.rosterAt(0).uCurrentFace;
        const int voice = pParty->pCharacters.rosterAt(0).uVoiceID;
        ASSERT_NO_FATAL_FAILURE(finishNameCreationThroughInput(game));
        const auto &hero = pParty->pCharacters.rosterAt(0);
        EXPECT_EQ(hero.name, expected);
        EXPECT_EQ(hero._stats, stats);
        EXPECT_EQ(hero.pActiveSkills, skills);
        EXPECT_EQ(hero.mm8ActiveSkills, racialSkills);
        EXPECT_EQ(hero.uCurrentFace, face);
        EXPECT_EQ(hero.uVoiceID, voice);
    }
}

GAME_TEST(MM8CreationNames, NativeThirtyOneCharacterLimitAndLiteralBlankConfirmsPreserveTheChosenBody) {
    ASSERT_NO_FATAL_FAILURE(enterNativeKnightCreation(game));
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(eraseCreationNameThroughInput(game));
    for (int key = 0; key < 31; ++key)
        pressCreationNameKeys(game, {PlatformKey::KEY_A});
    ASSERT_EQ(keyboardInputHandler->GetTextInput(), std::string(31, 'a'));
    pressCreationNameKeys(game, {PlatformKey::KEY_B});
    EXPECT_EQ(keyboardInputHandler->GetTextInput(), std::string(31, 'a'));
    pressCreationNameKeys(game, {PlatformKey::KEY_BACKSPACE, PlatformKey::KEY_C, PlatformKey::KEY_RETURN});
    const std::string accepted = std::string(30, 'a') + 'c';
    ASSERT_EQ(pParty->pCharacters.rosterAt(0).name, accepted);
    const int face = pParty->pCharacters.rosterAt(0).uCurrentFace;
    const int voice = pParty->pCharacters.rosterAt(0).uVoiceID;

    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    ASSERT_EQ(keyboardInputHandler->GetTextInput(), accepted);
    ASSERT_NO_FATAL_FAILURE(eraseCreationNameThroughInput(game));
    pressCreationNameKeys(game, {PlatformKey::KEY_RETURN});
    EXPECT_TRUE(pParty->pCharacters.rosterAt(0).name.empty()); // Empty native text replaces the old retained name.
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    ASSERT_TRUE(keyboardInputHandler->GetTextInput().empty());
    pressCreationNameKeys(game, {PlatformKey::KEY_SPACE, PlatformKey::KEY_RETURN});
    EXPECT_EQ(pParty->pCharacters.rosterAt(0).name, " ");
    game.pressGuiButton("PartyCreation_FaceNext");
    game.tick();
    game.pressGuiButton("PartyCreation_FacePrev");
    game.tick();
    EXPECT_EQ(pParty->pCharacters.rosterAt(0).uCurrentFace, face);
    EXPECT_EQ(pParty->pCharacters.rosterAt(0).name, " ");
    game.pressGuiButton("PartyCreation_Clear");
    game.tick();
    EXPECT_EQ(pParty->pCharacters.rosterAt(0).name, " ");
    EXPECT_EQ(pParty->pCharacters.rosterAt(0).uCurrentFace, face);
    EXPECT_EQ(pParty->pCharacters.rosterAt(0).uVoiceID, voice);
    ASSERT_NO_FATAL_FAILURE(expectNativeCreationNameIdentity());
}

GAME_TEST(MM8CreationNames, LeavingCreationDiscardsTheDraftAndClearsItsTextSession) {
    for (bool escape : {false, true}) {
        SCOPED_TRACE(escape ? "Native Escape exits whole creation" : "Creation Cancel button exits creation");
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(enterNativeKnightCreation(game));
        game.pressGuiButton("PartyCreation_Name");
        game.tick();
        ASSERT_NO_FATAL_FAILURE(eraseCreationNameThroughInput(game));
        pressCreationNameKeys(game, {PlatformKey::KEY_A, PlatformKey::KEY_R, PlatformKey::KEY_I, PlatformKey::KEY_RETURN});
        ASSERT_EQ(pParty->pCharacters.rosterAt(0).name, "ari");
        game.pressGuiButton("PartyCreation_Name");
        game.tick();
        ASSERT_EQ(keyboardInputHandler->GetTextInput(), "ari");
        pressCreationNameKeys(game, {PlatformKey::KEY_Z});
        ASSERT_EQ(keyboardInputHandler->GetTextInput(), "ariz");
        ASSERT_EQ(pParty->pCharacters.rosterAt(0).name, "ari");
        const auto stats = pParty->pCharacters.rosterAt(0)._stats;
        const auto skills = pParty->pCharacters.rosterAt(0).pActiveSkills;
        const int face = pParty->pCharacters.rosterAt(0).uCurrentFace;
        if (escape)
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        else
            game.pressGuiButton("PartyCreation_Cancel");
        game.tick(2);
        ASSERT_EQ(GetCurrentMenuID(), MENU_MAIN);
        // Fail before another key if an owner pointer or its text survives creation retirement.
        ASSERT_TRUE(keyboardInputHandler->GetTextInput().empty());
        EXPECT_EQ(pParty->pCharacters.rosterAt(0).name, "ari");
        EXPECT_EQ(pParty->pCharacters.rosterAt(0)._stats, stats);
        EXPECT_EQ(pParty->pCharacters.rosterAt(0).pActiveSkills, skills);
        EXPECT_EQ(pParty->pCharacters.rosterAt(0).uCurrentFace, face);
        ASSERT_NO_FATAL_FAILURE(expectNativeCreationNameIdentity());
        ASSERT_NO_FATAL_FAILURE(enterNativeKnightCreation(game));
        EXPECT_EQ(pGUIWindow_CurrentMenu->keyboard_input_status, WINDOW_INPUT_NONE);
        ASSERT_NO_FATAL_FAILURE(expectNativeCreationNameIdentity());
        game.pressGuiButton("PartyCreation_Name");
        game.tick();
        ASSERT_EQ(keyboardInputHandler->GetTextInput(), pParty->pCharacters.rosterAt(0).name);
        ASSERT_NO_FATAL_FAILURE(eraseCreationNameThroughInput(game));
        pressCreationNameKeys(game, {PlatformKey::KEY_B, PlatformKey::KEY_RETURN});
        EXPECT_EQ(pParty->pCharacters.rosterAt(0).name, "b");
    }
}

GAME_TEST(MM8CreationNames, ActualOkPublishesTheCurrentDraftWithoutReturnOnlyAfterValidChoices) {
    for (int scene : {0, 1, 2}) {
        SCOPED_TRACE(scene == 0 ? "First name through OK" : scene == 1 ? "Replace committed name through OK" :
            "Empty draft overrides committed name through OK");
        const std::string draft = scene == 2 ? "" : "bea";
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(enterNativeKnightCreation(game));
        if (scene != 0) {
            game.pressGuiButton("PartyCreation_Name");
            game.tick();
            ASSERT_NO_FATAL_FAILURE(eraseCreationNameThroughInput(game));
            pressCreationNameKeys(game, {PlatformKey::KEY_A, PlatformKey::KEY_R, PlatformKey::KEY_I, PlatformKey::KEY_RETURN});
            ASSERT_EQ(pParty->pCharacters.rosterAt(0).name, "ari");
        }
        const std::string prior = pParty->pCharacters.rosterAt(0).name;
        game.pressGuiButton("PartyCreation_Name");
        game.tick();
        ASSERT_EQ(keyboardInputHandler->GetTextInput(), prior);
        ASSERT_NO_FATAL_FAILURE(eraseCreationNameThroughInput(game));
        if (!draft.empty())
            pressCreationNameKeys(game, {PlatformKey::KEY_B, PlatformKey::KEY_E, PlatformKey::KEY_A});
        ASSERT_EQ(keyboardInputHandler->GetTextInput(), draft);
        ASSERT_EQ(pParty->pCharacters.rosterAt(0).name, prior);
        ASSERT_GT(CharacterCreation_GetUnspentAttributePointCount(), 0);
        game.pressGuiButton("PartyCreation_OK"); // Invalid choices cannot publish the pending widget text.
        game.tick(2);
        ASSERT_EQ(current_screen_type, SCREEN_PARTY_CREATION);
        EXPECT_EQ(pParty->pCharacters.rosterAt(0).name, prior);
        EXPECT_EQ(keyboardInputHandler->GetTextInput(), draft);
        ASSERT_NO_FATAL_FAILURE(expectNativeCreationNameIdentity());
        ASSERT_NO_FATAL_FAILURE(prepareNativeCreationChoicesWithoutAName(game));
        ASSERT_EQ(pGUIWindow_CurrentMenu->keyboard_input_status, WINDOW_INPUT_IN_PROGRESS);
        ASSERT_EQ(keyboardInputHandler->GetTextInput(), draft);
        ASSERT_EQ(pParty->pCharacters.rosterAt(0).name, prior);
        const auto stats = pParty->pCharacters.rosterAt(0)._stats;
        const auto skills = pParty->pCharacters.rosterAt(0).pActiveSkills;
        const auto racialSkills = pParty->pCharacters.rosterAt(0).mm8ActiveSkills;
        const int face = pParty->pCharacters.rosterAt(0).uCurrentFace;
        const int voice = pParty->pCharacters.rosterAt(0).uVoiceID;
        ASSERT_NO_FATAL_FAILURE(finishNameCreationThroughInput(game)); // No Return since the draft was entered.
        const auto &hero = pParty->pCharacters.rosterAt(0);
        EXPECT_EQ(hero.name, draft);
        EXPECT_EQ(hero._stats, stats);
        EXPECT_EQ(hero.pActiveSkills, skills);
        EXPECT_EQ(hero.mm8ActiveSkills, racialSkills);
        EXPECT_EQ(hero.uCurrentFace, face);
        EXPECT_EQ(hero.uVoiceID, voice);
    }
}

GAME_TEST(MM8CreationNames, StaleResourcesOrSessionCannotPublishThePendingNameOrStartingGrants) {
    for (bool resetSession : {false, true}) {
        SCOPED_TRACE(resetSession ? "Replaced party session" : "Replaced resource generation");
        test.prepareForNextTest();
        creation_test::Fixture fixture(game);
        ASSERT_NO_FATAL_FAILURE(creation_test::chooseStarting(game));
        ASSERT_NO_FATAL_FAILURE(prepareNativeCreationChoicesWithoutAName(game));
        game.pressGuiButton("PartyCreation_Name");
        game.tick();
        ASSERT_NO_FATAL_FAILURE(eraseCreationNameThroughInput(game));
        pressCreationNameKeys(game, {PlatformKey::KEY_B, PlatformKey::KEY_E, PlatformKey::KEY_A});
        ASSERT_EQ(keyboardInputHandler->GetTextInput(), "bea");
        if (resetSession)
            game.runGameRoutine([] { pParty->Reset(); }); // The actual old window retains a now-stale session owner.
        else
            engine->_mm8SessionResources = creation_test::provider(); // Same definitions, distinct owning generation.
        const auto before = pParty->pCharacters.rosterAt(0);
        game.pressGuiButton("PartyCreation_OK");
        game.tick(2);
        ASSERT_EQ(current_screen_type, SCREEN_PARTY_CREATION);
        ASSERT_EQ(keyboardInputHandler->GetTextInput(), "bea");
        // Exercise the same final admission even if a stale queued OK was ignored before reaching it.
        EXPECT_FALSE(static_cast<GUIWindow_MM8PartyCreation *>(pGUIWindow_CurrentMenu.get())->completeCreation());
        const auto &hero = pParty->pCharacters.rosterAt(0);
        EXPECT_EQ(hero.name, before.name);
        EXPECT_EQ(hero.classType, before.classType);
        EXPECT_EQ(hero.mm8ClassForm, before.mm8ClassForm);
        EXPECT_EQ(hero.mm8Appearance, before.mm8Appearance);
        EXPECT_EQ(hero._stats, before._stats);
        EXPECT_EQ(hero.pActiveSkills, before.pActiveSkills);
        EXPECT_EQ(hero.mm8ActiveSkills, before.mm8ActiveSkills);
        EXPECT_EQ(hero.uCurrentFace, before.uCurrentFace);
        EXPECT_EQ(hero.uVoiceID, before.uVoiceID);
        EXPECT_EQ(hero.inventory.size(), before.inventory.size());
    }
}

static void postCreationNameText(EngineController &game, std::string text) {
    auto event = std::make_unique<PlatformTextInputEvent>();
    event->type = EVENT_TEXT_INPUT;
    event->window = application->window();
    event->text = std::move(text);
    game.postEvent(std::move(event));
    game.tick();
}

static void expectNativeNameEdit(std::string_view text, size_t cursor, bool insert = true) {
    ASSERT_EQ(current_screen_type, SCREEN_PARTY_CREATION);
    EXPECT_EQ(pGUIWindow_CurrentMenu->keyboard_input_status, WINDOW_INPUT_IN_PROGRESS);
    EXPECT_EQ(keyboardInputHandler->GetTextInput(), text);
    EXPECT_EQ(keyboardInputHandler->GetTextInputCursor(), cursor);
    EXPECT_EQ(keyboardInputHandler->IsTextInputInsertMode(), insert);
    EXPECT_TRUE(keyboardInputHandler->UsesTextInputEvents());
}

static void startEmptyNativeNameEdit(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(enterNativeKnightCreation(game));
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    ASSERT_TRUE(keyboardInputHandler->UsesTextInputEvents());
    ASSERT_NO_FATAL_FAILURE(eraseCreationNameThroughInput(game));
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("", 0));
}

GAME_TEST(MM8CreationNames, NativeCaretNavigationAndDeletionUseIndependentLiteralPositions) {
    ASSERT_NO_FATAL_FAILURE(startEmptyNativeNameEdit(game));
    const std::string retained = pParty->pCharacters.rosterAt(0).name;
    const auto stats = pParty->pCharacters.rosterAt(0)._stats;
    const auto skills = pParty->pCharacters.rosterAt(0).pActiveSkills;
    const int face = pParty->pCharacters.rosterAt(0).uCurrentFace;
    postCreationNameText(game, "abcd");
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("abcd", 4));
    pressCreationNameKeys(game, {PlatformKey::KEY_HOME});
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("abcd", 0));
    pressCreationNameKeys(game, {PlatformKey::KEY_RIGHT});
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("abcd", 1));
    postCreationNameText(game, "X");
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("aXbcd", 2));
    pressCreationNameKeys(game, {PlatformKey::KEY_DELETE});
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("aXcd", 2));
    pressCreationNameKeys(game, {PlatformKey::KEY_BACKSPACE});
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("acd", 1));
    pressCreationNameKeys(game, {PlatformKey::KEY_END, PlatformKey::KEY_BACKSPACE});
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("ac", 2));
    pressCreationNameKeys(game, {PlatformKey::KEY_HOME, PlatformKey::KEY_BACKSPACE, PlatformKey::KEY_UP});
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("ac", 0));
    pressCreationNameKeys(game, {PlatformKey::KEY_DOWN});
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("ac", 1));
    pressCreationNameKeys(game, {PlatformKey::KEY_LEFT});
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("ac", 0));
    pressCreationNameKeys(game, {PlatformKey::KEY_RIGHT, PlatformKey::KEY_END, PlatformKey::KEY_DOWN, PlatformKey::KEY_DELETE});
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("ac", 2));
    EXPECT_EQ(pParty->pCharacters.rosterAt(0).name, retained);
    EXPECT_EQ(pParty->pCharacters.rosterAt(0)._stats, stats);
    EXPECT_EQ(pParty->pCharacters.rosterAt(0).pActiveSkills, skills);
    EXPECT_EQ(pParty->pCharacters.rosterAt(0).uCurrentFace, face);
    ASSERT_NO_FATAL_FAILURE(expectNativeCreationNameIdentity());
    pressCreationNameKeys(game, {PlatformKey::KEY_RETURN});
    EXPECT_EQ(pParty->pCharacters.rosterAt(0).name, "ac");
    EXPECT_FALSE(keyboardInputHandler->UsesTextInputEvents());
}

GAME_TEST(MM8CreationNames, NativeOverwriteCanReplaceAtThirtyOneButCannotAppendBeyondIt) {
    ASSERT_NO_FATAL_FAILURE(startEmptyNativeNameEdit(game));
    auto font = GUIFont::LoadFont("create.fnt");
    ASSERT_GE(font->GetLineWidth(std::string(31, 'a')), 120); // Declared overwidth fixture.
    postCreationNameText(game, std::string(31, 'a'));
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit(std::string(31, 'a'), 31));
    pressCreationNameKeys(game, {PlatformKey::KEY_HOME, PlatformKey::KEY_INSERT});
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit(std::string(31, 'a'), 0, false));
    postCreationNameText(game, "b");
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("b" + std::string(30, 'a'), 1, false));
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("b" + std::string(30, 'a'), 1, false));
    pressCreationNameKeys(game, {PlatformKey::KEY_END});
    postCreationNameText(game, "c");
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("b" + std::string(30, 'a'), 31, false));
    pressCreationNameKeys(game, {PlatformKey::KEY_INSERT});
    postCreationNameText(game, "d");
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("b" + std::string(30, 'a'), 31));
    pressCreationNameKeys(game, {PlatformKey::KEY_HOME, PlatformKey::KEY_RIGHT, PlatformKey::KEY_DELETE});
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("b" + std::string(29, 'a'), 1));
    postCreationNameText(game, "x"); // Native overwidth insertion fits its visible suffix and moves caret to End.
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("bx" + std::string(29, 'a'), 31));
    postCreationNameText(game, "y");
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("bx" + std::string(29, 'a'), 31));
    pressCreationNameKeys(game, {PlatformKey::KEY_END, PlatformKey::KEY_BACKSPACE});
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("bx" + std::string(28, 'a'), 30));
    postCreationNameText(game, "z");
    const std::string accepted = "bx" + std::string(28, 'a') + "z";
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit(accepted, 31));
    pressCreationNameKeys(game, {PlatformKey::KEY_HOME, PlatformKey::KEY_INSERT});
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit(accepted, 0, false));
    pressCreationNameKeys(game, {PlatformKey::KEY_RETURN});
    ASSERT_EQ(pParty->pCharacters.rosterAt(0).name, accepted);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit(accepted, 0, false)); // The same native widget retains its caret/mode.
    EXPECT_EQ(keyboardInputHandler->GetTextInputViewStart(), 0u);
    ASSERT_NO_FATAL_FAILURE(expectNativeCreationNameIdentity());
}

GAME_TEST(MM8CreationNames, NativeTextEventsAdmitExactlyPrintableAsciiAndDoNotDuplicatePhysicalKeys) {
    ASSERT_NO_FATAL_FAILURE(startEmptyNativeNameEdit(game));
    // Production receives a physical key and its text as distinct events. Only text may insert in native mode.
    for (auto type : {EVENT_KEY_PRESS, EVENT_KEY_RELEASE}) {
        auto key = std::make_unique<PlatformKeyEvent>();
        key->type = type;
        key->window = application->window();
        key->key = PlatformKey::KEY_A;
        key->mods = 0;
        key->isAutoRepeat = false;
        game.postEvent(std::move(key));
    }
    game.tick();
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("", 0));
    postCreationNameText(game, "A");
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("A", 1));
    pressCreationNameKeys(game, {PlatformKey::KEY_BACKSPACE});
    for (int byte = 32; byte <= 126; ++byte) {
        SCOPED_TRACE(byte);
        const std::string expected(1, static_cast<char>(byte));
        postCreationNameText(game, expected);
        ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit(expected, 1));
        pressCreationNameKeys(game, {PlatformKey::KEY_BACKSPACE});
        ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("", 0));
    }
    postCreationNameText(game, "AZ");
    pressCreationNameKeys(game, {PlatformKey::KEY_HOME, PlatformKey::KEY_RIGHT});
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("AZ", 1));
    for (int byte = 0; byte <= 255; ++byte) {
        if (byte >= 32 && byte <= 126)
            continue;
        SCOPED_TRACE(byte);
        postCreationNameText(game, std::string(1, static_cast<char>(byte)));
        ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("AZ", 1));
    }
    for (const std::string &utf8 : {std::string("\xC3\xA9"), std::string("\xE2\x82\xAC"), std::string("\xF0\x9F\x90\x89")}) {
        postCreationNameText(game, utf8); // All constituent high bytes are outside the owned native default grammar.
        ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("AZ", 1));
    }
    pressCreationNameKeys(game, {PlatformKey::KEY_END});
    ASSERT_NO_FATAL_FAILURE(eraseCreationNameThroughInput(game));
    postCreationNameText(game, "O'Neil-2_!");
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("O'Neil-2_!", 10));
    ASSERT_NO_FATAL_FAILURE(prepareNativeCreationChoicesWithoutAName(game));
    ASSERT_NO_FATAL_FAILURE(finishNameCreationThroughInput(game)); // Ordinary OK consumes exact current text, no Return.
    EXPECT_EQ(pParty->pCharacters.rosterAt(0).name, "O'Neil-2_!");
    EXPECT_FALSE(keyboardInputHandler->UsesTextInputEvents());
}

GAME_TEST(MM8CreationNames, NativeEditingProcessesEachDeliveredRepeatOnceWithoutATextRepeatTimer) {
    ASSERT_NO_FATAL_FAILURE(startEmptyNativeNameEdit(game));
    postCreationNameText(game, "abcde");
    pressCreationNameKeys(game, {PlatformKey::KEY_HOME});
    game.pressKey(PlatformKey::KEY_RIGHT);
    game.tick();
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("abcde", 1));
    game.pressAutoRepeatedKey(PlatformKey::KEY_RIGHT);
    game.tick();
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("abcde", 2));
    game.pressAutoRepeatedKey(PlatformKey::KEY_RIGHT);
    game.tick();
    game.releaseKey(PlatformKey::KEY_RIGHT);
    game.tick();
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("abcde", 3));
    game.pressAutoRepeatedKey(PlatformKey::KEY_DELETE);
    game.tick();
    game.releaseKey(PlatformKey::KEY_DELETE);
    game.tick();
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("abce", 3));
    game.pressAutoRepeatedKey(PlatformKey::KEY_BACKSPACE);
    game.tick();
    game.releaseKey(PlatformKey::KEY_BACKSPACE);
    game.tick();
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("abe", 2));
    game.pressAutoRepeatedKey(PlatformKey::KEY_INSERT);
    game.tick();
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("abe", 2, false));
    game.pressAutoRepeatedKey(PlatformKey::KEY_INSERT);
    game.tick();
    game.releaseKey(PlatformKey::KEY_INSERT);
    game.tick();
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("abe", 2));
    for (int repeat = 0; repeat < 8; ++repeat) {
        game.pressAutoRepeatedKey(PlatformKey::KEY_UP);
        game.tick();
    }
    game.releaseKey(PlatformKey::KEY_UP);
    game.tick();
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("abe", 0));
    for (int repeat = 0; repeat < 8; ++repeat) {
        game.pressAutoRepeatedKey(PlatformKey::KEY_DOWN);
        game.tick();
    }
    game.releaseKey(PlatformKey::KEY_DOWN);
    game.tick();
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("abe", 3));
    ASSERT_NO_FATAL_FAILURE(eraseCreationNameThroughInput(game));
    game.pressKey(PlatformKey::KEY_A);
    game.tick();
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("a", 1));
    game.tick(40); // Holding the key without delivered repeat/text events must not invent extra characters.
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("a", 1));
    game.pressAutoRepeatedKey(PlatformKey::KEY_A);
    game.tick();
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("aa", 2));
    game.pressAutoRepeatedKey(PlatformKey::KEY_A);
    game.tick();
    game.releaseKey(PlatformKey::KEY_A);
    game.tick();
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("aaa", 3));
    ASSERT_NO_FATAL_FAILURE(expectNativeCreationNameIdentity());
}

GAME_TEST(MM8CreationNames, NativeTextOwnerRetirementResetsModeAndIgnoresLateTextEvents) {
    for (bool escape : {false, true}) {
        SCOPED_TRACE(escape ? "Whole-screen Escape" : "Creation Cancel");
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(startEmptyNativeNameEdit(game));
        const std::string retained = pParty->pCharacters.rosterAt(0).name;
        postCreationNameText(game, "abcd");
        pressCreationNameKeys(game, {PlatformKey::KEY_HOME, PlatformKey::KEY_RIGHT, PlatformKey::KEY_INSERT});
        ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("abcd", 1, false));
        if (escape)
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        else
            game.pressGuiButton("PartyCreation_Cancel");
        game.tick(2);
        ASSERT_EQ(GetCurrentMenuID(), MENU_MAIN);
        ASSERT_TRUE(keyboardInputHandler->GetTextInput().empty());
        EXPECT_EQ(keyboardInputHandler->GetTextInputCursor(), 0u);
        EXPECT_TRUE(keyboardInputHandler->IsTextInputInsertMode());
        EXPECT_FALSE(keyboardInputHandler->UsesTextInputEvents());
        EXPECT_EQ(pParty->pCharacters.rosterAt(0).name, retained);
        postCreationNameText(game, "late!");
        EXPECT_TRUE(keyboardInputHandler->GetTextInput().empty());
        EXPECT_EQ(keyboardInputHandler->GetTextInputCursor(), 0u);
        EXPECT_FALSE(keyboardInputHandler->UsesTextInputEvents());
        EXPECT_EQ(pParty->pCharacters.rosterAt(0).name, retained);
        ASSERT_NO_FATAL_FAILURE(enterNativeKnightCreation(game));
        EXPECT_EQ(pGUIWindow_CurrentMenu->keyboard_input_status, WINDOW_INPUT_NONE);
        game.pressGuiButton("PartyCreation_Name");
        game.tick();
        const std::string current = pParty->pCharacters.rosterAt(0).name;
        ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit(current, current.size()));
        ASSERT_NO_FATAL_FAILURE(eraseCreationNameThroughInput(game));
        postCreationNameText(game, "ari");
        pressCreationNameKeys(game, {PlatformKey::KEY_RETURN});
        EXPECT_EQ(pParty->pCharacters.rosterAt(0).name, "ari");
        EXPECT_FALSE(keyboardInputHandler->UsesTextInputEvents());
        ASSERT_NO_FATAL_FAILURE(expectNativeCreationNameIdentity());
    }
}

GAME_TEST(MM8CreationNames, NativeLongNameScrollsInFiveByteStepsAndDeleteKeepsItsViewport) {
    ASSERT_NO_FATAL_FAILURE(startEmptyNativeNameEdit(game));
    // Owned create.fnt full glyph advances independently pin Home0/0, Right20=20/10 and End31/19.
    const std::string full = "ABCDEFGHIJKLMNOPQRSTUVWXYZ12345";
    postCreationNameText(game, full);
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit(full, 31));
    EXPECT_EQ(keyboardInputHandler->GetTextInputViewStart(), 19u);
    pressCreationNameKeys(game, {PlatformKey::KEY_HOME});
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit(full, 0));
    EXPECT_EQ(keyboardInputHandler->GetTextInputViewStart(), 0u);
    for (int step = 0; step < 20; ++step)
        pressCreationNameKeys(game, {PlatformKey::KEY_RIGHT});
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit(full, 20));
    EXPECT_EQ(keyboardInputHandler->GetTextInputViewStart(), 10u);
    for (int step = 0; step < 10; ++step)
        pressCreationNameKeys(game, {PlatformKey::KEY_LEFT});
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit(full, 10));
    EXPECT_EQ(keyboardInputHandler->GetTextInputViewStart(), 5u);
    for (int step = 0; step < 5; ++step)
        pressCreationNameKeys(game, {PlatformKey::KEY_LEFT});
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit(full, 5));
    EXPECT_EQ(keyboardInputHandler->GetTextInputViewStart(), 0u);
    pressCreationNameKeys(game, {PlatformKey::KEY_END});
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit(full, 31));
    EXPECT_EQ(keyboardInputHandler->GetTextInputViewStart(), 19u);
    for (int step = 0; step < 11; ++step)
        pressCreationNameKeys(game, {PlatformKey::KEY_LEFT});
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit(full, 20));
    EXPECT_EQ(keyboardInputHandler->GetTextInputViewStart(), 19u);
    for (int step = 0; step < 11; ++step)
        pressCreationNameKeys(game, {PlatformKey::KEY_DELETE});
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("ABCDEFGHIJKLMNOPQRST", 20));
    EXPECT_EQ(keyboardInputHandler->GetTextInputViewStart(), 19u); // Native creation Label+D0==2 does not reveal prefix.
    pressCreationNameKeys(game, {PlatformKey::KEY_DELETE});
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("ABCDEFGHIJKLMNOPQRST", 20));
    EXPECT_EQ(keyboardInputHandler->GetTextInputViewStart(), 19u);
    pressCreationNameKeys(game, {PlatformKey::KEY_HOME});
    ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("ABCDEFGHIJKLMNOPQRST", 0));
    EXPECT_EQ(keyboardInputHandler->GetTextInputViewStart(), 0u); // Home explicitly recovers the hidden prefix.
    ASSERT_NO_FATAL_FAILURE(expectNativeCreationNameIdentity());
}

GAME_TEST(MM8CreationNames, NativeTextEventsUseOnlyTheirWindowAndRestoreBothPriorOsStates) {
    bool original = false;
    game.runGameRoutine([&] { original = application->window()->isTextInputActive(); });
    ScopeGuard restore([&] {
        game.goToMainMenu(); // Retire any live owner before restoring the outer platform state.
        game.runGameRoutine([&] { application->window()->setTextInputActive(original); });
    });
    std::unique_ptr<NullPlatform> foreignPlatform;
    std::unique_ptr<PlatformWindow> foreignWindow;
    bool foreignStarted = false;
    game.runGameRoutine([&] {
        foreignPlatform = std::make_unique<NullPlatform>(NullPlatformOptions{});
        foreignWindow = foreignPlatform->createWindow();
        if (foreignWindow)
            foreignStarted = foreignWindow->setTextInputActive(true);
    });
    ScopeGuard destroyForeign([&] {
        game.runGameRoutine([&] { foreignWindow.reset(); foreignPlatform.reset(); });
    });
    ASSERT_NE(foreignWindow, nullptr);
    ASSERT_TRUE(foreignStarted);
    const auto osActive = [&] {
        bool active = false;
        game.runGameRoutine([&] { active = application->window()->isTextInputActive(); });
        return active;
    };
    for (bool prior : {false, true}) {
        SCOPED_TRACE(prior ? "Prior OS text active" : "Prior OS text inactive");
        game.goToMainMenu();
        bool configured = false;
        game.runGameRoutine([&] { configured = application->window()->setTextInputActive(prior); });
        ASSERT_TRUE(configured);
        ASSERT_EQ(osActive(), prior);
        ASSERT_NO_FATAL_FAILURE(startEmptyNativeNameEdit(game));
        ASSERT_TRUE(osActive());
        postCreationNameText(game, "abc");
        ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("abc", 3));
        for (PlatformWindow *source : {foreignWindow.get(), static_cast<PlatformWindow *>(nullptr)}) {
            auto event = std::make_unique<PlatformTextInputEvent>();
            event->type = EVENT_TEXT_INPUT;
            event->window = source;
            event->text = "foreign!";
            game.postEvent(std::move(event));
            game.tick(); // Deliver while the real distinct foreign window remains alive.
            ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("abc", 3));
            EXPECT_TRUE(osActive());
        }
        pressCreationNameKeys(game, {PlatformKey::KEY_RETURN});
        ASSERT_EQ(pParty->pCharacters.rosterAt(0).name, "abc");
        ASSERT_FALSE(keyboardInputHandler->UsesTextInputEvents());
        ASSERT_EQ(osActive(), prior);
        game.pressGuiButton("PartyCreation_Name");
        game.tick();
        ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("abc", 3));
        ASSERT_TRUE(osActive());
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick(2);
        ASSERT_EQ(GetCurrentMenuID(), MENU_MAIN);
        ASSERT_TRUE(keyboardInputHandler->GetTextInput().empty());
        EXPECT_FALSE(keyboardInputHandler->UsesTextInputEvents());
        ASSERT_EQ(osActive(), prior);
        ASSERT_NO_FATAL_FAILURE(enterNativeKnightCreation(game));
        game.pressGuiButton("PartyCreation_Name");
        game.tick();
        ASSERT_TRUE(keyboardInputHandler->UsesTextInputEvents());
        ASSERT_TRUE(osActive());
        game.pressGuiButton("PartyCreation_Cancel");
        game.tick(2);
        ASSERT_EQ(GetCurrentMenuID(), MENU_MAIN);
        ASSERT_TRUE(keyboardInputHandler->GetTextInput().empty());
        EXPECT_FALSE(keyboardInputHandler->UsesTextInputEvents());
        ASSERT_EQ(osActive(), prior);
    }
}
