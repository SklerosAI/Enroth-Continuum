#include <array>
#include <string>

#include "Testing/Game/GameTest.h"
#include "MM8GrayFaceOwnerTestHelpers.h"
#include "Utility/ScopeGuard.h"

namespace owner = mm8_owner_test;

namespace {
void expectRawWords(const MM8StagedSession &session, bool cleared) {
    // Inspect the original ordinary-file party.bin bytes as well as the detached semantic owner. The physical
    // resistance index4 remains untouched; Magic5, Spirit6, Mind7 and Body8 must not inherit MM7 ordering.
    const MM8PartyRecord native(session.originalPacket().read("party.bin"));
    const auto words = readMM8CharacterResistances(native.character(0));
    const std::array<uint16_t, 11> expected = cleared ? std::array<uint16_t, 11>{} :
        std::array<uint16_t, 11>{240, 241, 242, 243, 0, 65535, 244, 245, 246, 65535, 65535};
    EXPECT_EQ(words.bonus, expected);
    owner::expectBonusWords(session.party().pCharacters.rosterAt(0), cleared);
    owner::expectRecipient(session.party(), 4);
}

void expectFile(std::string_view file, bool cleared) {
    const auto session = owner::staged(file);
    expectRawWords(session, cleared);
    EXPECT_EQ(session.header().mapName(), "out01.odm");
}
} // namespace

GAME_TEST(MM8EventOwnerProfile, DISABLED_WriteProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    engine->config->debug.NoActors.setValue(false); // All ordinary loads and durable boundaries require a complete world.
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    ASSERT_TRUE(engine->config->gameplay.FixMM8TemporaryResistance.value());
    ASSERT_TRUE(engine->config->gameplay.FixInactivePartyEvents.value());
    ASSERT_NO_FATAL_FAILURE(owner::create(game));
    ASSERT_NO_FATAL_FAILURE(owner::quiesceOriginalActors(game));
    owner::clearBaseResistanceFixture(pParty->pCharacters[0]);
    ASSERT_NO_FATAL_FAILURE(owner::applyBonusInput(game));
    ASSERT_NO_FATAL_FAILURE(owner::prepareRecipientFixture(game, true));
    ASSERT_NO_FATAL_FAILURE(owner::recipientInput(game));
    owner::expectRecipient(*pParty, 4);
    owner::expectBonusWords(pParty->pCharacters[0]);
    ASSERT_FALSE(engine->config->debug.NoActors.value());
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
    expectFile("save000.mm8", false);
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8EventOwnerProfile, DISABLED_ContinueProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    engine->config->debug.NoActors.setValue(false); // All ordinary loads and durable boundaries require a complete world.
    ASSERT_TRUE(engine->config->gameplay.FixMM8TemporaryResistance.value());
    ASSERT_TRUE(engine->config->gameplay.FixInactivePartyEvents.value());
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto oldFix = engine->config->gameplay.FixMM8TemporaryResistance.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8TemporaryResistance.setValue(oldFix));
    expectFile("save000.mm8", false);
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "save000.mm8"));
    owner::expectBonusWords(pParty->pCharacters[0]);
    owner::expectRecipient(*pParty, 4);
    ASSERT_NO_FATAL_FAILURE(owner::quiesceOriginalActors(game));
    // Restore the declared no-selection input predicate. Native load may select the first CanAct body; this
    // transient choice is not the persisted receipt being tested. No stats, bonuses or conditions are changed.
    game.runGameRoutine([] {
        for (const Character &member : pParty->pCharacters)
            ASSERT_GT(member.timeToRecovery, 0_ticks);
        pParty->setActiveCharacterIndex(-1);
    });
    ASSERT_NO_FATAL_FAILURE(owner::recipientInput(game)); // A fresh interpreter must stop on the original fifth body's receipt.
    owner::expectRecipient(*pParty, 4);
    engine->config->gameplay.FixMM8TemporaryResistance.setValue(false);
    EXPECT_EQ(pParty->pCharacters[0].GetActualResistance(ATTRIBUTE_RESIST_FIRE), 0);
    owner::expectBonusWords(pParty->pCharacters[0]); // Turning the fix off changes a getter, never the saved words.
    engine->config->gameplay.FixMM8TemporaryResistance.setValue(true);
    EXPECT_EQ(pParty->pCharacters[0].GetActualResistance(ATTRIBUTE_RESIST_FIRE), 240);
    ASSERT_NO_FATAL_FAILURE(owner::rest(game)); // Real ordinary Rest/Heal clears the temporary native owner.
    owner::expectBonusWords(pParty->pCharacters[0], true);
    owner::expectRecipient(*pParty, 4); // Permanent event rewards survive the same rest transaction.
    ASSERT_NO_FATAL_FAILURE(owner::quicksave(game));
    expectFile("quicksave0.mm8", true);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}

GAME_TEST(MM8EventOwnerProfile, DISABLED_VerifyRetainedProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    engine->config->debug.NoActors.setValue(false); // All ordinary loads and durable boundaries require a complete world.
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto quick = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    expectFile("save000.mm8", false);
    expectFile("quicksave0.mm8", true);
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "save000.mm8"));
    owner::expectBonusWords(pParty->pCharacters[0]);
    owner::expectRecipient(*pParty, 4);
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "quicksave0.mm8"));
    owner::expectBonusWords(pParty->pCharacters[0], true);
    owner::expectRecipient(*pParty, 4);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quick.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}
