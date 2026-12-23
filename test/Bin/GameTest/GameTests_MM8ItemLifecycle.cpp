#include <algorithm>
#include <array>
#include <deque>
#include <cstring>
#include <cmath>
#include <numbers>
#include <set>
#include <tuple>
#include <memory>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8FortuneArtifactTestHelpers.h"
#include "MM8ClassPackTestHelpers.h"
#include "Engine/Snapshots/MM8ChestSnapshot.h"
#include "Engine/Snapshots/EntitySnapshots.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Data/MapData.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/MM8/MM8Roster.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Evt/EvtInterpreter.h"
#include "MM8EnvironmentTestHelpers.h"

#include "Application/GameConfig.h"

#include "Engine/MM8/MM8CharacterClass.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/Objects/ItemEnumFunctions.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Engine.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Item.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Random/Random.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/ItemTable.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIHouses.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"
#include "Utility/ScopedRollback.h"
#include "Utility/ScopeGuard.h"

class ItemLifecycleRandom : public RandomEngine {
 public:
    int value = 0;
    std::vector<int> bounds;
    float randomFloat() override { bounds.push_back(-1); return 0; }
    int random(int hi) override { bounds.push_back(hi); return value % hi; }
    int peek(int hi) const override { return value % hi; }
    void seed(int seed) override { value = seed; bounds.clear(); }
};

static std::string bytesOf(const MM8ItemRecord &record) {
    Blob blob;
    serialize(record, &blob);
    return std::string(blob.str());
}

static MM8ItemRecord sourceRecord(int id) {
    MM8ItemRecord record;
    record.setRawDword(MM8ItemDword::NUMBER, static_cast<uint32_t>(id));
    record.setRawByte(MM8ItemByte::MAX_CHARGES, 8);
    record.setRawByte(MM8ItemByte::PADDING, 91);
    record.setRawByte(MM8ItemByte::OWNER, 201);
    record.setRawByte(MM8ItemByte::BODY_SLOT, 16);
    return record;
}

static std::unique_ptr<ItemTable> syntheticTable() {
    auto result = std::make_unique<ItemTable>();
    for (ItemId id : result->items.indices()) {
        result->items[id].type = ITEM_TYPE_MISC;
        result->items[id].skill = SKILL_MISC;
        result->itemSizes[id] = Sizei(1, 1);
    }
    for (int id = 187; id <= 189; ++id)
        result->items[static_cast<ItemId>(id)].type = ITEM_TYPE_GOLD;
    return result;
}

GAME_TEST(MM8ItemLifecycle, GeneratorFinalizesEveryEarlyReturnAndPreservesItsExactRandomDrawCount) {
    game.runGameRoutine([&] {
        struct Case { int id; ItemType type; RandomItemType kind; int draws; };
        const std::array<Case, 6> cases = {{
            {1, ITEM_TYPE_SINGLE_HANDED, RANDOM_ITEM_WEAPON, 1},
            {2, ITEM_TYPE_ARMOUR, RANDOM_ITEM_ARMOR, 1},
            {3, ITEM_TYPE_WAND, RANDOM_ITEM_WAND, 2},
            {221, ITEM_TYPE_POTION, RANDOM_ITEM_POTION, 3},
            {4, ITEM_TYPE_SPELL_SCROLL, RANDOM_ITEM_SPELL_SCROLL, 1},
            {1, ITEM_TYPE_MISC, RANDOM_ITEM_ANY, 2},
        }};
        for (const auto &entry : cases) {
            auto table = syntheticTable();
            const ItemId id = static_cast<ItemId>(entry.id);
            table->items[id].type = entry.type;
            table->items[id].uChanceByTreasureLvl[ITEM_TREASURE_LEVEL_1] = 1;
            table->itemChanceSumByTreasureLevel[ITEM_TREASURE_LEVEL_1] = 1;
            ItemLifecycleRandom random;
            ScopedRollback tableGuard(&pItemTable, table.get());
            ScopedRollback<RandomEngine *> randomGuard(&grng, &random);
            Item output;
            output.mm8RawRecord = sourceRecord(0); // Generation overwrites the entire prior seed, including pad/MAX.
            pItemTable->generateItem(ITEM_TREASURE_LEVEL_1, entry.kind, &output);
            ASSERT_TRUE(output.mm8RawRecord);
            EXPECT_EQ(output.itemId, id);
            EXPECT_EQ(random.bounds.size(), entry.draws);
            EXPECT_EQ(output.mm8RawRecord->rawByte(MM8ItemByte::PADDING), 0);
            EXPECT_EQ(output.mm8RawRecord->rawByte(MM8ItemByte::OWNER), 0);
            EXPECT_EQ(output.mm8RawRecord->rawByte(MM8ItemByte::BODY_SLOT), 0);
            EXPECT_EQ(bytesOf(captureMM8ItemFields(output, mm8::liveItemDefinition(id))), bytesOf(*output.mm8RawRecord));
        }
    });
}

GAME_TEST(MM8ItemLifecycle, GeneratorFinalizesStandardSpecialAndArtifactBranchesWithoutAdditionalDraws) {
    game.runGameRoutine([&] {
        auto table = syntheticTable();
        ScopedRollback tableGuard(&pItemTable, table.get());
        ItemLifecycleRandom random;
        ScopedRollback<RandomEngine *> randomGuard(&grng, &random);
        const ItemId id = static_cast<ItemId>(1);
        table->items[id].type = ITEM_TYPE_ARMOUR;
        table->items[id].uChanceByTreasureLvl[ITEM_TREASURE_LEVEL_3] = 1;
        table->standardEnchantmentChanceForEquipment[ITEM_TREASURE_LEVEL_3] = 100;
        table->standardEnchantmentChanceSumByItemType[ITEM_TYPE_ARMOUR] = 1;
        table->standardEnchantments[ATTRIBUTE_MIGHT].chanceByItemType[ITEM_TYPE_ARMOUR] = 1;
        table->standardEnchantmentRangeByTreasureLevel[ITEM_TREASURE_LEVEL_3] = Segment<int>(5, 5);
        Item output;
        table->generateItem(ITEM_TREASURE_LEVEL_3, RANDOM_ITEM_ARMOR, &output);
        ASSERT_TRUE(output.mm8RawRecord);
        EXPECT_EQ(output.standardEnchantment, ATTRIBUTE_MIGHT);
        EXPECT_EQ(output.standardEnchantmentStrength, 5);
        EXPECT_EQ(random.bounds, (std::vector<int>{1, 100, 1, 1}));
        table->items[id].type = ITEM_TYPE_SINGLE_HANDED;
        table->specialEnchantmentChanceForWeapons[ITEM_TREASURE_LEVEL_3] = 100;
        auto &enchantment = table->specialEnchantments[ITEM_ENCHANTMENT_FIRST_VALID];
        enchantment.enchantmentLevel = 0;
        enchantment.chanceByItemType[ITEM_TYPE_SINGLE_HANDED] = 1;
        random.bounds.clear();
        table->generateItem(ITEM_TREASURE_LEVEL_3, RANDOM_ITEM_WEAPON, &output);
        EXPECT_EQ(output.specialEnchantment, ITEM_ENCHANTMENT_FIRST_VALID);
        EXPECT_EQ(random.bounds, (std::vector<int>{1, 100, 1}));
        EXPECT_EQ(bytesOf(captureMM8ItemFields(output, mm8::liveItemDefinition(id))), bytesOf(*output.mm8RawRecord));
        ScopedRollback artifactGuard(&pParty->mm8GeneratedArtifacts, pParty->mm8GeneratedArtifacts);
        pParty->mm8GeneratedArtifacts.fill(true);
        pParty->mm8GeneratedArtifacts[0] = false;
        random.bounds.clear();
        table->generateItem(ITEM_TREASURE_LEVEL_6, RANDOM_ITEM_ANY, &output);
        EXPECT_EQ(output.itemId, static_cast<ItemId>(500));
        EXPECT_EQ(random.bounds, (std::vector<int>{100, 1}));
        auto expected = MM8ItemRecord();
        expected.setRawDword(MM8ItemDword::NUMBER, 500);
        EXPECT_EQ(bytesOf(*output.mm8RawRecord), bytesOf(expected));
    });
}

GAME_TEST(MM8ItemLifecycle, ArtifactOverlayPreservesCurrentSourceAndUnavailableFailureDoesNotChangeAnything) {
    game.runGameRoutine([&] {
        auto table = syntheticTable();
        const ItemId artifact = static_cast<ItemId>(500);
        table->items[artifact].type = ITEM_TYPE_SINGLE_HANDED;
        table->items[artifact].rarity = RARITY_SPECIAL;
        table->items[artifact].standardEnchantment = ATTRIBUTE_SPEED;
        table->items[artifact].standardEnchantmentStrength = 23;
        table->items[artifact].specialEnchantment = ITEM_ENCHANTMENT_OF_PROTECTION;
        ScopedRollback tableGuard(&pItemTable, table.get());
        ScopedRollback flagsGuard(&pParty->mm8GeneratedArtifacts, pParty->mm8GeneratedArtifacts);
        pParty->mm8GeneratedArtifacts.fill(true);
        ItemLifecycleRandom random;
        ScopedRollback<RandomEngine *> randomGuard(&grng, &random);
        Item item;
        const auto original = sourceRecord(-3);
        applyMM8WorldItem(original, MM8InventoryContext({}), &item);
        item.maxCharges = 16;
        EXPECT_FALSE(item.GenerateArtifact());
        EXPECT_EQ(bytesOf(*item.mm8RawRecord), bytesOf(original));
        EXPECT_EQ(item.maxCharges, 16);
        EXPECT_TRUE(random.bounds.empty());
        pParty->mm8GeneratedArtifacts[0] = false;
        ASSERT_TRUE(item.GenerateArtifact());
        auto expected = original;
        expected.setRawByte(MM8ItemByte::MAX_CHARGES, 16);
        expected.setRawDword(MM8ItemDword::NUMBER, 500);
        expected.setRawDword(MM8ItemDword::FLAGS, 0);
        expected.setRawDword(MM8ItemDword::ENCHANTMENT, 6);
        expected.setRawDword(MM8ItemDword::ENCHANTMENT_STRENGTH, 23);
        expected.setRawDword(MM8ItemDword::SPECIAL_ENCHANTMENT, std::to_underlying(ITEM_ENCHANTMENT_OF_PROTECTION));
        EXPECT_EQ(bytesOf(captureMM8ItemFields(item, mm8::liveItemDefinition(artifact))), bytesOf(expected));
        EXPECT_EQ(random.bounds, std::vector<int>{1});
        EXPECT_TRUE(pParty->mm8GeneratedArtifacts[0]);
    });
}

GAME_TEST(MM8ItemLifecycle, GoldUsesCurrentResetSeedAndPostGenerateCapturesCurrentTypedEditsWithoutExtraDraws) {
    game.runGameRoutine([&] {
        auto table = syntheticTable();
        table->items[static_cast<ItemId>(1)].type = ITEM_TYPE_SINGLE_HANDED;
        table->items[static_cast<ItemId>(221)].type = ITEM_TYPE_POTION;
        table->items[static_cast<ItemId>(3)].type = ITEM_TYPE_WAND;
        table->items[static_cast<ItemId>(3)].damageMod = 3;
        ScopedRollback tableGuard(&pItemTable, table.get());
        ItemLifecycleRandom random;
        ScopedRollback<RandomEngine *> randomGuard(&grng, &random);
        Item gold;
        auto original = sourceRecord(1);
        applyMM8ItemFields(original, mm8::liveItemDefinition(static_cast<ItemId>(1)), &gold);
        gold.maxCharges = 16;
        gold.numCharges = 77;
        gold.generateGold(ITEM_TREASURE_LEVEL_3);
        auto expected = original;
        expected.setRawByte(MM8ItemByte::MAX_CHARGES, 16);
        expected.reset();
        expected.setRawDword(MM8ItemDword::NUMBER, 188);
        expected.setRawDword(MM8ItemDword::SPECIAL_ENCHANTMENT, 200);
        expected.setRawDword(MM8ItemDword::FLAGS, 1);
        EXPECT_EQ(bytesOf(*gold.mm8RawRecord), bytesOf(expected));
        EXPECT_EQ(random.bounds, std::vector<int>{301});
        Item potion;
        original = sourceRecord(221);
        applyMM8ItemFields(original, mm8::liveItemDefinition(static_cast<ItemId>(221)), &potion);
        potion.potionPower = 19; // Current typed power differs from backing; do not reroll the stale zero.
        potion.numCharges = 55;
        potion.postGenerate(ITEM_SOURCE_MONSTER);
        EXPECT_EQ(potion.potionPower, 19);
        EXPECT_EQ(potion.mm8RawRecord->rawDword(MM8ItemDword::ENCHANTMENT), 19u);
        EXPECT_EQ(potion.mm8RawRecord->rawDword(MM8ItemDword::CHARGES), 55u);
        EXPECT_EQ(potion.mm8RawRecord->rawByte(MM8ItemByte::PADDING), 91);
        EXPECT_EQ(random.bounds, std::vector<int>{301});
        potion.potionPower = 0;
        potion.postGenerate(ITEM_SOURCE_MONSTER);
        EXPECT_EQ(potion.potionPower, 2);
        EXPECT_EQ(random.bounds, (std::vector<int>{301, 4}));
        Item wand;
        original = sourceRecord(3); // MAX8 is retained while CHARGES is zero after native reset.
        applyMM8ItemFields(original, mm8::liveItemDefinition(static_cast<ItemId>(3)), &wand);
        wand.postGenerate(ITEM_SOURCE_MONSTER);
        EXPECT_EQ(wand.numCharges, 4);
        EXPECT_EQ(wand.maxCharges, 4);
        EXPECT_EQ(random.bounds, (std::vector<int>{301, 4, 6}));
        EXPECT_EQ(wand.mm8RawRecord->rawByte(MM8ItemByte::PADDING), 91);
        applyMM8ItemFields(original, mm8::liveItemDefinition(static_cast<ItemId>(3)), &wand);
        wand.postGenerate(ITEM_SOURCE_MAP); // Native map setup does not initialize wand charges.
        EXPECT_EQ(wand.numCharges, 0);
        EXPECT_EQ(wand.maxCharges, 8);
        EXPECT_EQ(random.bounds, (std::vector<int>{301, 4, 6}));
        wand.postGenerate(ITEM_SOURCE_CHEST); // Chest checks CHARGES, not the retained MAX byte.
        EXPECT_EQ(wand.numCharges, 10);
        EXPECT_EQ(wand.maxCharges, 10);
        EXPECT_EQ(random.bounds, (std::vector<int>{301, 4, 6, 21}));
    });
}

GAME_TEST(MM8ItemLifecycle, ScriptedAddInitializesOnlyWandChargesWithoutPotionRollOrSpecialTemplate) {
    game.runGameRoutine([&] {
        auto table = syntheticTable();
        const ItemId potionId = static_cast<ItemId>(221);
        const ItemId wandId = static_cast<ItemId>(152);
        table->items[potionId].type = ITEM_TYPE_POTION;
        table->items[potionId].rarity = RARITY_SPECIAL;
        table->items[potionId].standardEnchantment = ATTRIBUTE_SPEED;
        table->items[potionId].specialEnchantment = ITEM_ENCHANTMENT_OF_PROTECTION;
        table->items[wandId].type = ITEM_TYPE_WAND;
        table->items[wandId].damageMod = 3;
        ScopedRollback tableGuard(&pItemTable, table.get());
        ItemLifecycleRandom random;
        ScopedRollback<RandomEngine *> randomGuard(&grng, &random);
        Item potion;
        mm8::setItemIdIntoNull(&potion, potionId, 1);
        potion.postGenerate(ITEM_SOURCE_SCRIPT);
        EXPECT_EQ(potion.potionPower, 0);
        EXPECT_FALSE(potion.standardEnchantment);
        EXPECT_EQ(potion.specialEnchantment, ITEM_ENCHANTMENT_NULL);
        EXPECT_TRUE(random.bounds.empty());
        Item wand;
        const auto original = sourceRecord(152);
        applyMM8ItemFields(original, mm8::liveItemDefinition(wandId), &wand);
        wand.postGenerate(ITEM_SOURCE_SCRIPT);
        EXPECT_EQ(wand.numCharges, 4);
        EXPECT_EQ(wand.maxCharges, 4);
        EXPECT_EQ(wand.mm8RawRecord->rawByte(MM8ItemByte::PADDING), 91);
        EXPECT_EQ(random.bounds, std::vector<int>{6});
    });
}

GAME_TEST(MM8ItemLifecycle, NativeWandMaximumWrapsButLateInvalidDefinitionAndResetSeedsRefuseAtomically) {
    game.runGameRoutine([&] {
        auto table = syntheticTable();
        const ItemId wand = static_cast<ItemId>(3);
        table->items[wand].type = ITEM_TYPE_WAND;
        table->items[wand].damageMod = 255;
        table->items[wand].uChanceByTreasureLvl[ITEM_TREASURE_LEVEL_1] = 1;
        ScopedRollback tableGuard(&pItemTable, table.get());
        ItemLifecycleRandom random;
        ScopedRollback<RandomEngine *> randomGuard(&grng, &random);
        Item current;
        const auto original = sourceRecord(0);
        applyMM8WorldItem(original, MM8InventoryContext({}), &current);
        random.value = 5;
        pItemTable->generateItem(ITEM_TREASURE_LEVEL_1, RANDOM_ITEM_WAND, &current);
        EXPECT_EQ(current.numCharges, 261);
        EXPECT_EQ(current.maxCharges, 5);
        EXPECT_EQ(current.mm8RawRecord->rawDword(MM8ItemDword::CHARGES), 261u);
        EXPECT_EQ(current.mm8RawRecord->rawByte(MM8ItemByte::MAX_CHARGES), 5);
        EXPECT_EQ(random.bounds.size(), 2u);
        for (ItemSource source : {ITEM_SOURCE_MONSTER, ITEM_SOURCE_SCRIPT}) {
            Item refill;
            applyMM8ItemFields(sourceRecord(3), mm8::liveItemDefinition(wand), &refill);
            refill.postGenerate(source);
            EXPECT_EQ(refill.numCharges, 261);
            EXPECT_EQ(refill.maxCharges, 5);
        }
        applyMM8WorldItem(original, MM8InventoryContext({}), &current);
        random.bounds.clear();
        random.value = 0;
        table->items[static_cast<ItemId>(1)].type = ITEM_TYPE_INVALID;
        table->itemChanceSumByTreasureLevel[ITEM_TREASURE_LEVEL_1] = 1;
        EXPECT_THROW(pItemTable->generateItem(ITEM_TREASURE_LEVEL_1, RANDOM_ITEM_ANY, &current), Exception);
        EXPECT_EQ(bytesOf(*current.mm8RawRecord), bytesOf(original));
        EXPECT_EQ(current.itemId, ITEM_NULL);
        EXPECT_EQ(random.bounds.size(), 2u);
        current.maxCharges = 256;
        EXPECT_THROW(current.generateGold(ITEM_TREASURE_LEVEL_1), Exception);
        EXPECT_EQ(bytesOf(*current.mm8RawRecord), bytesOf(original));
        EXPECT_EQ(current.maxCharges, 256);
        EXPECT_EQ(random.bounds.size(), 2u);
        table->items[static_cast<ItemId>(1)].type = ITEM_TYPE_MISC;
        Item unbacked;
        unbacked.itemId = wand;
        EXPECT_THROW(unbacked.postGenerate(ITEM_SOURCE_MAP), Exception);
        EXPECT_FALSE(unbacked.mm8RawRecord);
        EXPECT_EQ(unbacked.itemId, wand);
    });
}

