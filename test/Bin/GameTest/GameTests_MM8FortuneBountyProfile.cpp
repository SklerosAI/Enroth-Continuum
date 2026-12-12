#include <algorithm>
#include <cstdint>

#include "Testing/Game/GameTest.h"
#include "MM8BountyTestHelpers.h"
#include "MM8FortuneTestHelpers.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/MM8/MM8Bounty.h"
#include "Engine/MM8/MM8Currency.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Utility/ScopeGuard.h"

namespace {
int rerollForOriginalActor(EngineController &game) {
    ASSERT_NE(ore_test::popup(), nullptr);
    ASSERT_EQ(ore_test::popup()->kind(), GUIWindow_MonsterLoot::Kind::Bounty);
    const auto source = std::ranges::find_if(pActors, [](Actor &actor) {
        const int id = std::to_underlying(actor.monsterInfo.id);
        return actor.CanAct() && id > mm8::bountyRules().npcExcludedLast && id <= mm8::bountyRules().npcMonsterCount &&
            actor.GetActorsRelation(nullptr) != HOSTILITY_FRIENDLY;
    });
    if (source == pActors.end())
        throw Exception("No original hostile map actor fits the native bounty draw");
    const int actorId = source->id;
    const auto target = source->monsterInfo.id;
    auto *random = application->component<EngineRandomComponent>();
    const auto original = random->captureGameplayState();
    MM_AT_SCOPE_EXIT(random->setType(original.type); random->restoreGameplayState(original));
    // Controlled native draw selects a real authored enemy, as in the existing ordinary hunt fixture.
    // The displayed Reroll still executes the native pool, RNG and board publication, not a forged board result.
    random->setType(RANDOM_ENGINE_SEQUENTIAL);
    random->restoreGameplayState({RANDOM_ENGINE_SEQUENTIAL, {}, uint32_t(std::to_underlying(target) - 2)});
    const auto before = random->captureGameplayState();
    game.pressGuiButton("MonsterLoot_Reroll");
    game.tick();
    EXPECT_NE(random->captureGameplayState(), before);
    EXPECT_EQ(pParty->mm8BountyBoards[0].target, target);
    return actorId;
}

void expectOtherBoards(const std::array<MM8BountyBoard, 5> &before) {
    for (size_t board = 1; board < before.size(); ++board)
        EXPECT_EQ(pParty->mm8BountyBoards[board], before[board]);
}
} // namespace

GAME_TEST(MM8FortuneBountyProfile, DISABLED_WriteProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_TRUE(mm8::mods::monsterLootRerollEnabled(GameTitle::MM8));
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    ASSERT_NO_FATAL_FAILURE(bounty_test::enterProvider(game));
    const auto gold = pParty->uNumGold;
    const auto total = pParty->uNumBountiesCollected;
    ASSERT_NO_FATAL_FAILURE(bounty_test::request(game));
    ASSERT_NE(ore_test::popup(), nullptr);
    const auto before = pParty->mm8BountyBoards;
    const int actor = rerollForOriginalActor(game);
    const auto offer = pParty->mm8BountyBoards[0];
    EXPECT_EQ(offer.nextGeneration, before[0].nextGeneration);
    EXPECT_EQ(offer.progress, before[0].progress);
    EXPECT_FALSE(offer.killed);
    EXPECT_EQ(offer.target, pActors[actor].monsterInfo.id);
    expectOtherBoards(before);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE); // Cancel keeps the native already-published board result.
    game.tick();
    ASSERT_FALSE(monsterLootPopupOpen());
    EXPECT_EQ(pParty->mm8BountyBoards[0], offer);
    EXPECT_EQ(pParty->uNumGold, gold);
    EXPECT_EQ(pParty->uNumBountiesCollected, total);
    game.goToGame();
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
    const auto saved = fortune_test::saved("save000.mm8");
    EXPECT_EQ(saved->party().mm8BountyBoards, pParty->mm8BountyBoards);
    EXPECT_EQ(saved->party().uNumGold, gold);
    EXPECT_TRUE(saved->party().mm8Fortune.offers.empty()); // Native board owns the result, not a pending loot receipt.
}

