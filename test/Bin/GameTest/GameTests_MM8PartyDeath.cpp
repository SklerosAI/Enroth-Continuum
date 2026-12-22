#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <string>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ArrivalTestHelpers.h"
#include "MM8PartyDeathTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"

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

GAME_TEST(MM8PartyDeath, SoloDefeatOnIslandUsesNativePlacementAndFullVitalsWithoutReload) {
    createDeathHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game)); // Explicit component clock prerequisite.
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
    settleOnArrivalFloor(game);
    expectOnFloor(0, -1, 544);
    ASSERT_TRUE(pMapDeltas.contains("out01.ddm"));
    const auto initial = pParty->pos.xy();
    game.pressKey(PlatformKey::KEY_UP);
    game.tick(3);
    game.releaseKey(PlatformKey::KEY_UP);
    EXPECT_NE(pParty->pos.xy(), initial);
}

GAME_TEST(MM8PartyDeath, DungeonDefeatParksBeforeWeekAndUsesRavenshoreQuest93) {
    createDeathHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game)); // Explicit component clock prerequisite.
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
    EXPECT_EQ(pParty->_viewPitch, 0);
    settleOnArrivalFloor(game);
    expectOnFloor(0, 4602, 264); // A model floor 13 units under the authored point.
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
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game)); // Explicit component clock prerequisite.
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
