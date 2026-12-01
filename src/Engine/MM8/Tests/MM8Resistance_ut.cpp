#include <array>
#include <cstdint>
#include <limits>

#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8Resistance.h"
#include "Engine/Objects/Character.h"

#include "Utility/Exception.h"

UNIT_TEST(MM8Resistance, EveryWordBitPatternSurvivesExistingSignedStorage) {
    for (uint32_t word = 0; word <= 65535; ++word)
        EXPECT_EQ(mm8::resistanceWord(mm8::resistanceStorage(word)), word);
}

UNIT_TEST(MM8Resistance, NativeEventArithmeticWrapsBeforeUnsignedCapAndUsesOnlyOperandLowBits) {
    const std::array<uint16_t, 9> words = {0, 1, 254, 255, 256, 32767, 32768, 65000, 65535};
    const std::array<int32_t, 13> operands = {0, 1, -1, 255, -255, 256, -256, 65535, -65535,
        65536, -65536, INT32_MIN, INT32_MAX};
    for (uint16_t word : words) {
        for (int32_t operand : operands) {
            const uint64_t sum = static_cast<uint64_t>(static_cast<int64_t>(word) + operand);
            const uint64_t difference = static_cast<uint64_t>(static_cast<int64_t>(word) - operand);
            const uint16_t wrappedSum = sum & 65535;
            EXPECT_EQ(mm8::changeResistanceWord(word, EVENT_Set, operand), static_cast<uint32_t>(operand) & 255);
            EXPECT_EQ(mm8::changeResistanceWord(word, EVENT_Add, operand), wrappedSum > 255 ? 255 : wrappedSum);
            EXPECT_EQ(mm8::changeResistanceWord(word, EVENT_Subtract, operand), difference & 65535);
            EXPECT_EQ(mm8::compareResistanceWord(word, operand), static_cast<int32_t>(word) >= operand);
        }
    }
    EXPECT_EQ(mm8::changeResistanceWord(65535, EVENT_Add, 1), 0);
    EXPECT_EQ(mm8::changeResistanceWord(0, EVENT_Add, -1), 255);
    EXPECT_EQ(mm8::changeResistanceWord(0, EVENT_Subtract, 1), 65535);
    EXPECT_THROW(mm8::changeResistanceWord(0, EVENT_Compare, 0), Exception);
}

UNIT_TEST(MM8Resistance, ExplicitAllTwentyEventBindingsKeepPhysicalUnusedAndOtherVariablesUnbound) {
    Character character;
    int value = 11;
    for (const auto &pair : mm8::resistanceStorageBindings()) {
        character.*pair.base = value++;
        character.*pair.bonus = value++;
        const auto base = mm8::resistanceEventBinding(pair.baseVariable);
        const auto bonus = mm8::resistanceEventBinding(pair.bonusVariable);
        ASSERT_TRUE(base);
        ASSERT_TRUE(bonus);
        EXPECT_EQ(base->storage, pair.base);
        EXPECT_FALSE(base->bonus);
        EXPECT_EQ(bonus->storage, pair.bonus);
        EXPECT_TRUE(bonus->bonus);
        EXPECT_NE(pair.nativeIndex, 4);
    }
    for (EvtVariable variable : {VAR_PhysicalResistance, VAR_PhysicalResistanceBonus}) {
        const auto binding = mm8::resistanceEventBinding(variable);
        ASSERT_TRUE(binding);
        EXPECT_EQ(binding->storage, nullptr);
    }
    EXPECT_FALSE(mm8::resistanceEventBinding(VAR_CurrentHP));
    EXPECT_FALSE(mm8::resistanceEventBinding(VAR_BaseMight));
}

UNIT_TEST(MM8Resistance, SevenCombatAttributesUseNativeClassAdjustmentsAndDistinctSpiritBodyStorage) {
    const std::array<Attribute, 7> attributes = {ATTRIBUTE_RESIST_FIRE, ATTRIBUTE_RESIST_AIR, ATTRIBUTE_RESIST_WATER,
        ATTRIBUTE_RESIST_EARTH, ATTRIBUTE_RESIST_SPIRIT, ATTRIBUTE_RESIST_MIND, ATTRIBUTE_RESIST_BODY};
    const std::array<int16_t Character::*, 7> fields = {&Character::sResFireBase, &Character::sResAirBase,
        &Character::sResWaterBase, &Character::sResEarthBase, &Character::sResSpiritBase, &Character::sResMindBase, &Character::sResBodyBase};
    // Independent primary class-ID masks: additive5 and early65000 getter result respectively.
    const std::array<uint16_t, 7> bonusClasses = {0x0C00, 0x0C00, 0x0C00, 0x0CC0, 0x033F, 0x0300, 0x03C0};
    const std::array<uint16_t, 7> immuneClasses = {0, 0, 0, 0, 0, 0x3002, 0x0002};
    for (int nativeClass = 0; nativeClass < 16; ++nativeClass) {
        for (size_t i = 0; i < attributes.size(); ++i) {
            const auto binding = mm8::resistanceStatBinding(*mm8::engineClass(nativeClass), attributes[i]);
            EXPECT_EQ(binding.base, fields[i]);
            EXPECT_EQ(binding.classBonus, bonusClasses[i] & (1 << nativeClass) ? 5 : 0);
            EXPECT_EQ(binding.immune, (immuneClasses[i] & (1 << nativeClass)) != 0);
        }
    }
    EXPECT_THROW(mm8::resistanceStatBinding(CLASS_KNIGHT, ATTRIBUTE_RESIST_FIRE), Exception);
    EXPECT_THROW(mm8::resistanceStatBinding(CLASS_MM8_KNIGHT, ATTRIBUTE_HEALTH), Exception);
}
