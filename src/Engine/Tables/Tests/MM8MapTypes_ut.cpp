#include <memory>
#include <string>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/GameTitle.h"
#include "Engine/MapEnumFunctions.h"
#include "Engine/Tables/MapTable.h"

#include "Utility/String/Ascii.h"

UNIT_TEST(MM8MapTypes, FileExtensionDecidesEveryMap) {
    // MM8 map ids were judged by MM7's ranges, so out07 and out08 loaded as indoor maps and ElemE as an outdoor one.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    MapTable maps;
    ASSERT_NO_THROW(maps.Initialize(data->textData("mapstats.txt"), GameTitle::MM8));
    int outdoor = 0;
    int indoor = 0;
    for (MapId map : maps.pInfos.indices()) {
        const std::string fileName = ascii::toLower(maps.pInfos[map].fileName);
        EXPECT_EQ(isMapOutdoor(GameTitle::MM8, map), fileName.ends_with(".odm")) << fileName;
        EXPECT_EQ(isMapIndoor(GameTitle::MM8, map), fileName.ends_with(".blv")) << fileName;
        outdoor += fileName.ends_with(".odm");
        indoor += fileName.ends_with(".blv");
    }
    EXPECT_EQ(outdoor, 14);
    EXPECT_EQ(indoor, 47);
    EXPECT_TRUE(isMapOutdoor(GameTitle::MM8, maps.GetMapInfo("out07.odm")));
    EXPECT_TRUE(isMapOutdoor(GameTitle::MM8, maps.GetMapInfo("out08.odm")));
    EXPECT_TRUE(isMapIndoor(GameTitle::MM8, maps.GetMapInfo("eleme.blv")));
}
