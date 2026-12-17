#include <array>
#include <functional>
#include <string>
#include <utility>

#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8QuestMutationSource.h"
#include "Engine/Objects/Inventory.h"
#include "Engine/Snapshots/MM8CharacterRecord.h"
#include "Engine/Snapshots/MM8InventorySnapshot.h"

#include "Utility/Memory/Blob.h"

static Item questItem() {
    Item result;
    result.itemId = static_cast<ItemId>(539);
    result.maxCharges = 7;
    result.mm8RawRecord.emplace();
    result.mm8RawRecord->setRawDword(MM8ItemDword::NUMBER, 539);
    result.mm8RawRecord->setRawByte(MM8ItemByte::MAX_CHARGES, 7);
    result.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 91);
    return result;
}

static MM8InventoryContext questInventoryContext() {
    const std::array<MM8InventoryItemDefinition, 1> definitions = {{
        {{static_cast<ItemId>(539), ITEM_TYPE_SINGLE_HANDED}, Sizei(1, 1)},
    }};
    return MM8InventoryContext(definitions);
}

static CharacterInventory nativeEmptyInventory() {
    const MM8CharacterRecord empty;
    CharacterInventory result;
    applyMM8Inventory(empty, questInventoryContext(), &result);
    return result;
}

static bool sameCapturedInventory(const CharacterInventory &left, const CharacterInventory &right) {
    MM8CharacterRecord a, b;
    const MM8CharacterRecord original;
    const auto definitions = questInventoryContext();
    captureMM8Inventory(left, original, definitions, &a);
    captureMM8Inventory(right, original, definitions, &b);
    Blob aBytes, bBytes;
    serialize(a, &aBytes);
    serialize(b, &bBytes);
    return aBytes.str() == bBytes.str();
}

UNIT_TEST(MM8QuestMutationSource, FullCopiesAndOwnerPresenceAreDistinctFromAdmission) {
    Item item = questItem();
    item.mm6RawRecord.emplace(); // Foreign and MM8 owners can compare equal; this grants no title admission.
    EXPECT_TRUE(mm8::sameQuestItemSource(item, Item(item)));
    const Item noOwner;
    Item zeroOwner = noOwner;
    zeroOwner.mm8RawRecord.emplace();
    EXPECT_FALSE(mm8::sameQuestItemSource(noOwner, zeroOwner));
    zeroOwner.mm8RawRecord.reset();
    zeroOwner.mm6RawRecord.emplace();
    EXPECT_FALSE(mm8::sameQuestItemSource(noOwner, zeroOwner));

    const CharacterInventory unowned = CharacterInventory::forMM8();
    const CharacterInventory native = nativeEmptyInventory();
    EXPECT_EQ(unowned.size(), native.size());
    EXPECT_EQ(unowned.capacity(), native.capacity());
    EXPECT_EQ(unowned.allocationCapacity(), native.allocationCapacity());
    EXPECT_FALSE(mm8::sameQuestInventorySource(unowned, native));
    EXPECT_TRUE(mm8::sameQuestInventorySource(native, CharacterInventory(native)));
    EXPECT_FALSE(mm8::sameQuestInventorySource(native, CharacterInventory::forMM6()));
}

UNIT_TEST(MM8QuestMutationSource, DormantRuntimeItemEditsCannotBeLostByReplacingACopy) {
    const Item before = questItem();
    const std::array<std::function<void(Item &)>, 13> edits = {{
        [](Item &item) { item.itemId = ITEM_NULL; },
        [](Item &item) { item.potionPower = 10; },
        [](Item &item) { item.goldAmount = 123; },
        [](Item &item) { item.standardEnchantment = ATTRIBUTE_LUCK; },
        [](Item &item) { item.standardEnchantmentStrength = 8; },
        [](Item &item) { item.specialEnchantment = static_cast<ItemEnchantment>(1); },
        [](Item &item) { item.numCharges = 2; },
        [](Item &item) { item.maxCharges = 9; },
        [](Item &item) { item.flags = ITEM_IDENTIFIED; },
        [](Item &item) { item.lichJarCharacterIndex = 4; },
        [](Item &item) { item.enchantmentExpirationTime = Time::fromTicks(-1); },
        [](Item &item) { item.chestRerollSource = 255; },
        [](Item &item) { item.mm8RawRecord.reset(); },
    }};
    for (size_t index = 0; index < edits.size(); ++index) {
        SCOPED_TRACE(index);
        Item after = before;
        edits[index](after);
        EXPECT_FALSE(mm8::sameQuestItemSource(before, after));
        EXPECT_FALSE(mm8::sameQuestItemSource(after, before));
    }
    Item absent, zeroEnchantment;
    zeroEnchantment.standardEnchantment = static_cast<Attribute>(0);
    EXPECT_FALSE(mm8::sameQuestItemSource(absent, zeroEnchantment));
}

