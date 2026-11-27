#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/EntitySnapshots.h"

#include "Library/Binary/BlobSerialization.h"

#include "Utility/Memory/MemSet.h"

UNIT_TEST(MM8Maps, SectorKeepsMM7FieldsAfterItsExtraField) {
    // An MM8 sector has one more field after the flags, every other field keeps MM7's layout.
    BLVSector_MM7 expected;
    memzero(&expected);
    expected.flags = 0x400;
    expected.numFloors = 3;
    expected.numLights = 7;
    expected.minAmbientLightLevel = 12;
    expected.boundingBox.x2 = 900;

    BLVSector_MM8 sector;
    sector.flags = expected.flags;
    sector.eaxEnvironment = 5;
    std::memcpy(sector.mm7Fields.data(), reinterpret_cast<const char *>(&expected) + sizeof(int32_t), sector.mm7Fields.size());

    BLVSector_MM7 converted;
    reconstruct(sector, &converted);
    EXPECT_EQ(std::memcmp(&converted, &expected, sizeof(expected)), 0);
}

UNIT_TEST(MM8Maps, OwnedIndoorMapsLoad) {
    // Every MM8 indoor map is consumed exactly, and its sectors' counts add up to the sector data it ships.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    const std::vector<std::string> names = data->mapNames(".blv");
    ASSERT_FALSE(names.empty());
    for (const std::string &name : names) {
        SCOPED_TRACE(name);
        IndoorLocation_MM8 location;
        ASSERT_NO_THROW(deserialize(data->gamesData(name), &location));

        size_t sectorData = 0;
        size_t sectorLightData = 0;
        for (const BLVSector_MM7 &sector : location.sectors) {
            sectorData += sector.numFloors + sector.numWalls + sector.numCeilings + sector.numFluids + sector.numPortals +
                          sector.numFaces + sector.numCogs + sector.numDecorations + sector.numMarkers;
            sectorLightData += sector.numLights;
        }
        EXPECT_EQ(sectorData, location.sectorData.size());
        EXPECT_EQ(sectorLightData, location.sectorLightData.size());
        EXPECT_EQ(location.lightGroups.size(), location.lights.size());

        IndoorLocation_MM7 mm7;
        EXPECT_ANY_THROW(deserialize(data->gamesData(name), &mm7));
    }
}

UNIT_TEST(MM8Maps, OwnedOutdoorMapsLoad) {
    // Every MM8 outdoor map is consumed exactly, and each picks one of the three tile tables.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    const std::vector<std::string> names = data->mapNames(".odm");
    ASSERT_FALSE(names.empty());
    for (const std::string &name : names) {
        SCOPED_TRACE(name);
        OutdoorLocation_MM8 location;
        ASSERT_NO_THROW(deserialize(data->gamesData(name), &location));
        EXPECT_LE(location.description.back(), 2);
        EXPECT_EQ(location.unk_0, 0);
    }
}
