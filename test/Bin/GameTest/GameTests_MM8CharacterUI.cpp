#include <algorithm>
#include <array>
#include <cstdlib>
#include <exception>
#include <string>
#include <string_view>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8FortuneTestHelpers.h"

#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtInterpreter.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Localization.h"
#include "Engine/Objects/Actor.h"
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

static constexpr std::array<int, 5> nativeSlotX = {{19, 118, 213, 308, 405}}; // MM8-Rel.exe 0x4FF9E0.
static constexpr std::array<int, 5> nativeVitalFrameX = {{84, 181, 277, 373, 468}}; // MM8-Rel.exe 0x4F59A4.
static constexpr std::array<int, 4> nativeEmptySlotCoverX = {{110, 208, 305, 403}}; // MM8-Rel.exe 0x4CA5DE to 0x4CA647.

static void removeMonsters() {
    // Takes the monsters off the map, so that none raises the alert that recolors the readiness gems.
    for (Actor &actor : pActors)
        actor.aiState = Removed;
}

static Pointi portraitCenter(int slot) {
    return {nativeSlotX[slot] + 31, 389 + 40};
}

static std::string nativeFace(int slot, int frame) {
    // Face set and frame both count from 1 in the icon name.
    return fmt::format("pc{:02}-{:02}", static_cast<int>(pParty->pCharacters[slot].uCurrentFace) + 1, frame);
}

static bool isReadinessGem(const DrawnQuad &quad) {
    return quad.texture == "statg" || quad.texture == "staty" || quad.texture == "statr";
}

static bool isPortraitQuad(const DrawnQuad &quad) {
    // A face or an effect tiled down over it, but not the selection ring drawn at the same place or the cursor over the face.
    return std::ranges::contains(nativeSlotX, quad.position.x) && quad.position.y >= 389 && quad.position.y < 389 + 80 &&
        quad.texture != "selring";
}

static std::vector<DrawnQuad> portraitQuads(const AccessibleVector<DrawnQuad> &frame) {
    return frame.filter(&isPortraitQuad);
}

static std::vector<DrawnQuad> panelLayout(const AccessibleVector<DrawnQuad> &frame) {
    // The party panel with the animated faces reduced to where they are drawn.
    std::vector<DrawnQuad> result;
    for (const DrawnQuad &quad : frame) {
        if (isPortraitQuad(quad))
            result.push_back({"portrait", quad.position});
        else if (quad.texture == "selring" || isReadinessGem(quad) || quad.texture == "manafrm" || quad.texture.starts_with("ibshield"))
            result.push_back(quad);
    }
    return result;
}

static std::vector<DrawnQuad> expectedPanel(int size, int selected) {
    // MM8-Rel.exe 0x4CA371 draws the faces, the ring, the gems, the bar frames and then the covers of the empty slots.
    std::vector<DrawnQuad> result;
    for (int slot = 0; slot < size; ++slot)
        result.push_back({"portrait", {nativeSlotX[slot], 389}});
    result.push_back({"selring", {nativeSlotX[selected], 389}});
    for (int slot = 0; slot < size; ++slot)
        result.push_back({"statg", {nativeSlotX[slot] - 8, 458}});
    for (int slot = 0; slot < size; ++slot)
        result.push_back({"manafrm", {nativeVitalFrameX[slot], 429}});
    for (int slot = size; slot < 5; ++slot)
        result.push_back({fmt::format("ibshield{:02}", slot), {nativeEmptySlotCoverX[slot - 1], 388}});
    return result;
}

static std::vector<DrawnQuad> ringAndGems(const AccessibleVector<DrawnQuad> &frame) {
    return frame.filter([](const DrawnQuad &quad) { return quad.texture == "selring" || isReadinessGem(quad); });
}

static std::vector<DrawnQuad> expectedRingAndGems(int selected, std::initializer_list<int> ready) {
    // Pass -1 for a party with nobody selected.
    std::vector<DrawnQuad> result;
    if (selected >= 0)
        result.push_back({"selring", {nativeSlotX[selected], 389}});
    for (int slot : ready)
        result.push_back({"statg", {nativeSlotX[slot] - 8, 458}});
    return result;
}

static std::vector<DrawnQuad> vitalBarsAt(const AccessibleVector<DrawnQuad> &frame, int x) {
    return frame.filter([x](const DrawnQuad &quad) {
        return quad.position.x == x && (quad.texture == "manag" || quad.texture == "manay" || quad.texture == "manar" || quad.texture == "manab");
    });
}