GAME_TEST(MM8ItemLifecycle, ActorGoldAndByIdSlotsPreserveCurrentNullBackingWithoutResettingDormantMetadata) {
    const bool fixed = engine->config->gameplay.FixMM8TelepathyLoot.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8TelepathyLoot.setValue(fixed));
    engine->config->gameplay.FixMM8TelepathyLoot.setValue(false); // This existing raw-owner control selects the native early producer.
    game.runGameRoutine([&] {
        auto table = syntheticTable();
        table->items[static_cast<ItemId>(1)].type = ITEM_TYPE_SINGLE_HANDED;
        ScopedRollback tableGuard(&pItemTable, table.get());
        ItemLifecycleRandom random;
        ScopedRollback<RandomEngine *> randomGuard(&grng, &random);
        ScopedRollback actorsGuard(&pActors, std::deque<Actor>(1));
        Actor &actor = pActors[0];
        auto original = sourceRecord(0);
        original.setRawDword(MM8ItemDword::FLAGS, 0x87654320);
        original.setExpirationBits(UINT64_MAX);
        applyMM8WorldItem(original, MM8InventoryContext({}), &actor.items[3]);
        actor.items[3].maxCharges = 16;
        actor.monsterInfo.goldDiceRolls = 1;
        actor.monsterInfo.goldDiceSides = 6;
        actor.SetRandomGoldIfTheresNoItem();
        auto expected = original;
        expected.setRawByte(MM8ItemByte::MAX_CHARGES, 16);
        expected.setRawDword(MM8ItemDword::NUMBER, 187);
        expected.setRawDword(MM8ItemDword::SPECIAL_ENCHANTMENT, 1);
        EXPECT_EQ(bytesOf(*actor.items[3].mm8RawRecord), bytesOf(expected));
        EXPECT_EQ(actor.items[3].goldAmount, 1);
        EXPECT_EQ(random.bounds, (std::vector<int>{6, 100}));
        actor.carriedItemId = static_cast<ItemId>(2);
        applyMM8WorldItem(original, MM8InventoryContext({}), &actor.items[0]);
        Actor::giveItem(0, static_cast<ItemId>(1), true);
        expected = original;
        expected.setRawDword(MM8ItemDword::NUMBER, 1);
        EXPECT_EQ(bytesOf(*actor.items[0].mm8RawRecord), bytesOf(expected));
        Actor::giveItem(0, static_cast<ItemId>(1), false);
        expected.reset();
        EXPECT_EQ(bytesOf(*actor.items[0].mm8RawRecord), bytesOf(expected));
    });
}

static void createLifecycleHero(EngineController &game) {
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_A, PlatformKey::KEY_R, PlatformKey::KEY_I}) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    game.pressGuiButton("PartyCreation_Skill0");
    game.tick();
    game.pressGuiButton("PartyCreation_Skill1");
    game.tick();
    while (CharacterCreation_GetUnspentAttributePointCount() > 0) {
        const int before = CharacterCreation_GetUnspentAttributePointCount();
        for (Attribute stat : allStatAttributes()) {
            game.pressGuiButton(fmt::format("PartyCreation_Plus{}", std::to_underlying(stat)));
            game.tick();
            if (CharacterCreation_GetUnspentAttributePointCount() < before)
                break;
        }
        ASSERT_LT(CharacterCreation_GetUnspentAttributePointCount(), before);
    }
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
}

GAME_TEST(MM8ItemLifecycle, NativeDeathDropFamiliesKeepIndependentCandidateRollsAndWholeSourceBackedPayloads) {
    createLifecycleHero(game);
    game.runGameRoutine([&] {
        ItemLifecycleRandom random;
        ScopedRollback<RandomEngine *> randomGuard(&grng, &random);
        ScopedRollback actorsGuard(&pActors, std::deque<Actor>(1));
        ScopedRollback spritesGuard(&pSpriteObjects, std::vector<SpriteObject>());
        Actor &actor = pActors[0];
        actor.id = 0;
        actor.pos = pParty->pos;
        const std::array<std::array<int, 3>, 10> cases = {{
            {31, 653, 0}, {85, 633, 0}, {97, 207, 0}, {109, 214, 0}, {118, 217, 654},
            {121, 640, 0}, {130, 204, 0}, {136, 209, 0}, {160, 202, 0}, {169, 632, 0},
        }};
        for (const auto &entry : cases) {
            SCOPED_TRACE(entry[0]);
            actor.monsterInfo.id = static_cast<MonsterId>(entry[0]);
            random.bounds.clear();
            pSpriteObjects.clear();
            Actor::Die(0);
            const int count = entry[2] ? 2 : 1;
            ASSERT_EQ(pSpriteObjects.size(), count);
            EXPECT_EQ(std::ranges::count(random.bounds, 100), count);
            EXPECT_EQ(std::ranges::count(random.bounds, 200), count);
            std::vector<int> expectedBounds;
            for (int i = 0; i < count; ++i)
                expectedBounds.insert(expectedBounds.end(), {100, 200, 2048, 512});
            EXPECT_EQ(random.bounds, expectedBounds);
            for (int i = 0; i < count; ++i) {
                const Item &item = pSpriteObjects[i].containing_item;
                ASSERT_TRUE(item.mm8RawRecord);
                EXPECT_EQ(std::to_underlying(item.itemId), entry[i + 1]);
                EXPECT_EQ(bytesOf(captureMM8ItemFields(item, mm8::liveItemDefinition(item.itemId))), bytesOf(*item.mm8RawRecord));
            }
        }
        actor.monsterInfo.id = static_cast<MonsterId>(118);
        random.value = 300;
        random.bounds.clear();
        pSpriteObjects.clear();
        Actor::Die(0);
        ASSERT_EQ(pSpriteObjects.size(), 2);
        const Vec3f expectedVelocity = Vec3f::fromPolar(300, 300, 406); // Native pitch256 + random(512)/2.
        EXPECT_NEAR(pSpriteObjects[0].vVelocity.x, expectedVelocity.x, 0.001f);
        EXPECT_NEAR(pSpriteObjects[0].vVelocity.y, expectedVelocity.y, 0.001f);
        EXPECT_NEAR(pSpriteObjects[0].vVelocity.z, expectedVelocity.z, 0.001f);
        random.value = 99;
        random.bounds.clear();
        pSpriteObjects.clear();
        Actor::Die(0);
        EXPECT_TRUE(pSpriteObjects.empty());
        EXPECT_EQ(random.bounds, (std::vector<int>{100, 100}));
        actor.monsterInfo.id = static_cast<MonsterId>(1);
        random.bounds.clear();
        Actor::Die(0);
        EXPECT_TRUE(random.bounds.empty()); // Unmapped native families consume no reagent roll.
    });
}

namespace typed_generation_test {

class Random : public RandomEngine {
 public:
    explicit Random(std::vector<std::pair<int, int>> script, RandomEngine *fallback = nullptr) :
        _script(std::move(script)), _fallback(fallback) {}
    float randomFloat() override {
        bounds.push_back(-1);
        if (_next < _script.size() || !_fallback)
            throw Exception("Unexpected float draw in declared typed item selection");
        return _fallback->randomFloat();
    }
    int random(int hi) override {
        bounds.push_back(hi);
        if (_next < _script.size()) {
            const auto [bound, value] = _script[_next++];
            if (hi != bound || value < 0 || value >= hi)
                throw Exception("Typed item draw expected bound{} but received{}", bound, hi);
            return value;
        }
        if (!_fallback)
            throw Exception("Unexpected extra typed item draw with bound{}", hi);
        return _fallback->random(hi);
    }
    int peek(int hi) const override {
        if (_next < _script.size()) {
            const auto [bound, value] = _script[_next];
            if (hi != bound)
                throw Exception("Unexpected typed item peek bound{}", hi);
            return value;
        }
        if (!_fallback)
            throw Exception("Unexpected typed item peek after the script");
        return _fallback->peek(hi);
    }
    void seed(int) override { throw Exception("Unexpected typed item RNG reseed"); }
    bool consumed() const { return _next == _script.size(); }
    std::vector<int> bounds;

 private:
    std::vector<std::pair<int, int>> _script;
    size_t _next = 0;
    RandomEngine *_fallback;
};

static void expectGenerated(const Item &item, int native) {
    EXPECT_EQ(std::to_underlying(item.itemId), native);
    ASSERT_TRUE(item.mm8RawRecord);
    EXPECT_EQ(item.mm8RawRecord->rawDword(MM8ItemDword::NUMBER), static_cast<uint32_t>(native));
    EXPECT_EQ(item.mm8RawRecord->rawByte(MM8ItemByte::MAX_CHARGES), 0);
    EXPECT_EQ(item.mm8RawRecord->rawByte(MM8ItemByte::PADDING), 0);
    EXPECT_EQ(item.mm8RawRecord->rawByte(MM8ItemByte::OWNER), 0);
    EXPECT_EQ(item.mm8RawRecord->rawByte(MM8ItemByte::BODY_SLOT), 0);
    EXPECT_EQ(bytesOf(captureMM8ItemFields(item, mm8::liveItemDefinition(item.itemId))), bytesOf(*item.mm8RawRecord));
}

struct Created {
    std::string name;
    std::string instance;
    mm8::ClassFormIdentity identity;
    std::array<int, 7> stats;
    std::array<CombinedSkillValue, 39> skills;
    int face;
    int voice;
    size_t activeCount;
    size_t activeRoster;
    std::vector<std::array<uint32_t, 6>> items;
    bool operator==(const Created &) const = default;
};

static Created created() {
    const auto &hero = pParty->pCharacters.rosterAt(0);
    Created result;
    result.name = hero.name;
    result.instance = pParty->pCharacters.mm8BindingForRoster(0).instanceId;
    result.identity = mm8::characterClassIdentity(hero);
    for (int stat = 0; stat < 7; ++stat)
        result.stats[stat] = hero._stats[static_cast<Attribute>(stat)];
    for (int native = 0; native < 39; ++native)
        result.skills[native] = hero.getSkillValue(*mm8::engineSkill(native));
    result.face = hero.uCurrentFace;
    result.voice = hero.uVoiceID;
    result.activeCount = pParty->pCharacters.size();
    result.activeRoster = pParty->pCharacters.rosterIdAt(0);
    for (const auto entry : hero.inventory.entries()) {
        const auto raw = captureMM8ItemFields(*entry, mm8::liveItemDefinition(entry->itemId));
        result.items.push_back({raw.rawDword(MM8ItemDword::NUMBER), raw.rawDword(MM8ItemDword::ENCHANTMENT),
            raw.rawDword(MM8ItemDword::ENCHANTMENT_STRENGTH), raw.rawDword(MM8ItemDword::SPECIAL_ENCHANTMENT),
            raw.rawDword(MM8ItemDword::CHARGES), raw.rawDword(MM8ItemDword::FLAGS)});
    }
    return result;
}

} // namespace typed_generation_test

GAME_TEST(MM8ItemLifecycle, OwnedTypedRingEndpointsReachTheRealGeneratorWithOneChoiceDraw) {
    ASSERT_TRUE(engine->config->gameplay.FixItemGeneration.value()); // Player default. Native comparison is explicit.
    game.runGameRoutine([&] {
        ASSERT_EQ(engine->gameTitle(), GameTitle::MM8);
        ASSERT_EQ(pItemTable->items[static_cast<ItemId>(137)].type, ITEM_TYPE_RING);
        ASSERT_EQ(pItemTable->items[static_cast<ItemId>(138)].type, ITEM_TYPE_RING);
        for (ItemId id : allSpawnableItems()) {
            if (pItemTable->items[id].type == ITEM_TYPE_RING) {
                const int expected = std::to_underlying(id) == 137 ? 20 : std::to_underlying(id) == 138 ? 15 : 0;
                ASSERT_EQ(pItemTable->items[id].uChanceByTreasureLvl[ITEM_TREASURE_LEVEL_2], expected);
            }
        }
        ASSERT_LE(pItemTable->standardEnchantmentChanceForEquipment[ITEM_TREASURE_LEVEL_2] +
            pItemTable->specialEnchantmentChanceForEquipment[ITEM_TREASURE_LEVEL_2], 99u);
        const bool previous = engine->config->gameplay.FixItemGeneration.value();
        ScopeGuard restorePolicy([&] { engine->config->gameplay.FixItemGeneration.setValue(previous); });
        struct Policy { bool fixed; std::array<int, 35> expected; std::array<int, 2> counts; };
        const std::array<Policy, 2> policies = {{
            {false, {137, 137, 137, 137, 137, 137, 137, 137, 137, 137, 137, 137,
                137, 137, 137, 137, 137, 137, 137, 137, 137, 138, 138, 138,
                138, 138, 138, 138, 138, 138, 138, 138, 138, 138, 138}, {21, 14}},
            {true, {137, 137, 137, 137, 137, 137, 137, 137, 137, 137, 137, 137,
                137, 137, 137, 137, 137, 137, 137, 137, 138, 138, 138, 138,
                138, 138, 138, 138, 138, 138, 138, 138, 138, 138, 138}, {20, 15}},
        }};
        for (const auto &policy : policies) {
            SCOPED_TRACE(policy.fixed);
            engine->config->gameplay.FixItemGeneration.setValue(policy.fixed);
            std::array<int, 2> counts{};
            for (int draw = 0; draw < 35; ++draw) {
                SCOPED_TRACE(draw);
                typed_generation_test::Random random({{35, draw}, {100, 99}});
                ScopedRollback<RandomEngine *> restoreRandom(&grng, &random);
                Item item;
                item.mm8RawRecord = sourceRecord(0);
                pItemTable->generateItem(ITEM_TREASURE_LEVEL_2, RANDOM_ITEM_RING, &item);
                ASSERT_NO_FATAL_FAILURE(typed_generation_test::expectGenerated(item, policy.expected[draw]));
                EXPECT_FALSE(item.standardEnchantment);
                EXPECT_EQ(item.specialEnchantment, ITEM_ENCHANTMENT_NULL);
                EXPECT_EQ(random.bounds, (std::vector<int>{35, 100}));
                EXPECT_TRUE(random.consumed());
                if (item.itemId == static_cast<ItemId>(137))
                    ++counts[0];
                if (item.itemId == static_cast<ItemId>(138))
                    ++counts[1];
            }
            EXPECT_EQ(counts, policy.counts);
        }
    });
}

GAME_TEST(MM8ItemLifecycle, DeclaredZeroWeightPoolsReachTheRealFactoryWhileAnyKeepsItsOwnSelection) {
    ASSERT_TRUE(engine->config->gameplay.FixItemGeneration.value());
    game.runGameRoutine([&] {
        struct Case {
            const char *label;
            std::vector<int> weights;
            std::vector<std::pair<int, int>> script;
            int native, fixed;
            std::vector<int> bounds;
        };
        const std::array<Case, 6> cases = {{
            {"leading zero", {0, 5}, {{5, 0}}, 137, 138, {5}},
            {"interior zero endpoint", {2, 0, 3}, {{5, 2}}, 137, 139, {5}},
            {"trailing zero", {5, 0}, {{5, 4}}, 137, 137, {5}},
            {"all zero", {0, 0}, {}, 137, 137, {}},
            {"empty", {}, {}, 1, 1, {}},
            {"single positive", {1}, {{1, 0}}, 137, 137, {1}},
        }};
        const bool previous = engine->config->gameplay.FixItemGeneration.value();
        ScopeGuard restorePolicy([&] { engine->config->gameplay.FixItemGeneration.setValue(previous); });
        for (bool fixed : {false, true}) {
            SCOPED_TRACE(fixed);
            engine->config->gameplay.FixItemGeneration.setValue(fixed);
            for (const auto &entry : cases) {
                SCOPED_TRACE(entry.label);
                auto table = syntheticTable(); // Declared pool fixture.
                for (size_t offset = 0; offset < entry.weights.size(); ++offset) {
                    auto &candidate = table->items[static_cast<ItemId>(137 + offset)];
                    candidate.type = ITEM_TYPE_RING;
                    candidate.uChanceByTreasureLvl[ITEM_TREASURE_LEVEL_2] = entry.weights[offset];
                }
                typed_generation_test::Random random(entry.script);
                ScopedRollback tableGuard(&pItemTable, table.get());
                ScopedRollback<RandomEngine *> randomGuard(&grng, &random);
                Item item;
                item.mm8RawRecord = sourceRecord(0);
                pItemTable->generateItem(ITEM_TREASURE_LEVEL_2, RANDOM_ITEM_RING, &item);
                ASSERT_NO_FATAL_FAILURE(typed_generation_test::expectGenerated(item, fixed ? entry.fixed : entry.native));
                EXPECT_EQ(random.bounds, entry.bounds);
                EXPECT_TRUE(random.consumed());
            }
        }
        engine->config->gameplay.FixItemGeneration.setValue(previous);
        auto table = syntheticTable();
        table->items[static_cast<ItemId>(137)].type = ITEM_TYPE_RING;
        table->items[static_cast<ItemId>(137)].uChanceByTreasureLvl[ITEM_TREASURE_LEVEL_2] = 20;
        table->items[static_cast<ItemId>(138)].type = ITEM_TYPE_RING;
        table->items[static_cast<ItemId>(138)].uChanceByTreasureLvl[ITEM_TREASURE_LEVEL_2] = 15;
        table->itemChanceSumByTreasureLevel[ITEM_TREASURE_LEVEL_2] = 35;
        typed_generation_test::Random random({{100, 99}, {35, 20}});
        ScopedRollback tableGuard(&pItemTable, table.get());
        ScopedRollback<RandomEngine *> randomGuard(&grng, &random);
        Item item;
        pItemTable->generateItem(ITEM_TREASURE_LEVEL_2, RANDOM_ITEM_ANY, &item);
        ASSERT_NO_FATAL_FAILURE(typed_generation_test::expectGenerated(item, previous ? 138 : 137));
        EXPECT_EQ(random.bounds, (std::vector<int>{100, 35}));
        EXPECT_TRUE(random.consumed());
    });
}

