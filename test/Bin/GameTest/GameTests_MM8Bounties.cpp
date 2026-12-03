#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <string>

#include "Testing/Game/GameTest.h"
#include "MM8BountyTestHelpers.h"
#include "OffscreenCaptureForTest.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/MM8/MM8Bounty.h"
#include "Engine/MM8/MM8Currency.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Random/Random.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8PartyServices.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "GUI/UI/NPCTopics.h"
#include "Library/Platform/Application/PlatformApplication.h"

GAME_TEST(MM8Bounties, AuthoredProvidersShareOneOfferWithoutRegenerationOrLegacyStorage) {
    createClassProfileHero(game);
    bounty_test::enterProvider(game);
    bounty_test::request(game);
    const auto first = pParty->mm8BountyBoards;
    ASSERT_GE(std::to_underlying(first[0].target), 4);
    ASSERT_LE(std::to_underlying(first[0].target), mm8::bountyRules().npcMonsterCount);
    EXPECT_EQ(first[0].nextGeneration, mm8::nextBountyMonth(pParty->GetPlayingTime()));
    EXPECT_NE(current_npc_text.find(pMonsterStats->infos[first[0].target].name), std::string::npos);
    const auto gold = pParty->GetGold();
    bounty_test::enterProvider(game, 298);
    const auto random = application->component<EngineRandomComponent>()->captureGameplayState();
    bounty_test::request(game);
    EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), random);
    EXPECT_EQ(pParty->mm8BountyBoards, first);
    EXPECT_EQ(pParty->GetGold(), gold);
    EXPECT_TRUE(std::ranges::all_of(pParty->monster_id_for_hunting, [](MonsterId id) { return id == MONSTER_INVALID; }));
}

GAME_TEST(MM8Bounties, DeathReceiptClaimsOnlyOccupiedAwardsAndWrapsNativeGoldCountersOnce) {
    createClassProfileHero(game);
    ASSERT_FALSE(pActors.empty());
    const auto target = pActors[0].monsterInfo.id;
    // Explicit kill/party fixture. The source actor, death receipt and NPC claim remain actual engine paths.
    game.runGameRoutine([&] {
        pParty->pCharacters.setActiveRosterIds(std::array<size_t, 5>{0, 2, 7, 28, 49});
        pParty->setActiveCharacterIndex(4);
        for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
            GameUI_ReloadPlayerPortraits(slot, pParty->pCharacters[slot].uCurrentFace);
        pParty->mm8BountyBoards[0] = {mm8::nextBountyMonth(pParty->GetPlayingTime()), target, false};
        Actor::Die(0);
    });
    ASSERT_TRUE(pParty->mm8BountyBoards[0].killed);
    const auto award = static_cast<AwardId>(mm8::bountyRules().nativeAward);
    for (Character &member : pParty->pCharacters)
        member._achievedAwardsBits.reset(award);
    pParty->pCharacters.rosterAt(1)._achievedAwardsBits.reset(award);
    pParty->uNumGold = mm8::currencyStorage(UINT32_MAX - 7);
    pParty->uNumBountiesCollected = mm8::currencyStorage(UINT32_MAX - 3);
    const auto reward = uint32_t(mm8::bountyRules().rewardMultiplier * pMonsterStats->infos[target].level);
    bounty_test::enterProvider(game);
    bounty_test::request(game);
    EXPECT_EQ(mm8::currencyBits(pParty->uNumGold), reward - 8);
    EXPECT_EQ(mm8::currencyBits(pParty->uNumBountiesCollected), reward - 4);
    for (const Character &member : pParty->pCharacters)
        EXPECT_TRUE(member._achievedAwardsBits[award]);
    EXPECT_FALSE(pParty->pCharacters.rosterAt(1)._achievedAwardsBits[award]);
    EXPECT_EQ(pParty->mm8BountyBoards[0].target, MONSTER_INVALID);
    EXPECT_FALSE(pParty->mm8BountyBoards[0].killed);
    EXPECT_EQ(pParty->activeCharacterIndex(), 4);
    bounty_test::enterProvider(game, 298);
    bounty_test::request(game);
    EXPECT_EQ(mm8::currencyBits(pParty->uNumGold), reward - 8);
    EXPECT_EQ(current_npc_text, pNPCTopics[134].pText);
}

