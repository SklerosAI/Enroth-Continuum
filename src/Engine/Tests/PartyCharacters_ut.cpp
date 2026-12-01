#include <algorithm>
#include <array>
#include <initializer_list>
#include <memory>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Party.h"
#include "Engine/PartyCharacters.h"
#include "Engine/Snapshots/EntitySnapshots.h"

#include "Library/Snapshots/CommonSnapshots.h"

#include "Utility/Exception.h"
#include "Utility/ScopedRollback.h"

static_assert(std::ranges::random_access_range<PartyCharacters>);
static_assert(std::ranges::random_access_range<const PartyCharacters>);
static_assert(!std::ranges::contiguous_range<PartyCharacters>);

static void select(PartyCharacters *members, std::initializer_list<size_t> ids) {
    members->setActiveRosterIds(std::span(ids.begin(), ids.size()));
}

UNIT_TEST(PartyCharacters, LegacyTitlesRetainFourOccupiedRecords) {
    for (GameTitle title : {GameTitle::MM6, GameTitle::MM7}) {
        PartyCharacters members;
        members.configureForTitle(title);
        ASSERT_EQ(members.size(), 4);
        ASSERT_EQ(members.rosterSize(), 4);
        for (size_t i = 0; i < members.size(); ++i) {
            EXPECT_EQ(&members[i], &members.rosterAt(i));
            EXPECT_EQ(members.activeIndexOf(&members[i]), i);
        }
        EXPECT_THROW(select(&members, {0}), Exception);
        EXPECT_THROW(members.configureForTitle(static_cast<GameTitle>(99)), Exception);
        EXPECT_EQ(members.gameTitle(), title);
    }
}

UNIT_TEST(MM8PartyCharacters, IterationUsesOnlyOccupiedMembersAndPreservesRosterIdentity) {
    PartyCharacters members;
    members.configureForTitle(GameTitle::MM8);
    ASSERT_EQ(members.rosterSize(), 50);
    ASSERT_EQ(members.size(), 1);
    for (size_t i = 0; i < members.rosterSize(); ++i)
        members.rosterAt(i).name = std::to_string(i);
    select(&members, {49, 0, 20, 3, 12});
    std::vector<std::string> names;
    for (Character &member : members)
        names.push_back(member.name);
    EXPECT_EQ(names, (std::vector<std::string>{"49", "0", "20", "3", "12"}));
    EXPECT_EQ(&members[0], &members.rosterAt(49));
    EXPECT_EQ(members.activeIndexForRoster(49), 0);
    EXPECT_EQ(members.activeIndexForRoster(12), 4);
    EXPECT_FALSE(members.activeIndexForRoster(48));
    EXPECT_EQ(members.end() - members.begin(), 5);
    EXPECT_EQ((members.begin() + 4)->name, "12");
    EXPECT_THROW((void)members[5], std::out_of_range);
    EXPECT_THROW((void)members.activeIndexOf(&members.rosterAt(48)), std::out_of_range);
}

UNIT_TEST(MM8PartyCharacters, InvalidMappingsLeaveTheActivePartyUnchanged) {
    PartyCharacters members;
    members.configureForTitle(GameTitle::MM8);
    select(&members, {0, 49});
    EXPECT_THROW(select(&members, {49, 49}), Exception);
    EXPECT_THROW(select(&members, {50}), Exception);
    EXPECT_THROW(select(&members, {0, 1, 2, 3, 4, 5}), Exception);
    EXPECT_EQ(members.size(), 2);
    EXPECT_EQ(members.rosterIdAt(0), 0);
    EXPECT_EQ(members.rosterIdAt(1), 49);
    select(&members, {});
    EXPECT_TRUE(members.empty());
    EXPECT_EQ(members.begin(), members.end());
    EXPECT_THROW((void)members.front(), std::out_of_range);
}