static void createWithTypedGenerationPolicy(EngineController &game, TestController &test, CommonTapeRecorder &tapes,
                                            bool fixed, int expectedRing) {
    ASSERT_TRUE(engine->config->gameplay.FixItemGeneration.value());
    const bool previous = engine->config->gameplay.FixItemGeneration.value();
    ScopeGuard restorePolicy([&] {
        game.runGameRoutine([&] { engine->config->gameplay.FixItemGeneration.setValue(previous); });
    });
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_PARTY_CREATION);
    ASSERT_EQ(mm8::characterClassIdentity(pParty->pCharacters.rosterAt(0)), (mm8::ClassFormIdentity{4, std::nullopt}));
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_A, PlatformKey::KEY_R, PlatformKey::KEY_I}) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    ASSERT_EQ(pParty->pCharacters.rosterAt(0).name, "ari");
    game.pressGuiButton("PartyCreation_Skill0");
    game.tick();
    game.pressGuiButton("PartyCreation_Skill1");
    game.tick();
    for (int point = 0; point < 14; ++point) {
        game.pressGuiButton("PartyCreation_Plus0");
        game.tick();
    }
    game.pressGuiButton("PartyCreation_Plus1");
    game.tick();
    ASSERT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 0);
    auto owner = tapes.custom(typed_generation_test::created); // Static callback survives all loading/fatal paths safely.
    test.startTaping();
    game.tick();
    const auto before = owner.back();
    ASSERT_EQ(before.stats, (std::array<int, 7>{25, 12, 11, 11, 11, 11, 11}));
    std::array<CombinedSkillValue, 39> expectedSkills{};
    for (int native : {1, 3, 4, 9})
        expectedSkills[native] = CombinedSkillValue::novice();
    ASSERT_EQ(before.skills, expectedSkills);
    ASSERT_TRUE(before.items.empty());
    ASSERT_EQ(before.instance, "mm8:roster-0");
    ASSERT_EQ(before.activeCount, 1u);
    ASSERT_EQ(before.activeRoster, 0u);
    std::unique_ptr<typed_generation_test::Random> random;
    std::unique_ptr<ScopedRollback<RandomEngine *>> randomGuard;
    ScopeGuard restoreRandom([&] { game.runGameRoutine([&] { randomGuard.reset(); }); });
    game.runGameRoutine([&] {
        engine->config->gameplay.FixItemGeneration.setValue(fixed);
        random = std::make_unique<typed_generation_test::Random>(std::vector<std::pair<int, int>>{{35, 20}, {100, 99}}, grng);
        randomGuard = std::make_unique<ScopedRollback<RandomEngine *>>(&grng, random.get());
    });
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.runGameRoutine([&] {
        ASSERT_EQ(grng, random.get());
        randomGuard.reset(); // Restore on main thread before any post-load UI work.
    });
    ASSERT_TRUE(random->consumed());
    ASSERT_GE(random->bounds.size(), 2u);
    EXPECT_EQ(random->bounds[0], 35);
    EXPECT_EQ(random->bounds[1], 100); // Map loading may legitimately add delegated draws after this producer prefix.
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
    const auto actual = owner.back();
    EXPECT_EQ(actual.name, before.name);
    EXPECT_EQ(actual.instance, before.instance);
    EXPECT_EQ(actual.identity, before.identity);
    EXPECT_EQ(actual.stats, before.stats);
    EXPECT_EQ(actual.skills, before.skills);
    EXPECT_EQ(actual.face, before.face);
    EXPECT_EQ(actual.voice, before.voice);
    EXPECT_EQ(actual.activeCount, before.activeCount);
    EXPECT_EQ(actual.activeRoster, before.activeRoster);
    std::vector<int> ids;
    for (const auto &item : actual.items) {
        ids.push_back(item[0]);
        EXPECT_NE(item[5] & 1u, 0u);
        if (item[0] == 137 || item[0] == 138) {
            EXPECT_EQ(item[0], static_cast<uint32_t>(expectedRing));
            EXPECT_EQ(item[1], 0u);
            EXPECT_EQ(item[2], 0u);
            EXPECT_EQ(item[3], 0u);
        }
    }
    std::ranges::sort(ids);
    EXPECT_EQ(ids, (std::vector<int>{1, 31, 41, 84, expectedRing}));
}

GAME_TEST(MM8ItemLifecycle, ActualCreationOkPublishesTheNativeBoundaryRingToItsRetainedOwner) {
    ASSERT_NO_FATAL_FAILURE(createWithTypedGenerationPolicy(game, test, tapes, false, 137));
}

GAME_TEST(MM8ItemLifecycle, ActualCreationOkPublishesTheDefaultGrayFaceBoundaryRingToItsRetainedOwner) {
    ASSERT_NO_FATAL_FAILURE(createWithTypedGenerationPolicy(game, test, tapes, true, 138));
}

GAME_TEST(MM8ItemLifecycle, OwnedAnyEndpointsKeepTheArtifactRollBeforeTheNativeRawChoice) {
    // Ordinary item selection must consume the artifact trial before the weighted draw.
    const bool initial = engine->config->gameplay.FixItemGeneration.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixItemGeneration.setValue(initial));
    game.runGameRoutine([&] {
        ASSERT_EQ(pItemTable->itemChanceSumByTreasureLevel[ITEM_TREASURE_LEVEL_1], 446);
        ASSERT_EQ(pItemTable->items[static_cast<ItemId>(1)].uChanceByTreasureLvl[ITEM_TREASURE_LEVEL_1], 5);
        constexpr std::array cases = {std::tuple{0, 1, 1}, std::tuple{4, 1, 1}, std::tuple{5, 1, 6}, std::tuple{6, 6, 6}, std::tuple{445, 369, 369}};
        for (bool fixed : {false, true}) {
            SCOPED_TRACE(fixed);
            engine->config->gameplay.FixItemGeneration.setValue(fixed);
            for (const auto &[raw, native, corrected] : cases) {
                SCOPED_TRACE(raw);
                typed_generation_test::Random random({{100, 99}, {446, raw}});
                ScopedRollback<RandomEngine *> guard(&grng, &random);
                Item item;
                pItemTable->generateItem(ITEM_TREASURE_LEVEL_1, RANDOM_ITEM_ANY, &item);
                ASSERT_NO_FATAL_FAILURE(typed_generation_test::expectGenerated(item, fixed ? corrected : native));
                EXPECT_EQ(random.bounds, (std::vector<int>{100, 446}));
                EXPECT_TRUE(random.consumed());
            }
        }
    });
}

GAME_TEST(MM8ItemLifecycle, StandardEnchantmentEndpointsKeepTheFirstNativeAttributeIncludingZero) {
    // A zero roll granted the first standard enchantment even when the equipment had no chance of rolling it.
    const bool initial = engine->config->gameplay.FixItemGeneration.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixItemGeneration.setValue(initial));
    game.runGameRoutine([&] {
        ASSERT_EQ(pItemTable->standardEnchantmentChanceSumByItemType[ITEM_TYPE_RING], 205);
        ASSERT_EQ(pItemTable->standardEnchantments[ATTRIBUTE_MIGHT].chanceByItemType[ITEM_TYPE_RING], 10);
        ASSERT_EQ(pItemTable->standardEnchantments[ATTRIBUTE_INTELLIGENCE].chanceByItemType[ITEM_TYPE_RING], 10);
        constexpr std::array cases = {std::tuple{0, 1, 1}, std::tuple{9, 1, 1}, std::tuple{10, 1, 2}, std::tuple{11, 2, 2}, std::tuple{204, 21, 21}};
        for (bool fixed : {false, true}) {
            SCOPED_TRACE(fixed);
            engine->config->gameplay.FixItemGeneration.setValue(fixed);
            for (const auto &[raw, native, corrected] : cases) {
                SCOPED_TRACE(raw);
                typed_generation_test::Random random({{35, 0}, {100, 0}, {205, raw}, {5, 0}});
                ScopedRollback<RandomEngine *> guard(&grng, &random);
                Item item;
                pItemTable->generateItem(ITEM_TREASURE_LEVEL_2, RANDOM_ITEM_RING, &item);
                ASSERT_NO_FATAL_FAILURE(typed_generation_test::expectGenerated(item, 137));
                const auto wire = captureMM8ItemFields(item, mm8::liveItemDefinition(item.itemId));
                EXPECT_EQ(wire.rawDword(MM8ItemDword::ENCHANTMENT), static_cast<uint32_t>(fixed ? corrected : native));
                EXPECT_EQ(wire.rawDword(MM8ItemDword::ENCHANTMENT_STRENGTH), 1u);
                EXPECT_EQ(wire.rawDword(MM8ItemDword::SPECIAL_ENCHANTMENT), 0u);
                EXPECT_EQ(random.bounds, (std::vector<int>{35, 100, 205, 5}));
                EXPECT_TRUE(random.consumed());
            }
            ASSERT_EQ(pItemTable->standardEnchantments[ATTRIBUTE_MIGHT].chanceByItemType[ITEM_TYPE_SHIELD], 0);
            typed_generation_test::Random random({{30, 0}, {100, 0}, {100, 0}, {5, 0}});
            ScopedRollback<RandomEngine *> guard(&grng, &random);
            Item item;
            pItemTable->generateItem(ITEM_TREASURE_LEVEL_2, RANDOM_ITEM_SHIELD, &item);
            EXPECT_EQ(item.type(), ITEM_TYPE_SHIELD);
            EXPECT_EQ(item.standardEnchantment, fixed ? ATTRIBUTE_HEALTH : ATTRIBUTE_MIGHT);
            EXPECT_EQ(item.standardEnchantmentStrength, 1);
            EXPECT_TRUE(random.consumed());
        }
    });
}

namespace special_generation_test {

class ChoiceRandom : public RandomEngine {
 public:
    explicit ChoiceRandom(int raw) : _raw(raw) {}
    float randomFloat() override { bounds.push_back(-1); return 0; }
    int random(int hi) override {
        const size_t index = bounds.size();
        bounds.push_back(hi);
        const int value = index == 1 ? 40 : index == 2 ? (_raw < 0 ? hi - 1 : _raw) : 0;
        return hi > 0 && value >= 0 && value < hi ? value : 0;
    }
    int peek(int hi) const override {
        const int value = bounds.size() == 1 ? 40 : bounds.size() == 2 ? (_raw < 0 ? hi - 1 : _raw) : 0;
        return hi > 0 && value >= 0 && value < hi ? value : 0;
    }
    void seed(int) override { bounds.push_back(-2); }
    std::vector<int> bounds;

 private:
    int _raw;
};

} // namespace special_generation_test

GAME_TEST(MM8ItemLifecycle, OwnedSpecialEnchantmentBoundaryRetainsItsNativeOneBasedChoice) {
    ASSERT_EQ(pItemTable->standardEnchantmentChanceForEquipment[ITEM_TREASURE_LEVEL_3], 40u);
    ASSERT_EQ(pItemTable->specialEnchantmentChanceForEquipment[ITEM_TREASURE_LEVEL_3], 10u);
    const std::array<std::pair<int, int>, 2> cases = {{{9, 1}, {10, 22}}};
    for (const auto &[raw, special] : cases) {
        SCOPED_TRACE(raw);
        special_generation_test::ChoiceRandom random(raw);
        Item item;
        game.runGameRoutine([&] {
            ScopedRollback<RandomEngine *> guard(&grng, &random);
            pItemTable->generateItem(ITEM_TREASURE_LEVEL_3, RANDOM_ITEM_RING, &item);
        });
        ASSERT_NO_FATAL_FAILURE(typed_generation_test::expectGenerated(item, 137));
        const auto wire = captureMM8ItemFields(item, mm8::liveItemDefinition(item.itemId));
        EXPECT_EQ(wire.rawDword(MM8ItemDword::ENCHANTMENT), 0u);
        EXPECT_EQ(wire.rawDword(MM8ItemDword::SPECIAL_ENCHANTMENT), static_cast<uint32_t>(special));
        EXPECT_EQ(random.bounds, (std::vector<int>{76, 100, 105}));
    }
}

GAME_TEST(MM8ItemLifecycle, OwnedSpecialCatalogFrontierUsesOnlyTheNativeSeventyOneRows) {
    // Native MM8 loads 72 definitions and randomly generates from IDs 1..71.
    special_generation_test::ChoiceRandom random(-1);
    Item item;
    game.runGameRoutine([&] {
        ScopedRollback<RandomEngine *> guard(&grng, &random);
        pItemTable->generateItem(ITEM_TREASURE_LEVEL_3, RANDOM_ITEM_RING, &item);
    });
    ASSERT_NO_FATAL_FAILURE(typed_generation_test::expectGenerated(item, 137));
    const auto wire = captureMM8ItemFields(item, mm8::liveItemDefinition(item.itemId));
    EXPECT_EQ(wire.rawDword(MM8ItemDword::ENCHANTMENT), 0u);
    EXPECT_EQ(wire.rawDword(MM8ItemDword::SPECIAL_ENCHANTMENT), 62u);
    EXPECT_EQ(random.bounds, (std::vector<int>{76, 100, 105}));
}

GAME_TEST(MM8ItemLifecycle, ActualCreationOkPublishesTheNativeStandardEnchantmentBoundaryToItsRetainedOwner) {
    // With the fix disabled, creation keeps the native enchantment at the first positive cumulative boundary.
    const bool initial = engine->config->gameplay.FixItemGeneration.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixItemGeneration.setValue(initial));
    engine->config->gameplay.FixItemGeneration.setValue(false);
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_PARTY_CREATION);
    ASSERT_EQ(mm8::characterClassIdentity(pParty->pCharacters.rosterAt(0)), (mm8::ClassFormIdentity{4, std::nullopt}));
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_A, PlatformKey::KEY_R, PlatformKey::KEY_I}) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    ASSERT_EQ(pParty->pCharacters.rosterAt(0).name, "ari");
    game.pressGuiButton("PartyCreation_Skill0");
    game.tick();
    game.pressGuiButton("PartyCreation_Skill1");
    game.tick();
    for (int point = 0; point < 14; ++point) {
        game.pressGuiButton("PartyCreation_Plus0");
        game.tick();
    }
    game.pressGuiButton("PartyCreation_Plus1");
    game.tick();
    ASSERT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 0);
    auto owner = tapes.custom(typed_generation_test::created); // Static callback survives all loading/fatal paths safely.
    test.startTaping();
    game.tick();
    const auto before = owner.back();
    ASSERT_EQ(before.stats, (std::array<int, 7>{25, 12, 11, 11, 11, 11, 11}));
    std::array<CombinedSkillValue, 39> expectedSkills{};
    for (int native : {1, 3, 4, 9})
        expectedSkills[native] = CombinedSkillValue::novice();
    ASSERT_EQ(before.skills, expectedSkills);
    ASSERT_TRUE(before.items.empty());
    ASSERT_EQ(before.instance, "mm8:roster-0");
    ASSERT_EQ(before.activeCount, 1u);
    ASSERT_EQ(before.activeRoster, 0u);
    std::unique_ptr<typed_generation_test::Random> random;
    std::unique_ptr<ScopedRollback<RandomEngine *>> randomGuard;
    ScopeGuard restoreRandom([&] { game.runGameRoutine([&] { randomGuard.reset(); }); });
    game.runGameRoutine([&] {
        random = std::make_unique<typed_generation_test::Random>(std::vector<std::pair<int, int>>{{35, 0}, {100, 0}, {205, 10}, {5, 0}}, grng);
        randomGuard = std::make_unique<ScopedRollback<RandomEngine *>>(&grng, random.get());
    });
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.runGameRoutine([&] {
        ASSERT_EQ(grng, random.get());
        randomGuard.reset(); // Restore on main thread before any post-load UI work.
    });
    ASSERT_TRUE(random->consumed());
    ASSERT_GE(random->bounds.size(), 4u);
    EXPECT_EQ(random->bounds[0], 35);
    EXPECT_EQ(random->bounds[1], 100);
    EXPECT_EQ(random->bounds[2], 205);
    EXPECT_EQ(random->bounds[3], 5); // Later map-loading draws are delegated, not counted as part of this prefix.
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
    const auto actual = owner.back();
    EXPECT_EQ(actual.name, before.name);
    EXPECT_EQ(actual.instance, before.instance);
    EXPECT_EQ(actual.identity, before.identity);
    EXPECT_EQ(actual.stats, before.stats);
    EXPECT_EQ(actual.skills, before.skills);
    EXPECT_EQ(actual.face, before.face);
    EXPECT_EQ(actual.voice, before.voice);
    EXPECT_EQ(actual.activeCount, before.activeCount);
    EXPECT_EQ(actual.activeRoster, before.activeRoster);
    std::vector<int> ids;
    for (const auto &item : actual.items) {
        ids.push_back(item[0]);
        EXPECT_NE(item[5] & 1u, 0u);
        if (item[0] == 137 || item[0] == 138) {
            EXPECT_EQ(item[0], 137u);
            EXPECT_EQ(item[1], 1u);
            EXPECT_EQ(item[2], 1u);
            EXPECT_EQ(item[3], 0u);
        }
    }
    std::ranges::sort(ids);
    EXPECT_EQ(ids, (std::vector<int>{1, 31, 41, 84, 137}));
}


namespace forced_generation_test {

// A scripted -1 requests the last value of the actual bounded range.
class ScriptRandom : public RandomEngine {
 public:
    explicit ScriptRandom(std::vector<std::pair<int, int>> script) : _script(std::move(script)) {}
    float randomFloat() override { bounds.push_back(-1); return 0; }
    int random(int hi) override {
        bounds.push_back(hi);
        const size_t index = _next++;
        if (index >= _script.size())
            return 0;
        const int value = _script[index].second == -1 ? hi - 1 : _script[index].second;
        return hi > 0 && value >= 0 && value < hi ? value : 0;
    }
    int peek(int hi) const override {
        if (_next >= _script.size() || hi <= 0)
            return 0;
        return _script[_next].second == -1 ? hi - 1 : _script[_next].second % hi;
    }
    void seed(int) override { bounds.push_back(-2); }
    bool consumed() const { return _next == _script.size(); }
    std::vector<int> expectedBounds() const {
        std::vector<int> result;
        for (const auto &[bound, value] : _script)
            result.push_back(bound);
        return result;
    }
    std::vector<int> bounds;

