#include "MM8ServiceRules.h"

#include <cstdint>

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

} // namespace mm8
