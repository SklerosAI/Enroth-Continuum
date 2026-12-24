#pragma once

#include <optional>
#include <utility>

#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "Engine/MM8/MM8EnhancedMinotaur.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/MM8/MM8CharacterClass.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Mods/PrivateMods.h"

namespace enhanced_minotaur_test {

inline void begin(EngineController &game, std::optional<mm8::EnhancedMinotaurPath> path) {
    game.goToMainMenu();
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (int face = 0; face < 30 && pParty->pCharacters[0].classType != CLASS_MM8_MINOTAUR; ++face) {
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    ASSERT_EQ(pParty->pCharacters[0].classType, CLASS_MM8_MINOTAUR);
    if (!path)
        return;
    const auto wanted = mm8::enhancedMinotaurClass(*path, false);
    const size_t choices = engine->_mm8SessionResources->view().classForms->playerCreationForms().size() + mm8::kClassCount + 1;
    // Select an explicit registered choice even when the face-linked default already has the requested path.
    game.pressGuiButton("PartyCreation_ClassNext");
    game.tick();
    for (size_t i = 0; i < choices && mm8::characterClassIdentity(pParty->pCharacters[0]) != wanted; ++i) {
        game.pressGuiButton("PartyCreation_ClassNext");
        game.tick();
    }
    ASSERT_EQ(mm8::characterClassIdentity(pParty->pCharacters[0]), wanted);
}

inline void finish(EngineController &game) {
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
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

} // namespace enhanced_minotaur_test
