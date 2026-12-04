#include <algorithm>
#include <array>
#include <deque>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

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
            {5, ITEM_TYPE_MISC, RANDOM_ITEM_ANY, 2},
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
        table->items[wand].type = ITEM_TYPE_INVALID;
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
        table->items[wand].type = ITEM_TYPE_WAND;
        Item unbacked;
        unbacked.itemId = wand;
        EXPECT_THROW(unbacked.postGenerate(ITEM_SOURCE_MAP), Exception);
        EXPECT_FALSE(unbacked.mm8RawRecord);
        EXPECT_EQ(unbacked.itemId, wand);
    });
}

GAME_TEST(MM8ItemLifecycle, ActorGoldAndByIdSlotsPreserveCurrentNullBackingWithoutResettingDormantMetadata) {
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
    ASSERT_EQ(std::to_underlying(item.itemId), native);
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
            pItemTable->specialEnchantmentChanceForEquipment[ITEM_TREASURE_LEVEL_2], 99u); // Plain99 fixture is reachable.
        for (const auto &[draw, native] : std::array<std::pair<int, int>, 5>{{{0, 137}, {19, 137}, {20, 137}, {21, 138}, {34, 138}}}) {
            SCOPED_TRACE(draw);
            typed_generation_test::Random random({{35, draw}, {100, 99}});
            ScopedRollback<RandomEngine *> randomGuard(&grng, &random);
            Item item;
            item.mm8RawRecord = sourceRecord(0); // Real factory must replace every prior native seed byte.
            pItemTable->generateItem(ITEM_TREASURE_LEVEL_2, RANDOM_ITEM_RING, &item);
            ASSERT_NO_FATAL_FAILURE(typed_generation_test::expectGenerated(item, native));
            EXPECT_FALSE(item.standardEnchantment);
            EXPECT_EQ(item.specialEnchantment, ITEM_ENCHANTMENT_NULL);
            EXPECT_EQ(random.bounds, (std::vector<int>{35, 100}));
            EXPECT_TRUE(random.consumed());
        }
    });
}

GAME_TEST(MM8ItemLifecycle, DeclaredZeroWeightPoolsReachTheRealFactoryWhileAnyKeepsItsOwnSelection) {
    game.runGameRoutine([&] {
        struct Case {
            const char *label;
            std::vector<int> weights;
            std::vector<std::pair<int, int>> script;
            int native;
            std::vector<int> bounds;
        };
        const std::array<Case, 6> cases = {{
            {"leading zero", {0, 5}, {{5, 0}}, 137, {5}},
            {"interior zero endpoint", {2, 0, 3}, {{5, 2}}, 137, {5}},
            {"trailing zero", {5, 0}, {{5, 4}}, 137, {5}},
            {"all zero", {0, 0}, {}, 137, {}},
            {"empty", {}, {}, 1, {}},
            {"single positive", {1}, {{1, 0}}, 137, {1}},
        }};
        for (const auto &entry : cases) {
            SCOPED_TRACE(entry.label);
            auto table = syntheticTable(); // Declared fixture, not a claim that an owned shop has this zero pool.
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
            ASSERT_NO_FATAL_FAILURE(typed_generation_test::expectGenerated(item, entry.native));
            EXPECT_EQ(random.bounds, entry.bounds);
            EXPECT_TRUE(random.consumed());
        }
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
        ASSERT_NO_FATAL_FAILURE(typed_generation_test::expectGenerated(item, 138)); // ANY retains its independent+1 branch.
        EXPECT_EQ(random.bounds, (std::vector<int>{100, 35}));
        EXPECT_TRUE(random.consumed());
    });
}

GAME_TEST(MM8ItemLifecycle, ActualCreationOkPublishesTheNativeBoundaryRingToItsRetainedOwner) {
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
    for (int wait = 0; wait < 30 && current_screen_type != SCREEN_NPC_DIALOGUE; ++wait)
        game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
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
            EXPECT_EQ(item[0], 137u); // Independent original raw20/35 boundary; old+1 would publish138.
            EXPECT_EQ(item[1], 0u);
            EXPECT_EQ(item[2], 0u);
            EXPECT_EQ(item[3], 0u);
        }
    }
    std::ranges::sort(ids);
    EXPECT_EQ(ids, (std::vector<int>{1, 31, 41, 84, 137}));
}
