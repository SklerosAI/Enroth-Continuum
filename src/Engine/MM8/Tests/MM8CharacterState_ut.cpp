#include "Testing/Unit/UnitTest.h"

#include "Engine/Objects/Character.h"

UNIT_TEST(MM8CharacterState, ResetClearsNativeIdentityAndRacialBookSelection) {
    Character character;
    character.mm8Biography = "A synthetic additional-character biography";
    character.mm8RosterReceiptBit = 449;
    character.mm8SpellbookPage = 11;
    character.Zero();
    EXPECT_TRUE(character.mm8Biography.empty());
    EXPECT_EQ(character.mm8RosterReceiptBit, 0);
    EXPECT_EQ(character.mm8SpellbookPage, 0);
}