UNIT_TEST(MM8PartyCharacters, CopyAndAssignmentOwnEveryRosterRecord) {
    PartyCharacters original;
    original.configureForTitle(GameTitle::MM8);
    select(&original, {49, 2});
    original.rosterAt(49).name = "active";
    original.rosterAt(40).name = "inactive";
    original[0].setSkillValue(SKILL_DARK_ELF_ABILITY, CombinedSkillValue(7, MASTERY_EXPERT));
    original[0].setSpellKnown(SPELL_DARK_ELF_GLAMOUR);
    original.rosterAt(40).setSkillValue(SKILL_REGENERATION, CombinedSkillValue(8, MASTERY_MASTER));
    PartyCharacters copied(original);
    PartyCharacters assigned;
    assigned = original;
    for (PartyCharacters *other : {&copied, &assigned}) {
        EXPECT_NE(&(*other)[0], &original[0]);
        (*other)[0].name = "changed active";
        other->rosterAt(40).name = "changed inactive";
        EXPECT_EQ(original[0].name, "active");
        EXPECT_EQ(original.rosterAt(40).name, "inactive");
        EXPECT_EQ(other->rosterIdAt(0), 49);
        EXPECT_EQ((*other)[0].getSkillValue(SKILL_DARK_ELF_ABILITY), CombinedSkillValue(7, MASTERY_EXPERT));
        EXPECT_TRUE((*other)[0].knowsSpell(SPELL_DARK_ELF_GLAMOUR));
        other->rosterAt(40).setSkillValue(SKILL_REGENERATION, CombinedSkillValue::none());
        EXPECT_EQ(original.rosterAt(40).getSkillValue(SKILL_REGENERATION), CombinedSkillValue(8, MASTERY_MASTER));
        (*other)[0].Zero();
        EXPECT_EQ((*other)[0].getSkillValue(SKILL_DARK_ELF_ABILITY), CombinedSkillValue::none());
        EXPECT_FALSE((*other)[0].knowsSpell(SPELL_DARK_ELF_GLAMOUR));
    }
}

UNIT_TEST(MM8PartyCharacters, MovePublicationRetainsAddressesAndLeavesAValidEmptySource) {
    PartyCharacters source;
    source.configureForTitle(GameTitle::MM8);
    select(&source, {49, 2});
    source[0].name = "source";
    PartyCharacters moved(std::move(source));
    EXPECT_TRUE(source.empty()); // NOLINT(bugprone-use-after-move): The move contract leaves an empty active view.
    EXPECT_EQ(moved[0].name, "source");
    PartyCharacters destination;
    destination.configureForTitle(GameTitle::MM8);
    Character *oldAddress = &destination.rosterAt(49);
    destination = std::move(moved);
    EXPECT_TRUE(moved.empty()); // NOLINT(bugprone-use-after-move): Check the explicit moved-from contract.
    EXPECT_EQ(&destination[0], oldAddress);
    EXPECT_EQ(destination[0].name, "source");
    EXPECT_EQ(destination.rosterIdAt(1), 2);
}

UNIT_TEST(MM8PartyCharacters, DetachedPartyCopiesNeverResolveThroughTheGlobalParty) {
    auto live = std::make_unique<Party>();
    live->pCharacters.configureForTitle(GameTitle::MM8);
    select(&live->pCharacters, {49, 1});
    live->pCharacters[0].name = "live";
    live->pCharacters.rosterAt(40).health = 13;
    ScopedRollback global(&pParty, live.get());
    auto staged = std::make_unique<Party>(*live);
    staged->pCharacters[0].name = "staged";
    staged->pCharacters.rosterAt(40).health = 7;
    EXPECT_EQ(live->pCharacters[0].name, "live");
    EXPECT_EQ(live->pCharacters.rosterAt(40).health, 13);
    EXPECT_EQ(staged->getCharacterIdInParty(&staged->pCharacters.rosterAt(49)), 0);
    Character *oldAddress = &live->pCharacters[0];
    *live = std::move(*staged);
    EXPECT_EQ(&live->pCharacters[0], oldAddress);
    EXPECT_EQ(live->pCharacters[0].name, "staged");
    EXPECT_EQ(live->pCharacters.rosterAt(40).health, 7);
}

