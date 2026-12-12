#include <cstdint>
#include <memory>
#include <span>
#include <string_view>

#include "Testing/Game/GameTest.h"
#include "MM8MinotaurConsumerTestHelpers.h"

#include "Engine/MM8/MM8SessionCompatibility.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "Engine/Timer.h"

using MinotaurPath = mm8::EnhancedMinotaurPath;
using minotaur_consumer_test::create;
using minotaur_consumer_test::acquire;
using minotaur_consumer_test::cast;

namespace {
std::unique_ptr<MM8StagedSession> saved(std::string_view name) {
    return std::make_unique<MM8StagedSession>(ufs->read(fmt::format("saves/{}", name)), engine->_mm8SessionResources->view());
}
void expectLearnedState(const Character &actual, const Character &expected, bool resumed) {
    EXPECT_EQ(mm8::characterClassIdentity(actual), mm8::characterClassIdentity(expected));
    for (int skill = 0; skill < mm8::kSkillCount; ++skill)
        EXPECT_EQ(actual.getSkillValue(*mm8::engineSkill(skill)), expected.getSkillValue(*mm8::engineSkill(skill))) << skill;
    for (int native = 1; native <= 132; ++native)
        if (const auto spell = mm8::engineSpell(native))
            EXPECT_EQ(actual.knowsSpell(*spell), expected.knowsSpell(*spell)) << native;
    EXPECT_EQ(actual.mana, expected.mana);
    if (resumed) {
        // Ordinary load settles two native frames. Recovery may decrease, never refill or restart above the file.
        EXPECT_LE(actual.timeToRecovery, expected.timeToRecovery);
        EXPECT_GT(actual.timeToRecovery, 0_ticks);
    } else {
        EXPECT_EQ(actual.timeToRecovery, expected.timeToRecovery);
    }
}
void prepareLearnedSave(EngineController &game, MinotaurPath path, bool firstSave) {
    ASSERT_NO_FATAL_FAILURE(create(game, path));
    ASSERT_NO_FATAL_FAILURE(acquire(game, path));
    pParty->pCharacters[0].mana = 200; // Explicit reserve, not a rest/level acquisition claim.
    for (int native : {45, 58, 69, path == MinotaurPath::MINOTAUR_PATH_LIGHT ? 78 : 90})
        ASSERT_NO_FATAL_FAILURE(cast(game, *mm8::engineSpell(native)));
    const int paidMana = pParty->pCharacters[0].mana;
    const auto paidRecovery = pParty->pCharacters[0].timeToRecovery;
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, firstSave));
    const auto packet = saved("save000.mm8");
    EXPECT_EQ(mm8::characterClassIdentity(packet->party().pCharacters[0]), mm8::enhancedMinotaurClass(path, false));
    EXPECT_EQ(packet->party().pCharacters[0].mana, paidMana);
    EXPECT_GT(packet->party().pCharacters[0].timeToRecovery, 0_ticks);
    EXPECT_LE(packet->party().pCharacters[0].timeToRecovery, paidRecovery);
    expectLearnedState(pParty->pCharacters[0], packet->party().pCharacters[0], true);
}
} // namespace

GAME_TEST(MM8MinotaurConsumersProfile, DISABLED_WriteProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_TRUE(mm8::mods::enhancedMinotaurEnabled(GameTitle::MM8));
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    ASSERT_NO_FATAL_FAILURE(prepareLearnedSave(game, MinotaurPath::MINOTAUR_PATH_LIGHT, true));
}

