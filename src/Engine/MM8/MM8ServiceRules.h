#pragma once

#include <array>
#include <vector>

#include "Utility/IndexedArray.h"

namespace mm8 {

class Executable;

inline constexpr int kFirstWeaponShop = 1;
inline constexpr int kLastWeaponShop = 14;
inline constexpr int kFirstArmorShop = 15;
inline constexpr int kLastArmorShop = 28;
inline constexpr int kFirstMagicShop = 29;
inline constexpr int kLastMagicShop = 41;
inline constexpr int kFirstAlchemist = 42;
inline constexpr int kLastAlchemist = 53;
inline constexpr int kFirstTrainingHall = 89;
inline constexpr int kLastTrainingHall = 101;
inline constexpr int kFirstGuild = 139;
inline constexpr int kLastGuild = 172;
inline constexpr int kFirstGuildJoinTopic = 400;
inline constexpr int kLastGuildJoinTopic = 410;

/**
 * What a group of shop slots is stocked with. Each slot rolls one of `kinds` at random and asks MM8's item generator
 * for an item of that kind at treasure level `level`.
 *
 * A kind is MM8's own number. 0 is any item. 23 to 28 and 30 to 33 pick items by MM8 skill number, Sword, Dagger,
 * Axe, Spear, Bow, Mace, then Staff, Leather, Chain, Plate. 22 picks items by skill byte 40, past MM8's 39 skills. The
 * other kinds pick items by equip type.
 */
struct ShopItemKinds {
    int level = 0; // The generator indexes an item's six level chances with `level - 1`.
    std::array<int, 4> kinds = {};

    bool operator==(const ShopItemKinds &) const = default;
};

/**
 * One of the two stocks a shop keeps, standard or special. Indexed by MM8 house id, the row number of `2dEvents.txt`.
 */
struct ShopStockRules {
    IndexedArray<ShopItemKinds, kFirstWeaponShop, kLastWeaponShop> weaponShops;
    IndexedArray<std::array<ShopItemKinds, 2>, kFirstArmorShop, kLastArmorShop> armorShops; // Slots 0 to 3 roll the first, the rest the second.
    IndexedArray<int, kFirstMagicShop, kLastMagicShop> magicShopLevels;
    IndexedArray<int, kFirstAlchemist, kLastAlchemist> alchemistLevels; // Slots 0 to 5 hold fixed items instead.
};

/**
 * MM8's shop, guild and training tables from `MM8-Rel.exe`. Houses are MM8 house ids, the row numbers of
 * `2dEvents.txt`, which number shops, training halls and guilds in the same ranges as MM7.
 */
struct ServiceRules {
    ShopStockRules standardStock;
    ShopStockRules specialStock;
    IndexedArray<int, 1, 4> shopSlotCounts; // By MM8 house type: weapon, armor, magic, alchemist.
    IndexedArray<int, kFirstGuildJoinTopic, kLastGuildJoinTopic> guildJoinCosts; // Gold, by topic. MM8-Rel.exe sends topics 300 to 416 to mastery teachers first, so nothing charges it.
    IndexedArray<int, kFirstTrainingHall, kLastTrainingHall> trainingMaxLevels; // A character below this level can train.
    IndexedArray<int, kFirstGuild, kLastGuild> guildSpellCounts; // A guild sells books of the first this many spells of each school.
};

/**
 * @param exe                           `MM8-Rel.exe`.
 * @return                              The shop, guild and training tables.
 * @throws Exception                    When a treasure level, item kind, slot count, cost or spell count is out of
 *                                      range.
 */
ServiceRules decodeServiceRules(const Executable &exe);

/** Original MM8 rules, decoded from the validated executable on first use. */
const ServiceRules &serviceRules();

/**
 * @param hour                          Current hour, in [0, 23].
 * @param minute                        Current minute, in [0, 59].
 * @return                              Native paid-rest minutes, with the original 5 am boundary and no venue shift.
 */
int tavernRoomRestMinutes(int hour, int minute);

/**
 * @param hour                          Current hour, in [0, 23].
 * @param minute                        Current minute, in [0, 59].
 * @return                              Native wait-to-dawn minutes, choosing the next dawn from 5 am onward.
 */
int restMinutesUntilDawn(int hour, int minute);

/**
 * @offset 0x4B43CE
 *
 * @param rules                         Shop tables, a weapon or armor shop teaches the skills of the items it stocks.
 * @param type                          MM8 house type, which numbers services as the engine's `HouseType` does.
 * @param house                         MM8 house id.
 * @return                              MM8 skill numbers the house's Learn Skills menu offers, in MM8-Rel.exe's order.
 */
std::vector<int> taughtSkills(const ServiceRules &rules, int type, int house);

} // namespace mm8
