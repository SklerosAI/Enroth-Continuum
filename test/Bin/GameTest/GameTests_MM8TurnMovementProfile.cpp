#include "Testing/Game/GameTest.h"
#include "MM8RecoveryTestHelpers.h"
#include "Engine/Snapshots/MM8SaveEnvelope.h"
#include "Engine/Snapshots/MM8SessionClock.h"
#include "Utility/ScopeGuard.h"

namespace recovery = mm8_recovery_test;

namespace {
void expectFile(std::string_view name, int mana, bool torch) {
    const auto saved = recovery::staged(name);
    MM8SessionClock clock;
    deserialize(saved.originalPacket().read("clock.bin"), &clock);
    EXPECT_EQ(clock.ready, 1u);
    EXPECT_EQ(clock.paused, 1u);
    EXPECT_EQ(clock.turnBased, 0u); // Existing port-rebase policy, never a serialized native turn-queue claim.
    EXPECT_EQ(saved.party().pCharacters[0].mana, mana);
    const auto &buff = saved.party().pPartyBuffs[PARTY_BUFF_TORCHLIGHT];
    EXPECT_EQ(buff.Active(), torch);
    if (torch) {
        EXPECT_EQ(buff.power, 2);
        EXPECT_EQ(buff.skillMastery, MASTERY_NOVICE);
    }
}
} // namespace

GAME_TEST(MM8TurnMovementProfile, DISABLED_WriteProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    ASSERT_NO_FATAL_FAILURE(recovery::create(game));
    ASSERT_NO_FATAL_FAILURE(recovery::spellFixture());
    ASSERT_NO_FATAL_FAILURE(recovery::enterMovement(game));
    const int mana = pParty->pCharacters[0].mana;
    game.pressGuiButton("Game_CastSpell");
    game.tick();
    EXPECT_EQ(current_screen_type, SCREEN_GAME); // Ordinary movement-phase book refusal remains intact.
    EXPECT_EQ(pTurnEngine->turn_stage, TE_MOVEMENT);
    EXPECT_EQ(pParty->pCharacters[0].mana, mana);
    EXPECT_FALSE(pParty->pPartyBuffs[PARTY_BUFF_TORCHLIGHT].Active());
    // Saving a live movement queue is deliberately unsupported. Return uses the ordinary turn toggle to reach
    // the settled save boundary. The bug concerns loading during movement, not serializing unfinished turn state.
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick(2);
    recovery::expectRealtime();
    ASSERT_FALSE(pParty->bTurnBasedModeOn);
    ASSERT_EQ(pTurnEngine->turn_stage, TE_NONE);
    ASSERT_TRUE(pTurnEngine->pQueue.empty());
    EXPECT_EQ(pParty->pCharacters[0].mana, mana);
    EXPECT_FALSE(pParty->pPartyBuffs[PARTY_BUFF_TORCHLIGHT].Active());
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    expectFile("save000.mm8", 100, false);
    ASSERT_NO_FATAL_FAILURE(recovery::enterMovement(game));
    ASSERT_TRUE(pParty->bTurnBasedModeOn);
    ASSERT_EQ(pTurnEngine->turn_stage, TE_MOVEMENT);
    ASSERT_FALSE(pTurnEngine->pQueue.empty());
    // Same-process ordinary load must retire this actual old movement queue as well as restore the settled file.
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "save000.mm8"));
    recovery::expectRealtime();
    ASSERT_NO_FATAL_FAILURE(recovery::torch(game));
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8")); // The live control cast intentionally is not published to a file.
}

GAME_TEST(MM8TurnMovementProfile, DISABLED_ContinueProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    expectFile("save000.mm8", 100, false);
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "save000.mm8"));
    recovery::expectRealtime();
    EXPECT_EQ(pParty->pCharacters[0].mana, 100);
    EXPECT_FALSE(pParty->pPartyBuffs[PARTY_BUFF_TORCHLIGHT].Active());
    ASSERT_NO_FATAL_FAILURE(recovery::torch(game));
    ASSERT_NO_FATAL_FAILURE(recovery::quicksave(game));
    expectFile("quicksave0.mm8", 99, true);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}

GAME_TEST(MM8TurnMovementProfile, DISABLED_VerifyRetainedProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto quick = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    expectFile("save000.mm8", 100, false);
    expectFile("quicksave0.mm8", 99, true);
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "quicksave0.mm8"));
    recovery::expectRealtime();
    EXPECT_EQ(pParty->pCharacters[0].mana, 99);
    EXPECT_TRUE(pParty->pPartyBuffs[PARTY_BUFF_TORCHLIGHT].Active());
    ASSERT_NO_FATAL_FAILURE(recovery::torch(game)); // Legitimate second cast after real recovery, not a replay on load.
    EXPECT_EQ(pParty->pCharacters[0].mana, 98);
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "save000.mm8"));
    recovery::expectRealtime();
    EXPECT_EQ(pParty->pCharacters[0].mana, 100);
    EXPECT_FALSE(pParty->pPartyBuffs[PARTY_BUFF_TORCHLIGHT].Active());
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quick.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}