static std::vector<DrawnQuad> expectedVitalBar(std::string_view texture, int x, int points, int maxPoints) {
    // MM8-Rel.exe 0x41B67A starts the 49 pixel bar at y 430 and cuts the missing part off its top, truncated.
    const double ratio = std::min(1.0, static_cast<double>(points) / maxPoints);
    return {{std::string(texture), {x, 430 + static_cast<int>((1.0 - ratio) * 49)}}};
}

static void waitForRecovery(EngineController &game, int slot) {
    for (int frame = 0; pParty->pCharacters[slot].timeToRecovery > 0_ticks; ++frame) {
        ASSERT_LT(frame, 200);
        game.tick();
    }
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

GAME_TEST(MM8CharacterUI, QuickReferenceFameCountsOnlyTheFirstMembersExperience) {
    // The quick reference showed the whole party's experience over 1000 as fame, where MM8 counts only the first member's
    // experience over 250, whoever is selected.
    createHero(game);
    fillFiveSlots();
    pParty->pCharacters[0].experience = 25249; // Experience fixtures.
    for (int slot = 1; slot < 5; ++slot)
        pParty->pCharacters[slot].experience = 1000000;
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_4);
    game.tick();
    ASSERT_EQ(pParty->activeCharacterIndex(), 3);
    auto textTape = tapes.drawnTexts();
    test.startTaping();
    openQuickReference(game);
    const std::string fame = fmt::format("\r261{}: {}", localization->str(LSTR_FAME), 100);
    EXPECT_CONTAINS(textTape.back(), (DrawnText{fame, colorTable.White, {0, 323}}));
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

GAME_TEST(MM8CharacterUI, VampireStatsShowMindResistanceAsImmune) {
    // A vampire's stats page showed Mind resistance as 65000 / 65000 instead of Immune.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, CLASS_MM8_VAMPIRE));
    auto textTape = tapes.drawnTexts();
    test.startTaping();
    game.pressAndReleaseKey(PlatformKey::KEY_I);
    game.tick(2); // The world key queues the inventory message for the next frame.
    game.pressAndReleaseKey(PlatformKey::KEY_C);
    game.tick();
    ASSERT_EQ(current_character_screen_window, WINDOW_CHARACTER_STATS);
    const auto line = [&](LstrId name) {
        const auto found = std::ranges::find_if(textTape.back(), [&](const DrawnText &text) {
            return text.text.starts_with(localization->str(name));
        });
        return found == textTape.back().end() ? std::string() : found->text;
    };
    const std::string immune = fmt::format("\r180{}\n", localization->str(LSTR_IMMUNE));
    EXPECT_TRUE(line(LSTR_MIND).ends_with(immune)) << line(LSTR_MIND);
    for (LstrId other : {LSTR_FIRE, LSTR_AIR, LSTR_WATER, LSTR_EARTH, LSTR_BODY}) {
        EXPECT_FALSE(line(other).empty()) << std::to_underlying(other);
        EXPECT_FALSE(line(other).contains(localization->str(LSTR_IMMUNE))) << line(other);
    }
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

GAME_TEST(MM8PartyPanel, EveryPartySizeShowsItsMembersAndCoversTheEmptySlots) {
    // Each member has a face, a gem and a bar frame in its slot, each empty slot has its cover, and only members can be selected.
    createHero(game);
    removeMonsters();
    auto quads = tapes.hudQuads();
    auto selected = tapes.activeCharacterIndex();
    test.startTaping();
    game.tick();
    recruitFixture(2);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_2);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, portraitCenter(2));
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_3);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, portraitCenter(0));
    game.tick();
    for (int roster : {3, 4, 5}) {
        recruitFixture(roster);
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, portraitCenter(3));
    game.tick();
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_EQ(selected, tape(0, 1, 0, 4, 3));
    EXPECT_EQ(quads.map(panelLayout).unique(), tape(expectedPanel(1, 0), expectedPanel(2, 0), expectedPanel(2, 1), expectedPanel(2, 0),
                                                     expectedPanel(3, 0), expectedPanel(4, 0), expectedPanel(5, 0), expectedPanel(5, 4),
                                                     expectedPanel(5, 3)));
}

