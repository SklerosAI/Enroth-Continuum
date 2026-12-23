#include "Engine/Mods/MinotaurCleric.h"
#include "Engine/MM6/MM6CreationRules.h"
#include "GUI/UI/Houses/MM6Guild.h"
#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Resources/ResourceManager.h"

#include "GUI/GUIWindow.h"

static constexpr Pointi firstFaceNextArrow = {134, 39};
static constexpr Pointi paladinClassName = {174, 425};
static constexpr Pointi leatherAvailableSkill = {348, 441};
static constexpr Pointi minusCap = {491, 410};
static constexpr Pointi plusCap = {591, 410};
static constexpr Pointi okThumb = {542, 452};

static constexpr Class mm6Knight = static_cast<Class>(0);
static constexpr Class mm6Paladin = static_cast<Class>(9); // MM6 class families are three apart.

static void openPartyCreation(EngineController &game) {
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2); // The main menu closes on the first frame, party creation opens on the second.
}

GAME_TEST(MM6PartyCreationHeadless, ClicksReachVisibleControls) {
    // MM6 party creation used MM7's hit boxes over MM6's art, so clicks on the visible face arrow, class names,
    // available skills and plus/minus caps changed nothing or hit a different control.
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    openPartyCreation(game);
    ASSERT_EQ(current_screen_type, SCREEN_PARTY_CREATION);

    test.startTaping();
    auto screenTape = tapes.screen();
    auto faceTape = charTapes.face(0);
    auto classTape = charTapes.clazz(0);
    auto leatherTape = charTapes.hasSkill(0, SKILL_LEATHER);
    auto mightTape = charTapes.stat(0, ATTRIBUTE_MIGHT);
    auto bonusTape = tapes.custom([] { return CharacterCreation_GetUnspentAttributePointCount(); });
    game.tick(); // Tapes the party as it was created.

    game.pressAndReleaseButton(BUTTON_LEFT, firstFaceNextArrow);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, paladinClassName);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, leatherAvailableSkill);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, plusCap);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, minusCap);
    game.tick();

    EXPECT_EQ(faceTape, tape(0, 1));
    EXPECT_EQ(classTape, tape(mm6Knight, mm6Paladin));
    EXPECT_EQ(leatherTape, tape(true, false, true)); // A Knight starts with Leather, a Paladin learns it here.
    EXPECT_EQ(mightTape, tape(14, 15, 14));
    EXPECT_EQ(bonusTape, tape(50, 49, 50));
    EXPECT_EQ(screenTape, tape(SCREEN_PARTY_CREATION));
}

GAME_TEST(MM6PartyCreationHeadless, ThumbStartsGame) {
    // MM6's OK thumb sat under MM7's Clear hit box, so clicking it reset the party instead of starting the game.
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    test.startTaping();
    auto screenTape = tapes.screen();
    auto bonusTape = tapes.custom([] { return CharacterCreation_GetUnspentAttributePointCount(); });

    openPartyCreation(game);
    ASSERT_EQ(screenTape.back(), SCREEN_PARTY_CREATION);

    // Each character takes its first two optional skills and up to three points in every attribute.
    for (PlatformKey key : {PlatformKey::KEY_DIGIT_1, PlatformKey::KEY_DIGIT_2, PlatformKey::KEY_DIGIT_3, PlatformKey::KEY_DIGIT_4}) {
        game.pressAndReleaseKey(key);
        game.tick();
        for (int skill = 0; skill < 2; skill++) {
            game.pressGuiButton(fmt::format("PartyCreation_Skill{}", skill));
            game.tick();
        }
        for (int attribute = 0; attribute < 7; attribute++) {
            for (int point = 0; point < 3; point++) {
                game.pressAndReleaseKey(PlatformKey::KEY_ADD);
                game.tick();
            }
            game.pressAndReleaseKey(PlatformKey::KEY_DOWN);
            game.tick();
        }
    }
    ASSERT_EQ(bonusTape.back(), 0);

    game.pressAndReleaseButton(BUTTON_LEFT, okThumb);
    game.skipLoadingScreen();
    game.tick();

    EXPECT_EQ(screenTape.back(), SCREEN_GAME);
}

GAME_TEST(MM6PartyCreationHeadless, AttributeColorsFollowNativeClassAndPointChanges) {
    openPartyCreation(game);
    for (int i = 0; i < 4; ++i)
        for (Attribute stat : allStatAttributes())
            EXPECT_EQ(pParty->pCharacters[i].GetStatColor(stat), ui_character_stat_default_color);
    EXPECT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 50);
    game.pressAndReleaseButton(BUTTON_LEFT, plusCap);
    game.tick();
    EXPECT_EQ(pParty->pCharacters[0].GetStatColor(ATTRIBUTE_MIGHT), ui_character_stat_buffed_color);
    EXPECT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 49);
    game.pressAndReleaseButton(BUTTON_LEFT, minusCap);
    game.tick();
    EXPECT_EQ(pParty->pCharacters[0].GetStatColor(ATTRIBUTE_MIGHT), ui_character_stat_default_color);
    EXPECT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 50);
    game.pressAndReleaseButton(BUTTON_LEFT, minusCap);
    game.tick();
    EXPECT_EQ(pParty->pCharacters[0].GetStatColor(ATTRIBUTE_MIGHT), ui_character_stat_debuffed_color);
    EXPECT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 51);
    game.pressAndReleaseButton(BUTTON_LEFT, plusCap);
    game.tick();
    EXPECT_EQ(pParty->pCharacters[0].GetStatColor(ATTRIBUTE_MIGHT), ui_character_stat_default_color);
    EXPECT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 50);
}

