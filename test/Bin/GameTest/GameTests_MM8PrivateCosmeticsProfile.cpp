#include <algorithm>
#include <array>
#include <memory>
#include <string_view>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8PrivateModsTestHelpers.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/Snapshots/MM8SessionSchema.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "Engine/Snapshots/MM8SaveEnvelope.h"

namespace {
std::unique_ptr<MM8StagedSession> savedPrivateCosmeticSession() {
    auto candidate = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), "save000.mm8", engine->_mm8SessionResources->view());
    if (!candidate || candidate->fromBackup)
        throw Exception("Optional cosmetic continuation requires its primary ordinary save");
    return std::move(candidate->session);
}
void expectNoAppearanceRequirement(const MM8StagedSession &session) {
    EXPECT_FALSE(readMM8SessionOwnerFeatures(session.originalPacket()).requiresAppearances);
    EXPECT_FALSE(std::ranges::any_of(session.originalPacket().entries(), [](const auto &entry) { return entry.name == "ec8looks.bin"; }));
}
} // namespace

GAME_TEST(MM8PrivateCosmeticsProfile, DISABLED_WriteProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_TRUE(mm8::mods::privatePortraitsEnabled(GameTitle::MM8));
    private_mm8_test::Files files;
    ASSERT_NO_FATAL_FAILURE(private_mm8_test::create(game));
    files.install(*pParty);
    pack_test::setOrder(std::array<size_t, 5>{4, 3, 2, 1, 0}, 0);
    ASSERT_NO_FATAL_FAILURE(private_mm8_test::expectRetained(*pParty));
    gameTimer->setPaused(false);
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
    const auto saved = savedPrivateCosmeticSession();
    ASSERT_NO_FATAL_FAILURE(expectNoAppearanceRequirement(*saved));
    EXPECT_EQ(saved->party().pCharacters.rosterIdAt(0), 4);
}

GAME_TEST(MM8PrivateCosmeticsProfile, DISABLED_ContinueProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_TRUE(mm8::mods::privatePortraitsEnabled(GameTitle::MM8));
    const auto saved = savedPrivateCosmeticSession();
    ASSERT_NO_FATAL_FAILURE(expectNoAppearanceRequirement(*saved));
    private_mm8_test::Files files;
    files.install(saved->party()); // Fresh process supplies the same optional art by retained ID, never saved slot.
    const uint64_t generation = mm8SessionBackingGeneration();
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "save000.mm8"));
    EXPECT_NE(mm8SessionBackingGeneration(), generation);
    ASSERT_NO_FATAL_FAILURE(private_mm8_test::expectRetained(*pParty));
    pack_test::setOrder(std::array<size_t, 4>{1, 4, 3, 2}, 0);
    ASSERT_NO_FATAL_FAILURE(private_mm8_test::expectRetained(*pParty)); // Hero0 inactive, its optional art still resolves.
    pack_test::setOrder(std::array<size_t, 5>{1, 4, 0, 3, 2}, 0);
    gameTimer->setPaused(false);
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, false));
    const auto continued = savedPrivateCosmeticSession();
    ASSERT_NO_FATAL_FAILURE(expectNoAppearanceRequirement(*continued));
    EXPECT_EQ(continued->party().pCharacters.rosterIdAt(0), 1);
    EXPECT_EQ(continued->party().pCharacters.rosterIdAt(2), 0);
}

GAME_TEST(MM8PrivateCosmeticsProfile, DISABLED_VerifyOptionalOffProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(mm8::mods::privatePortraitsEnabled(GameTitle::MM8));
    const auto saved = savedPrivateCosmeticSession();
    ASSERT_NO_FATAL_FAILURE(expectNoAppearanceRequirement(*saved));
    const auto before = Blob::copy(ufs->read("saves/save000.mm8"));
    private_mm8_test::Files files(false); // Empty optional package and feature off must not gate ordinary load.
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "save000.mm8"));
    const std::array<size_t, 5> order = {1, 4, 0, 3, 2};
    for (size_t position = 0; position < order.size(); ++position) {
        EXPECT_EQ(pParty->pCharacters.rosterIdAt(position), order[position]);
        EXPECT_EQ(optionalMM8Portrait(pParty->pCharacters[position]), nullptr);
    }
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), before.str());
    EXPECT_FALSE(readMM8SessionOwnerFeatures(saved->originalPacket()).requiresAppearances);
}
