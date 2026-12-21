#include <cstring>

#include "Testing/Game/GameTest.h"
#include "Utility/ScopeGuard.h"
#include "MM8ItemContinuationTestHelpers.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Data/MapData.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "GUI/UI/UICharacter.h"

namespace it = item_continuation_test;

static void expectNativeSelectorActor(int family) {
    const bool oldClubsGeneration = engine->config->gameplay.FixMM8ClubsGeneration.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8ClubsGeneration.setValue(oldClubsGeneration));
    engine->config->gameplay.FixMM8ClubsGeneration.setValue(false);
    const auto source = std::ranges::find_if(pActors, [family](const Actor &actor) {
        return actor.aiState != Removed && actor.monsterInfo.treasureType == static_cast<RandomItemType>(family);
    });
    ASSERT_NE(source, pActors.end());
    EXPECT_EQ(source->monsterInfo.treasureLevel, ITEM_TREASURE_LEVEL_1);
    Item item;
    pItemTable->generateItem(source->monsterInfo.treasureLevel, source->monsterInfo.treasureType, &item);
    if (family == 47)
        EXPECT_EQ(item.type(), ITEM_TYPE_GEM);
    else
        EXPECT_EQ(item.itemId, static_cast<ItemId>(1));
    EXPECT_TRUE(item.mm8RawRecord);
    EXPECT_EQ(item.mm8RawRecord->rawDword(MM8ItemDword::NUMBER), std::to_underlying(item.itemId));
}

static void expectNativeLevelSevenScrollActor() {
    const auto source = std::ranges::find_if(pActors, [](const Actor &actor) {
        return actor.aiState != Removed && actor.monsterInfo.id == static_cast<MonsterId>(108);
    });
    ASSERT_NE(source, pActors.end());
    EXPECT_EQ(source->monsterInfo.goldDiceRolls, 10);
    EXPECT_EQ(source->monsterInfo.goldDiceSides, 10);
    EXPECT_EQ(source->monsterInfo.treasureDropChance, 35);
    ASSERT_EQ(source->monsterInfo.treasureLevel, ITEM_TREASURE_LEVEL_7);
    ASSERT_EQ(source->monsterInfo.treasureType, RANDOM_ITEM_SPELL_SCROLL);
    Item item;
    pItemTable->generateItem(source->monsterInfo.treasureLevel, source->monsterInfo.treasureType, &item);
    ASSERT_EQ(item.type(), ITEM_TYPE_SPELL_SCROLL);
    EXPECT_GE(std::to_underlying(item.itemId), 300);
    EXPECT_LE(std::to_underlying(item.itemId), 398);
    MM8ItemRecord expected;
    expected.setRawDword(MM8ItemDword::NUMBER, std::to_underlying(item.itemId));
    EXPECT_EQ(it::raw(item), expected);
}

static void expectNativeAttributeRing() {
    auto &hero = pParty->pCharacters.rosterAt(0);
    const auto ring = hero.inventory.find(static_cast<ItemId>(535));
    ASSERT_TRUE(ring);
    ASSERT_EQ(ring.zone(), INVENTORY_ZONE_EQUIPMENT);
    EXPECT_EQ(ring.slot(), ITEM_SLOT_RING1);
    EXPECT_FALSE(ring->IsBroken());
    EXPECT_EQ(hero.getSkillValue(SKILL_WATER), CombinedSkillValue(63, MASTERY_EXPERT));
    EXPECT_EQ(hero.GetItemsBonus(ATTRIBUTE_SKILL_WATER), 31);
    EXPECT_EQ(hero.getActualSkillValue(SKILL_WATER), CombinedSkillValue(60, MASTERY_EXPERT));
    EXPECT_EQ(hero.GetItemsBonus(ATTRIBUTE_SKILL_ALCHEMY), 5);
    EXPECT_EQ(hero.GetItemsBonus(ATTRIBUTE_INTELLIGENCE), 40);
    EXPECT_EQ(hero.GetItemsBonus(ATTRIBUTE_ENDURANCE), -20);
}

static void equipNativeAttributeRing(EngineController &game) {
    auto &hero = pParty->pCharacters.rosterAt(0);
    ASSERT_GE(hero.maxSkillMastery(SKILL_WATER), MASTERY_EXPERT);
    ASSERT_GE(hero.maxSkillMastery(SKILL_ALCHEMY), MASTERY_NOVICE);
    hero.setSkillValue(SKILL_WATER, CombinedSkillValue(63, MASTERY_EXPERT));
    hero.setSkillValue(SKILL_ALCHEMY, CombinedSkillValue::novice(2));
    const auto ring = it::give(static_cast<ItemId>(535), 0x9A); // Declared native Relic acquisition and raw-rank endpoint.
    game.goToInventory(*pParty->pCharacters.activeIndexForRoster(0));
    game.pressAndReleaseButton(BUTTON_LEFT, it::cell(ring));
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, static_cast<ItemId>(535));
    game.pressAndReleaseButton(BUTTON_LEFT, {540, 180});
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    // BODY is the native equip role byte. All other record bytes remain with this retained owner.
    EXPECT_EQ(it::raw(*hero.inventory.find(static_cast<ItemId>(535))).rawByte(MM8ItemByte::PADDING), 0x9A);
    ASSERT_NO_FATAL_FAILURE(expectNativeAttributeRing());
    game.goToGame();
}

