#include "Testing/Unit/UnitTest.h"

#include "Engine/MM6/MM6LastTownSection.h"

UNIT_TEST(MM6LastTownSection, RoundTripsOptionalTown) {
    // Town Portal's last town survives a save while older saves keep their empty last-town state.
    EXPECT_EQ(mm6::encodeLastTownSection({}, GameTitle::MM6), std::nullopt);
    EXPECT_EQ(mm6::decodeLastTownSection({}, GameTitle::MM6), "");
    mm6::SaveContainer container;
    container.sections.push_back(*mm6::encodeLastTownSection("oute2.odm", GameTitle::MM6));
    EXPECT_FALSE(container.sections[0].required);
    EXPECT_EQ(mm6::decodeLastTownSection(mm6::decodeSaveContainer(mm6::encodeSaveContainer(container)), GameTitle::MM6), "oute2.odm");
}

UNIT_TEST(MM6LastTownSection, RefusesMalformedOrWrongTitle) {
    // A damaged town record refuses the save before its live party changes.
    const mm6::SaveSection valid = *mm6::encodeLastTownSection("oute2.odm", GameTitle::MM6);
    auto refused = [&](auto change) {
        mm6::SaveContainer container;
        container.sections.push_back(valid);
        change(&container.sections[0]);
        EXPECT_ANY_THROW((void) mm6::decodeLastTownSection(container, GameTitle::MM6));
    };
    refused([](mm6::SaveSection *section) { section->required = true; });
    refused([](mm6::SaveSection *section) { section->payload[0] = 2; });
    refused([](mm6::SaveSection *section) { section->payload.pop_back(); });
    refused([](mm6::SaveSection *section) { section->payload.push_back(0); });
    refused([](mm6::SaveSection *section) { section->payload[1] = 0; });
    refused([](mm6::SaveSection *section) { section->payload[2] = 'O'; });
    refused([](mm6::SaveSection *section) { section->payload[3] = '/'; });
    mm6::SaveContainer duplicate;
    duplicate.sections = {valid, valid};
    EXPECT_ANY_THROW((void) mm6::decodeLastTownSection(duplicate, GameTitle::MM6));
    EXPECT_ANY_THROW((void) mm6::encodeLastTownSection("oute2.odm", GameTitle::MM7));
    EXPECT_ANY_THROW((void) mm6::decodeLastTownSection({}, GameTitle::MM7));
    EXPECT_ANY_THROW((void) mm6::encodeLastTownSection("d02.blv", GameTitle::MM6));
}
