#include <array>
#include <algorithm>
#include <bit>
#include <limits>
#include <memory>
#include <string>
#include <utility>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Party.h"
#include "Engine/Snapshots/MM8PartyFieldProjection.h"
#include "Engine/Snapshots/MM8FreshPartyCapture.h"
#include "Engine/Snapshots/MM8ExtendedRoster.h"
#include "Engine/Snapshots/MM8CharacterBuffs.h"
#include "Engine/Snapshots/MM8CharacterResistances.h"
#include "Engine/Snapshots/MM8CharacterUsage.h"
#include "Engine/Snapshots/MM8PartyGlobals.h"
#include "Engine/Snapshots/MM8PartyBuffs.h"
#include "Engine/Snapshots/MM8PartyContinuation.h"
#include "Engine/Snapshots/MM8PartyItemStores.h"
#include "Engine/Snapshots/MM8CharacterPresentation.h"
#include "Engine/Snapshots/MM8CharacterBeacons.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static std::string bytesOf(const MM8PartyRecord &record) {
    return std::string(reinterpret_cast<const char *>(record.bytes().data()), record.bytes().size());
}

static mm8::PortraitRules portraitRules() {
    mm8::PortraitRules result{};
    for (size_t i = 0; i < result.sexes.size(); ++i)
        result.sexes[i] = i % 2 ? SEX_FEMALE : SEX_MALE;
    for (size_t i = 0; i < result.stems.size(); ++i)
        result.stems[i] = "synthetic-face-" + std::to_string(i);
    return result;
}

static MM8PartyRecord nativeFixture() {
    // Synthetic native-shaped bytes, never a fabricated native new game or campaign-compatibility fixture.
    MM8PartyRecord record(Blob::fromString(std::string(MM8PartyRecord::byteSize, '\xA5')));
    for (int index = 0; index < 50; ++index) {
        MM8CharacterRecord character;
        character.setName("Synthetic" + std::to_string(index));
        character.setBiography("Independent native record " + std::to_string(index));
        character.setClassType(CLASS_MM8_KNIGHT);
        character.setExperience(index * 123);
        character.setHealth(index + 1);
        character.setMana(index + 2);
        character.setBaseLevel(index + 1);
        character.setRosterReceiptBit(400 + index);
        character.setAwardBit(index + 1, true);
        character.setAwardBit(512, true);
        character.setPlayerEventBit(512 - index, true);
        character.setBaseAttribute(ATTRIBUTE_SPEED, 100 + index);
        character.setBaseAttribute(ATTRIBUTE_ACCURACY, 200 + index);
        character.setConditionTicks(0, 100 + index);
        character.setRecoveryTicks(60000 + index);
        character.setFace(index % 28);
        character.setVoice((index + 1) % 28); // Deliberately a different sex: native default sex follows the face.
        character.setPreviousFace((index + 2) % 28);
        character.setPreviousVoice((index + 3) % 28);
        MM8CharacterResistances resistances;
        for (int slot = 0; slot < 11; ++slot) {
            resistances.base[slot] = 100 * slot + index;
            resistances.bonus[slot] = 200 * slot + index;
        }
        resistances.base[4] = 65535; // Unmapped native words stay opaque to the runtime bridge.
        resistances.bonus[4] = 65534;
        replaceMM8CharacterResistances(resistances, &character);
        MM8CharacterBuffs buffs;
        for (int slot = 0; slot < 27; ++slot) {
            buffs.buffs[slot].expireTimeTicks = 1000 + 27 * index + slot;
            buffs.buffs[slot].power = 65535 - slot;
            buffs.buffs[slot].mastery = slot % 5;
        }
        replaceMM8CharacterBuffs(buffs, &character);
        MM8CharacterUsage usage;
        for (size_t slot = 0; slot < 7; ++slot)
            usage.pureStatPotionUsed[slot] = (index + slot) % 2;
        usage.divineInterventionCasts = index + 5;
        usage.armageddonCasts = index + 7;
        replaceMM8CharacterUsage(usage, &character);
        Blob bytes;
        serialize(character, &bytes);
        std::string opaque(bytes.str());
        opaque[0x1D26] = static_cast<char>(0xA5); // Unmapped native tail must survive every composed field group.
        deserialize(Blob::fromString(std::move(opaque)), &character);
        record.replaceCharacter(index, character);
    }
    constexpr std::array<int, 5> members = {0, 49, 7, 12, 28};
    record.setActiveRosterIndexes(members);
    MM8PartyGlobals globals;
    globals.playingTimeTicks = Time::fromHours(9).ticks();
    globals.position = {123, -456, 789};
    globals.gold = 200;
    globals.food = 7;
    globals.questBits.set(512);
    globals.autonoteBits.set(300);
    replaceMM8PartyGlobals(globals, &record);
    // Only synthetic fixtures initialize the complete native-shaped store group. Production requires source backing.
    auto stores = std::make_unique<MM8PartyItemStores>();
    const auto oldStores = std::make_unique<MM8PartyItemStores>();
    readMM8PartyItemStores(record, oldStores.get());
    stores->normal[0] = oldStores->normal[0];
    stores->special[0] = oldStores->special[0];
    stores->shopRefreshTicks[0] = oldStores->shopRefreshTicks[0];
    replaceMM8PartyItemStores(*stores, &record);
    MM8PartyContinuation continuation;
    const auto opaqueContinuation = readMM8PartyContinuation(record);
    continuation.standingFacet = opaqueContinuation.standingFacet;
    continuation.banTicks[0] = opaqueContinuation.banTicks[0];
    continuation.lastRegenerationTicks = globals.playingTimeTicks;
    replaceMM8PartyContinuation(continuation, &record);
    replaceMM8PartyBuffs(MM8PartyBuffs(), &record);
    return record;
}

static MM8InventoryContext inventoryContext() {
    const std::array<MM8InventoryItemDefinition, 3> definitions = {{
        {{ITEM_CRUDE_LONGSWORD, ITEM_TYPE_SINGLE_HANDED}, Sizei(2, 1)},
        {{ITEM_ELVEN_SABER, ITEM_TYPE_SINGLE_HANDED}, Sizei(2, 1)},
        {{static_cast<ItemId>(802), ITEM_TYPE_MISC}, Sizei(1, 1)}
    }};
    return MM8InventoryContext(definitions);
}

