#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <string>
#include <vector>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/Graphics/FaceEnums.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8IndoorGeometry.h"
#include "Engine/Snapshots/MM8MapDecode.h"

#include "Utility/Exception.h"

struct IndoorGeometryFixture {
    IndoorLocation_MM8 base{};
    IndoorDelta_MM8 delta{};

    IndoorGeometryFixture() {
        base.vertices = {{0, 0, 0}, {100, 0, 0}, {0, 100, 0}};
        base.faces.resize(1);
        base.faces[0].numVertices = 3;
        base.faces[0].sectorId = 1;
        base.faces[0].facePlane.normal.z = 1;
        base.faceData = {0, 1, 2, 0};
        base.faceData.resize(24, INT16_MIN); // Unused intercept/texture values are signed, not vertex links.
        base.faceTextures.resize(1);
        base.faceExtras.resize(1);
        base.faceExtraTextures.resize(1);
        base.sectors.resize(2);
        base.sectors[0].firstBspNode = -1;
        auto &sector = base.sectors[1];
        sector.numFloors = 1;
        sector.numFaces = 1;
        sector.numNonBspFaces = 1;
        sector.numDecorations = 1;
        sector.numLights = 1;
        sector.firstBspNode = -1;
        base.sectorData = {0, 0, 0};
        base.sectorLightData = {0};
        base.decorations.resize(1);
        base.decorationNames.resize(1);
        base.lights.resize(1);
        base.lightGroups = {-123}; // Group meaning is unrelated to index safety.
        base.mapOutlines.resize(1);
        base.mapOutlines[0].uVertex2ID = 1;
        base.doorCount = 1;
        delta.faceAttributes.resize(1);
        delta.decorationFlags.resize(1);
        delta.doors.resize(1);
        auto &door = delta.doors[0];
        door.numVertices = door.numFaces = door.numSectors = door.numOffsets = 1;
        door.moveLength = 10;
        door.openSpeed = door.closeSpeed = 1;
        door.state = std::to_underlying(DOOR_CLOSED);
        delta.doorsData = {0, 0, 1, INT16_MIN, INT16_MAX, 0, 0, 0};
        syncSizes();
    }

    void syncSizes() {
        base.header.faceDataSizeBytes = base.faceData.size() * 2;
        base.header.sectorDataSizeBytes = base.sectorData.size() * 2;
        base.header.sectorLightDataSizeBytes = base.sectorLightData.size() * 2;
        base.header.doorsDataSizeBytes = delta.doorsData.size() * 2;
    }
};

UNIT_TEST(MM8IndoorGeometry, ConsumedSegmentsAndOpaqueTailsAreIndependentOfGlobals) {
    IndoorGeometryFixture f;
    f.base.faceData.push_back(INT16_MAX);
    f.base.sectorData.push_back(UINT16_MAX);
    f.base.sectorLightData.push_back(UINT16_MAX);
    f.delta.doorsData.push_back(INT16_MIN);
    f.syncSizes();
    const auto actors = pActors.size();
    const auto sprites = pSpriteObjects.size();
    const auto chests = vChests.size();
    const auto decorations = pLevelDecorations.size();
    const auto reuse = nextActorReuseScanStart;
    EXPECT_NO_THROW(validateMM8IndoorGeometry(f.base, f.delta));
    EXPECT_EQ(pActors.size(), actors);
    EXPECT_EQ(pSpriteObjects.size(), sprites);
    EXPECT_EQ(vChests.size(), chests);
    EXPECT_EQ(pLevelDecorations.size(), decorations);
    EXPECT_EQ(nextActorReuseScanStart, reuse);
    EXPECT_EQ(f.base.faceData.back(), INT16_MAX);
    EXPECT_EQ(f.delta.doorsData.back(), INT16_MIN);
}

UNIT_TEST(MM8IndoorGeometry, FaceAndParallelArrayFailuresRefuseBeforePointerConstruction) {
    const std::vector<std::function<void(IndoorGeometryFixture *)>> cases = {
        [](auto *f) { f->base.header.faceDataSizeBytes = -2; },
        [](auto *f) { f->base.header.faceDataSizeBytes++; },
        [](auto *f) { f->base.faceData.pop_back(); f->syncSizes(); },
        [](auto *f) { f->base.faceData[0] = -1; },
        [](auto *f) { f->base.faceData[2] = 3; },
        [](auto *f) { f->base.faces[0].numVertices = 105; },
        [](auto *f) { f->base.faces[0].polygonType = 255; },
        [](auto *f) { f->base.spawnPoints.resize(1); },
        [](auto *f) { f->base.faces[0].faceExtraId = 1; },
        [](auto *f) { f->base.faceExtras[0].face_id = -1; },
        [](auto *f) { f->base.faceExtras[0].face_id = 1; },
        [](auto *f) { f->base.faces[0].sectorId = 2; },
        [](auto *f) { f->delta.faceAttributes[0] = std::to_underlying(FACE_IsPortal); f->base.faces[0].backSectorId = -1; },
        [](auto *f) { f->base.faces[0].facePlane.normal.x = std::numeric_limits<float>::infinity(); },
        [](auto *f) { f->base.faceTextures.clear(); },
        [](auto *f) { f->base.faceExtraTextures.clear(); },
        [](auto *f) { f->base.decorationNames.clear(); },
        [](auto *f) { f->base.lightGroups.clear(); },
        [](auto *f) { f->delta.faceAttributes.clear(); },
        [](auto *f) { f->delta.decorationFlags.clear(); },
    };
    for (size_t index = 0; index < cases.size(); ++index) {
        SCOPED_TRACE(index);
        IndoorGeometryFixture f;
        cases[index](&f);
        EXPECT_THROW(validateMM8IndoorGeometry(f.base, f.delta), Exception);
    }
}

