#include <algorithm>
#include <array>
#include <string>
#include <charconv>
#include <string_view>
#include <system_error>
#include <cstdlib>
#include <memory>
#include <optional>
#include <initializer_list>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "MM8CreationTestHelpers.h"
#include "MM8PaperdollAuditHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Engine/EngineCallObserver.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8CharacterClass.h"
#include "Engine/MM8/MM8ClassFormManifest.h"
#include "Engine/MM8/MM8PcNames.h"
#include "Engine/MM8/MM8Portraits.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/MM8ItemSnapshot.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Resources/ResourceManager.h"

#include "GUI/UI/UICharacter.h"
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

static bool isPcName(const Character &hero, std::string_view name) {
    const mm8::PcNames pcNames = mm8::parsePcNames(engine->resources()->eventsData("pcnames.txt"));
    return std::ranges::contains(pcNames.names(hero.classType, hero.uSex), name);
}

static std::string shownCreationName(const TestMultiTape<DrawnText> &texts) {
    const auto shown = std::ranges::find_if(texts.back(), [](const DrawnText &text) { return text.position == Pointi(70, 77); });
    return shown == texts.back().end() ? std::string("<no name field>") : shown->text;
}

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

static void captureNativeStartingLoadout(EngineController &game, TestController &test, CommonTapeRecorder &tapes,
                                        const char *stem);

GAME_TEST(MM8CreationLayout, DISABLED_NativeSkillLayoutCapture) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *stem = std::getenv("MM8_NATIVE_CREATION_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    if (const char *mode = std::getenv("MM8_NATIVE_CREATION_CAPTURE_MODE");
        mode && std::string_view(mode) == "starting-loadout") {
        ASSERT_NO_FATAL_FAILURE(captureNativeStartingLoadout(game, test, tapes, stem));
        return;
    }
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
        mode && std::string_view(mode) == "point-budget") {
        // Two actual-input views of the native Troll point controls, not an OK/first-map or save proof.
        const auto click = [&](std::string_view button) {
            game.pressGuiButton(button);
            game.tick(2);
        };
        for (int attempt = 0; attempt < mm8::kStartingFaceCount &&
             mm8::characterClassIdentity(pParty->pCharacters.rosterAt(0)).nativeShadow != 6; ++attempt)
            click("PartyCreation_FaceNext");
        auto &hero = pParty->pCharacters.rosterAt(0);
        const auto identity = mm8::characterClassIdentity(hero);
        ASSERT_EQ(identity.nativeShadow, 6);
        ASSERT_FALSE(hero.mm8ClassForm);
        ASSERT_FALSE(hero.mm8Appearance);
        const auto instance = pParty->pCharacters.mm8BindingForRoster(0).instanceId;
        const auto face = hero.uCurrentFace;
        const auto voice = hero.uVoiceID;
        const auto sex = hero.uSex;
        std::string name = hero.name;
        const auto mandatorySkills = hero.pActiveSkills;
        GUIWindow *const creationWindow = pGUIWindow_CurrentMenu.get();
        const auto stats = [&] {
            std::array<int, 7> result;
            for (int index = 0; index < 7; ++index)
                result[index] = hero._stats[static_cast<Attribute>(index)];
            return result;
        };
        const auto expectState = [&](const std::array<int, 7> &expected, int points) {
            ASSERT_EQ(current_screen_type, SCREEN_PARTY_CREATION);
            ASSERT_EQ(pGUIWindow_CurrentMenu.get(), creationWindow);
            ASSERT_EQ(pGUIWindow_CurrentMenu->keyboard_input_status, WINDOW_INPUT_NONE);
            ASSERT_FALSE(keyboardInputHandler->UsesTextInputEvents());
            ASSERT_EQ(stats(), expected);
            ASSERT_EQ(CharacterCreation_GetUnspentAttributePointCount(), points);
            EXPECT_EQ(mm8::characterClassIdentity(hero), identity);
            EXPECT_EQ(pParty->pCharacters.mm8BindingForRoster(0).instanceId, instance);
            EXPECT_EQ(hero.uCurrentFace, face);
            EXPECT_EQ(hero.uVoiceID, voice);
            EXPECT_EQ(hero.uSex, sex);
            EXPECT_EQ(hero.name, name);
            EXPECT_FALSE(hero.mm8Appearance);
        };
        const auto progress = [&](const char *suffix) {
            const bool wasTaping = test.isTaping();
            if (wasTaping)
                test.stopTaping();
            capture(suffix); // Existing full-frame production window drawing and guarded destination.
            if (wasTaping)
                test.startTaping();
        };
        ASSERT_NO_FATAL_FAILURE(expectState({14, 7, 7, 14, 11, 11, 11}, 15));
        const auto &might = mm8::characterClassForm(hero).rules.startingStats[0];
        ASSERT_EQ(might.base, 14);
        ASSERT_EQ(might.max, 35);
        ASSERT_EQ(might.cost, 1);
        ASSERT_EQ(might.gain, 2);
        for (int step = 0; step < 10; ++step)
            click("PartyCreation_Plus0");
        ASSERT_NO_FATAL_FAILURE(expectState({34, 7, 7, 14, 11, 11, 11}, 5));
        ASSERT_GE(CharacterCreation_GetUnspentAttributePointCount(), might.cost);
        click("PartyCreation_Plus0"); // Full cost remains available; the next native +2 exceeds35.
        ASSERT_NO_FATAL_FAILURE(expectState({34, 7, 7, 14, 11, 11, 11}, 5));
        ASSERT_EQ(hero.pActiveSkills, mandatorySkills);
        progress("points-cap");
        ASSERT_NO_FATAL_FAILURE(expectState({34, 7, 7, 14, 11, 11, 11}, 5));

        click("PartyCreation_Clear");
        name = hero.name; // Clear draws a new name from pcnames.txt.
        ASSERT_NO_FATAL_FAILURE(expectState({14, 7, 7, 14, 11, 11, 11}, 15));
        ASSERT_EQ(hero.pActiveSkills, mandatorySkills);
        for (int step = 0; step < 14; ++step)
            click("PartyCreation_Plus4");
        click("PartyCreation_Plus5");
        ASSERT_NO_FATAL_FAILURE(expectState({14, 7, 7, 14, 25, 12, 11}, 0));
        click("PartyCreation_Skill0");
        click("PartyCreation_Skill1");
        ASSERT_NE(hero.GetSkillIdxByOrder(2), SKILL_INVALID);
        ASSERT_NE(hero.GetSkillIdxByOrder(3), SKILL_INVALID);
        const auto readySkills = hero.pActiveSkills;
        ASSERT_NO_FATAL_FAILURE(expectState({14, 7, 7, 14, 25, 12, 11}, 0));
        progress("points-ready");
        ASSERT_NO_FATAL_FAILURE(expectState({14, 7, 7, 14, 25, 12, 11}, 0));
        ASSERT_EQ(hero.pActiveSkills, readySkills);
        return; // Deliberately do not pressOK or enter a map in this visual control.
    }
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