static MM8ItemRecord inventoryItem(ItemId id, int owner, int body = 0) {
    MM8ItemRecord result;
    result.setRawDword(MM8ItemDword::NUMBER, std::to_underlying(id));
    result.setRawDword(MM8ItemDword::FLAGS, 1);
    result.setRawByte(MM8ItemByte::BODY_SLOT, body);
    result.setRawByte(MM8ItemByte::MAX_CHARGES, 8);
    result.setRawByte(MM8ItemByte::OWNER, owner);
    result.setRawByte(MM8ItemByte::PADDING, 0xA5);
    return result;
}

static MM8PartyRecord nativeInventoryFixture() {
    MM8PartyRecord record = nativeFixture();
    for (int index = 0; index < 50; ++index) {
        auto character = record.character(index);
        character.replaceRawItem(0, inventoryItem(ITEM_CRUDE_LONGSWORD, 37 + index));
        character.setRawInventoryCell(0, 1);
        character.setRawInventoryCell(1, -1);
        character.replaceRawItem(7, inventoryItem(ITEM_ELVEN_SABER, 37 + index, 2));
        character.setRawEquipmentLink(1, 8);
        character.replaceRawItem(125, inventoryItem(static_cast<ItemId>(802), 37 + index));
        character.setRawInventoryCell(125, 126);
        MM8ItemRecord vacant;
        vacant.setRawByte(MM8ItemByte::MAX_CHARGES, 100 + index);
        vacant.setRawByte(MM8ItemByte::PADDING, 199);
        character.replaceRawItem(33, vacant);
        // Extra physical storage is retained without assigning it an ordinary runtime inventory slot.
        vacant.setRawByte(MM8ItemByte::OWNER, 222);
        character.replaceRawItem(137, vacant);
        record.replaceCharacter(index, character);
    }
    return record;
}

UNIT_TEST(MM8PartyFieldProjection, AllFiftyRecordsAndNonadjacentOrderRoundTripWithoutPublishing) {
    const MM8PartyRecord original = nativeFixture();
    MM8PartyFieldProjection projected(original, portraitRules(), MM8InventoryContext({}));
    const Party &party = projected.party();
    EXPECT_EQ(party.pCharacters.gameTitle(), GameTitle::MM8);
    EXPECT_EQ(party.pCharacters.rosterSize(), 50);
    ASSERT_EQ(party.pCharacters.size(), 5);
    EXPECT_FALSE(party.hasActiveCharacter());
    for (int index = 0; index < 50; ++index) {
        EXPECT_EQ(party.pCharacters.rosterAt(index).name, "Synthetic" + std::to_string(index));
        EXPECT_EQ(party.pCharacters.rosterAt(index).health, index + 1);
        EXPECT_EQ(party.pCharacters.rosterAt(index).mm8RosterReceiptBit, 400 + index);
        EXPECT_TRUE(party.pCharacters.rosterAt(index)._achievedAwardsBits[static_cast<AwardId>(index + 1)]);
        EXPECT_TRUE(party.pCharacters.rosterAt(index)._achievedAwardsBits[static_cast<AwardId>(512)]);
        EXPECT_TRUE(party.pCharacters.rosterAt(index)._characterEventBits[512 - index]);
        EXPECT_EQ(party.pCharacters.rosterAt(index)._stats[ATTRIBUTE_SPEED], 100 + index);
        EXPECT_EQ(party.pCharacters.rosterAt(index)._stats[ATTRIBUTE_ACCURACY], 200 + index);
        EXPECT_EQ(party.pCharacters.rosterAt(index).conditions.get(CONDITION_CURSED).ticks(), 100 + index);
        EXPECT_EQ(party.pCharacters.rosterAt(index).timeToRecovery.ticks(), 60000 + index);
        EXPECT_EQ(party.pCharacters.rosterAt(index).uCurrentFace, index % 28);
        EXPECT_EQ(party.pCharacters.rosterAt(index).uVoiceID, (index + 1) % 28);
        EXPECT_EQ(party.pCharacters.rosterAt(index).uSex, index % 2 ? SEX_FEMALE : SEX_MALE);
        EXPECT_EQ(party.pCharacters.rosterAt(index).sResSpiritBase, 600 + index);
        EXPECT_EQ(party.pCharacters.rosterAt(index).sResBodyBase, 800 + index);
        EXPECT_EQ(party.pCharacters.rosterAt(index).sResSpiritBonus, 1200 + index);
        EXPECT_EQ(party.pCharacters.rosterAt(index).sResPhysicalBase, 0);
        const SpellBuff &mistform = party.pCharacters.rosterAt(index).mm8CharacterBuffs[CHARACTER_BUFF_MM8_MISTFORM];
        EXPECT_EQ(mistform.expireTime.ticks(), 1026 + 27 * index);
        EXPECT_EQ(mistform.power, 65509);
        EXPECT_EQ(mistform.caster, 0);
        EXPECT_EQ(party.pCharacters.rosterAt(index)._pureStatPotionUsed[ATTRIBUTE_LUCK], index % 2 != 0);
        EXPECT_EQ(party.pCharacters.rosterAt(index)._pureStatPotionUsed[ATTRIBUTE_SPEED], (index + 1) % 2 != 0);
        EXPECT_EQ(party.pCharacters.rosterAt(index).uNumDivineInterventionCastsThisDay, index + 5);
        EXPECT_EQ(party.pCharacters.rosterAt(index).uNumArmageddonCasts, index + 7);
    }
    EXPECT_EQ(party.pCharacters.rosterIdAt(1), 49);
    EXPECT_EQ(party.uCurrentYear, 1172);
    EXPECT_TRUE(party.hasAutonote(300));
    EXPECT_EQ(bytesOf(projected.capture()), bytesOf(original));
    EXPECT_EQ(bytesOf(projected.originalBacking()), bytesOf(original));
}

