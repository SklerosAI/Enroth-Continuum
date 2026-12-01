#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8InventorySnapshot.h"

#include "Utility/Exception.h"

static MM8InventoryContext preflightDefinitions() {
    const std::array<MM8InventoryItemDefinition, 1> definitions = {{
        {{static_cast<ItemId>(802), ITEM_TYPE_SINGLE_HANDED}, Sizei(1, 1)},
    }};
    return MM8InventoryContext(definitions);
}

static Item_MM7 preflightItem(int id) {
    MM8ItemRecord raw;
    raw.setRawDword(MM8ItemDword::NUMBER, std::bit_cast<uint32_t>(id));
    return std::bit_cast<Item_MM7>(raw);
}

static IndoorLocation_MM8 preflightBase() {
    IndoorLocation_MM8 base{};
    base.vertices.resize(2);
    base.faces.resize(1);
    base.sectors.resize(1);
    base.decorations.resize(1);
    base.doorCount = 1;
    base.header.doorsDataSizeBytes = 22;
    return base;
}

static IndoorDelta_MM8 preflightDelta() {
    IndoorDelta_MM8 delta{};
    delta.faceAttributes.resize(1);
    delta.decorationFlags.resize(1);
    delta.doors.resize(1);
    auto &door = delta.doors[0];
    door.numVertices = 2;
    door.numFaces = 1;
    door.numSectors = 1;
    door.numOffsets = 2;
    delta.doorsData = {0, 1, 0, 0, -100, 100, INT16_MIN, INT16_MAX, -1, 2, 3, 4, -32000};
    // Twelve segment words plus a dormant tail word. All offset/texture words are signed values.
    delta.actors.resize(1);
    delta.actors[0].hostilityGroup = 9999; // Explicit invalid type, no monster-table fallback lookup.
    delta.actors[0].items[3] = preflightItem(802);
    delta.actorExtraBuffs.resize(1);
    delta.spriteObjects.resize(1);
    delta.spriteObjects[0].containing_item = preflightItem(802);
    delta.chests.resize(1);
    delta.chests[0].items[139] = preflightItem(802);
    delta.chests[0].inventoryMatrix[0] = 140;
    delta.mapNoteCount = INT32_MIN; // No inferred meaning: raw note counters and inactive bytes stay opaque.
    delta.mapNotes[99].active = 255;
    return delta;
}

struct PreflightGlobalOwners {
    size_t actors = pActors.size();
    size_t sprites = pSpriteObjects.size();
    size_t chests = vChests.size();
    size_t decorations = pLevelDecorations.size();
    const Actor *actor = pActors.empty() ? nullptr : &pActors.front();
    const SpriteObject *sprite = pSpriteObjects.data();
    const Chest *chest = vChests.data();
    const LevelDecoration *decoration = pLevelDecorations.data();
    size_t reuse = nextActorReuseScanStart;

    void check() const {
        EXPECT_EQ(pActors.size(), actors);
        EXPECT_EQ(pSpriteObjects.size(), sprites);
        EXPECT_EQ(vChests.size(), chests);
        EXPECT_EQ(pLevelDecorations.size(), decorations);
        EXPECT_EQ(pActors.empty() ? nullptr : &pActors.front(), actor);
        EXPECT_EQ(pSpriteObjects.data(), sprite);
        EXPECT_EQ(vChests.data(), chest);
        EXPECT_EQ(pLevelDecorations.data(), decoration);
        EXPECT_EQ(nextActorReuseScanStart, reuse);
    }
};

UNIT_TEST(MM8MapPreflight, DetachedIndoorOwnersAndOpaqueValuesNeedNoLiveBase) {
    auto base = preflightBase();
    auto delta = preflightDelta();
    base.header.doorsDataSizeBytes = delta.doorsData.size() * sizeof(int16_t);
    const auto context = preflightDefinitions();
    const std::array<Sizei, 1> chestSizes = {Sizei(1, 1)};
    const PreflightGlobalOwners globals;
    EXPECT_NO_THROW(validateMM8MapDelta(base, delta, context, chestSizes));
    globals.check();
    EXPECT_EQ(delta.chests[0].inventoryMatrix[0], 140);
    EXPECT_EQ(delta.mapNoteCount, INT32_MIN);
    EXPECT_EQ(delta.doorsData.back(), -32000);
}

