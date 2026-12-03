#pragma once

#include <cmath>
#include <numbers>

#include "Testing/Extensions/ThrowingAssertions.h"

#include "Engine/Components/Control/EngineController.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Snapshots/MM8PartyContinuation.h"
#include "Engine/Snapshots/MM8PartyRecord.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIProgressBar.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIGame.h"

inline void createDeathHero(EngineController &game) {
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick();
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
    game.tick(12);
    if (current_screen_type == SCREEN_NPC_DIALOGUE) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick(2);
    }
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

inline void enterDeathDungeon(EngineController &game) {
    // Original temple entrance, approached through actual face/Space input rather than running its EVT directly.
    for (const BLVFace &face : pOutdoor->faces) {
        if (face.eventId != 501 || face.facePlane.normal.xy().length() < 0.5f)
            continue;
        const Vec3f center = face.boundingBox.center();
        const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        const Vec3f stand(center.x + normal.x * 150, center.y + normal.y * 150, face.boundingBox.z1 + 1);
        const int yaw = std::lround(std::atan2(-normal.y, -normal.x) * 180 / std::numbers::pi);
        game.teleportTo(engine->_currentLoadedMapId, stand, yaw);
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        game.tick();
        if (current_screen_type == SCREEN_INPUT_BLV || current_screen_type == SCREEN_CHANGE_LOCATION) {
            game.pressGuiButton("Transition_Yes");
            game.tick();
        }
        game.skipLoadingScreen();
        game.tick(12);
        if (current_screen_type == SCREEN_NPC_DIALOGUE) {
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
            game.tick(2);
        }
        ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("d05.blv"));
        return;
    }
    FAIL() << "No original temple door accepted ordinary input";
}

inline void spawnDeathKillers(EngineController &game) {
    // Explicit combat fixture: real native monster bodies with strong physical melee attacks. The engine's actual
    // damage/condition/CanAct path decides defeat. No health/condition or GAME_STATE_PARTY_DIED injection occurs here.
    for (Vec3f offset : {Vec3f(150, 0, 0), Vec3f(-150, 0, 0), Vec3f(0, 150, 0), Vec3f(0, -150, 0)}) {
        Actor *killer = game.spawnMonster(pParty->pos + offset, static_cast<MonsterId>(1), SPAWN_STATIONARY);
        killer->monsterInfo.aiType = MONSTER_AI_NORMAL;
        killer->monsterInfo.level = 255;
        killer->monsterInfo.attack1Type = DAMAGE_PHYSICAL;
        killer->monsterInfo.attack1DamageDiceRolls = 100;
        killer->monsterInfo.attack1DamageDiceSides = 255;
        killer->monsterInfo.attack1DamageBonus = 255;
        killer->monsterInfo.attack1MissileType = MONSTER_PROJECTILE_NONE;
        killer->monsterInfo.attack2Chance = 0;
        killer->monsterInfo.specialAttackType = SPECIAL_ATTACK_NONE;
        killer->monsterInfo.spell1UseChance = 0;
        killer->monsterInfo.spell2UseChance = 0;
        killer->monsterInfo.recoveryTime = 16_ticks;
    }
}

inline void combatDefeat(EngineController &game) {
    const int before = pParty->uNumDeaths;
    spawnDeathKillers(game);
    for (int frame = 0; frame < 1800; ++frame) {
        if (current_screen_type == SCREEN_NPC_DIALOGUE) {
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
            game.tick();
        }
        if (pParty->uNumDeaths == before + 1 && uGameState == GAME_STATE_PLAYING && current_screen_type == SCREEN_GAME &&
            !pGameLoadingUI_ProgressBar->IsActive() && !(engineFlags & ENGINE_SKIP_NEXT_USER_INPUT))
            return;
        game.tick();
    }
    FAIL() << "Actual MM8 combat did not complete one defeat/respawn";
}

inline void expectRevivedOccupied() {
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_EQ(pParty->GetGold(), 0);
    EXPECT_EQ(pParty->GetFood(), 17);
    EXPECT_EQ(pParty->uNumGoldInBank, 456);
    EXPECT_EQ(pParty->mm8CarriedSpriteIndex, -1);
    EXPECT_EQ(pParty->activeCharacterIndex(), 0);
    for (const Character &member : pParty->pCharacters) {
        EXPECT_EQ(member.health, member.GetMaxHealth());
        EXPECT_EQ(member.mana, member.GetMaxMana());
        EXPECT_EQ(member.GetMajorConditionIdx(), CONDITION_GOOD);
        EXPECT_TRUE(member._achievedAwardsBits[static_cast<AwardId>(43)]);
        EXPECT_FALSE(member._achievedAwardsBits[AWARD_DEATHS]); // MM7 award85 must not leak into the MM8 owner.
        EXPECT_FALSE(member.pCharacterBuffs[CHARACTER_BUFF_BLESS].Active());
    }
    EXPECT_FALSE(pParty->pPartyBuffs[PARTY_BUFF_HEROISM].Active());
    const auto packet = retainMM8SessionPacket(*pParty);
    MM8PartyRecord backing = packet ? MM8PartyRecord(packet->read("party.bin")) : retainMM8NewSessionBacking(*pParty);
    captureMM8PartyContinuation(*pParty, backing, &backing);
    EXPECT_EQ(readMM8PartyContinuation(backing).carriedSpriteIndex, -1); // Post-death native recapture owns the known write.
}

inline void deathStateFixture() {
    // Independent state signatures to distinguish native penalties from MM7 cleanup and elapsed-time regeneration.
    pParty->SetFood(17);
    pParty->uNumGoldInBank = 456;
    pParty->SetGold(123);
    ASSERT_TRUE(pParty->pPartyBuffs[PARTY_BUFF_HEROISM].Apply(pParty->playing_time + Duration::fromDays(30), MASTERY_MASTER, 8, 0, 0));
    for (Character &member : pParty->pCharacters) {
        member._achievedAwardsBits.reset(static_cast<AwardId>(43));
        member._achievedAwardsBits.reset(AWARD_DEATHS);
        ASSERT_TRUE(member.pCharacterBuffs[CHARACTER_BUFF_BLESS].Apply(pParty->playing_time + Duration::fromDays(30), MASTERY_MASTER, 7, 0, 0));
    }
}