 private:
    std::vector<std::pair<int, int>> _script;
    size_t _next = 0;
};

class CallerRandom : public RandomEngine {
 public:
    float randomFloat() override { bounds.push_back(-1); return 0.0f; }
    int random(int hi) override {
        if (hi <= 0)
            throw Exception("Invalid forced-caller random bound {}", hi);
        bounds.push_back(hi);
        return hi == 100 ? 99 : 0;
    }
    int peek(int hi) const override { return hi == 100 ? 99 : 0; }
    void seed(int) override { bounds.push_back(-2); }
    std::vector<int> bounds;
};

static MM8ItemRecord expectedItem(int id, int standard, int strength, int special, uint32_t flags) {
    MM8ItemRecord result;
    result.setRawDword(MM8ItemDword::NUMBER, id);
    result.setRawDword(MM8ItemDword::ENCHANTMENT, standard);
    result.setRawDword(MM8ItemDword::ENCHANTMENT_STRENGTH, strength);
    result.setRawDword(MM8ItemDword::SPECIAL_ENCHANTMENT, special);
    result.setRawDword(MM8ItemDword::FLAGS, flags);
    return result;
}

static std::array<std::string, 140> chestRecords(const Chest &chest) {
    std::array<std::string, 140> result;
    const auto context = mm8::liveInventoryContext();
    for (int i = 0; i < 140; ++i) {
        const auto entry = chest.inventory.entry(i);
        const Item value = entry ? *entry : chest.inventory.vacantItem(i);
        result[i] = bytesOf(captureMM8WorldItem(value, context));
    }
    return result;
}

static void seedChest(bool canaries) {
    Chest_MM7 wire{};
    wire.chestTypeId = 3;
    wire.flags = std::to_underlying(CHEST_TRAPPED | CHEST_OPENED);
    auto marker = canaries ? sourceRecord(-7) : MM8ItemRecord();
    marker.setRawDword(MM8ItemDword::NUMBER, static_cast<uint32_t>(-7));
    std::memcpy(&wire.items[0], marker.bytes().data(), MM8ItemRecord::byteSize);
    const auto unrelated = expectedItem(137, 1, 3, 0, 1);
    std::memcpy(&wire.items[1], unrelated.bytes().data(), MM8ItemRecord::byteSize);
    vChests = std::vector<Chest>(1);
    applyMM8Chest(wire, mm8::nativeChestSizes()[3], mm8::liveInventoryContext(), &vChests[0]);
    ASSERT_EQ(vChests[0].inventory.gridSize(), Sizei(9, 9));
    ASSERT_EQ(vChests[0].inventory.size(), 2);
}

static EvtInstruction summon(int code) {
    EvtInstruction result(EVENT_SummonItem);
    result.gameTitle = GameTitle::MM8;
    result.data.summon_item_descr.item = code;
    result.data.summon_item_descr.x = static_cast<int>(pParty->pos.x);
    result.data.summon_item_descr.y = static_cast<int>(pParty->pos.y);
    result.data.summon_item_descr.z = static_cast<int>(pParty->pos.z) + 100;
    result.data.summon_item_descr.speed = 0;
    result.data.summon_item_descr.count = 1;
    result.data.summon_item_descr.random_rotate = false;
    return result;
}

static std::vector<std::string> summonedItems() {
    std::vector<std::string> result;
    for (const SpriteObject &sprite : pSpriteObjects)
        if (sprite.uObjectDescID && sprite.containing_item.itemId == static_cast<ItemId>(138))
            result.push_back(bytesOf(captureMM8WorldItem(sprite.containing_item, mm8::liveInventoryContext())));
    return result;
}

} // namespace forced_generation_test

GAME_TEST(MM8ItemLifecycle, ForcedModePreservesNativeDrawsAndOrdinaryZeroChanceReturns) {
    ASSERT_TRUE(engine->config->gameplay.FixItemGeneration.value());
    game.runGameRoutine([&] {
        struct Case {
            bool forced;
            ItemTreasureLevel level;
            RandomItemType kind;
            std::vector<std::pair<int, int>> script;
            int id, standard, strength, special;
        };
        const std::array<Case, 6> cases = {{
            {false, ITEM_TREASURE_LEVEL_2, RANDOM_ITEM_RING, {{35, 0}, {100, 99}}, 137, 0, 0, 0},
            {true, ITEM_TREASURE_LEVEL_2, RANDOM_ITEM_RING, {{35, 0}, {100, 99}, {40, 0}, {205, 0}, {5, 0}}, 137, 1, 1, 0},
            {true, ITEM_TREASURE_LEVEL_3, RANDOM_ITEM_RING, {{76, 0}, {100, 99}, {50, 40}, {105, 10}}, 137, 0, 0, 22},
            {true, ITEM_TREASURE_LEVEL_3, RANDOM_ITEM_RING, {{76, 0}, {100, 99}, {50, 40}, {105, -1}}, 137, 0, 0, 62},
            {false, ITEM_TREASURE_LEVEL_6, RANDOM_ITEM_ANY, {{100, 99}, {775, 0}, {100, 99}}, 5, 0, 0, 0},
            {true, ITEM_TREASURE_LEVEL_6, RANDOM_ITEM_ANY, {{100, 99}, {775, 0}, {100, 99}, {120, 0}}, 5, 0, 0, 2},
        }};
        const auto ledger = pParty->mm8GeneratedArtifacts;
        for (const auto &entry : cases) {
            SCOPED_TRACE(fmt::format("forced={} level={} kind={}", entry.forced, std::to_underlying(entry.level), std::to_underlying(entry.kind)));
            ASSERT_GT(pItemTable->items[static_cast<ItemId>(entry.id)].identifyAndRepairDifficulty, 0);
            forced_generation_test::ScriptRandom random(entry.script);
            ScopedRollback<RandomEngine *> restore(&grng, &random);
            Item item;
            item.mm8RawRecord = sourceRecord(0);
            if (entry.forced)
                pItemTable->generateMM8ItemWithForcedEnchantment(entry.level, entry.kind, &item);
            else
                pItemTable->generateItem(entry.level, entry.kind, &item);
            const auto expected = forced_generation_test::expectedItem(entry.id, entry.standard, entry.strength, entry.special, 0);
            EXPECT_EQ(bytesOf(captureMM8WorldItem(item, mm8::liveInventoryContext())), bytesOf(expected));
            EXPECT_TRUE(random.consumed());
            EXPECT_EQ(random.bounds, random.expectedBounds());
            EXPECT_EQ(pParty->mm8GeneratedArtifacts, ledger);
        }
        // Declared single-candidate equipment/weapon fixtures: zero native chance returns before force handling.
        for (bool weapon : {false, true}) {
            for (bool forced : {false, true}) {
                SCOPED_TRACE(fmt::format("zero chance weapon={} forced={}", weapon, forced));
                auto table = syntheticTable();
                const int native = weapon ? 1 : 137;
                auto &definition = table->items[static_cast<ItemId>(native)];
                definition.type = weapon ? ITEM_TYPE_SINGLE_HANDED : ITEM_TYPE_RING;
                definition.uChanceByTreasureLvl[ITEM_TREASURE_LEVEL_1] = 1;
                ScopedRollback restoreTable(&pItemTable, table.get());
                forced_generation_test::ScriptRandom random({{1, 0}});
                ScopedRollback<RandomEngine *> restoreRandom(&grng, &random);
                Item item;
                item.mm8RawRecord = sourceRecord(0);
                const auto kind = weapon ? RANDOM_ITEM_WEAPON : RANDOM_ITEM_RING;
                if (forced)
                    pItemTable->generateMM8ItemWithForcedEnchantment(ITEM_TREASURE_LEVEL_1, kind, &item);
                else
                    pItemTable->generateItem(ITEM_TREASURE_LEVEL_1, kind, &item);
                EXPECT_EQ(bytesOf(captureMM8WorldItem(item, mm8::liveInventoryContext())),
                    bytesOf(forced_generation_test::expectedItem(native, 0, 0, 0, 1)));
                EXPECT_EQ(random.bounds, std::vector<int>({1}));
                EXPECT_TRUE(random.consumed());
                EXPECT_EQ(pParty->mm8GeneratedArtifacts, ledger);
            }
        }
    });
}

GAME_TEST(MM8ItemLifecycle, ExhaustedArtifactChestUsesForcedFallbackWithoutChangingTheLedger) {
    ASSERT_TRUE(engine->config->gameplay.FixItemGeneration.value());
    ASSERT_NO_FATAL_FAILURE(createLifecycleHero(game));
    game.runGameRoutine([&] {
        ScopedRollback restoreChests(&vChests, vChests);
        ScopedRollback restoreLedger(&pParty->mm8GeneratedArtifacts, pParty->mm8GeneratedArtifacts);
        ASSERT_NO_FATAL_FAILURE(forced_generation_test::seedChest(true));
        pParty->mm8GeneratedArtifacts.fill(true);
        const auto beforeLedger = pParty->mm8GeneratedArtifacts;
        const auto beforeRecords = forced_generation_test::chestRecords(vChests[0]);
        const auto geometry = vChests[0].inventory.entry(1).geometry();
        forced_generation_test::ScriptRandom random({{100, 0}, {5, 0}, {1, 0}, {100, 99}, {775, 0}, {100, 99}, {120, 0}});
        {
            ScopedRollback<RandomEngine *> restore(&grng, &random);
            GenerateMM8ItemsInChest();
        }
        EXPECT_TRUE(random.consumed());
        EXPECT_EQ(random.bounds, std::vector<int>({100, 5, 1, 100, 775, 100, 120}));
        EXPECT_EQ(pParty->mm8GeneratedArtifacts, beforeLedger);
        auto expectedRecords = beforeRecords;
        expectedRecords[0] = bytesOf(forced_generation_test::expectedItem(5, 0, 0, 2, 0));
        EXPECT_EQ(forced_generation_test::chestRecords(vChests[0]), expectedRecords);
        EXPECT_EQ(vChests[0].inventory.size(), 2);
        EXPECT_EQ(vChests[0].inventory.entry(1).geometry(), geometry);
        EXPECT_EQ(vChests[0].chestTypeId, 3);
        EXPECT_EQ(vChests[0].flags, CHEST_TRAPPED | CHEST_OPENED);
        // One available artifact selects it directly. No artifact trial or forced ordinary fallback is permitted.
        ASSERT_NO_FATAL_FAILURE(forced_generation_test::seedChest(false));
        pParty->mm8GeneratedArtifacts.fill(true);
        pParty->mm8GeneratedArtifacts[0] = false;
        const auto beforeAvailable = forced_generation_test::chestRecords(vChests[0]);
        forced_generation_test::ScriptRandom available({{100, 0}, {5, 0}, {1, 0}, {1, 0}});
        {
            ScopedRollback<RandomEngine *> restore(&grng, &available);
            GenerateMM8ItemsInChest();
        }
        EXPECT_TRUE(available.consumed());
        EXPECT_EQ(available.bounds, std::vector<int>({100, 5, 1, 1}));
        auto expectedLedger = beforeLedger;
        EXPECT_EQ(pParty->mm8GeneratedArtifacts, expectedLedger);
        ASSERT_TRUE(vChests[0].inventory.entry(0));
        EXPECT_EQ(std::to_underlying(vChests[0].inventory.entry(0)->itemId), 500);
        const auto afterAvailable = forced_generation_test::chestRecords(vChests[0]);
        for (int i = 1; i < 140; ++i)
            EXPECT_EQ(afterAvailable[i], beforeAvailable[i]);
        EXPECT_EQ(vChests[0].inventory.size(), 2);
    });
}

GAME_TEST(MM8ItemLifecycle, EncodedSummonItemUsesForcedGenerationBeforeTheAuthoredIdRebind) {
    ASSERT_TRUE(engine->config->gameplay.FixItemGeneration.value());
    ASSERT_NO_FATAL_FAILURE(createLifecycleHero(game));
    game.goToGame();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    // Exact producer subscene pins the native code2138 without unrelated world-frame draws.
    game.runGameRoutine([&] {
        ScopedRollback restoreSprites(&pSpriteObjects, std::vector<SpriteObject>());
        const auto ledger = pParty->mm8GeneratedArtifacts;
        forced_generation_test::ScriptRandom random({{35, 0}, {100, 99}, {40, 0}, {205, 0}, {5, 0}});
        {
            ScopedRollback<RandomEngine *> restoreRandom(&grng, &random);
            EvtInterpreter interpreter;
            EXPECT_EQ(interpreter.executeInstruction(forced_generation_test::summon(2138)).type, EVT_FLOW_NEXT);
        }
        EXPECT_TRUE(random.consumed());
        EXPECT_EQ(random.bounds, std::vector<int>({35, 100, 40, 205, 5}));
        ASSERT_EQ(pSpriteObjects.size(), 1u);
        EXPECT_EQ(bytesOf(captureMM8WorldItem(pSpriteObjects[0].containing_item, mm8::liveInventoryContext())),
            bytesOf(forced_generation_test::expectedItem(138, 1, 1, 0, 1)));
        EXPECT_EQ(pParty->mm8GeneratedArtifacts, ledger);
        // A literal by-ID event is distinct: no random-generation or enchantment-mode call.
        pSpriteObjects.clear();
        forced_generation_test::ScriptRandom noDraw({});
        {
            ScopedRollback<RandomEngine *> restoreRandom(&grng, &noDraw);
            EvtInterpreter interpreter;
            EXPECT_EQ(interpreter.executeInstruction(forced_generation_test::summon(138)).type, EVT_FLOW_NEXT);
        }
        EXPECT_TRUE(noDraw.bounds.empty());
        ASSERT_EQ(pSpriteObjects.size(), 1u);
        EXPECT_EQ(bytesOf(captureMM8WorldItem(pSpriteObjects[0].containing_item, mm8::liveInventoryContext())),
            bytesOf(forced_generation_test::expectedItem(138, 0, 0, 0, 1)));
    });
    // Declared event payload on real well geometry.
    int faceId = -1;
    for (int i = 0; i < std::ssize(pOutdoor->faces); ++i)
        if (pOutdoor->faces[i].eventId == 102 && pOutdoor->faces[i].Clickable()) {
            faceId = i;
            break;
        }
    ASSERT_GE(faceId, 0);
    // Event IDs share the face's uint16 domain. Do not replace an authored program or another face's event.
    int eventId = 60000;
    for (; eventId <= 65000; ++eventId) {
        if (!engine->_localEventMap.hasEvent(eventId) &&
            std::ranges::none_of(pOutdoor->faces, [eventId](const BLVFace &face) { return face.eventId == eventId; }))
            break;
    }
    ASSERT_LE(eventId, 65000);
    auto savedEvents = engine->_localEventMap;
    const int savedEvent = pOutdoor->faces[faceId].eventId;
    std::vector<SpriteObject> savedSprites;
    std::unique_ptr<forced_generation_test::CallerRandom> random;
    std::unique_ptr<ScopedRollback<RandomEngine *>> randomGuard;
    ScopeGuard restore([&] {
        if (test.isTaping())
            test.stopTaping();
        game.runGameRoutine([&] {
            randomGuard.reset();
            pOutdoor->faces[faceId].eventId = savedEvent;
            engine->_localEventMap = std::move(savedEvents);
            pSpriteObjects = std::move(savedSprites);
        });
    });
    game.runGameRoutine([&] {
        savedSprites = std::move(pSpriteObjects);
        pSpriteObjects.clear();
        auto instruction = forced_generation_test::summon(2138);
        engine->_localEventMap.add(eventId, instruction);
        EvtInstruction end(EVENT_Exit);
        end.gameTitle = GameTitle::MM8;
        end.step = 1;
        engine->_localEventMap.add(eventId, end);
        pOutdoor->faces[faceId].eventId = static_cast<uint16_t>(eventId);
        random = std::make_unique<forced_generation_test::CallerRandom>();
        randomGuard = std::make_unique<ScopedRollback<RandomEngine *>>(&grng, random.get());
    });
    auto emitted = tapes.custom(forced_generation_test::summonedItems);
    auto messages = tapes.uiMessages();
    auto ledger = tapes.custom([] { return pParty->mm8GeneratedArtifacts; });
    test.startTaping();
    game.tick();
    ASSERT_TRUE(emitted.back().empty());
    const auto beforeLedger = ledger.back();
    ASSERT_NO_FATAL_FAILURE(clickEventFace(game, eventId));
    EXPECT_CONTAINS(messages.flatten(), UIMSG_MouseLeftClickInScreen);
    EXPECT_EQ(emitted.back(), std::vector<std::string>({bytesOf(forced_generation_test::expectedItem(138, 1, 1, 0, 1))}));
    EXPECT_EQ(ledger.back(), beforeLedger);
    bool retainedRandom = false;
    game.runGameRoutine([&] {
        retainedRandom = grng == random.get();
        randomGuard.reset();
    });
    EXPECT_TRUE(retainedRandom);
    EXPECT_EQ(std::ranges::count(random->bounds, -2), 0);
}

namespace forced_generation_test {

struct DragonOwner {
    size_t roster;
    const Character *body;
    std::string name, biography, instance, definition;
    uint32_t definitionVersion;
    std::array<int, 7> stats;
    std::array<int, 6> resistances;
    std::array<CombinedSkillValue, 39> skills;
    std::vector<int> known;
    std::vector<std::string> items;
    std::vector<int> ids;
    std::vector<int> gear;
    std::vector<std::array<uint32_t, 3>> enchantments;
    mm8::ClassFormIdentity identity;
    uint64_t experience;
    int birthYear, level, face, voice, points, receipt, page, health, mana;
    bool operator==(const DragonOwner &) const = default;
};

static std::vector<DragonOwner> dragonOwners() {
    std::vector<DragonOwner> result;
    for (size_t roster : {8, 16, 24, 32}) {
        const auto &binding = pParty->pCharacters.mm8BindingForRoster(roster);
        if (binding.instanceId.empty())
            return {};
        const auto &hero = pParty->pCharacters.rosterAt(roster);
        DragonOwner value{};
        value.roster = roster;
        value.body = &hero;
        value.name = hero.name;
        value.biography = hero.mm8Biography;
        value.instance = binding.instanceId;
        value.definition = binding.definitionId;
        value.definitionVersion = binding.definitionVersion;
        for (Attribute stat : allStatAttributes())
            value.stats[std::to_underlying(stat)] = hero._stats[stat];
        value.resistances = {hero.sResFireBase, hero.sResAirBase, hero.sResWaterBase, hero.sResEarthBase, hero.sResMindBase, hero.sResBodyBase};
        for (int native = 0; native < 39; ++native)
            value.skills[native] = hero.getSkillValue(*mm8::engineSkill(native));
        for (int native = 1; native <= 132; ++native)
            if (const auto spell = mm8::engineSpell(native); spell && hero.knowsSpell(*spell))
                value.known.push_back(native);
        for (const auto entry : hero.inventory.entries()) {
            const int id = std::to_underlying(entry->itemId);
            const auto raw = captureMM8ItemFields(*entry, mm8::liveItemDefinition(entry->itemId));
            value.ids.push_back(id);
            value.items.push_back(fmt::format("{}:{}:{},{},{},{}:{}:", entry.index(), std::to_underlying(entry.zone()),
                entry.geometry().x, entry.geometry().y, entry.geometry().w, entry.geometry().h, std::to_underlying(entry.slot())) + bytesOf(raw));
            if (id >= 137 && id <= 151) {
                value.gear.push_back(id);
                value.enchantments.push_back({raw.rawDword(MM8ItemDword::ENCHANTMENT),
                    raw.rawDword(MM8ItemDword::ENCHANTMENT_STRENGTH), raw.rawDword(MM8ItemDword::SPECIAL_ENCHANTMENT)});
            }
        }
        std::ranges::sort(value.ids);
        std::ranges::sort(value.gear);
        value.identity = mm8::characterClassIdentity(hero);
        value.experience = hero.experience;
        value.birthYear = hero.uBirthYear;
        value.level = hero.uLevel;
        value.face = hero.uCurrentFace;
        value.voice = hero.uVoiceID;
        value.points = hero.uSkillPoints;
        value.receipt = hero.mm8RosterReceiptBit;
        value.page = hero.mm8SpellbookPage;
        value.health = hero.health;
        value.mana = hero.mana;
        result.push_back(std::move(value));
    }
    return result;
}

} // namespace forced_generation_test