UNIT_TEST(MM8QuestMutationSource, EveryNativeAndForeignBackingByteParticipates) {
    Item before = questItem();
    before.mm6RawRecord.emplace();
    for (size_t index = 0; index < MM8ItemRecord::byteSize; ++index) {
        SCOPED_TRACE(index);
        Item after = before;
        std::string bytes(MM8ItemRecord::byteSize, '\0');
        const auto raw = before.mm8RawRecord->bytes();
        for (size_t byte = 0; byte < raw.size(); ++byte)
            bytes[byte] = static_cast<char>(raw[byte]);
        bytes[index] ^= 1;
        deserialize(Blob::fromString(std::move(bytes)), &*after.mm8RawRecord);
        EXPECT_FALSE(mm8::sameQuestItemSource(before, after));
    }
    for (size_t index = 0; index < before.mm6RawRecord->size(); ++index) {
        SCOPED_TRACE(index);
        Item after = before;
        (*after.mm6RawRecord)[index] ^= 1;
        EXPECT_FALSE(mm8::sameQuestItemSource(before, after));
    }
}

UNIT_TEST(MM8QuestMutationSource, VacantRuntimeMaximumIsNotCoveredByIdenticalNativeWireBytes) {
    CharacterInventory live = nativeEmptyInventory();
    const Item item = questItem();
    const auto entry = live.tryRestoreAt(125, Pointi(13, 8), item, {item.itemId, Sizei(1, 1)});
    ASSERT_TRUE(entry);
    Item *physicalSlot = &*entry;
    (void)live.take(entry); // Its object address remains the vacant physical slot, not a detached Item value.
    const CharacterInventory before = live;
    physicalSlot->maxCharges = 8;
    EXPECT_TRUE(sameCapturedInventory(before, live)); // Capture copies empty backing; it does not project this scalar.
    EXPECT_FALSE(mm8::sameQuestInventorySource(before, live));

    *physicalSlot = before.vacantItem(125);
    EXPECT_TRUE(mm8::sameQuestInventorySource(before, live));
    physicalSlot->mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 92);
    EXPECT_FALSE(mm8::sameQuestInventorySource(before, live));
    EXPECT_FALSE(sameCapturedInventory(before, live));
    physicalSlot->mm8RawRecord.reset();
    EXPECT_FALSE(mm8::sameQuestInventorySource(before, live));
}

UNIT_TEST(MM8QuestMutationSource, PhysicalIndexesGridFootprintsAndEquipmentAreSourceState) {
    CharacterInventory before = nativeEmptyInventory();
    const Item item = questItem();
    ASSERT_TRUE(before.tryRestoreAt(3, Pointi(2, 4), item, {item.itemId, Sizei(2, 1)}));
    ASSERT_TRUE(before.tryRestoreAt(125, static_cast<ItemSlot>(1), item, {item.itemId, Sizei(1, 1)}));
    EXPECT_TRUE(mm8::sameQuestInventorySource(before, CharacterInventory(before)));

    CharacterInventory moved = before;
    const Item movedItem = moved.take(moved.entry(3));
    ASSERT_TRUE(moved.tryRestoreAt(3, Pointi(3, 4), movedItem, {item.itemId, Sizei(2, 1)}));
    EXPECT_FALSE(mm8::sameQuestInventorySource(before, moved));

    moved = before;
    const Item reindexed = moved.take(moved.entry(3));
    ASSERT_TRUE(moved.tryRestoreAt(4, Pointi(2, 4), reindexed, {item.itemId, Sizei(2, 1)}));
    EXPECT_FALSE(mm8::sameQuestInventorySource(before, moved));

    moved = before;
    const Item equipped = moved.take(moved.entry(125));
    ASSERT_TRUE(moved.tryRestoreAt(125, static_cast<ItemSlot>(2), equipped, {item.itemId, Sizei(1, 1)}));
    EXPECT_FALSE(mm8::sameQuestInventorySource(before, moved));
    moved = before;
    moved.entry(125)->goldAmount = 1; // Unrelated dormant semantics must also invalidate the source snapshot.
    EXPECT_FALSE(mm8::sameQuestInventorySource(before, moved));
}
