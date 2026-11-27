#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/EntitySnapshots.h"

#include "Library/Binary/BlobSerialization.h"

#include "Utility/Exception.h"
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

UNIT_TEST(MM8Maps, MonsterResistancesKeepImmunity) {
    // MM8 stores resistances in 16 bits with 65000 for immunity, which becomes MM7's 200.
    MonsterInfo_MM8 info;
    memzero(&info);
    info.resistances[0] = 65000;
    info.resistances[9] = 75;
    info.hp = 1234;

    MonsterInfo_MM7 converted;
    reconstruct(info, &converted);
    EXPECT_EQ(converted.resFire, 200);
    EXPECT_EQ(converted.resPhysical, 75);
    EXPECT_EQ(converted.hp, 1234);

    info.resistances[4] = 300;
    EXPECT_THROW(reconstruct(info, &converted), Exception);
}

UNIT_TEST(MM8Maps, ActorFieldsShiftPastTheWiderParts) {
    // Fields after the monster info and after the buffs keep their MM7 meaning in an MM8 actor.
    Actor_MM8 actor;
    memzero(&actor);
    actor.npcId = 17;
    actor.monsterInfo.id = 42;
    actor.sectorId = 9;
    actor.buffs[20].power = 3;
    actor.group = 31;
    actor.uniqueNameIndex = 5;

    Actor_MM7 converted;
    reconstruct(actor, &converted);
    EXPECT_EQ(converted.npcId, 17);
    EXPECT_EQ(converted.monsterInfo.id, 42);
    EXPECT_EQ(converted.sectorId, 9);
    EXPECT_EQ(converted.buffs[20].power, 3);
    EXPECT_EQ(converted.group, 31);
    EXPECT_EQ(converted.uniqueNameIndex, 5);

    actor.buffs[25].expireTime = 100;
    EXPECT_THROW(reconstruct(actor, &converted), Exception);
}

UNIT_TEST(MM8Maps, OwnedDeltasLoad) {
    // Every MM8 map delta is consumed exactly against its base map, and its actors stand where they started.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    size_t actorCount = 0;
    for (const std::string &name : data->mapNames(".blv")) {
        SCOPED_TRACE(name);
        IndoorLocation_MM8 location;
        deserialize(data->gamesData(name), &location);
        IndoorDelta_MM8 delta;
        ASSERT_NO_THROW(deserialize(data->gamesData(name.substr(0, name.size() - 3) + "dlv"), &delta,
                                    tags::context(static_cast<const IndoorLocation_MM7 &>(location))));
        for (const Actor_MM7 &actor : delta.actors)
            EXPECT_EQ(actor.pos, actor.initialPosition);
        for (const MapNote_MM8 &note : delta.mapNotes)
            EXPECT_EQ(note.active, 0);
        actorCount += delta.actors.size();
    }
    for (const std::string &name : data->mapNames(".odm")) {
        SCOPED_TRACE(name);
        OutdoorLocation_MM8 location;
        deserialize(data->gamesData(name), &location);
        OutdoorDelta_MM8 delta;
        ASSERT_NO_THROW(deserialize(data->gamesData(name.substr(0, name.size() - 3) + "ddm"), &delta,
                                    tags::context(static_cast<const OutdoorLocation_MM7 &>(location))));
        for (const Actor_MM7 &actor : delta.actors)
            EXPECT_EQ(actor.pos, actor.initialPosition);
        actorCount += delta.actors.size();
    }
    EXPECT_GT(actorCount, 0);
}
