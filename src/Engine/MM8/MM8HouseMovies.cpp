#include "MM8HouseMovies.h"

#include <cstdint>
#include <string>

#include "Engine/MM8/MM8Executable.h"

#include "Utility/Exception.h"

namespace mm8 {

static constexpr std::uint32_t houseMoviesAddress = 0x4F86A0;

static HouseType houseType(int native) {
    // These are the types present in MM8's native movie table. In particular 14 is a spell shop, not MM7's guild.
    switch (native) {
    case 1: return HOUSE_TYPE_WEAPON_SHOP;
    case 2: return HOUSE_TYPE_ARMOR_SHOP;
    case 3: return HOUSE_TYPE_MAGIC_SHOP;
    case 4: return HOUSE_TYPE_ALCHEMY_SHOP;
    case 12: return HOUSE_TYPE_LIGHT_GUILD;
    case 13: return HOUSE_TYPE_DARK_GUILD;
    case 14: return HOUSE_TYPE_SPELL_SHOP;
    case 15: return HOUSE_TYPE_SELF_GUILD;
    case 20: return HOUSE_TYPE_THRONE_ROOM;
    case 21: return HOUSE_TYPE_TAVERN;
    case 22: return HOUSE_TYPE_BANK;
    case 23: return HOUSE_TYPE_TEMPLE;
    case 25: return HOUSE_TYPE_DUNGEON;
    case 27: return HOUSE_TYPE_STABLE;
    case 28: return HOUSE_TYPE_BOAT;
    case 29: return HOUSE_TYPE_HOUSE;
    case 30: return HOUSE_TYPE_TRAINING_GROUND;
    case 35: return HOUSE_TYPE_ADVENTURERS_INN;
    default: throw Exception("Unsupported MM8 house movie type {}", native);
    }
}

std::array<HouseMovie, kHouseMovieCount> decodeHouseMovies(const Executable &exe) {
    std::array<HouseMovie, kHouseMovieCount> result;
    for (int i = 0; i < kHouseMovieCount; ++i) {
        const std::uint32_t address = houseMoviesAddress + i * 16;
        const auto name = exe.string(exe.u32(address));
        if (!name)
            throw Exception("MM8 house movie {} has an invalid filename pointer", i);
        HouseMovie &movie = result[i];
        movie.name = *name;
        movie.background = exe.u8(address + 4);
        movie.portrait = exe.i32(address + 8);
        movie.type = houseType(exe.u8(address + 12));
        movie.soundSet = exe.u8(address + 13);
        if (movie.portrait < 0)
            throw Exception("MM8 house movie {} has a negative portrait number", i);
    }
    return result;
}

const HouseMovie &houseMovie(int index) {
    static const auto movies = decodeHouseMovies(executable());
    return movies.at(index);
}

} // namespace mm8
