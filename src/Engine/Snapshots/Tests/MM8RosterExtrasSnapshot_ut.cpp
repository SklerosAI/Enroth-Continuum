#include <array>
#include <functional>
#include <string>
#include <utility>

#include "Testing/Unit/UnitTest.h"

#include "Engine/PartyCharacters.h"
#include "Engine/Snapshots/MM8RosterExtrasSnapshot.h"
#include "Engine/Tables/MapTable.h"

#include "Library/Binary/BlobSerialization.h"

#include "Utility/Exception.h"

static PartyCharacters makeMM8Roster() {
    PartyCharacters result;
    result.configureForTitle(GameTitle::MM8);
    for (size_t i = 0; i < result.rosterSize(); i++) {
        Character &character = result.rosterAt(i);
        character.classType = CLASS_MM8_KNIGHT;
        character.name = std::to_string(i);
    }
    return result;
}

UNIT_TEST(MM8RosterExtrasSnapshot, PreservesInactiveCharactersAndFiveSlotOrder) {
    PartyCharacters original = makeMM8Roster();
    constexpr std::array<size_t, 5> order = {0, 49, 7, 12, 28};
    original.setActiveRosterIds(order);
    Character &inactive = original.rosterAt(48);
    inactive.name = "A name with thirtyone character";
    ASSERT_EQ(inactive.name.size(), 31);
    inactive.classType = CLASS_MM8_GREAT_WYRM;
    inactive.mm8SpellbookPage = 11;
    inactive.uQuickSpell = SPELL_DRAGON_WING_BUFFET;
    inactive.architectAlchemyTraining = true;
    inactive.mm8ActiveSkills[SKILL_REGENERATION] = CombinedSkillValue(63, MASTERY_GRANDMASTER);
    inactive.mm8KnownSpells[SPELL_DRAGON_WING_BUFFET] = true;
    SpellBuff &buff = inactive.mm8CharacterBuffs[CHARACTER_BUFF_MM8_GLAMOUR];
    buff.expireTime = Time::fromTicks(12345678);
    buff.power = 99;
    buff.skillMastery = MASTERY_GRANDMASTER;
    buff.caster = 4;
    buff.isGM = true;

    MapTable maps;
    maps.pInfos[MAP_FIRST].fileName = "out01.odm";
    LloydBeacon beacon;
    beacon.uBeaconTime = Time::fromTicks(23456789);
    beacon._partyPos = Vec3f(1.25f, -2.5f, 32768.75f);
    beacon._partyViewYaw = 511;
    beacon._partyViewPitch = -64;
    beacon.unknown = 543;
    beacon.mapId = MAP_FIRST;
    inactive.vBeacons[4] = beacon;

    MM8RosterExtrasSnapshot wire{};
    snapshot(original, &wire, maps);
    Blob blob;
    serialize(wire, &blob);
    MM8RosterExtrasSnapshot decoded{};
    deserialize(blob, &decoded);
    PartyCharacters loaded = makeMM8Roster();
    loaded.rosterAt(48).health = 345; // The separately staged base state must survive companion application.
    reconstruct(decoded, &loaded, maps);
    ASSERT_EQ(loaded.size(), 5);
    for (size_t i = 0; i < order.size(); i++)
        EXPECT_EQ(loaded.rosterIdAt(i), order[i]);
    const Character &restored = loaded.rosterAt(48);
    EXPECT_EQ(restored.health, 345);
    EXPECT_EQ(restored.name, inactive.name);
    EXPECT_EQ(restored.classType, inactive.classType);
    EXPECT_EQ(restored.mm8SpellbookPage, 11);
    EXPECT_EQ(restored.uQuickSpell, SPELL_DRAGON_WING_BUFFET);
    EXPECT_TRUE(restored.architectAlchemyTraining);
    EXPECT_EQ(restored.mm8ActiveSkills[SKILL_REGENERATION], inactive.mm8ActiveSkills[SKILL_REGENERATION]);
    EXPECT_TRUE(restored.mm8KnownSpells[SPELL_DRAGON_WING_BUFFET]);
    EXPECT_FALSE(restored.mm8KnownSpells[SPELL_LIGHT_SUMMON_WISP]);
    const SpellBuff &restoredBuff = restored.mm8CharacterBuffs[CHARACTER_BUFF_MM8_GLAMOUR];
    EXPECT_EQ(restoredBuff.expireTime, buff.expireTime);
    EXPECT_EQ(restoredBuff.power, 99);
    EXPECT_EQ(restoredBuff.skillMastery, MASTERY_GRANDMASTER);
    EXPECT_EQ(restoredBuff.caster, 4);
    EXPECT_TRUE(restoredBuff.isGM);
    ASSERT_TRUE(restored.vBeacons[4]);
    EXPECT_EQ(restored.vBeacons[4]->_partyPos, beacon._partyPos);
    EXPECT_EQ(restored.vBeacons[4]->uBeaconTime, beacon.uBeaconTime);
    EXPECT_EQ(restored.vBeacons[4]->mapId, MAP_FIRST);
    EXPECT_EQ(restored.vBeacons[4]->unknown, 543);
    EXPECT_FALSE(restored.vBeacons[0]);

    // Resolve by filename even when the caller's map table assigns a different runtime ID.
    maps.pInfos[MAP_FIRST].fileName.clear();
    maps.pInfos[static_cast<MapId>(std::to_underlying(MAP_FIRST) + 1)].fileName = "out01.odm";
    reconstruct(decoded, &loaded, maps);
    EXPECT_EQ(loaded.rosterAt(48).vBeacons[4]->mapId, static_cast<MapId>(std::to_underlying(MAP_FIRST) + 1));
}

