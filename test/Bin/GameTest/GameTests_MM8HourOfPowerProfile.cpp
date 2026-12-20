#include "Testing/Game/GameTest.h"
#include "MM8HourOfPowerTestHelpers.h"
#include "Engine/MM8/MM8SessionProfile.h"

namespace mm8_metadata_profile {
void write(EngineController &game);
void continued(EngineController &game);
void retained(EngineController &game);
} // namespace mm8_metadata_profile

GAME_TEST(MM8HourOfPowerProfile, DISABLED_WriteProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    ASSERT_NO_FATAL_FAILURE(hour_of_power_test::exercise(game));
    ASSERT_NO_FATAL_FAILURE(mm8_metadata_profile::write(game));
    const auto expected = hour_of_power_test::live(*pParty);
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
    EXPECT_EQ(hour_of_power_test::saved("save000.mm8"), expected);
}

GAME_TEST(MM8HourOfPowerProfile, DISABLED_ContinueProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto bytes = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto expected = hour_of_power_test::saved("save000.mm8");
    engine->config->debug.NoDamage.setValue(true);
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "save000.mm8"));
    EXPECT_EQ(hour_of_power_test::live(*pParty), expected);
    ASSERT_NO_FATAL_FAILURE(mm8_metadata_profile::continued(game));
    hour_of_power_test::order({28, 49, 7});
    pParty->pCharacters.rosterAt(7).conditions.set(CONDITION_WEAK, pParty->GetPlayingTime());
    ASSERT_NO_FATAL_FAILURE(hour_of_power_test::cast(game, 0, 12, MASTERY_GRANDMASTER, true));
    const auto continued = hour_of_power_test::live(*pParty);
    EXPECT_EQ(continued.party[0], expected.party[0]);
    EXPECT_EQ(continued.party[1].overlayId, 29u);
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    for (int frame = 0; frame < 16 && !ufs->exists("saves/quicksave0.mm8"); ++frame)
        game.tick();
    ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
    EXPECT_EQ(hour_of_power_test::saved("quicksave0.mm8"), continued);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), bytes.str());
}

GAME_TEST(MM8HourOfPowerProfile, DISABLED_VerifyRetainedProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto quick = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    const auto expected = hour_of_power_test::saved("quicksave0.mm8");
    engine->config->debug.NoDamage.setValue(true);
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "quicksave0.mm8"));
    EXPECT_EQ(hour_of_power_test::live(*pParty), expected);
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(2), 7u);
    EXPECT_EQ(expected.party[0].power, 16u);
    EXPECT_EQ(expected.party[0].overlayId, 50u);
    EXPECT_EQ(expected.party[1].power, 17u);
    EXPECT_EQ(expected.party[1].overlayId, 29u);
    pParty->pCharacters.rosterAt(7).conditions.reset(CONDITION_WEAK);
    ASSERT_NO_FATAL_FAILURE(hour_of_power_test::cast(game, 2, 13, MASTERY_GRANDMASTER, false));
    EXPECT_EQ(pParty->pPartyBuffs[PARTY_BUFF_HASTE].power, 18u);
    EXPECT_EQ(pParty->pPartyBuffs[PARTY_BUFF_HASTE].overlayId, 8u);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quick.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
    ASSERT_NO_FATAL_FAILURE(mm8_metadata_profile::retained(game));
}
