#include <array>
#include <bit>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <deque>
#include <memory>
#include <limits>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/Processor.h"
#include "Engine/PartyPlacement.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/SaveLoad.h"
#include "Engine/Random/Random.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8ChestSnapshot.h"
#include "Engine/Snapshots/MM8InventorySnapshot.h"
#include "Engine/Snapshots/MM8CharacterRecord.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIWindow.h"
#include "GUI/GUIProgressBar.h"
#include "GUI/UI/UICharacter.h"

#include "Library/Binary/BlobSerialization.h"
#include "Library/FileSystem/Interface/FileSystem.h"
#include "Library/Lod/LodReader.h"
#include "Library/LodFormats/LodFormats.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"
#include "Utility/ScopedRollback.h"
#include "Utility/ScopeGuard.h"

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
    pActors[0].monsterInfo.treasureLevel = ITEM_TREASURE_LEVEL_1;
    pActors[0].monsterInfo.treasureType = static_cast<RandomItemType>(47);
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

static mm8::MapTimerTail wireTimerTail(uint8_t salt) {
    mm8::MapTimerTail tail;
    for (size_t index = 0; index < tail.size(); ++index)
        tail[index] = static_cast<uint8_t>(index * 53 + salt);
    return tail;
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
    const auto insideTail = wireTimerTail(0xA5);
    indoor.mm8MapTimerTail = insideTail;
    IndoorDelta_MM8 first;
    snapshot(indoor, &first, context, sizes);
    Blob indoorBytes;
    serialize(first, &indoorBytes);
    IndoorLocation_MM7 indoorBase{};
    IndoorDelta_MM8 parsed;
    deserialize(indoorBytes, &parsed, tags::context(indoorBase));
    indoor.mm8MapTimerTail.fill(0);
    reconstruct(parsed, &indoor, context, sizes);
    EXPECT_EQ(indoor.mm8MapTimerTail, insideTail);
    IndoorDelta_MM8 second;
    snapshot(indoor, &second, context, sizes);
    Blob indoorAgain;
    serialize(second, &indoorAgain);
    EXPECT_TRUE(indoorAgain.str() == indoorBytes.str());
    EXPECT_EQ(pActors[0].mm8Buffs[ACTOR_BUFF_FIRST_MM8].expireTime.ticks(), 77);
    EXPECT_EQ(pActors[0].monsterInfo.treasureType, static_cast<RandomItemType>(47));
    EXPECT_EQ(pSpriteObjects[1].uObjectDescID, 433);
    EXPECT_TRUE(vChests[0].inventory.entry(139));

    auto outdoorOwner = std::make_unique<OutdoorLocation>();
    OutdoorLocation &outdoor = *outdoorOwner;
    outdoor.ddm = {};
    outdoor.weather = {};
    outdoor.uFullyRevealedCellOnMap.fill({});
    outdoor.uPartiallyRevealedCellOnMap.fill({});
    outdoor.mm8MapNotes.resize(sizeof(OutdoorDelta_MM8{}.mapNotes) + sizeof(int32_t));
    const auto outsideTail = wireTimerTail(0x3C);
    outdoor.mm8MapTimerTail = outsideTail;
    OutdoorDelta_MM8 outside;
    snapshot(outdoor, &outside, context, sizes);
    Blob outdoorBytes;
    serialize(outside, &outdoorBytes);
    auto outdoorBase = std::make_unique<OutdoorLocation_MM7>();
    OutdoorDelta_MM8 outsideParsed;
    deserialize(outdoorBytes, &outsideParsed, tags::context(*outdoorBase));
    outdoor.mm8MapTimerTail.fill(0);
    reconstruct(outsideParsed, &outdoor, context, sizes);
    EXPECT_EQ(outdoor.mm8MapTimerTail, outsideTail);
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
    const auto liveTail = wireTimerTail(0x6D);
    indoor.mm8MapTimerTail = liveTail;
    IndoorDelta_MM8 valid;
    snapshot(indoor, &valid, context, sizes);
    IndoorDelta_MM8 invalid = valid;
    invalid.chests[0].items[139].itemId = 803;
    invalid.actors[0].hp = 1234;
    invalid.weather.field_2F4.fill(static_cast<char>(0xE7));
    pActors[0].hp = 321;
    indoor.lastVisitTime = Time::fromTicks(999);
    EXPECT_THROW(reconstruct(invalid, &indoor, context, sizes), Exception);
    EXPECT_EQ(pActors[0].hp, 321);
    EXPECT_EQ(indoor.lastVisitTime.ticks(), 999);
    EXPECT_EQ(indoor.mm8MapTimerTail, liveTail);
    invalid = valid;
    invalid.actorExtraBuffs.clear();
    invalid.weather.field_2F4.fill(static_cast<char>(0xE7));
    EXPECT_THROW(reconstruct(invalid, &indoor, context, sizes), Exception);
    EXPECT_EQ(pActors[0].hp, 321);
    EXPECT_EQ(indoor.mm8MapTimerTail, liveTail);
    IndoorDelta_MM8 output = valid;
    output.lastVisitTime = 654;
    indoor.mm8MapNotes.clear();
    EXPECT_THROW(snapshot(indoor, &output, context, sizes), Exception);
    EXPECT_EQ(output.lastVisitTime, 654);
    EXPECT_EQ(output.weather.field_2F4, valid.weather.field_2F4);
}