static MM8ItemRecord expectedWorldArtifact() {
    MM8ItemRecord result;
    result.setRawDword(MM8ItemDword::NUMBER, 500);
    return result;
}

static void expectWorldArtifact() {
    int found = 0;
    for (const SpriteObject &sprite : pSpriteObjects) {
        if (!sprite.uObjectDescID || sprite.containing_item.itemId != static_cast<ItemId>(500))
            continue;
        EXPECT_EQ(it::raw(sprite.containing_item), expectedWorldArtifact());
        ++found;
    }
    EXPECT_EQ(found, 1);
    EXPECT_TRUE(pParty->mm8GeneratedArtifacts[0]);
}

static void expectSavedWorldArtifact(const MM8StagedSession &saved) {
    ASSERT_FALSE(saved.indoors());
    const auto *delta = saved.outdoorDelta();
    ASSERT_NE(delta, nullptr);
    int found = 0;
    const auto expected = expectedWorldArtifact();
    for (const auto &sprite : delta->spriteObjects) {
        if (!sprite.objectDescId || sprite.containing_item.itemId != 500)
            continue;
        EXPECT_EQ(std::memcmp(&sprite.containing_item, expected.bytes().data(), MM8ItemRecord::byteSize), 0);
        ++found;
    }
    EXPECT_EQ(found, 1);
    EXPECT_TRUE(saved.party().mm8GeneratedArtifacts[0]);
}

static void spawnWorldArtifact(EngineController &game) {
    ASSERT_FALSE(mm8::mods::allArtifactsEnabled(GameTitle::MM8));
    game.runGameRoutine([&] {
        ASSERT_TRUE(std::ranges::none_of(pSpriteObjects, [](const SpriteObject &sprite) {
            return sprite.uObjectDescID && sprite.containing_item.itemId == static_cast<ItemId>(500);
        }));
        // Declared single-available native pool and authored level-seven source, not a natural encounter claim.
        pParty->mm8GeneratedArtifacts.fill(true);
        pParty->mm8GeneratedArtifacts[0] = false;
        MapData map;
        map.mapTreasureLevel = MAP_TREASURE_LEVEL_1;
        SpawnPoint spawn;
        spawn.type = OBJECT_Sprite;
        spawn.position = pParty->pos + Vec3f(384, 0, 100);
        spawn.treasureLevel = ITEM_TREASURE_LEVEL_7;
        const auto before = application->component<EngineRandomComponent>()->captureGameplayState();
        SpawnRandomTreasure(&map, &spawn);
        EXPECT_NE(application->component<EngineRandomComponent>()->captureGameplayState(), before);
        ASSERT_NO_FATAL_FAILURE(expectWorldArtifact());
    });
    testing::Test::RecordProperty("world_treasure_producer_calls", 1);
}

GAME_TEST(MM8ItemContinuationProfile, DISABLED_WriteProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_NO_FATAL_FAILURE(it::create(game));
    ASSERT_NO_FATAL_FAILURE(it::harden(game));
    ASSERT_NO_FATAL_FAILURE(it::recharge(game));
    ASSERT_NO_FATAL_FAILURE(it::permanent(game, true));
    ASSERT_NO_FATAL_FAILURE(equipNativeAttributeRing(game));
    // Explicit native actor/treasure prerequisite. The saved active selector is consumed again after fresh loads.
    Actor *source = game.spawnMonster(pParty->pos + Vec3f(-500, -500, 0), static_cast<MonsterId>(4), SPAWN_DUMMY | SPAWN_FRIENDLY);
    source->monsterInfo.treasureLevel = ITEM_TREASURE_LEVEL_1;
    source->monsterInfo.treasureType = static_cast<RandomItemType>(47);
    source = game.spawnMonster(pParty->pos + Vec3f(-700, -500, 0), static_cast<MonsterId>(4), SPAWN_DUMMY | SPAWN_FRIENDLY);
    source->monsterInfo.treasureLevel = ITEM_TREASURE_LEVEL_1;
    source->monsterInfo.treasureType = static_cast<RandomItemType>(29);
    ASSERT_NO_FATAL_FAILURE(expectNativeSelectorActor(47));
    ASSERT_NO_FATAL_FAILURE(expectNativeSelectorActor(29));
    ASSERT_NO_FATAL_FAILURE(spawnWorldArtifact(game));
    // Original row108 retains its authored L7 Scroll tuple through ordinary map actor storage.
    source = game.spawnMonster(pParty->pos + Vec3f(-900, -500, 0), static_cast<MonsterId>(108), SPAWN_DUMMY | SPAWN_FRIENDLY);
    ASSERT_NE(source, nullptr);
    ASSERT_NO_FATAL_FAILURE(expectNativeLevelSevenScrollActor());
    const auto owned = ore_test::ownedItems(*pParty);
    gameTimer->setPaused(false);
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
    const auto saved = fortune_test::saved("save000.mm8");
    EXPECT_EQ(ore_test::ownedItems(saved->party()), owned);
    ASSERT_NO_FATAL_FAILURE(expectSavedWorldArtifact(*saved));
    ASSERT_NO_FATAL_FAILURE(expectWorldArtifact());
    ASSERT_NO_FATAL_FAILURE(it::expectSavedBodies(*saved));
    ASSERT_NO_FATAL_FAILURE(expectNativeAttributeRing());
    ASSERT_NO_FATAL_FAILURE(expectNativeSelectorActor(47));
    ASSERT_NO_FATAL_FAILURE(expectNativeSelectorActor(29));
    ASSERT_NO_FATAL_FAILURE(expectNativeLevelSevenScrollActor());
}

