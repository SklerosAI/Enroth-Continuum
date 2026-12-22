#include <algorithm>
#include <array>
#include <cstdlib>
#include <exception>
#include <string>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8FirstMapGreetingTestHelpers.h"

#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtInterpreter.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/NPC.h"
#include "Engine/Party.h"
#include "Engine/Spells/CastSpellInfo.h"
#include "Engine/Timer.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIFont.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/GUIWindow.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UIDialogue.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UISpell.h"

#include "Io/KeyboardActionMapping.h"

#include "Utility/Math/TrigLut.h"

#include "OffscreenCaptureForTest.h"

static void createHero(EngineController &game) {
    // Creates the MM8 hero with the default class and enters the first map.
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_A, PlatformKey::KEY_R, PlatformKey::KEY_I}) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    game.pressGuiButton("PartyCreation_Skill0");
    game.tick();
    game.pressGuiButton("PartyCreation_Skill1");
    game.tick();
    while (CharacterCreation_GetUnspentAttributePointCount() > 0) {
        const int before = CharacterCreation_GetUnspentAttributePointCount();
        for (Attribute stat : allStatAttributes()) {
            game.pressGuiButton(fmt::format("PartyCreation_Plus{}", std::to_underlying(stat)));
            game.tick();
            if (CharacterCreation_GetUnspentAttributePointCount() < before)
                break;
        }
        ASSERT_LT(CharacterCreation_GetUnspentAttributePointCount(), before);
    }
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
}

static void enterNativeRecruitHouse(EngineController &game, HouseId house) {
    SCOPED_TRACE(fmt::format("house={}", std::to_underlying(house)));
    std::string attempts;
    for (size_t faceId = 0; faceId < pOutdoor->faces.size(); ++faceId) {
        const BLVFace &face = pOutdoor->faces[faceId];
        if (!face.Clickable() || (face.attributes & FACE_EVENT_IS_HINT) || !engine->_localEventMap.hasEvent(face.eventId))
            continue;
        if (!std::ranges::any_of(engine->_localEventMap.function(face.eventId), [house](const EvtInstruction &instruction) {
            return instruction.opcode == EVENT_SpeakInHouse && instruction.data.house_id == house;
        }))
            continue;
        const Vec3f center = face.boundingBox.center();
        Vec3f approach = center + face.facePlane.normal * 220;
        // Aim from the camera at the door's centre, rather than placing the party's feet at its centre.
        approach.z -= pParty->eyeLevel;
        const Vec2f delta = center.xy() - approach.xy();
        game.teleportTo(engine->_currentLoadedMapId, approach, TrigLUT.atan2(delta.x, delta.y) * 90 / 512);
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        game.tick();
        if (current_screen_type == SCREEN_GAME) {
            try {
                game.pointMouseAtFace(faceId);
                game.pressAndReleaseButton(BUTTON_LEFT);
                game.tick();
            } catch (const std::exception &error) {
                attempts += fmt::format(" face={} event={} picking={};", faceId, face.eventId, error.what());
            }
        }
        if (current_screen_type == SCREEN_HOUSE) {
            ASSERT_EQ(window_SpeakInHouse->houseId(), house);
            return;
        }
        attempts += fmt::format(" face={} event={} center=({},{},{}) normal=({},{},{}) screen={};",
            faceId, face.eventId, center.x, center.y, center.z, face.facePlane.normal.x,
            face.facePlane.normal.y, face.facePlane.normal.z, std::to_underlying(current_screen_type));
    }
    FAIL() << "No authored door entered house: " << attempts;
}

static void recruitFixture(int roster) {
    EvtInstruction add(EVENT_Add);
    add.data.variable_descr.type = VAR_MM8_Players;
    add.data.variable_descr.value = roster;
    EXPECT_EQ(EvtInterpreter().executeInstruction(add).type, EVT_FLOW_NEXT);
}

static void fillFiveSlots() {
    for (int roster : {2, 3, 4, 5})
        recruitFixture(roster);
    ASSERT_EQ(pParty->pCharacters.size(), 5);
}