GAME_TEST(MM8ItemWire, OwnedNativeWorldItemsRoundTripWithoutRepairOrGeneration) {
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
        std::vector<Actor_MM7> actors;
        std::vector<SpriteObject_MM7> sprites;
        if (lower.ends_with(".blv")) {
            IndoorLocation_MM8 base;
            deserialize(lod::decodeMaybeCompressed(archive.read(name)), &base);
            IndoorDelta_MM8 delta;
            deserialize(lod::decodeMaybeCompressed(archive.read(lower.substr(0, lower.size() - 3) + "dlv")), &delta,
                        tags::context(static_cast<const IndoorLocation_MM7 &>(base)));
            chests = std::move(delta.chests);
            actors = std::move(delta.actors);
            sprites = std::move(delta.spriteObjects);
        } else {
            auto base = std::make_unique<OutdoorLocation_MM8>();
            deserialize(lod::decodeMaybeCompressed(archive.read(name)), base.get());
            OutdoorDelta_MM8 delta;
            deserialize(lod::decodeMaybeCompressed(archive.read(lower.substr(0, lower.size() - 3) + "ddm")), &delta,
                        tags::context(static_cast<const OutdoorLocation_MM7 &>(*base)));
            chests = std::move(delta.chests);
            actors = std::move(delta.actors);
            sprites = std::move(delta.spriteObjects);
        }
        auto checkLeaf = [&](const Item_MM7 &wire) {
            const MM8ItemRecord raw = std::bit_cast<MM8ItemRecord>(wire);
            Item projected;
            applyMM8WorldItem(raw, context, &projected);
            const MM8ItemRecord captured = captureMM8WorldItem(projected, context);
            EXPECT_EQ(memcmp(captured.bytes().data(), raw.bytes().data(), MM8ItemRecord::byteSize), 0);
        };
        for (size_t index = 0; index < actors.size(); ++index) {
            SCOPED_TRACE(index);
            for (const Item_MM7 &item : actors[index].items)
                checkLeaf(item);
        }
        for (size_t index = 0; index < sprites.size(); ++index) {
            SCOPED_TRACE(index);
            checkLeaf(sprites[index].containing_item);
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

GAME_TEST(MM8ItemWire, LiveByIdInsertionRetainsVacantSeedAndRefusesUnsupportedSeedsBeforePublication) {
    createHero(game);
    const auto context = mm8::liveInventoryContext();
    MM8CharacterRecord original;
    MM8ItemRecord seed = nativeLeaf(0);
    seed.setRawDword(MM8ItemDword::ENCHANTMENT, 42);
    seed.setRawDword(MM8ItemDword::SPECIAL_ENCHANTMENT, 5);
    original.replaceRawItem(0, seed);
    CharacterInventory inventory;
    applyMM8Inventory(original, context, &inventory);
    const int nextRandom = grng->peek(1000000);
    const InventoryEntry added = mm8::addItemById(&inventory, static_cast<ItemId>(220), std::to_underlying(ITEM_IDENTIFIED));
    ASSERT_TRUE(added);
    EXPECT_EQ(added.index(), 0);
    EXPECT_EQ(added->potionPower, 42);
    EXPECT_EQ(added->maxCharges, 13);
    EXPECT_EQ(added->mm8RawRecord->rawByte(MM8ItemByte::BODY_SLOT), 7);
    EXPECT_EQ(added->mm8RawRecord->rawByte(MM8ItemByte::PADDING), 0xA5);
    EXPECT_EQ(grng->peek(1000000), nextRandom);
    auto captured = original;
    captureMM8Inventory(inventory, original, context, &captured);
    seed.setRawDword(MM8ItemDword::NUMBER, 220);
    EXPECT_EQ(memcmp(captured.rawItem(0).bytes().data(), seed.bytes().data(), MM8ItemRecord::byteSize), 0);

    CharacterInventory refused;
    applyMM8Inventory(original, context, &refused);
    EXPECT_THROW(mm8::addItemById(&refused, ITEM_CRUDE_LONGSWORD), Exception); // Dormant standard code42 is unsupported.
    EXPECT_EQ(refused.size(), 0);
    captureMM8Inventory(refused, original, context, &captured);
    EXPECT_EQ(memcmp(captured.bytes().data(), original.bytes().data(), MM8CharacterRecord::byteSize), 0);
    Item unbackedPositive(ITEM_CRUDE_LONGSWORD);
    EXPECT_THROW(mm8::replaceItemIdPreservingUnion(&unbackedPositive, static_cast<ItemId>(220)), Exception);
    EXPECT_THROW(mm8::setItemIdIntoNull(&unbackedPositive, static_cast<ItemId>(220)), Exception);
    EXPECT_FALSE(unbackedPositive.mm8RawRecord);
}

static void useNativeWireExit(EngineController &game) {
    const MapId sourceMap = engine->_currentLoadedMapId;
    const bool indoor = uCurrentlyLoadedLevelType == LEVEL_INDOOR;
    const auto &faces = indoor ? pIndoor->faces : pOutdoor->faces;
    for (const BLVFace &face : faces) {
        if (face.eventId != 501 || face.facePlane.normal.xy().length() < 0.5f)
            continue;
        const Vec3f center = face.boundingBox.center();
        const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        const Vec3f stand(center.x + normal.x * 150, center.y + normal.y * 150, face.boundingBox.z1 + 1);
        if (indoor && pIndoor->GetSector(stand) == 0)
            continue;
        game.teleportTo(engine->_currentLoadedMapId, stand, std::lround(std::atan2(-normal.y, -normal.x) * 180 / std::numbers::pi));
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        game.tick();
        if (current_screen_type == SCREEN_INPUT_BLV || current_screen_type == SCREEN_CHANGE_LOCATION) {
            game.pressGuiButton("Transition_Yes");
            game.tick();
        }
        if (engine->_currentLoadedMapId == sourceMap || pGameLoadingUI_ProgressBar->IsActive()) {
            try {
                game.skipLoadingScreen();
            } catch (const Exception &error) {
                throw Exception("MM8 exit failed from map {} to {} in screen {}, held item {}, pending {}: {}",
                                std::to_underlying(sourceMap), std::to_underlying(engine->_currentLoadedMapId),
                                std::to_underlying(current_screen_type), std::to_underlying(pParty->pPickedItem.itemId),
                                engine->_pendingTransition.has_value(), error.what());
            }
        }
        game.tick();
        if (current_screen_type == SCREEN_NPC_DIALOGUE) {
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
            game.tick();
        }
        return;
    }
    throw Exception("No authored MM8 temple exit face was available");
}

static void transitionWireMap(EngineController &game, MapId map, Vec3f position) {
    game.runGameRoutine([=] {
        onMapLeave();
        startMapTransition(MapDestination(map, PartyPlacement(position, 0, 0, 0)));
    });
    game.skipLoadingScreen();
    game.tick();
}

static Item generatedWireItem(int owner) {
    Item generated;
    pItemTable->generateItem(ITEM_TREASURE_LEVEL_2, RANDOM_ITEM_SWORD, &generated);
    MM8ItemRecord marked = captureMM8ItemFields(generated, mm8::liveItemDefinition(generated.itemId));
    // Synthetic provenance after the real generator, to detect metadata loss through live ownership changes.
    marked.setRawByte(MM8ItemByte::BODY_SLOT, 13);
    marked.setRawByte(MM8ItemByte::MAX_CHARGES, 77);
    marked.setRawByte(MM8ItemByte::OWNER, owner);
    marked.setRawByte(MM8ItemByte::PADDING, 0xA5);
    applyMM8ItemFields(marked, mm8::liveItemDefinition(generated.itemId), &generated);
    return generated;
}

static void expectParkedWireItem(const MM8ItemRecord &expected, const char *stage) {
    SCOPED_TRACE(stage);
    int found = 0;
    for (const SpriteObject &sprite : pSpriteObjects) {
        const Item &item = sprite.containing_item;
        if (!item.mm8RawRecord || item.mm8RawRecord->rawByte(MM8ItemByte::OWNER) != expected.rawByte(MM8ItemByte::OWNER))
            continue;
        ++found;
        EXPECT_NE(sprite.uObjectDescID, 0);
        const auto captured = captureMM8ItemFields(item, mm8::liveItemDefinition(item.itemId));
        EXPECT_EQ(memcmp(captured.bytes().data(), expected.bytes().data(), MM8ItemRecord::byteSize), 0);
    }
    EXPECT_EQ(found, 1);
}

GAME_TEST(MM8ItemWire, GeneratedInventoryCursorDropsSurviveBothLiveMapParkingRoutes) {
    createHero(game);
    const MapId island = pMapTable->GetMapInfo("out01.odm");
    const MapId temple = pMapTable->GetMapInfo("d05.blv");
    const Vec3f islandPosition = pParty->pos;
    pParty->pCharacters[0].inventory.clear();
    const Item outdoorItem = generatedWireItem(91);
    const auto outdoorRaw = captureMM8ItemFields(outdoorItem, mm8::liveItemDefinition(outdoorItem.itemId));
    ASSERT_TRUE(pParty->pCharacters[0].inventory.tryAdd(Pointi(0, 0), outdoorItem));
    game.pressAndReleaseKey(PlatformKey::KEY_I);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_CHARACTERS);
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(30, 33));
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, outdoorItem.itemId);
    ASSERT_TRUE(pParty->pPickedItem.mm8RawRecord);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(120, 100));
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_TRUE(pParty->pPickedItem.mm8RawRecord);
    EXPECT_EQ(pParty->pPickedItem.mm8RawRecord->rawByte(MM8ItemByte::MAX_CHARGES), 77);
    EXPECT_EQ(pParty->pPickedItem.mm8RawRecord->rawByte(MM8ItemByte::PADDING), 0xA5);
    expectParkedWireItem(outdoorRaw, "outdoor before travel");

    useNativeWireExit(game);
    ASSERT_EQ(engine->_currentLoadedMapId, temple);
    const Vec3f templePosition = pParty->pos;
    const Item indoorItem = generatedWireItem(92);
    const auto indoorRaw = captureMM8ItemFields(indoorItem, mm8::liveItemDefinition(indoorItem.itemId));
    pParty->setHoldingItem(indoorItem);
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(120, 100));
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    expectParkedWireItem(indoorRaw, "indoor before travel");
    // Use the production transition API, which parks MM8 maps. The test teleport helper bypasses that save action.
    transitionWireMap(game, island, islandPosition);
    ASSERT_EQ(engine->_currentLoadedMapId, island);
    expectParkedWireItem(outdoorRaw, "outdoor after reload");
    {
        SCOPED_TRACE("parked indoor delta before reload");
        LodReader archive(dfs->read("data/games.lod"));
        auto base = std::make_unique<IndoorLocation_MM8>();
        deserialize(lod::decodeMaybeCompressed(archive.read("d05.blv")), base.get());
        auto parked = std::make_unique<IndoorDelta_MM8>();
        deserialize(lod::decodeMaybeCompressed(pMapDeltas.at("d05.dlv")), parked.get(),
                    tags::context(static_cast<const IndoorLocation_MM7 &>(*base)));
        int found = 0;
        for (const SpriteObject_MM7 &sprite : parked->spriteObjects) {
            const MM8ItemRecord record = std::bit_cast<MM8ItemRecord>(sprite.containing_item);
            if (record.rawByte(MM8ItemByte::OWNER) != 92)
                continue;
            ++found;
            EXPECT_EQ(memcmp(record.bytes().data(), indoorRaw.bytes().data(), MM8ItemRecord::byteSize), 0);
        }
        EXPECT_EQ(found, 1);
    }
    transitionWireMap(game, temple, templePosition);
    ASSERT_EQ(engine->_currentLoadedMapId, temple);
    expectParkedWireItem(indoorRaw, "indoor after reload");
}

