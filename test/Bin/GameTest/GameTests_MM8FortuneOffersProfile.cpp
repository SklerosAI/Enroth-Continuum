#include <algorithm>
#include <array>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "BookshelfForTest.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/MM8/MM8Currency.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8SessionRestore.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8ForkState.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Snapshots/MM8SessionHeader.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "Engine/Timer.h"
#include "Engine/Tables/MapTable.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/UI/MM8FortunesTurn.h"
#include "GUI/UI/UIMonsterLoot.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Utility/Exception.h"
#include "Utility/Math/TrigLut.h"
#include "Utility/ScopeGuard.h"

namespace {
MM8ForkState forkOf(const Party &party) {
    auto result = captureMM8ForkState(party, MM8ForkContext(GameTitle::MM8, party.pCharacters.mm8Bindings()));
    std::ranges::sort(result.characters, {}, &MM8ForkCharacterState::instanceId);
    return result;
}

std::unique_ptr<MM8StagedSession> saved(std::string_view name) {
    const auto profile = mm8::startupSessionProfile();
    if (!profile)
        throw Exception("Fortune offers require an admitted disposable native profile");
    auto candidate = mm8::readSessionFile(GameTitle::MM8, *profile, name, engine->_mm8SessionResources->view());
    if (!candidate || candidate->fromBackup)
        throw Exception("Fortune offers require their valid primary checkpoint");
    return std::move(candidate->session);
}

std::pair<std::string, mm8::FortuneOffer> offerOf(const Party &party, mm8::FortuneSource kind) {
    for (const auto &[key, offer] : party.mm8Fortune.offers)
        if (offer.kind == kind)
            return {key, offer};
    throw Exception("Fortune offer checkpoint lacks its expected native source");
}

MM8ItemRecord nativeItem(const Item &item) {
    if (!item.mm8RawRecord)
        return captureMM8DefaultNullItem(item);
    return captureMM8WorldItem(item, mm8::liveInventoryContext());
}

std::vector<MM8ItemRecord> ownedItems(const Party &party) {
    std::vector<MM8ItemRecord> result;
    for (const auto entry : party.pCharacters[0].inventory.entries())
        result.push_back(nativeItem(*entry));
    return result;
}

GUIWindow_MonsterLoot *popup() {
    for (GUIWindow *window : lWindowList)
        if (auto *result = dynamic_cast<GUIWindow_MonsterLoot *>(window))
            return result;
    return nullptr;
}

void loadOffers(EngineController &game, std::string_view name, const MM8StagedSession &expected) {
    bool observed = false;
    MM_AT_SCOPE_EXIT(mm8::testing::setRestorePreEventCheckpoint({}));
    game.runGameRoutine([&] {
        mm8::testing::setRestorePreEventCheckpoint([&] {
            EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), expected.rng());
            EXPECT_EQ(forkOf(*pParty), forkOf(expected.party()));
            EXPECT_EQ(pParty->uNumGold, expected.party().uNumGold);
            EXPECT_EQ(nativeItem(pParty->pPickedItem), nativeItem(expected.party().pPickedItem));
            EXPECT_EQ(ownedItems(*pParty), ownedItems(expected.party()));
            EXPECT_EQ(pParty->mm8GeneratedArtifacts, expected.party().mm8GeneratedArtifacts);
            if (expected.indoorDelta()) {
                EXPECT_EQ(engine->_persistentVariables.mapVars, expected.indoorDelta()->eventVariables.mapVars);
                EXPECT_EQ(pActors.size(), expected.indoorDelta()->actors.size());
            } else {
                ASSERT_NE(expected.outdoorDelta(), nullptr);
                EXPECT_EQ(engine->_persistentVariables.mapVars, expected.outdoorDelta()->eventVariables.mapVars);
                ASSERT_EQ(pActors.size(), expected.outdoorDelta()->actors.size());
                for (size_t index = 0; index < pActors.size(); ++index)
                    EXPECT_EQ(std::to_underlying(pActors[index].aiState), expected.outdoorDelta()->actors[index].aiState);
            }
            observed = true;
        });
    });
    loadClassProfile(game, name);
    ASSERT_TRUE(observed);
    EXPECT_EQ(forkOf(*pParty), forkOf(expected.party()));
    EXPECT_EQ(nativeItem(pParty->pPickedItem), nativeItem(expected.party().pPickedItem));
    EXPECT_EQ(ownedItems(*pParty), ownedItems(expected.party()));
}

