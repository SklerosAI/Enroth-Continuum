#include "Testing/Unit/UnitTest.h"

#include "Engine/MM6/MM6SpellLearning.h"

UNIT_TEST(MM6SpellLearning, ChecksKnownThenConditionThenSkill) {
    EXPECT_EQ(mm6::readSpellbook(true, false, false), mm6::SPELLBOOK_READ_ALREADY_KNOWN);
    EXPECT_EQ(mm6::readSpellbook(true, true, true), mm6::SPELLBOOK_READ_ALREADY_KNOWN);
    EXPECT_EQ(mm6::readSpellbook(false, false, false), mm6::SPELLBOOK_READ_CANT_ACT);
    EXPECT_EQ(mm6::readSpellbook(false, false, true), mm6::SPELLBOOK_READ_CANT_ACT);
    EXPECT_EQ(mm6::readSpellbook(false, true, false), mm6::SPELLBOOK_READ_NO_SKILL);
    EXPECT_EQ(mm6::readSpellbook(false, true, true), mm6::SPELLBOOK_READ_LEARNED);
}