UNIT_TEST(MM8IndoorGeometry, SectorLightOutlineAndBspLinksAreCheckedAgainstTheirOwnDomains) {
    const std::vector<std::function<void(IndoorGeometryFixture *)>> cases = {
        [](auto *f) { f->base.sectors.clear(); },
        [](auto *f) { f->base.sectors[1].numNonBspFaces = 2; },
        [](auto *f) { f->base.sectors[1].numPortals = -1; },
        [](auto *f) { f->base.sectorData[0] = 1; },
        [](auto *f) { f->base.sectorData[1] = 1; },
        [](auto *f) { f->base.sectorData[2] = 1; },
        [](auto *f) { f->base.sectorLightData[0] = 1; },
        [](auto *f) { f->base.sectorLightData.clear(); f->syncSizes(); },
        [](auto *f) { f->base.sectors[1].numFaces = UINT16_MAX; },
        [](auto *f) { f->base.mapOutlines[0].uVertex1ID = 3; },
        [](auto *f) { f->base.mapOutlines[0].uFace2ID = 1; },
        [](auto *f) { f->base.mapOutlines.resize(7001); },
        [](auto *f) { f->base.sectors[1].flags = std::to_underlying(SECTOR_HAS_BSP); },
    };
    for (size_t index = 0; index < cases.size(); ++index) {
        SCOPED_TRACE(index);
        IndoorGeometryFixture f;
        cases[index](&f);
        EXPECT_THROW(validateMM8IndoorGeometry(f.base, f.delta), Exception);
    }
    IndoorGeometryFixture f;
    f.base.sectors[1].flags = std::to_underlying(SECTOR_HAS_BSP);
    f.base.sectors[1].firstBspNode = 0;
    f.base.bspNodes = {{-1, -1, 0, 1}};
    EXPECT_NO_THROW(validateMM8IndoorGeometry(f.base, f.delta));
    for (int child : {-2, 0, 1}) {
        f.base.bspNodes[0].uFront = child;
        EXPECT_THROW(validateMM8IndoorGeometry(f.base, f.delta), Exception);
    }
    f.base.bspNodes[0].uFront = -1;
    f.base.bspNodes[0].uBSPFaceIDOffset = 1;
    EXPECT_THROW(validateMM8IndoorGeometry(f.base, f.delta), Exception);
    f.base.bspNodes[0].uBSPFaceIDOffset = 0;
    f.base.bspNodes[0].uNumBSPFaces = 2;
    EXPECT_THROW(validateMM8IndoorGeometry(f.base, f.delta), Exception);
}

UNIT_TEST(MM8IndoorGeometry, DoorGraphAndMovingDoorArithmeticRefuseLateUnsafeValues) {
    const std::vector<std::function<void(IndoorGeometryFixture *)>> cases = {
        [](auto *f) { f->delta.doors.clear(); },
        [](auto *f) { f->delta.doorsData.pop_back(); f->syncSizes(); },
        [](auto *f) { f->delta.doors[0].numOffsets = 0; },
        [](auto *f) { f->delta.doorsData[0] = -1; },
        [](auto *f) { f->delta.doorsData[1] = 1; },
        [](auto *f) { f->delta.doorsData[2] = 2; },
        [](auto *f) { f->base.faces[0].numVertices = 0; },
        [](auto *f) { f->delta.doors[0].state = 4; },
        [](auto *f) { f->delta.doors[0].moveLength = UINT32_MAX; },
        [](auto *f) { f->delta.doors[0].openSpeed = UINT32_MAX; },
        [](auto *f) {
            auto &d = f->delta.doors[0];
            d.state = std::to_underlying(DOOR_CLOSING);
            d.closeSpeed = INT32_MAX;
            d.timeSinceTriggered = UINT32_MAX;
        },
    };
    for (size_t index = 0; index < cases.size(); ++index) {
        SCOPED_TRACE(index);
        IndoorGeometryFixture f;
        cases[index](&f);
        EXPECT_THROW(validateMM8IndoorGeometry(f.base, f.delta), Exception);
    }
    IndoorGeometryFixture f;
    f.delta.doors[0].state = std::to_underlying(DOOR_OPENING);
    f.delta.doors[0].timeSinceTriggered = 128;
    EXPECT_NO_THROW(validateMM8IndoorGeometry(f.base, f.delta));
}

UNIT_TEST(MM8IndoorGeometry, OwnedIndoorBaseAndInitialDeltaReferencesValidateWithoutWorldPublication) {
    const auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    size_t count = 0;
    for (const auto &name : data->mapNames(".blv")) {
        SCOPED_TRACE(name);
        auto base = std::make_unique<IndoorLocation_MM8>();
        auto delta = std::make_unique<IndoorDelta_MM8>();
        decodeMM8IndoorBase(data->gamesData(name), base.get());
        decodeMM8IndoorDelta(data->gamesData(name.substr(0, name.size() - 3) + "dlv"), *base, delta.get());
        EXPECT_NO_THROW(validateMM8IndoorGeometry(*base, *delta));
        ++count;
    }
    EXPECT_GT(count, 0);
}
