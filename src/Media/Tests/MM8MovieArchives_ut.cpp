#include <array>
#include <string>
#include <string_view>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8HouseMovies.h"
#include "Engine/Tables/HouseTable.h"

#include "Media/GameMovieArchives.h"
#include "Media/MM6MovieLookup.h"

#include "Library/Vid/VidReader.h"

#include "Utility/Exception.h"
#include "Utility/ScopedRollback.h"

UNIT_TEST(MM8MovieArchives, NativePathsKeepTitleBoundaries) {
    EXPECT_EQ(gameMovieArchivePaths(GameTitle::MM6), (std::array<std::string_view, 2>{"anims/anims1.vid", "anims/anims2.vid"}));
    EXPECT_EQ(gameMovieArchivePaths(GameTitle::MM7), (std::array<std::string_view, 2>{"anims/might7.vid", "anims/magic7.vid"}));
    EXPECT_EQ(gameMovieArchivePaths(GameTitle::MM8), (std::array<std::string_view, 2>{"anims/mightdod.vid", "anims/magicdod.vid"}));
    EXPECT_THROW(gameMovieArchivePaths(static_cast<GameTitle>(99)), Exception);
}

UNIT_TEST(MM8MovieArchives, OwnedMoviesResolveThroughNativeArchives) {
    const auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    const auto paths = gameMovieArchivePaths(GameTitle::MM8);
    VidReader first(data->read(paths[0]));
    VidReader second(data->read(paths[1]));
    const auto movies = mm8::decodeHouseMovies(mm8::Executable(data->read("mm8-rel.exe")));
    ScopedRollback restoreHouses(&houseTable, decltype(houseTable)());
    initializeHouses(data->textData("2devents.txt"), GameTitle::MM8);
    int referencedHouses = 0;
    for (const auto &house : houseTable) {
        if (house.name.empty())
            continue;
        const mm8::HouseMovie &movie = movies.at(house.uAnimationID);
        // Unused metadata and dungeon pseudo-houses can name no shipped movie. Ordinary referenced houses resolve.
        if (movie.type == HOUSE_TYPE_DUNGEON)
            continue;
        SCOPED_TRACE(movie.name);
        EXPECT_FALSE(lookupMovieBlob(GameTitle::MM8, first, second, movie.name).empty());
        ++referencedHouses;
    }
    EXPECT_GT(referencedHouses, 0);
    for (const VidReader *archive : {&first, &second}) {
        ASSERT_FALSE(archive->ls().empty());
        for (const std::string &name : archive->ls()) {
            SCOPED_TRACE(name);
            ASSERT_TRUE(name.ends_with(".smk") || name.ends_with(".bik"));
            const Blob movie = lookupMovieBlob(GameTitle::MM8, first, second, name.substr(0, name.size() - 4));
            ASSERT_FALSE(movie.empty());
            EXPECT_TRUE(movie.str().starts_with("SMK") || movie.str().starts_with("BIK"));
        }
    }
}
