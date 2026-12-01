#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <string>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8PartyDeath.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Resources/LOD.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8PartyContinuation.h"
#include "Engine/Snapshots/MM8PartyRecord.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"

#include "GUI/GUIProgressBar.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIGame.h"

#include "Library/LodFormats/LodFormats.h"
#include "Library/Binary/BlobSerialization.h"
#include "Library/Snapshots/SnapshotSerialization.h"

#include "Utility/Exception.h"

static void createDeathHero(EngineController &game) {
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

static void enterDeathDungeon(EngineController &game) {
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

static void combatDefeat(EngineController &game) {
    const int before = pParty->uNumDeaths;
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

static void expectRevivedOccupied() {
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

static void deathStateFixture() {
    // Independent state signatures to distinguish native penalties from MM7 cleanup and elapsed-time regeneration.
    pParty->SetFood(17);
    pParty->uNumGoldInBank = 456;
    pParty->SetGold(123);
    pParty->pPartyBuffs[PARTY_BUFF_HEROISM].expireTime = pParty->playing_time + Duration::fromDays(30);
    for (Character &member : pParty->pCharacters) {
        member._achievedAwardsBits.reset(static_cast<AwardId>(43));
        member._achievedAwardsBits.reset(AWARD_DEATHS);
        member.pCharacterBuffs[CHARACTER_BUFF_BLESS].expireTime = pParty->playing_time + Duration::fromDays(30);
    }
}

GAME_TEST(MM8PartyDeath, SoloDefeatOnIslandUsesNativePlacementAndFullVitalsWithoutReload) {
    createDeathHero(game);
    ASSERT_EQ(pParty->mm8CarriedSpriteIndex, 0);
    deathStateFixture();
    pParty->_questBits.set(QBIT_ESCAPED_EMERALD_ISLE); // Deliberately unrelated legacy bit must not select MM7 Harmondale.
    pParty->_questBits.reset(static_cast<QuestBit>(93));
    auto maps = tapes.map();
    auto times = tapes.custom([] { return pParty->playing_time.ticks(); });
    auto deaths = tapes.deaths();
    test.startTaping();
    game.tick();
    combatDefeat(game);
    expectRevivedOccupied();
    EXPECT_EQ(deaths.frontBack(), tape(0, 1));
    EXPECT_EQ(maps, tape(pMapTable->GetMapInfo("out01.odm")));
    EXPECT_TRUE(std::ranges::any_of(times.adjacentDeltas(), [](int64_t delta) {
        return delta >= Duration::fromDays(7).ticks() && delta < (Duration::fromDays(7) + Duration::fromMinutes(1)).ticks();
    }));
    EXPECT_EQ(pParty->pos.xy(), Vec2f(3766, 7649));
    EXPECT_EQ(pParty->_viewYaw, 1248);
    EXPECT_EQ(pParty->_viewPitch, 0);
    ASSERT_TRUE(pMapDeltas.contains("out01.ddm"));
    const auto initial = pParty->pos.xy();
    game.pressKey(PlatformKey::KEY_UP);
    game.tick(3);
    game.releaseKey(PlatformKey::KEY_UP);
    EXPECT_NE(pParty->pos.xy(), initial);
}

GAME_TEST(MM8PartyDeath, DungeonDefeatParksBeforeWeekAndUsesRavenshoreQuest93) {
    createDeathHero(game);
    enterDeathDungeon(game);
    deathStateFixture();
    pParty->_questBits.set(static_cast<QuestBit>(93));
    // An already-dead native actor fixture tests retention separately from the actual party-defeat combat.
    Actor *dead = game.spawnMonster(pParty->pos + Vec3f(300, 0, 0), static_cast<MonsterId>(1), SPAWN_FRIENDLY | SPAWN_STATIONARY);
    const int deadId = dead->id;
    dead->aiState = Dead;
    dead->hp = 0;
    const Time earliest = pParty->playing_time;
    combatDefeat(game);
    expectRevivedOccupied();
    EXPECT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out02.odm"));
    EXPECT_EQ(pParty->pos.xy(), Vec2f(8315, -15562));
    EXPECT_EQ(pParty->_viewYaw, 0);
    const auto parked = pMapDeltas.find("d05.dlv");
    ASSERT_NE(parked, pMapDeltas.end());
    const Blob baseBlob = lod::decodeMaybeCompressed(pGames_LOD->read("d05.blv"));
    IndoorLocation_MM8 base;
    deserialize(baseBlob, &base);
    IndoorDelta_MM8 delta;
    deserialize(lod::decodeMaybeCompressed(parked->second), &delta, tags::context(static_cast<const IndoorLocation_MM7 &>(base)));
    EXPECT_GE(delta.lastVisitTime, earliest.ticks());
    EXPECT_LT(delta.lastVisitTime, (pParty->playing_time - Duration::fromDays(6)).ticks());
    ASSERT_LT(deadId, delta.actors.size());
    EXPECT_EQ(delta.actors[deadId].aiState, std::to_underlying(Dead));
    EXPECT_EQ(delta.actors[deadId].hp, 0);
}

GAME_TEST(MM8PartyDeath, NonadjacentFifthMemberRevivesButInactiveBodyAndNpcReceiptStayIntact) {
    createDeathHero(game);
    // Membership fixture only. Actual combat subsequently kills the occupied five through ordinary engine damage.
    game.runGameRoutine([] {
        pParty->pCharacters.setActiveRosterIds(std::array<size_t, 5>{49, 0, 7, 12, 28});
        pParty->setActiveCharacterIndex(4);
        for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
            GameUI_ReloadPlayerPortraits(slot, pParty->pCharacters[slot].uCurrentFace);
    });
    deathStateFixture();
    Character &inactive = pParty->pCharacters.rosterAt(2);
    inactive.health = 17;
    inactive.mana = 9;
    inactive.uSkillPoints = 37;
    inactive.conditions.set(CONDITION_DEAD, Time::fromTicks(123));
    inactive.pCharacterBuffs[CHARACTER_BUFF_BLESS].expireTime = pParty->playing_time + Duration::fromDays(30);
    const Time inactiveBuff = inactive.pCharacterBuffs[CHARACTER_BUFF_BLESS].expireTime;
    Character *first = &pParty->pCharacters[0];
    const auto before = pNPCStats->pNPCData[451].flags;
    pNPCStats->pNPCData[451].flags |= NPC_HIRED;
    combatDefeat(game);
    expectRevivedOccupied();
    const std::array<size_t, 5> expected = {49, 0, 7, 12, 28};
    ASSERT_EQ(pParty->pCharacters.size(), expected.size());
    for (size_t slot = 0; slot < expected.size(); ++slot)
        EXPECT_EQ(pParty->pCharacters.rosterIdAt(slot), expected[slot]);
    EXPECT_EQ(&pParty->pCharacters[0], first);
    EXPECT_EQ(inactive.health, 17);
    EXPECT_EQ(inactive.mana, 9);
    EXPECT_EQ(inactive.uSkillPoints, 37u);
    EXPECT_EQ(inactive.conditions.get(CONDITION_DEAD), Time::fromTicks(123));
    EXPECT_EQ(inactive.pCharacterBuffs[CHARACTER_BUFF_BLESS].expireTime, inactiveBuff);
    EXPECT_FALSE(inactive._achievedAwardsBits[static_cast<AwardId>(43)]);
    EXPECT_TRUE(pNPCStats->pNPCData[451].Hired());
    pNPCStats->pNPCData[451].flags = before;
}
