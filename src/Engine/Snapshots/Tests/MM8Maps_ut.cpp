#include <cstring>
#include <array>
#include <initializer_list>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <utility>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/Evt/EvtProgram.h"
#include "Engine/MM8/MM8BountyRules.h"
#include "Engine/MM8/MM8Executable.h"
#include "Engine/Snapshots/MM8MapDecode.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/EntitySnapshots.h"
#include "Engine/Snapshots/TableSerialization.h"
#include "Engine/Graphics/MM8OutdoorTiles.h"
#include "Engine/Graphics/OutdoorTerrain.h"
#include "Engine/Graphics/OutdoorTileProjection.h"
#include "Engine/Tables/TileTable.h"

#include "Library/Binary/BlobSerialization.h"

#include "Utility/Exception.h"
#include "Utility/Memory/MemSet.h"
#include "Utility/ScopedRollback.h"

UNIT_TEST(MM8Maps, OutdoorTileBanksAndExtendedFourthSelector) {
    EXPECT_EQ(mm8::outdoorTileTable(0), "dtile.bin");
    EXPECT_EQ(mm8::outdoorTileTable(1), "dtile2.bin");
    EXPECT_EQ(mm8::outdoorTileTable(2), "dtile3.bin");
    EXPECT_THROW(mm8::outdoorTileTable(-1), Exception);
    EXPECT_THROW(mm8::outdoorTileTable(3), Exception);
    constexpr std::array<int, 4> bases = {400, 800, 1200, 1600};
    constexpr auto cases = std::to_array<std::pair<int, int>>({
        {0, 0}, {89, 89}, {90, 400}, {125, 435}, {126, 800}, {161, 835}, {162, 1200}, {197, 1235},
        {198, 1600}, {233, 1635}, {234, 1636}, {255, 1657}});
    for (auto [local, expected] : cases)
        EXPECT_EQ(mm8::outdoorTileId(bases, local, 2000), expected) << local;
    EXPECT_EQ(outdoorGlobalTileId(bases, 255), 0); // Legacy titles retain their reserved-range rule.
    EXPECT_THROW(mm8::outdoorTileId(bases, 255, 1657), Exception);
    EXPECT_THROW(mm8::outdoorTileId({-1, 0, 0, 0}, 90, 2000), Exception);
    EXPECT_THROW(mm8::outdoorTileId(bases, -1, 2000), Exception);
    EXPECT_THROW(mm8::outdoorTileId(bases, 256, 2000), Exception);
}

UNIT_TEST(MM8Maps, OwnedTerrainUsesAuthoredTilesFromEachMapsBank) {
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    std::array<TileTable, 3> banks;
    std::array<bool, 3> used{};
    for (int i = 0; i < banks.size(); ++i)
        deserialize(data->textData(mm8::outdoorTileTable(i)), &banks[i], GameTitle::MM8);
    for (const std::string &name : data->mapNames(".odm")) {
        SCOPED_TRACE(name);
        auto location = std::make_unique<OutdoorLocation_MM8>();
        deserialize(data->gamesData(name), location.get());
        const int bank = static_cast<unsigned char>(location->description.back());
        ASSERT_LT(bank, banks.size());
        used[bank] = true;
        ScopedRollback currentTiles(&pTileTable, &banks[bank]);
        auto terrain = std::make_unique<OutdoorTerrain>();
        ASSERT_NO_THROW(reconstruct(*location, terrain.get(), GameTitle::MM8));
        std::array<int, 4> bases;
        for (int i = 0; i < bases.size(); ++i)
            bases[i] = location->tileTypes[i].tileId;
        for (int month : {0, 6}) {
            terrain->changeSeason(month, GameTitle::MM8);
            for (int y = 0; y < 127; ++y) {
                for (int x = 0; x < 127; ++x) {
                    const int expected = mm8::outdoorTileId(bases, location->tileMap[y * 128 + x], banks[bank].tileCount());
                    ASSERT_EQ(terrain->tileIdByGrid({x, y}), expected);
                }
            }
        }
    }
    EXPECT_TRUE(used[0] && used[1] && used[2]);
}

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
    ActorExtraBuffs_MM8 extraBuffs;
    reconstruct(actor, &converted, &extraBuffs);
    EXPECT_EQ(converted.npcId, 17);
    EXPECT_EQ(converted.monsterInfo.id, 42);
    EXPECT_EQ(converted.sectorId, 9);
    EXPECT_EQ(converted.buffs[7].power, 3); // MM8's slot 21 is halved armor, MM7's slot 8.
    EXPECT_EQ(converted.group, 31);
    EXPECT_EQ(converted.uniqueNameIndex, 5);

    actor.buffs[25].expireTime = 100;
    EXPECT_THROW(reconstruct(actor, &converted, &extraBuffs), Exception);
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
        for (const Actor_MM7 &actor : delta.actors) {
            EXPECT_EQ(actor.pos, actor.initialPosition);
            EXPECT_GE(actor.npcId, 0);
            EXPECT_LE(actor.npcId, 550);
        }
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
        for (const Actor_MM7 &actor : delta.actors) {
            EXPECT_EQ(actor.pos, actor.initialPosition);
            EXPECT_GE(actor.npcId, 0);
            EXPECT_LE(actor.npcId, 550);
        }
        actorCount += delta.actors.size();
    }
    EXPECT_GT(actorCount, 0);
}