GAME_TEST(MM8RegisteredCreation, HeldSkillHelpShowsCurrentPromotionAndUnavailableMasteriesAndRefreshesWithTheClass) {
    creation_test::Fixture fixture(game, true);
    creation_test::chooseStarting(game);
    auto &hero = pParty->pCharacters.rosterAt(0);
    ASSERT_EQ(hero.GetSkillIdxByOrder(0), SKILL_AXE);
    const auto stats = hero._stats;
    const auto skills = hero.mm8ActiveSkills;
    auto text = tapes.drawnTexts();
    test.startTaping();
    const auto hasMastery = [&](Color color, Mastery mastery) {
        const std::string expected = fmt::format("{::}{}", color.tag(), localization->masteryName(mastery));
        return std::ranges::any_of(text.back(), [&](const DrawnText &line) { return line.text.find(expected) != std::string::npos; });
    };
    game.pressButton(BUTTON_RIGHT, {245, 116});
    for (int frame = 0; frame < 3; ++frame) {
        game.tick();
        EXPECT_TRUE(hasMastery(colorTable.White, MASTERY_EXPERT));
        EXPECT_TRUE(hasMastery(colorTable.Yellow, MASTERY_MASTER));
        EXPECT_TRUE(hasMastery(colorTable.Red, MASTERY_GRANDMASTER));
        EXPECT_EQ(current_screen_type, SCREEN_PARTY_CREATION);
    }
    game.releaseButton(BUTTON_RIGHT, {245, 116});
    game.tick();
    EXPECT_EQ(hero._stats, stats);
    EXPECT_EQ(hero.mm8ActiveSkills, skills);
    game.pressGuiButton("PartyCreation_ClassNext");
    game.tick();
    ASSERT_EQ(mm8::characterClassIdentity(hero), creation_test::second());
    game.pressButton(BUTTON_RIGHT, {245, 116});
    game.tick();
    EXPECT_TRUE(hasMastery(colorTable.White, MASTERY_GRANDMASTER));
    EXPECT_FALSE(hasMastery(colorTable.Red, MASTERY_GRANDMASTER));
    game.releaseButton(BUTTON_RIGHT, {245, 116});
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
    game.pressAndReleaseButton(BUTTON_LEFT, {172, 304}); // The old plus position now belongs to the displayed bonus.
    game.tick();
    EXPECT_EQ(hero._stats, before);
    game.pressAndReleaseButton(BUTTON_LEFT, {192, 304}); // Expanded MM8 value cell keeps the plus inside the left pane.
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

GAME_TEST(MM8RegisteredCreation, NativeCreationShowsNoClassArrowsWithoutARegisteredClass) {
    // With the Dragoon and Enhanced Minotaur options off and no classes.json, creation should be MM8's own screen with
    // no class arrows. Registered classes should add them.
    const bool startupForms = mm8::mods::dragoonClassEnabled(GameTitle::MM8) ||
        mm8::mods::enhancedMinotaurEnabled(GameTitle::MM8) || ufs->exists(mm8::classFormManifestPath);
    for (bool registered : {false, true}) {
        SCOPED_TRACE(registered);
        test.prepareForNextTest();
        std::optional<creation_test::Fixture> fixture;
        if (registered) {
            fixture.emplace(game);
        } else {
            game.pressGuiButton("MainMenu_NewGame");
            game.tick(2);
        }
        ASSERT_EQ(current_screen_type, SCREEN_PARTY_CREATION);
        const auto &buttons = pGUIWindow_CurrentMenu->vButtons;
        for (std::string_view arrow : {"PartyCreation_ClassPrev", "PartyCreation_ClassNext"})
            EXPECT_EQ(std::ranges::find(buttons, arrow, &GUIButton::id) != buttons.end(), registered || startupForms) << arrow;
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
    creation_test::Fixture fixture(game, std::getenv("ENROTH_MM8_CREATION_MASTERY_HELP_CAPTURE") != nullptr);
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
            std::pair{"stat", Pointi(35, 304)}, std::pair{"class", Pointi(125, 130)},
            std::pair{"skill-page", Pointi(245, 245)}, std::pair{"skill-selected", Pointi(245, 116)}}) {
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
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_GE(pParty->GetPlayingTime(), Time::fromHours(9));
    ASSERT_LT(pParty->GetPlayingTime(), Time::fromHours(10));
    EXPECT_FALSE(pParty->_questBits[static_cast<QuestBit>(232)]); // Native greeting500 is scheduled for10am.
    ASSERT_TRUE(keyboardInputHandler->GetTextInput().empty());
    EXPECT_FALSE(keyboardInputHandler->UsesTextInputEvents());
    ASSERT_NO_FATAL_FAILURE(expectNativeCreationNameIdentity());
}

GAME_TEST(MM8CreationNames, EveryStartingFaceShowsANameFromItsPcNamesColumn) {
    // The MM8 creation screen showed a new hero without a name.
    ASSERT_NO_FATAL_FAILURE(enterNativeKnightCreation(game));
    auto texts = tapes.drawnTexts();
    auto faces = tapes.custom([] { return pParty->pCharacters.rosterAt(0).uCurrentFace; });
    test.startTaping();
    game.tick();
    for (int step = 0; step < mm8::kStartingFaceCount; ++step) {
        SCOPED_TRACE(pParty->pCharacters.rosterAt(0).uCurrentFace);
        EXPECT_TRUE(isPcName(pParty->pCharacters.rosterAt(0), shownCreationName(texts))) << shownCreationName(texts);
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    EXPECT_EQ(faces.size(), mm8::kStartingFaceCount + 1u); // Every starting face, then the first one again.
}

GAME_TEST(MM8CreationNames, FaceChangeReplacesATypedNameWithANameFromPcNames) {
    // MM8 draws a new creation name from pcnames.txt on a face change, also over a name the player typed.
    ASSERT_NO_FATAL_FAILURE(enterNativeKnightCreation(game));
    auto texts = tapes.drawnTexts();
    test.startTaping();
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    pressCreationNameKeys(game, {PlatformKey::KEY_A, PlatformKey::KEY_R, PlatformKey::KEY_I, PlatformKey::KEY_RETURN});
    ASSERT_EQ(shownCreationName(texts), "ari");
    game.pressGuiButton("PartyCreation_FaceNext");
    game.tick();
    EXPECT_TRUE(isPcName(pParty->pCharacters.rosterAt(0), shownCreationName(texts))) << shownCreationName(texts);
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
    ASSERT_TRUE(keyboardInputHandler->GetTextInput().empty()); // The suggested name isn't prefilled.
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
    EXPECT_TRUE(isPcName(pParty->pCharacters.rosterAt(0), pParty->pCharacters.rosterAt(0).name)); // Face arrows draw a new name.
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    pressCreationNameKeys(game, {PlatformKey::KEY_SPACE, PlatformKey::KEY_RETURN});
    ASSERT_EQ(pParty->pCharacters.rosterAt(0).name, " ");
    game.pressGuiButton("PartyCreation_Clear");
    game.tick();
    EXPECT_TRUE(isPcName(pParty->pCharacters.rosterAt(0), pParty->pCharacters.rosterAt(0).name)); // So does Clear.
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
        ASSERT_TRUE(keyboardInputHandler->GetTextInput().empty());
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
        ASSERT_EQ(keyboardInputHandler->GetTextInput(), scene == 0 ? std::string() : prior);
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
        ASSERT_NO_FATAL_FAILURE(expectNativeNameEdit("", 0));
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

namespace creation_points {

struct Frame {
    std::array<int, 7> stats;
    int remaining;
    bool operator==(const Frame &) const = default;
};

struct Owner {
    std::string instance;
    mm8::ClassFormIdentity identity;
    std::array<CombinedSkillValue, 39> skills;
    int face;
    int voice;
    size_t activeCount;
    size_t activeRoster;
    bool operator==(const Owner &) const = default;
};

struct Step {
    int button; // Signed1..7: plus or minus for the independent native stat index0..6.
    int value;
    int remaining;
};

struct Ledger {
    int native;
    int stat;
    int requiredCost; // Only cap/insufficient ledgers need an explicit affordability witness.
    size_t count;
    std::array<Step, 32> steps;
};

// Independent private original-executable audit at0x4FFA2C. No runtime classRules/capture output is an oracle.
static constexpr std::array<int, 7> kClasses = {0, 2, 4, 6, 8, 10, 12};
static constexpr std::array<std::array<int, 7>, 7> kBases = {{
    {{11, 11, 11, 11, 11, 11, 11}},
    {{11, 11, 11, 11, 11, 11, 11}},
    {{11, 11, 11, 11, 11, 11, 11}},
    {{14, 7, 7, 14, 11, 11, 11}},
    {{14, 7, 11, 11, 11, 11, 11}},
    {{11, 11, 11, 7, 14, 11, 11}},
    {{11, 11, 11, 11, 11, 11, 11}},
}};

// Each literal triple is the expected native value/pool after one actual button, frozen before implementation.
static constexpr std::array<Ledger, 49> kRefund = {{
    {0, 0, 0, 7, {{
        {1, 12, 14}, {-1, 11, 15}, {-1, 10, 16}, {-1, 9, 17}, {-1, 9, 17}, {1, 10, 16},
        {1, 11, 15}
    }}},
    {0, 1, 0, 7, {{
        {2, 12, 14}, {-2, 11, 15}, {-2, 10, 16}, {-2, 9, 17}, {-2, 9, 17}, {2, 10, 16},
        {2, 11, 15}
    }}},
    {0, 2, 0, 7, {{
        {3, 12, 14}, {-3, 11, 15}, {-3, 10, 16}, {-3, 9, 17}, {-3, 9, 17}, {3, 10, 16},
        {3, 11, 15}
    }}},
    {0, 3, 0, 7, {{
        {4, 12, 14}, {-4, 11, 15}, {-4, 10, 16}, {-4, 9, 17}, {-4, 9, 17}, {4, 10, 16},
        {4, 11, 15}
    }}},
    {0, 4, 0, 7, {{
        {5, 12, 14}, {-5, 11, 15}, {-5, 10, 16}, {-5, 9, 17}, {-5, 9, 17}, {5, 10, 16},
        {5, 11, 15}
    }}},
    {0, 5, 0, 7, {{
        {6, 12, 14}, {-6, 11, 15}, {-6, 10, 16}, {-6, 9, 17}, {-6, 9, 17}, {6, 10, 16},
        {6, 11, 15}
    }}},
    {0, 6, 0, 7, {{
        {7, 12, 14}, {-7, 11, 15}, {-7, 10, 16}, {-7, 9, 17}, {-7, 9, 17}, {7, 10, 16},
        {7, 11, 15}
    }}},
    {2, 0, 0, 7, {{
        {1, 12, 14}, {-1, 11, 15}, {-1, 10, 16}, {-1, 9, 17}, {-1, 9, 17}, {1, 10, 16},
        {1, 11, 15}
    }}},
    {2, 1, 0, 7, {{
        {2, 12, 14}, {-2, 11, 15}, {-2, 10, 16}, {-2, 9, 17}, {-2, 9, 17}, {2, 10, 16},
        {2, 11, 15}
    }}},
    {2, 2, 0, 7, {{
        {3, 12, 14}, {-3, 11, 15}, {-3, 10, 16}, {-3, 9, 17}, {-3, 9, 17}, {3, 10, 16},
        {3, 11, 15}
    }}},
    {2, 3, 0, 7, {{
        {4, 12, 14}, {-4, 11, 15}, {-4, 10, 16}, {-4, 9, 17}, {-4, 9, 17}, {4, 10, 16},
        {4, 11, 15}
    }}},
    {2, 4, 0, 7, {{
        {5, 12, 14}, {-5, 11, 15}, {-5, 10, 16}, {-5, 9, 17}, {-5, 9, 17}, {5, 10, 16},
        {5, 11, 15}
    }}},
    {2, 5, 0, 7, {{
        {6, 12, 14}, {-6, 11, 15}, {-6, 10, 16}, {-6, 9, 17}, {-6, 9, 17}, {6, 10, 16},
        {6, 11, 15}
    }}},
    {2, 6, 0, 7, {{
        {7, 12, 14}, {-7, 11, 15}, {-7, 10, 16}, {-7, 9, 17}, {-7, 9, 17}, {7, 10, 16},
        {7, 11, 15}
    }}},
    {4, 0, 0, 7, {{
        {1, 12, 14}, {-1, 11, 15}, {-1, 10, 16}, {-1, 9, 17}, {-1, 9, 17}, {1, 10, 16},
        {1, 11, 15}
    }}},
    {4, 1, 0, 7, {{
        {2, 12, 14}, {-2, 11, 15}, {-2, 10, 16}, {-2, 9, 17}, {-2, 9, 17}, {2, 10, 16},
        {2, 11, 15}
    }}},
    {4, 2, 0, 7, {{
        {3, 12, 14}, {-3, 11, 15}, {-3, 10, 16}, {-3, 9, 17}, {-3, 9, 17}, {3, 10, 16},
        {3, 11, 15}
    }}},
    {4, 3, 0, 7, {{
        {4, 12, 14}, {-4, 11, 15}, {-4, 10, 16}, {-4, 9, 17}, {-4, 9, 17}, {4, 10, 16},
        {4, 11, 15}
    }}},
    {4, 4, 0, 7, {{
        {5, 12, 14}, {-5, 11, 15}, {-5, 10, 16}, {-5, 9, 17}, {-5, 9, 17}, {5, 10, 16},
        {5, 11, 15}
    }}},
    {4, 5, 0, 7, {{
        {6, 12, 14}, {-6, 11, 15}, {-6, 10, 16}, {-6, 9, 17}, {-6, 9, 17}, {6, 10, 16},
        {6, 11, 15}
    }}},
    {4, 6, 0, 7, {{
        {7, 12, 14}, {-7, 11, 15}, {-7, 10, 16}, {-7, 9, 17}, {-7, 9, 17}, {7, 10, 16},
        {7, 11, 15}
    }}},
    {6, 0, 0, 7, {{
        {1, 16, 14}, {-1, 14, 15}, {-1, 13, 17}, {-1, 12, 19}, {-1, 12, 19}, {1, 13, 17},
        {1, 14, 15}
    }}},
    {6, 1, 0, 5, {{
        {2, 8, 13}, {-2, 7, 15}, {-2, 5, 16}, {-2, 5, 16}, {2, 7, 15}
    }}},
    {6, 2, 0, 5, {{
        {3, 8, 13}, {-3, 7, 15}, {-3, 5, 16}, {-3, 5, 16}, {3, 7, 15}
    }}},
    {6, 3, 0, 7, {{
        {4, 16, 14}, {-4, 14, 15}, {-4, 13, 17}, {-4, 12, 19}, {-4, 12, 19}, {4, 13, 17},
        {4, 14, 15}
    }}},
    {6, 4, 0, 7, {{
        {5, 12, 14}, {-5, 11, 15}, {-5, 10, 16}, {-5, 9, 17}, {-5, 9, 17}, {5, 10, 16},
        {5, 11, 15}
    }}},
    {6, 5, 0, 7, {{
        {6, 12, 14}, {-6, 11, 15}, {-6, 10, 16}, {-6, 9, 17}, {-6, 9, 17}, {6, 10, 16},
        {6, 11, 15}
    }}},
    {6, 6, 0, 7, {{
        {7, 12, 14}, {-7, 11, 15}, {-7, 10, 16}, {-7, 9, 17}, {-7, 9, 17}, {7, 10, 16},
        {7, 11, 15}
    }}},
    {8, 0, 0, 7, {{
        {1, 16, 14}, {-1, 14, 15}, {-1, 13, 17}, {-1, 12, 19}, {-1, 12, 19}, {1, 13, 17},
        {1, 14, 15}
    }}},
    {8, 1, 0, 5, {{
        {2, 8, 13}, {-2, 7, 15}, {-2, 5, 16}, {-2, 5, 16}, {2, 7, 15}
    }}},
    {8, 2, 0, 7, {{
        {3, 12, 14}, {-3, 11, 15}, {-3, 10, 16}, {-3, 9, 17}, {-3, 9, 17}, {3, 10, 16},
        {3, 11, 15}
    }}},
    {8, 3, 0, 7, {{
        {4, 12, 14}, {-4, 11, 15}, {-4, 10, 16}, {-4, 9, 17}, {-4, 9, 17}, {4, 10, 16},
        {4, 11, 15}
    }}},
    {8, 4, 0, 7, {{
        {5, 12, 14}, {-5, 11, 15}, {-5, 10, 16}, {-5, 9, 17}, {-5, 9, 17}, {5, 10, 16},
        {5, 11, 15}
    }}},
    {8, 5, 0, 7, {{
        {6, 12, 14}, {-6, 11, 15}, {-6, 10, 16}, {-6, 9, 17}, {-6, 9, 17}, {6, 10, 16},
        {6, 11, 15}
    }}},
    {8, 6, 0, 7, {{
        {7, 12, 14}, {-7, 11, 15}, {-7, 10, 16}, {-7, 9, 17}, {-7, 9, 17}, {7, 10, 16},
        {7, 11, 15}
    }}},
    {10, 0, 0, 7, {{
        {1, 12, 14}, {-1, 11, 15}, {-1, 10, 16}, {-1, 9, 17}, {-1, 9, 17}, {1, 10, 16},
        {1, 11, 15}
    }}},
    {10, 1, 0, 7, {{
        {2, 12, 14}, {-2, 11, 15}, {-2, 10, 16}, {-2, 9, 17}, {-2, 9, 17}, {2, 10, 16},
        {2, 11, 15}
    }}},
    {10, 2, 0, 7, {{
        {3, 12, 14}, {-3, 11, 15}, {-3, 10, 16}, {-3, 9, 17}, {-3, 9, 17}, {3, 10, 16},
        {3, 11, 15}
    }}},
    {10, 3, 0, 5, {{
        {4, 8, 13}, {-4, 7, 15}, {-4, 5, 16}, {-4, 5, 16}, {4, 7, 15}
    }}},
    {10, 4, 0, 7, {{
        {5, 16, 14}, {-5, 14, 15}, {-5, 13, 17}, {-5, 12, 19}, {-5, 12, 19}, {5, 13, 17},
        {5, 14, 15}
    }}},
    {10, 5, 0, 7, {{
        {6, 12, 14}, {-6, 11, 15}, {-6, 10, 16}, {-6, 9, 17}, {-6, 9, 17}, {6, 10, 16},
        {6, 11, 15}
    }}},
    {10, 6, 0, 7, {{
        {7, 12, 14}, {-7, 11, 15}, {-7, 10, 16}, {-7, 9, 17}, {-7, 9, 17}, {7, 10, 16},
        {7, 11, 15}
    }}},
    {12, 0, 0, 7, {{
        {1, 12, 14}, {-1, 11, 15}, {-1, 10, 16}, {-1, 9, 17}, {-1, 9, 17}, {1, 10, 16},
        {1, 11, 15}
    }}},
    {12, 1, 0, 7, {{
        {2, 12, 14}, {-2, 11, 15}, {-2, 10, 16}, {-2, 9, 17}, {-2, 9, 17}, {2, 10, 16},
        {2, 11, 15}
    }}},
    {12, 2, 0, 7, {{
        {3, 12, 14}, {-3, 11, 15}, {-3, 10, 16}, {-3, 9, 17}, {-3, 9, 17}, {3, 10, 16},
        {3, 11, 15}
    }}},
    {12, 3, 0, 7, {{
        {4, 12, 14}, {-4, 11, 15}, {-4, 10, 16}, {-4, 9, 17}, {-4, 9, 17}, {4, 10, 16},
        {4, 11, 15}
    }}},
    {12, 4, 0, 7, {{
        {5, 12, 14}, {-5, 11, 15}, {-5, 10, 16}, {-5, 9, 17}, {-5, 9, 17}, {5, 10, 16},
        {5, 11, 15}
    }}},
    {12, 5, 0, 7, {{
        {6, 12, 14}, {-6, 11, 15}, {-6, 10, 16}, {-6, 9, 17}, {-6, 9, 17}, {6, 10, 16},
        {6, 11, 15}
    }}},
    {12, 6, 0, 7, {{
        {7, 12, 14}, {-7, 11, 15}, {-7, 10, 16}, {-7, 9, 17}, {-7, 9, 17}, {7, 10, 16},
        {7, 11, 15}
    }}},
}};

static constexpr std::array<Ledger, 49> kCaps = {{
    {0, 0, 1, 15, {{
        {1, 12, 14}, {1, 13, 13}, {1, 14, 12}, {1, 15, 11}, {1, 16, 10}, {1, 17, 9},
        {1, 18, 8}, {1, 19, 7}, {1, 20, 6}, {1, 21, 5}, {1, 22, 4}, {1, 23, 3},
        {1, 24, 2}, {1, 25, 1}, {1, 25, 1}
    }}},
    {0, 1, 1, 15, {{
        {2, 12, 14}, {2, 13, 13}, {2, 14, 12}, {2, 15, 11}, {2, 16, 10}, {2, 17, 9},
        {2, 18, 8}, {2, 19, 7}, {2, 20, 6}, {2, 21, 5}, {2, 22, 4}, {2, 23, 3},
        {2, 24, 2}, {2, 25, 1}, {2, 25, 1}
    }}},
    {0, 2, 1, 15, {{
        {3, 12, 14}, {3, 13, 13}, {3, 14, 12}, {3, 15, 11}, {3, 16, 10}, {3, 17, 9},
        {3, 18, 8}, {3, 19, 7}, {3, 20, 6}, {3, 21, 5}, {3, 22, 4}, {3, 23, 3},
        {3, 24, 2}, {3, 25, 1}, {3, 25, 1}
    }}},
    {0, 3, 1, 15, {{
        {4, 12, 14}, {4, 13, 13}, {4, 14, 12}, {4, 15, 11}, {4, 16, 10}, {4, 17, 9},
        {4, 18, 8}, {4, 19, 7}, {4, 20, 6}, {4, 21, 5}, {4, 22, 4}, {4, 23, 3},
        {4, 24, 2}, {4, 25, 1}, {4, 25, 1}
    }}},
    {0, 4, 1, 15, {{
        {5, 12, 14}, {5, 13, 13}, {5, 14, 12}, {5, 15, 11}, {5, 16, 10}, {5, 17, 9},
        {5, 18, 8}, {5, 19, 7}, {5, 20, 6}, {5, 21, 5}, {5, 22, 4}, {5, 23, 3},
        {5, 24, 2}, {5, 25, 1}, {5, 25, 1}
    }}},
    {0, 5, 1, 15, {{
        {6, 12, 14}, {6, 13, 13}, {6, 14, 12}, {6, 15, 11}, {6, 16, 10}, {6, 17, 9},
        {6, 18, 8}, {6, 19, 7}, {6, 20, 6}, {6, 21, 5}, {6, 22, 4}, {6, 23, 3},
        {6, 24, 2}, {6, 25, 1}, {6, 25, 1}
    }}},
    {0, 6, 1, 15, {{
        {7, 12, 14}, {7, 13, 13}, {7, 14, 12}, {7, 15, 11}, {7, 16, 10}, {7, 17, 9},
        {7, 18, 8}, {7, 19, 7}, {7, 20, 6}, {7, 21, 5}, {7, 22, 4}, {7, 23, 3},
        {7, 24, 2}, {7, 25, 1}, {7, 25, 1}
    }}},
    {2, 0, 1, 15, {{
        {1, 12, 14}, {1, 13, 13}, {1, 14, 12}, {1, 15, 11}, {1, 16, 10}, {1, 17, 9},
        {1, 18, 8}, {1, 19, 7}, {1, 20, 6}, {1, 21, 5}, {1, 22, 4}, {1, 23, 3},
        {1, 24, 2}, {1, 25, 1}, {1, 25, 1}
    }}},
    {2, 1, 1, 15, {{
        {2, 12, 14}, {2, 13, 13}, {2, 14, 12}, {2, 15, 11}, {2, 16, 10}, {2, 17, 9},
        {2, 18, 8}, {2, 19, 7}, {2, 20, 6}, {2, 21, 5}, {2, 22, 4}, {2, 23, 3},
        {2, 24, 2}, {2, 25, 1}, {2, 25, 1}
    }}},
    {2, 2, 1, 15, {{
        {3, 12, 14}, {3, 13, 13}, {3, 14, 12}, {3, 15, 11}, {3, 16, 10}, {3, 17, 9},
        {3, 18, 8}, {3, 19, 7}, {3, 20, 6}, {3, 21, 5}, {3, 22, 4}, {3, 23, 3},
        {3, 24, 2}, {3, 25, 1}, {3, 25, 1}
    }}},
    {2, 3, 1, 15, {{
        {4, 12, 14}, {4, 13, 13}, {4, 14, 12}, {4, 15, 11}, {4, 16, 10}, {4, 17, 9},
        {4, 18, 8}, {4, 19, 7}, {4, 20, 6}, {4, 21, 5}, {4, 22, 4}, {4, 23, 3},
        {4, 24, 2}, {4, 25, 1}, {4, 25, 1}
    }}},
    {2, 4, 1, 15, {{
        {5, 12, 14}, {5, 13, 13}, {5, 14, 12}, {5, 15, 11}, {5, 16, 10}, {5, 17, 9},
        {5, 18, 8}, {5, 19, 7}, {5, 20, 6}, {5, 21, 5}, {5, 22, 4}, {5, 23, 3},
        {5, 24, 2}, {5, 25, 1}, {5, 25, 1}
    }}},
    {2, 5, 1, 15, {{
        {6, 12, 14}, {6, 13, 13}, {6, 14, 12}, {6, 15, 11}, {6, 16, 10}, {6, 17, 9},
        {6, 18, 8}, {6, 19, 7}, {6, 20, 6}, {6, 21, 5}, {6, 22, 4}, {6, 23, 3},
        {6, 24, 2}, {6, 25, 1}, {6, 25, 1}
    }}},
    {2, 6, 1, 15, {{
        {7, 12, 14}, {7, 13, 13}, {7, 14, 12}, {7, 15, 11}, {7, 16, 10}, {7, 17, 9},
        {7, 18, 8}, {7, 19, 7}, {7, 20, 6}, {7, 21, 5}, {7, 22, 4}, {7, 23, 3},
        {7, 24, 2}, {7, 25, 1}, {7, 25, 1}
    }}},
    {4, 0, 1, 15, {{
        {1, 12, 14}, {1, 13, 13}, {1, 14, 12}, {1, 15, 11}, {1, 16, 10}, {1, 17, 9},
        {1, 18, 8}, {1, 19, 7}, {1, 20, 6}, {1, 21, 5}, {1, 22, 4}, {1, 23, 3},
        {1, 24, 2}, {1, 25, 1}, {1, 25, 1}
    }}},
    {4, 1, 1, 15, {{
        {2, 12, 14}, {2, 13, 13}, {2, 14, 12}, {2, 15, 11}, {2, 16, 10}, {2, 17, 9},
        {2, 18, 8}, {2, 19, 7}, {2, 20, 6}, {2, 21, 5}, {2, 22, 4}, {2, 23, 3},
        {2, 24, 2}, {2, 25, 1}, {2, 25, 1}
    }}},
    {4, 2, 1, 15, {{
        {3, 12, 14}, {3, 13, 13}, {3, 14, 12}, {3, 15, 11}, {3, 16, 10}, {3, 17, 9},
        {3, 18, 8}, {3, 19, 7}, {3, 20, 6}, {3, 21, 5}, {3, 22, 4}, {3, 23, 3},
        {3, 24, 2}, {3, 25, 1}, {3, 25, 1}
    }}},
    {4, 3, 1, 15, {{
        {4, 12, 14}, {4, 13, 13}, {4, 14, 12}, {4, 15, 11}, {4, 16, 10}, {4, 17, 9},
        {4, 18, 8}, {4, 19, 7}, {4, 20, 6}, {4, 21, 5}, {4, 22, 4}, {4, 23, 3},
        {4, 24, 2}, {4, 25, 1}, {4, 25, 1}
    }}},
    {4, 4, 1, 15, {{
        {5, 12, 14}, {5, 13, 13}, {5, 14, 12}, {5, 15, 11}, {5, 16, 10}, {5, 17, 9},
        {5, 18, 8}, {5, 19, 7}, {5, 20, 6}, {5, 21, 5}, {5, 22, 4}, {5, 23, 3},
        {5, 24, 2}, {5, 25, 1}, {5, 25, 1}
    }}},
    {4, 5, 1, 15, {{
        {6, 12, 14}, {6, 13, 13}, {6, 14, 12}, {6, 15, 11}, {6, 16, 10}, {6, 17, 9},
        {6, 18, 8}, {6, 19, 7}, {6, 20, 6}, {6, 21, 5}, {6, 22, 4}, {6, 23, 3},
        {6, 24, 2}, {6, 25, 1}, {6, 25, 1}
    }}},
    {4, 6, 1, 15, {{
        {7, 12, 14}, {7, 13, 13}, {7, 14, 12}, {7, 15, 11}, {7, 16, 10}, {7, 17, 9},
        {7, 18, 8}, {7, 19, 7}, {7, 20, 6}, {7, 21, 5}, {7, 22, 4}, {7, 23, 3},
        {7, 24, 2}, {7, 25, 1}, {7, 25, 1}
    }}},
    {6, 0, 1, 11, {{
        {1, 16, 14}, {1, 18, 13}, {1, 20, 12}, {1, 22, 11}, {1, 24, 10}, {1, 26, 9},
        {1, 28, 8}, {1, 30, 7}, {1, 32, 6}, {1, 34, 5}, {1, 34, 5}
    }}},
    {6, 1, 2, 11, {{
        {-1, 13, 17}, {-1, 12, 19}, {2, 8, 17}, {2, 9, 15}, {2, 10, 13}, {2, 11, 11},
        {2, 12, 9}, {2, 13, 7}, {2, 14, 5}, {2, 15, 3}, {2, 15, 3}
    }}},
    {6, 2, 2, 11, {{
        {-1, 13, 17}, {-1, 12, 19}, {3, 8, 17}, {3, 9, 15}, {3, 10, 13}, {3, 11, 11},
        {3, 12, 9}, {3, 13, 7}, {3, 14, 5}, {3, 15, 3}, {3, 15, 3}
    }}},
    {6, 3, 1, 11, {{
        {4, 16, 14}, {4, 18, 13}, {4, 20, 12}, {4, 22, 11}, {4, 24, 10}, {4, 26, 9},
        {4, 28, 8}, {4, 30, 7}, {4, 32, 6}, {4, 34, 5}, {4, 34, 5}
    }}},
    {6, 4, 1, 15, {{
        {5, 12, 14}, {5, 13, 13}, {5, 14, 12}, {5, 15, 11}, {5, 16, 10}, {5, 17, 9},
        {5, 18, 8}, {5, 19, 7}, {5, 20, 6}, {5, 21, 5}, {5, 22, 4}, {5, 23, 3},
        {5, 24, 2}, {5, 25, 1}, {5, 25, 1}
    }}},
    {6, 5, 1, 15, {{
        {6, 12, 14}, {6, 13, 13}, {6, 14, 12}, {6, 15, 11}, {6, 16, 10}, {6, 17, 9},
        {6, 18, 8}, {6, 19, 7}, {6, 20, 6}, {6, 21, 5}, {6, 22, 4}, {6, 23, 3},
        {6, 24, 2}, {6, 25, 1}, {6, 25, 1}
    }}},
    {6, 6, 1, 15, {{
        {7, 12, 14}, {7, 13, 13}, {7, 14, 12}, {7, 15, 11}, {7, 16, 10}, {7, 17, 9},
        {7, 18, 8}, {7, 19, 7}, {7, 20, 6}, {7, 21, 5}, {7, 22, 4}, {7, 23, 3},
        {7, 24, 2}, {7, 25, 1}, {7, 25, 1}
    }}},
    {8, 0, 1, 9, {{
        {1, 16, 14}, {1, 18, 13}, {1, 20, 12}, {1, 22, 11}, {1, 24, 10}, {1, 26, 9},
        {1, 28, 8}, {1, 30, 7}, {1, 30, 7}
    }}},
    {8, 1, 2, 30, {{
        {-1, 13, 17}, {-1, 12, 19}, {-1, 12, 19}, {-3, 10, 20}, {-3, 9, 21}, {-3, 9, 21},
        {-4, 10, 22}, {-4, 9, 23}, {-4, 9, 23}, {-5, 10, 24}, {-5, 9, 25}, {-5, 9, 25},
        {-6, 10, 26}, {-6, 9, 27}, {-6, 9, 27}, {-7, 10, 28}, {2, 8, 26}, {2, 9, 24},
        {2, 10, 22}, {2, 11, 20}, {2, 12, 18}, {2, 13, 16}, {2, 14, 14}, {2, 15, 12},
        {2, 16, 10}, {2, 17, 8}, {2, 18, 6}, {2, 19, 4}, {2, 20, 2}, {2, 20, 2}
    }}},
    {8, 2, 1, 15, {{
        {3, 12, 14}, {3, 13, 13}, {3, 14, 12}, {3, 15, 11}, {3, 16, 10}, {3, 17, 9},
        {3, 18, 8}, {3, 19, 7}, {3, 20, 6}, {3, 21, 5}, {3, 22, 4}, {3, 23, 3},
        {3, 24, 2}, {3, 25, 1}, {3, 25, 1}
    }}},
    {8, 3, 1, 15, {{
        {4, 12, 14}, {4, 13, 13}, {4, 14, 12}, {4, 15, 11}, {4, 16, 10}, {4, 17, 9},
        {4, 18, 8}, {4, 19, 7}, {4, 20, 6}, {4, 21, 5}, {4, 22, 4}, {4, 23, 3},
        {4, 24, 2}, {4, 25, 1}, {4, 25, 1}
    }}},
    {8, 4, 1, 15, {{
        {5, 12, 14}, {5, 13, 13}, {5, 14, 12}, {5, 15, 11}, {5, 16, 10}, {5, 17, 9},
        {5, 18, 8}, {5, 19, 7}, {5, 20, 6}, {5, 21, 5}, {5, 22, 4}, {5, 23, 3},
        {5, 24, 2}, {5, 25, 1}, {5, 25, 1}
    }}},
    {8, 5, 1, 15, {{
        {6, 12, 14}, {6, 13, 13}, {6, 14, 12}, {6, 15, 11}, {6, 16, 10}, {6, 17, 9},
        {6, 18, 8}, {6, 19, 7}, {6, 20, 6}, {6, 21, 5}, {6, 22, 4}, {6, 23, 3},
        {6, 24, 2}, {6, 25, 1}, {6, 25, 1}
    }}},
    {8, 6, 1, 15, {{
        {7, 12, 14}, {7, 13, 13}, {7, 14, 12}, {7, 15, 11}, {7, 16, 10}, {7, 17, 9},
        {7, 18, 8}, {7, 19, 7}, {7, 20, 6}, {7, 21, 5}, {7, 22, 4}, {7, 23, 3},
        {7, 24, 2}, {7, 25, 1}, {7, 25, 1}
    }}},
    {10, 0, 1, 15, {{
        {1, 12, 14}, {1, 13, 13}, {1, 14, 12}, {1, 15, 11}, {1, 16, 10}, {1, 17, 9},
        {1, 18, 8}, {1, 19, 7}, {1, 20, 6}, {1, 21, 5}, {1, 22, 4}, {1, 23, 3},
        {1, 24, 2}, {1, 25, 1}, {1, 25, 1}
    }}},
    {10, 1, 1, 15, {{
        {2, 12, 14}, {2, 13, 13}, {2, 14, 12}, {2, 15, 11}, {2, 16, 10}, {2, 17, 9},
        {2, 18, 8}, {2, 19, 7}, {2, 20, 6}, {2, 21, 5}, {2, 22, 4}, {2, 23, 3},
        {2, 24, 2}, {2, 25, 1}, {2, 25, 1}
    }}},
    {10, 2, 1, 15, {{
        {3, 12, 14}, {3, 13, 13}, {3, 14, 12}, {3, 15, 11}, {3, 16, 10}, {3, 17, 9},
        {3, 18, 8}, {3, 19, 7}, {3, 20, 6}, {3, 21, 5}, {3, 22, 4}, {3, 23, 3},
        {3, 24, 2}, {3, 25, 1}, {3, 25, 1}
    }}},
    {10, 3, 2, 30, {{
        {-1, 10, 16}, {-1, 9, 17}, {-1, 9, 17}, {-2, 10, 18}, {-2, 9, 19}, {-2, 9, 19},
        {-3, 10, 20}, {-3, 9, 21}, {-3, 9, 21}, {-5, 13, 23}, {-5, 12, 25}, {-5, 12, 25},
        {-6, 10, 26}, {-6, 9, 27}, {-6, 9, 27}, {-7, 10, 28}, {4, 8, 26}, {4, 9, 24},
        {4, 10, 22}, {4, 11, 20}, {4, 12, 18}, {4, 13, 16}, {4, 14, 14}, {4, 15, 12},
        {4, 16, 10}, {4, 17, 8}, {4, 18, 6}, {4, 19, 4}, {4, 20, 2}, {4, 20, 2}
    }}},
    {10, 4, 1, 9, {{
        {5, 16, 14}, {5, 18, 13}, {5, 20, 12}, {5, 22, 11}, {5, 24, 10}, {5, 26, 9},
        {5, 28, 8}, {5, 30, 7}, {5, 30, 7}
    }}},
    {10, 5, 1, 15, {{
        {6, 12, 14}, {6, 13, 13}, {6, 14, 12}, {6, 15, 11}, {6, 16, 10}, {6, 17, 9},
        {6, 18, 8}, {6, 19, 7}, {6, 20, 6}, {6, 21, 5}, {6, 22, 4}, {6, 23, 3},
        {6, 24, 2}, {6, 25, 1}, {6, 25, 1}
    }}},
    {10, 6, 1, 15, {{
        {7, 12, 14}, {7, 13, 13}, {7, 14, 12}, {7, 15, 11}, {7, 16, 10}, {7, 17, 9},
        {7, 18, 8}, {7, 19, 7}, {7, 20, 6}, {7, 21, 5}, {7, 22, 4}, {7, 23, 3},
        {7, 24, 2}, {7, 25, 1}, {7, 25, 1}
    }}},
    {12, 0, 1, 27, {{
        {-2, 10, 16}, {-2, 9, 17}, {-2, 9, 17}, {-3, 10, 18}, {-3, 9, 19}, {-3, 9, 19},
        {-4, 10, 20}, {1, 12, 19}, {1, 13, 18}, {1, 14, 17}, {1, 15, 16}, {1, 16, 15},
        {1, 17, 14}, {1, 18, 13}, {1, 19, 12}, {1, 20, 11}, {1, 21, 10}, {1, 22, 9},
        {1, 23, 8}, {1, 24, 7}, {1, 25, 6}, {1, 26, 5}, {1, 27, 4}, {1, 28, 3},
        {1, 29, 2}, {1, 30, 1}, {1, 30, 1}
    }}},
    {12, 1, 1, 27, {{
        {-1, 10, 16}, {-1, 9, 17}, {-1, 9, 17}, {-3, 10, 18}, {-3, 9, 19}, {-3, 9, 19},
        {-4, 10, 20}, {2, 12, 19}, {2, 13, 18}, {2, 14, 17}, {2, 15, 16}, {2, 16, 15},
        {2, 17, 14}, {2, 18, 13}, {2, 19, 12}, {2, 20, 11}, {2, 21, 10}, {2, 22, 9},
        {2, 23, 8}, {2, 24, 7}, {2, 25, 6}, {2, 26, 5}, {2, 27, 4}, {2, 28, 3},
        {2, 29, 2}, {2, 30, 1}, {2, 30, 1}
    }}},
    {12, 2, 1, 27, {{
        {-1, 10, 16}, {-1, 9, 17}, {-1, 9, 17}, {-2, 10, 18}, {-2, 9, 19}, {-2, 9, 19},
        {-4, 10, 20}, {3, 12, 19}, {3, 13, 18}, {3, 14, 17}, {3, 15, 16}, {3, 16, 15},
        {3, 17, 14}, {3, 18, 13}, {3, 19, 12}, {3, 20, 11}, {3, 21, 10}, {3, 22, 9},
        {3, 23, 8}, {3, 24, 7}, {3, 25, 6}, {3, 26, 5}, {3, 27, 4}, {3, 28, 3},
        {3, 29, 2}, {3, 30, 1}, {3, 30, 1}
    }}},
    {12, 3, 1, 27, {{
        {-1, 10, 16}, {-1, 9, 17}, {-1, 9, 17}, {-2, 10, 18}, {-2, 9, 19}, {-2, 9, 19},
        {-3, 10, 20}, {4, 12, 19}, {4, 13, 18}, {4, 14, 17}, {4, 15, 16}, {4, 16, 15},
        {4, 17, 14}, {4, 18, 13}, {4, 19, 12}, {4, 20, 11}, {4, 21, 10}, {4, 22, 9},
        {4, 23, 8}, {4, 24, 7}, {4, 25, 6}, {4, 26, 5}, {4, 27, 4}, {4, 28, 3},
        {4, 29, 2}, {4, 30, 1}, {4, 30, 1}
    }}},
    {12, 4, 1, 27, {{
        {-1, 10, 16}, {-1, 9, 17}, {-1, 9, 17}, {-2, 10, 18}, {-2, 9, 19}, {-2, 9, 19},
        {-3, 10, 20}, {5, 12, 19}, {5, 13, 18}, {5, 14, 17}, {5, 15, 16}, {5, 16, 15},
        {5, 17, 14}, {5, 18, 13}, {5, 19, 12}, {5, 20, 11}, {5, 21, 10}, {5, 22, 9},
        {5, 23, 8}, {5, 24, 7}, {5, 25, 6}, {5, 26, 5}, {5, 27, 4}, {5, 28, 3},
        {5, 29, 2}, {5, 30, 1}, {5, 30, 1}
    }}},
    {12, 5, 1, 27, {{
        {-1, 10, 16}, {-1, 9, 17}, {-1, 9, 17}, {-2, 10, 18}, {-2, 9, 19}, {-2, 9, 19},
        {-3, 10, 20}, {6, 12, 19}, {6, 13, 18}, {6, 14, 17}, {6, 15, 16}, {6, 16, 15},
        {6, 17, 14}, {6, 18, 13}, {6, 19, 12}, {6, 20, 11}, {6, 21, 10}, {6, 22, 9},
        {6, 23, 8}, {6, 24, 7}, {6, 25, 6}, {6, 26, 5}, {6, 27, 4}, {6, 28, 3},
        {6, 29, 2}, {6, 30, 1}, {6, 30, 1}
    }}},
    {12, 6, 1, 27, {{
        {-1, 10, 16}, {-1, 9, 17}, {-1, 9, 17}, {-2, 10, 18}, {-2, 9, 19}, {-2, 9, 19},
        {-3, 10, 20}, {7, 12, 19}, {7, 13, 18}, {7, 14, 17}, {7, 15, 16}, {7, 16, 15},
        {7, 17, 14}, {7, 18, 13}, {7, 19, 12}, {7, 20, 11}, {7, 21, 10}, {7, 22, 9},
        {7, 23, 8}, {7, 24, 7}, {7, 25, 6}, {7, 26, 5}, {7, 27, 4}, {7, 28, 3},
        {7, 29, 2}, {7, 30, 1}, {7, 30, 1}
    }}},
}};

static constexpr std::array<Ledger, 8> kShort = {{
    {6, 0, 2, 19, {{
        {-1, 13, 17}, {5, 12, 16}, {5, 13, 15}, {5, 14, 14}, {5, 15, 13}, {5, 16, 12},
        {5, 17, 11}, {5, 18, 10}, {5, 19, 9}, {5, 20, 8}, {5, 21, 7}, {5, 22, 6},
        {5, 23, 5}, {5, 24, 4}, {5, 25, 3}, {5, 25, 3}, {6, 12, 2}, {6, 13, 1},
        {1, 13, 1}
    }}},
    {6, 1, 2, 15, {{
        {5, 12, 14}, {5, 13, 13}, {5, 14, 12}, {5, 15, 11}, {5, 16, 10}, {5, 17, 9},
        {5, 18, 8}, {5, 19, 7}, {5, 20, 6}, {5, 21, 5}, {5, 22, 4}, {5, 23, 3},
        {5, 24, 2}, {5, 25, 1}, {2, 7, 1}
    }}},
    {6, 2, 2, 15, {{
        {5, 12, 14}, {5, 13, 13}, {5, 14, 12}, {5, 15, 11}, {5, 16, 10}, {5, 17, 9},
        {5, 18, 8}, {5, 19, 7}, {5, 20, 6}, {5, 21, 5}, {5, 22, 4}, {5, 23, 3},
        {5, 24, 2}, {5, 25, 1}, {3, 7, 1}
    }}},
    {6, 3, 2, 19, {{
        {-4, 13, 17}, {5, 12, 16}, {5, 13, 15}, {5, 14, 14}, {5, 15, 13}, {5, 16, 12},
        {5, 17, 11}, {5, 18, 10}, {5, 19, 9}, {5, 20, 8}, {5, 21, 7}, {5, 22, 6},
        {5, 23, 5}, {5, 24, 4}, {5, 25, 3}, {5, 25, 3}, {6, 12, 2}, {6, 13, 1},
        {4, 13, 1}
    }}},
    {8, 0, 2, 19, {{
        {-1, 13, 17}, {3, 12, 16}, {3, 13, 15}, {3, 14, 14}, {3, 15, 13}, {3, 16, 12},
        {3, 17, 11}, {3, 18, 10}, {3, 19, 9}, {3, 20, 8}, {3, 21, 7}, {3, 22, 6},
        {3, 23, 5}, {3, 24, 4}, {3, 25, 3}, {3, 25, 3}, {4, 12, 2}, {4, 13, 1},
        {1, 13, 1}
    }}},
    {8, 1, 2, 15, {{
        {3, 12, 14}, {3, 13, 13}, {3, 14, 12}, {3, 15, 11}, {3, 16, 10}, {3, 17, 9},
        {3, 18, 8}, {3, 19, 7}, {3, 20, 6}, {3, 21, 5}, {3, 22, 4}, {3, 23, 3},
        {3, 24, 2}, {3, 25, 1}, {2, 7, 1}
    }}},
    {10, 3, 2, 15, {{
        {1, 12, 14}, {1, 13, 13}, {1, 14, 12}, {1, 15, 11}, {1, 16, 10}, {1, 17, 9},
        {1, 18, 8}, {1, 19, 7}, {1, 20, 6}, {1, 21, 5}, {1, 22, 4}, {1, 23, 3},
        {1, 24, 2}, {1, 25, 1}, {4, 7, 1}
    }}},
    {10, 4, 2, 19, {{
        {-5, 13, 17}, {1, 12, 16}, {1, 13, 15}, {1, 14, 14}, {1, 15, 13}, {1, 16, 12},
        {1, 17, 11}, {1, 18, 10}, {1, 19, 9}, {1, 20, 8}, {1, 21, 7}, {1, 22, 6},
        {1, 23, 5}, {1, 24, 4}, {1, 25, 3}, {1, 25, 3}, {2, 12, 2}, {2, 13, 1},
        {5, 13, 1}
    }}},
}};

static constexpr std::array<Ledger, 7> kComplete = {{
    {0, -1, 0, 16, {{
        {1, 12, 14}, {1, 13, 13}, {1, 14, 12}, {1, 15, 11}, {1, 16, 10}, {1, 17, 9},
        {1, 18, 8}, {1, 19, 7}, {1, 20, 6}, {1, 21, 5}, {1, 22, 4}, {1, 23, 3},
        {1, 24, 2}, {1, 25, 1}, {1, 25, 1}, {2, 12, 0}
    }}},
    {2, -1, 0, 16, {{
        {1, 12, 14}, {1, 13, 13}, {1, 14, 12}, {1, 15, 11}, {1, 16, 10}, {1, 17, 9},
        {1, 18, 8}, {1, 19, 7}, {1, 20, 6}, {1, 21, 5}, {1, 22, 4}, {1, 23, 3},
        {1, 24, 2}, {1, 25, 1}, {1, 25, 1}, {2, 12, 0}
    }}},
    {4, -1, 0, 16, {{
        {1, 12, 14}, {1, 13, 13}, {1, 14, 12}, {1, 15, 11}, {1, 16, 10}, {1, 17, 9},
        {1, 18, 8}, {1, 19, 7}, {1, 20, 6}, {1, 21, 5}, {1, 22, 4}, {1, 23, 3},
        {1, 24, 2}, {1, 25, 1}, {1, 25, 1}, {2, 12, 0}
    }}},
    {6, -1, 0, 16, {{
        {5, 12, 14}, {5, 13, 13}, {5, 14, 12}, {5, 15, 11}, {5, 16, 10}, {5, 17, 9},
        {5, 18, 8}, {5, 19, 7}, {5, 20, 6}, {5, 21, 5}, {5, 22, 4}, {5, 23, 3},
        {5, 24, 2}, {5, 25, 1}, {5, 25, 1}, {6, 12, 0}
    }}},
    {8, -1, 0, 16, {{
        {3, 12, 14}, {3, 13, 13}, {3, 14, 12}, {3, 15, 11}, {3, 16, 10}, {3, 17, 9},
        {3, 18, 8}, {3, 19, 7}, {3, 20, 6}, {3, 21, 5}, {3, 22, 4}, {3, 23, 3},
        {3, 24, 2}, {3, 25, 1}, {3, 25, 1}, {4, 12, 0}
    }}},
    {10, -1, 0, 16, {{
        {1, 12, 14}, {1, 13, 13}, {1, 14, 12}, {1, 15, 11}, {1, 16, 10}, {1, 17, 9},
        {1, 18, 8}, {1, 19, 7}, {1, 20, 6}, {1, 21, 5}, {1, 22, 4}, {1, 23, 3},
        {1, 24, 2}, {1, 25, 1}, {1, 25, 1}, {2, 12, 0}
    }}},
    {12, -1, 0, 15, {{
        {1, 12, 14}, {1, 13, 13}, {1, 14, 12}, {1, 15, 11}, {1, 16, 10}, {1, 17, 9},
        {1, 18, 8}, {1, 19, 7}, {1, 20, 6}, {1, 21, 5}, {1, 22, 4}, {1, 23, 3},
        {1, 24, 2}, {1, 25, 1}, {1, 26, 0}
    }}},
}};

static Frame frame() {
    Frame result;
    const auto &hero = pParty->pCharacters.rosterAt(0);
    for (Attribute stat : allStatAttributes())
        result.stats[std::to_underlying(stat)] = hero._stats[stat];
    result.remaining = CharacterCreation_GetUnspentAttributePointCount();
    return result;
}

static Owner owner() {
    const auto &hero = pParty->pCharacters.rosterAt(0);
    Owner result;
    result.instance = pParty->pCharacters.mm8BindingForRoster(0).instanceId;
    result.identity = mm8::characterClassIdentity(hero);
    for (int skill = 0; skill < 39; ++skill)
        result.skills[skill] = hero.getSkillValue(*mm8::engineSkill(skill));
    result.face = hero.uCurrentFace;
    result.voice = hero.uVoiceID;
    result.activeCount = pParty->pCharacters.size();
    result.activeRoster = pParty->pCharacters.rosterIdAt(0);
    return result;
}

static size_t inventoryCount() {
    return pParty->pCharacters.rosterAt(0).inventory.size();
}

static void enter(EngineController &game, int native) {
    ASSERT_NO_FATAL_FAILURE(enterNativeKnightCreation(game));
    for (int attempt = 0; attempt < 24 && mm8::characterClassIdentity(pParty->pCharacters.rosterAt(0)).nativeShadow != native; ++attempt) {
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    ASSERT_EQ(mm8::characterClassIdentity(pParty->pCharacters.rosterAt(0)), (mm8::ClassFormIdentity{native, std::nullopt}));
    ASSERT_FALSE(pParty->pCharacters.rosterAt(0).mm8Appearance);
    ASSERT_EQ(pParty->pCharacters.size(), 1u);
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(0), 0u);
    ASSERT_EQ(pParty->pCharacters.mm8BindingForRoster(0).instanceId, "mm8:roster-0");
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(eraseCreationNameThroughInput(game));
    postCreationNameText(game, "ari");
    pressCreationNameKeys(game, {PlatformKey::KEY_RETURN});
    ASSERT_EQ(pParty->pCharacters.rosterAt(0).name, "ari");
}

static void expectFrame(const TestTape<Frame> &frames, const TestMultiTape<DrawnText> &drawn, const Frame &expected) {
    ASSERT_GT(frames.size(), 0u);
    ASSERT_EQ(current_screen_type, SCREEN_PARTY_CREATION);
    const Frame actual = frames.back();
    EXPECT_EQ(actual.stats, expected.stats);
    EXPECT_EQ(actual.remaining, expected.remaining);
    ASSERT_GT(drawn.size(), 0u);
    EXPECT_EQ(std::ranges::count_if(drawn.back(), [&](const DrawnText &text) {
        return text.position.y == 261 && text.position.x >= 152 && text.position.x < 192 &&
            text.text == std::to_string(expected.remaining);
    }), 1); // The independently expected point count must also reach its actual visible pool field.
}

static void expectOwner(const TestTape<Owner> &owners, const Owner &expected) {
    ASSERT_GT(owners.size(), 0u);
    const Owner actual = owners.back();
    EXPECT_EQ(actual.instance, expected.instance);
    EXPECT_EQ(actual.identity, expected.identity);
    EXPECT_EQ(actual.skills, expected.skills);
    EXPECT_EQ(actual.face, expected.face);
    EXPECT_EQ(actual.voice, expected.voice);
    EXPECT_EQ(actual.activeCount, expected.activeCount);
    EXPECT_EQ(actual.activeRoster, expected.activeRoster);
}

static void click(EngineController &game, const Step &step, Frame *expected,
                  const TestTape<Frame> &frames, const TestMultiTape<DrawnText> &drawn) {
    ASSERT_NE(step.button, 0);
    const int stat = std::abs(step.button) - 1;
    ASSERT_GE(stat, 0);
    ASSERT_LT(stat, 7);
    const Frame before = *expected;
    expected->stats[stat] = step.value;
    expected->remaining = step.remaining;
    const size_t observed = frames.size();
    game.pressGuiButton(fmt::format("PartyCreation_{}{}", step.button > 0 ? "Plus" : "Minus", stat));
    game.tick(2);
    ASSERT_NO_FATAL_FAILURE(expectFrame(frames, drawn, *expected));
    EXPECT_EQ(frames.size(), observed + (before == *expected ? 0 : 1));
}

static void reset(EngineController &game, int family, const TestTape<Frame> &frames,
                  const TestMultiTape<DrawnText> &drawn) {
    game.pressGuiButton("PartyCreation_Clear");
    game.tick(2);
    ASSERT_NO_FATAL_FAILURE(expectFrame(frames, drawn, Frame{kBases[family], 15}));
    EXPECT_TRUE(isPcName(pParty->pCharacters.rosterAt(0), shownCreationName(drawn))); // Clear also draws a new name.
}

} // namespace creation_points

GAME_TEST(MM8CreationPoints, EveryLegalNativeFamilyHasOneFifteenPointPoolAndClearRestoresItsChoices) {
    using creation_points::Frame;
    using creation_points::Owner;
    using creation_points::kClasses;
    using creation_points::kBases;
    using creation_points::kRefund;
    using creation_points::frame;
    using creation_points::owner;
    using creation_points::inventoryCount;
    using creation_points::enter;
    using creation_points::expectFrame;
    using creation_points::expectOwner;
    using creation_points::click;
    using creation_points::reset;
    for (int family = 0; family < 7; ++family) {
        SCOPED_TRACE(kClasses[family]);
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(enter(game, kClasses[family]));
        auto frames = tapes.custom(frame);
        auto owners = tapes.custom(owner);
        auto drawn = tapes.drawnTexts();
        auto inventory = tapes.custom(inventoryCount);
        test.startTaping();
        game.tick();
        Frame expected{kBases[family], 15};
        ASSERT_NO_FATAL_FAILURE(expectFrame(frames, drawn, expected));
        const Owner protectedOwner = owners.back();
        EXPECT_EQ(inventory, tape(size_t(0)));
        game.pressGuiButton("PartyCreation_Skill0");
        game.tick();
        game.pressGuiButton("PartyCreation_Skill1");
        game.tick();
        ASSERT_NE(pParty->pCharacters.rosterAt(0).GetSkillIdxByOrder(3), SKILL_INVALID);
        ASSERT_NO_FATAL_FAILURE(click(game, kRefund[family * 7].steps[0], &expected, frames, drawn));
        ASSERT_NO_FATAL_FAILURE(reset(game, family, frames, drawn));
        ASSERT_EQ(pParty->pCharacters.rosterAt(0).GetSkillIdxByOrder(2), SKILL_INVALID);
        ASSERT_NO_FATAL_FAILURE(expectOwner(owners, protectedOwner));
        EXPECT_EQ(inventory, tape(size_t(0)));
    }
}

GAME_TEST(MM8CreationPoints, EveryNativeStatRefundFloorAndInversePurchaseConserveThePool) {
    using creation_points::Frame;
    using creation_points::Owner;
    using creation_points::Ledger;
    using creation_points::kClasses;
    using creation_points::kBases;
    using creation_points::kRefund;
    using creation_points::frame;
    using creation_points::owner;
    using creation_points::inventoryCount;
    using creation_points::enter;
    using creation_points::expectOwner;
    using creation_points::click;
    using creation_points::reset;
    for (int family = 0; family < 7; ++family) {
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(enter(game, kClasses[family]));
        auto frames = tapes.custom(frame);
        auto owners = tapes.custom(owner);
        auto drawn = tapes.drawnTexts();
        auto inventory = tapes.custom(inventoryCount);
        test.startTaping();
        game.tick();
        const Owner protectedOwner = owners.back();
        for (const Ledger &ledger : kRefund) {
            if (ledger.native != kClasses[family])
                continue;
            SCOPED_TRACE(fmt::format("native={} stat={}", ledger.native, ledger.stat));
            ASSERT_NO_FATAL_FAILURE(reset(game, family, frames, drawn));
            Frame expected{kBases[family], 15};
            ASSERT_LE(ledger.count, ledger.steps.size());
            for (size_t step = 0; step < ledger.count; ++step) {
                SCOPED_TRACE(step);
                ASSERT_NO_FATAL_FAILURE(click(game, ledger.steps[step], &expected, frames, drawn));
                ASSERT_NO_FATAL_FAILURE(expectOwner(owners, protectedOwner));
            }
            EXPECT_EQ(expected.stats, kBases[family]);
            EXPECT_EQ(expected.remaining, 15);
        }
        EXPECT_EQ(owners.size(), 1u);
        EXPECT_EQ(inventory, tape(size_t(0)));
    }
}

GAME_TEST(MM8CreationPoints, NativeCapsAndEveryAsymmetricOnePointShortCostRefuseWithoutMutation) {
    using creation_points::Frame;
    using creation_points::Owner;
    using creation_points::Ledger;
    using creation_points::kClasses;
    using creation_points::kBases;
    using creation_points::kCaps;
    using creation_points::kShort;
    using creation_points::frame;
    using creation_points::owner;
    using creation_points::inventoryCount;
    using creation_points::enter;
    using creation_points::expectOwner;
    using creation_points::click;
    using creation_points::reset;
    for (int family = 0; family < 7; ++family) {
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(enter(game, kClasses[family]));
        auto frames = tapes.custom(frame);
        auto owners = tapes.custom(owner);
        auto drawn = tapes.drawnTexts();
        auto inventory = tapes.custom(inventoryCount);
        test.startTaping();
        game.tick();
        const Owner protectedOwner = owners.back();
        const auto bank = [&](const auto &ledgers, bool cap) {
            for (const Ledger &ledger : ledgers) {
                if (ledger.native != kClasses[family])
                    continue;
                SCOPED_TRACE(fmt::format("native={} stat={} cap={}", ledger.native, ledger.stat, cap));
                ASSERT_NO_FATAL_FAILURE(reset(game, family, frames, drawn));
                Frame expected{kBases[family], 15};
                ASSERT_LE(ledger.count, ledger.steps.size());
                ASSERT_GT(ledger.count, 0u);
                for (size_t step = 0; step + 1 < ledger.count; ++step)
                    ASSERT_NO_FATAL_FAILURE(click(game, ledger.steps[step], &expected, frames, drawn));
                if (cap) {
                    ASSERT_GE(frames.back().remaining, ledger.requiredCost); // The maximum, not an empty budget, refuses.
                } else {
                    ASSERT_EQ(frames.back().remaining, 1);
                    ASSERT_EQ(ledger.requiredCost, 2);
                }
                const Frame before = frames.back();
                ASSERT_NO_FATAL_FAILURE(click(game, ledger.steps[ledger.count - 1], &expected, frames, drawn));
                EXPECT_EQ(frames.back(), before);
                ASSERT_NO_FATAL_FAILURE(expectOwner(owners, protectedOwner));
            }
        };
        ASSERT_NO_FATAL_FAILURE(bank(kCaps, true));
        ASSERT_NO_FATAL_FAILURE(bank(kShort, false));
        EXPECT_EQ(owners.size(), 1u);
        EXPECT_EQ(inventory, tape(size_t(0)));
    }
}

namespace creation_skills {

struct Rows {
    std::array<int, 2> required;
    std::array<int, 9> optional;
};

// Independent MM8 executable table0x4FFBEC: the seven ordinary starting families, in native order.
static constexpr std::array<Rows, 7> kRows = {{
    {{0, 20}, {2, 9, 12, 13, 14, 28, 34, 37, 38}},
    {{6, 18}, {0, 8, 9, 16, 17, 25, 28, 29, 38}},
    {{1, 9}, {3, 4, 5, 8, 10, 26, 27, 29, 35}},
    {{6, 30}, {0, 1, 3, 5, 9, 26, 27, 34, 35}},
    {{3, 16}, {0, 4, 6, 9, 10, 27, 29, 31, 35}},
    {{5, 21}, {1, 2, 9, 12, 13, 24, 25, 29, 31}},
    {{1, 22}, {2, 3, 8, 9, 17, 30, 31, 34, 37}},
}};

struct Loadout {
    int family;
    std::array<int, 2> optionalRows;
    std::array<std::pair<int, int>, 4> fixedItems;
    int reagentCount;
    int totalItems;
    std::array<int, 3> knownSpells; // Zero pads the exact native set; zero itself is never a spell.
    int firstSchool; // -1 denotes no learned school.
};

// Independent native skill-grant handlers0x495F17..0x49609C. Each row is a legal actual-creation witness.
static constexpr std::array<Loadout, 8> kLoadouts = {{
    {0, {3, 4}, {{{79, 1}, {412, 1}, {423, 1}, {489, 1}}}, 0, 5, {12, 23, 89}, 1},
    {1, {6, 8}, {{{66, 1}, {220, 2}, {467, 1}, {0, 0}}}, 2, 7, {67, 0, 0}, 6},
    {2, {3, 4}, {{{1, 1}, {84, 1}, {89, 1}, {99, 1}}}, 0, 5, {0, 0, 0}, -1},
    {3, {5, 6}, {{{66, 1}, {220, 1}, {0, 0}, {0, 0}}}, 1, 4, {0, 0, 0}, -1},
    {4, {1, 7}, {{{31, 1}, {41, 1}, {220, 1}, {445, 1}}}, 1, 6, {45, 0, 0}, 4},
    {5, {3, 5}, {{{56, 1}, {220, 1}, {401, 1}, {0, 0}}}, 1, 5, {1, 100, 0}, 0},
    {6, {0, 4}, {{{1, 1}, {21, 1}, {456, 1}, {0, 0}}}, 0, 4, {56, 111, 0}, 5},
    {1, {5, 7}, {{{66, 1}, {220, 1}, {467, 1}, {0, 0}}}, 1, 5, {67, 0, 0}, 6},
}};

struct Grants {
    std::vector<std::array<uint32_t, 6>> items;
    std::vector<int> known;
    std::array<size_t, 49> otherInventoryCounts;
    int health;
    int maximumHealth;
    int mana;
    int maximumMana;
    int school;
    bool operator==(const Grants &) const = default;
};

static Grants grants() {
    const auto &hero = pParty->pCharacters.rosterAt(0);
    Grants result;
    for (const auto entry : hero.inventory.entries()) {
        const auto item = captureMM8ItemFields(*entry, mm8::liveItemDefinition(entry->itemId));
        result.items.push_back({item.rawDword(MM8ItemDword::NUMBER), item.rawDword(MM8ItemDword::ENCHANTMENT),
            item.rawDword(MM8ItemDword::ENCHANTMENT_STRENGTH), item.rawDword(MM8ItemDword::SPECIAL_ENCHANTMENT),
            item.rawDword(MM8ItemDword::CHARGES), item.rawDword(MM8ItemDword::FLAGS)});
    }
    for (int native = 1; native <= 132; ++native)
        if (const auto spell = mm8::engineSpell(native); spell && hero.knowsSpell(*spell))
            result.known.push_back(native);
    for (size_t roster = 1; roster < 50; ++roster)
        result.otherInventoryCounts[roster - 1] = pParty->pCharacters.rosterAt(roster).inventory.size();
    result.health = hero.health;
    result.maximumHealth = hero.GetMaxHealth();
    result.mana = hero.mana;
    result.maximumMana = hero.GetMaxMana();
    result.school = hero.mm8SpellbookPage;
    return result;
}

static std::string label(const TestMultiTape<DrawnLine> &lines, Pointi origin) {
    std::string result;
    for (const auto &line : lines.back()) {
        if (line.position.x < origin.x || line.position.x >= origin.x + 100 ||
            line.position.y < origin.y || line.position.y >= origin.y + 34)
            continue;
        if (!result.empty())
            result += ' ';
        result += line.text;
    }
    return result;
}

static void expectSkills(const TestTape<creation_points::Owner> &owners, const Rows &rows,
                         std::initializer_list<int> optional) {
    std::array<CombinedSkillValue, 39> expected{};
    for (int native : rows.required)
        expected[native] = CombinedSkillValue::novice();
    for (int native : optional)
        expected[native] = CombinedSkillValue::novice();
    EXPECT_EQ(owners.back().skills, expected); // Includes every literal unavailable and unselected native cell.
}

static void exerciseRows(EngineController &game, int family, const TestTape<creation_points::Owner> &owners,
                         const TestTape<creation_points::Frame> &frames, const TestMultiTape<DrawnLine> &lines) {
    const Rows &rows = kRows[family];
    const creation_points::Owner original = owners.back();
    const creation_points::Frame untouched = frames.back();
    ASSERT_NO_FATAL_FAILURE(expectSkills(owners, rows, {}));
    for (int order = 0; order < 2; ++order) {
        const Pointi origin{226 + order * 104, 106};
        EXPECT_EQ(label(lines, origin), localization->skillName(*mm8::engineSkill(rows.required[order])));
        game.pressAndReleaseButton(BUTTON_LEFT, origin + Pointi(40, 14)); // Required fields have no remove action.
        game.tick();
        ASSERT_NO_FATAL_FAILURE(creation_points::expectOwner(owners, original));
    }
    for (int row = 0; row < 9; ++row) {
        SCOPED_TRACE(row);
        const Pointi origin = row == 8 ? Pointi(274, 370) : Pointi(228 + row % 2 * 100, 234 + row / 2 * 34);
        EXPECT_EQ(label(lines, origin), localization->skillName(*mm8::engineSkill(rows.optional[row])));
        game.pressGuiButton(fmt::format("PartyCreation_Skill{}", row));
        game.tick();
        ASSERT_NO_FATAL_FAILURE(expectSkills(owners, rows, {rows.optional[row]}));
        EXPECT_EQ(label(lines, {226, 142}), localization->skillName(*mm8::engineSkill(rows.optional[row])));
        game.pressGuiButton("PartyCreation_RemoveSkill3_0");
        game.tick();
        ASSERT_NO_FATAL_FAILURE(creation_points::expectOwner(owners, original));
        EXPECT_EQ(frames.back(), untouched);
    }
    game.pressGuiButton("PartyCreation_Skill0");
    game.tick();
    game.pressGuiButton("PartyCreation_Skill1");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(expectSkills(owners, rows, {rows.optional[0], rows.optional[1]}));
    const creation_points::Owner full = owners.back();
    game.pressGuiButton("PartyCreation_Skill2");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(creation_points::expectOwner(owners, full)); // Third optional is refused atomically.
    game.pressGuiButton("PartyCreation_RemoveSkill3_0");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(expectSkills(owners, rows, {rows.optional[1]}));
    EXPECT_EQ(label(lines, {226, 142}), localization->skillName(*mm8::engineSkill(rows.optional[1])));
    game.pressGuiButton("PartyCreation_RemoveSkill3_0");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(creation_points::expectOwner(owners, original));
    EXPECT_EQ(frames.back(), untouched);
}

static void expectGrants(const TestTape<Grants> &observed, const Loadout &loadout, const Grants &before) {
    const Grants actual = observed.back();
    ASSERT_EQ(actual.items.size(), static_cast<size_t>(loadout.totalItems));
    std::vector<int> fixed;
    int rings = 0;
    int reagents = 0;
    for (const auto &item : actual.items) {
        const int native = item[0];
        EXPECT_NE(item[5] & 1u, 0u); // Native completion identifies every occupied item, not only fixed grants.
        if (native == 137 || native == 138) {
            ++rings;
            EXPECT_EQ(item[3], 0u);
            if (!item[1]) {
                EXPECT_EQ(item[2], 0u);
            } else {
                EXPECT_TRUE((item[1] >= 1 && item[1] <= 17) || (item[1] >= 19 && item[1] <= 21));
                EXPECT_GE(item[2], 1u);
                EXPECT_LE(item[2], 5u);
            }
        } else if (native == 200 || native == 205 || native == 210) {
            ++reagents; // Each utility skill contributes independently; duplicate reagent IDs are legal.
        } else {
            fixed.push_back(native);
        }
    }
    std::vector<int> expectedItems;
    for (const auto &[native, count] : loadout.fixedItems)
        for (int copy = 0; copy < count; ++copy)
            expectedItems.push_back(native);
    std::ranges::sort(fixed);
    std::ranges::sort(expectedItems);
    EXPECT_EQ(fixed, expectedItems);
    EXPECT_EQ(rings, 1);
    EXPECT_EQ(reagents, loadout.reagentCount);
    std::vector<int> expectedSpells;
    for (int native : loadout.knownSpells)
        if (native)
            expectedSpells.push_back(native);
    EXPECT_EQ(actual.known, expectedSpells);
    EXPECT_EQ(actual.otherInventoryCounts, before.otherInventoryCounts);
    EXPECT_EQ(actual.health, actual.maximumHealth);
    EXPECT_EQ(actual.mana, actual.maximumMana);
    if (loadout.firstSchool >= 0)
        EXPECT_EQ(actual.school, loadout.firstSchool);
}

} // namespace creation_skills

static void captureNativeStartingLoadout(EngineController &game, TestController &test, CommonTapeRecorder &tapes,
                                        const char *stem) {
    ASSERT_FALSE(test.isTaping());
    game.goToMainMenu();
    ASSERT_NO_FATAL_FAILURE(creation_points::enter(game, 2));
    const auto &loadout = creation_skills::kLoadouts[1]; // Cleric: Meditation28+Learning38, two independent utility grants.
    ASSERT_EQ(loadout.family, 1);
    ASSERT_EQ(loadout.optionalRows, (std::array<int, 2>{6, 8}));
    auto frames = tapes.custom(creation_points::frame);
    auto owners = tapes.custom(creation_points::owner);
    auto drawn = tapes.drawnTexts();
    auto grants = tapes.custom(creation_skills::grants);
    test.startTaping();
    ScopeGuard stopRecording([&] {
        if (test.isTaping())
            test.stopTaping();
    });
    game.tick();
    const auto before = grants.back();
    ASSERT_TRUE(before.items.empty());
    ASSERT_TRUE(before.known.empty());
    for (int row : loadout.optionalRows) {
        game.pressGuiButton(fmt::format("PartyCreation_Skill{}", row));
        game.tick();
    }
    ASSERT_NO_FATAL_FAILURE(creation_skills::expectSkills(owners, creation_skills::kRows[1], {28, 38}));
    const auto protectedOwner = owners.back();
    creation_points::Frame expected{creation_points::kBases[1], 15};
    const auto &ledger = creation_points::kComplete[1];
    for (size_t step = 0; step < ledger.count; ++step)
        ASSERT_NO_FATAL_FAILURE(creation_points::click(game, ledger.steps[step], &expected, frames, drawn));
    ASSERT_EQ(expected.stats, (std::array<int, 7>{25, 12, 11, 11, 11, 11, 11}));
    ASSERT_EQ(expected.remaining, 0);
    ASSERT_NO_FATAL_FAILURE(creation_points::expectOwner(owners, protectedOwner));
    for (const auto &state : grants) {
        ASSERT_TRUE(state.items.empty());
        ASSERT_TRUE(state.known.empty());
        ASSERT_EQ(state.otherInventoryCounts, before.otherInventoryCounts);
    }
    const auto readyPath = fmt::format("{}-loadout-ready.png", stem);
    ASSERT_TRUE(isOffscreenCapturePath(readyPath.c_str()));
    test.stopTaping();
    RgbaImage ready;
    game.runGameRoutine([&] {
        ASSERT_EQ(current_screen_type, SCREEN_PARTY_CREATION);
        render->ClearTarget(Color(0, 0, 0));
        render->BeginScene2D();
        pGUIWindow_CurrentMenu->Update();
        render->flushAndScale();
        ready = render->MakeFullScreenshot();
        for (auto &pixel : ready.pixels())
            pixel.a = 255;
    });
    ASSERT_EQ(ready.size(), Sizei(640, 480));
    writeOffscreenCapture(readyPath.c_str(), ready);
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(creation_points::expectFrame(frames, drawn, expected));
    ASSERT_NO_FATAL_FAILURE(creation_points::expectOwner(owners, protectedOwner));
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_GE(pParty->GetPlayingTime(), Time::fromHours(9));
    ASSERT_LT(pParty->GetPlayingTime(), Time::fromHours(10));
    EXPECT_FALSE(pParty->_questBits[static_cast<QuestBit>(232)]); // Native greeting500 is scheduled for10am.
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
    ASSERT_EQ(frames.back(), expected);
    ASSERT_NO_FATAL_FAILURE(creation_points::expectOwner(owners, protectedOwner));
    ASSERT_NO_FATAL_FAILURE(creation_skills::expectGrants(grants, loadout, before));
    ASSERT_EQ(grants.back().known, (std::vector<int>{67}));
    ASSERT_FALSE(pParty->pCharacters.rosterAt(0).knowsSpell(*mm8::engineSpell(68)));
    // The independently granted known67 is not book467's taught68; do not learn or consume the book for the image.
    game.pressAndReleaseKey(PlatformKey::KEY_I);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_CHARACTERS);
    ASSERT_EQ(current_character_screen_window, WINDOW_CHARACTER_INVENTORY);
    ASSERT_NE(dynamic_cast<GUIWindow_CharacterRecord *>(pGUIWindow_CurrentMenu.get()), nullptr);
    ASSERT_NO_FATAL_FAILURE(creation_skills::expectGrants(grants, loadout, before));
    const auto inventoryPath = fmt::format("{}-loadout-inventory.png", stem);
    ASSERT_TRUE(isOffscreenCapturePath(inventoryPath.c_str()));
    test.stopTaping();
    const auto inventory = drawOffscreenGameFrame(game, true); // Established full production HUD/window draw; never presents.
    ASSERT_EQ(inventory.size(), Sizei(640, 480));
    ASSERT_EQ(current_screen_type, SCREEN_CHARACTERS);
    writeOffscreenCapture(inventoryPath.c_str(), inventory);
    test.startTaping();
    game.tick();
    ASSERT_EQ(frames.back(), expected);
    ASSERT_NO_FATAL_FAILURE(creation_points::expectOwner(owners, protectedOwner));
    ASSERT_NO_FATAL_FAILURE(creation_skills::expectGrants(grants, loadout, before));
}

GAME_TEST(MM8CreationPoints, OnlyZeroPointsAndTwoOptionalSkillsPublishTheExactNativeStatsIntoTheFirstMap) {
    using creation_points::Frame;
    using creation_points::Owner;
    using creation_points::Step;
    using creation_points::Ledger;
    using creation_points::kClasses;
    using creation_points::kBases;
    using creation_points::kComplete;
    using creation_points::frame;
    using creation_points::owner;
    using creation_points::inventoryCount;
    using creation_points::enter;
    using creation_points::expectFrame;
    using creation_points::expectOwner;
    using creation_points::click;
    for (size_t scenario = 0; scenario < creation_skills::kLoadouts.size(); ++scenario) {
        const auto &loadout = creation_skills::kLoadouts[scenario];
        const int family = loadout.family;
        SCOPED_TRACE(scenario);
        SCOPED_TRACE(kClasses[family]);
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(enter(game, kClasses[family]));
        auto frames = tapes.custom(frame);
        auto owners = tapes.custom(owner);
        auto drawn = tapes.drawnTexts();
        auto inventory = tapes.custom(inventoryCount);
        auto lines = tapes.titleLines();
        auto grants = tapes.custom(creation_skills::grants);
        test.startTaping();
        game.tick();
        const auto beforeGrants = grants.back();
        ASSERT_TRUE(beforeGrants.items.empty());
        ASSERT_TRUE(beforeGrants.known.empty());
        if (scenario < 7)
            ASSERT_NO_FATAL_FAILURE(creation_skills::exerciseRows(game, family, owners, frames, lines));
        for (int row : loadout.optionalRows) {
            game.pressGuiButton(fmt::format("PartyCreation_Skill{}", row));
            game.tick();
        }
        const auto &rows = creation_skills::kRows[family];
        ASSERT_NO_FATAL_FAILURE(creation_skills::expectSkills(owners, rows,
            {rows.optional[loadout.optionalRows[0]], rows.optional[loadout.optionalRows[1]]}));
        ASSERT_NE(pParty->pCharacters.rosterAt(0).GetSkillIdxByOrder(3), SKILL_INVALID);
        const Owner protectedOwner = owners.back();
        const Ledger &ledger = kComplete[family];
        ASSERT_EQ(ledger.native, kClasses[family]);
        ASSERT_LE(ledger.count, ledger.steps.size());
        ASSERT_GT(ledger.count, 1u);
        Frame expected{kBases[family], 15};
        for (size_t step = 0; step + 1 < ledger.count; ++step)
            ASSERT_NO_FATAL_FAILURE(click(game, ledger.steps[step], &expected, frames, drawn));
        ASSERT_EQ(frames.back().remaining, 1);
        game.pressGuiButton("PartyCreation_OK");
        game.tick(2);
        ASSERT_NO_FATAL_FAILURE(expectFrame(frames, drawn, expected));
        ASSERT_NO_FATAL_FAILURE(expectOwner(owners, protectedOwner));
        EXPECT_EQ(inventory, tape(size_t(0)));
        EXPECT_TRUE(grants.back().known.empty());
        ASSERT_NO_FATAL_FAILURE(click(game, ledger.steps[ledger.count - 1], &expected, frames, drawn));
        ASSERT_EQ(expected.remaining, 0);
        const Frame zero = frames.back();
        game.pressGuiButton("PartyCreation_RemoveSkill4_0");
        game.tick();
        ASSERT_EQ(pParty->pCharacters.rosterAt(0).GetSkillIdxByOrder(3), SKILL_INVALID);
        game.pressGuiButton("PartyCreation_OK");
        game.tick(2);
        ASSERT_NO_FATAL_FAILURE(expectFrame(frames, drawn, zero));
        EXPECT_EQ(inventory, tape(size_t(0)));
        EXPECT_TRUE(grants.back().known.empty());
        game.pressGuiButton(fmt::format("PartyCreation_Skill{}", loadout.optionalRows[1]));
        game.tick();
        ASSERT_NE(pParty->pCharacters.rosterAt(0).GetSkillIdxByOrder(3), SKILL_INVALID);
        ASSERT_NO_FATAL_FAILURE(expectOwner(owners, protectedOwner));
        {
            const int originalLuck = zero.stats[6];
            const auto *creationWindow = pGUIWindow_CurrentMenu.get();
            const auto *creationParty = pParty;
            bool repaired = false;
            ScopeGuard restoreInvalidFixture([&] {
                if (!repaired) {
                    game.runGameRoutine([&] {
                        if (pParty == creationParty && pGUIWindow_CurrentMenu.get() == creationWindow &&
                            current_screen_type == SCREEN_PARTY_CREATION && pParty->pCharacters.size() == 1)
                            pParty->pCharacters.rosterAt(0)._stats[ATTRIBUTE_LUCK] = originalLuck;
                    });
                }
            });
            // Declared invalid overspend only: Luck+1 remains within every selected native stat bound.
            game.runGameRoutine([&] { pParty->pCharacters.rosterAt(0)._stats[ATTRIBUTE_LUCK] = originalLuck + 1; });
            Frame overspent = zero;
            ++overspent.stats[6];
            overspent.remaining = -1;
            game.pressGuiButton("PartyCreation_OK");
            game.tick(2);
            ASSERT_NO_FATAL_FAILURE(expectFrame(frames, drawn, overspent));
            EXPECT_FALSE(static_cast<GUIWindow_MM8PartyCreation *>(pGUIWindow_CurrentMenu.get())->completeCreation());
            ASSERT_NO_FATAL_FAILURE(expectOwner(owners, protectedOwner));
            EXPECT_EQ(inventory, tape(size_t(0)));
            EXPECT_TRUE(grants.back().known.empty());
            ASSERT_NO_FATAL_FAILURE(click(game, Step{-7, originalLuck, 0}, &overspent, frames, drawn));
            repaired = true; // The actual Minus button repaired the fixture; successful cleanup never writes a stat.
            EXPECT_EQ(overspent, zero);
        }
        EXPECT_EQ(inventory, tape(size_t(0)));
        EXPECT_TRUE(grants.back().known.empty());
        for (const auto &state : grants) {
            EXPECT_TRUE(state.items.empty());
            EXPECT_TRUE(state.known.empty());
            EXPECT_EQ(state.otherInventoryCounts, beforeGrants.otherInventoryCounts);
        }
        game.pressGuiButton("PartyCreation_OK");
        game.skipLoadingScreen();
        ASSERT_EQ(current_screen_type, SCREEN_GAME);
        ASSERT_GE(pParty->GetPlayingTime(), Time::fromHours(9));
        ASSERT_LT(pParty->GetPlayingTime(), Time::fromHours(10));
        EXPECT_FALSE(pParty->_questBits[static_cast<QuestBit>(232)]); // Native greeting500 is scheduled for10am.
        ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
        const Frame loaded = frames.back();
        EXPECT_EQ(loaded, zero);
        ASSERT_NO_FATAL_FAILURE(expectOwner(owners, protectedOwner));
        EXPECT_GT(inventory.back(), 0u); // Starting grants publish only at successful completion.
        ASSERT_NO_FATAL_FAILURE(creation_skills::expectGrants(grants, loadout, beforeGrants));
    }
}
