#include <array>
#include <cstdlib>
#include <optional>
#include <string>

#include "Testing/Game/GameTest.h"
#include "MM8StolenRecoveryTestHelpers.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/SpellFxRenderer.h"
#include "Engine/Tables/IconFrameTable.h"
#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8Skills.h"
#include "GUI/UI/UICharacter.h"
#include "GUI/UI/ItemGrid.h"
#include "GUI/UI/MM8SkillScreen.h"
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

GAME_TEST(MM8StolenRecovery, SuccessfulTheftUsesTheMM8StarCue) {
    // A monster that stole a party item played MM7's metal clash in MM8.
    auto &fix = engine->config->gameplay.FixMM8BreakAndStealSound;
    ASSERT_TRUE(fix.value());
    MM_AT_SCOPE_EXIT(fix.setValue(true));
    const int id = stolen_test::create(game);
    auto sounds = tapes.sounds();
    auto itemsStolen = tapes.custom([id] {
        return (pActors[id].items[0].itemId != ITEM_NULL) + (pActors[id].items[1].itemId != ITEM_NULL);
    });
    auto packSize = tapes.custom([] {
        return static_cast<int>(std::ranges::distance(pParty->pCharacters[0].inventory.entries()));
    });
    test.startTaping();
    game.tick();
    ASSERT_EQ(itemsStolen, tape(0));
    for (int total : {1, 2}) {
        fix.setValue(total == 1);
        for (int frame = 0; frame < 1800 && itemsStolen.back() < total; ++frame)
            game.tick(); // The thief closes in and lands a melee attack.
        ASSERT_EQ(itemsStolen.back(), total);
    }
    test.stopTaping();

    const SoundId star = static_cast<SoundId>(155);
    AccessibleVector<SoundId> theftCues;
    for (SoundId sound : sounds.flatten())
        if (sound == star || sound == SOUND_metal_vs_metal03h)
            theftCues.push_back(sound);
    EXPECT_EQ(theftCues, tape(star, SOUND_metal_vs_metal03h));
    EXPECT_EQ(itemsStolen, tape(0, 1, 2));
    EXPECT_EQ(packSize, tape(4, 3, 2));
}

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


