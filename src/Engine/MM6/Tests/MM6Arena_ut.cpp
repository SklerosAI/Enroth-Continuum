#include "Testing/Unit/UnitTest.h"

#include "Engine/MM6/MM6Arena.h"

UNIT_TEST(MM6Arena, OldSaveAndEveryByteCounterRoundTrip) {
    EXPECT_FALSE(mm6::encodeArenaSection({}, GameTitle::MM6));
    EXPECT_EQ(mm6::decodeArenaSection({}, GameTitle::MM6), mm6::ArenaWins());
    for (int rank = 0; rank < 4; ++rank) {
        for (int wins = 1; wins <= 255; ++wins) {
            mm6::ArenaWins state{};
            state[rank] = wins;
            mm6::SaveContainer save;
            save.sections.push_back(*mm6::encodeArenaSection(state, GameTitle::MM6));
            EXPECT_EQ(mm6::decodeArenaSection(mm6::decodeSaveContainer(mm6::encodeSaveContainer(save)), GameTitle::MM6), state);
        }
    }
}

UNIT_TEST(MM6Arena, RefusesMalformedOwnersAndWrongTitle) {
    const auto valid = *mm6::encodeArenaSection({1, 2, 3, 4}, GameTitle::MM6);
    auto refused = [&](auto change) {
        mm6::SaveContainer save;
        save.sections.push_back(valid);
        change(save.sections[0]);
        EXPECT_ANY_THROW(mm6::decodeArenaSection(save, GameTitle::MM6));
    };
    refused([](auto &section) { section.required = true; });
    refused([](auto &section) { section.payload[0] = 2; });
    refused([](auto &section) { section.payload.pop_back(); });
    refused([](auto &section) { section.payload.push_back(0); });
    mm6::SaveContainer duplicate;
    duplicate.sections = {valid, valid};
    EXPECT_ANY_THROW(mm6::decodeArenaSection(duplicate, GameTitle::MM6));
    EXPECT_ANY_THROW(mm6::encodeArenaSection({}, GameTitle::MM7));
    EXPECT_ANY_THROW(mm6::decodeArenaSection({}, GameTitle::MM8));
}

UNIT_TEST(MM6Arena, LordUsesFullPartyLevelMinimum) {
    EXPECT_EQ(mm6::arenaMinimumLevel(ARENA_LEVEL_PAGE, 21), 10);
    EXPECT_EQ(mm6::arenaMinimumLevel(ARENA_LEVEL_SQUIRE, 21), 10);
    EXPECT_EQ(mm6::arenaMinimumLevel(ARENA_LEVEL_KNIGHT, 21), 10);
    EXPECT_EQ(mm6::arenaMinimumLevel(ARENA_LEVEL_LORD, 21), 21);
}