void activateReadyMember(EngineController &game) {
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_TRUE(pParty->pCharacters[0].CanAct());
    // Combat can leave the sole hero recovering and Escape then leaves no active member. Corpse looting
    // still works in that state, but native face events require an active party member before they run.
    for (int frame = 0; frame < 1000 && pParty->pCharacters[0].timeToRecovery > 0_ticks; ++frame)
        game.tick();
    ASSERT_EQ(pParty->pCharacters[0].timeToRecovery, 0_ticks);
    // An already-active member's digit opens the character window; only an inactive member needs selection.
    if (!pParty->hasActiveCharacter() || pParty->activeCharacterIndex() != 0) {
        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
        game.tick();
    }
    ASSERT_TRUE(pParty->hasActiveCharacter());
    ASSERT_EQ(pParty->activeCharacterIndex(), 0);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

void openShelf(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(activateReadyMember(game));
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("d09.blv"));
    ASSERT_TRUE(bookshelf_test::pointAtBookshelf(game, 452));
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(2);
}

void holdNothing(EngineController &game) {
    if (pParty->pPickedItem.itemId != ITEM_NULL) {
        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
        game.tick();
    }
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
}

void clickCorpse(EngineController &game, int actor, bool isolate = false) {
    ASSERT_GE(actor, 0);
    ASSERT_LT(actor, pActors.size());
    ASSERT_EQ(pActors[actor].aiState, Dead);
    game.teleportTo(engine->_currentLoadedMapId, pActors[actor].pos - Vec3f(300, 0, 0), 0);
    const bool paused = gameTimer->isPaused();
    if (isolate)
        gameTimer->setPaused(true); // Exclude unrelated AI/gameplay draws only in the disabled/no-popup process.
    game.pointMouseAtActor(actor);
    const auto random = application->component<EngineRandomComponent>()->captureGameplayState();
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    if (isolate) {
        EXPECT_FALSE(monsterLootPopupOpen());
        EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), random);
        gameTimer->setPaused(paused);
    }
}

void quicksave(EngineController &game) {
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    for (int frame = 0; frame < 16 && !ufs->exists("saves/quicksave0.mm8"); ++frame)
        game.tick();
    ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
}
} // namespace