static void initializeDragonOwnersWithTypedPolicy(EngineController &game, TestController &test, CommonTapeRecorder &tapes, bool fixed) {
    ASSERT_TRUE(engine->config->gameplay.FixItemGeneration.value());
    const bool previous = engine->config->gameplay.FixItemGeneration.value();
    ScopeGuard restorePolicy([&] {
        game.runGameRoutine([&] { engine->config->gameplay.FixItemGeneration.setValue(previous); });
    });
    std::unique_ptr<forced_generation_test::CallerRandom> random;
    std::unique_ptr<ScopedRollback<RandomEngine *>> randomGuard;
    ScopeGuard restoreRandom([&] { game.runGameRoutine([&] { randomGuard.reset(); }); });
    game.runGameRoutine([&] {
        engine->config->gameplay.FixItemGeneration.setValue(fixed);
        random = std::make_unique<forced_generation_test::CallerRandom>();
        randomGuard = std::make_unique<ScopedRollback<RandomEngine *>>(&grng, random.get());
    });
    // Install before the actual button: Party::Reset creates the native retained roster before creation opens.
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    bool retainedRandom = false;
    game.runGameRoutine([&] {
        retainedRandom = grng == random.get();
        randomGuard.reset();
    });
    EXPECT_TRUE(retainedRandom);
    ASSERT_EQ(current_screen_type, SCREEN_PARTY_CREATION);
    ASSERT_EQ(pParty->pCharacters.size(), 1u);
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(0), 0u);
    ASSERT_FALSE(random->bounds.empty());
    EXPECT_EQ(std::ranges::count(random->bounds, -2), 0);
    auto owners = tapes.custom(forced_generation_test::dragonOwners);
    auto ledger = tapes.custom([] { return pParty->mm8GeneratedArtifacts; });
    test.startTaping();
    game.tick();
    const auto initial = owners.back();
    ASSERT_EQ(initial.size(), 4u);
    // Original MM8 initialization at 0x492370..0x4923D8 reserves these twelve artifacts.
    std::array<bool, 43> expectedLedger{};
    for (int id : {501, 502, 503, 504, 508, 509, 516, 519, 523, 539, 540, 541})
        expectedLedger[id - 500] = true;
    const auto initialLedger = ledger.back();
    EXPECT_EQ(initialLedger, expectedLedger);
    // Independent numeric original-roster fixtures. Names and biographies remain source-owned runtime copies.
    struct Expected {
        int roster, nativeClass, level, face, voice, birthYear, points;
        uint64_t experience;
        std::array<int, 7> stats;
        std::array<int, 6> resistances;
        std::vector<std::array<int, 3>> skills;
        std::vector<int> known, gear;
    };
    const std::array<Expected, 4> expected = {{
        {8, 14, 5, 24, 24, 1129, 16, 10000,
            {30, 17, 9, 21, 13, 11, 7}, {5, 5, 5, 5, 5, 5},
            {{23, 2, 1}, {24, 1, 1}, {25, 1, 1}, {27, 1, 1}, {28, 1, 1},
                {29, 2, 1}, {30, 2, 1}, {34, 1, 1}, {37, 2, 1}, {38, 2, 1}}, {122}, {138, 139, 140, 148}},
        {16, 14, 15, 25, 25, 1120, 19, 105000,
            {50, 23, 9, 30, 13, 17, 16}, {0, 0, 0, 0, 0, 0},
            {{23, 4, 2}, {24, 4, 2}, {25, 4, 2}, {27, 4, 2}, {28, 4, 2},
                {29, 4, 2}, {30, 4, 2}, {37, 3, 1}, {38, 3, 1}}, {122, 123}, {138, 139, 140, 148}},
        {24, 15, 30, 24, 24, 1135, 44, 435000,
            {50, 23, 9, 30, 15, 17, 14}, {0, 0, 0, 0, 0, 0},
            {{23, 9, 3}, {24, 8, 3}, {25, 7, 2}, {27, 8, 3}, {28, 7, 3},
                {29, 10, 4}, {30, 4, 2}, {37, 7, 3}, {38, 10, 4}}, {122, 123, 124}, {142, 142, 143, 148}},
        {32, 15, 50, 25, 25, 1131, 0, 1225000,
            {100, 27, 13, 45, 23, 27, 17}, {0, 0, 0, 0, 0, 0},
            {{23, 11, 4}, {24, 10, 3}, {25, 10, 2}, {27, 9, 3}, {28, 9, 3},
                {29, 11, 4}, {30, 9, 2}, {34, 10, 3}, {37, 10, 3}, {38, 11, 4}}, {122, 123, 124, 125}, {138, 139, 140, 148}},
    }};
    const auto source = mm8::parseRoster(engine->resources()->eventsData("roster.txt"));
    int mandatory = 0;
    for (size_t i = 0; i < expected.size(); ++i) {
        const auto &native = expected[i];
        const auto &actual = initial[i];
        SCOPED_TRACE(native.roster);
        EXPECT_EQ(actual.roster, native.roster);
        EXPECT_EQ(actual.instance, fmt::format("mm8:roster-{}", native.roster));
        EXPECT_EQ(actual.definition, fmt::format("mm8:roster-{}", native.roster));
        EXPECT_EQ(actual.definitionVersion, 1u);
        EXPECT_EQ(actual.identity, (mm8::ClassFormIdentity{native.nativeClass, std::nullopt}));
        EXPECT_EQ(actual.level, native.level);
        EXPECT_EQ(actual.face, native.face);
        EXPECT_EQ(actual.voice, native.voice);
        EXPECT_EQ(actual.birthYear, native.birthYear);
        EXPECT_EQ(actual.points, native.points);
        EXPECT_EQ(actual.experience, native.experience);
        EXPECT_EQ(actual.stats, native.stats);
        EXPECT_EQ(actual.resistances, native.resistances);
        EXPECT_EQ(actual.receipt, 400 + native.roster);
        EXPECT_FALSE(pParty->_questBits[static_cast<QuestBit>(400 + native.roster)]);
        EXPECT_FALSE(pParty->pCharacters.mm8FirstHirePaid(native.roster));
        EXPECT_EQ(actual.page, 11);
        EXPECT_EQ(actual.known, native.known);
        EXPECT_EQ(actual.gear, native.gear);
        ASSERT_EQ(actual.enchantments.size(), 4u);
        const bool required = native.roster != 8;
        for (const auto &[standard, strength, special] : actual.enchantments) {
            EXPECT_EQ(standard, required ? 1u : 0u);
            if (required)
                EXPECT_GT(strength, 0u);
            else
                EXPECT_EQ(strength, 0u);
            EXPECT_EQ(special, 0u);
            mandatory += required && standard == 1 && strength > 0 && special == 0;
        }
        std::array<CombinedSkillValue, 39> expectedSkills{};
        for (const auto &[skill, rank, mastery] : native.skills)
            expectedSkills[skill] = CombinedSkillValue(rank, static_cast<Mastery>(mastery));
        EXPECT_EQ(actual.skills, expectedSkills);
        const auto &record = source[native.roster];
        EXPECT_EQ(actual.name, record.name);
        EXPECT_EQ(actual.biography, record.biography);
        std::vector<int> sourceIds;
        for (const auto &item : record.items)
            sourceIds.push_back(item.item);
        std::ranges::sort(sourceIds);
        EXPECT_EQ(actual.ids, sourceIds);
        EXPECT_EQ(actual.items.size(), 10u);
        const auto &body = pParty->pCharacters.rosterAt(native.roster);
        EXPECT_FALSE(body.mm8Appearance);
        EXPECT_EQ(body.health, body.GetMaxHealth());
        EXPECT_EQ(body.mana, body.GetMaxMana());
        EXPECT_EQ(std::ranges::count(body.bHaveSpell, true), 0);
        EXPECT_EQ(std::ranges::count(body.mm8KnownSpells, true), native.known.size());
        for (const auto entry : body.inventory.entries()) {
            EXPECT_TRUE(entry->IsIdentified());
            ASSERT_TRUE(entry->mm8RawRecord);
            const auto raw = captureMM8ItemFields(*entry, mm8::liveItemDefinition(entry->itemId));
            EXPECT_EQ(raw.rawDword(MM8ItemDword::NUMBER), std::to_underlying(entry->itemId));
            EXPECT_EQ(bytesOf(raw), bytesOf(*entry->mm8RawRecord));
            if (entry.zone() == INVENTORY_ZONE_EQUIPMENT)
                EXPECT_EQ(raw.rawByte(MM8ItemByte::BODY_SLOT), std::to_underlying(entry.slot()));
            if (std::to_underlying(entry->itemId) >= 137 && std::to_underlying(entry->itemId) <= 151) {
                EXPECT_EQ(raw.rawDword(MM8ItemDword::CHARGES), 0u);
                EXPECT_EQ(raw.rawDword(MM8ItemDword::FLAGS), 1u);
                EXPECT_EQ(raw.rawByte(MM8ItemByte::MAX_CHARGES), 0);
                EXPECT_EQ(raw.rawByte(MM8ItemByte::OWNER), 0);
                EXPECT_EQ(raw.rawByte(MM8ItemByte::PADDING), 0);
                EXPECT_EQ(raw.expirationBits(), 0u);
            }
        }
    }
    EXPECT_EQ(mandatory, 12);
    // Unrelated protagonist input and real Cancel cannot rewrite retained original owners or their item fields.
    game.pressGuiButton("PartyCreation_FaceNext");
    game.tick();
    EXPECT_EQ(owners.back(), initial);
    game.pressGuiButton("PartyCreation_Cancel");
    game.tick(2);
    EXPECT_EQ(GetCurrentMenuID(), MENU_MAIN);
    EXPECT_EQ(owners.back(), initial);
    EXPECT_EQ(ledger.back(), initialLedger);
    if (test.isTaping())
        test.stopTaping();
}

GAME_TEST(MM8ItemLifecycle, ActualNewGamePreservesAllDragonOwnersAndEnchantsTheTwelveRequiredEquipmentItems) {
    for (bool fixed : {false, true}) {
        SCOPED_TRACE(fixed);
        if (fixed)
            test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(initializeDragonOwnersWithTypedPolicy(game, test, tapes, fixed));
    }
}

namespace chest_choice_test {

// Declared physical-record fixtures. Native generation scans 140 records, independently of the visible grid.
static Chest seedChest(std::initializer_list<int> markers, bool full = false, int markerId = -1) {
    Chest_MM7 wire{};
    wire.chestTypeId = 3;
    wire.flags = std::to_underlying(CHEST_TRAPPED | CHEST_OPENED);
    for (int index = 0; index < 140; ++index) {
        const bool marker = std::ranges::find(markers, index) != markers.end();
        const int id = marker ? markerId : (full || index == 139 ? 137 : 0);
        MM8ItemRecord record;
        record.setRawDword(MM8ItemDword::NUMBER, static_cast<uint32_t>(id));
        record.setRawByte(MM8ItemByte::MAX_CHARGES, 8 + index % 20);
        record.setRawByte(MM8ItemByte::PADDING, 80 + index % 30);
        if (id > 0) {
            record.setRawDword(MM8ItemDword::ENCHANTMENT, 1);
            record.setRawDword(MM8ItemDword::ENCHANTMENT_STRENGTH, 3);
            record.setRawDword(MM8ItemDword::FLAGS, 1);
        }
        std::memcpy(&wire.items[index], record.bytes().data(), MM8ItemRecord::byteSize);
    }
    Chest result;
    applyMM8Chest(wire, mm8::nativeChestSizes()[3], mm8::liveInventoryContext(), &result);
    return result;
}

// Literal native Reset/gold projection, independent of Item::generateGold and MM8ItemRecord::reset.
static std::string expectedRecord(int index, int id, int amount = 0, int flags = 0) {
    MM8ItemRecord result;
    result.setRawByte(MM8ItemByte::MAX_CHARGES, 8 + index % 20);
    result.setRawByte(MM8ItemByte::PADDING, 80 + index % 30);
    result.setRawDword(MM8ItemDword::NUMBER, id);
    result.setRawDword(MM8ItemDword::SPECIAL_ENCHANTMENT, amount);
    result.setRawDword(MM8ItemDword::FLAGS, flags);
    return bytesOf(result);
}

static void expectChest(const Chest &chest, const std::array<std::string, 140> &records, int count) {
    EXPECT_EQ(forced_generation_test::chestRecords(chest), records);
    EXPECT_EQ(chest.inventory.size(), count);
    EXPECT_EQ(chest.chestTypeId, 3);
    EXPECT_EQ(chest.flags, CHEST_TRAPPED | CHEST_OPENED);
    EXPECT_EQ(chest.inventory.gridSize(), Sizei(9, 9));
    Chest_MM7 wire{};
    captureMM8Chest(chest, mm8::liveInventoryContext(), &wire);
    EXPECT_EQ(wire.inventoryMatrix, (std::array<int16_t, 140>{}));
}

} // namespace chest_choice_test

GAME_TEST(MM8ItemLifecycle, ChestChoiceCarriesTheLastExtraRollAcrossMarkersAndChests) {
    ASSERT_NO_FATAL_FAILURE(createLifecycleHero(game));
    game.runGameRoutine([&] {
        ScopedRollback restoreChests(&vChests, vChests);
        const auto ledger = pParty->mm8GeneratedArtifacts;
        const auto legacyGenerated = pParty->isArtifactGenerated;
        const auto legacyCollected = pParty->isArtifactCollected;
        // Both directions distinguish rolling carry from reusing the initial roll. Marker -1 is TL1 on every map.
        for (bool crossChest : {false, true}) {
            for (bool firstGold : {false, true}) {
                SCOPED_TRACE(fmt::format("crossChest={} firstGold={}", crossChest, firstGold));
                vChests = {chest_choice_test::seedChest({0, 2})};
                if (crossChest)
                    vChests = {chest_choice_test::seedChest({0}), chest_choice_test::seedChest({2})};
                std::vector<std::array<std::string, 140>> expected;
                for (const Chest &chest : vChests)
                    expected.push_back(forced_generation_test::chestRecords(chest));
                std::vector<std::pair<int, int>> script = {{100, firstGold ? 20 : 0}, {5, 1}, {1, 0}};
                if (firstGold)
                    script.push_back({51, 0});
                script.push_back({100, firstGold ? 0 : 20});
                if (!firstGold)
                    script.push_back({51, 50});
                script.push_back({5, 0});
                script.push_back({1, 0});
                if (!firstGold)
                    script.push_back({51, 0});
                expected[0][0] = chest_choice_test::expectedRecord(0, 187, firstGold ? 50 : 100, firstGold ? 1 : 0);
                expected[crossChest ? 1 : 0][2] = chest_choice_test::expectedRecord(2, firstGold ? 0 : 187, firstGold ? 0 : 50, firstGold ? 0 : 1);
                forced_generation_test::ScriptRandom random(script);
                {
                    ScopedRollback<RandomEngine *> restoreRandom(&grng, &random);
                    GenerateMM8ItemsInChest();
                }
                EXPECT_TRUE(random.consumed());
                EXPECT_EQ(random.bounds, random.expectedBounds());
                EXPECT_EQ(pParty->mm8GeneratedArtifacts, ledger);
                EXPECT_EQ(pParty->isArtifactGenerated, legacyGenerated);
                EXPECT_EQ(pParty->isArtifactCollected, legacyCollected);
                if (crossChest) {
                    chest_choice_test::expectChest(vChests[0], expected[0], 2);
                    chest_choice_test::expectChest(vChests[1], expected[1], firstGold ? 1 : 2);
                } else {
                    chest_choice_test::expectChest(vChests[0], expected[0], firstGold ? 2 : 3);
                }
            }
        }
    });
}

GAME_TEST(MM8ItemLifecycle, ChestCountOneAndFullPhysicalCapacityDoNotDrawAnExtraChoice) {
    ASSERT_NO_FATAL_FAILURE(createLifecycleHero(game));
    game.runGameRoutine([&] {
        ScopedRollback restoreChests(&vChests, vChests);
        const auto ledger = pParty->mm8GeneratedArtifacts;
        const auto legacyGenerated = pParty->isArtifactGenerated;
        const auto legacyCollected = pParty->isArtifactCollected;
        for (bool full : {false, true}) {
            SCOPED_TRACE(fmt::format("full={}", full));
            vChests = {chest_choice_test::seedChest({0, 2}, full)};
            auto expected = forced_generation_test::chestRecords(vChests[0]);
            expected[0] = chest_choice_test::expectedRecord(0, 187, 50, 1);
            expected[2] = chest_choice_test::expectedRecord(2, 187, 100, 1);
            forced_generation_test::ScriptRandom random({{100, 20}, {5, full ? 4 : 0}, {1, 0}, {51, 0}, {5, 0}, {1, 0}, {51, 50}});
            {
                ScopedRollback<RandomEngine *> restoreRandom(&grng, &random);
                GenerateMM8ItemsInChest();
            }
            EXPECT_TRUE(random.consumed());
            EXPECT_EQ(random.bounds, random.expectedBounds());
            EXPECT_EQ(pParty->mm8GeneratedArtifacts, ledger);
            EXPECT_EQ(pParty->isArtifactGenerated, legacyGenerated);
            EXPECT_EQ(pParty->isArtifactCollected, legacyCollected);
            chest_choice_test::expectChest(vChests[0], expected, full ? 140 : 3);
        }
    });
}

GAME_TEST(MM8ItemLifecycle, ChestMaximumCountUsesFourExtraPhysicalRecordsAndKeepsGoldUnidentified) {
    ASSERT_NO_FATAL_FAILURE(createLifecycleHero(game));
    game.runGameRoutine([&] {
        ScopedRollback restoreChests(&vChests, vChests);
        const auto ledger = pParty->mm8GeneratedArtifacts;
        const auto legacyGenerated = pParty->isArtifactGenerated;
        const auto legacyCollected = pParty->isArtifactCollected;
        vChests = {chest_choice_test::seedChest({0})};
        auto expected = forced_generation_test::chestRecords(vChests[0]);
        expected[0] = chest_choice_test::expectedRecord(0, 187, 50, 1);
        std::vector<std::pair<int, int>> script = {{100, 20}, {5, 4}, {1, 0}, {51, 0}};
        for (int index = 1; index <= 4; ++index) {
            script.push_back({100, 20});
            script.push_back({51, 50});
            expected[index] = chest_choice_test::expectedRecord(index, 187, 100, 0);
        }
        forced_generation_test::ScriptRandom random(script);
        {
            ScopedRollback<RandomEngine *> restoreRandom(&grng, &random);
            GenerateMM8ItemsInChest();
        }
        EXPECT_TRUE(random.consumed());
        EXPECT_EQ(random.bounds, random.expectedBounds());
        EXPECT_EQ(pParty->mm8GeneratedArtifacts, ledger);
        EXPECT_EQ(pParty->isArtifactGenerated, legacyGenerated);
        EXPECT_EQ(pParty->isArtifactCollected, legacyCollected);
        chest_choice_test::expectChest(vChests[0], expected, 6);
    });
}