GAME_TEST(MM8Bounties, FivePhysicalRowsHaveIndependentDeadlinesProgressAndClaims) {
    createClassProfileHero(game);
    const auto beforeLegacy = pParty->PartyTimes.bountyHuntNextGenTime;
    for (size_t row = 0; row < 5; ++row) {
        const auto prior = pParty->mm8BountyBoards;
        const auto reply = mm8::openBounty(pParty, row, false);
        EXPECT_FALSE(reply.text.empty());
        EXPECT_GE(pParty->mm8BountyBoards[row].progress, 1);
        EXPECT_LE(pParty->mm8BountyBoards[row].progress, mm8::bountyRules().progressRandomRange);
        for (size_t other = 0; other < 5; ++other)
            if (other != row)
                EXPECT_EQ(pParty->mm8BountyBoards[other], prior[other]);
    }
    EXPECT_EQ(pParty->PartyTimes.bountyHuntNextGenTime, beforeLegacy);
    const auto now = pParty->GetPlayingTime();
    const auto target = pParty->mm8BountyBoards[0].target;
    pParty->mm8BountyBoards[0] = {now, target, true, 7};
    const auto gold = pParty->GetGold();
    EXPECT_TRUE(mm8::openBounty(pParty, 0, true).claimed); // Strict native expiry leaves equality claimable.
    EXPECT_GT(pParty->GetGold(), gold);
    pParty->mm8BountyBoards[0] = {now - 1_ticks, target, true, 7};
    EXPECT_FALSE(mm8::openBounty(pParty, 0, true).claimed);
    EXPECT_FALSE(pParty->mm8BountyBoards[0].killed);
    EXPECT_EQ(pParty->mm8BountyBoards[0].progress, 7);
    EXPECT_EQ(mm8::openBounty(pParty, 0, true).text, pNPCTopics[617].pText);
    auto record = retainMM8NewSessionBacking(*pParty);
    captureMM8PartyServices(*pParty, record, makeMM8SessionServicesContext(engine->_mm8SessionResources->view()), &record);
    const auto retained = readMM8PartyServices(record);
    for (size_t row = 0; row < pParty->mm8BountyBoards.size(); ++row) {
        EXPECT_EQ(retained.bountyProgress[row], pParty->mm8BountyBoards[row].progress);
        EXPECT_EQ(retained.bountyTargets[row], std::to_underlying(pParty->mm8BountyBoards[row].target));
    }
}

GAME_TEST(MM8Bounties, InvalidBoardRefusesBeforeRngGoldOrReceiptChanges) {
    createClassProfileHero(game);
    const auto before = pParty->mm8BountyBoards;
    const auto gold = pParty->GetGold();
    const auto random = application->component<EngineRandomComponent>()->captureGameplayState();
    EXPECT_THROW(mm8::openBounty(pParty, 5, false), Exception);
    EXPECT_THROW(mm8::openBounty(pParty, 1, true), Exception);
    EXPECT_EQ(pParty->mm8BountyBoards, before);
    EXPECT_EQ(pParty->GetGold(), gold);
    EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), random);
}

GAME_TEST(MM8Bounties, DISABLED_AuthoredBountyCapture) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *stem = std::getenv("MM8_BOUNTY_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    createClassProfileHero(game);
    engine->config->debug.NoVideo.setValue(false);
    bounty_test::enterProvider(game);
    ASSERT_NE(pMovie_Track, nullptr);
    bounty_test::request(game);
    const auto capture = [&](const char *name) {
        const auto path = fmt::format("{}-{}.png", stem, name);
        ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
        writeOffscreenCapture(path.c_str(), drawOffscreenGameFrame(game, true));
    };
    capture("offer");
    pParty->mm8BountyBoards[0].killed = true; // Receipt fixture isolates the claim and native room presentation.
    bounty_test::enterProvider(game);
    bounty_test::request(game);
    capture("reward");
    bounty_test::enterProvider(game, 298);
    bounty_test::request(game);
    capture("claimed");
}