UNIT_TEST(MM8PartyFieldProjection, EditsAndReorderingRetainInactiveProgressionAndOpaqueBytes) {
    const MM8PartyRecord original = nativeFixture();
    MM8PartyFieldProjection projected(original, portraitRules(), MM8InventoryContext({}));
    projected.party().pCharacters.rosterAt(49).health = 400;
    projected.party().pCharacters.rosterAt(20).mm8Biography = "Changed while inactive";
    projected.party().uNumGold = 1234;
    constexpr std::array<size_t, 3> members = {0, 7, 49};
    projected.party().pCharacters.setActiveRosterIds(members);
    MM8PartyRecord expected = original;
    auto character = expected.character(49);
    character.setHealth(400);
    expected.replaceCharacter(49, character);
    character = expected.character(20);
    character.setBiography("Changed while inactive");
    expected.replaceCharacter(20, character);
    auto globals = readMM8PartyGlobals(expected);
    globals.gold = 1234;
    replaceMM8PartyGlobals(globals, &expected);
    constexpr std::array<int, 3> nativeMembers = {0, 7, 49};
    expected.setActiveRosterIndexes(nativeMembers);
    EXPECT_EQ(bytesOf(projected.capture()), bytesOf(expected));
    EXPECT_EQ(bytesOf(projected.originalBacking()), bytesOf(original));
}

UNIT_TEST(MM8PartyFieldProjection, LateRecordRefusalPreservesOriginalBackingAndCaptureDestination) {
    const MM8PartyRecord original = nativeFixture();
    for (int failingRecord : {48, 49}) { // Both a late inactive record and the last active record must be checked.
        SCOPED_TRACE(failingRecord);
        MM8PartyFieldProjection projected(original, portraitRules(), MM8InventoryContext({}));
        projected.party().pCharacters.rosterAt(0).health = 1234;
        projected.party().pCharacters.rosterAt(failingRecord).experience = std::numeric_limits<uint64_t>::max();
        MM8PartyRecord destination = original;
        EXPECT_THROW(destination = projected.capture(), Exception);
        EXPECT_EQ(bytesOf(destination), bytesOf(original));
        EXPECT_EQ(bytesOf(projected.originalBacking()), bytesOf(original));
        EXPECT_EQ(projected.party().pCharacters.rosterAt(0).health, 1234);
        MM8PartyRecord invalid = original;
        auto last = invalid.character(failingRecord);
        last.setExperience(-1);
        invalid.replaceCharacter(failingRecord, last);
        const std::string before = bytesOf(invalid);
        EXPECT_THROW(MM8PartyFieldProjection(invalid, portraitRules(), MM8InventoryContext({})), Exception);
        EXPECT_EQ(bytesOf(invalid), before);
    }
}

UNIT_TEST(MM8PartyFieldProjection, EmptyOrWrongTitleStateCannotBecomeANativeCapture) {
    MM8PartyRecord original = nativeFixture();
    MM8PartyFieldProjection projected(original, portraitRules(), MM8InventoryContext({}));
    projected.party().pCharacters.setActiveRosterIds({});
    EXPECT_THROW(projected.capture(), Exception);
    projected.party().pCharacters.configureForTitle(GameTitle::MM7);
    EXPECT_THROW(projected.capture(), Exception);
    original.setActiveRosterIndexes({});
    EXPECT_THROW(MM8PartyFieldProjection(original, portraitRules(), MM8InventoryContext({})), Exception);
}

UNIT_TEST(MM8PartyFieldProjection, AllFiftyInventoriesUseOwnedDefinitionsAndRetainPhysicalIdentity) {
    const MM8PartyRecord original = nativeInventoryFixture();
    auto context = inventoryContext();
    MM8PartyFieldProjection projected(original, portraitRules(), context);
    context = MM8InventoryContext({}); // The projection must own its definition snapshot.
    for (int index = 0; index < 50; ++index) {
        const auto &inventory = projected.party().pCharacters.rosterAt(index).inventory;
        EXPECT_EQ(inventory.size(), 3);
        ASSERT_TRUE(inventory.entry(0));
        EXPECT_EQ(inventory.entry(0).geometry(), Recti(0, 0, 2, 1));
        EXPECT_EQ(inventory.entry(ITEM_SLOT_MAIN_HAND).index(), 7);
        ASSERT_TRUE(inventory.entry(125));
        EXPECT_EQ(inventory.entry(125)->itemId, static_cast<ItemId>(802));
        EXPECT_EQ(inventory.entry(125).geometry(), Recti(13, 8, 1, 1));
    }
    EXPECT_EQ(bytesOf(projected.capture()), bytesOf(original));
    EXPECT_EQ(bytesOf(projected.originalBacking()), bytesOf(original));
}

UNIT_TEST(MM8PartyFieldProjection, InactiveTransferAndReorderingPreserveItemsAndCurrentVacatedBytes) {
    const MM8PartyRecord original = nativeInventoryFixture();
    MM8PartyFieldProjection projected(original, portraitRules(), inventoryContext());
    auto &source = projected.party().pCharacters.rosterAt(20).inventory;
    auto &target = projected.party().pCharacters.rosterAt(49).inventory;
    source.entry(0)->maxCharges = 77;
    Item transferred = source.take(source.entry(0));
    ASSERT_TRUE(target.tryAdd(Pointi(3, 0), transferred, InventoryItemGeometry{transferred.itemId, Sizei(2, 1)}));
    EXPECT_EQ(target.entry(Pointi(3, 0)).index(), 1);
    constexpr std::array<size_t, 3> members = {0, 20, 49};
    projected.party().pCharacters.setActiveRosterIds(members);

    MM8PartyRecord expected = original;
    auto character = expected.character(20);
    MM8ItemRecord sourceItem = character.rawItem(0);
    sourceItem.setRawByte(MM8ItemByte::MAX_CHARGES, 77);
    sourceItem.reset();
    character.replaceRawItem(0, sourceItem);
    character.setRawInventoryCell(0, 0);
    character.setRawInventoryCell(1, 0);
    expected.replaceCharacter(20, character);
    character = expected.character(49);
    MM8ItemRecord targetItem = original.character(20).rawItem(0);
    targetItem.setRawByte(MM8ItemByte::MAX_CHARGES, 77);
    character.replaceRawItem(1, targetItem);
    character.setRawInventoryCell(3, 2);
    character.setRawInventoryCell(4, -4);
    expected.replaceCharacter(49, character);
    constexpr std::array<int, 3> nativeMembers = {0, 20, 49};
    expected.setActiveRosterIndexes(nativeMembers);
    EXPECT_EQ(bytesOf(projected.capture()), bytesOf(expected));
    EXPECT_EQ(bytesOf(projected.originalBacking()), bytesOf(original));
}

