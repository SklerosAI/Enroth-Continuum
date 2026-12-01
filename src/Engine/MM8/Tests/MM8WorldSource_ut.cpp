#include <array>
#include <stdexcept>

#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8WorldSource.h"
#include "Engine/PartyCharacters.h"

#include "Utility/Exception.h"

UNIT_TEST(MM8WorldSource, RetainedCasterSurvivesCompactionDismissalAndRehire) {
    PartyCharacters party;
    party.configureForTitle(GameTitle::MM8);
    constexpr std::array<size_t, 5> original = {0, 49, 7, 12, 28};
    party.setActiveRosterIds(original);
    party.rosterAt(49).health = 17;
    party.rosterAt(7).health = 99;
    const Pid departed = mm8::worldCharacterSource(party, 1);
    const Pid surviving = mm8::worldCharacterSource(party, 2);
    EXPECT_EQ(departed, Pid(OBJECT_Character, 49));
    EXPECT_EQ(surviving, Pid(OBJECT_Character, 7));
    EXPECT_EQ(mm8::activeSlotForWorldCharacterSource(party, departed), 1u);

    constexpr std::array<size_t, 4> after = {0, 7, 12, 28};
    party.setActiveRosterIds(after);
    EXPECT_FALSE(mm8::activeSlotForWorldCharacterSource(party, departed));
    EXPECT_EQ(mm8::activeSlotForWorldCharacterSource(party, surviving), 1u);
    EXPECT_EQ(&mm8::resolveWorldCharacterSource(party, departed), &party.rosterAt(49));
    mm8::resolveWorldCharacterSource(party, departed).health += 3;
    EXPECT_EQ(party.rosterAt(49).health, 20);
    EXPECT_EQ(party[1].health, 99);

    constexpr std::array<size_t, 5> rehired = {0, 7, 12, 28, 49};
    party.setActiveRosterIds(rehired);
    EXPECT_EQ(mm8::worldCharacterSource(party, 4), departed);
    EXPECT_EQ(mm8::activeSlotForWorldCharacterSource(party, departed), 4u);
    EXPECT_EQ(&mm8::resolveWorldCharacterSource(party, departed), &party[4]);
}

UNIT_TEST(MM8WorldSource, DetachedRosterCopyKeepsIndependentSourceOwnership) {
    PartyCharacters original;
    original.configureForTitle(GameTitle::MM8);
    constexpr std::array<size_t, 2> active = {0, 49};
    original.setActiveRosterIds(active);
    original.rosterAt(49).health = 7;
    const Pid source = mm8::worldCharacterSource(original, 1);
    PartyCharacters staged = original;
    constexpr std::array<size_t, 1> solo = {0};
    staged.setActiveRosterIds(solo);
    mm8::resolveWorldCharacterSource(staged, source).health = 123;
    EXPECT_EQ(original.rosterAt(49).health, 7);
    EXPECT_EQ(staged.rosterAt(49).health, 123);
    EXPECT_EQ(mm8::activeSlotForWorldCharacterSource(original, source), 1u);
    EXPECT_FALSE(mm8::activeSlotForWorldCharacterSource(staged, source));
}

UNIT_TEST(MM8WorldSource, LegacySourcesRemainOccupiedSlotIdentities) {
    for (GameTitle title : {GameTitle::MM6, GameTitle::MM7}) {
        PartyCharacters party;
        party.configureForTitle(title);
        for (size_t slot = 0; slot < 4; ++slot) {
            const Pid source = mm8::worldCharacterSource(party, slot);
            EXPECT_EQ(source, Pid(OBJECT_Character, slot));
            EXPECT_EQ(&mm8::resolveWorldCharacterSource(party, source), &party[slot]);
            EXPECT_EQ(mm8::activeSlotForWorldCharacterSource(party, source), slot);
        }
        EXPECT_THROW(mm8::worldCharacterSource(party, 4), std::out_of_range);
        EXPECT_THROW(mm8::resolveWorldCharacterSource(party, Pid(OBJECT_Character, 4)), Exception);
    }
}

UNIT_TEST(MM8WorldSource, InvalidSourcesCannotAliasAnOccupiedSuccessor) {
    PartyCharacters party;
    party.configureForTitle(GameTitle::MM8);
    EXPECT_THROW(mm8::worldCharacterSource(party, 1), std::out_of_range);
    for (Pid source : {Pid(), Pid(OBJECT_Actor, 0), Pid(OBJECT_Character, 50)}) {
        EXPECT_THROW(mm8::resolveWorldCharacterSource(party, source), Exception);
        EXPECT_THROW(mm8::activeSlotForWorldCharacterSource(party, source), Exception);
    }
}

UNIT_TEST(MM8WorldSource, PartyBuffCasterRetainsInactiveIdentityRatherThanCompactingOrFallingBack) {
    PartyCharacters party;
    party.configureForTitle(GameTitle::MM8);
    constexpr std::array<size_t, 5> active = {0, 49, 7, 12, 28};
    party.setActiveRosterIds(active);
    for (size_t slot = 0; slot < active.size(); ++slot) {
        EXPECT_EQ(mm8::partyBuffCasterFromActiveSlot(party, slot), active[slot]);
        EXPECT_EQ(mm8::resolvePartyBuffCaster(party, active[slot]), &party[slot]);
    }
    const int source = mm8::partyBuffCasterFromActiveSlot(party, 1);
    constexpr std::array<size_t, 4> compacted = {0, 7, 12, 28};
    party.setActiveRosterIds(compacted);
    party[1].mana = 99;
    party.rosterAt(49).mana = 17;
    mm8::resolvePartyBuffCaster(party, source)->mana -= 2;
    EXPECT_EQ(party.rosterAt(49).mana, 15);
    EXPECT_EQ(party[1].mana, 99);
    EXPECT_EQ(mm8::resolvePartyBuffCaster(party, -1), nullptr);
    for (int invalid : {-2, 50, Pid::ID_MAX + 1})
        EXPECT_THROW(mm8::resolvePartyBuffCaster(party, invalid), Exception);
    EXPECT_THROW(mm8::partyBuffCasterFromActiveSlot(party, 4), std::out_of_range);
    constexpr std::array<size_t, 5> rehired = {0, 7, 12, 28, 49};
    party.setActiveRosterIds(rehired);
    EXPECT_EQ(mm8::partyBuffCasterFromActiveSlot(party, 4), source);
}

UNIT_TEST(MM8WorldSource, LegacyPartyBuffCastersRemainOccupiedSlotsAndExternalStaysExplicit) {
    for (GameTitle title : {GameTitle::MM6, GameTitle::MM7}) {
        PartyCharacters party;
        party.configureForTitle(title);
        for (size_t slot = 0; slot < party.size(); ++slot) {
            EXPECT_EQ(mm8::partyBuffCasterFromActiveSlot(party, slot), slot);
            EXPECT_EQ(mm8::resolvePartyBuffCaster(party, slot), &party[slot]);
        }
        EXPECT_EQ(mm8::resolvePartyBuffCaster(party, -1), nullptr);
        EXPECT_THROW(mm8::resolvePartyBuffCaster(party, -2), Exception);
        EXPECT_THROW(mm8::resolvePartyBuffCaster(party, 4), Exception);
    }
}
