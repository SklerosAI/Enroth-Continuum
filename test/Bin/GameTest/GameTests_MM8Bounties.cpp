#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <numbers>
#include <string>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8BountyTestHelpers.h"
#include "OffscreenCaptureForTest.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/MM8/MM8Bounty.h"
#include "Engine/MM8/MM8Currency.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Random/Random.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8PartyServices.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Tables/AwardTable.h"
#include "GUI/UI/NPCTopics.h"
#include "GUI/UI/UIMonsterLoot.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Utility/ScopeGuard.h"

static constexpr std::array<uint16_t, 5> huntProgress = {0, 1, 10, 32768, UINT16_MAX};

static int beginAttackHunt(EngineController &game, bool roomMovie = false) {
    createClassProfileHero(game);
    engine->config->debug.NoDamage.setValue(true); // Explicit combat fixture protects the isolated test hero.
    if (roomMovie)
        engine->config->debug.NoVideo.setValue(false);
    bounty_test::enterProvider(game);
    const auto source = std::ranges::find_if(pActors, [](Actor &actor) {
        const int id = std::to_underlying(actor.monsterInfo.id);
        return actor.CanAct() && id > mm8::bountyRules().npcExcludedLast && id <= mm8::bountyRules().npcMonsterCount &&
            actor.GetActorsRelation(nullptr) != HOSTILITY_FRIENDLY;
    });
    if (source == pActors.end())
        throw Exception("No original hostile Ravenshore actor fits the native bounty draw");
    const int actorId = source->id;
    const auto target = source->monsterInfo.id;
    auto *random = application->component<EngineRandomComponent>();
    const auto original = random->captureGameplayState();
    {
        MM_AT_SCOPE_EXIT(random->setType(original.type); random->restoreGameplayState(original));
        // Controlled draw only: the real NPC generates the offer for an existing original map actor.
        random->setType(RANDOM_ENGINE_SEQUENTIAL);
        random->restoreGameplayState({RANDOM_ENGINE_SEQUENTIAL, {}, uint32_t(std::to_underlying(target) - 2)});
        bounty_test::request(game);
        ASSERT_EQ(pParty->mm8BountyBoards[0].target, target);
    }
    const auto first = pParty->mm8BountyBoards[0];
    // Board fixture isolates all five native owners, their full-width progress and matching death fanout.
    for (size_t row = 0; row < huntProgress.size(); ++row)
        pParty->mm8BountyBoards[row] = {first.nextGeneration + Duration::fromDays(row), target, false, huntProgress[row]};
    return actorId;
}

static void defeatHuntTarget(EngineController &game, int actorId) {
    bounty_test::defeatTarget(game, actorId);
    for (size_t row = 0; row < huntProgress.size(); ++row) {
        EXPECT_TRUE(pParty->mm8BountyBoards[row].killed);
        EXPECT_EQ(pParty->mm8BountyBoards[row].progress, huntProgress[row]);
    }
}

static uint32_t checkRetainedHunt(bool claimed) {
    const auto &boards = pParty->mm8BountyBoards;
    const auto target = boards[1].target;
    ASSERT_GT(std::to_underlying(target), 0);
    ASSERT_LE(std::to_underlying(target), mm8::bountyRules().npcMonsterCount);
    EXPECT_EQ(boards[0].nextGeneration, mm8::nextBountyMonth(pParty->GetPlayingTime()));
    for (size_t row = 0; row < huntProgress.size(); ++row) {
        EXPECT_EQ(boards[row].target, row == 0 && claimed ? MONSTER_INVALID : target);
        EXPECT_EQ(boards[row].killed, row != 0 || !claimed);
        EXPECT_EQ(boards[row].progress, huntProgress[row]);
        EXPECT_EQ(boards[row].nextGeneration, boards[0].nextGeneration + Duration::fromDays(row));
    }
    const uint32_t reward = mm8::bountyRules().rewardMultiplier * pMonsterStats->infos[target].level;
    EXPECT_EQ(mm8::currencyBits(pParty->uNumGold), claimed ? reward - 8 : UINT32_MAX - 7);
    EXPECT_EQ(mm8::currencyBits(pParty->uNumBountiesCollected), claimed ? reward - 4 : UINT32_MAX - 3);
    const auto award = static_cast<AwardId>(mm8::bountyRules().nativeAward);
    EXPECT_EQ(pParty->pCharacters[0]._achievedAwardsBits[award], claimed);
    EXPECT_FALSE(pParty->pCharacters.rosterAt(1)._achievedAwardsBits[award]);
    EXPECT_TRUE(std::ranges::all_of(pParty->monster_id_for_hunting, [](MonsterId id) { return id == MONSTER_INVALID; }));
    return reward;
}