UNIT_TEST(MM8PartyFieldProjection, UnsupportedLateInactiveInventoryCannotPublishPartialCapture) {
    const MM8PartyRecord original = nativeInventoryFixture();
    MM8PartyFieldProjection projected(original, portraitRules(), inventoryContext());
    projected.party().pCharacters.rosterAt(0).health = 12345;
    projected.party().pCharacters.rosterAt(48).inventory.entry(125)->maxCharges = 256;
    MM8PartyRecord output = original;
    EXPECT_THROW(output = projected.capture(), Exception);
    EXPECT_EQ(bytesOf(output), bytesOf(original));
    EXPECT_EQ(bytesOf(projected.originalBacking()), bytesOf(original));
    EXPECT_EQ(projected.party().pCharacters.rosterAt(0).health, 12345);

    MM8PartyRecord invalid = original;
    auto character = invalid.character(48);
    character.replaceRawItem(30, inventoryItem(ITEM_CRUDE_LONGSWORD, 85)); // Nonempty unreferenced physical record.
    invalid.replaceCharacter(48, character);
    const std::string before = bytesOf(invalid);
    EXPECT_THROW(MM8PartyFieldProjection(invalid, portraitRules(), inventoryContext()), Exception);
    EXPECT_EQ(bytesOf(invalid), before);
}

UNIT_TEST(MM8PartyFieldProjection, InactiveResistanceAndPersonalBuffEditsPreserveOriginalRecordOwners) {
    const MM8PartyRecord original = nativeFixture();
    MM8PartyFieldProjection projected(original, portraitRules(), MM8InventoryContext({}));
    Character &inactive = projected.party().pCharacters.rosterAt(48);
    inactive.sResSpiritBase = std::bit_cast<int16_t>(uint16_t(65535));
    inactive.sResBodyBase = 12345;
    inactive.mm8CharacterBuffs[CHARACTER_BUFF_MM8_MISTFORM].power = 65535;
    inactive._pureStatPotionUsed[ATTRIBUTE_MIGHT] = true;
    inactive.uNumArmageddonCasts = 127;
    MM8PartyRecord expected = original;
    auto character = expected.character(48);
    auto resistances = readMM8CharacterResistances(character);
    resistances.base[6] = 65535;
    resistances.base[8] = 12345;
    replaceMM8CharacterResistances(resistances, &character);
    auto buffs = readMM8CharacterBuffs(character);
    buffs.buffs[26].power = 65535;
    replaceMM8CharacterBuffs(buffs, &character);
    auto usage = readMM8CharacterUsage(character);
    usage.pureStatPotionUsed[6] = 1;
    usage.armageddonCasts = 127;
    replaceMM8CharacterUsage(usage, &character);
    expected.replaceCharacter(48, character);
    EXPECT_EQ(bytesOf(projected.capture()), bytesOf(expected));
    EXPECT_EQ(bytesOf(projected.originalBacking()), bytesOf(original));
}

UNIT_TEST(MM8PartyFieldProjection, LateInactiveFieldRefusalsDoNotPublishEarlierEdits) {
    const MM8PartyRecord original = nativeFixture();
    for (int failure : {1, 2}) {
        SCOPED_TRACE(failure);
        MM8PartyFieldProjection projected(original, portraitRules(), MM8InventoryContext({}));
        projected.party().pCharacters.rosterAt(0).health = 12345;
        Character &inactive = projected.party().pCharacters.rosterAt(48);
        if (failure == 1)
            inactive.mm8CharacterBuffs[CHARACTER_BUFF_MM8_MISTFORM].caster = 1;
        else if constexpr (std::numeric_limits<char>::is_signed)
            inactive.uNumArmageddonCasts = static_cast<char>(-1);
        else
            inactive.mm8CharacterBuffs[CHARACTER_BUFF_MM8_MISTFORM].caster = 1;
        MM8PartyRecord output = original;
        EXPECT_THROW(output = projected.capture(), Exception);
        EXPECT_EQ(bytesOf(output), bytesOf(original));
        EXPECT_EQ(bytesOf(projected.originalBacking()), bytesOf(original));
        EXPECT_EQ(projected.party().pCharacters.rosterAt(0).health, 12345);

        MM8PartyRecord invalid = original;
        auto character = invalid.character(48);
        if (failure == 1) {
            auto buffs = readMM8CharacterBuffs(character);
            buffs.buffs[26].flags = 1;
            replaceMM8CharacterBuffs(buffs, &character);
        } else if (failure == 2) {
            auto usage = readMM8CharacterUsage(character);
            usage.pureStatPotionUsed[6] = 2;
            replaceMM8CharacterUsage(usage, &character);
        }
        invalid.replaceCharacter(48, character);
        const std::string before = bytesOf(invalid);
        EXPECT_THROW(MM8PartyFieldProjection(invalid, portraitRules(), MM8InventoryContext({})), Exception);
        EXPECT_EQ(bytesOf(invalid), before);
    }
}

