#include <array>
#include <bit>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <deque>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8ChestSnapshot.h"
#include "Engine/Snapshots/MM8InventorySnapshot.h"
#include "Engine/Tables/ItemTable.h"

#include "Library/Binary/BlobSerialization.h"
#include "Library/FileSystem/Interface/FileSystem.h"
#include "Library/Lod/LodReader.h"
#include "Library/LodFormats/LodFormats.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static void createHero(EngineController &game) {
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_A);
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
    game.tick(2);
}

static MM8InventoryContext definitions() {
    const std::array<MM8InventoryItemDefinition, 4> values = {{
        {{ITEM_CRUDE_LONGSWORD, ITEM_TYPE_SINGLE_HANDED}, {1, 1}},
        {{static_cast<ItemId>(187), ITEM_TYPE_GOLD}, {1, 1}},
        {{static_cast<ItemId>(220), ITEM_TYPE_POTION}, {1, 1}},
        {{static_cast<ItemId>(802), ITEM_TYPE_MISC}, {1, 1}}
    }};
    return MM8InventoryContext(values);
}

static MM8ItemRecord nativeLeaf(int32_t id) {
    MM8ItemRecord result;
    result.setRawDword(MM8ItemDword::NUMBER, std::bit_cast<uint32_t>(id));
    const bool opaque = id <= 0;
    result.setRawDword(MM8ItemDword::ENCHANTMENT, opaque ? UINT32_MAX : id == 220 ? 42 : 1);
    result.setRawDword(MM8ItemDword::SPECIAL_ENCHANTMENT, opaque ? UINT32_MAX : id == 187 ? 345678 : 5);
    result.setRawDword(MM8ItemDword::FLAGS, 0x40000001);
    result.setRawByte(MM8ItemByte::BODY_SLOT, 7);
    result.setRawByte(MM8ItemByte::MAX_CHARGES, 13);
    result.setRawByte(MM8ItemByte::OWNER, 91);
    result.setRawByte(MM8ItemByte::PADDING, 0xA5);
    result.setExpirationBits(0x8000000000000000ULL);
    return result;
}

static Item runtimeLeaf(int32_t id, const MM8InventoryContext &context) {
    Item result;
    applyMM8WorldItem(nativeLeaf(id), context, &result);
    return result;
}

static void putLeaf(const MM8ItemRecord &src, Item_MM7 *dst) {
    memcpy(dst, src.bytes().data(), sizeof(*dst));
}

static std::string leafBytes(const Item_MM7 &item) {
    return std::string(reinterpret_cast<const char *>(&item), sizeof(item));
}

class ScopedMM8WireOwners {
 public:
    ScopedMM8WireOwners()
        : actors(std::move(pActors)), sprites(std::move(pSpriteObjects)), chests(std::move(vChests)),
          decorations(std::move(pLevelDecorations)), variables(engine->_persistentVariables), reuse(nextActorReuseScanStart) {
        pActors.clear();
        pSpriteObjects.clear();
        vChests.clear();
        pLevelDecorations.clear();
    }
    ~ScopedMM8WireOwners() {
        pActors = std::move(actors);
        pSpriteObjects = std::move(sprites);
        vChests = std::move(chests);
        pLevelDecorations = std::move(decorations);
        engine->_persistentVariables = variables;
        nextActorReuseScanStart = reuse;
    }

 private:
    std::deque<Actor> actors;
    std::vector<SpriteObject> sprites;
    std::vector<Chest> chests;
    std::vector<LevelDecoration> decorations;
    decltype(engine->_persistentVariables) variables;
    decltype(nextActorReuseScanStart) reuse;
};

static void syntheticOwners(const MM8InventoryContext &context) {
    // Synthetic wire ownership only. No partial Party or native session is published by these tests.
    pActors.resize(1);
    pActors[0].monsterInfo.id = static_cast<MonsterId>(1);
    for (int index = 0; index < 4; ++index)
        pActors[0].items[index] = runtimeLeaf(std::array<int32_t, 4>{187, 220, 0, -3}[index], context);
    pActors[0].mm8Buffs[ACTOR_BUFF_FIRST_MM8].expireTime = Time::fromTicks(77);
    pSpriteObjects.resize(2);
    for (int index = 0; index < 2; ++index) {
        pSpriteObjects[index].spriteId = static_cast<SpriteId>(21 + index);
        pSpriteObjects[index].uObjectDescID = 432 + index;
        pSpriteObjects[index].containing_item = runtimeLeaf(index ? -3 : 187, context);
    }
    Chest_MM7 wire{};
    putLeaf(nativeLeaf(187), &wire.items[0]);
    putLeaf(nativeLeaf(0), &wire.items[31]);
    putLeaf(nativeLeaf(802), &wire.items[138]);
    putLeaf(nativeLeaf(-3), &wire.items[139]);
    wire.inventoryMatrix[3] = 1;
    wire.inventoryMatrix[139] = -2000; // Dormant matrix tail survives independently of the 2x2 visible grid.
    vChests.resize(1);
    applyMM8Chest(wire, {2, 2}, context, &vChests[0]);
}