static void enterAuthoredBountyDungeon(EngineController &game) {
    game.goToGame();
    const auto source = engine->_currentLoadedMapId;
    ASSERT_EQ(source, pMapTable->GetMapInfo("out02.odm"));
    for (size_t index = 0; index < pOutdoor->faces.size(); ++index) {
        const BLVFace face = pOutdoor->faces[index];
        if (!face.Clickable() || (face.attributes & FACE_EVENT_IS_HINT) || face.facePlane.normal.xy().length() < 0.5f ||
            !engine->_localEventMap.isInteractive(face.eventId))
            continue;
        if (!std::ranges::any_of(engine->_localEventMap.function(face.eventId), [](const EvtInstruction &instruction) {
            return instruction.opcode == EVENT_MoveToMap && instruction.str.ends_with(".blv");
        }))
            continue;
        const Vec3f center = face.boundingBox.center();
        const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        for (int side : {1, -1}) {
            const Vec3f stand(center.x + side * normal.x * 180, center.y + side * normal.y * 180, face.boundingBox.z1 + 1);
            const Vec2f delta = center.xy() - stand.xy();
            const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
            const int aim = std::clamp<int>(std::lround(std::atan2(center.z - stand.z - pParty->eyeLevel, delta.length()) *
                180 / std::numbers::pi), -40, 40);
            for (int pitch : {aim, 0, -20, 20}) {
                game.teleportTo(source, stand, yaw, pitch); // Placement fixture. The original door drives the transition.
                game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
                game.tick();
                if (current_screen_type == SCREEN_INPUT_BLV || current_screen_type == SCREEN_CHANGE_LOCATION) {
                    game.pressGuiButton("Transition_Yes");
                    game.tick();
                }
                if (pGameLoadingUI_ProgressBar->IsActive())
                    game.skipLoadingScreen();
                game.tick(2);
                if (engine->_currentLoadedMapId != source) {
                    ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_INDOOR);
                    game.goToGame();
                    return;
                }
                if (current_screen_type != SCREEN_GAME)
                    game.goToGame();
            }
        }
    }
    throw Exception("No original Ravenshore dungeon entrance accepted bounty continuation input");
}

static void setBountyCalendar(EngineController &game, Time time) {
    game.runGameRoutine([&] {
        pParty->playing_time = time; // Calendar boundary fixture while the actual NPC conversation is paused.
        restAndHeal(0_ticks);
    });
}