UNIT_TEST(MM8Maps, OwnedTownHallCommandsHaveNoDirectBaseMapBindingsOrLocalRetargets) {
    auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    const auto rules = mm8::decodeBountyRules(mm8::Executable(data->read("mm8-rel.exe")));
    const auto townHall = [&](HouseId house) {
        const int id = std::to_underlying(house);
        return id >= rules.firstTownHall && id < rules.firstTownHall + 5;
    };
    struct References {
        std::unordered_set<int> halls;
        std::unordered_set<int> otherHouses;
    };
    std::unordered_map<std::string, References> references;
    int hallCommands = 0, globalHallCommands = 0, hallMoves = 0, localRetargets = 0, automaticHallEntries = 0;
    for (const auto &name : data->textNames(".evt")) {
        const auto program = EvtProgram::load(data->textData(name), GameTitle::MM8);
        auto &refs = references[name.substr(0, name.size() - 4)];
        for (const auto trigger : program.enumerateTriggersInSourceOrder({EVENT_SpeakInHouse})) {
            if (townHall(program.instruction(trigger.eventId, trigger.eventStep).data.house_id)) {
                refs.halls.insert(trigger.eventId);
                ++hallCommands;
                globalHallCommands += name == "global.evt";
            } else {
                refs.otherHouses.insert(trigger.eventId);
            }
        }
        for (const auto trigger : program.enumerateTriggersInSourceOrder({EVENT_MoveNPC}))
            hallMoves += townHall(program.instruction(trigger.eventId, trigger.eventStep).data.npc_move_descr.location_id);
        for (const auto trigger : program.enumerateTriggersInSourceOrder({EVENT_ChangeEvent}))
            localRetargets += refs.halls.contains(program.instruction(trigger.eventId, trigger.eventStep).data.event_id);
        for (const int event : refs.halls) {
            for (const auto &instruction : program.function(event)) {
                switch (instruction.opcode) {
                case EVENT_OnTimer:
                case EVENT_OnMapReload:
                case EVENT_OnLongTimer:
                case EVENT_OnMapLeave:
                case EVENT_OnDateTimer:
                    ++automaticHallEntries;
                    break;
                default:
                    break;
                }
            }
        }
    }
    int hallBindings = 0, otherBindings = 0;
    for (const std::string extension : {".odm", ".blv"}) {
        for (const auto &name : data->mapNames(extension)) {
            const auto found = references.find(name.substr(0, name.size() - 4));
            if (found == references.end())
                continue;
            const auto count = [&](int event) {
                hallBindings += found->second.halls.contains(event);
                otherBindings += found->second.otherHouses.contains(event);
            };
            if (extension == ".odm") {
                auto map = std::make_unique<OutdoorLocation_MM8>();
                decodeMM8OutdoorBase(data->gamesData(name), map.get());
                for (const auto &model : map->modelExtras)
                    for (const auto &face : model.faces)
                        count(face.eventId);
                for (const auto &decoration : map->decorations)
                    count(decoration.uEventID);
            } else {
                auto map = std::make_unique<IndoorLocation_MM8>();
                decodeMM8IndoorBase(data->gamesData(name), map.get());
                for (const auto &face : map->faces) {
                    ASSERT_LT(face.faceExtraId, map->faceExtras.size());
                    count(map->faceExtras[face.faceExtraId].uEventID);
                }
                for (const auto &decoration : map->decorations)
                    count(decoration.uEventID);
            }
        }
    }
    EXPECT_GT(hallCommands, 0); // A script command alone must not be mistaken for a supplied physical entrance.
    EXPECT_GT(otherBindings, 0); // Positive control for the same original script/geometry readers.
    EXPECT_EQ(globalHallCommands, 0); // NPC topic IDs resolve in the separate global bank.
    EXPECT_EQ(hallMoves, 0);
    EXPECT_EQ(localRetargets, 0);
    EXPECT_EQ(automaticHallEntries, 0);
    EXPECT_EQ(hallBindings, 0); // Includes non-clickable base faces as well as direct decoration bindings.
}
