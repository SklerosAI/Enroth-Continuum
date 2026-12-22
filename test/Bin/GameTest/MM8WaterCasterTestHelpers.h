#pragma once

#include <array>
#include <optional>
#include <utility>

#include "Testing/Extensions/ThrowingAssertions.h"
#include "MM8FirstMapGreetingTestHelpers.h"

#include "Engine/Components/Control/EngineController.h"
#include "Engine/EngineGlobals.h"
#include "Engine/MM8/MM8CharacterClass.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Spells/SpellEnums.h"
#include "GUI/GUIWindow.h"

inline void createWaterCaster(EngineController &game, SpellId spell) {
    // Declares a native Necromancer-to-Lich caster. This is not a promotion-quest completion.
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (int face = 0; face < 28 && pParty->pCharacters[0].classType != CLASS_MM8_NECROMANCER; face++) {
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    ASSERT_EQ(pParty->pCharacters[0].classType, CLASS_MM8_NECROMANCER);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_V, PlatformKey::KEY_L, PlatformKey::KEY_A, PlatformKey::KEY_D}) {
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
    game.runGameRoutine([] {
        const size_t roster = pParty->pCharacters.rosterIdAt(0);
        const auto source = mm8::characterClassIdentity(pParty->pCharacters.rosterAt(roster));
        ASSERT_EQ(source, (mm8::ClassFormIdentity{0, std::nullopt}));
        const std::array request = {mm8::CharacterClassTransitionRequest{
            pParty->pCharacters.mm8BindingForRoster(roster).instanceId, source, {1, std::nullopt}}};
        auto promotion = mm8::prepareCharacterClassPromotions(request);
        ASSERT_TRUE(promotion.commit());
    });
    Character &hero = pParty->pCharacters[0];
    ASSERT_EQ(hero.classType, CLASS_MM8_LICH);
    ASSERT_EQ(hero.maxSkillMastery(SKILL_WATER), MASTERY_GRANDMASTER);
    hero.setSkillValue(SKILL_WATER, CombinedSkillValue(10, MASTERY_GRANDMASTER)); // Grandmaster Town Portal never rolls.
    hero.setSpellKnown(spell, true);
    hero.mana = 100;
}
