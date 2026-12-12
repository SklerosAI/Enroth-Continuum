#include <array>
#include <cstdlib>
#include <optional>
#include <string>

#include "Testing/Game/GameTest.h"
#include "MM8StolenRecoveryTestHelpers.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/SpellFxRenderer.h"
#include "Engine/Tables/IconFrameTable.h"
#include "Library/Platform/Application/PlatformApplication.h"

namespace {
struct StolenAcquisitionMods {
    static constexpr std::array names = {"ENROTH_MM8_MONSTER_LOOT_REROLL", "ENROTH_MM8_ALL_ARTIFACTS"};
    std::array<std::optional<std::string>, names.size()> previous;
    StolenAcquisitionMods() {
        for (size_t index = 0; index < names.size(); ++index) {
            if (const char *value = std::getenv(names[index]))
                previous[index] = value;
            ::setenv(names[index], "1", 1);
        }
    }
    ~StolenAcquisitionMods() {
        for (size_t index = 0; index < names.size(); ++index) {
            if (previous[index])
                ::setenv(names[index], previous[index]->c_str(), 1);
            else
                ::unsetenv(names[index]);
        }
    }
};
} // namespace

GAME_TEST(MM8StolenRecovery, FullThiefKeepsNativeCandidateAndSaveDrawsButCorrectedFeedbackRequiresATransfer) {
    const bool oldFix = engine->config->gameplay.FixMM8StolenItemRecovery.value();
    auto *random = application->component<EngineRandomComponent>();
    const auto original = random->captureGameplayState();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8StolenItemRecovery.setValue(oldFix);
        random->setType(original.type); random->restoreGameplayState(original));
    std::array<GameplayRandomState, 2> end;
    for (int branch = 0; branch < 2; ++branch) {
        const bool fixed = branch == 1;
        SCOPED_TRACE(fixed);
        game.goToMainMenu();
        test.prepareForNextTest();
        engine->config->gameplay.FixMM8StolenItemRecovery.setValue(fixed);
        const int id = stolen_test::create(game);
        ASSERT_NO_FATAL_FAILURE(stolen_test::stealTwo(game, id));
        const auto held0 = ore_test::nativeItem(pActors[id].items[0]);
        const auto held1 = ore_test::nativeItem(pActors[id].items[1]);
        const auto bags = ore_test::ownedItems(*pParty);
        const int health = pParty->pCharacters[0].health;
        auto speech = tapes.speeches();
        auto specials = tapes.specialAttacks();
        // Clear only prior presentation feedback as a declared failure-witness prerequisite. The third real
        // hit must publish a new animation off, while corrected full slots leave this empty state alone.
        engine->spell_fx_renedrer->pCharacterBuffs[0] = PlayerBuffAnim{};
        engine->spell_fx_renedrer->pCharacterBuffs[0].uSpellIconID = -777; // Not rendered: bRender remains false until a genuine new request.
        const int diseaseIcon = pIconsFrameTable->animationId("zapp");
        ASSERT_GE(diseaseIcon, 0);
        random->setType(RANDOM_ENGINE_SEQUENTIAL);
        random->restoreGameplayState({RANDOM_ENGINE_SEQUENTIAL, {}, 1234});
        test.startTaping();
        for (int frame = 0; frame < 600 && !specials.flatten().contains(SPECIAL_ATTACK_STEAL); ++frame)
            game.tick(); // Actual next physical hit, then native special-attack dispatch and saving throw.
        ASSERT_TRUE(specials.flatten().contains(SPECIAL_ATTACK_STEAL));
        ASSERT_LT(pParty->pCharacters[0].health, health);
        end[branch] = random->captureGameplayState();
        EXPECT_EQ(speech.flatten().contains(SPEECH_ITEM_BROKEN), !fixed);
        EXPECT_EQ(engine->spell_fx_renedrer->pCharacterBuffs[0].uSpellIconID, fixed ? -777 : diseaseIcon); // Request, not a visual/heard claim.
        EXPECT_EQ(ore_test::ownedItems(*pParty), bags);
        EXPECT_EQ(ore_test::nativeItem(pActors[id].items[0]), held0);
        EXPECT_EQ(ore_test::nativeItem(pActors[id].items[1]), held1);
        test.stopTaping();
    }
    EXPECT_EQ(end[0], end[1]); // Moving the full-slot refusal before candidate/save RNG would fail this witness.
}

