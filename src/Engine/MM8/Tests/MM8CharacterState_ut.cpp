#include <type_traits>
#include <utility>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Objects/Character.h"

UNIT_TEST(MM8CharacterState, ResetClearsNativeIdentityAndRacialBookSelection) {
    Character character;
    character.mm8Biography = "A synthetic additional-character biography";
    character.mm8RosterReceiptBit = 449;
    character.mm8ClassForm = mm8::ClassFormRef{"test:reset-form", 3};
    character.mm8SpellbookPage = 11;
    character.Zero();
    EXPECT_TRUE(character.mm8Biography.empty());
    EXPECT_EQ(character.mm8RosterReceiptBit, 0);
    EXPECT_FALSE(character.mm8ClassForm);
    EXPECT_EQ(character.mm8SpellbookPage, 0);
}

UNIT_TEST(MM8CharacterState, ClassFormIdentityCopiesByValueAndKeepsNoexceptMoves) {
    static_assert(std::is_nothrow_move_constructible_v<Character>);
    static_assert(std::is_nothrow_move_assignable_v<Character>);
    static_assert(std::is_nothrow_move_constructible_v<mm8::ClassFormRef>);
    Character original;
    original.classType = CLASS_MM8_KNIGHT;
    original.mm8ClassForm = mm8::ClassFormRef{"test:retained-form", 17};
    Character copied(original);
    original.mm8ClassForm->id = "test:changed-source";
    original.mm8ClassForm->version = 18;
    EXPECT_EQ(copied.mm8ClassForm, (mm8::ClassFormRef{"test:retained-form", 17}));
    EXPECT_EQ(copied.classType, CLASS_MM8_KNIGHT);
    Character assigned;
    assigned = copied;
    copied.mm8ClassForm.reset();
    EXPECT_EQ(assigned.mm8ClassForm, (mm8::ClassFormRef{"test:retained-form", 17}));
    Character moved(std::move(assigned));
    EXPECT_EQ(moved.mm8ClassForm, (mm8::ClassFormRef{"test:retained-form", 17}));
    Character moveAssigned;
    moveAssigned = std::move(moved);
    EXPECT_EQ(moveAssigned.mm8ClassForm, (mm8::ClassFormRef{"test:retained-form", 17}));
    EXPECT_EQ(moveAssigned.classType, CLASS_MM8_KNIGHT);
    moveAssigned.Zero();
    EXPECT_FALSE(moveAssigned.mm8ClassForm);
}
