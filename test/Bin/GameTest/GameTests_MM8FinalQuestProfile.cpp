#include <array>

#include "Testing/Game/GameTest.h"
#include "MM8FinalQuestTestHelpers.h"
#include "Engine/Snapshots/MM8NpcState.h"
#include "Engine/Snapshots/MM8SessionHeader.h"

namespace fq = final_quest_test;

namespace {
void expectPacket(const MM8StagedSession &saved, bool dyson) {
    const auto &party = saved.party();
    EXPECT_TRUE(party._questBits[static_cast<QuestBit>(40)]);
    EXPECT_TRUE(party._questBits[static_cast<QuestBit>(430)]);
    EXPECT_FALSE(party._questBits[static_cast<QuestBit>(39)]);
    EXPECT_EQ(party._questBits[static_cast<QuestBit>(434)], dyson);
    EXPECT_EQ(party.pCharacters.activeIndexForRoster(34).has_value(), dyson);
    ASSERT_GT(saved.npcs().records.size(), 55u);
    EXPECT_EQ(saved.npcs().records[55].house, static_cast<HouseId>(0));
    EXPECT_EQ(saved.npcs().records[55].dialogue_2_evt_id, 38u);
    EXPECT_EQ(static_cast<bool>(saved.npcs().records[11].flags & NPC_HIRED), dyson);
    EXPECT_TRUE(party.pCharacters.rosterAt(49).knowsSpell(SPELL_FIRE_FIRE_BOLT));
    EXPECT_EQ(party.pCharacters.rosterAt(49).getSkillValue(SKILL_FIRE), CombinedSkillValue(1, MASTERY_NOVICE));
    EXPECT_EQ(mm8::characterClassIdentity(party.pCharacters.rosterAt(0)), (mm8::ClassFormIdentity{11, std::nullopt}));
    EXPECT_EQ(mm8::characterClassIdentity(party.pCharacters.rosterAt(7)), mm8::dragoonClass(false));
    EXPECT_EQ(mm8::characterClassIdentity(party.pCharacters.rosterAt(11)),
              mm8::enhancedMinotaurClass(mm8::EnhancedMinotaurPath::MINOTAUR_PATH_LIGHT, false));
}
void assertBuiltinSourcesUnchanged(const MM8StagedSession &saved) {
    for (size_t roster : {size_t(7), size_t(11)})
        EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters.rosterAt(roster)),
                  mm8::characterClassIdentity(saved.party().pCharacters.rosterAt(roster)));
}
} // namespace

GAME_TEST(MM8FinalQuestProfile, DISABLED_WriteProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    // Native-policy file models an existing original-profile save, including optional builtin class definitions.
    ASSERT_NO_FATAL_FAILURE(fq::begin(game, false));
    ASSERT_NO_FATAL_FAILURE(fq::subjects());
    for (int slot = 0; slot < 5; ++slot)
        ASSERT_NO_FATAL_FAILURE(fq::aim(game, fq::order[slot], slot));
    ASSERT_NO_FATAL_FAILURE(fq::builtinHonorarySubjects());
    ASSERT_TRUE(pParty->pCharacters.rosterAt(7).mm8ClassForm);
    ASSERT_TRUE(pParty->pCharacters.rosterAt(11).mm8ClassForm);
    ASSERT_NO_FATAL_FAILURE(fq::rescue(game, false));
    ASSERT_NO_FATAL_FAILURE(fq::initialReward(game, false));
    ASSERT_NO_FATAL_FAILURE(fq::repeatCauri(game));
    game.goToGame();
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
    const auto saved = fortune_test::saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(expectPacket(*saved, false));
    EXPECT_EQ(ore_test::ownedItems(saved->party()), ore_test::ownedItems(*pParty));
}

GAME_TEST(MM8FinalQuestProfile, DISABLED_ContinueProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_NO_FATAL_FAILURE(fq::policies(game)); // Original-policy bytes read under the new canonical GF provider.
    const auto saved = fortune_test::saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(expectPacket(*saved, false));
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "save000.mm8", *saved));
    ASSERT_NO_FATAL_FAILURE(assertBuiltinSourcesUnchanged(*saved));
    ASSERT_NO_FATAL_FAILURE(fq::repeatCauri(game));
    pack_test::setOrder(fq::reordered, 0);
    ASSERT_NO_FATAL_FAILURE(fq::aim(game, 49, 1));
    game.goToGame();
    constexpr std::array<size_t, 4> vacancy = {0, 7, 11, 28};
    pack_test::setOrder(vacancy, 0); // Declared formation/vacancy; no recruitment/dismissal claim for these rows.
    fq::dysonPrerequisites(true);
    ASSERT_NO_FATAL_FAILURE(fq::dysonOffer(game, true));
    ASSERT_NO_FATAL_FAILURE(fq::joinDyson(game));
    game.goToGame();
    const auto owned = ore_test::ownedItems(*pParty);
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, false));
    const auto next = fortune_test::saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(expectPacket(*next, true));
    EXPECT_EQ(ore_test::ownedItems(next->party()), owned);
}

GAME_TEST(MM8FinalQuestProfile, DISABLED_VerifyRetainedProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_NO_FATAL_FAILURE(fq::policies(game, false, false)); // Safe read of fixed-policy bytes under original rules.
    const auto saved = fortune_test::saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(expectPacket(*saved, true));
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "save000.mm8", *saved));
    ASSERT_NO_FATAL_FAILURE(assertBuiltinSourcesUnchanged(*saved));
    const auto owned = ore_test::ownedItems(*pParty);
    const auto xp = quest_repairs_test::experience(*pParty);
    ASSERT_NO_FATAL_FAILURE(fq::dysonDoor(game, false));
    ASSERT_NO_FATAL_FAILURE(fq::repeatCauri(game));
    EXPECT_EQ(quest_repairs_test::experience(*pParty), xp);
    EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
    pack_test::setOrder(fq::reordered, 0);
    ASSERT_NO_FATAL_FAILURE(fq::aim(game, 49, 1));
}