static void checkNpcBountyCalendar(EngineController &game, const std::function<void(const char *)> &capture = {}) {
    createClassProfileHero(game);
    if (capture)
        engine->config->debug.NoVideo.setValue(false);
    bounty_test::enterProvider(game);
    bounty_test::request(game);
    const auto initial = pParty->mm8BountyBoards;
    const auto first = initial[0];
    const auto gold = pParty->GetGold();
    const uint32_t reward = mm8::bountyRules().rewardMultiplier * pMonsterStats->infos[first.target].level;
    if (capture)
        capture("offer");
    bounty_test::enterProvider(game);
    pParty->mm8BountyBoards[0].killed = true; // Receipt fixture isolates native strict deadline handling.
    setBountyCalendar(game, first.nextGeneration);
    const auto random = application->component<EngineRandomComponent>()->captureGameplayState();
    bounty_test::request(game);
    EXPECT_EQ(pParty->GetPlayingTime(), first.nextGeneration);
    EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), random);
    EXPECT_EQ(pParty->GetGold(), gold + reward);
    EXPECT_EQ(pParty->uNumBountiesCollected, reward);
    EXPECT_EQ(pParty->mm8BountyBoards[0].nextGeneration, first.nextGeneration);
    EXPECT_EQ(pParty->mm8BountyBoards[0].target, MONSTER_INVALID);
    EXPECT_FALSE(pParty->mm8BountyBoards[0].killed);
    if (capture)
        capture("deadline-reward");
    bounty_test::enterProvider(game, 298);
    setBountyCalendar(game, first.nextGeneration + 1_ticks);
    const auto beforeRoll = application->component<EngineRandomComponent>()->captureGameplayState();
    bounty_test::request(game);
    const auto renewed = pParty->mm8BountyBoards;
    EXPECT_FALSE(application->component<EngineRandomComponent>()->captureGameplayState() == beforeRoll);
    EXPECT_EQ(renewed[0].nextGeneration, mm8::nextBountyMonth(pParty->GetPlayingTime()));
    EXPECT_GT(renewed[0].nextGeneration, first.nextGeneration);
    EXPECT_GE(std::to_underlying(renewed[0].target), 4);
    EXPECT_LE(std::to_underlying(renewed[0].target), mm8::bountyRules().npcMonsterCount);
    EXPECT_FALSE(renewed[0].killed);
    EXPECT_EQ(pParty->GetGold(), gold + reward);
    EXPECT_EQ(pParty->uNumBountiesCollected, reward);
    for (size_t row = 1; row < initial.size(); ++row)
        EXPECT_EQ(renewed[row], initial[row]);
    if (capture)
        capture("next-month");
    bounty_test::enterProvider(game);
    const auto beforeInspect = application->component<EngineRandomComponent>()->captureGameplayState();
    bounty_test::request(game);
    EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), beforeInspect);
    EXPECT_EQ(pParty->mm8BountyBoards, renewed);
    EXPECT_EQ(pParty->GetGold(), gold + reward);
}

GAME_TEST(MM8Bounties, AuthoredNpcClaimAtExactDeadlineAndNextMonthGenerateOnlyOnce) {
    checkNpcBountyCalendar(game);
}

GAME_TEST(MM8Bounties, AuthoredNpcExpiredDeathReceiptCannotClaimThePreviousMonth) {
    createClassProfileHero(game);
    bounty_test::enterProvider(game);
    bounty_test::request(game);
    const auto first = pParty->mm8BountyBoards;
    bounty_test::enterProvider(game);
    pParty->mm8BountyBoards[0].killed = true; // A missed receipt is replaced before the native claim branch.
    setBountyCalendar(game, first[0].nextGeneration + 1_ticks);
    const auto gold = pParty->GetGold();
    const auto random = application->component<EngineRandomComponent>()->captureGameplayState();
    bounty_test::request(game);
    EXPECT_FALSE(application->component<EngineRandomComponent>()->captureGameplayState() == random);
    EXPECT_EQ(pParty->GetGold(), gold);
    EXPECT_EQ(pParty->uNumBountiesCollected, 0);
    EXPECT_FALSE(pParty->pCharacters[0]._achievedAwardsBits[static_cast<AwardId>(mm8::bountyRules().nativeAward)]);
    EXPECT_EQ(pParty->mm8BountyBoards[0].nextGeneration, mm8::nextBountyMonth(pParty->GetPlayingTime()));
    EXPECT_FALSE(pParty->mm8BountyBoards[0].killed);
    EXPECT_NE(pParty->mm8BountyBoards[0].target, MONSTER_INVALID);
    for (size_t row = 1; row < first.size(); ++row)
        EXPECT_EQ(pParty->mm8BountyBoards[row], first[row]);
}

