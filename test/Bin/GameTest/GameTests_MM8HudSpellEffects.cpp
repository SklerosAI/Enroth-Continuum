#include <initializer_list>
#include <map>
#include <string>
#include <string_view>

#include "Testing/Game/GameTest.h"
#include "MM8EnvironmentTestHelpers.h"
#include "MM8FortuneTestHelpers.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/EngineIocContainer.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Party.h"
#include "Engine/SpellFxRenderer.h"
#include "Engine/Spells/SpellEnums.h"
#include "Engine/Tables/IconFrameTable.h"

#include "GUI/MM8HudLayout.h"

static constexpr DecorationId fireResistancePedestal = static_cast<DecorationId>(210); // dec49, the one on Dagger Wound Island.
static const Vec3f templeIslandBarrel(3744, 14632, 544);

static void createVampire(EngineController &game) {
    // A Vampire hero on Dagger Wound Island, with no monsters to raise the alert.
    engine->config->debug.NoActors.setValue(true);
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, CLASS_MM8_VAMPIRE));
}

static std::map<std::string, std::string> iconAnimationFrames(std::initializer_list<std::string_view> animations) {
    // Texture name of every frame of these icon animations, to the name of the animation.
    std::map<std::string, std::string> result;
    for (std::string_view animation : animations) {
        const int id = pIconsFrameTable->animationId(animation);
        for (Duration time = 0_ticks; time < pIconsFrameTable->animationLength(id); time += 1_ticks)
            result[pIconsFrameTable->animationFrame(id, time)->name()] = animation;
    }
    return result;
}

GAME_TEST(MM8HudSpellEffects, PortraitsSparkleForPedestalsBarrelsAndPartyBuffs) {
    // Nothing sparkled over the portraits in MM8, not for a pedestal's spell, a barrel's drink or a party buff spell.
    ASSERT_NO_FATAL_FAILURE(createVampire(game));
    Character &hero = pParty->pCharacters[0];
    hero.setSkillValue(SKILL_AIR, CombinedSkillValue(1, MASTERY_NOVICE));
    hero.setSpellKnown(SPELL_AIR_PROTECTION_FROM_AIR);
    hero.mana = 100;
    const int pedestal = decorationOfType(fireResistancePedestal);
    const int barrel = decorationAt(templeIslandBarrel);
    const std::map<std::string, std::string> frames = iconAnimationFrames({"spell03", "spboost1", "spboost2", "spell14"});
    auto quadsTape = tapes.hudQuads();
    test.startTaping();

    for (int source = 0; source < 3; source++) {
        if (source == 0) {
            clickDecoration(game, pedestal);
        } else if (source == 1) {
            clickDecoration(game, barrel);
        } else {
            game.castSpell(0, SPELL_AIR_PROTECTION_FROM_AIR);
            game.tick();
        }
        for (int frame = 0; frame < 30 && EngineIocContainer::ResolveSpellFxRenderer()->pCharacterBuffs[0].bRender; frame++)
            game.tick(); // The sparkle plays out.
    }

    auto sparkles = quadsTape.map([&](const AccessibleVector<DrawnQuad> &quads) {
        for (const DrawnQuad &quad : quads)
            if (frames.contains(quad.texture))
                return DrawnQuad(frames.at(quad.texture), quad.position);
        return DrawnQuad();
    });
    const Pointi portrait = mm8HudPortraitPosition(0);
    // The barrel raises Might, then notes the barrel down, and the note's sparkle replaces the stat's.
    EXPECT_EQ(sparkles.unique(), tape(DrawnQuad(), DrawnQuad("spell03", portrait), DrawnQuad(), DrawnQuad("spboost1", portrait), DrawnQuad(),
                                      DrawnQuad("spell14", portrait), DrawnQuad()));
}
