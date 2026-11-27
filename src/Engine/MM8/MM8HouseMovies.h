#pragma once

#include <array>
#include <string>

#include "Engine/Data/HouseEnums.h"

namespace mm8 {

class Executable;

inline constexpr int kHouseMovieCount = 161;

/** MM8's executable-owned house presentation metadata, indexed by 2devents.txt's picture number. */
struct HouseMovie {
    std::string name;
    int background = 0;
    int portrait = 0;
    HouseType type = HOUSE_TYPE_INVALID;
    int soundSet = 0;
};

std::array<HouseMovie, kHouseMovieCount> decodeHouseMovies(const Executable &exe);
const HouseMovie &houseMovie(int index);

} // namespace mm8
