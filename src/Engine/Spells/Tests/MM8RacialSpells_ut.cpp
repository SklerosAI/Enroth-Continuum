#include "Testing/Unit/UnitTest.h"

#include "Engine/Spells/MM8RacialSpells.h"

UNIT_TEST(MM8RacialSpells, DurationsScaleByFloat) {
    // MM8 turns spell seconds into ticks with the float 1/30, so a Grandmaster Vampire Charm runs 6 ticks past 336 days.
    EXPECT_EQ(mm8::spellDuration(300), Duration::fromSeconds(300));
    EXPECT_EQ(mm8::spellDuration(7200 * 60), Duration::fromSeconds(7200 * 60));
    EXPECT_EQ(mm8::spellDuration(29030400), Duration::fromYears(1) + Duration::fromTicks(6));
}
