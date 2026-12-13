#include <string_view>

#include "Testing/Game/GameTest.h"
#include "MM8GrayFaceOwnerTestHelpers.h"

namespace owner = mm8_owner_test;

namespace {
void expectSavedArrival(std::string_view name, Time preDeath) {
    const auto saved = owner::staged(name);
    EXPECT_EQ(saved.header().mapName(), "out01.odm");
    EXPECT_EQ(saved.party().uNumDeaths, 1);
    EXPECT_EQ(saved.party().uNumGold, 0);
    EXPECT_EQ(saved.party().pCharacters[0].sResFireBonus, 77);
    ASSERT_TRUE(saved.mapDeltas().contains("d05.dlv"));
    owner::expectParkedCallback(saved.mapDeltas().at("d05.dlv"), true, preDeath, saved.party().playing_time);
}

Time beforeDeath() {
    const auto saved = owner::staged("save000.mm8.bak");
    EXPECT_EQ(saved.party().uNumDeaths, 0);
    EXPECT_EQ(saved.header().mapName(), "d05.blv");
    EXPECT_EQ(saved.party().pCharacters[0].sResFireBonus, 0);
    ASSERT_NE(saved.indoorDelta(), nullptr);
    EXPECT_EQ(saved.indoorDelta()->eventVariables.mapVars[74], 0);
    return saved.party().playing_time;
}
} // namespace

GAME_TEST(MM8DefeatLeaveProfile, DISABLED_WriteProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    ASSERT_TRUE(engine->config->gameplay.FixMM8DefeatLeaveEvent.value());
    ASSERT_FALSE(engine->config->debug.NoDamage.value());
    ASSERT_NO_FATAL_FAILURE(owner::create(game));
    ASSERT_NO_FATAL_FAILURE(enterDeathDungeon(game));
    pParty->_questBits.reset(static_cast<QuestBit>(93));
    pParty->pCharacters[0].sResFireBonus = 0;
    engine->_persistentVariables.mapVars[74] = 0; // Declared otherwise unrelated map byte for the callback witness.
    deathStateFixture();
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
    const auto original = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto autosave = Blob::copy(ufs->read("saves/autosave.mm8"));
    const Time preDeath = owner::staged("save000.mm8").party().playing_time;
    {
        owner::LocalProgram program(game, owner::leaveProgram(), true);
        ASSERT_NO_FATAL_FAILURE(combatDefeat(game));
    }
    expectRevivedOccupied();
    EXPECT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
    EXPECT_EQ(pParty->pCharacters[0].sResFireBonus, 77);
    ASSERT_TRUE(pMapDeltas.contains("d05.dlv"));
    owner::expectParkedCallback(pMapDeltas.at("d05.dlv"), true, preDeath, pParty->playing_time);
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, false));
    expectSavedArrival("save000.mm8", preDeath);
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), original.str());
    EXPECT_EQ(ufs->read("saves/autosave.mm8").str(), autosave.str()); // Neither death nor the callback writes a departure file.
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8DefeatLeaveProfile, DISABLED_ContinueProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto backup = Blob::copy(ufs->read("saves/save000.mm8.bak"));
    const Time preDeath = beforeDeath();
    expectSavedArrival("save000.mm8", preDeath);
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "save000.mm8"));
    EXPECT_EQ(pParty->uNumDeaths, 1);
    EXPECT_EQ(pParty->pCharacters[0].sResFireBonus, 77);
    ASSERT_TRUE(pMapDeltas.contains("d05.dlv"));
    owner::expectParkedCallback(pMapDeltas.at("d05.dlv"), true, preDeath, pParty->playing_time);
    // Actual original out01 event501 input revisits the parked dungeon. No callback fixture is reinstalled by the
    // reader: the changed map byte must come from the ordinary file, not another scripted reward on load.
    ASSERT_NO_FATAL_FAILURE(enterDeathDungeon(game));
    EXPECT_EQ(engine->_persistentVariables.mapVars[74], 1);
    EXPECT_EQ(pParty->uNumDeaths, 1);
    EXPECT_EQ(pParty->pCharacters[0].sResFireBonus, 77);
    ASSERT_NO_FATAL_FAILURE(owner::quicksave(game));
    const auto quick = owner::staged("quicksave0.mm8");
    ASSERT_NE(quick.indoorDelta(), nullptr);
    EXPECT_EQ(quick.indoorDelta()->eventVariables.mapVars[74], 1);
    EXPECT_EQ(quick.party().uNumDeaths, 1);
    // A legitimate revisit/current-map save now stamps its new visit. The untouched primary still owns the
    // pre-week departure timestamp; that old time must not be asserted on a freshly visited map.
    EXPECT_GT(quick.indoorDelta()->lastVisitTime, (preDeath + Duration::fromDays(6)).ticks());
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), backup.str());
}

GAME_TEST(MM8DefeatLeaveProfile, DISABLED_VerifyRetainedProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto backup = Blob::copy(ufs->read("saves/save000.mm8.bak"));
    const auto quickBytes = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    expectSavedArrival("save000.mm8", beforeDeath());
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "quicksave0.mm8"));
    EXPECT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("d05.blv"));
    EXPECT_EQ(engine->_persistentVariables.mapVars[74], 1);
    EXPECT_EQ(pParty->uNumDeaths, 1);
    EXPECT_EQ(pParty->uNumGold, 0);
    EXPECT_EQ(pParty->pCharacters[0].sResFireBonus, 77);
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "save000.mm8"));
    EXPECT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
    EXPECT_EQ(pParty->uNumDeaths, 1);
    EXPECT_EQ(pParty->pCharacters[0].sResFireBonus, 77);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), backup.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quickBytes.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}