static void learnFirstAid() {
    Character &caster = pParty->pCharacters[0];
    caster.setSkillValue(SKILL_BODY, CombinedSkillValue(5, MASTERY_NOVICE));
    caster.setSpellKnown(SPELL_BODY_FIRST_AID, true);
    caster.mana = 100;
}

GAME_TEST(MM8CharacterUI, FifthKeySelectsAndCanBeRebound) {
    createHero(game);
    fillFiveSlots();
    EXPECT_EQ(keyboardActionMapping->keyFor(INPUT_ACTION_SELECT_NPC_1), PlatformKey::KEY_DIGIT_5);
    EXPECT_EQ(keyboardActionMapping->keyFor(INPUT_ACTION_SELECT_CHAR_5), PlatformKey::KEY_DIGIT_5);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
    game.tick();
    ASSERT_TRUE(pParty->hasActiveCharacter());
    EXPECT_EQ(pParty->activeCharacterIndex(), 4);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
    game.tick();
    ASSERT_EQ(pParty->activeCharacterIndex(), 0);
    const PlatformKey previous = engine->config->keybindings.SelectChar5.value();
    engine->config->keybindings.SelectChar5.setValue(PlatformKey::KEY_F7);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
    game.tick();
    EXPECT_EQ(pParty->activeCharacterIndex(), 0);
    game.pressAndReleaseKey(PlatformKey::KEY_F7);
    game.tick();
    EXPECT_EQ(pParty->activeCharacterIndex(), 4);
    engine->config->keybindings.SelectChar5.setValue(previous);
}

GAME_TEST(MM8CharacterUI, FifthKeyTargetsTheFifthMemberWithoutAnActiveSelection) {
    createHero(game);
    fillFiveSlots();
    learnFirstAid();
    for (Character &member : pParty->pCharacters)
        member.health = 1;
    game.castSpell(0, SPELL_BODY_FIRST_AID);
    game.tick();
    ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
    pParty->setActiveCharacterIndex(-1);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
    game.tick();
    EXPECT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
    for (int slot = 0; slot < 4; ++slot)
        EXPECT_EQ(pParty->pCharacters[slot].health, 1);
    EXPECT_EQ(pParty->pCharacters[4].health, 16);
}

GAME_TEST(MM8CharacterUI, EmptyKeyboardAndQueuedTargetsLeaveTargetingIntact) {
    createHero(game);
    learnFirstAid();
    pParty->pCharacters[0].health = 1;
    const int initialSelection = pParty->activeCharacterIndex();
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
    game.tick();
    EXPECT_EQ(pParty->activeCharacterIndex(), initialSelection);
    game.castSpell(0, SPELL_BODY_FIRST_AID);
    game.tick();
    ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
    auto *targeting = pGUIWindow_CastTargetedSpell.get();
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_CastSpell_TargetCharacter, 4, 0);
    game.tick();
    EXPECT_EQ(pGUIWindow_CastTargetedSpell.get(), targeting);
    EXPECT_EQ(pParty->pCharacters[0].health, 1);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
    game.tick();
    EXPECT_EQ(pGUIWindow_CastTargetedSpell.get(), targeting);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
    game.tick();
    EXPECT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
    EXPECT_EQ(pParty->pCharacters[0].health, 16);
}

static void prepareQuickReferenceParty(EngineController &game) {
    createHero(game);
    fillFiveSlots();
    for (int slot = 0; slot < 5; ++slot)
        pParty->pCharacters[slot].name = fmt::format("Member{}", slot + 1);
    Character &fifth = pParty->pCharacters[4];
    fifth.pActiveSkills.fill(CombinedSkillValue());
    fifth.setSkillValue(SKILL_DRAGON_ABILITY, CombinedSkillValue(1, MASTERY_NOVICE));
    fifth.setSkillValue(SKILL_REGENERATION, CombinedSkillValue(1, MASTERY_NOVICE));
    pParty->pCharacters.rosterAt(49).name = "InactiveOnly";
}