GAME_TEST(MM8PartyPanel, VitalBarsShrinkAndRecolorWithTheirPoints) {
    // The health bar is green above half, yellow above a quarter and red down to one point, both bars lose their top as points go, and no
    // points means no bar.
    createHero(game);
    recruitFixture(2);
    removeMonsters();
    Character &hero = pParty->pCharacters[0];
    Character &cleric = pParty->pCharacters[1];
    const int maxHealth = hero.GetMaxHealth();
    const int maxMana = cleric.GetMaxMana();
    ASSERT_GE(maxHealth, 8);
    ASSERT_GE(maxMana, 4);
    hero.health = maxHealth;
    cleric.mana = maxMana;
    auto quads = tapes.hudQuads();
    auto health = charTapes.hp(0);
    auto mana = charTapes.mp(1);
    test.startTaping();
    game.tick();
    for (int points : {maxHealth + 5, maxHealth / 2 + 1, maxHealth / 2, maxHealth / 4 + 1, maxHealth / 4, 1, 0}) {
        hero.health = points;
        game.tick();
    }
    for (int points : {maxMana / 2, 1, 0}) {
        cleric.mana = points;
        game.tick();
    }
    EXPECT_EQ(health, tape(maxHealth, maxHealth + 5, maxHealth / 2 + 1, maxHealth / 2, maxHealth / 4 + 1, maxHealth / 4, 1, 0));
    EXPECT_EQ(mana, tape(maxMana, maxMana / 2, 1, 0));
    EXPECT_EQ(quads.map([](const AccessibleVector<DrawnQuad> &frame) { return vitalBarsAt(frame, 85); }).unique(),
              tape(expectedVitalBar("manag", 85, maxHealth, maxHealth), expectedVitalBar("manag", 85, maxHealth / 2 + 1, maxHealth),
                   expectedVitalBar("manay", 85, maxHealth / 2, maxHealth), expectedVitalBar("manay", 85, maxHealth / 4 + 1, maxHealth),
                   expectedVitalBar("manar", 85, maxHealth / 4, maxHealth), expectedVitalBar("manar", 85, 1, maxHealth),
                   std::vector<DrawnQuad>()));
    EXPECT_EQ(quads.map([](const AccessibleVector<DrawnQuad> &frame) { return vitalBarsAt(frame, 186); }).unique(),
              tape(expectedVitalBar("manab", 186, maxMana, maxMana), expectedVitalBar("manab", 186, maxMana / 2, maxMana),
                   expectedVitalBar("manab", 186, 1, maxMana), std::vector<DrawnQuad>()));
}

GAME_TEST(MM8PartyPanel, RecoveringMemberHasNoGemAndHandsOnTheSelection) {
    // A recovering member has no gem and passes the selection to a ready member, and its gem comes back once it recovers.
    createHero(game);
    removeMonsters();
    Character &hero = pParty->pCharacters[0];
    if (InventoryEntry bow = hero.inventory.entry(ITEM_SLOT_BOW))
        hero.inventory.take(bow); // With nothing in reach and no bow, an attack is a swing at the air.
    const PlatformKey attack = engine->config->keybindings.Attack.value();
    auto quads = tapes.hudQuads();
    auto selected = tapes.activeCharacterIndex();
    auto recovering = charTapes.isRecovering(0);
    test.startTaping();
    game.tick();
    game.pressAndReleaseKey(attack);
    game.tick();
    ASSERT_NO_FATAL_FAILURE(waitForRecovery(game, 0));
    recruitFixture(2);
    game.tick();
    game.pressAndReleaseKey(attack);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
    game.tick();
    ASSERT_NO_FATAL_FAILURE(waitForRecovery(game, 0));
    engine->config->gameplay.FixMM8InactivePlayersActing.setValue(false);
    game.pressAndReleaseKey(attack);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
    game.tick();
    ASSERT_NO_FATAL_FAILURE(waitForRecovery(game, 0));
    EXPECT_EQ(recovering, tape(false, true, false, true, false, true, false));
    EXPECT_EQ(selected, tape(0, -1, 0, 1, 0, 1));
    EXPECT_EQ(quads.map(ringAndGems).unique(), tape(expectedRingAndGems(0, {0}), expectedRingAndGems(-1, {}), expectedRingAndGems(0, {0}),
                                                     expectedRingAndGems(0, {0, 1}), expectedRingAndGems(1, {1}), expectedRingAndGems(0, {1}),
                                                     expectedRingAndGems(0, {0, 1}), expectedRingAndGems(1, {1}), expectedRingAndGems(1, {0, 1})));
}

