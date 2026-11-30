#include <array>
#include <memory>
#include <string_view>
#include <tuple>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/Snapshots/TableSerialization.h"
#include "Engine/Graphics/MM8OutdoorTiles.h"
#include "Engine/Tables/TileTable.h"

#include "Utility/Exception.h"

static mm8::TerrainLiquid liquidUnder(const TileTable &table, int tableIndex, std::string_view textureName) {
    for (int id = 0; id < static_cast<int>(table.tileCount()); ++id)
        if (table.tile(id).textureName == textureName)
            return mm8::terrainLiquid(tableIndex, table.tile(id).sourceTileset);
    throw Exception("No tile '{}' in MM8 tile table {}", textureName, tableIndex);
}

UNIT_TEST(MM8TerrainLiquid, LavaAndTarTilesAnimateTheirOwnLiquid) {
    // MM8 drew lava and tar as still textures and its lava and tar shores over water.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    constexpr auto cases = std::to_array<std::tuple<int, std::string_view, mm8::TerrainLiquid>>({
        {0, "wtrtyl", mm8::TERRAIN_LIQUID_WATER}, {0, "hwtrdrne", mm8::TERRAIN_LIQUID_WATER},
        {0, "lavtyl", mm8::TERRAIN_LIQUID_LAVA}, {0, "lvdrne", mm8::TERRAIN_LIQUID_LAVA},
        {1, "lavtyl", mm8::TERRAIN_LIQUID_LAVA}, {1, "lvne", mm8::TERRAIN_LIQUID_LAVA},
        {2, "wtrtyl", mm8::TERRAIN_LIQUID_WATER}, {2, "wane", mm8::TERRAIN_LIQUID_WATER},
        {2, "lavtyl", mm8::TERRAIN_LIQUID_LAVA}, {2, "lv2ne", mm8::TERRAIN_LIQUID_LAVA},
        {2, "tartyl", mm8::TERRAIN_LIQUID_TAR}, {2, "trne", mm8::TERRAIN_LIQUID_TAR}});
    for (int tableIndex = 0; tableIndex < 3; ++tableIndex) {
        TileTable table;
        deserialize(data->textData(mm8::outdoorTileTable(tableIndex)), &table, GameTitle::MM8);
        for (const auto &[index, name, liquid] : cases)
            if (index == tableIndex)
                EXPECT_EQ(liquidUnder(table, tableIndex, name), liquid) << tableIndex << " " << name;
    }
}