GAME_TEST(MM8FortuneOffersProfile, DISABLED_WriteProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_TRUE(mm8::mods::monsterLootRerollEnabled(GameTitle::MM8));
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    engine->config->debug.NoDamage.setValue(true);
    for (Actor &actor : pActors)
        actor.aiState = Removed;
    const Vec3f forward(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    Actor *actor = game.spawnMonster(pParty->pos + forward * 400, static_cast<MonsterId>(4), SPAWN_DUMMY);
    ASSERT_NE(actor, nullptr);
    const int corpse = actor->id;
    actor->hp = 1;
    actor->attributes &= ~ACTOR_HAS_ITEM;
    actor->carriedItemId = ITEM_NULL;
    for (Item &item : actor->items)
        item.Reset();
    actor->monsterInfo.goldDiceRolls = 2;
    actor->monsterInfo.goldDiceSides = 6;
    actor->monsterInfo.treasureDropChance = 100;
    actor->monsterInfo.treasureLevel = ITEM_TREASURE_LEVEL_5;
    actor->monsterInfo.treasureType = RANDOM_ITEM_ANY;
    for (int frame = 0; frame < 300 && !pActors[corpse].IsNotAlive(); ++frame) {
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
    }
    for (int frame = 0; frame < 100 && pActors[corpse].aiState != Dead; ++frame)
        game.tick();
    ASSERT_NO_FATAL_FAILURE(clickCorpse(game, corpse));
    ASSERT_NE(popup(), nullptr);
    ASSERT_EQ(popup()->kind(), GUIWindow_MonsterLoot::Kind::Monster);
    const auto pendingCorpse = offerOf(*pParty, mm8::FortuneSource::Corpse);
    const auto gold = pParty->uNumGold;
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_FALSE(monsterLootPopupOpen());
    ASSERT_NO_FATAL_FAILURE(activateReadyMember(game));
    ASSERT_TRUE(otherLootRerollSwitchedOn());
    // Debug teleport changes maps without the ordinary departure save/park transaction. Perform that actual
    // production boundary first: dynamic actor slots (also used by native summons) must remain in the delta.
    game.runGameRoutine([] { autoSave(); });
    const auto departure = saved("autosave.mm8");
    ASSERT_NE(departure->outdoorDelta(), nullptr);
    ASSERT_LT(corpse, departure->outdoorDelta()->actors.size());
    EXPECT_EQ(departure->outdoorDelta()->actors[corpse].aiState, std::to_underlying(Dead));
    EXPECT_EQ(offerOf(departure->party(), mm8::FortuneSource::Corpse), pendingCorpse);
    EXPECT_EQ(departure->party().uNumGold, gold);
    game.teleportTo(pMapTable->GetMapInfo("d09.blv"), Vec3f(), 0); // Explicit destination fixture, after real native parking.
    ASSERT_TRUE(bookshelf_test::pointAtBookshelf(game, 452));
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(engine->_persistentVariables.mapVars[52], 0);
    {
        bookshelf_test::ScopedBookshelfRng random({3, 0, 0}); // Declared native outer/book/exhaustion choices, not a forged reward.
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick(2);
        ASSERT_TRUE(random.consumed()) << "Native RNG bounds: " << ::testing::PrintToString(random.bounds());
    }
    ASSERT_NE(popup(), nullptr);
    ASSERT_EQ(popup()->kind(), GUIWindow_MonsterLoot::Kind::Clicked);
    ASSERT_EQ(engine->_persistentVariables.mapVars[52], 1);
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_EQ(pParty->mm8Fortune.offers.at(pendingCorpse.first), pendingCorpse.second);
    EXPECT_EQ(pParty->uNumGold, gold);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    const auto fork = forkOf(*pParty);
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
    const auto checkpoint = saved("save000.mm8");
    ASSERT_NE(checkpoint->indoorDelta(), nullptr);
    EXPECT_EQ(checkpoint->indoorDelta()->eventVariables.mapVars[52], 1);
    EXPECT_EQ(forkOf(checkpoint->party()), fork);
    EXPECT_EQ(checkpoint->party().uNumGold, gold);
    EXPECT_EQ(offerOf(checkpoint->party(), mm8::FortuneSource::Corpse), pendingCorpse);
    EXPECT_FALSE(offerOf(checkpoint->party(), mm8::FortuneSource::Bookshelf).second.consumed);
}

GAME_TEST(MM8FortuneOffersProfile, DISABLED_VerifyDisabledProfile) {
    ASSERT_FALSE(mm8::mods::monsterLootRerollEnabled(GameTitle::MM8));
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto checkpoint = saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(loadOffers(game, "save000.mm8", *checkpoint));
    ASSERT_NO_FATAL_FAILURE(activateReadyMember(game));
    const auto fork = forkOf(*pParty);
    const bool paused = gameTimer->isPaused();
    gameTimer->setPaused(true);
    ASSERT_TRUE(bookshelf_test::pointAtBookshelf(game, 452));
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    const auto random = application->component<EngineRandomComponent>()->captureGameplayState();
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(2);
    EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), random);
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_EQ(engine->_persistentVariables.mapVars[52], 1);
    EXPECT_EQ(forkOf(*pParty), fork);
    gameTimer->setPaused(paused);
    const auto corpse = offerOf(*pParty, mm8::FortuneSource::Corpse);
    game.teleportTo(pMapTable->GetMapInfo(corpse.second.mapName), Vec3f(), 0);
    const int actor = Pid::fromPacked(corpse.second.objectPid).id();
    const auto gold = pParty->uNumGold;
    ASSERT_NO_FATAL_FAILURE(clickCorpse(game, actor, true));
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_EQ(pParty->uNumGold, gold);
    EXPECT_EQ(forkOf(*pParty), fork);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8FortuneOffersProfile, DISABLED_ContinueProfile) {
    ASSERT_TRUE(mm8::mods::monsterLootRerollEnabled(GameTitle::MM8));
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto checkpoint = saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(loadOffers(game, "save000.mm8", *checkpoint));
    const auto book = offerOf(*pParty, mm8::FortuneSource::Bookshelf);
    ASSERT_NO_FATAL_FAILURE(openShelf(game));
    ASSERT_NE(popup(), nullptr);
    EXPECT_EQ(pParty->mm8Fortune.offers.at(book.first), book.second);
    EXPECT_EQ(engine->_persistentVariables.mapVars[52], 1);
    const auto shelfRandom = application->component<EngineRandomComponent>()->captureGameplayState();
    const auto shelfArtifacts = pParty->mm8GeneratedArtifacts;
    game.pressGuiButton("MonsterLoot_Reroll");
    game.tick();
    EXPECT_NE(application->component<EngineRandomComponent>()->captureGameplayState(), shelfRandom);
    EXPECT_EQ(pParty->mm8GeneratedArtifacts, shelfArtifacts);
    const auto acceptedBook = pParty->mm8Fortune.offers.at(book.first);
    EXPECT_FALSE(acceptedBook.consumed);
    ASSERT_FALSE(acceptedBook.bookshelfChoices.empty());
    EXPECT_NE(std::ranges::find(acceptedBook.bookshelfChoices,
        static_cast<int32_t>(acceptedBook.currentOffer.rawDword(MM8ItemDword::NUMBER))), acceptedBook.bookshelfChoices.end());
    EXPECT_EQ(acceptedBook.bookshelfChoices, book.second.bookshelfChoices);
    const auto booksBefore = std::ranges::count(ownedItems(*pParty), acceptedBook.currentOffer);
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    EXPECT_TRUE(pParty->mm8Fortune.offers.at(book.first).consumed);
    EXPECT_EQ(nativeItem(pParty->pPickedItem), acceptedBook.currentOffer);
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_MONSTER_LOOT_Take, 0, 0);
    game.tick(); // A duplicate Take cannot create another cursor or inventory owner.
    EXPECT_EQ(nativeItem(pParty->pPickedItem), acceptedBook.currentOffer);
    EXPECT_EQ(std::ranges::count(ownedItems(*pParty), acceptedBook.currentOffer), booksBefore);
    ASSERT_NO_FATAL_FAILURE(holdNothing(game));
    EXPECT_EQ(std::ranges::count(ownedItems(*pParty), acceptedBook.currentOffer), booksBefore + 1);
    const auto corpse = offerOf(*pParty, mm8::FortuneSource::Corpse);
    game.teleportTo(pMapTable->GetMapInfo(corpse.second.mapName), Vec3f(), 0);
    const int actor = Pid::fromPacked(corpse.second.objectPid).id();
    ASSERT_NO_FATAL_FAILURE(clickCorpse(game, actor));
    ASSERT_NE(popup(), nullptr);
    EXPECT_EQ(pParty->mm8Fortune.offers.at(corpse.first), corpse.second);
    const auto random = application->component<EngineRandomComponent>()->captureGameplayState();
    const auto artifacts = pParty->mm8GeneratedArtifacts;
    game.pressGuiButton("MonsterLoot_Reroll");
    game.tick();
    EXPECT_NE(application->component<EngineRandomComponent>()->captureGameplayState(), random);
    EXPECT_EQ(pParty->mm8GeneratedArtifacts, artifacts);
    const auto accepted = pParty->mm8Fortune.offers.at(corpse.first);
    ASSERT_NE(accepted.currentOffer.rawDword(MM8ItemDword::NUMBER), 0u);
    const auto corpseItemsBefore = std::ranges::count(ownedItems(*pParty), accepted.currentOffer);
    const auto gold = pParty->uNumGold;
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_MONSTER_LOOT_Take, 0, 0);
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_MONSTER_LOOT_Take, 0, 0);
    game.tick();
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_EQ(pActors[actor].aiState, Removed);
    EXPECT_FALSE(pParty->mm8Fortune.offers.contains(corpse.first));
    EXPECT_EQ(mm8::currencyBits(pParty->uNumGold), mm8::currencyBits(gold) + accepted.gold);
    EXPECT_EQ(nativeItem(pParty->pPickedItem), accepted.currentOffer);
    EXPECT_EQ(std::ranges::count(ownedItems(*pParty), accepted.currentOffer), corpseItemsBefore);
    ASSERT_NO_FATAL_FAILURE(holdNothing(game));
    EXPECT_EQ(std::ranges::count(ownedItems(*pParty), accepted.currentOffer), corpseItemsBefore + 1);
    const auto claimedItems = ownedItems(*pParty);
    const auto claimed = forkOf(*pParty);
    ASSERT_NO_FATAL_FAILURE(quicksave(game));
    const auto quick = saved("quicksave0.mm8");
    EXPECT_EQ(forkOf(quick->party()), claimed);
    EXPECT_EQ(ownedItems(quick->party()), claimedItems);
    EXPECT_EQ(nativeItem(quick->party().pPickedItem), nativeItem(pParty->pPickedItem));
    ASSERT_NE(quick->outdoorDelta(), nullptr);
    ASSERT_LT(actor, quick->outdoorDelta()->actors.size());
    EXPECT_EQ(quick->outdoorDelta()->actors[actor].aiState, std::to_underlying(Removed));
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
}