UNIT_TEST(MM8PartyCharacters, LegacySnapshotCodecRejectsEvenAFourMemberMM8Roster) {
    auto party = std::make_unique<Party>();
    party->pCharacters.configureForTitle(GameTitle::MM8);
    select(&party->pCharacters, {0, 1, 2, 49});
    Party_MM7 wire{};
    wire.partyHeight = 123;
    EXPECT_THROW_MESSAGE(snapshot(*party, &wire), "MM8 roster");
    EXPECT_EQ(wire.partyHeight, 123);
    party->pCharacters[0].name = "preserved";
    EXPECT_THROW_MESSAGE(reconstruct(wire, party.get()), "MM8 roster");
    EXPECT_EQ(party->pCharacters[0].name, "preserved");
}

UNIT_TEST(MM8Autonotes, TitleOwnedCapacityCopiesAndResetsWithoutChangingLegacyBits) {
    auto party = std::make_unique<Party>();
    party->pCharacters.configureForTitle(GameTitle::MM8);
    for (int note : {1, 208, 209, 295, 300}) {
        ASSERT_TRUE(party->autonoteIndices().contains(note));
        party->setAutonote(note);
        EXPECT_TRUE(party->hasAutonote(note));
    }
    EXPECT_EQ(party->_autonoteBits, (IndexedBitset<1, 208>()));
    EXPECT_THROW(party->setAutonote(0), std::out_of_range);
    EXPECT_THROW(party->setAutonote(301), std::out_of_range);
    EXPECT_THROW((void)party->hasAutonote(301), std::out_of_range);
    auto staged = std::make_unique<Party>(*party);
    staged->setAutonote(295, false);
    EXPECT_TRUE(party->hasAutonote(295));
    EXPECT_FALSE(staged->hasAutonote(295));
    party->Zero();
    for (int note : party->autonoteIndices())
        EXPECT_FALSE(party->hasAutonote(note));
}

UNIT_TEST(PartyAutonotes, LegacyTitlesRetainTheirBoundsAndSnapshotBytes) {
    auto party = std::make_unique<Party>();
    for (GameTitle title : {GameTitle::MM6, GameTitle::MM7}) {
        party->pCharacters.configureForTitle(title);
        EXPECT_TRUE(party->autonoteIndices().contains(208));
        EXPECT_FALSE(party->autonoteIndices().contains(209));
        EXPECT_THROW(party->setAutonote(209), std::out_of_range);
        party->setAutonote(1);
        party->setAutonote(208);
        EXPECT_TRUE(party->_autonoteBits[1]);
        EXPECT_TRUE(party->_autonoteBits[208]);
    }
    Party_MM7 wire{};
    snapshot(party->_autonoteBits, &wire.autonoteBits, tags::reverseBits);
    ASSERT_EQ(wire.autonoteBits.size(), 26);
    EXPECT_EQ(wire.autonoteBits.front(), 0x80);
    EXPECT_EQ(wire.autonoteBits.back(), 0x01);
    for (size_t i = 1; i + 1 < wire.autonoteBits.size(); ++i)
        EXPECT_EQ(wire.autonoteBits[i], 0);
    auto restored = std::make_unique<Party>();
    reconstruct(wire.autonoteBits, &restored->_autonoteBits, tags::reverseBits);
    EXPECT_TRUE(restored->hasAutonote(1));
    EXPECT_TRUE(restored->hasAutonote(208));
}