GAME_TEST(MM8ItemContinuationProfile, DISABLED_ContinueProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto saved = fortune_test::saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(expectSavedWorldArtifact(*saved));
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "save000.mm8", *saved));
    ASSERT_NO_FATAL_FAILURE(expectWorldArtifact()); // Pre-event raw item/mana/recovery equality.
    ASSERT_NO_FATAL_FAILURE(it::expectSavedBodies(*saved));
    ASSERT_NO_FATAL_FAILURE(expectNativeAttributeRing());
    ASSERT_NO_FATAL_FAILURE(expectNativeSelectorActor(47));
    ASSERT_NO_FATAL_FAILURE(expectNativeSelectorActor(29));
    ASSERT_NO_FATAL_FAILURE(expectNativeLevelSevenScrollActor());
    const auto before = ore_test::ownedItems(*pParty);
    game.runGameRoutine([&] { pParty->pCharacters.rosterAt(0).ItemsPotionDmgBreak(0); });
    EXPECT_EQ(ore_test::ownedItems(*pParty), before); // Same already-broken ordinary controls; hardening remains effective.
    ASSERT_NO_FATAL_FAILURE(it::fireWand(game, it::potionWandTag));
    ASSERT_NO_FATAL_FAILURE(it::fireWand(game, it::spellWandTag));
    for (const auto &[id, stat] : it::permanentPotions) {
        ASSERT_NO_FATAL_FAILURE(it::drink(game, 0, id, stat, true, false)); // Native-off repeat consumes without another50.
        ASSERT_NO_FATAL_FAILURE(it::drink(game, 7, id, stat, true, true)); // Same saved receipt, GrayFace keeps this source.
        ASSERT_NO_FATAL_FAILURE(it::drink(game, 11, id, stat, false, true)); // Independent retained recipient still gains50.
    }
    const auto continued = ore_test::ownedItems(*pParty);
    gameTimer->setPaused(false);
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, false));
    const auto next = fortune_test::saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(expectSavedWorldArtifact(*next));
    ASSERT_NO_FATAL_FAILURE(expectWorldArtifact());
    EXPECT_EQ(ore_test::ownedItems(next->party()), continued);
    ASSERT_NO_FATAL_FAILURE(it::expectSavedBodies(*next));
    ASSERT_NO_FATAL_FAILURE(expectNativeAttributeRing());
}

GAME_TEST(MM8ItemContinuationProfile, DISABLED_VerifyRetainedProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto saved = fortune_test::saved("save000.mm8");
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    ASSERT_NO_FATAL_FAILURE(expectSavedWorldArtifact(*saved));
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "save000.mm8", *saved));
    ASSERT_NO_FATAL_FAILURE(expectWorldArtifact());
    ASSERT_NO_FATAL_FAILURE(it::expectSavedBodies(*saved));
    ASSERT_NO_FATAL_FAILURE(expectNativeAttributeRing());
    ASSERT_NO_FATAL_FAILURE(expectNativeSelectorActor(47));
    ASSERT_NO_FATAL_FAILURE(expectNativeSelectorActor(29));
    ASSERT_NO_FATAL_FAILURE(expectNativeLevelSevenScrollActor());
    EXPECT_EQ(it::tagged(0, it::potionWandTag)->numCharges, 5);
    EXPECT_EQ(it::tagged(0, it::potionWandTag)->maxCharges, 7);
    EXPECT_EQ(it::tagged(0, it::spellWandTag)->numCharges, 7);
    EXPECT_EQ(it::tagged(0, it::spellWandTag)->maxCharges, 9);
    pack_test::setOrder(std::array<size_t, 4>{11, 28, 49, 0}, 3); // Retained7 inactive on this fresh load.
    for (const auto &[id, stat] : it::permanentPotions) {
        EXPECT_TRUE(pParty->pCharacters.rosterAt(7)._pureStatPotionUsed[stat]);
        ASSERT_NO_FATAL_FAILURE(it::drink(game, 11, id, stat, true, true));
    }
    ASSERT_NO_FATAL_FAILURE(it::fireWand(game, it::potionWandTag));
    EXPECT_EQ(it::tagged(0, it::potionWandTag)->numCharges, 4);
    ASSERT_NO_FATAL_FAILURE(expectWorldArtifact());
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
}