GAME_TEST(MM8FortuneBountyProfile, DISABLED_VerifyDisabledProfile) {
    ASSERT_FALSE(mm8::mods::monsterLootRerollEnabled(GameTitle::MM8));
    const auto primaryBytes = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto primary = fortune_test::saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "save000.mm8", *primary));
    ASSERT_NO_FATAL_FAILURE(bounty_test::enterProvider(game));
    const auto boards = pParty->mm8BountyBoards;
    const auto gold = pParty->uNumGold;
    const auto random = application->component<EngineRandomComponent>()->captureGameplayState();
    ASSERT_NO_FATAL_FAILURE(bounty_test::request(game));
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_EQ(pParty->mm8BountyBoards, boards);
    EXPECT_EQ(pParty->uNumGold, gold);
    EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), random);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primaryBytes.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8FortuneBountyProfile, DISABLED_ContinueProfile) {
    ASSERT_TRUE(mm8::mods::monsterLootRerollEnabled(GameTitle::MM8));
    const auto primaryBytes = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto primary = fortune_test::saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "save000.mm8", *primary));
    engine->config->debug.NoDamage.setValue(true);
    ASSERT_NO_FATAL_FAILURE(bounty_test::enterProvider(game));
    const auto before = pParty->mm8BountyBoards;
    ASSERT_NO_FATAL_FAILURE(bounty_test::request(game));
    ASSERT_NE(ore_test::popup(), nullptr);
    EXPECT_EQ(pParty->mm8BountyBoards, before);
    const int actor = rerollForOriginalActor(game);
    const auto offer = pParty->mm8BountyBoards[0];
    EXPECT_EQ(offer.nextGeneration, before[0].nextGeneration);
    EXPECT_EQ(offer.progress, before[0].progress);
    expectOtherBoards(before);
    const auto gold = pParty->uNumGold;
    const auto total = pParty->uNumBountiesCollected;
    const uint32_t reward = mm8::bountyRules().rewardMultiplier * pMonsterStats->infos[offer.target].level;
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_NO_FATAL_FAILURE(bounty_test::defeatTarget(game, actor)); // Original actor, declared combat-strength fixture, real attack input.
    ASSERT_TRUE(pParty->mm8BountyBoards[0].killed);
    ASSERT_NO_FATAL_FAILURE(bounty_test::enterProvider(game));
    engine->config->gameplay.MM8OtherLootRerollInGame.setValue(false); // Disabling reroll must not disable the native claim.
    ASSERT_NO_FATAL_FAILURE(bounty_test::request(game));
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_EQ(pParty->mm8BountyBoards[0].target, MONSTER_INVALID);
    EXPECT_FALSE(pParty->mm8BountyBoards[0].killed);
    EXPECT_EQ(pParty->mm8BountyBoards[0].nextGeneration, offer.nextGeneration);
    EXPECT_EQ(pParty->mm8BountyBoards[0].progress, offer.progress);
    EXPECT_EQ(mm8::currencyBits(pParty->uNumGold), mm8::addCurrency(mm8::currencyBits(gold), reward));
    EXPECT_EQ(mm8::currencyBits(pParty->uNumBountiesCollected), mm8::addCurrency(mm8::currencyBits(total), reward));
    const auto claimedGold = pParty->uNumGold;
    const auto claimedTotal = pParty->uNumBountiesCollected;
    const auto claimedBoards = pParty->mm8BountyBoards;
    // The native bounty response has no scripted-topic button. Re-enter before asking for a duplicate claim.
    ASSERT_NO_FATAL_FAILURE(bounty_test::enterProvider(game));
    const auto claimRandom = application->component<EngineRandomComponent>()->captureGameplayState();
    ASSERT_NO_FATAL_FAILURE(bounty_test::request(game));
    EXPECT_EQ(pParty->uNumGold, claimedGold);
    EXPECT_EQ(pParty->uNumBountiesCollected, claimedTotal);
    EXPECT_EQ(pParty->mm8BountyBoards, claimedBoards);
    EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), claimRandom);
    expectOtherBoards(before);
    game.goToGame();
    game.tick(8);
    ASSERT_NO_FATAL_FAILURE(fortune_test::quicksave(game));
    const auto quick = fortune_test::saved("quicksave0.mm8");
    EXPECT_EQ(quick->party().mm8BountyBoards, pParty->mm8BountyBoards);
    EXPECT_EQ(quick->party().uNumGold, claimedGold);
    EXPECT_EQ(quick->party().uNumBountiesCollected, pParty->uNumBountiesCollected);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primaryBytes.str());
}

GAME_TEST(MM8FortuneBountyProfile, DISABLED_VerifyRetainedProfile) {
    ASSERT_TRUE(mm8::mods::monsterLootRerollEnabled(GameTitle::MM8));
    const auto primaryBytes = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto quickBytes = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    const auto quick = fortune_test::saved("quicksave0.mm8");
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "quicksave0.mm8", *quick));
    ASSERT_NO_FATAL_FAILURE(bounty_test::enterProvider(game));
    const auto boards = pParty->mm8BountyBoards;
    const auto gold = pParty->uNumGold;
    const auto total = pParty->uNumBountiesCollected;
    const auto random = application->component<EngineRandomComponent>()->captureGameplayState();
    ASSERT_EQ(boards[0].target, MONSTER_INVALID);
    ASSERT_NO_FATAL_FAILURE(bounty_test::request(game));
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_EQ(pParty->mm8BountyBoards, boards);
    EXPECT_EQ(pParty->uNumGold, gold);
    EXPECT_EQ(pParty->uNumBountiesCollected, total);
    EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), random);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primaryBytes.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quickBytes.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}
