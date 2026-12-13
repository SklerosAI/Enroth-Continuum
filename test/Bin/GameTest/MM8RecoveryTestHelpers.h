#pragma once

#include <algorithm>
#include <string_view>

#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "Application/GameConfig.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Timer.h"
#include "Engine/TurnEngine/TurnEngine.h"
#include "Engine/Tables/ItemTable.h"
#include "GUI/UI/UICharacter.h"
#include "GUI/UI/UIInventory.h"
#include "GUI/UI/ItemGrid.h"
#include "Utility/Memory/Blob.h"

namespace mm8_recovery_test {

inline void create(EngineController &game) {
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (int face = 0; face < 30 && pParty->pCharacters[0].classType != CLASS_MM8_DARK_ELF; ++face) {
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    ASSERT_EQ(pParty->pCharacters[0].classType, CLASS_MM8_DARK_ELF);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_R);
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

inline void equip(EngineController &game, ItemId id) {
    auto &hero = pParty->pCharacters[0];
    const auto entry = hero.inventory.find(id);
    ASSERT_TRUE(entry);
    ASSERT_EQ(entry.zone(), INVENTORY_ZONE_GRID);
    game.goToInventory(0);
    const Pointi cell = characterInventoryGridOrigin(GameTitle::MM8) + entry.geometry().topLeft() * 32 + Pointi(16, 16);
    game.pressAndReleaseButton(BUTTON_LEFT, cell);
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, id);
    game.pressAndReleaseButton(BUTTON_LEFT, {540, 180});
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_EQ(hero.inventory.find(id).zone(), INVENTORY_ZONE_EQUIPMENT);
    game.goToGame();
}

inline void waitReady(EngineController &game) {
    game.goToGame();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_FALSE(gameTimer->isPaused());
    ASSERT_FALSE(pParty->bTurnBasedModeOn);
    for (int frame = 0; frame < 1200 && pParty->pCharacters[0].timeToRecovery > 0_ticks; ++frame)
        game.tick();
    ASSERT_EQ(pParty->pCharacters[0].timeToRecovery, 0_ticks);
}

inline void spellFixture() {
    // Legal learned native spell/skill and resources are declared, not earned trainer/book acquisitions.
    Character &hero = pParty->pCharacters[0];
    ASSERT_GE(hero.maxSkillMastery(SKILL_FIRE), MASTERY_NOVICE);
    hero.setSkillValue(SKILL_FIRE, CombinedSkillValue(4, MASTERY_NOVICE));
    hero.setSpellKnown(SPELL_FIRE_TORCH_LIGHT);
    hero.mana = 100;
    hero.timeToRecovery = 0_ticks;
    pParty->pPartyBuffs[PARTY_BUFF_TORCHLIGHT].Reset();
    // No AI competes for the native occupied turn queue. No turn phase or turn-engine state is injected.
    for (Actor &actor : pActors)
        actor.aiState = Disabled;
}

inline void enterMovement(EngineController &game) {
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    ASSERT_TRUE(pParty->bTurnBasedModeOn);
    for (int i = 0; i < 200 && pTurnEngine->turn_stage != TE_MOVEMENT; ++i) {
        if (pTurnEngine->turn_stage == TE_ATTACK && pParty->hasActiveCharacter() && !pParty->activeCharacter().timeToRecovery)
            game.pressAndReleaseKey(PlatformKey::KEY_B);
        game.tick();
    }
    ASSERT_EQ(pTurnEngine->turn_stage, TE_MOVEMENT);
}

inline void expectRealtime() {
    EXPECT_FALSE(pParty->bTurnBasedModeOn);
    EXPECT_EQ(pTurnEngine->turn_stage, TE_NONE);
    EXPECT_TRUE(pTurnEngine->pQueue.empty());
    EXPECT_FALSE(gameTimer->isTurnBased());
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
}

inline void torch(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(waitReady(game));
    const int before = pParty->pCharacters[0].mana;
    const Time earliest = pParty->playing_time;
    game.castSpell(0, SPELL_FIRE_TORCH_LIGHT); // Ordinary learned book/page/icon/confirmation.
    game.tick(2);
    EXPECT_EQ(pParty->pCharacters[0].mana, before - 1);
    EXPECT_GT(pParty->pCharacters[0].timeToRecovery, 0_ticks);
    const auto &buff = pParty->pPartyBuffs[PARTY_BUFF_TORCHLIGHT];
    EXPECT_TRUE(buff.Active());
    EXPECT_EQ(buff.power, 2);
    EXPECT_EQ(buff.skillMastery, MASTERY_NOVICE);
    EXPECT_GE(buff.expireTime, earliest + Duration::fromHours(4));
    EXPECT_LE(buff.expireTime, pParty->playing_time + Duration::fromHours(4));
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
}

inline MM8StagedSession staged(std::string_view name) {
    return MM8StagedSession(ufs->read(fmt::format("saves/{}", name)), engine->_mm8SessionResources->view());
}

inline void quicksave(EngineController &game) {
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    for (int i = 0; i < 32 && !ufs->exists("saves/quicksave0.mm8"); ++i)
        game.tick();
    ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
}

} // namespace mm8_recovery_test