GAME_TEST(MM8StolenRecovery, EarnedStolenOnlyCorpseReportsFirstSlotAndCursorFallbackDoesNotEnableExtraLoot) {
    StolenAcquisitionMods mods; // Explicit acquisition-mode fixture; preserve both incoming startup flag values.
    const bool oldFix = engine->config->gameplay.FixMM8StolenItemRecovery.value();
    const bool oldFortune = engine->config->gameplay.MM8MonsterLootRerollInGame.value();
    auto *random = application->component<EngineRandomComponent>();
    const auto original = random->captureGameplayState();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8StolenItemRecovery.setValue(oldFix);
        engine->config->gameplay.MM8MonsterLootRerollInGame.setValue(oldFortune);
        random->setType(original.type); random->restoreGameplayState(original));
    for (bool fixed : {false, true}) {
        SCOPED_TRACE(fixed);
        game.goToMainMenu();
        test.prepareForNextTest();
        engine->config->gameplay.FixMM8StolenItemRecovery.setValue(fixed);
        ASSERT_TRUE(mm8::mods::monsterLootRerollEnabled(GameTitle::MM8));
        ASSERT_TRUE(mm8::mods::allArtifactsEnabled(GameTitle::MM8));
        engine->config->gameplay.MM8MonsterLootRerollInGame.setValue(true);
        const int id = stolen_test::create(game);
        ASSERT_NO_FATAL_FAILURE(stolen_test::stealTwo(game, id));
        const auto first = ore_test::nativeItem(pActors[id].items[0]);
        const auto second = ore_test::nativeItem(pActors[id].items[1]);
        const std::string name = pItemTable->items[pActors[id].items[0].itemId].unidentifiedName;
        ASSERT_NO_FATAL_FAILURE(stolen_test::kill(game, id));
        ASSERT_NO_FATAL_FAILURE(stolen_test::fillBag());
        const auto gold = pParty->GetGold();
        mm8::initializeArtifactCollection(pParty); // Declared legitimate physical-owner adoption, never a claimed stolen-artifact receipt.
        ASSERT_TRUE(pParty->mm8ArtifactCollection.initialized);
        const auto generated = pParty->mm8GeneratedArtifacts;
        const auto collected = pParty->mm8ArtifactCollection;
        engine->_statusBar->clearAll(); // Presentation baseline only; observe the new recovery report, not an older item's name.
        auto status = tapes.statusBar();
        test.startTaping();
        ASSERT_NO_FATAL_FAILURE(stolen_test::take(game, id));
        EXPECT_EQ(pActors[id].aiState, fixed ? Removed : Dead);
        EXPECT_EQ(random->captureGameplayState().type, RANDOM_ENGINE_SEQUENTIAL);
        EXPECT_EQ(random->captureGameplayState().sequentialState, fixed ? 98u : 99u);
        EXPECT_EQ(pActors[id].items[0].itemId, ITEM_NULL);
        EXPECT_EQ(pActors[id].items[1].itemId, ITEM_NULL);
        EXPECT_EQ(stolen_test::owned(first), 1);
        EXPECT_EQ(stolen_test::owned(second), 1);
        EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), second);
        EXPECT_EQ(pParty->GetGold(), gold);
        EXPECT_EQ(pParty->mm8GeneratedArtifacts, generated);
        EXPECT_EQ(pParty->mm8ArtifactCollection, collected);
        EXPECT_EQ(std::ranges::any_of(status, [&](const std::string &text) { return text.find(name) != std::string::npos; }), fixed);
        test.stopTaping();
        if (fixed) {
            const auto rng = application->component<EngineRandomComponent>()->captureGameplayState();
            game.runGameRoutine([&] { pActors[id].LootActor(); }); // Explicit stale queued-call refusal witness after real UI claim.
            EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), rng);
            EXPECT_EQ(stolen_test::owned(first), 1);
            EXPECT_EQ(stolen_test::owned(second), 1);
        }
    }
}