UNIT_TEST(MM8PartyFieldProjection, CursorAndAllPhysicalStockGroupsComposeWithInactiveInventory) {
    MM8PartyRecord original = nativeInventoryFixture();
    auto stores = std::make_unique<MM8PartyItemStores>();
    readMM8PartyItemStores(original, stores.get());
    stores->cursor = inventoryItem(ITEM_CRUDE_LONGSWORD, 201, 7);
    stores->normal[1][0] = inventoryItem(ITEM_ELVEN_SABER, 202);
    stores->special[52][11] = inventoryItem(static_cast<ItemId>(802), 203);
    for (size_t house = 0; house < stores->guild.size(); ++house) {
        for (size_t group = 0; group < stores->guild[house].size(); ++group)
            stores->guild[house][group][11] = inventoryItem(static_cast<ItemId>(802), 1 + house + group);
        stores->guildRefreshTicks[house] = Time::fromDays(10 + house).ticks();
    }
    stores->shopRefreshTicks[52] = -100; // An expired deadline is retained, never refreshed by decoding.
    replaceMM8PartyItemStores(*stores, &original);
    MM8PartyFieldProjection projected(original, portraitRules(), inventoryContext());
    EXPECT_EQ(bytesOf(projected.capture()), bytesOf(original));
    ASSERT_EQ(projected.party().mm8SpellBooksInGuilds.size(), 34);
    ASSERT_EQ(projected.party().mm8SpellBooksInGuilds[33].size(), 12);
    EXPECT_EQ(projected.party().mm8SpellBooksInGuilds[33][11][11].itemId, static_cast<ItemId>(802));
    auto &inactive = projected.party().pCharacters.rosterAt(20).inventory;
    const Item transferred = projected.party().pPickedItem;
    ASSERT_TRUE(inactive.tryAdd(Pointi(3, 0), transferred, InventoryItemGeometry{transferred.itemId, Sizei(2, 1)}));
    projected.party().pPickedItem.Reset();
    // Current owner metadata, including the nonzero BODY byte, follows the item into an inactive character.
    auto character = original.character(20);
    character.replaceRawItem(1, stores->cursor);
    character.setRawInventoryCell(3, 2);
    character.setRawInventoryCell(4, -4);
    MM8PartyRecord expected = original;
    expected.replaceCharacter(20, character);
    stores->cursor.reset();
    replaceMM8PartyItemStores(*stores, &expected);
    EXPECT_EQ(bytesOf(projected.capture()), bytesOf(expected));
    EXPECT_EQ(bytesOf(projected.originalBacking()), bytesOf(original));
}

UNIT_TEST(MM8PartyFieldProjection, LastHiddenStockRefusalCannotPublishEarlierCharacterOrGlobalEdits) {
    const MM8PartyRecord original = nativeInventoryFixture();
    MM8PartyFieldProjection projected(original, portraitRules(), inventoryContext());
    projected.party().pCharacters.rosterAt(0).health = 12345;
    projected.party().uNumGold = 54321;
    // Concrete items need their own native source. A raw-absent late item cannot borrow destination backing.
    projected.party().mm8SpellBooksInGuilds[33][11][11].itemId = static_cast<ItemId>(802);
    projected.party().mm8SpellBooksInGuilds[33][11][11].mm8RawRecord.reset();
    MM8PartyRecord output = original;
    EXPECT_THROW(output = projected.capture(), Exception);
    EXPECT_EQ(bytesOf(output), bytesOf(original));
    EXPECT_EQ(bytesOf(projected.originalBacking()), bytesOf(original));
    EXPECT_EQ(projected.party().pCharacters.rosterAt(0).health, 12345);
    EXPECT_EQ(projected.party().uNumGold, 54321);
}

UNIT_TEST(MM8PartyFieldProjection, ContinuationEditsComposeWithInactiveCharacterAndStockOwners) {
    const MM8PartyRecord original = nativeInventoryFixture();
    MM8PartyFieldProjection projected(original, portraitRules(), inventoryContext());
    Party &party = projected.party();
    party._viewYaw = 123;
    party._viewPitch = -45;
    party.velocity = Vec3f(-100, 200, -300);
    party.sPartySavedFlightZ = 1500;
    party.uFallStartZ = -123;
    party.bFlying = true;
    party.mm8GeneratedArtifacts[42] = true;
    party.PartyTimes.shopBanTimes[HOUSE_LAST_SHOP] = Time::fromTicks(-10);
    party.PartyTimes.CounterEventValues[9] = party.GetPlayingTime();
    party.pCharacters.rosterAt(48).health = 777;
    party.mm8SpellBooksInGuilds[33][11][11].maxCharges = 17;
    MM8PartyRecord expected = original;
    auto character = expected.character(48);
    character.setHealth(777);
    expected.replaceCharacter(48, character);
    auto fields = readMM8PartyContinuation(expected);
    fields.yaw = 123;
    fields.pitch = -45;
    fields.velocity = {-100, 200, -300};
    fields.stableFlightZ = 1500;
    fields.fallStartZ = -123;
    fields.flying = 1;
    fields.artifacts[42] = 1;
    fields.banTicks[52] = -10;
    fields.counterTicks[9] = party.GetPlayingTime().ticks();
    replaceMM8PartyContinuation(fields, &expected);
    const auto stores = std::make_unique<MM8PartyItemStores>();
    readMM8PartyItemStores(expected, stores.get());
    stores->guild[33][11][11].setRawByte(MM8ItemByte::MAX_CHARGES, 17);
    replaceMM8PartyItemStores(*stores, &expected);
    EXPECT_EQ(bytesOf(projected.capture()), bytesOf(expected));
    EXPECT_EQ(bytesOf(projected.originalBacking()), bytesOf(original));
}

UNIT_TEST(MM8PartyFieldProjection, LateContinuationRefusalDoesNotPublishCharacterOrGlobalEdits) {
    const MM8PartyRecord original = nativeInventoryFixture();
    MM8PartyFieldProjection projected(original, portraitRules(), inventoryContext());
    projected.party().pCharacters.rosterAt(48).health = 777;
    projected.party().uNumGold = 999;
    projected.party().PartyTimes._s_times[19] = Time::fromTicks(-1);
    MM8PartyRecord destination = original;
    EXPECT_THROW(destination = projected.capture(), Exception);
    EXPECT_EQ(bytesOf(destination), bytesOf(original));
    EXPECT_EQ(bytesOf(projected.originalBacking()), bytesOf(original));
    MM8PartyRecord invalid = original;
    auto fields = readMM8PartyContinuation(invalid);
    fields.specialDateTicks[19] = -1;
    replaceMM8PartyContinuation(fields, &invalid);
    EXPECT_THROW(MM8PartyFieldProjection(invalid, portraitRules(), inventoryContext()), Exception);
}

