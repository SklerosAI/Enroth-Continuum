#include <algorithm>
#include <initializer_list>
#include <map>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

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

static void castAndRecover(EngineController &game, SpellId spell) {
    // Casts from the spellbook, then waits out the hero's recovery.
    game.castSpell(0, spell);
    game.tick();
    for (int frame = 0; frame < 1000 && pParty->pCharacters[0].timeToRecovery > 0_ticks; ++frame)
        game.tick();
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

GAME_TEST(MM8HudSpellEffects, EveryPartyBuffLightsItsCornerIcon) {
    // Every party buff lights its part of the corner panels, or its icon under the left one, from a pedestal or the spellbook.
    ASSERT_NO_FATAL_FAILURE(createVampire(game));
    Character &hero = pParty->pCharacters[0];
    for (Skill skill : {SKILL_FIRE, SKILL_AIR, SKILL_WATER, SKILL_SPIRIT, SKILL_BODY})
        hero.setSkillValue(skill, CombinedSkillValue(10, MASTERY_GRANDMASTER));
    hero.setSkillValue(SKILL_VAMPIRE_ABILITY, CombinedSkillValue(10, MASTERY_GRANDMASTER));
    const int pedestal = decorationOfType(fireResistancePedestal);
    const std::map<std::string, std::string> movementFrames = iconAnimationFrames({"spell21", "spell27", "sp109"});

    struct Source {
        std::variant<int, SpellId> event; // A pedestal's global event, or a spell cast from the book.
        DrawnQuad icon;
    };
    const Pointi left(0, 0);
    const Pointi right(576, 0);
    const std::vector<Source> sources = {
        {531, {"asil09", left}}, // Haste.
        {532, {"asil04", left}}, // Earth Resistance.
        {533, {"asir05", right}}, // Day of the Gods.
        {534, {"asil07", left}}, // Shield.
        {535, {"asil02", left}}, // Water Resistance.
        {536, {"asil01", left}}, // Fire Resistance.
        {537, {"asil08", left}}, // Heroism.
        {539, {"asil05", left}}, // Mind Resistance.
        {540, {"asil06", left}}, // Body Resistance.
        {541, {"asir01", right}}, // Stone Skin.
        {542, {"asil03", left}}, // Air Resistance.
        {SPELL_FIRE_TORCH_LIGHT, {"asir06", right}},
        {SPELL_AIR_WIZARD_EYE, {"asir02", right}},
        {SPELL_SPIRIT_DETECT_LIFE, {"asir03", right}},
        {SPELL_BODY_PROTECTION_FROM_MAGIC, {"asir04", right}},
        {SPELL_AIR_FEATHER_FALL, {"asir07", right}},
        {SPELL_AIR_FLY, {"spell21", {8, 76}}},
        {SPELL_WATER_WATER_WALK, {"spell27", {8, 152}}},
        {SPELL_VAMPIRE_LEVITATE, {"sp109", {8, 228}}},
        {538, {"asil10", left}}, // Immolation lasts five minutes at Master, so it goes last.
    };
    for (const Source &source : sources)
        if (const SpellId *spell = std::get_if<SpellId>(&source.event))
            hero.setSpellKnown(*spell);
    hero.mana = 10000;
    auto quadsTape = tapes.hudQuads();
    test.startTaping();

    for (const Source &source : sources) {
        if (const int *event = std::get_if<int>(&source.event)) {
            const int eventVarId = pLevelDecorations[pedestal].eventVarId;
            engine->_persistentVariables.decorVars[eventVarId] = decorationEventState(*event); // The pedestal casts this event's spell.
            clickDecoration(game, pedestal);
        } else {
            castAndRecover(game, std::get<SpellId>(source.event));
        }
    }

    auto withPanels = quadsTape.filter([](const AccessibleVector<DrawnQuad> &quads) {
        return quads.contains([](const DrawnQuad &quad) { return quad.texture == "asil00"; }); // The spellbook covers the panels.
    });
    auto icons = withPanels.map([&](const AccessibleVector<DrawnQuad> &quads) {
        std::vector<DrawnQuad> result;
        for (const DrawnQuad &quad : quads) {
            if (movementFrames.contains(quad.texture))
                result.push_back(DrawnQuad(movementFrames.at(quad.texture), quad.position));
            else if ((quad.texture.starts_with("asil") || quad.texture.starts_with("asir")) && !quad.texture.ends_with("00"))
                result.push_back(quad);
        }
        std::ranges::sort(result, {}, &DrawnQuad::texture);
        return AccessibleVector<DrawnQuad>(result.begin(), result.end());
    });
    AccessibleVector<AccessibleVector<DrawnQuad>> expected = {{}};
    std::vector<DrawnQuad> lit;
    for (const Source &source : sources) {
        lit.push_back(source.icon);
        std::ranges::sort(lit, {}, &DrawnQuad::texture);
        expected.push_back(AccessibleVector<DrawnQuad>(lit.begin(), lit.end()));
    }
    EXPECT_EQ(icons.unique(), expected);
}