GAME_TEST(MM8MinotaurConsumersProfile, DISABLED_ContinueProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_TRUE(mm8::mods::enhancedMinotaurEnabled(GameTitle::MM8));
    const auto lightBytes = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto light = saved("save000.mm8");
    engine->config->debug.NoDamage.setValue(true); // Explicit load/cast isolation, not combat acceptance.
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "save000.mm8"));
    EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters[0]), mm8::enhancedMinotaurClass(MinotaurPath::MINOTAUR_PATH_LIGHT, false));
    expectLearnedState(pParty->pCharacters[0], light->party().pCharacters[0], true);
    ASSERT_NO_FATAL_FAILURE(cast(game, SPELL_BODY_PROTECTION_FROM_BODY));
    ASSERT_NO_FATAL_FAILURE(cast(game, SPELL_LIGHT_LIGHT_BOLT));
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), lightBytes.str());
    // A second independently acquired path replaces the same ordinary slot. Its backup retains the exact Light file.
    ASSERT_NO_FATAL_FAILURE(prepareLearnedSave(game, MinotaurPath::MINOTAUR_PATH_DARK, false));
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), lightBytes.str());
}

GAME_TEST(MM8MinotaurConsumersProfile, DISABLED_VerifyRetainedProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_TRUE(mm8::mods::enhancedMinotaurEnabled(GameTitle::MM8));
    const auto primaryBytes = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto backupBytes = Blob::copy(ufs->read("saves/save000.mm8.bak"));
    const auto dark = saved("save000.mm8");
    const auto light = saved("save000.mm8.bak");
    engine->config->debug.NoDamage.setValue(true);
    EXPECT_EQ(mm8::characterClassIdentity(light->party().pCharacters[0]), mm8::enhancedMinotaurClass(MinotaurPath::MINOTAUR_PATH_LIGHT, false));
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "save000.mm8"));
    EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters[0]), mm8::enhancedMinotaurClass(MinotaurPath::MINOTAUR_PATH_DARK, false));
    expectLearnedState(pParty->pCharacters[0], dark->party().pCharacters[0], true);
    ASSERT_NO_FATAL_FAILURE(cast(game, SPELL_BODY_PROTECTION_FROM_BODY));
    ASSERT_NO_FATAL_FAILURE(cast(game, SPELL_DARK_TOXIC_CLOUD));
    const int paidMana = pParty->pCharacters[0].mana;
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    for (int frame = 0; frame < 16 && !ufs->exists("saves/quicksave0.mm8"); ++frame)
        game.tick();
    ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
    const auto quick = saved("quicksave0.mm8");
    EXPECT_EQ(quick->party().pCharacters[0].mana, paidMana);
    EXPECT_GT(quick->party().pCharacters[0].timeToRecovery, 0_ticks);
    for (int native = 1; native <= 99; ++native)
        EXPECT_EQ(quick->party().pCharacters[0].knowsSpell(*mm8::engineSpell(native)), dark->party().pCharacters[0].knowsSpell(*mm8::engineSpell(native)));
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primaryBytes.str());
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), backupBytes.str());
}

GAME_TEST(MM8MinotaurConsumersProfile, DISABLED_RefuseDisabledProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(mm8::mods::enhancedMinotaurEnabled(GameTitle::MM8));
    const auto &resources = engine->_mm8SessionResources->view();
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto backup = Blob::copy(ufs->read("saves/save000.mm8.bak"));
    const auto quick = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    const auto generation = mm8SessionBackingGeneration();
    const auto time = pParty->GetPlayingTime();
    const auto clock = gameTimer->time();
    const auto screen = current_screen_type;
    const auto roster = pParty->pCharacters.rosterSize();
    // Disabled built-in provider means all saved explicit form references are missing. No native-shadow fallback.
    for (std::string_view file : {"save000.mm8", "quicksave0.mm8"})
        EXPECT_THROW(mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), file, resources), mm8::SessionCompatibilityError);
    EXPECT_THROW((void)MM8StagedSession(backup, resources), mm8::SessionCompatibilityError);
    EXPECT_THROW(mm8::writeSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), "save000.mm8",
        std::span(reinterpret_cast<const uint8_t *>(primary.data()), primary.size()), resources), mm8::SessionCompatibilityError);
    EXPECT_EQ(mm8SessionBackingGeneration(), generation);
    EXPECT_EQ(pParty->GetPlayingTime(), time);
    EXPECT_EQ(gameTimer->time(), clock);
    EXPECT_EQ(current_screen_type, screen);
    EXPECT_EQ(pParty->pCharacters.rosterSize(), roster);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), backup.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quick.str());
}