UNIT_TEST(MM8PartyFieldProjection, PartyBuffsRetainInactiveRosterSourcesAndOwnedOverlayHandles) {
    MM8PartyRecord original = nativeInventoryFixture();
    MM8PartyBuffs fields;
    for (size_t index = 0; index < fields.buffs.size(); ++index) {
        auto &buff = fields.buffs[index];
        buff.expireTimeTicks = 1000 + index;
        buff.power = 65000 + index;
        buff.mastery = index % 5;
        buff.overlayId = 50 - index;
        buff.caster = 49; // Retained roster48 is inactive, independent of the active order.
        buff.flags = index % 2;
    }
    replaceMM8PartyBuffs(fields, &original);
    MM8PartyFieldProjection projected(original, portraitRules(), inventoryContext());
    EXPECT_EQ(projected.party().pPartyBuffs[PARTY_BUFF_FLY].caster, 48);
    EXPECT_EQ(projected.party().pPartyBuffs[PARTY_BUFF_TORCHLIGHT].overlayId, 34);
    EXPECT_EQ(bytesOf(projected.capture()), bytesOf(original));
    projected.party().pPartyBuffs[PARTY_BUFF_WIZARD_EYE].power = 7;
    projected.party().pCharacters.rosterAt(48).health = 777;
    auto expected = original;
    fields.buffs[19].power = 7;
    replaceMM8PartyBuffs(fields, &expected);
    auto character = expected.character(48);
    character.setHealth(777);
    expected.replaceCharacter(48, character);
    EXPECT_EQ(bytesOf(projected.capture()), bytesOf(expected));
    projected.party().pPartyBuffs[PARTY_BUFF_WIZARD_EYE].overlayId = 51;
    auto destination = original;
    EXPECT_THROW(destination = projected.capture(), Exception);
    EXPECT_EQ(bytesOf(destination), bytesOf(original));
}

UNIT_TEST(MM8PartyFieldProjection, AllFiftyPersonalLifecycleStatesCaptureWithoutLosingDormantOrOpaqueFields) {
    auto original = std::make_unique<MM8PartyRecord>(nativeFixture());
    for (int roster = 0; roster < 50; ++roster) {
        auto record = original->character(roster);
        auto fields = readMM8CharacterBuffs(record);
        fields.buffs[6].overlayId = roster == 49 ? 65535 : 51 + roster;
        replaceMM8CharacterBuffs(fields, &record);
        original->replaceCharacter(roster, record);
    }
    const std::string originalBytes = bytesOf(*original);
    auto projection = std::make_unique<MM8PartyFieldProjection>(*original, portraitRules(), inventoryContext());
    auto expected = std::make_unique<MM8PartyRecord>(*original);
    for (int roster = 0; roster < 50; ++roster) {
        Character &character = projection->party().pCharacters.rosterAt(roster);
        // Directly form the exact generic Reset signature without releasing global overlays in this detached test.
        character.pCharacterBuffs[CHARACTER_BUFF_BLESS] = SpellBuff();
        SpellBuff &expired = character.mm8CharacterBuffs[CHARACTER_BUFF_MM8_MISTFORM];
        expired.expireTime = Time::fromTicks(-1);
        expired.power = 0;
        expired.skillMastery = MASTERY_NONE;
        expired.overlayId = 0;
        // Native time0 can retain dormant payload. It must not be mistaken for the exact cleared Reset signature.
        character.pCharacterBuffs[CHARACTER_BUFF_HAMMERHANDS].expireTime = Time();
        auto record = expected->character(roster);
        auto fields = readMM8CharacterBuffs(record);
        fields.buffs[1] = {};
        fields.buffs[26] = {};
        fields.buffs[6].expireTimeTicks = 0;
        replaceMM8CharacterBuffs(fields, &record);
        expected->replaceCharacter(roster, record);
    }
    auto captured = std::make_unique<MM8PartyRecord>(projection->capture());
    EXPECT_EQ(bytesOf(*captured), bytesOf(*expected));
    EXPECT_EQ(projection->party().pCharacters.rosterAt(49).mm8CharacterBuffs[CHARACTER_BUFF_MM8_MISTFORM].expireTime.ticks(), -1);
    const std::string destination = bytesOf(*captured);
    projection->party().pCharacters.rosterAt(0).health = 777;
    // A partial expiry signature in the final inactive record cannot publish the earlier character change.
    projection->party().pCharacters.rosterAt(48).mm8CharacterBuffs[CHARACTER_BUFF_MM8_MISTFORM].power = 1;
    EXPECT_THROW(*captured = projection->capture(), Exception);
    EXPECT_EQ(bytesOf(*captured), destination);
    EXPECT_EQ(bytesOf(*original), originalBytes);
}

UNIT_TEST(MM8PartyFieldProjection, AllFiftyPresentationAndBeaconOwnersRoundTripWithCopiedResourceBindings) {
    auto original = std::make_unique<MM8PartyRecord>(nativeFixture());
    const std::array<MM8PresentationExpression, 6> expressions = {{{0, PORTRAIT_INVALID}, {1, PORTRAIT_NORMAL},
        {21, PORTRAIT_TALK}, {22, PORTRAIT_MOUTH_OPEN_WIDE}, {23, PORTRAIT_MOUTH_OPEN_A}, {24, PORTRAIT_MOUTH_OPEN_O}}};
    const std::array<MM8PresentationTalkFrame, 4> frames = {{{21, PORTRAIT_TALK, 64_ticks, 64_ticks},
        {22, PORTRAIT_MOUTH_OPEN_WIDE, 64_ticks, 64_ticks}, {23, PORTRAIT_MOUTH_OPEN_A, 64_ticks, 64_ticks},
        {24, PORTRAIT_MOUTH_OPEN_O, 64_ticks, 64_ticks}}};
    const MM8CharacterPresentationContext presentation(GameTitle::MM8, expressions, frames);
    const std::array<MM8BeaconMapBinding, 2> maps = {{{10, "alpha.blv", static_cast<MapId>(7)}, {2, "zeta.odm", static_cast<MapId>(3)}}};
    const MM8BeaconContext beacons(GameTitle::MM8, 30, maps);
    std::array<MM8BeaconPreviews, 50> previews;
    for (int roster = 0; roster < 50; ++roster) {
        auto record = original->character(roster);
        MM8CharacterPresentation fields;
        fields.expression = roster % 2 ? 21 : 1;
        fields.elapsed = 65535 - roster;
        fields.duration = 65534 - roster;
        fields.cachedTexture = roster % 56;
        fields.talkFrame = 21 + roster % 4;
        fields.talkElapsed = roster;
        replaceMM8CharacterPresentation(fields, &record);
        MM8CharacterBeacons slots;
        for (int slot = 0; slot < 5; ++slot) {
            auto &beacon = slots.beacons[slot];
            beacon.expireTimeTicks = 1000 + roster * 5 + slot;
            beacon.position = {roster, slot, -100};
            beacon.yaw = -100 - roster;
            beacon.pitch = 100 + slot;
            beacon.unknown = 65535 - slot;
            beacon.mapIndex = slot % 2 ? 2 : 10;
        }
        replaceMM8CharacterBeacons(slots, &record);
        original->replaceCharacter(roster, record);
        previews[roster].characterIdentity = "mm8:roster-" + std::to_string(roster);
    }
    auto projection = std::make_unique<MM8PartyFieldProjection>(*original, portraitRules(), inventoryContext(), presentation, beacons, previews);
    auto captured = std::make_unique<MM8PartyRecord>(projection->capture());
    EXPECT_EQ(bytesOf(*captured), bytesOf(*original));
    for (int roster = 0; roster < 50; ++roster) {
        const Character &character = projection->party().pCharacters.rosterAt(roster);
        EXPECT_EQ(character.talkAnimation.captureState().elapsed, Duration::fromTicks(roster));
        ASSERT_TRUE(character.vBeacons[4].has_value());
        EXPECT_EQ(character.vBeacons[4]->unknown, 65531);
        EXPECT_EQ(character.vBeacons[4]->mapId, static_cast<MapId>(7));
        EXPECT_EQ(character.vBeacons[4]->_partyPos, Vec3f(roster, 4, -100));
    }
    projection->party().pCharacters.rosterAt(0).health = 777;
    projection->party().pCharacters.rosterAt(48).portraitTimeLength = 65536_ticks;
    const auto before = bytesOf(*captured);
    EXPECT_THROW(*captured = projection->capture(), Exception);
    EXPECT_EQ(bytesOf(*captured), before);
    previews[49].characterIdentity = "custom:another-character";
    EXPECT_THROW(MM8PartyFieldProjection(*original, portraitRules(), inventoryContext(), presentation, beacons, previews), Exception);
}