static void openQuickReference(EngineController &game) {
    game.pressAndReleaseKey(engine->config->keybindings.QuickReference.value());
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_QUICK_REFERENCE);
}

GAME_TEST(MM8CharacterUI, QuickReferenceUsesFiveNativeColumnsAndCountsRacialSkills) {
    prepareQuickReferenceParty(game);
    auto textTape = tapes.drawnTexts();
    auto quadTape = tapes.hudQuads();
    test.startTaping();
    openQuickReference(game);
    const auto &frame = textTape.back();
    for (int slot = 0; slot < 5; ++slot) {
        const auto name = std::ranges::find(frame, fmt::format("Member{}", slot + 1), &DrawnText::text);
        ASSERT_NE(name, frame.end());
        EXPECT_EQ(name->position.y, 18);
        EXPECT_GE(name->position.x, 102 + 108 * slot);
        EXPECT_LT(name->position.x, 102 + 108 * slot + 84);
    }
    const int skillsY = 47 + 9 * (assets->pFontArrus->GetHeight() + 1);
    EXPECT_TRUE(std::ranges::any_of(frame, [skillsY](const DrawnText &text) {
        return text.text == "2" && text.position.y == skillsY && text.position.x >= 534 && text.position.x < 618;
    }));
    EXPECT_TRUE(quadTape.flatten().contains(DrawnQuad{"quikref", {0, 0}}));
    for (int slot = 0; slot < 5; ++slot) {
        auto *face = game_ui_player_faces[slot][pParty->pCharacters[slot].portraitImageIndex];
        ASSERT_NE(face, nullptr);
        EXPECT_TRUE(quadTape.flatten().contains(DrawnQuad{face->name(), mm8HudPortraitPosition(slot)}));
    }
    EXPECT_FALSE(std::ranges::any_of(frame, [](const DrawnText &text) { return text.text == "InactiveOnly"; }));
    pParty->setActiveCharacterIndex(-1);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
    game.tick();
    EXPECT_EQ(pParty->activeCharacterIndex(), 4);
    EXPECT_EQ(current_screen_type, SCREEN_QUICK_REFERENCE);
    game.pressGuiButton("QuickReference_Exit");
    game.tick();
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
}

GAME_TEST(MM8CharacterUI, SoloQuickReferenceRejectsTheEmptyFifthKey) {
    createHero(game);
    game.pressGuiButton("Game_QuickReference");
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_QUICK_REFERENCE);
    const int selected = pParty->activeCharacterIndex();
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
    game.tick();
    EXPECT_EQ(pParty->activeCharacterIndex(), selected);
    EXPECT_EQ(pParty->pCharacters.size(), 1);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
}

GAME_TEST(MM8CharacterUI, FifthKeySelectsWithinTheNativeInn) {
    createHero(game);
    fillFiveSlots();
    enterNativeRecruitHouse(game, static_cast<HouseId>(185));
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
    game.tick();
    ASSERT_TRUE(pParty->hasActiveCharacter());
    EXPECT_EQ(pParty->activeCharacterIndex(), 4);
    EXPECT_EQ(current_screen_type, SCREEN_HOUSE);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
}

GAME_TEST(MM8CharacterUI, QueuedTargetAfterCancellationLeavesStateUnchanged) {
    createHero(game);
    learnFirstAid();
    pParty->pCharacters[0].health = 1;
    game.castSpell(0, SPELL_BODY_FIRST_AID);
    game.tick();
    ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
    ASSERT_FALSE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
    const int health = pParty->pCharacters[0].health;
    const int mana = pParty->pCharacters[0].mana;
    const int selected = pParty->activeCharacterIndex();
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_CastSpell_TargetCharacter, 0, 0);
    game.tick();
    EXPECT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
    EXPECT_FALSE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
    EXPECT_EQ(pParty->pCharacters[0].health, health);
    EXPECT_EQ(pParty->pCharacters[0].mana, mana);
    EXPECT_EQ(pParty->activeCharacterIndex(), selected);
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
}