UNIT_TEST(MM8MapPreflight, ShapeAndEveryDoorSegmentRefuseBeforePublication) {
    auto base = preflightBase();
    auto original = preflightDelta();
    base.header.doorsDataSizeBytes = original.doorsData.size() * sizeof(int16_t);
    const auto context = preflightDefinitions();
    const std::array<Sizei, 1> chestSizes = {Sizei(1, 1)};
    const std::vector<std::function<void(IndoorDelta_MM8 *)>> invalid = {
        [](auto *d) { d->faceAttributes.clear(); },
        [](auto *d) { d->faceAttributes.push_back(0); },
        [](auto *d) { d->decorationFlags.clear(); },
        [](auto *d) { d->doors.clear(); },
        [](auto *d) { d->doorsData.pop_back(); },
        [](auto *d) { d->doors[0].numOffsets = 1; },
        [](auto *d) { d->doors[0].numOffsets = UINT16_MAX; },
        [](auto *d) { d->doorsData[0] = -1; },
        [](auto *d) { d->doorsData[1] = 2; },
        [](auto *d) { d->doorsData[2] = -1; },
        [](auto *d) { d->doorsData[2] = 1; },
        [](auto *d) { d->doorsData[3] = -1; },
        [](auto *d) { d->doorsData[3] = 1; },
    };
    const PreflightGlobalOwners globals;
    for (size_t index = 0; index < invalid.size(); ++index) {
        SCOPED_TRACE(index);
        auto delta = original;
        invalid[index](&delta);
        EXPECT_THROW(validateMM8MapDelta(base, delta, context, chestSizes), Exception);
        globals.check();
    }
    for (int bytes : {-2, 23}) {
        base.header.doorsDataSizeBytes = bytes;
        EXPECT_THROW(validateMM8MapDelta(base, original, context, chestSizes), Exception);
        globals.check();
    }
}

UNIT_TEST(MM8MapPreflight, LateItemChestAndBuffFailuresLeaveAllWorldOwnersUntouched) {
    auto base = preflightBase();
    auto original = preflightDelta();
    base.header.doorsDataSizeBytes = original.doorsData.size() * sizeof(int16_t);
    const auto context = preflightDefinitions();
    const std::array<Sizei, 1> chestSizes = {Sizei(1, 1)};
    const std::vector<std::function<void(IndoorDelta_MM8 *)>> invalid = {
        [](auto *d) { d->actors[0].items[3] = preflightItem(801); },
        [](auto *d) { d->spriteObjects[0].containing_item = preflightItem(801); },
        [](auto *d) { d->chests[0].items[139] = preflightItem(801); },
        [](auto *d) { d->chests[0].inventoryMatrix[0] = 139; },
        [](auto *d) { d->chests[0].chestTypeId = 1; },
        [](auto *d) { d->actorExtraBuffs.clear(); },
        [](auto *d) { d->actorExtraBuffs.resize(2); },
    };
    const PreflightGlobalOwners globals;
    for (size_t index = 0; index < invalid.size(); ++index) {
        SCOPED_TRACE(index);
        auto delta = original;
        invalid[index](&delta);
        EXPECT_THROW(validateMM8MapDelta(base, delta, context, chestSizes), Exception);
        globals.check();
    }
    EXPECT_THROW(validateMM8MapDelta(base, original, context, std::span<const Sizei>{}), Exception);
    globals.check();
}

UNIT_TEST(MM8MapPreflight, OutdoorUsesRawModelFaceCountsAndStagesSameOwners) {
    OutdoorLocation_MM8 base{};
    base.models.resize(2);
    base.models[0].numFaces = 1;
    base.models[1].numFaces = 2;
    base.decorations.resize(2);
    OutdoorDelta_MM8 delta{};
    const auto indoor = preflightDelta();
    delta.faceAttributes.resize(3);
    delta.decorationFlags.resize(2);
    delta.actors = indoor.actors;
    delta.actorExtraBuffs = indoor.actorExtraBuffs;
    delta.spriteObjects = indoor.spriteObjects;
    delta.chests = indoor.chests;
    const auto context = preflightDefinitions();
    const std::array<Sizei, 1> chestSizes = {Sizei(1, 1)};
    const PreflightGlobalOwners globals;
    EXPECT_NO_THROW(validateMM8MapDelta(base, delta, context, chestSizes));
    globals.check();
    delta.chests[0].items[139] = preflightItem(801);
    EXPECT_THROW(validateMM8MapDelta(base, delta, context, chestSizes), Exception);
    globals.check();
    delta.chests.clear();
    delta.faceAttributes.pop_back();
    EXPECT_THROW(validateMM8MapDelta(base, delta, context, chestSizes), Exception);
    delta.faceAttributes.resize(4);
    EXPECT_THROW(validateMM8MapDelta(base, delta, context, chestSizes), Exception);
    delta.faceAttributes.resize(3);
    delta.decorationFlags.pop_back();
    EXPECT_THROW(validateMM8MapDelta(base, delta, context, chestSizes), Exception);
    globals.check();
}
