#include "MM8Resistance.h"

#include <algorithm>
#include <array>
#include <bit>

#include "Engine/MM8/MM8Classes.h"
#include "Engine/Objects/Character.h"

#include "Utility/Exception.h"

namespace mm8 {

uint16_t resistanceWord(int16_t storage) { return std::bit_cast<uint16_t>(storage); }
int16_t resistanceStorage(uint16_t word) { return std::bit_cast<int16_t>(word); }

static constexpr std::array<ResistanceStorageBinding, 10> storageBindings = {{
    {0, VAR_FireResistance, VAR_FireResistanceBonus, &Character::sResFireBase, &Character::sResFireBonus},
    {1, VAR_AirResistance, VAR_AirResistanceBonus, &Character::sResAirBase, &Character::sResAirBonus},
    {2, VAR_WaterResistance, VAR_WaterResistanceBonus, &Character::sResWaterBase, &Character::sResWaterBonus},
    {3, VAR_EarthResistance, VAR_EarthResistanceBonus, &Character::sResEarthBase, &Character::sResEarthBonus},
    {5, VAR_MagicResistance, VAR_MagicResistanceBonus, &Character::sResMagicBase, &Character::sResMagicBonus},
    {6, VAR_SpiritResistance, VAR_SpiritResistanceBonus, &Character::sResSpiritBase, &Character::sResSpiritBonus},
    {7, VAR_MindResistance, VAR_MindResistanceBonus, &Character::sResMindBase, &Character::sResMindBonus},
    {8, VAR_BodyResistance, VAR_BodyResistanceBonus, &Character::sResBodyBase, &Character::sResBodyBonus},
    {9, VAR_LightResistance, VAR_LightResistanceBonus, &Character::sResLightBase, &Character::sResLightBonus},
    {10, VAR_DarkResistance, VAR_DarkResistanceBonus, &Character::sResDarkBase, &Character::sResDarkBonus},
}};

std::span<const ResistanceStorageBinding> resistanceStorageBindings() { return storageBindings; }

std::optional<ResistanceEventBinding> resistanceEventBinding(EvtVariable variable) {
    for (const auto &binding : storageBindings) {
        if (variable == binding.baseVariable)
            return ResistanceEventBinding{binding.base, false};
        if (variable == binding.bonusVariable)
            return ResistanceEventBinding{binding.bonus, true};
    }
    if (variable == VAR_PhysicalResistance || variable == VAR_PhysicalResistanceBonus)
        return ResistanceEventBinding{nullptr, variable == VAR_PhysicalResistanceBonus};
    return std::nullopt;
}

bool compareResistanceWord(uint16_t word, int32_t threshold) { return static_cast<int32_t>(word) >= threshold; }

uint16_t changeResistanceWord(uint16_t word, EvtOpcode opcode, int32_t operand) {
    const uint16_t lowWord = static_cast<uint16_t>(operand);
    switch (opcode) {
    case EVENT_Set:
        return static_cast<uint8_t>(operand);
    case EVENT_Add:
        return std::min<uint16_t>(static_cast<uint16_t>(static_cast<uint32_t>(word) + lowWord), 255);
    case EVENT_Subtract:
        return static_cast<uint16_t>(static_cast<uint32_t>(word) - lowWord);
    default:
        throw Exception("MM8 resistance mutation requires Set, Add or Subtract");
    }
}

ResistanceStatBinding resistanceStatBinding(Class classType, Attribute attribute) {
    const auto native = nativeClass(classType);
    if (!native)
        throw Exception("MM8 resistance getter requires a native MM8 class");
    const int family = *native / 2;
    const bool lich = classType == CLASS_MM8_LICH;
    const bool darkElf = family == 5;
    const bool troll = family == 3;
    const bool minotaur = family == 4;
    const bool vampire = family == 6;
    switch (attribute) {
    case ATTRIBUTE_RESIST_FIRE:
        return {&Character::sResFireBase, darkElf ? 5 : 0, false};
    case ATTRIBUTE_RESIST_AIR:
        return {&Character::sResAirBase, darkElf ? 5 : 0, false};
    case ATTRIBUTE_RESIST_WATER:
        return {&Character::sResWaterBase, darkElf ? 5 : 0, false};
    case ATTRIBUTE_RESIST_EARTH:
        return {&Character::sResEarthBase, (darkElf || troll) ? 5 : 0, false};
    case ATTRIBUTE_RESIST_SPIRIT:
        return {&Character::sResSpiritBase, family <= 2 || minotaur ? 5 : 0, false};
    case ATTRIBUTE_RESIST_MIND:
        return {&Character::sResMindBase, minotaur ? 5 : 0, lich || vampire};
    case ATTRIBUTE_RESIST_BODY:
        return {&Character::sResBodyBase, (minotaur || troll) ? 5 : 0, lich};
    default:
        throw Exception("Attribute has no native MM8 combat resistance getter");
    }
}

} // namespace mm8