GAME_TEST(MM8ItemWire, PaperdollSwapClearsDepartingBodyWhileSimpleUnequipAndGridInsertionRetainIt) {
    createHero(game);
    ItemId ringId = ITEM_NULL;
    for (ItemId id : pItemTable->items.indices()) {
        if (pItemTable->items[id].type == ITEM_TYPE_RING) {
            ringId = id;
            break;
        }
    }
    ASSERT_NE(ringId, ITEM_NULL);
    CharacterInventory &inventory = pParty->pCharacters[0].inventory;
    inventory.clear();
    Item first;
    mm8::setItemIdIntoNull(&first, ringId, std::to_underlying(ITEM_IDENTIFIED));
    first.mm8RawRecord->setRawByte(MM8ItemByte::OWNER, 91);
    Item second = first;
    second.mm8RawRecord->setRawByte(MM8ItemByte::OWNER, 92);
    ASSERT_TRUE(inventory.equip(ITEM_SLOT_RING1, first));
    game.pressAndReleaseKey(PlatformKey::KEY_I);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_CHARACTERS);
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(615, 315)); // Show the ring hit boxes.
    game.tick();
    ASSERT_TRUE(ringscreenactive());
    pParty->setHoldingItem(second);
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(505, 215)); // Replace ring1 through the ordinary UI.
    game.tick();
    ASSERT_TRUE(inventory.entry(ITEM_SLOT_RING1));
    EXPECT_EQ(inventory.entry(ITEM_SLOT_RING1)->mm8RawRecord->rawByte(MM8ItemByte::BODY_SLOT), std::to_underlying(ITEM_SLOT_RING1));
    ASSERT_TRUE(pParty->pPickedItem.mm8RawRecord);
    EXPECT_EQ(pParty->pPickedItem.mm8RawRecord->rawByte(MM8ItemByte::OWNER), 91);
    EXPECT_EQ(pParty->pPickedItem.mm8RawRecord->rawByte(MM8ItemByte::BODY_SLOT), 0);
    pParty->takeHoldingItem();
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(505, 215)); // Simple unequip preserves the old slot byte.
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, ringId);
    EXPECT_EQ(pParty->pPickedItem.mm8RawRecord->rawByte(MM8ItemByte::OWNER), 92);
    EXPECT_EQ(pParty->pPickedItem.mm8RawRecord->rawByte(MM8ItemByte::BODY_SLOT), std::to_underlying(ITEM_SLOT_RING1));
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(30, 33));
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    const auto gridRing = inventory.find(ringId);
    ASSERT_TRUE(gridRing);
    EXPECT_EQ(gridRing.zone(), INVENTORY_ZONE_GRID);
    EXPECT_EQ(gridRing->mm8RawRecord->rawByte(MM8ItemByte::BODY_SLOT), std::to_underlying(ITEM_SLOT_RING1));
}

