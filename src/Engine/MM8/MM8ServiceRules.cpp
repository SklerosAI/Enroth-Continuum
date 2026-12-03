#include "MM8ServiceRules.h"

#include <algorithm>
#include <cstdint>
#include <vector>

#include "Engine/MM8/MM8Executable.h"

#include "Utility/Exception.h"

namespace mm8 {

struct StockAddresses {
    std::uint32_t weaponShops = 0;
    std::uint32_t armorShops = 0;
    std::uint32_t magicShopLevels = 0;
    std::uint32_t alchemistLevels = 0;
};

static constexpr StockAddresses standardStockAddresses = {
    0x5027A4, 0x502830, 0x502948,
    0x50294E, // Six bytes into the magic shop levels, where MM8-Rel.exe reads standard alchemist levels.
};
static constexpr StockAddresses specialStockAddresses = {0x5029D8, 0x502A64, 0x502B7C, 0x502B98};
static constexpr std::uint32_t itemKindsSize = 10;
static constexpr std::uint32_t shopSlotCountsAddress = 0x5029D0;
static constexpr std::uint32_t guildJoinCostsAddress = 0x502CD0;
static constexpr std::uint32_t trainingMaxLevelsAddress = 0x502CFC;
static constexpr std::uint32_t guildSpellCountsAddress = 0x5031D8;

static constexpr int maxTreasureLevel = 6;
static constexpr int maxItemKind = 47;
static constexpr int maxShopSlots = 12;
static constexpr int spellsPerSchool = 11;

static int checked(const Executable &exe, std::uint32_t address, int value, int min, int max) {
    if (value < min || value > max)
        throw Exception("'{}' holds {} at 0x{:X}, outside {} to {}", exe.displayPath(), value, address, min, max);
    return value;
}

static ShopItemKinds decodeItemKinds(const Executable &exe, std::uint32_t address) {
    ShopItemKinds result;
    result.level = checked(exe, address, exe.i16(address), 0, maxTreasureLevel);
    for (int i = 0; i < 4; i++) {
        const std::uint32_t kindAddress = address + 2 + 2 * i;
        result.kinds[i] = checked(exe, kindAddress, exe.i16(kindAddress), 0, maxItemKind);
    }
    return result;
}

static ShopStockRules decodeStock(const Executable &exe, const StockAddresses &addresses) {
    ShopStockRules result;
    for (int house = kFirstWeaponShop; house <= kLastWeaponShop; house++)
        result.weaponShops[house] = decodeItemKinds(exe, addresses.weaponShops + (house - kFirstWeaponShop) * itemKindsSize);
    for (int house = kFirstArmorShop; house <= kLastArmorShop; house++)
        for (int row = 0; row < 2; row++)
            result.armorShops[house][row] = decodeItemKinds(exe, addresses.armorShops + ((house - kFirstArmorShop) * 2 + row) * itemKindsSize);
    for (int house = kFirstMagicShop; house <= kLastMagicShop; house++) {
        const std::uint32_t address = addresses.magicShopLevels + 2 * (house - kFirstMagicShop);
        result.magicShopLevels[house] = checked(exe, address, exe.i16(address), 0, maxTreasureLevel);
    }
    for (int house = kFirstAlchemist; house <= kLastAlchemist; house++) {
        const std::uint32_t address = addresses.alchemistLevels + 2 * (house - kFirstAlchemist);
        result.alchemistLevels[house] = checked(exe, address, exe.i16(address), 0, maxTreasureLevel);
    }
    return result;
}

ServiceRules decodeServiceRules(const Executable &exe) {
    ServiceRules result;
    result.standardStock = decodeStock(exe, standardStockAddresses);
    result.specialStock = decodeStock(exe, specialStockAddresses);
    for (int type = 1; type <= 4; type++)
        result.shopSlotCounts[type] = checked(exe, shopSlotCountsAddress + type, exe.u8(shopSlotCountsAddress + type), 0, maxShopSlots);
    for (int topic = kFirstGuildJoinTopic; topic <= kLastGuildJoinTopic; topic++) {
        const std::uint32_t address = guildJoinCostsAddress + 4 * (topic - kFirstGuildJoinTopic);
        const int cost = exe.i32(address);
        if (cost < 0)
            throw Exception("'{}' holds a negative guild membership cost at 0x{:X}", exe.displayPath(), address);
        result.guildJoinCosts[topic] = cost;
    }
    for (int house = kFirstTrainingHall; house <= kLastTrainingHall; house++)
        result.trainingMaxLevels[house] = static_cast<std::uint16_t>(exe.i16(trainingMaxLevelsAddress + 2 * (house - kFirstTrainingHall))); // MM8-Rel.exe reads it unsigned.
    for (int house = kFirstGuild; house <= kLastGuild; house++) {
        const std::uint32_t address = guildSpellCountsAddress + 2 * (house - kFirstGuild);
        result.guildSpellCounts[house] = checked(exe, address, exe.i16(address), 0, spellsPerSchool);
    }
    return result;
}

const ServiceRules &serviceRules() {
    static const ServiceRules rules = decodeServiceRules(executable());
    return rules;
}

int restMinutesUntilDawn(int hour, int minute) {
    const int hoursUntilDawn = hour < 5 ? 5 - hour : 29 - hour; // MM8-Rel.exe 0x4948F7.
    return hoursUntilDawn * 60 - minute;
}

int tavernRoomRestMinutes(int hour, int minute) {
    return restMinutesUntilDawn(hour, minute) + 60; // The room handler adds an hour; ordinary waiting does not.
}

static constexpr int maxTaughtSkills = 5;

static void addTaughtSkill(std::vector<int> *skills, int skill) {
    if (skill >= 0 && skills->size() < maxTaughtSkills && !std::ranges::contains(*skills, skill))
        skills->push_back(skill);
}

static int weaponSkill(int kind) {
    if (kind >= 23 && kind <= 28)
        return kind - 22; // Sword to Mace.
    return kind == 30 ? 0 : -1; // Staff. Clubs teach nothing.
}

static int armorSkill(int kind) {
    if (kind >= 31 && kind <= 33)
        return kind - 22; // Leather to Plate.
    return kind == 34 ? 8 : -1; // Shield.
}

std::vector<int> taughtSkills(const ServiceRules &rules, int type, int house) {
    std::vector<int> result;
    switch (type) {
    case 1:
        for (const ShopStockRules *stock : {&rules.standardStock, &rules.specialStock})
            for (int kind : stock->weaponShops.at(house).kinds)
                addTaughtSkill(&result, weaponSkill(kind));
        return result;
    case 2:
        for (const ShopStockRules *stock : {&rules.standardStock, &rules.specialStock})
            for (const ShopItemKinds &row : stock->armorShops.at(house))
                for (int kind : row.kinds)
                    addTaughtSkill(&result, armorSkill(kind));
        return result;
    case 3: return {24, 26}; // Identify Item, Repair.
    case 4: return {37, 34}; // Alchemy, Identify Monster.
    case 12: return {19, 28}; // Light, Meditation.
    case 13: return {20, 28}; // Dark, Meditation.
    case 14: return {12, 13, 15, 14, 38}; // Fire, Air, Earth, Water, Learning.
    case 15: return {18, 17, 16, 28}; // Body, Mind, Spirit, Meditation.
    case 21: return {36, 31, 29}; // Stealing, Disarm Traps, Perception.
    case 23: return {30, 25}; // Regeneration, Merchant.
    case 30: return {35, 27}; // Armsmaster, Bodybuilding.
    default: return result;
    }
}

} // namespace mm8