UNIT_TEST(MM8PartyFieldProjection, EmptyNativeCoreRequiresExplicitExtendedOwnerPolicyAndRoundTripsAllFiftyBodies) {
    auto original = nativeInventoryFixture();
    original.setActiveRosterIndexes({});
    EXPECT_THROW(MM8PartyFieldProjection(original, portraitRules(), inventoryContext()), Exception);
    MM8PartyFieldProjection core(original, portraitRules(), inventoryContext(), true);
    EXPECT_TRUE(core.party().pCharacters.empty());
    EXPECT_EQ(core.party().pCharacters.rosterSize(), 50);
    EXPECT_EQ(core.party().pCharacters.rosterAt(49).name, original.character(49).name());
    EXPECT_EQ(bytesOf(core.capture()), bytesOf(original));
    core.party().pCharacters.rosterAt(49).health = 777;
    const auto captured = core.capture();
    EXPECT_EQ(captured.character(49).health(), 777);
    EXPECT_TRUE(captured.activeRosterIndexes().empty());
    EXPECT_EQ(bytesOf(core.originalBacking()), bytesOf(original));
}

static void appendSyntheticCoreExtras(Party *party) {
    std::array<Character, 3> bodies;
    std::array<MM8ForkCharacterBinding, 3> bindings;
    for (size_t i = 0; i < bodies.size(); ++i) {
        bodies[i] = party->pCharacters.rosterAt(i);
        bodies[i].mm8RosterReceiptBit = 0;
        bodies[i].name = "Extra" + std::to_string(i);
        bindings[i] = {"test:extra-" + std::to_string(i), "test:definition", 3, 50 + i};
    }
    const std::array<uint8_t, 3> paid = {0, 1, 0};
    party->pCharacters = party->pCharacters.withMM8AdditionalCharacters(bodies, bindings, paid);
}

UNIT_TEST(MM8PartyFieldProjection, NativeCoreViewPreservesFiftyBodiesAndNativeOrderWithoutChangingFullSource) {
    const auto original = nativeInventoryFixture();
    MM8PartyFieldProjection projection(original, portraitRules(), inventoryContext());
    Party &party = projection.party();
    appendSyntheticCoreExtras(&party);
    party.pCharacters.setActiveRosterIds(std::array<size_t, 5>{50, 49, 51, 0, 52});
    party.setActiveCharacterIndex(3);
    party.pCharacters.rosterAt(51).architectAlchemyTraining = true;
    EXPECT_THROW(makeMM8NativePartyCoreView(party), Exception); // Existing API cannot discard extra bodies silently.
    const auto fork = captureMM8ForkState(party, MM8ForkContext(GameTitle::MM8, party.pCharacters.mm8Bindings()));
    EXPECT_EQ(fork.characters.size(), 53);
    const auto trained = std::ranges::find(fork.characters, "test:extra-1", &MM8ForkCharacterState::instanceId);
    ASSERT_NE(trained, fork.characters.end());
    EXPECT_TRUE(trained->architectAlchemyTraining);
    const auto core = makeMM8NativePartyCoreView(party, true);
    ASSERT_EQ(core->pCharacters.rosterSize(), 50);
    ASSERT_EQ(core->pCharacters.size(), 2);
    EXPECT_EQ(core->pCharacters.rosterIdAt(0), 49);
    EXPECT_EQ(core->pCharacters.rosterIdAt(1), 0);
    EXPECT_FALSE(core->hasActiveCharacter());
    for (int index = 0; index < 50; ++index) {
        EXPECT_EQ(core->pCharacters.rosterAt(index).name, party.pCharacters.rosterAt(index).name);
        EXPECT_EQ(core->pCharacters.rosterAt(index).health, party.pCharacters.rosterAt(index).health);
        EXPECT_NE(&core->pCharacters.rosterAt(index), &party.pCharacters.rosterAt(index));
    }
    EXPECT_EQ(party.pCharacters.rosterSize(), 53);
    EXPECT_EQ(party.pCharacters.rosterIdAt(0), 50);
    EXPECT_EQ(party.activeCharacterIndex(), 3);
    party.pCharacters.setActiveRosterIds(std::array<size_t, 2>{52, 50});
    EXPECT_TRUE(makeMM8NativePartyCoreView(party, true)->pCharacters.empty());
    EXPECT_THROW(makeMM8NativePartyCoreView(party), Exception);
    party.pCharacters.rosterAt(52).uNumFireSpikeCasts = 1;
    EXPECT_THROW(makeMM8NativePartyCoreView(party, true), Exception); // Omitted extra runtime fields still preflight.
}