GAME_TEST(MM8Bounties, OriginalHostileActorDiesThroughAttackBeforeOneNativeClaim) {
    const int actorId = beginAttackHunt(game);
    defeatHuntTarget(game, actorId);
    const auto pending = pParty->mm8BountyBoards;
    const auto gold = pParty->GetGold();
    const uint32_t reward = mm8::bountyRules().rewardMultiplier * pMonsterStats->infos[pending[0].target].level;
    bounty_test::enterProvider(game);
    bounty_test::request(game);
    EXPECT_EQ(pParty->GetGold(), gold + reward);
    EXPECT_FALSE(pParty->mm8BountyBoards[0].killed);
    EXPECT_EQ(pParty->mm8BountyBoards[0].target, MONSTER_INVALID);
    for (size_t row = 1; row < pending.size(); ++row)
        EXPECT_EQ(pParty->mm8BountyBoards[row], pending[row]);
    bounty_test::enterProvider(game, 298);
    bounty_test::request(game);
    EXPECT_EQ(pParty->GetGold(), gold + reward);
    EXPECT_EQ(current_npc_text, pNPCTopics[134].pText);
}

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

GAME_TEST(MM8Bounties, NativePopupRerollRetainsBoardQuoteAndRefusesReplacedBoardOrSession) {
    const char *previous = std::getenv("ENROTH_MM8_MONSTER_LOOT_REROLL");
    const bool hadFlag = previous != nullptr;
    const std::string oldFlag = previous ? previous : "";
    MM_AT_SCOPE_EXIT(closeMonsterLootPopup();
        if (hadFlag) ::setenv("ENROTH_MM8_MONSTER_LOOT_REROLL", oldFlag.c_str(), 1);
        else ::unsetenv("ENROTH_MM8_MONSTER_LOOT_REROLL"));
    ::setenv("ENROTH_MM8_MONSTER_LOOT_REROLL", "1", 1);
    createClassProfileHero(game);
    engine->config->gameplay.MM8OtherLootRerollInGame.setValue(true);
    ASSERT_NO_FATAL_FAILURE(bounty_test::enterProvider(game));
    ASSERT_NO_FATAL_FAILURE(bounty_test::request(game));
    ASSERT_TRUE(monsterLootPopupOpen()); // Actual native provider entry, not a constructed popup or injected quote.
    ASSERT_NE(pParty->mm8BountyBoards[0].target, MONSTER_INVALID);
    ASSERT_EQ(pParty->mm8BountyBoards[0].progress, 0);
    // Independent non-neutral physical-row fixtures make any mutation of another board observable.
    for (size_t board = 1; board < pParty->mm8BountyBoards.size(); ++board)
        pParty->mm8BountyBoards[board] = {pParty->mm8BountyBoards[0].nextGeneration + Duration::fromDays(board),
            pParty->mm8BountyBoards[0].target, true, static_cast<uint16_t>(1000 + board)};
    const auto gold = pParty->uNumGold;
    const auto total = pParty->uNumBountiesCollected;
    auto *random = application->component<EngineRandomComponent>();
    const auto original = random->captureGameplayState();
    MM_AT_SCOPE_EXIT(random->setType(original.type); random->restoreGameplayState(original));

    const auto alternateTarget = [](MonsterId current) {
        const auto &rules = mm8::bountyRules();
        for (int target = 1; target <= rules.npcMonsterCount; ++target)
            if ((target < rules.npcExcludedFirst || target > rules.npcExcludedLast) && static_cast<MonsterId>(target) != current)
                return static_cast<MonsterId>(target);
        throw Exception("Native bounty quote fixture requires two eligible targets");
    };
    const auto reroll = [&] {
        const auto before = pParty->mm8BountyBoards;
        const auto target = alternateTarget(before[0].target);
        // Controlled native draw only. The ordinary Reroll button owns publication of the new board.
        random->setType(RANDOM_ENGINE_SEQUENTIAL);
        random->restoreGameplayState({RANDOM_ENGINE_SEQUENTIAL, {}, uint32_t(std::to_underlying(target) - 2)});
        const auto input = random->captureGameplayState();
        game.pressGuiButton("MonsterLoot_Reroll");
        game.tick();
        EXPECT_NE(random->captureGameplayState(), input);
        EXPECT_EQ(pParty->mm8BountyBoards[0].target, target);
        EXPECT_NE(pParty->mm8BountyBoards[0].target, before[0].target);
        EXPECT_EQ(pParty->mm8BountyBoards[0].nextGeneration, before[0].nextGeneration);
        EXPECT_EQ(pParty->mm8BountyBoards[0].progress, before[0].progress);
        EXPECT_FALSE(pParty->mm8BountyBoards[0].killed);
        for (size_t board = 1; board < before.size(); ++board)
            EXPECT_EQ(pParty->mm8BountyBoards[board], before[board]);
        EXPECT_EQ(pParty->uNumGold, gold);
        EXPECT_EQ(pParty->uNumBountiesCollected, total);
    };
    const auto refuse = [&] {
        const auto before = pParty->mm8BountyBoards;
        const auto input = random->captureGameplayState();
        const auto text = current_npc_text;
        game.pressGuiButton("MonsterLoot_Reroll");
        game.tick();
        EXPECT_EQ(pParty->mm8BountyBoards, before);
        EXPECT_EQ(random->captureGameplayState(), input);
        EXPECT_EQ(pParty->uNumGold, gold);
        EXPECT_EQ(pParty->uNumBountiesCollected, total);
        EXPECT_EQ(current_npc_text, text);
        EXPECT_TRUE(monsterLootPopupOpen());
    };

    ASSERT_NO_FATAL_FAILURE(reroll());
    ASSERT_NO_FATAL_FAILURE(reroll()); // Its own successful result must refresh the retained payload fence.
    auto accepted = pParty->mm8BountyBoards[0];
    pParty->mm8BountyBoards[0].target = alternateTarget(accepted.target); // Same-deadline external replacement fixture.
    ASSERT_NE(pParty->mm8BountyBoards[0].target, accepted.target);
    ASSERT_EQ(pParty->mm8BountyBoards[0].nextGeneration, accepted.nextGeneration);
    ASSERT_NO_FATAL_FAILURE(refuse());
    pParty->mm8BountyBoards[0] = accepted;
    ASSERT_NO_FATAL_FAILURE(reroll()); // An unrelated replacement/refusal does not rewrite the popup's quote.
    accepted = pParty->mm8BountyBoards[0];
    pParty->mm8BountyBoards[0].progress = UINT16_MAX; // Independent native progress replacement; no forged payment.
    ASSERT_EQ(pParty->mm8BountyBoards[0].nextGeneration, accepted.nextGeneration);
    ASSERT_NO_FATAL_FAILURE(refuse());
    pParty->mm8BountyBoards[0] = accepted;
    engine->config->gameplay.MM8OtherLootRerollInGame.setValue(false);
    ASSERT_NO_FATAL_FAILURE(refuse());
    engine->config->gameplay.MM8OtherLootRerollInGame.setValue(true);
    ASSERT_NO_FATAL_FAILURE(reroll());
    const auto epoch = mm8SessionBackingGeneration();
    clearMM8SessionBacking(); // Isolate a replaced session while keeping the exact same physical board payload.
    ASSERT_NE(mm8SessionBackingGeneration(), epoch);
    ASSERT_NO_FATAL_FAILURE(refuse());
}

