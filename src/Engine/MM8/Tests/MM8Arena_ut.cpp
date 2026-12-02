#include <array>
#include <bit>
#include <climits>
#include <cstdint>
#include <deque>
#include <memory>

#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8Arena.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Party.h"

#include "Utility/Exception.h"

UNIT_TEST(MM8Arena, PrizeAwardsOnlyCurrentOccupiedBodiesIncludingAdditionalIdentity) {
    for (int count = 1; count <= 5; ++count) {
        auto party = std::make_unique<Party>();
        party->pCharacters.configureForTitle(GameTitle::MM8);
        const Character extra;
        const std::array<MM8ForkCharacterBinding, 1> bindings = {{{"test:arena-extra", "test:definition", 1, 50}}};
        party->pCharacters = party->pCharacters.withMM8AdditionalCharacters(std::span(&extra, 1), bindings, std::array<uint8_t, 1>{0});
        const std::array<size_t, 5> indexes = {50, 49, 17, 2, 0};
        party->pCharacters.setActiveRosterIds(std::span(indexes).first(count));
        party->arenaState = ARENA_STATE_FIGHTING;
        party->arenaLevel = ARENA_LEVEL_LORD;
        party->uNumGold = 100;
        const auto claim = mm8::claimArenaReward(party.get(), ARENA_LEVEL_LORD, 500);
        EXPECT_EQ(claim.occupiedCount, count);
        EXPECT_EQ(party->arenaState, ARENA_STATE_WON);
        EXPECT_EQ(party->arenaLevel, ARENA_LEVEL_INVALID);
        EXPECT_EQ(party->uNumGold, 600);
        EXPECT_EQ(party->uNumArenaWins[ARENA_LEVEL_LORD], 1);
        for (size_t i = 0; i < party->pCharacters.rosterSize(); ++i)
            EXPECT_EQ(party->pCharacters.rosterAt(i)._achievedAwardsBits[static_cast<AwardId>(49)],
                party->pCharacters.activeIndexForRoster(i).has_value());
        EXPECT_EQ(party->pCharacters.mm8BindingForRoster(50).instanceId, bindings[0].instanceId);
        EXPECT_EQ(party->pCharacters.mm8BindingForRoster(50).definitionId, bindings[0].definitionId);
        EXPECT_FALSE(party->pCharacters.mm8FirstHirePaid(50)); // Fee settlement is independent of Arena membership.
        EXPECT_THROW((void) mm8::claimArenaReward(party.get(), ARENA_LEVEL_LORD, 500), Exception);
        EXPECT_EQ(party->uNumGold, 600);
    }
}

UNIT_TEST(MM8Arena, NativeClaimWrapsCarriedBitsAndVictoryByteWithoutDebugGold) {
    auto party = std::make_unique<Party>();
    party->pCharacters.configureForTitle(GameTitle::MM8);
    party->pCharacters.setActiveRosterIds(std::array<size_t, 1>{49});
    party->arenaState = ARENA_STATE_FIGHTING;
    party->arenaLevel = ARENA_LEVEL_PAGE;
    party->uNumGold = INT_MAX;
    party->uNumArenaWins[ARENA_LEVEL_PAGE] = 255;
    const auto claim = mm8::claimArenaReward(party.get(), ARENA_LEVEL_PAGE, 1);
    EXPECT_EQ(claim.reward.gold, uint32_t{INT_MAX} + 1);
    EXPECT_EQ(std::bit_cast<uint32_t>(party->uNumGold), uint32_t{INT_MAX} + 1);
    EXPECT_EQ(party->uNumArenaWins[ARENA_LEVEL_PAGE], 0);
    EXPECT_TRUE(party->pCharacters[0]._achievedAwardsBits[static_cast<AwardId>(46)]);
    EXPECT_FALSE(party->pCharacters.rosterAt(0)._achievedAwardsBits[static_cast<AwardId>(46)]);
    party->arenaState = ARENA_STATE_FIGHTING;
    party->arenaLevel = ARENA_LEVEL_SQUIRE;
    party->uNumGold = -1;
    mm8::claimArenaReward(party.get(), ARENA_LEVEL_SQUIRE, 2);
    EXPECT_EQ(party->uNumGold, 1);
}

UNIT_TEST(MM8Arena, CompletionUsesNativeActorStatesAndRetainedCharacterSources) {
    std::deque<Actor> actors(1);
    EXPECT_FALSE(mm8::arenaFightComplete(actors));
    for (AIState state : {Dead, Removed, Disabled}) {
        actors[0].aiState = state;
        EXPECT_TRUE(mm8::arenaFightComplete(actors));
    }
    actors[0].aiState = Standing;
    for (int retained : {0, 49, 50}) {
        // Summoners carry world-source roster IDs, not Pid::character's occupied-target/hireling domain.
        actors[0].summonerId = Pid(OBJECT_Character, retained);
        EXPECT_EQ(actors[0].summonerId.id(), retained);
        EXPECT_TRUE(mm8::arenaFightComplete(actors));
    }
    actors[0].summonerId = Pid::actor(0);
    EXPECT_FALSE(mm8::arenaFightComplete(actors));
    actors.clear();
    EXPECT_TRUE(mm8::arenaFightComplete(actors));
}
