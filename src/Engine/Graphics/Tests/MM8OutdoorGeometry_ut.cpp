#include <array>
#include <cstdint>
#include <cstring>
#include <functional>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/Graphics/FaceEnums.h"
#include "Engine/Graphics/MM8OutdoorGeometry.h"
#include "Engine/Pid.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8MapDecode.h"
#include "Engine/Tables/TileTable.h"

#include "Library/Binary/BlobSerialization.h"
#include "Library/Lod/LodReader.h"

#include "Utility/Exception.h"

static std::unique_ptr<OutdoorLocation_MM8> geometryBase() {
    auto base = std::make_unique<OutdoorLocation_MM8>();
    base->models.resize(1);
    auto &model = base->models[0];
    model.numVertices = 3;
    model.numFaces = 1;
    model.numNodes = 1;
    model.minX = model.minY = model.minZ = -10;
    model.maxX = model.maxY = model.maxZ = 10;
    base->modelExtras.resize(1);
    auto &extra = base->modelExtras[0];
    extra.vertices = {{-5, -5, 0}, {5, -5, 0}, {0, 5, 0}};
    extra.faces.resize(1);
    extra.faces[0].numVertices = 3;
    extra.faces[0].vertexIds = {0, 1, 2};
    extra.faces[0].polygonType = std::to_underlying(POLYGON_Floor);
    extra.faceTextures.resize(1);
    extra.facesOrdering = {UINT16_MAX}; // Current outdoor reconstruction does not consume these ordering values.
    extra.bspNodes = {{-1234, -2345, -3456, -4567}}; // Node payload is not traversed by the outdoor renderer.
    base->decorations.resize(1);
    base->decorationNames.resize(1);
    base->decorationPidList = {0, Pid::decoration(0).packed(), 0, Pid::face(Pid::ID_MAX).packed()};
    base->decorationMap.fill(1);
    base->spawnPoints.resize(2);
    base->spawnPoints[0].type = std::to_underlying(OBJECT_Actor);
    base->spawnPoints[1].type = std::to_underlying(OBJECT_Sprite);
    return base;
}

static OutdoorDelta_MM8 geometryDelta() {
    OutdoorDelta_MM8 delta{};
    delta.faceAttributes = {0x12345678};
    delta.decorationFlags = {13};
    delta.lastVisitTime = 12345;
    return delta;
}

UNIT_TEST(MM8OutdoorGeometry, ValidConsumedReferencesLeaveUnusedBackingAndSavedFieldsUnchanged) {
    auto base = geometryBase();
    auto delta = geometryDelta();
    base->normalCount = 1;
    base->normals = {{std::numeric_limits<float>::quiet_NaN(), 0, 0}};
    base->modelExtras[0].faces[0].vertexIds[19] = -1; // Unused face slots must remain raw.
    const auto modelBefore = base->models[0];
    const auto faceBefore = base->modelExtras[0].faces[0];
    Blob before;
    serialize(delta, &before);
    EXPECT_NO_THROW(validateMM8OutdoorGeometry(*base, delta));
    EXPECT_EQ(std::memcmp(&modelBefore, &base->models[0], sizeof(modelBefore)), 0);
    EXPECT_EQ(std::memcmp(&faceBefore, &base->modelExtras[0].faces[0], sizeof(faceBefore)), 0);
    Blob after;
    serialize(delta, &after);
    EXPECT_EQ(after.str(), before.str());
    base->decorationMap.fill(base->decorationPidList.size()); // End offset consumes no entries, matching the bounded loop.
    EXPECT_NO_THROW(validateMM8OutdoorGeometry(*base, delta));
}

UNIT_TEST(MM8OutdoorGeometry, ModelSegmentsAndFaceVertexReferencesRejectBeforeConstruction) {
    const std::vector<std::function<void(OutdoorLocation_MM8 &)>> invalid = {
        [](auto &b) { b.modelExtras.clear(); },
        [](auto &b) { b.normalCount = 1; },
        [](auto &b) { b.models[0].numVertices = 4; },
        [](auto &b) { b.models[0].numFaces = 2; },
        [](auto &b) { b.models[0].numNodes = 2; },
        [](auto &b) { b.modelExtras[0].faceTextures.clear(); },
        [](auto &b) { b.modelExtras[0].facesOrdering.clear(); },
        [](auto &b) { b.modelExtras[0].faces[0].numVertices = 21; },
        [](auto &b) { b.modelExtras[0].faces[0].vertexIds[2] = -1; },
        [](auto &b) { b.modelExtras[0].faces[0].vertexIds[2] = 3; },
        [](auto &b) { b.modelExtras[0].faces[0].polygonType = 7; },
    };
    const auto delta = geometryDelta();
    for (const auto &mutate : invalid) {
        auto base = geometryBase();
        mutate(*base);
        EXPECT_THROW(validateMM8OutdoorGeometry(*base, delta), Exception);
        EXPECT_EQ(delta.lastVisitTime, 12345);
    }
}

