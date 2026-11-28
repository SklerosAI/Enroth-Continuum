#include "Testing/Unit/UnitTest.h"
#include "Engine/MM6/MM6ArcomageSection.h"
#include "Engine/MM6/MM6CustomItemIds.h"

UNIT_TEST(MM6ArcomageSection, EveryVenueAndClaimRoundTrip) {
    EXPECT_FALSE(mm6::encodeArcomageSection({}, GameTitle::MM6));
    EXPECT_EQ(mm6::decodeArcomageSection({}, GameTitle::MM6), mm6::ArcomageProgress());
    std::uint32_t mask = 0;
    for (int house = 92; house <= 112; ++house) {
        EXPECT_TRUE(mm6::isArcomageTavern(house));
        mask |= 1u << (house - 92);
        EXPECT_EQ(mm6::isArcomageChampion(mask), house == 112);
        mm6::SaveContainer save;
        const mm6::ArcomageProgress state{mask, false};
        save.sections.push_back(*mm6::encodeArcomageSection(state, GameTitle::MM6));
        EXPECT_EQ(mm6::decodeArcomageSection(mm6::decodeSaveContainer(mm6::encodeSaveContainer(save)), GameTitle::MM6), state);
    }
    EXPECT_FALSE(mm6::isArcomageTavern(91));
    EXPECT_FALSE(mm6::isArcomageTavern(113));
    mm6::SaveContainer save;
    save.sections.push_back(*mm6::encodeArcomageSection({mask, true}, GameTitle::MM6));
    EXPECT_EQ(mm6::decodeArcomageSection(save, GameTitle::MM6), (mm6::ArcomageProgress{mask, true}));
}

UNIT_TEST(MM6ArcomageSection, RefusesCorruptionAndWrongTitle) {
    const auto valid = *mm6::encodeArcomageSection({1, false}, GameTitle::MM6);
    auto refused = [&](auto change) {
        mm6::SaveContainer save;
        save.sections.push_back(valid);
        change(save.sections[0]);
        EXPECT_ANY_THROW(mm6::decodeArcomageSection(save, GameTitle::MM6));
    };
    refused([](auto &s) { s.required = true; });
    refused([](auto &s) { s.payload[0] = 2; });
    refused([](auto &s) { s.payload[4] = 0x80; });
    refused([](auto &s) { s.payload[5] = 2; });
    refused([](auto &s) { s.payload.pop_back(); });
    refused([](auto &s) { s.payload.push_back(0); });
    mm6::SaveContainer duplicate;
    duplicate.sections = {valid, valid};
    EXPECT_ANY_THROW(mm6::decodeArcomageSection(duplicate, GameTitle::MM6));
    EXPECT_ANY_THROW(mm6::encodeArcomageSection({1u << 21, false}, GameTitle::MM6));
    EXPECT_ANY_THROW(mm6::encodeArcomageSection({}, GameTitle::MM7));
    EXPECT_ANY_THROW(mm6::decodeArcomageSection({}, GameTitle::MM8));
}

UNIT_TEST(MM6ArcomageSection, OnlyExplicitForeignIdentityExtendsNativeItemRange) {
    EXPECT_TRUE(mm6::isNativeOrCustomItemId(299));
    EXPECT_TRUE(mm6::isNativeOrCustomItemId(399));
    EXPECT_TRUE(mm6::isNativeOrCustomItemId(580));
    EXPECT_TRUE(mm6::isNativeOrCustomItemId(581));
    EXPECT_FALSE(mm6::isNativeOrCustomItemId(0));
    EXPECT_FALSE(mm6::isNativeOrCustomItemId(582));
    EXPECT_FALSE(mm6::isNativeOrCustomItemId(799));
}