GAME_TEST(MM8PartyPanel, ConditionsChangeTheFacesAndRefuseTheSelection) {
    // Mistform and party invisibility left the faces looking as usual, and a stoned face was drawn under the invisibility mask. A
    // condition shows its expression or the dead or eradicated face, and a member who can't act can't be selected.
    createHero(game);
    fillFiveSlots();
    removeMonsters();
    auto quads = tapes.hudQuads();
    auto selected = tapes.activeCharacterIndex();
    test.startTaping();
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
    game.tick();
    const Time later = pParty->GetPlayingTime() + Duration::fromHours(1);
    pParty->pCharacters[0].SetCondition(CONDITION_WEAK, 0);
    pParty->pCharacters[1].SetCondition(CONDITION_SLEEP, 0);
    pParty->pCharacters[1].mm8CharacterBuffs[CHARACTER_BUFF_MM8_MISTFORM].Apply(later, MASTERY_MASTER, 0, 0, 0);
    pParty->pCharacters[2].SetCondition(CONDITION_PETRIFIED, 0);
    pParty->pCharacters[3].SetCondition(CONDITION_DEAD, 0);
    pParty->pCharacters[4].SetCondition(CONDITION_ERADICATED, 0);
    game.tick(2); // The first frame still draws the old expressions, then the condition expressions take over.
    const std::array<std::string, 5> faces = {nativeFace(0, 3), nativeFace(1, 4), nativeFace(2, 12), "dead", "eradcate"};
    const Color halfOpaque(255, 255, 255, 128);
    const std::vector<DrawnQuad> mistformSleeper = {{faces[1], {118, 389}}, {"sptext01", {118, 389}, halfOpaque},
                                                    {"sptext01", {118, 453}, halfOpaque},
                                                    {"facemask", {118, 389}}}; // The shimmer tiles 64 pixels high over the face.
    std::vector<DrawnQuad> expected = {{faces[0], {19, 389}}};
    expected.insert(expected.end(), mistformSleeper.begin(), mistformSleeper.end());
    for (int slot = 2; slot < 5; ++slot)
        expected.push_back({faces[slot], {nativeSlotX[slot], 389}});
    EXPECT_EQ(portraitQuads(quads.back()), expected);
    EXPECT_EQ(ringAndGems(quads.back()), expectedRingAndGems(0, {0}));
    const auto healthBars = quads.back().filter([](const DrawnQuad &quad) {
        return quad.texture == "manag" || quad.texture == "manay" || quad.texture == "manar";
    });
    EXPECT_EQ(healthBars.map([](const DrawnQuad &quad) { return quad.position.x; }), tape(85, 182, 278));
    for (PlatformKey key : {PlatformKey::KEY_DIGIT_2, PlatformKey::KEY_DIGIT_3, PlatformKey::KEY_DIGIT_4, PlatformKey::KEY_DIGIT_5}) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
    game.pressAndReleaseButton(BUTTON_LEFT, portraitCenter(2));
    game.tick();
    EXPECT_EQ(selected, tape(0, 4, 0));
    pParty->pPartyBuffs[PARTY_BUFF_INVISIBILITY].Apply(later, MASTERY_MASTER, 0, 0, -1);
    game.tick();
    expected.clear();
    for (int slot = 0; slot < 5; ++slot) {
        const Pointi position(nativeSlotX[slot], 389);
        if (slot == 1)
            expected.insert(expected.end(), mistformSleeper.begin(), mistformSleeper.end()); // Mistform wins over party invisibility.
        else
            expected.insert(expected.end(), {{faces[slot], position}, {faces[slot], position, Color(0, 0, 0, 128)}, {"facemask", position}}); // Drawn, darkened, masked.
    }
    EXPECT_EQ(portraitQuads(quads.back()), expected);
    EXPECT_EQ(ringAndGems(quads.back()), expectedRingAndGems(0, {0}));
}

GAME_TEST(MM8PartyPanel, DISABLED_CaptureConditionFaces) {
    // Frames for review: a five member party with a member at half health, a stoned one, one in Mistform, a recovering
    // one and a sleeping one, and the same party under party invisibility.
    ASSERT_FALSE(window->isVisible());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *path = std::getenv("MM8_SYSTEMS_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));
    const std::string base = std::string(path).substr(0, std::string_view(path).size() - 4);
    const auto capture = [&](std::string_view suffix) {
        writeOffscreenCapture(fmt::format("{}-{}.png", base, suffix).c_str(), drawOffscreenGameFrame(game));
    };
    createHero(game);
    fillFiveSlots();
    removeMonsters();
    const Time later = pParty->GetPlayingTime() + Duration::fromHours(1);
    pParty->pCharacters[0].health = pParty->pCharacters[0].GetMaxHealth() / 2;
    pParty->pCharacters[1].SetCondition(CONDITION_PETRIFIED, 0);
    pParty->pCharacters[2].mm8CharacterBuffs[CHARACTER_BUFF_MM8_MISTFORM].Apply(later, MASTERY_MASTER, 0, 0, 0);
    pParty->pCharacters[3].SetRecoveryTime(Duration::fromHours(1));
    pParty->pCharacters[4].SetCondition(CONDITION_SLEEP, 0);
    game.tick(2); // The first frame still draws the old expressions, then the condition expressions take over.
    capture("conditions");
    pParty->pPartyBuffs[PARTY_BUFF_INVISIBILITY].Apply(later, MASTERY_MASTER, 0, 0, -1);
    game.tick();
    capture("invisible");
}