GAME_TEST(MM8ItemLifecycle, ChestGoldEndpointsUseNativeBoundsAndPreserveEveryOtherPhysicalRecord) {
    ASSERT_NO_FATAL_FAILURE(createLifecycleHero(game));
    game.runGameRoutine([&] {
        ScopedRollback restoreChests(&vChests, vChests);
        auto &mapLevel = pMapTable->pInfos[engine->_currentLoadedMapId].mapTreasureLevel;
        ScopedRollback restoreMapLevel(&mapLevel, static_cast<MapTreasureLevel>(6));
        const auto ledger = pParty->mm8GeneratedArtifacts;
        const auto legacyGenerated = pParty->isArtifactGenerated;
        const auto legacyCollected = pParty->isArtifactCollected;
        // Independent original GOG/official1.1 literals: marker -level at map level6 has the singleton [level,level].
        constexpr std::array<int, 6> ids = {187, 187, 188, 188, 189, 189};
        constexpr std::array<int, 6> bounds = {51, 101, 301, 501, 1001, 3001};
        constexpr std::array<int, 6> minima = {50, 100, 200, 500, 1000, 2000};
        constexpr std::array<int, 6> maxima = {100, 200, 500, 1000, 2000, 5000};
        for (int level = 1; level <= 6; ++level) {
            for (bool maximumFirst : {false, true}) {
                SCOPED_TRACE(fmt::format("level={} maximumFirst={}", level, maximumFirst));
                vChests = {chest_choice_test::seedChest({0}, false, -level)};
                auto expected = forced_generation_test::chestRecords(vChests[0]);
                expected[0] = chest_choice_test::expectedRecord(0, ids[level - 1], maximumFirst ? maxima[level - 1] : minima[level - 1], 1);
                expected[1] = chest_choice_test::expectedRecord(1, ids[level - 1], maximumFirst ? minima[level - 1] : maxima[level - 1], 0);
                forced_generation_test::ScriptRandom random({{100, 20}, {5, 1}, {1, 0},
                    {bounds[level - 1], maximumFirst ? -1 : 0}, {100, 20}, {bounds[level - 1], maximumFirst ? 0 : -1}});
                {
                    ScopedRollback<RandomEngine *> restoreRandom(&grng, &random);
                    GenerateMM8ItemsInChest();
                }
                EXPECT_TRUE(random.consumed());
                EXPECT_EQ(random.bounds, random.expectedBounds());
                EXPECT_EQ(pParty->mm8GeneratedArtifacts, ledger);
                EXPECT_EQ(pParty->isArtifactGenerated, legacyGenerated);
                EXPECT_EQ(pParty->isArtifactCollected, legacyCollected);
                chest_choice_test::expectChest(vChests[0], expected, 3);
            }
        }
    });
}

GAME_TEST(MM8ItemLifecycle, NativeSecondGemFamilyMatchesTheOriginalGemSelectorAcrossEveryTreasureTier) {
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    const bool old = engine->config->gameplay.FixItemGeneration.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixItemGeneration.setValue(old));
    int pairs = 0;
    game.runGameRoutine([&] {
        for (bool fixed : {false, true}) {
            engine->config->gameplay.FixItemGeneration.setValue(fixed);
            for (bool forced : {false, true}) {
                for (int tier = 1; tier <= 6; ++tier) {
                    const auto level = static_cast<ItemTreasureLevel>(tier);
                    int total = 0;
                    for (int id = 1; id < 500; ++id) {
                        const auto &definition = pItemTable->items[static_cast<ItemId>(id)];
                        if (definition.type == ITEM_TYPE_GEM)
                            total += definition.uChanceByTreasureLvl[level];
                    }
                    for (int value : {0, std::max(0, total - 1)}) {
                        SCOPED_TRACE(fmt::format("fixed{} forced{} tier{} raw{}", fixed, forced, tier, value));
                        MM8ItemRecord expected;
                        for (int family : {46, 47}) {
                            // Original GOG jump-table entries4559F9/4559FD both select the same Gem-type branch45541A.
                            std::vector<std::pair<int, int>> script;
                            if (total)
                                script.emplace_back(total, value);
                            typed_generation_test::Random random(script);
                            ScopedRollback<RandomEngine *> guard(&grng, &random);
                            Item item;
                            if (forced)
                                pItemTable->generateMM8ItemWithForcedEnchantment(level, static_cast<RandomItemType>(family), &item);
                            else
                                pItemTable->generateItem(level, static_cast<RandomItemType>(family), &item);
                            EXPECT_TRUE(random.consumed());
                            EXPECT_EQ(item.type(), ITEM_TYPE_GEM);
                            const auto raw = captureMM8ItemFields(item, mm8::liveItemDefinition(item.itemId));
                            if (family == 46)
                                expected = raw;
                            else
                                EXPECT_EQ(raw, expected);
                        }
                        ++pairs;
                    }
                }
            }
        }
    });
    EXPECT_EQ(pairs, 48);
    ::testing::Test::RecordProperty("initialized_games", 1);
    ::testing::Test::RecordProperty("native_second_gem_pairs", pairs);
}

GAME_TEST(MM8ItemLifecycle, NativeUnmappedClubSelectorKeepsTheOriginalEmptyPoolFallbackAtEveryTreasureTier) {
    const bool oldClubsGeneration = engine->config->gameplay.FixMM8ClubsGeneration.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8ClubsGeneration.setValue(oldClubsGeneration));
    engine->config->gameplay.FixMM8ClubsGeneration.setValue(false);
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    const bool old = engine->config->gameplay.FixItemGeneration.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixItemGeneration.setValue(old));
    int rows = 0;
    game.runGameRoutine([&] {
        for (int id = 1; id < 500; ++id)
            ASSERT_NE(pItemTable->items[static_cast<ItemId>(id)].type, ITEM_TYPE_MESSAGE_SCROLL);
        for (bool fixed : {false, true}) {
            engine->config->gameplay.FixItemGeneration.setValue(fixed);
            for (bool forced : {false, true}) {
                for (int tier = 1; tier <= 6; ++tier) {
                    SCOPED_TRACE(fmt::format("fixed{} forced{} tier{}", fixed, forced, tier));
                    MM8ItemRecord expected;
                    std::vector<int> expectedBounds;
                    for (int family : {18, 29}) {
                        // GOG29 falls through to unmatched type28. Native18 also has an independently empty candidate pool.
                        ItemLifecycleRandom random;
                        random.value = 99;
                        ScopedRollback<RandomEngine *> guard(&grng, &random);
                        Item item;
                        if (forced)
                            pItemTable->generateMM8ItemWithForcedEnchantment(static_cast<ItemTreasureLevel>(tier),
                                static_cast<RandomItemType>(family), &item);
                        else
                            pItemTable->generateItem(static_cast<ItemTreasureLevel>(tier), static_cast<RandomItemType>(family), &item);
                        EXPECT_EQ(item.itemId, static_cast<ItemId>(1));
                        const auto raw = captureMM8ItemFields(item, mm8::liveItemDefinition(item.itemId));
                        if (family == 18) {
                            expected = raw;
                            expectedBounds = random.bounds;
                        } else {
                            EXPECT_EQ(raw, expected);
                            EXPECT_EQ(random.bounds, expectedBounds);
                        }
                    }
                    ++rows;
                }
            }
        }
    });
    EXPECT_EQ(rows, 24);
    ::testing::Test::RecordProperty("initialized_games", 1);
    ::testing::Test::RecordProperty("native_unmapped_club_rows", rows);
}


GAME_TEST(MM8WorldTreasureProbe, FiniteChoiceAndArtifactEndpointsPublishTheirWholeGeneratedOwnerWithoutExtraDraws) {
    ASSERT_NO_FATAL_FAILURE(createLifecycleHero(game));
    game.runGameRoutine([&] {
        ScopedRollback restoreSprites(&pSpriteObjects, std::vector<SpriteObject>());
        ScopedRollback restoreLedger(&pParty->mm8GeneratedArtifacts, pParty->mm8GeneratedArtifacts);
        MapData map;
        map.mapTreasureLevel = MAP_TREASURE_LEVEL_1;
        SpawnPoint spawn;
        spawn.type = OBJECT_Sprite;
        spawn.position = pParty->pos + Vec3f(0, 0, 100);
        spawn.treasureLevel = ITEM_TREASURE_LEVEL_1;
        const auto originalLedger = pParty->mm8GeneratedArtifacts;
        int rows = 0;
        for (int choice : {0, 19, 20, 59, 60, 99}) {
            SCOPED_TRACE(choice);
            pSpriteObjects.clear();
            std::vector<std::pair<int, int>> script = {{100, choice}, {1, 0}};
            int swordWeight = 0;
            if (choice >= 60) {
                for (ItemId id : allSpawnableItems())
                    if (pItemTable->items[id].skill == SKILL_SWORD)
                        swordWeight += pItemTable->items[id].uChanceByTreasureLvl[ITEM_TREASURE_LEVEL_1];
                script.emplace_back(std::to_underlying(RANDOM_ITEM_LAST_SPAWNABLE) -
                    std::to_underlying(RANDOM_ITEM_FIRST_SPAWNABLE) + 1,
                    std::to_underlying(RANDOM_ITEM_SWORD) - std::to_underlying(RANDOM_ITEM_FIRST_SPAWNABLE));
                script.emplace_back(swordWeight, 0);
            } else if (choice >= 20) {
                script.emplace_back(51, 0);
            }
            forced_generation_test::ScriptRandom random(script);
            ScopedRollback<RandomEngine *> restoreRandom(&grng, &random);
            SpawnRandomTreasure(&map, &spawn);
            EXPECT_TRUE(random.consumed());
            EXPECT_EQ(random.bounds, random.expectedBounds());
            EXPECT_EQ(pParty->mm8GeneratedArtifacts, originalLedger);
            if (choice < 20) {
                EXPECT_TRUE(pSpriteObjects.empty());
            } else {
                ASSERT_EQ(pSpriteObjects.size(), 1u);
                const auto &item = pSpriteObjects[0].containing_item;
                EXPECT_EQ(item.itemId, static_cast<ItemId>(choice < 60 ? 187 : 1));
                if (choice < 60)
                    EXPECT_EQ(item.goldAmount, 50);
                EXPECT_EQ(captureMM8WorldItem(item, mm8::liveInventoryContext()), *item.mm8RawRecord);
            }
            ++rows;
        }
        map.mapTreasureLevel = MAP_TREASURE_LEVEL_3;
        spawn.treasureLevel = ITEM_TREASURE_LEVEL_7;
        for (bool exhausted : {false, true}) {
            SCOPED_TRACE(exhausted);
            pSpriteObjects.clear();
            pParty->mm8GeneratedArtifacts.fill(true);
            pParty->mm8GeneratedArtifacts[0] = exhausted;
            std::vector<std::pair<int, int>> script = {{100, 19}, {1, 0}};
            if (!exhausted)
                script.emplace_back(1, 0);
            forced_generation_test::ScriptRandom random(script);
            ScopedRollback<RandomEngine *> restoreRandom(&grng, &random);
            SpawnRandomTreasure(&map, &spawn);
            EXPECT_TRUE(random.consumed());
            EXPECT_EQ(random.bounds, random.expectedBounds());
            EXPECT_TRUE(pParty->mm8GeneratedArtifacts[0]);
            if (exhausted) {
                EXPECT_TRUE(pSpriteObjects.empty());
            } else {
                ASSERT_EQ(pSpriteObjects.size(), 1u);
                const auto &item = pSpriteObjects[0].containing_item;
                EXPECT_EQ(item.itemId, static_cast<ItemId>(500));
                MM8ItemRecord expected;
                expected.setRawDword(MM8ItemDword::NUMBER, 500);
                EXPECT_EQ(captureMM8WorldItem(item, mm8::liveInventoryContext()), expected);
            }
            ++rows;
        }
        for (MapTreasureLevel mapLevel : {MAP_TREASURE_LEVEL_1, MAP_TREASURE_LEVEL_2}) {
            SCOPED_TRACE(std::to_underlying(mapLevel));
            map.mapTreasureLevel = mapLevel;
            pSpriteObjects.clear();
            pParty->mm8GeneratedArtifacts.fill(true);
            pParty->mm8GeneratedArtifacts[0] = false;
            // Original44EA87..44EABF table selects7..7 even on the two lowest map levels.
            forced_generation_test::ScriptRandom random({{100, 19}, {1, 0}, {1, 0}});
            ScopedRollback<RandomEngine *> restoreRandom(&grng, &random);
            SpawnRandomTreasure(&map, &spawn);
            EXPECT_TRUE(random.consumed());
            EXPECT_EQ(random.bounds, random.expectedBounds());
            ASSERT_EQ(pSpriteObjects.size(), 1u);
            EXPECT_EQ(pSpriteObjects[0].containing_item.itemId, static_cast<ItemId>(500));
            EXPECT_TRUE(pParty->mm8GeneratedArtifacts[0]);
            ++rows;
        }
        EXPECT_EQ(rows, 10);
        testing::Test::RecordProperty("initialized_games", 1);
        testing::Test::RecordProperty("world_treasure_choice_artifact_rows", rows);
    });
}


GAME_TEST(MM8WorldTreasureProbe, EveryNativeRangeEndpointReachesItsActualPotionTierOrArtifactOwner) {
    ASSERT_TRUE(engine->config->gameplay.FixItemGeneration.value());
    ASSERT_NO_FATAL_FAILURE(createLifecycleHero(game));
    game.runGameRoutine([&] {
        ScopedRollback restoreSprites(&pSpriteObjects, std::vector<SpriteObject>());
        ScopedRollback restoreLedger(&pParty->mm8GeneratedArtifacts, pParty->mm8GeneratedArtifacts);
        // Independently read native table, also checked against both owned executables by MM8ChestRules.
        constexpr int ranges[7][7][2] = {
            {{1, 1}, {1, 1}, {1, 1}, {1, 1}, {1, 1}, {1, 1}, {1, 1}},
            {{1, 1}, {1, 2}, {2, 2}, {2, 2}, {2, 2}, {2, 2}, {2, 2}},
            {{1, 2}, {2, 2}, {2, 3}, {3, 3}, {3, 3}, {3, 3}, {3, 3}},
            {{2, 2}, {2, 2}, {3, 3}, {3, 4}, {4, 4}, {4, 4}, {4, 4}},
            {{2, 2}, {2, 2}, {3, 4}, {4, 4}, {4, 5}, {5, 5}, {5, 5}},
            {{2, 2}, {2, 2}, {4, 4}, {4, 5}, {5, 5}, {5, 6}, {6, 6}},
            {{7, 7}, {7, 7}, {7, 7}, {7, 7}, {7, 7}, {7, 7}, {7, 7}},
        };
        MapData map;
        SpawnPoint spawn;
        spawn.type = OBJECT_Sprite;
        spawn.position = pParty->pos + Vec3f(0, 0, 100);
        int rows = 0;
        for (int marker = 1; marker <= 7; ++marker) {
            spawn.treasureLevel = static_cast<ItemTreasureLevel>(marker);
            for (int mapLevel = 0; mapLevel < 7; ++mapLevel) {
                map.mapTreasureLevel = static_cast<MapTreasureLevel>(mapLevel);
                for (int endpoint : {0, 1}) {
                    const auto &range = ranges[marker - 1][mapLevel];
                    const int tier = range[endpoint];
                    SCOPED_TRACE(fmt::format("marker={} map={} endpoint={} tier={}", marker, mapLevel, endpoint, tier));
                    pSpriteObjects.clear();
                    pParty->mm8GeneratedArtifacts.fill(true);
                    pParty->mm8GeneratedArtifacts[0] = false;
                    auto expectedLedger = pParty->mm8GeneratedArtifacts;
                    std::vector<std::pair<int, int>> script = {{100, 60}, {range[1] - range[0] + 1, tier - range[0]}};
                    MM8ItemRecord expected;
                    if (tier == 7) {
                        script.emplace_back(1, 0);
                        expected.setRawDword(MM8ItemDword::NUMBER, 500);
                        expectedLedger[0] = true;
                    } else {
                        const auto level = static_cast<ItemTreasureLevel>(tier);
                        int total = 0, choice = -1;
                        ItemId selected = ITEM_NULL;
                        for (ItemId id : allSpawnableItems()) {
                            const auto &definition = pItemTable->items[id];
                            if (definition.type != ITEM_TYPE_POTION)
                                continue;
                            const int weight = definition.uChanceByTreasureLvl[level];
                            if (selected == ITEM_NULL && id != ITEM_POTION_BOTTLE && weight > 0) {
                                selected = id;
                                choice = total;
                            }
                            total += weight;
                        }
                        ASSERT_NE(selected, ITEM_NULL);
                        ASSERT_GT(total, choice);
                        // Pool boundaries are already exhausted by MM8ItemCatalog. Here potion power observes the caller's selected tier.
                        script.insert(script.end(), {{27, 24}, {total, choice}, {4, 0}, {4, 0}});
                        expected.setRawDword(MM8ItemDword::NUMBER, std::to_underlying(selected));
                        expected.setRawDword(MM8ItemDword::ENCHANTMENT, 2 * tier);
                        expected.setRawDword(MM8ItemDword::FLAGS, pItemTable->items[selected].identifyAndRepairDifficulty ? 0 : 1);
                    }
                    forced_generation_test::ScriptRandom random(script);
                    ScopedRollback<RandomEngine *> restoreRandom(&grng, &random);
                    SpawnRandomTreasure(&map, &spawn);
                    EXPECT_TRUE(random.consumed());
                    EXPECT_EQ(random.bounds, random.expectedBounds());
                    ASSERT_EQ(pSpriteObjects.size(), 1u);
                    EXPECT_NE(pSpriteObjects[0].uObjectDescID, 0);
                    EXPECT_EQ(captureMM8WorldItem(pSpriteObjects[0].containing_item, mm8::liveInventoryContext()), expected);
                    EXPECT_EQ(pParty->mm8GeneratedArtifacts, expectedLedger);
                    ++rows;
                }
            }
        }
        EXPECT_EQ(rows, 98);
        testing::Test::RecordProperty("initialized_games", 1);
        testing::Test::RecordProperty("native_world_range_cells", 49);
        testing::Test::RecordProperty("native_world_range_endpoint_rows", rows);
    });
}