UNIT_TEST(MM8PartyFieldProjection, NativeCoreOnlyReplacesProvenCustomCasterAndMetadataRoles) {
    MM8PartyFieldProjection projection(nativeInventoryFixture(), portraitRules(), inventoryContext());
    Party &party = projection.party();
    appendSyntheticCoreExtras(&party);
    for (int slot = 0; slot < 20; ++slot) {
        auto &buff = party.pPartyBuffs[static_cast<PartyBuff>(slot)];
        buff.caster = 51;
        buff.power = slot == 3 || slot == 5 || slot == 19 ? 52 : 65432;
        buff.overlayId = slot == 7 || slot == 10 || slot == 18 || slot == 3 || slot == 5 || slot == 19 ? 17 : 53;
    }
    const auto core = makeMM8NativePartyCoreView(party, true);
    for (int slot = 0; slot < 20; ++slot) {
        const auto key = static_cast<PartyBuff>(slot);
        const auto role = mm8ExtendedBuffMetadataRole(key);
        const auto &original = party.pPartyBuffs[key];
        const auto &buff = core->pPartyBuffs[key];
        EXPECT_EQ(buff.caster, -1);
        EXPECT_EQ(original.caster, 51);
        EXPECT_EQ(buff.power, role == MM8BuffMetadataRole::POWER ? 0 : 65432);
        EXPECT_EQ(buff.overlayId, role == MM8BuffMetadataRole::OVERLAY ? 0 : 17);
        EXPECT_EQ(buff.expireTime, original.expireTime);
    }
    party.pPartyBuffs[PARTY_BUFF_FLY].caster = 49;
    party.pPartyBuffs[PARTY_BUFF_WIZARD_EYE].power = 50;
    party.pPartyBuffs[PARTY_BUFF_TORCHLIGHT].overlayId = 50;
    const auto native = makeMM8NativePartyCoreView(party, true);
    EXPECT_EQ(native->pPartyBuffs[PARTY_BUFF_FLY].caster, 49);
    EXPECT_EQ(native->pPartyBuffs[PARTY_BUFF_WIZARD_EYE].power, 50);
    EXPECT_EQ(native->pPartyBuffs[PARTY_BUFF_TORCHLIGHT].overlayId, 50);
    for (int field = 0; field < 3; ++field) {
        auto invalid = std::make_unique<Party>(party);
        if (field == 0)
            invalid->pPartyBuffs[PARTY_BUFF_FLY].caster = 53;
        else if (field == 1)
            invalid->pPartyBuffs[PARTY_BUFF_WIZARD_EYE].power = 54;
        else
            invalid->pPartyBuffs[PARTY_BUFF_TORCHLIGHT].overlayId = 54;
        EXPECT_THROW(makeMM8NativePartyCoreView(*invalid, true), Exception);
    }
}

UNIT_TEST(MM8PartyFieldProjection, ActiveAndInactiveFormsRequireCompleteOwnershipBeforeNativeCapture) {
    const auto original = nativeFixture();
    for (int roster : {0, 48, 49}) {
        auto projected = std::make_unique<MM8PartyFieldProjection>(original, portraitRules(), MM8InventoryContext({}));
        projected->party().pCharacters.rosterAt(0).health = 999;
        auto &character = projected->party().pCharacters.rosterAt(roster);
        character.mm8ClassForm = mm8::ClassFormRef{"test:unowned-form", 7};
        EXPECT_THROW(requireMM8SupportedPartyState(projected->party()), Exception);
        MM8PartyRecord output = original;
        EXPECT_THROW(output = projected->capture(), Exception);
        EXPECT_EQ(bytesOf(output), bytesOf(original));
        EXPECT_EQ(bytesOf(projected->originalBacking()), bytesOf(original));
        EXPECT_EQ(character.mm8ClassForm, (mm8::ClassFormRef{"test:unowned-form", 7}));
        EXPECT_EQ(projected->party().pCharacters.rosterAt(0).health, 999);
    }
}

UNIT_TEST(MM8PartyFieldProjection, NativeCoreNeutralizesOnlyTypedBoonAdditionalOverlayProvenance) {
    MM8PartyFieldProjection projection(nativeInventoryFixture(), portraitRules(), inventoryContext());
    Party &party = projection.party();
    appendSyntheticCoreExtras(&party);
    for (PartyBuff key : {PARTY_BUFF_FEATHER_FALL, PARTY_BUFF_WIZARD_EYE}) {
        auto &buff = party.pPartyBuffs[key];
        buff.expireTime = Time::fromHours(12);
        buff.skillMastery = MASTERY_EXPERT;
        buff.overlayId = 53;
        buff.isGM = true;
    }
    const auto core = makeMM8NativePartyCoreView(party, true);
    for (PartyBuff key : {PARTY_BUFF_FEATHER_FALL, PARTY_BUFF_WIZARD_EYE}) {
        EXPECT_EQ(core->pPartyBuffs[key].overlayId, 0);
        EXPECT_EQ(party.pPartyBuffs[key].overlayId, 53);
        EXPECT_EQ(core->pPartyBuffs[key].skillMastery, MASTERY_EXPERT);
        EXPECT_EQ(core->pPartyBuffs[key].power, 0);
        EXPECT_TRUE(core->pPartyBuffs[key].isGM);
    }
    party.pPartyBuffs[PARTY_BUFF_WIZARD_EYE].overlayId = 50;
    EXPECT_EQ(makeMM8NativePartyCoreView(party, true)->pPartyBuffs[PARTY_BUFF_WIZARD_EYE].overlayId, 50);
    party.pPartyBuffs[PARTY_BUFF_WIZARD_EYE].overlayId = 53;
    party.pPartyBuffs[PARTY_BUFF_WIZARD_EYE].caster = 51;
    const auto foreign = makeMM8NativePartyCoreView(party, true);
    EXPECT_EQ(foreign->pPartyBuffs[PARTY_BUFF_WIZARD_EYE].caster, -1);
    EXPECT_EQ(foreign->pPartyBuffs[PARTY_BUFF_WIZARD_EYE].overlayId, 53); // Neutralizing caster must not invent a producer shape.
}