GAME_TEST(MM8StolenRecovery, ActualAiCandidateDomainsKeepEquippedCursorAndInactiveOwnersDistinctFromNonregularItems) {
    const int id = stolen_test::create(game);
    auto &hero = pParty->pCharacters[0];
    hero.classType = CLASS_MM8_KNIGHT;
    hero.mm8ClassForm.reset();
    hero.mm8Appearance.reset();
    hero.uCurrentFace = 0;
    hero.setSkillValue(SKILL_SWORD, CombinedSkillValue::novice());
    GameUI_ReloadPlayerPortraits(0, 0);
    engine->config->gameplay.FixMM8StolenItemRecovery.setValue(true);
    const auto context = mm8::liveInventoryContext();
    auto specials = tapes.specialAttacks();
    int rows = 0;
    for (int role : {0, 1, 2, 3, 4}) { // Ordinary bag, ordinary equipped, empty, Artifact, quest item.
        SCOPED_TRACE(role);
        pParty->takeHoldingItem();
        // Quiesce only the attack source during row setup, then let real recovery expire before opening inventory.
        pActors[id].aiState = Removed;
        game.goToGame();
        for (int frame = 0; frame < 600 && hero.timeToRecovery > 0_ticks; ++frame)
            game.tick();
        ASSERT_EQ(hero.timeToRecovery, 0_ticks);
        game.goToInventory(0);
        hero.inventory.clear();
        pActors[id].items[0] = Item();
        pActors[id].items[1] = Item(); // Declared empty thief capacity for each independent real-hit row.
        auto &inactive = pParty->pCharacters.rosterAt(7);
        inactive.inventory.clear();
        ASSERT_FALSE(pParty->pCharacters.activeIndexForRoster(7));
        ASSERT_TRUE(inactive.inventory.tryAdd(stolen_test::physical(3)));
        const auto inactiveBefore = ore_test::ownedItems(*pParty)[7];
        pParty->setHoldingItem(stolen_test::physical(2));
        const auto held = ore_test::nativeItem(pParty->pPickedItem);
        const auto number = role < 2 ? 1 : role == 3 ? 500 : 617;
        if (role != 2) {
            Item item;
            mm8::setItemIdIntoNull(&item, static_cast<ItemId>(number), std::to_underlying(ITEM_IDENTIFIED));
            item.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 0xA3);
            item.mm8RawRecord->setRawByte(MM8ItemByte::OWNER, 13);
            ASSERT_TRUE(hero.inventory.tryAdd(item));
        }
        if (role == 1) {
            // Temporarily park the independent cursor witness through normal portrait transfer, then equip.
            game.pressGuiButton("Game_Character1");
            game.tick();
            ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
            const auto bag = hero.inventory.find(static_cast<ItemId>(1));
            game.pressAndReleaseButton(BUTTON_LEFT, characterInventoryGridOrigin(GameTitle::MM8) +
                bag.geometry().topLeft() * 32 + Pointi(16, 16));
            game.tick();
            ASSERT_EQ(pParty->pPickedItem.itemId, static_cast<ItemId>(1));
            game.pressAndReleaseButton(BUTTON_LEFT, {540, 180});
            game.tick();
            ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
            ASSERT_TRUE(hero.inventory.entry(ITEM_SLOT_MAIN_HAND));
            const auto parked = hero.inventory.find(static_cast<ItemId>(2));
            ASSERT_TRUE(parked);
            game.pressAndReleaseButton(BUTTON_LEFT, characterInventoryGridOrigin(GameTitle::MM8) +
                parked.geometry().topLeft() * 32 + Pointi(16, 16));
            game.tick();
            ASSERT_EQ(pParty->pPickedItem.itemId, static_cast<ItemId>(2));
        }
        const auto before = ore_test::ownedItems(*pParty);
        const auto source = role != 2 ? std::optional(ore_test::nativeItem(*hero.inventory.find(static_cast<ItemId>(number)))) : std::nullopt;
        const int health = hero.health;
        const size_t attempts = specials.flatten().size();
        pActors[id].aiState = Standing;
        pActors[id].currentActionTime = 0_ticks;
        pActors[id].currentActionLength = 0_ticks;
        pActors[id].UpdateAnimation(); // Declared active source restored before every observed real AI attempt.
        test.startTaping();
        game.goToGame();
        for (int frame = 0; frame < 1800 && specials.flatten().size() == attempts; ++frame)
            game.tick();
        ASSERT_GT(specials.flatten().size(), attempts);
        EXPECT_EQ(specials.flatten().back(), SPECIAL_ATTACK_STEAL);
        ASSERT_LT(hero.health, health);
        test.stopTaping();
        EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), held);
        EXPECT_EQ(ore_test::ownedItems(*pParty)[7], inactiveBefore);
        if (role < 2) {
            ASSERT_TRUE(source);
            EXPECT_EQ(ore_test::nativeItem(pActors[id].items[0]), *source);
            EXPECT_EQ(pActors[id].items[1].itemId, ITEM_NULL);
            EXPECT_FALSE(hero.inventory.find(static_cast<ItemId>(1)));
            auto after = ore_test::ownedItems(*pParty);
            auto expected = before;
            const auto position = std::ranges::find(expected[0], *source);
            ASSERT_NE(position, expected[0].end());
            expected[0].erase(position);
            EXPECT_EQ(after, expected);
        } else {
            EXPECT_EQ(pActors[id].items[0].itemId, ITEM_NULL);
            EXPECT_EQ(pActors[id].items[1].itemId, ITEM_NULL);
            EXPECT_EQ(ore_test::ownedItems(*pParty), before);
        }
        ++rows;
    }
    EXPECT_EQ(rows, 5);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_ai_theft_candidate_domain_rows", rows);
}

GAME_TEST(MM8StolenRecovery, OriginalStealingCeilingsAndNativeVisibleRowsKeepPlayerTheftUnavailableWithoutForgedSkills) {
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_EQ(mm8::engineSkill(36), SKILL_STEALING);
    for (int native = 0; native < 16; ++native)
        EXPECT_EQ(mm8::executable().u8(0x4FFD24 + native * 39 + 36), 0) << native;
    EXPECT_EQ(mm8SkillPurchaseLimit(SKILL_STEALING), 0);
    for (auto group : {CharacterSkillGroup::Weapons, CharacterSkillGroup::Magic, CharacterSkillGroup::Armor, CharacterSkillGroup::Misc})
        EXPECT_FALSE(std::ranges::contains(characterSkillGroup(GameTitle::MM8, group), SKILL_STEALING));
    for (auto &body : pParty->pCharacters) {
        EXPECT_FALSE(body.getSkillValue(SKILL_STEALING));
        EXPECT_FALSE(body.CanSteal());
    }
    testing::Test::RecordProperty("initialized_games", 1);
}
