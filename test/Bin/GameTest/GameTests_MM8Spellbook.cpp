#include <algorithm>
#include <string>
#include <utility>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Localization.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Spells/MM8RacialSpells.h"
#include "Engine/Spells/SpellEnums.h"

#include "GUI/GUIEnums.h"
#include "GUI/GUIWindow.h"
#include "GUI/GUIButton.h"
#include "GUI/UI/UIPopup.h"

static void createHero(EngineController &game, Class clazz) {
    // Creates the MM8 hero of the given race through the creation screen, and enters the first map.
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (int face = 0; face < 28 && pParty->pCharacters[0].classType != clazz; face++) {
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    ASSERT_EQ(pParty->pCharacters[0].classType, clazz);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_H, PlatformKey::KEY_E, PlatformKey::KEY_R, PlatformKey::KEY_O}) {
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
    for (int i = 0; i < 30 && current_screen_type != SCREEN_NPC_DIALOGUE; i++) // The first map greets the party.
        game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(pParty->pCharacters[0].classType, clazz);
}

GAME_TEST(MM8Spellbook, RacialPageCasts) {
    // MM8's spellbook had no Dark Elf, Vampire or Dragon page, so a racial ability couldn't be cast from it.
    createHero(game, CLASS_MM8_VAMPIRE);
    Character &hero = pParty->pCharacters[0];
    hero.setSkillValue(SKILL_VAMPIRE_ABILITY, CombinedSkillValue(2, MASTERY_EXPERT)); // A mastery teacher's job, MM8 can't reach one yet.
    hero.setSpellKnown(SPELL_VAMPIRE_LEVITATE, true);
    hero.mana = 100;
    auto screenTape = tapes.screen();
    auto levitatesTape = tapes.custom([] { return mm8::partyLevitates(); });
    auto mpTape = charTapes.mp(0);
    test.startTaping();

    game.castSpell(0, SPELL_VAMPIRE_LEVITATE);
    game.tick();

    EXPECT_EQ(screenTape, tape(SCREEN_SPELL_BOOK, SCREEN_GAME));
    EXPECT_EQ(levitatesTape, tape(false, true));
    EXPECT_EQ(mpTape, tape(100, 90));
}

GAME_TEST(MM8Spellbook, RacialSpellHelpUsesTheDisplayedSchoolInsteadOfTheLegacyMagicPage) {
    createHero(game, CLASS_MM8_VAMPIRE);
    auto &hero = pParty->pCharacters[0];
    hero.setSkillValue(SKILL_VAMPIRE_ABILITY, CombinedSkillValue(2, MASTERY_EXPERT));
    hero.setSpellKnown(SPELL_VAMPIRE_LEVITATE);
    hero.mana = 100;
    const auto mana = hero.mana;
    game.pressGuiButton("Game_CastSpell");
    game.tick();
    game.pressGuiButton("SpellBook_School10");
    game.tick();
    const auto button = std::ranges::find(pGUIWindow_CurrentMenu->vButtons, "SpellBook_Spell1", &GUIButton::id);
    ASSERT_NE(button, pGUIWindow_CurrentMenu->vButtons.end());
    const auto point = (*button)->rect.center();
    auto titles = tapes.titleLines();
    auto quads = tapes.hudQuads();
    test.startTaping();
    game.pressButton(BUTTON_RIGHT, point);
    game.tick();
    std::string heading;
    for (const auto &line : titles.back())
        heading += line.text + " ";
    EXPECT_NE(heading.find(localization->skillName(SKILL_VAMPIRE_ABILITY)), std::string::npos);
    EXPECT_TRUE(std::ranges::any_of(quads.back(), [](const DrawnQuad &quad) {
        return quad.texture == messagebox_corner_z->name() && quad.position.x == 550 - messagebox_corner_z->width();
    }));
    EXPECT_EQ(hero.mana, mana);
    game.releaseButton(BUTTON_RIGHT, point);
    game.tick();
}