UNIT_TEST(MM8PartyCharacters, AdditionalBodiesKeepNativeIdentityAndCustomOnlyOccupiedOrder) {
    PartyCharacters native;
    native.configureForTitle(GameTitle::MM8);
    native.rosterAt(0).name = "Native first";
    native.rosterAt(49).name = "Native last";
    const Character *first = &native.rosterAt(0);
    std::array<Character, 2> bodies;
    bodies[0].name = "Nora";
    bodies[1].name = "Veira";
    const std::array<MM8ForkCharacterBinding, 2> bindings = {{
        {"demo:nora-instance", "demo:warden", 1, 50}, {"demo:veira-instance", "demo:warden", 1, 51}
    }};
    const std::array<uint8_t, 2> paid = {0, 1};
    auto extended = native.withMM8AdditionalCharacters(bodies, bindings, paid);
    EXPECT_EQ(native.rosterSize(), 50u);
    EXPECT_EQ(&native.rosterAt(0), first);
    ASSERT_EQ(extended.rosterSize(), 52u);
    EXPECT_EQ(extended.rosterAt(0).name, "Native first");
    EXPECT_EQ(extended.rosterAt(49).name, "Native last");
    EXPECT_EQ(extended.rosterAt(50).name, "Nora");
    EXPECT_EQ(extended.mm8RosterForInstance("demo:veira-instance"), 51u);
    EXPECT_EQ(extended.mm8BindingForRoster(49).instanceId, "mm8:roster-49");
    EXPECT_FALSE(extended.mm8FirstHirePaid(50));
    EXPECT_TRUE(extended.mm8FirstHirePaid(51));
    extended.setMM8FirstHirePaid(50, true);
    EXPECT_TRUE(extended.mm8FirstHirePaid(50));
    EXPECT_THROW(extended.setMM8FirstHirePaid(0, true), Exception);
    select(&extended, {51, 0, 50});
    auto core = extended.nativeMM8View();
    EXPECT_EQ(core.rosterSize(), 50u);
    ASSERT_EQ(core.size(), 1u);
    EXPECT_EQ(core.rosterIdAt(0), 0u);
    EXPECT_EQ(extended.size(), 3u);
    select(&extended, {51, 50});
    core = extended.nativeMM8View();
    EXPECT_TRUE(core.empty());
    EXPECT_EQ(core.rosterAt(49).name, "Native last");
    EXPECT_EQ(extended.rosterIdAt(0), 51u);
}

UNIT_TEST(MM8PartyCharacters, LateAdditionalIdentityAndReceiptFailuresPreserveTheSource) {
    PartyCharacters native;
    native.configureForTitle(GameTitle::MM8);
    native.rosterAt(49).name = "Untouched";
    const std::array<Character, 2> bodies;
    std::array<MM8ForkCharacterBinding, 2> bindings = {{
        {"demo:first", "demo:definition", 1, 50}, {"demo:second", "demo:definition", 1, 51}
    }};
    std::array<uint8_t, 2> paid = {0, 0};
    bindings[1].instanceId = bindings[0].instanceId;
    EXPECT_THROW(native.withMM8AdditionalCharacters(bodies, bindings, paid), Exception);
    bindings[1].instanceId = "demo:second";
    bindings[1].rosterIndex = 49;
    EXPECT_THROW(native.withMM8AdditionalCharacters(bodies, bindings, paid), Exception);
    bindings[1].rosterIndex = 51;
    paid[1] = 2;
    EXPECT_THROW(native.withMM8AdditionalCharacters(bodies, bindings, paid), Exception);
    EXPECT_EQ(native.rosterSize(), 50u);
    EXPECT_EQ(native.mm8Bindings().size(), 50u);
    EXPECT_EQ(native.rosterAt(49).name, "Untouched");
    EXPECT_FALSE(native.mm8RosterForInstance("demo:first"));
}

UNIT_TEST(MM8PartyCharacters, ExtendedMovePublicationKeepsBodyAddressesAtUnchangedSize) {
    PartyCharacters original;
    original.configureForTitle(GameTitle::MM8);
    const std::array<Character, 1> body;
    const std::array<MM8ForkCharacterBinding, 1> binding = {{{"demo:instance", "demo:definition", 1, 50}}};
    const std::array<uint8_t, 1> paid = {1};
    auto staged = original.withMM8AdditionalCharacters(body, binding, paid);
    PartyCharacters published(staged);
    const Character *address = &published.rosterAt(50);
    published = std::move(staged);
    EXPECT_EQ(&published.rosterAt(50), address);
    EXPECT_EQ(published.mm8RosterForInstance("demo:instance"), 50u);
    EXPECT_TRUE(published.mm8FirstHirePaid(50));
}