UNIT_TEST(MM8RosterExtrasSnapshot, MalformedLateRecordsLeaveDestinationUnchanged) {
    PartyCharacters original = makeMM8Roster();
    MapTable maps;
    MM8RosterExtrasSnapshot wire{};
    snapshot(original, &wire, maps);
    using Mutation = std::function<void(MM8RosterExtrasSnapshot *)>;
    const std::array<Mutation, 15> mutations = {
        [](auto *v) { v->magic[0] = 'X'; },
        [](auto *v) { v->version = 2; },
        [](auto *v) { v->activeCount = 0; },
        [](auto *v) { v->activeCount = 6; },
        [](auto *v) { v->activeCount = 2; v->activeRosterIds[1] = 0; },
        [](auto *v) { v->activeRosterIds[0] = 50; },
        [](auto *v) { v->activeRosterIds[4] = 2; },
        [](auto *v) { v->characters[49].nativeClass = 16; },
        [](auto *v) { v->characters[49].name.fill('x'); },
        [](auto *v) { v->characters[49].skills[15] = 1; },
        [](auto *v) { v->characters[49].skills[0] = 0x40; }, // Mastery without level asserted in fromJoined.
        [](auto *v) { v->characters[49].spells[63] = 1; },
        [](auto *v) { v->characters[49].spells[0] = 2; },
        [](auto *v) { v->characters[49].buffs[2].caster = 6; },
        [](auto *v) { v->characters[49].beacons[4].present = 1; }, // Unknown beacon map.
    };
    for (size_t i = 0; i < mutations.size(); i++) {
        SCOPED_TRACE(i);
        MM8RosterExtrasSnapshot malformed = wire;
        mutations[i](&malformed);
        PartyCharacters destination = makeMM8Roster();
        destination.rosterAt(0).name = "unchanged first";
        destination.rosterAt(49).name = "unchanged last";
        destination.rosterAt(49).health = 987;
        EXPECT_THROW(reconstruct(malformed, &destination, maps), Exception);
        EXPECT_EQ(destination.rosterAt(0).name, "unchanged first");
        EXPECT_EQ(destination.rosterAt(49).name, "unchanged last");
        EXPECT_EQ(destination.rosterAt(49).health, 987);
        ASSERT_EQ(destination.size(), 1);
        EXPECT_EQ(destination.rosterIdAt(0), 0);
    }
}

UNIT_TEST(MM8RosterExtrasSnapshot, RefusesUnsupportedRuntimeStateAndForeignRosters) {
    PartyCharacters original = makeMM8Roster();
    MapTable maps;
    MM8RosterExtrasSnapshot wire{};
    wire.magic = {'k', 'e', 'e', 'p'};
    const auto unchanged = wire.magic;
    original.rosterAt(49).name = std::string(32, 'a');
    EXPECT_THROW(snapshot(original, &wire, maps), Exception);
    EXPECT_EQ(wire.magic, unchanged);
    original.rosterAt(49).name = "valid";
    original.rosterAt(49).uQuickSpell = SPELL_LIGHT_SUMMON_ELEMENTAL; // Replaced by Summon Wisp in MM8.
    EXPECT_THROW(snapshot(original, &wire, maps), Exception);
    original.rosterAt(49).uQuickSpell = SPELL_NONE;
    original.rosterAt(49).mm8SpellbookPage = 12;
    EXPECT_THROW(snapshot(original, &wire, maps), Exception);
    original.rosterAt(49).mm8SpellbookPage = 0;
    original.rosterAt(49).classType = CLASS_KNIGHT;
    EXPECT_THROW(snapshot(original, &wire, maps), Exception);
    original.rosterAt(49).classType = CLASS_MM8_KNIGHT;
    snapshot(original, &wire, maps);
    for (GameTitle title : {GameTitle::MM6, GameTitle::MM7}) {
        PartyCharacters foreign;
        foreign.configureForTitle(title);
        EXPECT_THROW(snapshot(foreign, &wire, maps), Exception);
        EXPECT_THROW(reconstruct(wire, &foreign, maps), Exception);
        EXPECT_EQ(foreign.gameTitle(), title);
        EXPECT_EQ(foreign.size(), 4);
    }
}