GAME_TEST(MM8ItemWire, HeroSkillGrantsHaveNativeOwnersBeforeOrdinaryInventoryInput) {
    createHero(game);
    ASSERT_GT(pParty->pCharacters[0].inventory.size(), 1);
    for (const auto entry : pParty->pCharacters[0].inventory.entries()) {
        ASSERT_TRUE(entry->mm8RawRecord);
        EXPECT_NO_THROW(captureMM8ItemFields(*entry, mm8::liveItemDefinition(entry->itemId)));
    }
}

GAME_TEST(MM8ItemWire, InitSpecialUsesSignedByteTemplateStrengthAndRefusesNarrowingBeforeWrites) {
    createHero(game);
    auto replacement = pItemTable->items[ITEM_CRUDE_LONGSWORD];
    replacement.rarity = RARITY_SPECIAL;
    replacement.standardEnchantment = ATTRIBUTE_SPEED;
    replacement.specialEnchantment = static_cast<ItemEnchantment>(5);
    ScopedRollback definitionGuard(&pItemTable->items[ITEM_CRUDE_LONGSWORD], replacement);
    auto &definition = pItemTable->items[ITEM_CRUDE_LONGSWORD];
    const auto original = nativeLeaf(1);
    for (int strength : {-128, -1, 0, 127}) {
        definition.standardEnchantmentStrength = strength;
        auto raw = original;
        mm8::initializeSpecialItem(&raw, ITEM_CRUDE_LONGSWORD);
        EXPECT_EQ(std::bit_cast<int32_t>(raw.rawDword(MM8ItemDword::ENCHANTMENT_STRENGTH)), strength);
        auto expected = original;
        expected.setRawDword(MM8ItemDword::ENCHANTMENT, 6);
        expected.setRawDword(MM8ItemDword::SPECIAL_ENCHANTMENT, 5);
        expected.setRawDword(MM8ItemDword::ENCHANTMENT_STRENGTH, std::bit_cast<uint32_t>(static_cast<int32_t>(strength)));
        EXPECT_EQ(memcmp(raw.bytes().data(), expected.bytes().data(), MM8ItemRecord::byteSize), 0);
    }
    for (int strength : {-129, 128}) {
        definition.standardEnchantmentStrength = strength;
        auto raw = original;
        EXPECT_THROW(mm8::initializeSpecialItem(&raw, ITEM_CRUDE_LONGSWORD), Exception);
        EXPECT_EQ(memcmp(raw.bytes().data(), original.bytes().data(), MM8ItemRecord::byteSize), 0);
    }
    definition.standardEnchantmentStrength = 0;
    for (int attribute : {-1, 24, std::numeric_limits<int>::max()}) {
        definition.standardEnchantment = static_cast<Attribute>(attribute);
        auto raw = original;
        EXPECT_THROW(mm8::initializeSpecialItem(&raw, ITEM_CRUDE_LONGSWORD), Exception);
        EXPECT_EQ(memcmp(raw.bytes().data(), original.bytes().data(), MM8ItemRecord::byteSize), 0);
    }
    definition.rarity = RARITY_COMMON;
    definition.standardEnchantmentStrength = 1000;
    auto raw = original;
    mm8::initializeSpecialItem(&raw, ITEM_CRUDE_LONGSWORD);
    EXPECT_EQ(memcmp(raw.bytes().data(), original.bytes().data(), MM8ItemRecord::byteSize), 0);
}