GAME_TEST(MM8Bounties, RankTopicPromotesEveryMemberOnceAsTheBountyTotalGrows) {
    // The bounty hunter rank topic refuses below the first total, gives every member the novice rank and its
    // experience once however often it is asked, then trades it for the journeyman and master ranks as the total
    // grows. The master rank retires the topic from both bounty providers.
    constexpr int rankEvent = 578;
    constexpr std::array<size_t, 3> rankParty = {0, 7, 11};
    createClassProfileHero(game);
    pack_test::setOrder(rankParty, 0);
    for (int award = 38; award <= 40; ++award)
        ASSERT_FALSE(pAwards[static_cast<AwardId>(award)].pText.empty());
    ASSERT_EQ(pNPCStats->pNPCData[297].dialogue_3_evt_id, rankEvent);
    ASSERT_EQ(pNPCStats->pNPCData[298].dialogue_3_evt_id, rankEvent);
    bounty_test::enterProvider(game);
    auto ranks = charTapes.custom([](const Character &member) {
        int held = 0;
        for (int award = 38; award <= 40; ++award)
            if (member._achievedAwardsBits[static_cast<AwardId>(award)])
                held = held ? -1 : award;
        return held;
    });
    auto experience = charTapes.experiences();
    auto novice = tapes.questBit(static_cast<QuestBit>(169));
    auto journeyman = tapes.questBit(static_cast<QuestBit>(170));
    auto master = tapes.questBit(static_cast<QuestBit>(171));
    auto topics = tapes.custom([] {
        return std::pair<int, int>(pNPCStats->pNPCData[297].dialogue_3_evt_id, pNPCStats->pNPCData[298].dialogue_3_evt_id);
    });
    auto offered = tapes.custom([] {
        return pDialogueWindow && std::ranges::any_of(pDialogueWindow->vButtons, [](const GUIButton *button) {
            return button->msg_param == std::to_underlying(DIALOGUE_SCRIPTED_LINE_3);
        });
    });
    test.startTaping();
    game.tick();

    for (const auto &[total, replyStep] : {std::pair(9999, 3), std::pair(10000, 5), std::pair(10000, 5),
                                           std::pair(30000, 38), std::pair(70000, 77)}) {
        SCOPED_TRACE(total);
        pParty->uNumBountiesCollected = mm8::currencyStorage(total); // Collected bounty total fixture.
        ASSERT_NO_FATAL_FAILURE(bounty_test::request(game, DIALOGUE_SCRIPTED_LINE_3));
        const EvtInstruction &reply = engine->_globalEventMap.instruction(rankEvent, replyStep);
        ASSERT_EQ(reply.opcode, EVENT_ShowMessage);
        EXPECT_EQ(current_npc_text, pNPCTopics.at(reply.data.text_id - 1).pText);
    }
    test.stopTaping();

    EXPECT_EQ(ranks, tape({0, 0, 0}, {38, 38, 38}, {39, 39, 39}, {40, 40, 40}));
    EXPECT_EQ(experience.adjacentDeltas(), tape({40000, 40000, 40000}, {80000, 80000, 80000}, {1200000, 1200000, 1200000}));
    EXPECT_EQ(novice, tape(false, true, false));
    EXPECT_EQ(journeyman, tape(false, true, false));
    EXPECT_EQ(master, tape(false, true));
    EXPECT_EQ(topics, tape(std::pair(rankEvent, rankEvent), std::pair(0, 0)));
    EXPECT_EQ(offered, tape(true, false));

    game.goToGame();
    auto text = tapes.drawnTexts();
    test.startTaping();
    game.goToInventory(0);
    game.pressGuiButton("CharacterWindow_Awards");
    game.tick();
    const auto drawn = [&](int award) {
        return std::ranges::any_of(text.back(), [award](const DrawnText &line) {
            return line.text == pAwards[static_cast<AwardId>(award)].pText;
        });
    };
    EXPECT_FALSE(drawn(38));
    EXPECT_FALSE(drawn(39));
    EXPECT_TRUE(drawn(40));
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

GAME_TEST(MM8BountyProfile, DISABLED_WriteProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    const int actorId = beginAttackHunt(game);
    defeatHuntTarget(game, actorId);
    pParty->uNumGold = mm8::currencyStorage(UINT32_MAX - 7);
    pParty->uNumBountiesCollected = mm8::currencyStorage(UINT32_MAX - 3);
    const auto award = static_cast<AwardId>(mm8::bountyRules().nativeAward);
    pParty->pCharacters[0]._achievedAwardsBits.reset(award);
    pParty->pCharacters.rosterAt(1)._achievedAwardsBits.reset(award);
    checkRetainedHunt(false);
    // The actual leave/save/load path writes a pending-hunt autosave and parks the defeated source actor.
    enterAuthoredBountyDungeon(game);
    saveClassProfile(game, true);
    ASSERT_TRUE(retainMM8SessionPacket(*pParty));
    checkRetainedHunt(false);
}

GAME_TEST(MM8BountyProfile, DISABLED_VerifyPendingAutosave) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    engine->config->debug.NoDamage.setValue(true);
    loadClassProfile(game, "autosave.mm8");
    checkRetainedHunt(false);
    EXPECT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out02.odm"));
    EXPECT_TRUE(std::ranges::any_of(pActors, [](const Actor &actor) {
        return actor.monsterInfo.id == pParty->mm8BountyBoards[0].target && actor.aiState == Dead;
    }));
}