GAME_TEST(MM6MinotaurCleric, ClericWithAxeKeepsFiftyPointPoolAndNativeGrowth) {
    // The Minotaur Cleric uses the native Cleric growth and shared creation budget with Axe and Body.
    if (!minotaur::ready(engine->gameTitle()))
        GTEST_SKIP() << "Requires ENROTH_MM6_MINOTAUR_CLERIC=1";
    ASSERT_TRUE(engine->resources()->hasMinotaurArt()) << "Set ENROTH_MM6_MINOTAUR_ICONS to the original MM8 icons.lod";
    openPartyCreation(game);
    game.pressGuiButton("PartyCreation_Class18");
    game.tick();
    Character &character = pParty->pCharacters[0];
    ASSERT_EQ(character.classType, static_cast<Class>(18));
    EXPECT_EQ(character.uCurrentFace, 12);
    const int clericEndurance = mm6::creationRules().startingStats[1][static_cast<int>(ATTRIBUTE_ENDURANCE)];
    EXPECT_EQ(character.GetBaseEndurance(), clericEndurance + 2);
    EXPECT_EQ(character.GetStatColor(ATTRIBUTE_ENDURANCE), ui_character_stat_default_color);
    character.IncreaseAttribute(ATTRIBUTE_ENDURANCE);
    EXPECT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 49);
    character.DecreaseAttribute(ATTRIBUTE_ENDURANCE);
    EXPECT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 50);
    for (int point = 0; point < 10; ++point)
        character.DecreaseAttribute(ATTRIBUTE_ENDURANCE);
    EXPECT_EQ(character.GetBaseEndurance(), clericEndurance); // The native starting-minus-two floor.
    EXPECT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 52);
    EXPECT_EQ(character.GetStatColor(ATTRIBUTE_ENDURANCE), ui_character_stat_debuffed_color);
    character.IncreaseAttribute(ATTRIBUTE_ENDURANCE);
    character.IncreaseAttribute(ATTRIBUTE_ENDURANCE);
    EXPECT_EQ(character.GetSkillIdxByOrder(0), SKILL_AXE);
    EXPECT_EQ(character.GetSkillIdxByOrder(1), SKILL_BODY);
    EXPECT_TRUE(mm6::classLearnsSkill(character, SKILL_MACE));
    EXPECT_TRUE(mm6::classLearnsSkill(character, SKILL_REPAIR));
    EXPECT_TRUE(mm6::classLearnsSkill(character, SKILL_MERCHANT));
    EXPECT_TRUE(mm6::classLearnsSkill(character, SKILL_AXE));
    EXPECT_TRUE(mm6::classLearnsSkill(character, SKILL_CHAIN));
    EXPECT_TRUE(mm6::classLearnsSkill(character, SKILL_PLATE));
    EXPECT_FALSE(mm6::classLearnsSkill(character, SKILL_SHIELD));
    EXPECT_TRUE(mm6::classLearnsSkill(character, SKILL_LIGHT));
    EXPECT_TRUE(mm6::classLearnsSkill(character, SKILL_DARK));
    EXPECT_FALSE(mm6::classLearnsSkill(character, SKILL_FIRE));
    EXPECT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 50);
    character.IncreaseAttribute(ATTRIBUTE_MIGHT);
    EXPECT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 49);
    EXPECT_EQ(character.GetStatColor(ATTRIBUTE_MIGHT), ui_character_stat_buffed_color);
    character.DecreaseAttribute(ATTRIBUTE_MIGHT);
    EXPECT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 50);
    character.DecreaseAttribute(ATTRIBUTE_MIGHT);
    EXPECT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 51);
    EXPECT_EQ(character.GetStatColor(ATTRIBUTE_MIGHT), ui_character_stat_debuffed_color);
    character.IncreaseAttribute(ATTRIBUTE_MIGHT);
    EXPECT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 50);
    for (int choice = 0; choice < 9; ++choice)
        ASSERT_NE(character.GetSkillIdxByOrder(choice + 4), SKILL_INVALID);
    EXPECT_EQ(character.GetSkillIdxByOrder(13), SKILL_INVALID);
    for (int face : {12, 13}) {
        SCOPED_TRACE(face);
        character.classType = static_cast<Class>(18);
        if (face == 13) {
            game.pressAndReleaseButton(BUTTON_LEFT, firstFaceNextArrow);
            game.tick();
        }
        EXPECT_EQ(character.uCurrentFace, face);
        EXPECT_EQ(character.uVoiceID, static_cast<unsigned>(face - 12));
        EXPECT_EQ(character.GetBaseEndurance(), clericEndurance + 2);
        EXPECT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 50);
        for (int tier = 0; tier < 3; ++tier) {
            character.classType = static_cast<Class>(18 + tier);
            EXPECT_EQ(character.maxSkillMastery(SKILL_MERCHANT), MASTERY_MASTER);
            EXPECT_EQ(character.maxSkillMastery(SKILL_REPAIR), MASTERY_MASTER);
            const int hp = character.GetMaxHealth();
            const int sp = character.GetMaxMana();
            character.classType = static_cast<Class>(3 + tier);
            EXPECT_EQ(character.GetMaxHealth(), hp);
            EXPECT_EQ(character.GetMaxMana(), sp);
        }
    }
    character.ChangeClass(static_cast<Class>(18));
    EXPECT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 50);
    for (int i = 0; i < 30; ++i)
        character.DecreaseAttribute(ATTRIBUTE_MIGHT);
    EXPECT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 52);
    character.ChangeClass(static_cast<Class>(3));
    EXPECT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 50);
    EXPECT_EQ(character.GetBaseEndurance(), clericEndurance); // Native Clerics do not receive the class bonus.
}