GAME_TEST(MM8ItemWire, TimerTailIsRetainedWhenCorrectionIsDisabledAndOutdoorRefusalIsAtomic) {
    createHero(game);
    const bool originalFix = engine->config->gameplay.FixMapTimers.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMapTimers.setValue(originalFix));
    engine->config->gameplay.FixMapTimers.setValue(false);
    ScopedMM8WireOwners owners;
    const auto context = definitions();
    const std::array<Sizei, 1> sizes = {Sizei(2, 2)};
    syntheticOwners(context);
    IndoorLocation indoor;
    indoor.dlv = {};
    indoor._visible_outlines.fill(0);
    EXPECT_EQ(indoor.mm8MapTimerTail, mm8::MapTimerTail{});
    indoor.mm8MapNotes.resize(sizeof(IndoorDelta_MM8{}.mapNotes) + sizeof(int32_t));
    const auto insideTail = wireTimerTail(0x84);
    indoor.mm8MapTimerTail = insideTail;
    IndoorDelta_MM8 inside;
    snapshot(indoor, &inside, context, sizes);
    indoor.mm8MapTimerTail.fill(0);
    reconstruct(inside, &indoor, context, sizes);
    EXPECT_EQ(indoor.mm8MapTimerTail, insideTail);

    const auto outsideTail = wireTimerTail(0xF1);
    OutdoorLocation outdoor;
    outdoor.ddm = {};
    outdoor.uFullyRevealedCellOnMap.fill({});
    outdoor.uPartiallyRevealedCellOnMap.fill({});
    EXPECT_EQ(outdoor.mm8MapTimerTail, mm8::MapTimerTail{});
    outdoor.mm8MapNotes.resize(sizeof(OutdoorDelta_MM8{}.mapNotes) + sizeof(int32_t));
    outdoor.mm8MapTimerTail = outsideTail;
    OutdoorDelta_MM8 valid;
    snapshot(outdoor, &valid, context, sizes);
    outdoor.mm8MapTimerTail.fill(0);
    reconstruct(valid, &outdoor, context, sizes);
    EXPECT_EQ(outdoor.mm8MapTimerTail, outsideTail);
    auto invalid = valid;
    invalid.chests[0].items[139].itemId = 803;
    invalid.weather.field_2F4.fill(static_cast<char>(0xAB));
    pActors[0].hp = 432;
    outdoor.lastVisitTime = Time::fromTicks(876);
    EXPECT_THROW(reconstruct(invalid, &outdoor, context, sizes), Exception);
    EXPECT_EQ(outdoor.mm8MapTimerTail, outsideTail);
    EXPECT_EQ(pActors[0].hp, 432);
    EXPECT_EQ(outdoor.lastVisitTime.ticks(), 876);

    // Actual unload/return exercises Release in the affected profile gate, without invalidating this live renderer.
}
