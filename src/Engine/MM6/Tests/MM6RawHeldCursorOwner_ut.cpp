#include <cstdint>

#include "Testing/Unit/UnitTest.h"

#include "Engine/MM6/MM6RawHeldCursorOwner.h"

namespace {

mm6::ItemRecord28 item() {
    mm6::ItemRecord28 record;
    record.setWord(0, 17);
    record.setWord(4, 0x12345678);
    record.setWord(20, 0x87654321);
    record[24] = 0xa1;
    record[25] = 0xb2;
    record[26] = 0xc3;
    record[27] = 0xd4;
    return record;
}

} // namespace

UNIT_TEST(MM6RawHeldCursorOwner, FullSetAndPartialClearRetainAbsentTail) {
    auto fresh = mm6::freshRawHeldCursorOwner(GameTitle::MM6);
    ASSERT_TRUE(fresh);
    auto held = mm6::stageRawHeldCursorSet(*fresh, item(), GameTitle::MM6);
    ASSERT_TRUE(held);
    EXPECT_EQ(held->record, item());
    EXPECT_EQ(fresh->record.itemNumberRaw(), 0);
    const auto presentFields = mm6::captureRawHeldCursor(*held, GameTitle::MM6);
    ASSERT_TRUE(presentFields);
    EXPECT_TRUE(presentFields->present);
    EXPECT_EQ(mm6::stageRawHeldCursorFromFields(*presentFields, GameTitle::MM6), held);

    auto cleared = mm6::stageRawHeldCursorClear(*held, GameTitle::MM6);
    ASSERT_TRUE(cleared);
    for (int i = 0; i < 25; ++i)
        EXPECT_EQ(cleared->record[i], 0) << i;
    for (int i = 25; i < 28; ++i)
        EXPECT_EQ(cleared->record[i], held->record[i]) << i;
    const auto fields = mm6::captureRawHeldCursor(*cleared, GameTitle::MM6);
    ASSERT_TRUE(fields);
    EXPECT_FALSE(fields->present);
    EXPECT_EQ(fields->record, cleared->record);
    EXPECT_EQ(mm6::stageRawHeldCursorFromFields(*fields, GameTitle::MM6), cleared);
}

UNIT_TEST(MM6RawHeldCursorOwner, RejectsForeignTitleAndOccupiedOrInvalidOwner) {
    EXPECT_FALSE(mm6::freshRawHeldCursorOwner(GameTitle::MM7));
    auto fresh = mm6::freshRawHeldCursorOwner(GameTitle::MM6);
    ASSERT_TRUE(fresh);
    EXPECT_FALSE(mm6::stageRawHeldCursorSet(*fresh, item(), GameTitle::MM7));
    EXPECT_FALSE(mm6::stageRawHeldCursorClear(*fresh, GameTitle::MM7));
    EXPECT_FALSE(mm6::captureRawHeldCursor(*fresh, GameTitle::MM7));
    auto held = mm6::stageRawHeldCursorSet(*fresh, item(), GameTitle::MM6);
    ASSERT_TRUE(held);
    EXPECT_FALSE(mm6::stageRawHeldCursorSet(*held, item(), GameTitle::MM6));

    mm6::RawHeldCursorOwner unready = *fresh;
    unready.ready = false;
    EXPECT_FALSE(mm6::stageRawHeldCursorClear(unready, GameTitle::MM6));
    mm6::RawHeldCursorOwner wrongTitle = *fresh;
    wrongTitle.title = GameTitle::MM7;
    EXPECT_FALSE(mm6::stageRawHeldCursorSet(wrongTitle, item(), GameTitle::MM6));
    auto malformed = *fresh;
    malformed.record[20] = 1;
    EXPECT_FALSE(mm6::captureRawHeldCursor(malformed, GameTitle::MM6));
}

UNIT_TEST(MM6RawHeldCursorOwner, LateStagingFailureLeavesSourceUntouched) {
    auto fresh = mm6::freshRawHeldCursorOwner(GameTitle::MM6);
    ASSERT_TRUE(fresh);
    const mm6::RawHeldCursorOwner before = *fresh;
    auto pending = mm6::stageRawHeldCursorSet(*fresh, item(), GameTitle::MM6);
    ASSERT_TRUE(pending);

    mm6::RawHeldItemSaveFields malformed{false, item()};
    EXPECT_FALSE(mm6::stageRawHeldCursorFromFields(malformed, GameTitle::MM6));
    EXPECT_EQ(*fresh, before); // Caller has not published the staged owner.
    EXPECT_EQ(pending->record, item());

    mm6::ItemRecord28 invalidIncoming = item();
    invalidIncoming.setWord(0, 582);
    EXPECT_FALSE(mm6::stageRawHeldCursorSet(*fresh, invalidIncoming, GameTitle::MM6));
    EXPECT_EQ(*fresh, before);
}

UNIT_TEST(MM6RawHeldCursorOwner, LiveSyncFollowsCarriedRecordOnly) {
    // The live cursor and the raw HELD owner drifted apart on pickup and drop.
    auto owner = *mm6::freshRawHeldCursorOwner(GameTitle::MM6);
    Item carried;
    carried.itemId = static_cast<ItemId>(17);
    carried.mm6RawRecord = item();
    mm6::syncRawHeldCursorSet(&owner, carried, GameTitle::MM6);
    EXPECT_EQ(owner.record, item());

    Item other = carried;
    other.mm6RawRecord->setWord(0, 18);
    mm6::syncRawHeldCursorSet(&owner, other, GameTitle::MM6); // The cursor isn't empty.
    EXPECT_EQ(owner.record, item());

    mm6::syncRawHeldCursorClear(&owner, GameTitle::MM6);
    EXPECT_EQ(owner.record.itemNumberRaw(), 0);
    EXPECT_EQ(owner.record[24], 0);
    EXPECT_EQ(owner.record[27], 0xd4);

    Item uncarried;
    uncarried.itemId = static_cast<ItemId>(17);
    mm6::syncRawHeldCursorSet(&owner, uncarried, GameTitle::MM6);
    EXPECT_EQ(owner.record.itemNumberRaw(), 0);

    mm6::RawHeldCursorOwner unready;
    mm6::syncRawHeldCursorSet(&unready, carried, GameTitle::MM6);
    mm6::syncRawHeldCursorClear(&unready, GameTitle::MM6);
    EXPECT_EQ(unready, mm6::RawHeldCursorOwner{});
}


UNIT_TEST(MM6RawHeldCursorOwner, ExplicitImportedRingKeepsCursorIdentity) {
    auto empty = *mm6::freshRawHeldCursorOwner(GameTitle::MM6);
    mm6::ItemRecord28 ring;
    ring.setWord(0, 581);
    ring.setWord(20, 1);
    auto held = mm6::stageRawHeldCursorSet(empty, ring, GameTitle::MM6);
    ASSERT_TRUE(held);
    auto fields = mm6::captureRawHeldCursor(*held, GameTitle::MM6);
    ASSERT_TRUE(fields);
    mm6::SaveContainer container;
    container.sections.push_back(mm6::encodeRawHeldItemSection(*fields, GameTitle::MM6));
    EXPECT_EQ(mm6::decodeRawHeldItemSection(mm6::decodeSaveContainer(mm6::encodeSaveContainer(container)), GameTitle::MM6), *fields);
    EXPECT_TRUE(mm6::stageRawHeldCursorClear(*held, GameTitle::MM6));
}