GAME_TEST(MM8ItemLifecycle, ParsedSummonByteCountsGenerateOnceBeforeWholeRecordCopiesAndNativeRotationDraws) {
    ASSERT_TRUE(engine->config->gameplay.FixItemGeneration.value());
    ASSERT_NO_FATAL_FAILURE(createLifecycleHero(game));
    game.runGameRoutine([&] {
        ScopedRollback restoreSprites(&pSpriteObjects, std::vector<SpriteObject>());
        const auto ledger = pParty->mm8GeneratedArtifacts;
        int rows = 0, emitted = 0;
        for (bool encoded : {false, true}) {
            for (int count : {0, 1, 255}) {
                for (bool rotate : {false, true}) {
                    SCOPED_TRACE(fmt::format("encoded={} count={} rotate={}", encoded, count, rotate));
                    pSpriteObjects.clear();
                    // Native event offsets25/26 are zero-extended bytes at GOG4453BA/4453B3.
                    std::string wire(27, '\0');
                    wire[0] = 26;
                    wire[1] = static_cast<char>(0xE8);
                    wire[2] = static_cast<char>(0xFD);
                    wire[4] = 34;
                    const auto dword = [&](int offset, uint32_t value) {
                        for (int byte = 0; byte < 4; ++byte)
                            wire[offset + byte] = static_cast<char>((value >> (8 * byte)) & 255);
                    };
                    dword(5, encoded ? 2138 : 138);
                    dword(9, static_cast<uint32_t>(static_cast<int>(pParty->pos.x)));
                    dword(13, static_cast<uint32_t>(static_cast<int>(pParty->pos.y)));
                    dword(17, static_cast<uint32_t>(static_cast<int>(pParty->pos.z) + 100));
                    dword(21, 64);
                    wire[25] = static_cast<char>(count);
                    wire[26] = rotate ? 1 : 0;
                    const auto program = EvtProgram::load(Blob::fromString(wire), GameTitle::MM8);
                    const auto &instruction = program.instruction(65000, 0);
                    ASSERT_EQ(instruction.data.summon_item_descr.count, count);
                    ASSERT_EQ(instruction.data.summon_item_descr.random_rotate, rotate);
                    std::vector<std::pair<int, int>> script;
                    if (encoded)
                        script = {{35, 0}, {100, 99}, {40, 0}, {205, 0}, {5, 0}};
                    if (rotate) {
                        for (int i = 0; i < count; ++i) {
                            script.emplace_back(2048, i % 2 ? 0 : 2047);
                            script.emplace_back(512, i % 2 ? 0 : 511);
                        }
                    }
                    forced_generation_test::ScriptRandom random(script);
                    ScopedRollback<RandomEngine *> restoreRandom(&grng, &random);
                    EvtInterpreter interpreter;
                    EXPECT_EQ(interpreter.executeInstruction(instruction).type, EVT_FLOW_NEXT);
                    EXPECT_TRUE(random.consumed());
                    EXPECT_EQ(random.bounds, random.expectedBounds());
                    ASSERT_EQ(pSpriteObjects.size(), static_cast<size_t>(count));
                    const auto expected = forced_generation_test::expectedItem(138, encoded ? 1 : 0, encoded ? 1 : 0, 0, 1);
                    for (int i = 0; i < count; ++i) {
                        const auto &sprite = pSpriteObjects[i];
                        EXPECT_NE(sprite.uObjectDescID, 0);
                        EXPECT_EQ(captureMM8WorldItem(sprite.containing_item, mm8::liveInventoryContext()), expected);
                        const int yaw = rotate ? (i % 2 ? 0 : 2047) : 0;
                        const int pitch = rotate ? 256 + (i % 2 ? 0 : 511) / 2 : 512;
                        EXPECT_EQ(sprite.uFacing, yaw);
                        const double yawRadians = yaw * (2 * std::numbers::pi / 2048);
                        const double pitchRadians = pitch * (2 * std::numbers::pi / 2048);
                        EXPECT_NEAR(sprite.vVelocity.x, 64 * std::cos(yawRadians) * std::cos(pitchRadians), 0.001);
                        EXPECT_NEAR(sprite.vVelocity.y, 64 * std::sin(yawRadians) * std::cos(pitchRadians), 0.001);
                        EXPECT_NEAR(sprite.vVelocity.z, 64 * std::sin(pitchRadians), 0.001);
                        EXPECT_EQ(sprite.vPosition, sprite.initialPosition);
                    }
                    EXPECT_EQ(pParty->mm8GeneratedArtifacts, ledger);
                    emitted += count;
                    ++rows;
                }
            }
        }
        EXPECT_EQ(rows, 12);
        EXPECT_EQ(emitted, 1024);
        testing::Test::RecordProperty("initialized_games", 1);
        testing::Test::RecordProperty("native_summon_byte_count_rows", rows);
        testing::Test::RecordProperty("whole_summon_copies", emitted);
    });
}


GAME_TEST(MM8ItemLifecycle, NativeActorGoldConfigurationsUseDiceEndpointsAndKeepTheirCachedWholeOwner) {
    ASSERT_NO_FATAL_FAILURE(createLifecycleHero(game));
    auto native = std::make_unique<MonsterStats>();
    native->Initialize(engine->resources()->eventsData("monsters.txt"), GameTitle::MM8, MONSTER_MISSILE_NAMES_VANILLA);
    std::set<std::pair<int, int>> configurations;
    for (const MonsterInfo &info : native->infos)
        if (!info.internalName.empty())
            configurations.emplace(info.goldDiceRolls, info.goldDiceSides);
    ASSERT_FALSE(configurations.empty());
    const bool old = engine->config->gameplay.FixMM8TelepathyLoot.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8TelepathyLoot.setValue(old));
    game.runGameRoutine([&] {
        const auto ledger = pParty->mm8GeneratedArtifacts;
        int rows = 0;
        for (const auto &[rolls, sides] : configurations) {
            for (bool fixed : {false, true}) {
                engine->config->gameplay.FixMM8TelepathyLoot.setValue(fixed);
                for (bool maximum : {false, true}) {
                    SCOPED_TRACE(fmt::format("rolls={} sides={} fixed={} maximum={}", rolls, sides, fixed, maximum));
                    Actor actor;
                    actor.monsterInfo.goldDiceRolls = rolls;
                    actor.monsterInfo.goldDiceSides = sides;
                    // Suppress treasure only in this gold-pair domain. Its native chance draw still occurs when M36 is off.
                    actor.monsterInfo.treasureDropChance = 0;
                    MM8ItemRecord seed;
                    seed.setRawDword(MM8ItemDword::FLAGS, 0x80000000);
                    seed.setRawByte(MM8ItemByte::MAX_CHARGES, 17);
                    seed.setRawByte(MM8ItemByte::OWNER, 13);
                    seed.setRawByte(MM8ItemByte::PADDING, 0xA4);
                    applyMM8WorldItem(seed, MM8InventoryContext({}), &actor.items[3]);
                    std::vector<std::pair<int, int>> script;
                    if (rolls && sides)
                        script.assign(rolls, {sides, maximum ? sides - 1 : 0});
                    if (!fixed)
                        script.emplace_back(100, 99);
                    forced_generation_test::ScriptRandom random(script);
                    {
                        ScopedRollback<RandomEngine *> restoreRandom(&grng, &random);
                        actor.SetRandomGoldIfTheresNoItem();
                    }
                    EXPECT_TRUE(random.consumed());
                    EXPECT_EQ(random.bounds, random.expectedBounds());
                    auto expected = seed;
                    const int amount = sides ? rolls * (maximum ? sides : 1) : 0;
                    if (amount) {
                        expected.setRawDword(MM8ItemDword::NUMBER, 187);
                        expected.setRawDword(MM8ItemDword::SPECIAL_ENCHANTMENT, amount);
                    }
                    EXPECT_EQ(captureMM8WorldItem(actor.items[3], mm8::liveInventoryContext()), expected);
                    EXPECT_TRUE(actor.ActorHasItem());
                    // A repeat inspection keeps the same complete gold owner and never rerolls a cached positive amount.
                    forced_generation_test::ScriptRandom cached(fixed ? std::vector<std::pair<int, int>>() :
                        std::vector<std::pair<int, int>>{{100, 99}});
                    {
                        ScopedRollback<RandomEngine *> restoreRandom(&grng, &cached);
                        actor.SetRandomGoldIfTheresNoItem();
                    }
                    EXPECT_TRUE(cached.consumed());
                    EXPECT_EQ(cached.bounds, cached.expectedBounds());
                    EXPECT_EQ(captureMM8WorldItem(actor.items[3], mm8::liveInventoryContext()), expected);
                    EXPECT_EQ(pParty->mm8GeneratedArtifacts, ledger);
                    ++rows;
                }
            }
        }
        EXPECT_EQ(rows, static_cast<int>(configurations.size()) * 4);
        testing::Test::RecordProperty("initialized_games", 1);
        testing::Test::RecordProperty("native_gold_configurations", configurations.size());
        testing::Test::RecordProperty("native_gold_endpoint_mode_rows", rows);
    });
}

GAME_TEST(MM8ItemLifecycle, NativeActorTreasureConfigurationsKeepChanceThresholdDrawsAndDeferOnlyTheEarlyFactory) {
    ASSERT_NO_FATAL_FAILURE(createLifecycleHero(game));
    auto native = std::make_unique<MonsterStats>();
    native->Initialize(engine->resources()->eventsData("monsters.txt"), GameTitle::MM8, MONSTER_MISSILE_NAMES_VANILLA);
    std::set<std::tuple<int, ItemTreasureLevel, RandomItemType>> configurations;
    for (const MonsterInfo &info : native->infos)
        if (!info.internalName.empty())
            configurations.emplace(info.treasureDropChance, info.treasureLevel, info.treasureType);
    ASSERT_FALSE(configurations.empty());
    const bool old = engine->config->gameplay.FixMM8TelepathyLoot.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8TelepathyLoot.setValue(old));
    game.runGameRoutine([&] {
        const auto ledger = pParty->mm8GeneratedArtifacts;
        int rows = 0, delegated = 0, levelSevenDelegated = 0;
        for (const auto &[chance, level, type] : configurations) {
            const std::set<int> rolls = {0, std::max(0, chance - 1), std::min(99, chance), 99};
            for (bool fixed : {false, true}) {
                engine->config->gameplay.FixMM8TelepathyLoot.setValue(fixed);
                for (int roll : rolls) {
                    SCOPED_TRACE(fmt::format("chance={} level={} type={} fixed={} roll={}", chance,
                        std::to_underlying(level), std::to_underlying(type), fixed, roll));
                    Actor actor;
                    // Native treasure tuple with gold inhibited here. Gold dice domains have their own full endpoint matrix.
                    actor.monsterInfo.treasureDropChance = chance;
                    actor.monsterInfo.treasureLevel = level;
                    actor.monsterInfo.treasureType = type;
                    MM8ItemRecord seed;
                    seed.setRawDword(MM8ItemDword::FLAGS, 0x80000000);
                    seed.setRawByte(MM8ItemByte::MAX_CHARGES, 17);
                    seed.setRawByte(MM8ItemByte::PADDING, 0xA6);
                    applyMM8WorldItem(seed, MM8InventoryContext({}), &actor.items[2]);
                    Item expectedItem = actor.items[2];
                    std::vector<std::pair<int, int>> script;
                    if (!fixed)
                        script.emplace_back(100, roll);
                    if (!fixed && roll < chance && level != ITEM_TREASURE_LEVEL_INVALID) {
                        // Compose the already accepted finite factory contract, observing this producer's exact forwarded tuple and prefix.
                        forced_generation_test::CallerRandom reference;
                        {
                            ScopedRollback<RandomEngine *> restoreRandom(&grng, &reference);
                            pItemTable->generateItem(level, type, &expectedItem);
                        }
                        for (int bound : reference.bounds) {
                            ASSERT_GT(bound, 0);
                            script.emplace_back(bound, bound == 100 ? 99 : 0);
                        }
                        ++delegated;
                        levelSevenDelegated += level == ITEM_TREASURE_LEVEL_7;
                    }
                    const auto expected = captureMM8WorldItem(expectedItem, mm8::liveInventoryContext());
                    forced_generation_test::ScriptRandom random(script);
                    {
                        ScopedRollback<RandomEngine *> restoreRandom(&grng, &random);
                        actor.SetRandomGoldIfTheresNoItem();
                    }
                    EXPECT_TRUE(random.consumed());
                    EXPECT_EQ(random.bounds, random.expectedBounds());
                    EXPECT_EQ(captureMM8WorldItem(actor.items[2], mm8::liveInventoryContext()), expected);
                    EXPECT_EQ(actor.items[3].itemId, ITEM_NULL);
                    EXPECT_TRUE(actor.ActorHasItem());
                    EXPECT_EQ(pParty->mm8GeneratedArtifacts, ledger);
                    ++rows;
                }
            }
        }
        ASSERT_GT(delegated, 0);
        testing::Test::RecordProperty("initialized_games", 1);
        testing::Test::RecordProperty("native_treasure_configurations", configurations.size());
        testing::Test::RecordProperty("native_treasure_threshold_mode_rows", rows);
        testing::Test::RecordProperty("actual_early_factory_delegations", delegated);
        EXPECT_EQ(levelSevenDelegated, 2);
        testing::Test::RecordProperty("native_level_seven_positive_factory_rows", levelSevenDelegated);
    });
}

GAME_TEST(MM8ItemLifecycle, NativeChestMarkerPermutationsConsumePhysicalSourceOrderWithoutMovingOtherSlots) {
    ASSERT_NO_FATAL_FAILURE(createLifecycleHero(game));
    game.runGameRoutine([&] {
        ScopedRollback restoreChests(&vChests, vChests);
        auto &mapLevel = pMapTable->pInfos[engine->_currentLoadedMapId].mapTreasureLevel;
        ScopedRollback restoreMapLevel(&mapLevel, static_cast<MapTreasureLevel>(4));
        const auto ledger = pParty->mm8GeneratedArtifacts;
        for (bool highFirst : {false, true}) {
            SCOPED_TRACE(highFirst);
            Chest seed = chest_choice_test::seedChest({0, 2});
            Chest_MM7 wire{};
            captureMM8Chest(seed, mm8::liveInventoryContext(), &wire);
            wire.items[0].itemId = highFirst ? -6 : -1;
            wire.items[2].itemId = highFirst ? -1 : -6;
            applyMM8Chest(wire, mm8::nativeChestSizes()[3], mm8::liveInventoryContext(), &seed);
            vChests = {seed};
            auto expected = forced_generation_test::chestRecords(seed);
            // At native map4 marker -1 maps to1..1 and -6 to5..5. Distinct gold bounds expose source traversal.
            expected[0] = chest_choice_test::expectedRecord(0, highFirst ? 189 : 187, highFirst ? 1000 : 50, 1);
            expected[2] = chest_choice_test::expectedRecord(2, highFirst ? 187 : 189, highFirst ? 50 : 1000, 1);
            forced_generation_test::ScriptRandom random({{100, 20}, {5, 0}, {1, 0}, {highFirst ? 1001 : 51, 0},
                {5, 0}, {1, 0}, {highFirst ? 51 : 1001, 0}});
            {
                ScopedRollback<RandomEngine *> restoreRandom(&grng, &random);
                GenerateMM8ItemsInChest();
            }
            EXPECT_TRUE(random.consumed());
            EXPECT_EQ(random.bounds, random.expectedBounds());
            EXPECT_EQ(pParty->mm8GeneratedArtifacts, ledger);
            chest_choice_test::expectChest(vChests[0], expected, 3);
        }
        testing::Test::RecordProperty("initialized_games", 1);
        testing::Test::RecordProperty("native_marker_order_permutations", 2);
    });
}




GAME_TEST(MM8ItemLifecycle, NativeLevelSevenScrollUsesAllOriginalIdRepStEndpointsAndAtomicEmptyPoolRefusal) {
    ASSERT_NO_FATAL_FAILURE(createLifecycleHero(game));
    const bool old = engine->config->gameplay.FixItemGeneration.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixItemGeneration.setValue(old));
    game.runGameRoutine([&] {
        const auto ledger = pParty->mm8GeneratedArtifacts;
        // Owned column9 loader writes the L7 weight byte. Each original school repeats these eleven IdRepSt values.
        constexpr std::array<int, 11> weights = {1, 1, 1, 1, 2, 2, 2, 5, 5, 5, 10};
        std::vector<ItemId> candidates;
        int total = 0;
        for (ItemId id : allSpawnableItems()) {
            if (pItemTable->items[id].type != ITEM_TYPE_SPELL_SCROLL)
                continue;
            EXPECT_EQ(std::to_underlying(id), 300 + static_cast<int>(candidates.size()));
            const int weight = weights[candidates.size() % 11];
            EXPECT_EQ(pItemTable->items[id].identifyAndRepairDifficulty, weight);
            candidates.push_back(id);
            total += weight;
        }
        ASSERT_EQ(candidates.size(), 99u);
        ASSERT_EQ(total, 315);
        int rows = 0;
        for (bool fixed : {false, true}) {
            engine->config->gameplay.FixItemGeneration.setValue(fixed);
            for (bool forced : {false, true}) {
                for (int raw = 0; raw < 315; ++raw) {
                    SCOPED_TRACE(fmt::format("fixed={} forced={} raw={}", fixed, forced, raw));
                    const int target = raw + (fixed ? 1 : 0);
                    int sum = 0, selected = 300;
                    for (int index = 0; index < 99; ++index) {
                        sum += weights[index % 11];
                        selected = 300 + index;
                        if (sum >= target)
                            break;
                    }
                    Item item;
                    forced_generation_test::ScriptRandom random({{315, raw}});
                    {
                        ScopedRollback<RandomEngine *> restoreRandom(&grng, &random);
                        if (forced)
                            pItemTable->generateMM8ItemWithForcedEnchantment(ITEM_TREASURE_LEVEL_7, RANDOM_ITEM_SPELL_SCROLL, &item);
                        else
                            pItemTable->generateItem(ITEM_TREASURE_LEVEL_7, RANDOM_ITEM_SPELL_SCROLL, &item);
                    }
                    EXPECT_TRUE(random.consumed());
                    EXPECT_EQ(random.bounds, random.expectedBounds());
                    EXPECT_EQ(captureMM8WorldItem(item, mm8::liveInventoryContext()),
                        forced_generation_test::expectedItem(selected, 0, 0, 0, 0));
                    EXPECT_EQ(pParty->mm8GeneratedArtifacts, ledger);
                    ++rows;
                }
            }
        }
        {
            auto &first = pItemTable->items[static_cast<ItemId>(300)].identifyAndRepairDifficulty;
            ScopedRollback restoreFirst(&first, 0);
            for (bool fixed : {false, true}) {
                engine->config->gameplay.FixItemGeneration.setValue(fixed);
                Item item;
                forced_generation_test::ScriptRandom random({{314, 0}});
                {
                    ScopedRollback<RandomEngine *> restoreRandom(&grng, &random);
                    pItemTable->generateItem(ITEM_TREASURE_LEVEL_7, RANDOM_ITEM_SPELL_SCROLL, &item);
                }
                EXPECT_TRUE(random.consumed());
                EXPECT_EQ(random.bounds, random.expectedBounds());
                EXPECT_EQ(captureMM8WorldItem(item, mm8::liveInventoryContext()),
                    forced_generation_test::expectedItem(fixed ? 301 : 300, 0, 0, 0, fixed ? 0 : 1));
            }
        }
        std::vector<int> originalWeights;
        for (ItemId id : candidates) {
            originalWeights.push_back(pItemTable->items[id].identifyAndRepairDifficulty);
            pItemTable->items[id].identifyAndRepairDifficulty = 0;
        }
        MM_AT_SCOPE_EXIT(for (size_t i = 0; i < candidates.size(); ++i)
            pItemTable->items[candidates[i]].identifyAndRepairDifficulty = originalWeights[i]);
        for (bool fixed : {false, true}) {
            engine->config->gameplay.FixItemGeneration.setValue(fixed);
            Item item;
            forced_generation_test::ScriptRandom random({});
            {
                ScopedRollback<RandomEngine *> restoreRandom(&grng, &random);
                pItemTable->generateItem(ITEM_TREASURE_LEVEL_7, RANDOM_ITEM_SPELL_SCROLL, &item);
            }
            EXPECT_TRUE(random.consumed());
            EXPECT_TRUE(random.bounds.empty());
            EXPECT_EQ(captureMM8WorldItem(item, mm8::liveInventoryContext()), forced_generation_test::expectedItem(300, 0, 0, 0, 1));
        }
        for (ItemId id : candidates)
            pItemTable->items[id].type = ITEM_TYPE_MESSAGE_SCROLL;
        MM_AT_SCOPE_EXIT(for (ItemId id : candidates) pItemTable->items[id].type = ITEM_TYPE_SPELL_SCROLL);
        Item retained;
        const auto retainedRecord = forced_generation_test::expectedItem(137, 1, 3, 0, 0x80000001);
        applyMM8WorldItem(retainedRecord, mm8::liveInventoryContext(), &retained);
        forced_generation_test::ScriptRandom noDraw({});
        {
            ScopedRollback<RandomEngine *> restoreRandom(&grng, &noDraw);
            EXPECT_THROW(pItemTable->generateItem(ITEM_TREASURE_LEVEL_7, RANDOM_ITEM_SPELL_SCROLL, &retained), Exception);
        }
        EXPECT_TRUE(noDraw.bounds.empty());
        EXPECT_EQ(captureMM8WorldItem(retained, mm8::liveInventoryContext()), retainedRecord);
        EXPECT_EQ(pParty->mm8GeneratedArtifacts, ledger);
        EXPECT_EQ(rows, 1260);
        testing::Test::RecordProperty("initialized_games", 1);
        testing::Test::RecordProperty("native_level_seven_scroll_candidates", 99);
        testing::Test::RecordProperty("native_level_seven_scroll_weight", 315);
        testing::Test::RecordProperty("native_level_seven_scroll_endpoint_rows", rows);
    });
}