GAME_TEST(MM8ItemWire, EntityLeavesKeepNativeRolesAndRefuseLatePartialPublication) {
    createHero(game);
    ScopedMM8WireOwners owners;
    const auto context = definitions();
    syntheticOwners(context);
    Actor_MM7 wire{};
    snapshotMM8Actor(pActors[0], &wire, context);
    EXPECT_EQ(wire.items[0].specialEnchantmentOrGoldAmount, 345678);
    Actor restored{};
    reconstructMM8Actor(wire, &restored, context);
    EXPECT_EQ(restored.items[0].goldAmount, 345678);
    EXPECT_EQ(restored.items[1].potionPower, 42);
    Actor_MM7 again{};
    snapshotMM8Actor(restored, &again, context);
    for (size_t index = 0; index < 4; ++index)
        EXPECT_EQ(leafBytes(again.items[index]), leafBytes(wire.items[index]));
    restored.hp = 321;
    wire.items[3].itemId = 803;
    EXPECT_THROW(reconstructMM8Actor(wire, &restored, context), Exception);
    EXPECT_EQ(restored.hp, 321);
    Actor_MM7 untouched{};
    untouched.hp = 654;
    pActors[0].items[3] = Item(ITEM_CRUDE_LONGSWORD); // A reachable unbacked positive needs a producer, never a writer fallback.
    EXPECT_THROW(snapshotMM8Actor(pActors[0], &untouched, context), Exception);
    EXPECT_EQ(untouched.hp, 654);

    SpriteObject_MM7 sprite{};
    snapshotMM8SpriteObject(pSpriteObjects[1], &sprite, context);
    SpriteObject reloaded{};
    reconstructMM8SpriteObject(sprite, &reloaded, context);
    EXPECT_EQ(reloaded.uObjectDescID, 433); // No negative marker lookup in the legacy item table fixup.
    SpriteObject_MM7 spriteAgain{};
    snapshotMM8SpriteObject(reloaded, &spriteAgain, context);
    EXPECT_EQ(leafBytes(spriteAgain.containing_item), leafBytes(sprite.containing_item));
}

GAME_TEST(MM8ItemWire, BothNativeDeltaFormatsKeepActorSpriteAndAllChestOwners) {
    createHero(game);
    ScopedMM8WireOwners owners;
    const auto context = definitions();
    const std::array<Sizei, 1> sizes = {Sizei(2, 2)};
    syntheticOwners(context);
    IndoorLocation indoor;
    indoor.dlv = {};
    indoor._visible_outlines.fill(0);
    indoor.mm8MapNotes.resize(sizeof(IndoorDelta_MM8{}.mapNotes) + sizeof(int32_t));
    IndoorDelta_MM8 first;
    snapshot(indoor, &first, context, sizes);
    Blob indoorBytes;
    serialize(first, &indoorBytes);
    IndoorLocation_MM7 indoorBase{};
    IndoorDelta_MM8 parsed;
    deserialize(indoorBytes, &parsed, tags::context(indoorBase));
    reconstruct(parsed, &indoor, context, sizes);
    IndoorDelta_MM8 second;
    snapshot(indoor, &second, context, sizes);
    Blob indoorAgain;
    serialize(second, &indoorAgain);
    EXPECT_TRUE(indoorAgain.str() == indoorBytes.str());
    EXPECT_EQ(pActors[0].mm8Buffs[ACTOR_BUFF_FIRST_MM8].expireTime.ticks(), 77);
    EXPECT_EQ(pSpriteObjects[1].uObjectDescID, 433);
    EXPECT_TRUE(vChests[0].inventory.entry(139));

    auto outdoorOwner = std::make_unique<OutdoorLocation>();
    OutdoorLocation &outdoor = *outdoorOwner;
    outdoor.ddm = {};
    outdoor.weather = {};
    outdoor.uFullyRevealedCellOnMap.fill({});
    outdoor.uPartiallyRevealedCellOnMap.fill({});
    outdoor.mm8MapNotes.resize(sizeof(OutdoorDelta_MM8{}.mapNotes) + sizeof(int32_t));
    OutdoorDelta_MM8 outside;
    snapshot(outdoor, &outside, context, sizes);
    Blob outdoorBytes;
    serialize(outside, &outdoorBytes);
    auto outdoorBase = std::make_unique<OutdoorLocation_MM7>();
    OutdoorDelta_MM8 outsideParsed;
    deserialize(outdoorBytes, &outsideParsed, tags::context(*outdoorBase));
    reconstruct(outsideParsed, &outdoor, context, sizes);
    OutdoorDelta_MM8 outsideAgain;
    snapshot(outdoor, &outsideAgain, context, sizes);
    Blob outdoorAgain;
    serialize(outsideAgain, &outdoorAgain);
    EXPECT_TRUE(outdoorAgain.str() == outdoorBytes.str());
    EXPECT_EQ(outsideAgain.chests[0].inventoryMatrix[139], -2000);
}