GAME_TEST(MM8CharacterUI, RecordTabKeysSwitchTabsAndEscapeReturnsToTheWorld) {
    // I opens the MM8 character record, C, S, A and I switch its tabs, and Escape returns to the world.
    createHero(game);
    auto screen = tapes.screen();
    auto tab = tapes.custom([] { return current_screen_type == SCREEN_CHARACTERS ? current_character_screen_window : WINDOW_NULL; });
    auto paused = tapes.custom([] { return gameTimer->isPaused(); });
    test.startTaping();
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_I);
    game.tick(2); // The world key queues the inventory message for the next frame.
    for (PlatformKey key : {PlatformKey::KEY_C, PlatformKey::KEY_S, PlatformKey::KEY_A, PlatformKey::KEY_I, PlatformKey::KEY_ESCAPE}) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
    EXPECT_EQ(screen, tape(SCREEN_GAME, SCREEN_CHARACTERS, SCREEN_GAME));
    EXPECT_EQ(tab, tape(WINDOW_NULL, WINDOW_CHARACTER_INVENTORY, WINDOW_CHARACTER_STATS, WINDOW_CHARACTER_SKILLS,
                        WINDOW_CHARACTER_AWARDS, WINDOW_CHARACTER_INVENTORY, WINDOW_NULL));
    EXPECT_EQ(paused, tape(false, true, false));
}

GAME_TEST(MM8OffscreenFrame, DISABLED_QuickReferenceCapture) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM8);
    ASSERT_NE(window->nativeHandle(), nullptr);
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *capture = std::getenv("MM8_OFFSCREEN_CAPTURE_PATH");
    ASSERT_NE(capture, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(capture));
    prepareQuickReferenceParty(game);
    openQuickReference(game);
    const RgbaImage frame = drawOffscreenGameFrame(game, true);
    ASSERT_EQ(frame.size(), Sizei(640, 480));
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(current_screen_type, SCREEN_QUICK_REFERENCE);
    // Actual portrait pixels must remain visible under the live bottom character controls, not only draw-call tapes.
    for (int slot = 0; slot < 5; ++slot) {
        SCOPED_TRACE(slot);
        auto *face = game_ui_player_faces[slot][pParty->pCharacters[slot].portraitImageIndex];
        ASSERT_NE(face, nullptr);
        const auto &pixels = face->rgba();
        ASSERT_GE(pixels.width(), 46);
        ASSERT_GE(pixels.height(), 52);
        const Pointi origin = mm8HudPortraitPosition(slot);
        int opaque = 0, mismatch = 0;
        for (int y = 24; y < 52; ++y) {
            for (int x = 16; x < 46; ++x) {
                const Color expected = pixels[y][x];
                if (expected.a != 255)
                    continue;
                ++opaque;
                const Color actual = frame[origin.y + y][origin.x + x];
                mismatch += std::abs(int(expected.r) - actual.r) > 2 || std::abs(int(expected.g) - actual.g) > 2 ||
                    std::abs(int(expected.b) - actual.b) > 2;
            }
        }
        EXPECT_GT(opaque, 100);
        EXPECT_LE(mismatch, opaque / 100);
    }
    writeOffscreenCapture(capture, frame);
}

GAME_TEST(MM7CharacterKeys, FifthDigitKeepsTheFirstHirelingAction) {
    game.startNewGame();
    pParty->pHirelings[0] = NPCData();
    pParty->pHirelings[0].name = "Synthetic first hireling";
    pParty->pHirelings[0].portraitId = 1;
    pParty->pHirelings[0].profession = NPC_PROFESSION_PORTER;
    pParty->pHirelings[0].flags = NPC_HIRED;
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    const int selected = pParty->activeCharacterIndex();
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
    game.tick();
    EXPECT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
    EXPECT_EQ(speakingNpcId, -1);
    EXPECT_EQ(pParty->activeCharacterIndex(), selected);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
}
