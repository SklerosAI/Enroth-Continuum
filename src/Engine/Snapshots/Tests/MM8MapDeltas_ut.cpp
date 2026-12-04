#include <array>
#include <cstring>
#include <memory>
#include <string>
#include <utility>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Objects/ActorEnums.h"
#include "Engine/Snapshots/EntitySnapshots.h"

#include "Library/Binary/BlobSerialization.h"

#include "Utility/Exception.h"
#include "Utility/Memory/MemSet.h"

UNIT_TEST(MM8MapDeltas, OwnedDeltasRoundTrip) {
    // MM8 had no delta writer, so a map the party left lost its doors, chests and actors. Every shipped delta has to
    // come back byte for byte through the writer.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    for (const std::string &name : data->mapNames(".blv")) {
        SCOPED_TRACE(name);
        IndoorLocation_MM8 location;
        deserialize(data->gamesData(name), &location);
        const Blob original = data->gamesData(name.substr(0, name.size() - 3) + "dlv");
        IndoorDelta_MM8 delta;
        deserialize(original, &delta, tags::context(static_cast<const IndoorLocation_MM7 &>(location)));
        Blob written;
        serialize(delta, &written);
        EXPECT_FALSE(delta.mapNoteCount);
        EXPECT_EQ(written.str(), original.str());
    }
    for (const std::string &name : data->mapNames(".odm")) {
        SCOPED_TRACE(name);
        OutdoorLocation_MM8 location;
        deserialize(data->gamesData(name), &location);
        const Blob original = data->gamesData(name.substr(0, name.size() - 3) + "ddm");
        OutdoorDelta_MM8 delta;
        deserialize(original, &delta, tags::context(static_cast<const OutdoorLocation_MM7 &>(location)));
        Blob written;
        serialize(delta, &written);
        EXPECT_EQ(written.str(), original.str());
    }
}

UNIT_TEST(MM8MapDeltas, NoteCountFollowsNotes) {
    // MM8-Rel.exe writes the map note count after the notes, at 0x45EBE1, and the deltas in games.lod don't have it.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    IndoorLocation_MM8 location;
    deserialize(data->gamesData("d05.blv"), &location);
    std::string bytes(data->gamesData("d05.dlv").str());
    bytes.append({2, 0, 0, 0});
    IndoorDelta_MM8 delta;
    deserialize(Blob::fromString(bytes), &delta, tags::context(static_cast<const IndoorLocation_MM7 &>(location)));
    EXPECT_EQ(delta.mapNoteCount, 2);
    Blob written;
    serialize(delta, &written);
    EXPECT_EQ(written.str(), bytes);

    bytes.pop_back();
    EXPECT_THROW(deserialize(Blob::fromString(bytes), &delta, tags::context(static_cast<const IndoorLocation_MM7 &>(location))), Exception);
}

UNIT_TEST(MM8MapDeltas, HalvedArmorMovedToSlot21) {
    // MM8 keeps halved armor in actor buff slot 21 and moved berserk to hammerhands one slot down. They were read in
    // MM7's slots, so a halved armor class came back as berserk.
    Actor_MM8 actor;
    memzero(&actor);
    actor.buffs[20].expireTime = 100; // Slot 21.
    actor.buffs[7].expireTime = 200; // Slot 8.

    Actor_MM7 converted;
    ActorExtraBuffs_MM8 extraBuffs;
    reconstruct(actor, &converted, &extraBuffs);
    EXPECT_EQ(converted.buffs[std::to_underlying(ACTOR_BUFF_HALVED_ARMOR) - 1].expireTime, 100);
    EXPECT_EQ(converted.buffs[std::to_underlying(ACTOR_BUFF_BERSERK) - 1].expireTime, 200);
    EXPECT_EQ(converted.buffs[std::to_underlying(ACTOR_BUFF_HAMMERHANDS) - 1].expireTime, 0);
}

UNIT_TEST(MM8MapDeltas, ActorKeepsMM8Buffs) {
    // MM8's actor buffs past MM7's were refused on load, so a monster under Dark Grasp couldn't be saved.
    Actor_MM8 actor;
    memzero(&actor);
    actor.monsterInfo.resistances[0] = 65000;
    actor.monsterInfo.resistances[9] = 75;
    actor.buffs[21].expireTime = 1000;
    actor.buffs[21].power = 3;
    actor.buffs[23].expireTime = 2000;

    Actor_MM7 converted;
    ActorExtraBuffs_MM8 extraBuffs;
    reconstruct(actor, &converted, &extraBuffs);
    EXPECT_EQ(extraBuffs[0].expireTime, 1000);
    EXPECT_EQ(extraBuffs[0].power, 3);
    EXPECT_EQ(extraBuffs[1].expireTime, 0);
    EXPECT_EQ(extraBuffs[2].expireTime, 2000);

    Actor_MM8 written;
    snapshot(converted, extraBuffs, &written);
    EXPECT_EQ(memcmp(&written, &actor, sizeof(actor)), 0);

    converted.monsterInfo.resAir = 201;
    EXPECT_THROW(snapshot(converted, extraBuffs, &written), Exception);
}

UNIT_TEST(MM8MapDeltas, ExistingNativeIndoorAndOutdoorCarriersKeepAllMapExtraTailBytes) {
    // No GOG fixture: the native wire already has this owner, including its Bits/Ceiling prefix.
    std::array<char, 24> tail;
    for (size_t index = 0; index < tail.size(); ++index)
        tail[index] = static_cast<char>(index * 53 + 0xA5);
    IndoorDelta_MM8 indoor{};
    indoor.weather.field_2F4 = tail;
    indoor.lastVisitTime = 0x100000123LL;
    indoor.mapNoteCount = 0;
    Blob inside;
    serialize(indoor, &inside);
    IndoorLocation_MM7 indoorBase{};
    IndoorDelta_MM8 indoorParsed;
    deserialize(inside, &indoorParsed, tags::context(indoorBase));
    EXPECT_EQ(indoorParsed.weather.field_2F4, tail);
    EXPECT_EQ(indoorParsed.lastVisitTime, 0x100000123LL);
    Blob insideAgain;
    serialize(indoorParsed, &insideAgain);
    EXPECT_EQ(insideAgain.str(), inside.str());

    OutdoorDelta_MM8 outdoor{};
    outdoor.weather.field_2F4 = tail;
    outdoor.lastVisitTime = 0x200000456LL;
    outdoor.mapNoteCount = 0;
    Blob outside;
    serialize(outdoor, &outside);
    const auto outdoorBase = std::make_unique<OutdoorLocation_MM7>();
    OutdoorDelta_MM8 outdoorParsed;
    deserialize(outside, &outdoorParsed, tags::context(*outdoorBase));
    EXPECT_EQ(outdoorParsed.weather.field_2F4, tail);
    EXPECT_EQ(outdoorParsed.lastVisitTime, 0x200000456LL);
    Blob outsideAgain;
    serialize(outdoorParsed, &outsideAgain);
    EXPECT_EQ(outsideAgain.str(), outside.str());
}