GAME_TEST(MM8ItemWire, LateItemAndExtraMetadataRefusalsLeaveCurrentOwnersUntouched) {
    createHero(game);
    ScopedMM8WireOwners owners;
    const auto context = definitions();
    const std::array<Sizei, 1> sizes = {Sizei(2, 2)};
    syntheticOwners(context);
    IndoorLocation indoor;
    indoor.dlv = {};
    indoor._visible_outlines.fill(0);
    indoor.mm8MapNotes.resize(sizeof(IndoorDelta_MM8{}.mapNotes) + sizeof(int32_t));
    IndoorDelta_MM8 valid;
    snapshot(indoor, &valid, context, sizes);
    IndoorDelta_MM8 invalid = valid;
    invalid.chests[0].items[139].itemId = 803;
    invalid.actors[0].hp = 1234;
    pActors[0].hp = 321;
    indoor.lastVisitTime = Time::fromTicks(999);
    EXPECT_THROW(reconstruct(invalid, &indoor, context, sizes), Exception);
    EXPECT_EQ(pActors[0].hp, 321);
    EXPECT_EQ(indoor.lastVisitTime.ticks(), 999);
    invalid = valid;
    invalid.actorExtraBuffs.clear();
    EXPECT_THROW(reconstruct(invalid, &indoor, context, sizes), Exception);
    EXPECT_EQ(pActors[0].hp, 321);
    IndoorDelta_MM8 output = valid;
    output.lastVisitTime = 654;
    indoor.mm8MapNotes.clear();
    EXPECT_THROW(snapshot(indoor, &output, context, sizes), Exception);
    EXPECT_EQ(output.lastVisitTime, 654);
}

GAME_TEST(MM8ItemWire, OwnedNativeChestRecordsRoundTripWithoutRepairOrGeneration) {
    createHero(game);
    std::vector<MM8InventoryItemDefinition> values;
    for (ItemId id : pItemTable->items.indices())
        values.push_back({{id, pItemTable->items[id].type}, pItemTable->itemSizes[id]});
    const MM8InventoryContext context(values);
    LodReader archive(dfs->read("data/games.lod"));
    int checked = 0;
    for (const std::string &name : archive.ls()) {
        std::string lower = name;
        for (char &character : lower)
            character = static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
        if (!lower.ends_with(".blv") && !lower.ends_with(".odm"))
            continue;
        SCOPED_TRACE(name);
        std::vector<Chest_MM7> chests;
        if (lower.ends_with(".blv")) {
            IndoorLocation_MM8 base;
            deserialize(lod::decodeMaybeCompressed(archive.read(name)), &base);
            IndoorDelta_MM8 delta;
            deserialize(lod::decodeMaybeCompressed(archive.read(lower.substr(0, lower.size() - 3) + "dlv")), &delta,
                        tags::context(static_cast<const IndoorLocation_MM7 &>(base)));
            chests = std::move(delta.chests);
        } else {
            auto base = std::make_unique<OutdoorLocation_MM8>();
            deserialize(lod::decodeMaybeCompressed(archive.read(name)), base.get());
            OutdoorDelta_MM8 delta;
            deserialize(lod::decodeMaybeCompressed(archive.read(lower.substr(0, lower.size() - 3) + "ddm")), &delta,
                        tags::context(static_cast<const OutdoorLocation_MM7 &>(*base)));
            chests = std::move(delta.chests);
        }
        for (size_t index = 0; index < chests.size(); ++index) {
            SCOPED_TRACE(index);
            ASSERT_LT(chests[index].chestTypeId, 8);
            Chest staged;
            // Both eight-entry native geometry tables are 9 throughout. Native UI offsets have a separate owner.
            applyMM8Chest(chests[index], {9, 9}, context, &staged);
            Chest_MM7 captured;
            captureMM8Chest(staged, context, &captured);
            EXPECT_EQ(memcmp(&captured, &chests[index], sizeof(captured)), 0);
            ++checked;
        }
    }
    EXPECT_GT(checked, 0);
}
