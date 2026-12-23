#include "Testing/Game/GameTest.h"

#include "Engine/Graphics/Viewport.h"
#include "Engine/Party.h"
#include "Engine/Spells/SpellEnums.h"

#include "MM8ChestTestHelpers.h"
#include "MM8FortuneTestHelpers.h"

GAME_TEST(MM8GrayFaceStability, PrismaticLightBeamDisappears) {
    // Prismatic Light left a beam in the middle of the screen after the spell finished.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    engine->config->debug.NoActors.setValue(true);
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, pMapTable->GetMapInfo("d05.blv")));

    Character &hero = pParty->pCharacters[0];
    hero.classType = CLASS_MM8_PRIEST_OF_LIGHT;
    hero.setSkillValue(SKILL_LIGHT, CombinedSkillValue(7, MASTERY_EXPERT));
    hero.setSpellKnown(SPELL_LIGHT_PRISMATIC_LIGHT);
    hero.mana = 100;

    const Pointi viewportOrigin = pViewport.topLeft();
    auto quads = tapes.hudQuads();
    auto mana = charTapes.mp(0);
    auto recovering = charTapes.isRecovering(0);
    test.startTaping();
    game.tick();

    game.castSpell(0, SPELL_LIGHT_PRISMATIC_LIGHT);
    game.tick(); // The spellbook queues the cast for the next frame.
    game.tick(7); // The beam runs for 625 milliseconds in the original sprite table.

    const auto beam = quads.map([viewportOrigin](const auto &frame) {
        return frame.contains([viewportOrigin](const DrawnQuad &quad) {
            return quad.position == viewportOrigin && quad.texture.starts_with("sp84b");
        });
    }).unique();
    EXPECT_EQ(beam, tape(false, true, false));
    EXPECT_EQ(mana, tape(100, 65));
    EXPECT_CONTAINS(recovering, true);
}
