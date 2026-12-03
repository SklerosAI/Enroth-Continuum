#include <cstdint>
#include <cstring>
#include <string>

#include "Testing/Unit/SyntheticPe.h"
#include "Testing/Unit/UnitTest.h"
#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8TransitionRules.h"
#include "Utility/Exception.h"

static constexpr std::uint32_t sectionAddress = 0x442500;

struct TransitionImage {
    std::string data = std::string(0x4F9200 - sectionAddress, '\0');

    TransitionImage() {
        for (int i = 0; i < mm8::kSpecialTransitionCount; ++i) {
            const std::uint32_t address = 0x4F8800 + i * 32;
            put(0x4F90DC + 4 * i, address);
            const auto name = fmt::format("test{}.blv", i);
            std::memcpy(at(address), name.c_str(), name.size() + 1);
        }
        *at(0x442611) = '\x66';
        *at(0x442612) = '\x81';
        *at(0x442613) = '\x38';
        put<std::int16_t>(0x442614, 159);
    }

    char *at(std::uint32_t address) { return data.data() + address - sectionAddress; }

    template<class T> void put(std::uint32_t address, T value) { std::memcpy(at(address), &value, sizeof(value)); }

    mm8::TransitionRules decode() const {
        return mm8::decodeTransitionRules(mm8::Executable(makeSyntheticPe(0x38A317B0, 0xC1D000, sectionAddress,
            Blob::fromString(data), data.size()).withDisplayPath("test/MM8-Rel.exe")));
    }
};

UNIT_TEST(MM8TransitionRules, DecodesAllRowsAndPreservesPlaceholderIndex) {
    TransitionImage image;
    std::memcpy(image.at(0x4F8800 + 6 * 32), "NONE", 5);
    const auto rules = image.decode();
    EXPECT_EQ(rules.stillAnimation, 159);
    EXPECT_EQ(specialTransitionString(rules, "TEST0.BLV"), 1);
    EXPECT_EQ(specialTransitionString(rules, "test5.blv"), 6);
    EXPECT_EQ(specialTransitionString(rules, "none"), 7);
    EXPECT_EQ(specialTransitionString(rules, "test7.blv"), 8);
    EXPECT_EQ(specialTransitionString(rules, "test13.blv"), 14);
    EXPECT_EQ(specialTransitionString(rules, "d37.blv"), 0);
}

UNIT_TEST(MM8TransitionRules, RefusesMissingNamesOrChangedAnimationDispatch) {
    TransitionImage image;
    image.put<std::uint32_t>(0x4F90DC, 0);
    EXPECT_THROW((void)image.decode(), Exception);
    image.put<std::uint32_t>(0x4F90DC, 0x4F8800);
    *image.at(0x442613) = 0;
    EXPECT_THROW((void)image.decode(), Exception);
}