GAME_TEST(MM8FortuneOffersProfile, DISABLED_VerifyRetainedProfile) {
    ASSERT_TRUE(mm8::mods::monsterLootRerollEnabled(GameTitle::MM8));
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto quickBytes = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    const auto first = saved("save000.mm8");
    const auto quick = saved("quicksave0.mm8");
    const auto corpse = offerOf(first->party(), mm8::FortuneSource::Corpse);
    const auto book = offerOf(first->party(), mm8::FortuneSource::Bookshelf);
    ASSERT_NO_FATAL_FAILURE(loadOffers(game, "quicksave0.mm8", *quick));
    const int actor = Pid::fromPacked(corpse.second.objectPid).id();
    ASSERT_EQ(pActors.at(actor).aiState, Removed);
    EXPECT_FALSE(pParty->mm8Fortune.offers.contains(corpse.first));
    EXPECT_TRUE(pParty->mm8Fortune.offers.at(book.first).consumed);
    const auto retainedItems = ownedItems(*pParty);
    EXPECT_EQ(retainedItems.size(), ownedItems(first->party()).size() + 2);
    const auto gold = pParty->uNumGold;
    game.runGameRoutine([&] { pActors[actor].LootActor(); }); // Stale owner input remains inert after fresh native publication.
    EXPECT_EQ(pParty->uNumGold, gold);
    EXPECT_FALSE(monsterLootPopupOpen());
    game.teleportTo(pMapTable->GetMapInfo("d09.blv"), Vec3f(), 0);
    ASSERT_NO_FATAL_FAILURE(activateReadyMember(game));
    ASSERT_EQ(engine->_persistentVariables.mapVars[52], 1);
    const auto fork = forkOf(*pParty);
    const bool paused = gameTimer->isPaused();
    MM_AT_SCOPE_EXIT(gameTimer->setPaused(paused));
    gameTimer->setPaused(true);
    ASSERT_TRUE(bookshelf_test::pointAtBookshelf(game, 452));
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    const auto random = application->component<EngineRandomComponent>()->captureGameplayState();
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(2);
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), random);
    EXPECT_EQ(forkOf(*pParty), fork);
    EXPECT_EQ(engine->_persistentVariables.mapVars[52], 1);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quickBytes.str());
    EXPECT_EQ(ownedItems(*pParty), retainedItems);
    EXPECT_EQ(nativeItem(pParty->pPickedItem), nativeItem(quick->party().pPickedItem));
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}