UNIT_TEST(MM8OutdoorGeometry, BoundingArithmeticDecorationSpansAndSpawnTypesHaveCheckedDomains) {
    const std::vector<std::function<void(OutdoorLocation_MM8 &)>> invalid = {
        [](auto &b) { b.models[0].minX = 11; },
        [](auto &b) { b.models[0].minX = 1; b.models[0].maxX = INT32_MAX; },
        [](auto &b) { b.models[0].minX = INT32_MIN; b.models[0].maxX = 0; },
        [](auto &b) { b.decorationNames.clear(); },
        [](auto &b) { b.decorationMap[19] = UINT32_MAX; },
        [](auto &b) { b.decorationPidList[1] = Pid::decoration(1).packed(); },
        [](auto &b) { b.spawnPoints.back().type = std::to_underlying(OBJECT_Face); },
        [](auto &b) { b.description.back() = 3; },
    };
    const auto delta = geometryDelta();
    for (const auto &mutate : invalid) {
        auto base = geometryBase();
        mutate(*base);
        EXPECT_THROW(validateMM8OutdoorGeometry(*base, delta), Exception);
    }
    auto base = geometryBase();
    base->models[0].minX = base->models[0].maxX = INT32_MAX / 2;
    EXPECT_NO_THROW(validateMM8OutdoorGeometry(*base, delta));
    base->models[0].minX = base->models[0].maxX = INT32_MIN / 2;
    EXPECT_NO_THROW(validateMM8OutdoorGeometry(*base, delta));
}

UNIT_TEST(MM8OutdoorGeometry, DeltaAndRawBaseMustAgreeWithoutRepairOrEntityMutation) {
    auto base = geometryBase();
    auto delta = geometryDelta();
    delta.actors.resize(1);
    delta.actors[0].hp = -123;
    delta.faceAttributes.clear();
    EXPECT_THROW(validateMM8OutdoorGeometry(*base, delta), Exception);
    EXPECT_EQ(delta.actors[0].hp, -123);
    delta.faceAttributes = {123};
    delta.decorationFlags.clear();
    EXPECT_THROW(validateMM8OutdoorGeometry(*base, delta), Exception);
    EXPECT_EQ(delta.actors[0].hp, -123);
}

UNIT_TEST(MM8OutdoorGeometry, SelectedTileBankIsCheckedBeforeConstructionWithNativeFourthSelector) {
    auto base = geometryBase();
    const auto delta = geometryDelta();
    TileTable tiles;
    EXPECT_THROW(validateMM8OutdoorGeometry(*base, delta, tiles), Exception);
    TileData tile;
    tiles.addTile(tile);
    tile.variant = TILE_VARIANT_BASE2;
    tiles.addTile(tile);
    EXPECT_NO_THROW(validateMM8OutdoorGeometry(*base, delta, tiles));
    base->tileMap[127 * 128 + 127] = 255; // Unused native row/column is retained, not reinterpreted as terrain.
    EXPECT_NO_THROW(validateMM8OutdoorGeometry(*base, delta, tiles));
    base->tileMap[126 * 128 + 126] = 2;
    EXPECT_THROW(validateMM8OutdoorGeometry(*base, delta, tiles), Exception);
    base->tileMap[126 * 128 + 126] = 198;
    base->tileTypes[3].tileId = 1;
    EXPECT_NO_THROW(validateMM8OutdoorGeometry(*base, delta, tiles));
    base->tileTypes[3].tileId = 2;
    EXPECT_THROW(validateMM8OutdoorGeometry(*base, delta, tiles), Exception);
}

UNIT_TEST(MM8OutdoorGeometry, OwnedEveryOutdoorBaseAndDeltaPassesPureReferenceChecks) {
    const auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    LodReader games(data->read("data/games.lod"));
    for (const auto &name : data->mapNames(".odm")) {
        SCOPED_TRACE(name);
        auto base = std::make_unique<OutdoorLocation_MM8>();
        auto delta = std::make_unique<OutdoorDelta_MM8>();
        decodeMM8OutdoorBase(games.read(name), base.get());
        decodeMM8OutdoorDelta(games.read(name.substr(0, name.size() - 3) + "ddm"), *base, delta.get());
        EXPECT_NO_THROW(validateMM8OutdoorGeometry(*base, *delta));
    }
}