GAME_TEST(MM8BountyProfile, DISABLED_ReloadProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    loadClassProfile(game, "save000.mm8");
    checkRetainedHunt(false);
    bounty_test::enterProvider(game, 298);
    bounty_test::request(game);
    checkRetainedHunt(true);
    game.goToGame();
    saveClassProfile(game, false);
    ASSERT_TRUE(ufs->exists("saves/save000.mm8.bak"));
    checkRetainedHunt(true);
}

GAME_TEST(MM8BountyProfile, DISABLED_VerifyRetainedProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    loadClassProfile(game, "save000.mm8");
    checkRetainedHunt(true);
    bounty_test::enterProvider(game, 298);
    bounty_test::request(game);
    EXPECT_EQ(current_npc_text, pNPCTopics[134].pText);
    checkRetainedHunt(true);
}

GAME_TEST(MM8Bounties, DISABLED_AttackHuntCapture) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *stem = std::getenv("MM8_BOUNTY_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    const auto capture = [&](const char *name) {
        const auto path = fmt::format("{}-{}.png", stem, name);
        ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
        writeOffscreenCapture(path.c_str(), drawOffscreenGameFrame(game, true));
    };
    const int actorId = beginAttackHunt(game, true);
    ASSERT_NE(pMovie_Track, nullptr);
    capture("offer");
    defeatHuntTarget(game, actorId);
    // Step back from melee range so the world frame includes the defeated actor and surrounding terrain.
    const Vec3f corpse = pActors[actorId].pos;
    const Vec3f view = corpse + Vec3f(-800, -500, 100);
    const Vec3f aim = corpse - view - Vec3f(0, 0, pParty->eyeLevel);
    const int yaw = std::lround(std::atan2(aim.y, aim.x) * 180 / std::numbers::pi);
    const int pitch = std::clamp<int>(std::lround(std::atan2(aim.z, aim.xy().length()) * 180 / std::numbers::pi), -40, 40);
    game.teleportTo(engine->_currentLoadedMapId, view, yaw, pitch);
    capture("defeated");
    bounty_test::enterProvider(game);
    bounty_test::request(game);
    capture("reward");
    EXPECT_FALSE(pParty->mm8BountyBoards[0].killed);
}

GAME_TEST(MM8Bounties, DISABLED_MonthRolloverCapture) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *stem = std::getenv("MM8_BOUNTY_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    checkNpcBountyCalendar(game, [&](const char *name) {
        ASSERT_NE(pMovie_Track, nullptr);
        const auto path = fmt::format("{}-{}.png", stem, name);
        ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
        writeOffscreenCapture(path.c_str(), drawOffscreenGameFrame(game, true));
    });
}