GAME_TEST(MM8ItemLifecycle, AuthoredLevelSevenScrollCorpseInputPreservesGoldTypeAndWholeLootInBothTelepathyModes) {
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    engine->config->debug.NoActors.setValue(true);
    game.teleportTo(pMapTable->GetMapInfo("pbp.odm"), Vec3f(13858, -19595, 1), 90);
    engine->config->debug.NoActors.setValue(false);
    ASSERT_TRUE(pActors.empty());
    engine->config->gameplay.MM8MonsterLootRerollInGame.setValue(false);
    const bool old = engine->config->gameplay.FixMM8TelepathyLoot.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8TelepathyLoot.setValue(old));
    auto &hero = pParty->pCharacters[0];
    hero._stats[ATTRIBUTE_MIGHT] = 255;
    hero._stats[ATTRIBUTE_ACCURACY] = 255;
    int rows = 0;
    for (bool fixed : {false, true}) {
        SCOPED_TRACE(fixed);
        engine->config->gameplay.FixMM8TelepathyLoot.setValue(fixed);
        const Vec3f forward(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
        // Original native body and unchanged treasure tuple. Combat eligibility alone is reduced to earn the corpse promptly.
        Actor *source = game.spawnMonster(pParty->pos + forward * 300, static_cast<MonsterId>(108), SPAWN_DUMMY);
        ASSERT_NE(source, nullptr);
        const int actor = source->id;
        ASSERT_EQ(source->monsterInfo.goldDiceRolls, 10);
        ASSERT_EQ(source->monsterInfo.goldDiceSides, 10);
        ASSERT_EQ(source->monsterInfo.treasureDropChance, 35);
        ASSERT_EQ(source->monsterInfo.treasureLevel, ITEM_TREASURE_LEVEL_7);
        ASSERT_EQ(source->monsterInfo.treasureType, RANDOM_ITEM_SPELL_SCROLL);
        source->hp = source->monsterInfo.hp = 1;
        source->monsterInfo.ac = 0;
        ASSERT_EQ(source->carriedItemId, ITEM_NULL);
        ASSERT_FALSE(source->ActorHasItem());
        game.pointMouseAtActor(actor);
        for (int frame = 0; frame < 600 && !pActors[actor].IsNotAlive(); ++frame) {
            game.pressAndReleaseKey(PlatformKey::KEY_A);
            game.tick();
        }
        for (int frame = 0; frame < 100 && pActors[actor].aiState != Dead; ++frame)
            game.tick();
        ASSERT_EQ(pActors[actor].aiState, Dead);
        ASSERT_FALSE(pActors[actor].ActorHasItem());
        ASSERT_NO_FATAL_FAILURE(artifact_test::pointAtCorpse(game, actor));
        const int gold = pParty->GetGold();
        const auto ledger = pParty->mm8GeneratedArtifacts;
        const auto before = ore_test::ownedItems(*pParty);
        gameTimer->setPaused(true);
        std::vector<std::pair<int, int>> script(10, {10, 0});
        script.insert(script.end(), {{100, 0}, {315, 0}, {100, 0}});
        forced_generation_test::ScriptRandom random(script);
        {
            ScopedRollback<RandomEngine *> restoreRandom(&grng, &random);
            game.pressAndReleaseButton(BUTTON_LEFT);
            game.tick(2);
        }
        EXPECT_TRUE(random.consumed());
        EXPECT_EQ(random.bounds, random.expectedBounds());
        ASSERT_EQ(pActors[actor].aiState, Removed);
        EXPECT_EQ(pParty->GetGold(), gold + 10);
        EXPECT_EQ(pActors[actor].monsterInfo.treasureLevel, ITEM_TREASURE_LEVEL_7);
        EXPECT_EQ(pActors[actor].monsterInfo.treasureType, RANDOM_ITEM_SPELL_SCROLL);
        EXPECT_EQ(pParty->mm8GeneratedArtifacts, ledger);
        auto expected = before;
        const auto record = forced_generation_test::expectedItem(300, 0, 0, 0, 0);
        expected[0].push_back(record);
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        EXPECT_EQ(ore_test::ownedItems(*pParty), expected);
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick(2);
        EXPECT_EQ(pParty->GetGold(), gold + 10);
        EXPECT_EQ(ore_test::ownedItems(*pParty), expected);
        gameTimer->setPaused(false);
        ++rows;
    }
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_authored_level_seven_corpse_modes", rows);
}


GAME_TEST(MM8ItemLifecycle, NativeDownstreamChanceAndEnchantmentFiltersUseEveryCategoryTierAndBoundedEndpoint) {
    ASSERT_NO_FATAL_FAILURE(createLifecycleHero(game));
    const bool old = engine->config->gameplay.FixItemGeneration.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixItemGeneration.setValue(old));
    engine->config->gameplay.FixItemGeneration.setValue(true);
    game.runGameRoutine([&] {
        const auto ledger = pParty->mm8GeneratedArtifacts;
        int contexts = 0, rows = 0, standardRows = 0, specialRows = 0, plainRows = 0;
        // Native GOG grade dispatch, independently of the factory's Boolean filter expression. Row72 never enters random generation.
        constexpr bool allowed[6][4] = {{false, false, false, false}, {false, false, false, false},
            {true, true, false, false}, {true, true, true, false}, {false, true, true, true}, {false, false, false, true}};
        for (int type = 0; type <= 11; ++type) {
            const auto itemType = static_cast<ItemType>(type);
            for (int tier = 1; tier <= 6; ++tier) {
                const auto level = static_cast<ItemTreasureLevel>(tier);
                ItemId first = ITEM_NULL, selected = ITEM_NULL;
                int total = 0;
                for (ItemId id : allSpawnableItems()) {
                    if (pItemTable->items[id].type != itemType)
                        continue;
                    if (first == ITEM_NULL)
                        first = id;
                    const int weight = pItemTable->items[id].uChanceByTreasureLvl[level];
                    if (selected == ITEM_NULL && weight > 0)
                        selected = id;
                    total += weight;
                }
                ASSERT_NE(first, ITEM_NULL);
                if (selected == ITEM_NULL)
                    selected = first;
                std::vector<std::pair<int, int>> selection;
                if (total)
                    selection.emplace_back(total, 0);
                const int standardChance = type < 3 ? 0 : pItemTable->standardEnchantmentChanceForEquipment[level];
                const int specialChance = type < 3 ? pItemTable->specialEnchantmentChanceForWeapons[level] :
                    pItemTable->specialEnchantmentChanceForEquipment[level];
                for (bool forced : {false, true}) {
                    ++contexts;
                    std::set<int> chanceSamples;
                    const int drawBound = type < 3 ? 100 : forced ? standardChance + specialChance : 100;
                    const bool hasChanceDraw = type < 3 ? specialChance != 0 : standardChance != 0;
                    if (hasChanceDraw) {
                        chanceSamples = {0, drawBound - 1};
                        for (int edge : {type < 3 ? specialChance : standardChance, standardChance + specialChance})
                            for (int value : {edge - 1, edge})
                                if (value >= 0 && value < drawBound)
                                    chanceSamples.insert(value);
                    } else {
                        chanceSamples = {0};
                    }
                    std::set<int> expanded;
                    for (int chance : chanceSamples) {
                        std::vector<std::pair<int, int>> prefix = selection;
                        if (hasChanceDraw) {
                            if (type < 3) {
                                prefix.emplace_back(100, chance);
                            } else if (forced) {
                                prefix.emplace_back(100, 99);
                                prefix.emplace_back(drawBound, chance);
                            } else {
                                prefix.emplace_back(100, chance);
                            }
                        }
                        const int route = !hasChanceDraw ? 0 : type < 3 ? (forced || chance < specialChance ? 2 : 0) :
                            chance < standardChance ? 1 : chance < standardChance + specialChance ? 2 : 0;
                        const bool full = expanded.insert(route).second;
                        std::vector<std::pair<int, int>> pool;
                        int poolTotal = 0;
                        std::set<int> choices = {0};
                        if (route == 1) {
                            for (Attribute attr : allEnchantableAttributes()) {
                                poolTotal += pItemTable->standardEnchantments[attr].chanceByItemType[itemType];
                                pool.emplace_back(std::to_underlying(attr) + 1, poolTotal);
                            }
                        } else if (route == 2) {
                            for (int id = 1; id <= 71; ++id) {
                                const auto &enchantment = pItemTable->specialEnchantments[static_cast<ItemEnchantment>(id)];
                                const int grade = enchantment.enchantmentLevel;
                                ASSERT_GE(grade, 0);
                                ASSERT_LE(grade, 3);
                                const int weight = enchantment.chanceByItemType[itemType];
                                if (!allowed[tier - 1][grade] || !weight)
                                    continue;
                                poolTotal += weight;
                                pool.emplace_back(id, poolTotal);
                            }
                        }
                        if (route) {
                            ASSERT_GT(poolTotal, 0);
                            if (full) {
                                for (const auto &[id, cumulative] : pool)
                                    for (int value : {cumulative - 1, cumulative})
                                        if (value >= 0 && value < poolTotal)
                                            choices.insert(value);
                                choices.insert(poolTotal - 1);
                            }
                        }
                        for (int raw : choices) {
                            int enchantment = 0;
                            if (route) {
                                const int target = raw + 1;
                                for (const auto &[id, cumulative] : pool) {
                                    enchantment = id;
                                    if (cumulative >= target)
                                        break;
                                }
                            }
                            const auto range = pItemTable->standardEnchantmentRangeByTreasureLevel[level];
                            const std::set<int> strengths = route == 1 && full ? std::set<int>{range.front(), range.back()} :
                                std::set<int>{route == 1 ? range.front() : 0};
                            for (int strength : strengths) {
                                SCOPED_TRACE(fmt::format("type={} tier={} forced={} chance={} route={} raw={} strength={}",
                                    type, tier, forced, chance, route, raw, strength));
                                auto script = prefix;
                                if (route)
                                    script.emplace_back(poolTotal, raw);
                                if (route == 1)
                                    script.emplace_back(range.back() - range.front() + 1, strength - range.front());
                                forced_generation_test::ScriptRandom random(script);
                                Item item;
                                {
                                    ScopedRollback<RandomEngine *> restoreRandom(&grng, &random);
                                    if (forced)
                                        pItemTable->generateMM8ItemWithForcedEnchantment(level, static_cast<RandomItemType>(type + 1), &item);
                                    else
                                        pItemTable->generateItem(level, static_cast<RandomItemType>(type + 1), &item);
                                }
                                int expectedStrength = strength;
                                if (route == 1 && (enchantment == std::to_underlying(ATTRIBUTE_SKILL_ARMSMASTER) + 1 ||
                                    enchantment == std::to_underlying(ATTRIBUTE_SKILL_DODGE) + 1 ||
                                    enchantment == std::to_underlying(ATTRIBUTE_SKILL_UNARMED) + 1))
                                    expectedStrength /= 2;
                                if (route == 1)
                                    expectedStrength = std::max(expectedStrength, 1);
                                const auto expected = forced_generation_test::expectedItem(std::to_underlying(selected),
                                    route == 1 ? enchantment : 0, route == 1 ? expectedStrength : 0, route == 2 ? enchantment : 0,
                                    pItemTable->items[selected].identifyAndRepairDifficulty ? 0 : 1);
                                EXPECT_TRUE(random.consumed());
                                EXPECT_EQ(random.bounds, random.expectedBounds());
                                EXPECT_EQ(captureMM8WorldItem(item, mm8::liveInventoryContext()), expected);
                                EXPECT_EQ(pParty->mm8GeneratedArtifacts, ledger);
                                ++rows;
                                standardRows += route == 1;
                                specialRows += route == 2;
                                plainRows += route == 0;
                            }
                        }
                    }
                }
            }
        }
        EXPECT_EQ(contexts, 144);
        ASSERT_GT(standardRows, 0);
        ASSERT_GT(specialRows, 0);
        ASSERT_GT(plainRows, 0);
        testing::Test::RecordProperty("initialized_games", 1);
        testing::Test::RecordProperty("native_category_tier_force_contexts", contexts);
        testing::Test::RecordProperty("native_downstream_endpoint_rows", rows);
        testing::Test::RecordProperty("native_standard_endpoint_rows", standardRows);
        testing::Test::RecordProperty("native_special_endpoint_rows", specialRows);
        testing::Test::RecordProperty("native_plain_endpoint_rows", plainRows);
    });
}


GAME_TEST(MM8ItemLifecycle, NativePotionAndWandQuantityEndpointsKeepTheirLiteralDrawBoundsAtEveryTier) {
    ASSERT_NO_FATAL_FAILURE(createLifecycleHero(game));
    const bool old = engine->config->gameplay.FixItemGeneration.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixItemGeneration.setValue(old));
    game.runGameRoutine([&] {
        const auto ledger = pParty->mm8GeneratedArtifacts;
        int rows = 0;
        for (int role = 0; role < 3; ++role) {
            const bool wand = role == 0;
            const bool bottle = role == 2;
            engine->config->gameplay.FixItemGeneration.setValue(!bottle);
            for (int tier = 1; tier <= 6; ++tier) {
                const auto level = static_cast<ItemTreasureLevel>(tier);
                ItemId first = ITEM_NULL, selected = ITEM_NULL;
                int total = 0, choice = 0;
                for (ItemId id : allSpawnableItems()) {
                    const auto &definition = pItemTable->items[id];
                    if (definition.type != (wand ? ITEM_TYPE_WAND : ITEM_TYPE_POTION))
                        continue;
                    if (first == ITEM_NULL)
                        first = id;
                    const int weight = definition.uChanceByTreasureLvl[level];
                    if (selected == ITEM_NULL && weight > 0 && (wand || id != ITEM_POTION_BOTTLE)) {
                        selected = id;
                        choice = total;
                    }
                    total += weight;
                }
                if (bottle) {
                    ASSERT_EQ(first, ITEM_POTION_BOTTLE);
                    selected = first; // Original raw0 keeps the first candidate even at a zero cumulative prefix.
                    choice = 0;
                } else if (selected == ITEM_NULL) {
                    ASSERT_TRUE(wand);
                    ASSERT_EQ(total, 0);
                    selected = first;
                }
                ASSERT_NE(selected, ITEM_NULL);
                for (bool maximum : {false, true}) {
                    if (bottle && maximum)
                        continue;
                    SCOPED_TRACE(fmt::format("role={} tier={} maximum={}", role, tier, maximum));
                    std::vector<std::pair<int, int>> script;
                    if (total)
                        script.emplace_back(total, choice);
                    if (wand) {
                        script.emplace_back(6, maximum ? 5 : 0);
                    } else if (!bottle) {
                        script.emplace_back(4, maximum ? 3 : 0);
                        script.emplace_back(4, maximum ? 3 : 0);
                    }
                    Item item;
                    item.mm8RawRecord = sourceRecord(0);
                    forced_generation_test::ScriptRandom random(script);
                    {
                        ScopedRollback<RandomEngine *> restoreRandom(&grng, &random);
                        pItemTable->generateItem(level, wand ? RANDOM_ITEM_WAND : RANDOM_ITEM_POTION, &item);
                    }
                    auto expected = forced_generation_test::expectedItem(std::to_underlying(selected),
                        !wand && !bottle ? (maximum ? 8 : 2) * tier : 0, 0, 0,
                        pItemTable->items[selected].identifyAndRepairDifficulty ? 0 : 1);
                    if (wand) {
                        const int charges = pItemTable->items[selected].damageMod + (maximum ? 6 : 1);
                        expected.setRawDword(MM8ItemDword::CHARGES, charges);
                        expected.setRawByte(MM8ItemByte::MAX_CHARGES, static_cast<uint8_t>(charges));
                    }
                    EXPECT_TRUE(random.consumed());
                    EXPECT_EQ(random.bounds, random.expectedBounds());
                    EXPECT_EQ(captureMM8WorldItem(item, mm8::liveInventoryContext()), expected);
                    EXPECT_EQ(pParty->mm8GeneratedArtifacts, ledger);
                    ++rows;
                }
            }
        }
        EXPECT_EQ(rows, 30);
        testing::Test::RecordProperty("initialized_games", 1);
        testing::Test::RecordProperty("native_potion_wand_quantity_rows", rows);
    });
}
