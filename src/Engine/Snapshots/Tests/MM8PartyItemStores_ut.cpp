#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Party.h"
#include "Engine/Snapshots/MM8InventorySnapshot.h"
#include "Engine/Snapshots/MM8PartyItemStores.h"
#include "Engine/Snapshots/MM8PartyRecord.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static ItemId id(int value) { return static_cast<ItemId>(value); }

template<class Record>
static std::string bytesOf(const Record &record) {
    return std::string(reinterpret_cast<const char *>(record.bytes().data()), record.bytes().size());
}

static MM8PartyRecord patternedRecord(unsigned int seed = 3) {
    std::string bytes(MM8PartyRecord::byteSize, '\0');
    for (size_t i = 0; i < bytes.size(); ++i)
        bytes[i] = static_cast<char>((i * 73 + seed * 31 + (i >> 8)) & 0xFF);
    return MM8PartyRecord(Blob::fromString(std::move(bytes)));
}

static MM8InventoryContext context() {
    const std::array<MM8InventoryItemDefinition, 3> definitions = {{
        {{id(800), ITEM_TYPE_SINGLE_HANDED}, Sizei(1, 1)},
        {{id(802), ITEM_TYPE_POTION}, Sizei(2, 2)},
        {{id(187), ITEM_TYPE_GOLD}, Sizei(1, 1)},
    }};
    return MM8InventoryContext(definitions);
}

static MM8ItemRecord concrete(int number, unsigned int seed) {
    MM8ItemRecord result;
    result.setRawDword(MM8ItemDword::NUMBER, number);
    result.setRawDword(MM8ItemDword::ENCHANTMENT, number == 802 ? 0x87654321 : 24);
    result.setRawDword(MM8ItemDword::ENCHANTMENT_STRENGTH, 0xFEDCBA98);
    result.setRawDword(MM8ItemDword::SPECIAL_ENCHANTMENT, number == 187 ? 0xFEDCBA98 : 72);
    result.setRawDword(MM8ItemDword::CHARGES, 17);
    result.setRawDword(MM8ItemDword::FLAGS, 0x87654321);
    result.setRawByte(MM8ItemByte::BODY_SLOT, seed & 255);
    result.setRawByte(MM8ItemByte::MAX_CHARGES, 8);
    result.setRawByte(MM8ItemByte::OWNER, (seed + 51) & 255);
    result.setRawByte(MM8ItemByte::PADDING, (seed + 91) & 255);
    result.setExpirationBits(0xFEDCBA9876543210ULL);
    return result;
}

static MM8PartyRecord fixture() {
    MM8PartyRecord record = patternedRecord();
    auto fields = std::make_unique<MM8PartyItemStores>();
    readMM8PartyItemStores(record, fields.get());
    fields->cursor = concrete(187, 19);
    // Row0 intentionally retains arbitrary invalid item encodings and an unrepresentable runtime deadline.
    fields->shopRefreshTicks[0] = INT64_MIN;
    for (size_t row = 1; row < 53; ++row) {
        fields->shopRefreshTicks[row] = static_cast<int64_t>(row) * 100 - 200;
        for (size_t slot = 0; slot < 12; ++slot) {
            fields->normal[row][slot].setRawDword(MM8ItemDword::NUMBER, 0);
            fields->special[row][slot].setRawDword(MM8ItemDword::NUMBER, 0);
        }
        fields->normal[row][row % 12] = concrete(800, row);
        fields->special[row][11] = concrete(802, row + 53);
    }
    for (size_t row = 0; row < 34; ++row) {
        fields->guildRefreshTicks[row] = static_cast<int64_t>(row) * 100 - 100;
        for (size_t group = 0; group < 12; ++group) {
            for (MM8ItemRecord &item : fields->guild[row][group])
                item.setRawDword(MM8ItemDword::NUMBER, 0);
            fields->guild[row][group][11] = concrete(800, 12 * row + group);
        }
    }
    replaceMM8PartyItemStores(*fields, &record);
    return record;
}

static std::unique_ptr<Party> detachedParty() {
    auto party = std::make_unique<Party>();
    party->pCharacters.configureForTitle(GameTitle::MM8);
    party->mm8SpellBooksInGuilds.resize(34);
    party->playing_time = Time::fromTicks(250);
    return party;
}

static MM8PartyRecord capture(const Party &party, const MM8PartyRecord &original, const MM8InventoryContext &definitions) {
    MM8PartyRecord result = original;
    captureMM8PartyItemStores(party, original, definitions, &result);
    return result;
}

UNIT_TEST(MM8PartyItemStores, ArbitraryRawBytesAndFullSignedClocksRoundTripExactly) {
    for (unsigned int seed = 0; seed < 3; ++seed) {
        MM8PartyRecord record = patternedRecord(seed);
        const MM8PartyRecord retained = record;
        const std::string before = bytesOf(record);
        auto fields = std::make_unique<MM8PartyItemStores>();
        readMM8PartyItemStores(record, fields.get());
        replaceMM8PartyItemStores(*fields, &record);
        EXPECT_EQ(bytesOf(record), before);
        EXPECT_EQ(bytesOf(retained), before);
        fields->shopRefreshTicks[0] = INT64_MIN;
        fields->shopRefreshTicks[52] = INT64_MAX;
        fields->guildRefreshTicks[0] = -1;
        fields->guildRefreshTicks[33] = INT64_MIN;
        replaceMM8PartyItemStores(*fields, &record);
        readMM8PartyItemStores(record, fields.get());
        EXPECT_EQ(fields->shopRefreshTicks[0], INT64_MIN);
        EXPECT_EQ(fields->shopRefreshTicks[52], INT64_MAX);
        EXPECT_EQ(fields->guildRefreshTicks[0], -1);
        EXPECT_EQ(fields->guildRefreshTicks[33], INT64_MIN);
    }
}

UNIT_TEST(MM8PartyItemStores, PhysicalBoundaryReplacementChangesOnlySpecifiedBytes) {
    MM8PartyRecord record = patternedRecord(9);
    const MM8PartyRecord retained = record;
    std::string expected = bytesOf(record);
    auto fields = std::make_unique<MM8PartyItemStores>();
    readMM8PartyItemStores(record, fields.get());
    auto replace = [&expected](MM8ItemRecord *item, size_t offset, int seed) {
        *item = concrete(800, seed);
        expected.replace(offset, 36, bytesOf(*item));
    };
    replace(&fields->cursor, 0x5BBD4, 11);
    for (size_t row : {0, 1, 52})
        for (size_t slot : {0, 11}) {
            replace(&fields->normal[row][slot], 0x5BBFC + 36 * (12 * row + slot), row + slot);
            replace(&fields->special[row][slot], 0x6156C + 36 * (12 * row + slot), row + slot + 60);
        }
    for (size_t row : {0, 33})
        for (size_t group : {0, 8, 9, 11})
            for (size_t slot : {0, 11})
                replace(&fields->guild[row][group][slot], 0x66EDC + 36 * (144 * row + 12 * group + slot), row + group + slot);
    auto deadline = [&expected](int64_t *field, size_t offset, int64_t value) {
        *field = value;
        for (size_t byte = 0; byte < 8; ++byte)
            expected[offset + byte] = static_cast<char>((static_cast<uint64_t>(value) >> (8 * byte)) & 255);
    };
    deadline(&fields->shopRefreshTicks[0], 0x8C, INT64_MIN);
    deadline(&fields->shopRefreshTicks[1], 0x94, -1);
    deadline(&fields->shopRefreshTicks[52], 0x22C, INT64_MAX);
    deadline(&fields->guildRefreshTicks[0], 0x234, INT64_MAX);
    deadline(&fields->guildRefreshTicks[33], 0x33C, INT64_MIN);
    replaceMM8PartyItemStores(*fields, &record);
    EXPECT_EQ(bytesOf(record), expected);
    EXPECT_EQ(bytesOf(retained), bytesOf(patternedRecord(9)));
    // House53 is not extra storage: these address equalities expose its native aliases.
    EXPECT_EQ(0x5BBFC + 53 * 12 * 36, 0x6156C);
    EXPECT_EQ(0x6156C + 53 * 12 * 36, 0x66EDC);
    EXPECT_EQ(0x8C + 53 * 8, 0x234);
}

UNIT_TEST(MM8PartyItemStores, AllTwelveGuildGroupsAndOpaqueNullSeedsRoundTripWithoutObservers) {
    const auto definitions = context();
    const MM8PartyRecord original = fixture();
    auto party = detachedParty();
    party->height = 777;
    party->pCharacters.rosterAt(49).name = "separate owner";
    party->PartyTimes.guildNextRefreshTime[HOUSE_FIRST_MAGIC_GUILD] = Time::fromTicks(123);
    party->spellBooksInGuilds[HOUSE_FIRST_MAGIC_GUILD][11].itemId = id(42);
    applyMM8PartyItemStores(original, definitions, party.get());
    EXPECT_EQ(bytesOf(capture(*party, original, definitions)), bytesOf(original));
    EXPECT_EQ(party->height, 777);
    EXPECT_EQ(party->pCharacters.rosterAt(49).name, "separate owner");
    EXPECT_EQ(party->PartyTimes.guildNextRefreshTime[HOUSE_FIRST_MAGIC_GUILD].ticks(), 123);
    EXPECT_EQ(party->spellBooksInGuilds[HOUSE_FIRST_MAGIC_GUILD][11].itemId, id(42));
    EXPECT_EQ(party->PartyTimes.shopNextRefreshTime[HOUSE_FIRST_SHOP].ticks(), -100);
    EXPECT_EQ(party->mm8GuildNextRefreshTime[HOUSE_FIRST_MAGIC_GUILD].ticks(), -100);
    for (size_t row = 0; row < 34; ++row)
        for (size_t group = 0; group < 12; ++group) {
            EXPECT_EQ(party->mm8SpellBooksInGuilds[row][group][11].itemId, id(800));
            const Item &empty = party->mm8SpellBooksInGuilds[row][group][0];
            ASSERT_TRUE(empty.mm8RawRecord);
            EXPECT_EQ(empty.maxCharges, empty.mm8RawRecord->rawByte(MM8ItemByte::MAX_CHARGES));
        }
}

UNIT_TEST(MM8PartyItemStores, TransfersAndNativeResetCaptureCurrentItemOwnedBacking) {
    const auto definitions = context();
    const MM8PartyRecord original = fixture();
    auto party = detachedParty();
    applyMM8PartyItemStores(original, definitions, party.get());
    const MM8ItemRecord oldCursor = *party->pPickedItem.mm8RawRecord;
    const MM8ItemRecord oldStock = *party->standartItemsInShops[HOUSE_FIRST_SHOP][1].mm8RawRecord;
    std::swap(party->pPickedItem, party->standartItemsInShops[HOUSE_FIRST_SHOP][1]);
    party->pPickedItem.maxCharges = 16;
    party->pPickedItem.Reset();
    MM8ItemRecord vacated = oldStock;
    vacated.setRawByte(MM8ItemByte::MAX_CHARGES, 16);
    vacated.reset();
    MM8PartyRecord result = original;
    captureMM8PartyItemStores(*party, result, definitions, &result); // Aliased original/output.
    auto fields = std::make_unique<MM8PartyItemStores>();
    readMM8PartyItemStores(result, fields.get());
    EXPECT_EQ(bytesOf(fields->cursor), bytesOf(vacated));
    EXPECT_EQ(bytesOf(fields->normal[1][1]), bytesOf(oldCursor));
    auto expected = std::make_unique<MM8PartyItemStores>();
    readMM8PartyItemStores(original, expected.get());
    expected->cursor = vacated;
    expected->normal[1][1] = oldCursor;
    MM8PartyRecord expectedRecord = original;
    replaceMM8PartyItemStores(*expected, &expectedRecord);
    EXPECT_EQ(bytesOf(result), bytesOf(expectedRecord));
}

UNIT_TEST(MM8PartyItemStores, LateApplyLeafAndDeadlineRefusalsLeaveEveryStoreAndOtherPartyOwnersUnchanged) {
    const auto definitions = context();
    const MM8PartyRecord original = fixture();
    auto party = detachedParty();
    applyMM8PartyItemStores(original, definitions, party.get());
    party->pCharacters.rosterAt(49).name = "unchanged";
    const std::string before = bytesOf(capture(*party, original, definitions));
    for (int failure = 0; failure < 4; ++failure) {
        MM8PartyRecord malformed = original;
        auto fields = std::make_unique<MM8PartyItemStores>();
        readMM8PartyItemStores(malformed, fields.get());
        if (failure == 0)
            fields->guild[33][11][11].setRawDword(MM8ItemDword::NUMBER, UINT32_MAX);
        if (failure == 1)
            fields->guild[33][11][11].setRawDword(MM8ItemDword::ENCHANTMENT, 25);
        if (failure == 2)
            fields->guildRefreshTicks[33] = INT64_MAX;
        if (failure == 3)
            fields->guildRefreshTicks[33] = INT64_MIN;
        replaceMM8PartyItemStores(*fields, &malformed);
        EXPECT_THROW(applyMM8PartyItemStores(malformed, definitions, party.get()), Exception);
        EXPECT_EQ(bytesOf(capture(*party, original, definitions)), before);
        EXPECT_EQ(party->pCharacters.rosterAt(49).name, "unchanged");
    }
}

UNIT_TEST(MM8PartyItemStores, LateCaptureRefusesMissingBackingMarkersDirtyNullsAndUnsafeClocksAtomically) {
    const auto definitions = context();
    const MM8PartyRecord original = fixture();
    const std::string originalBytes = bytesOf(original);
    using Mutation = std::function<void(Party *)>;
    const std::vector<Mutation> mutations = {
        [](Party *p) { p->mm8SpellBooksInGuilds[33][11][11].mm8RawRecord.reset(); },
        [](Party *p) { p->mm8SpellBooksInGuilds[33][11][0].mm8RawRecord.reset(); },
        [](Party *p) { p->mm8SpellBooksInGuilds[33][11][0].itemId = id(-1); },
        [](Party *p) { p->mm8SpellBooksInGuilds[33][11][0].SetIdentified(); },
        [](Party *p) { p->mm8SpellBooksInGuilds[33][11][11].mm6RawRecord.emplace(); },
        [](Party *p) { p->mm8SpellBooksInGuilds[33][11][0].chestRerollSource = 1; },
        [](Party *p) { p->mm8SpellBooksInGuilds[33][11][11].maxCharges = 256; },
        [](Party *p) { p->mm8GuildNextRefreshTime[HOUSE_172] = Time::fromTicks(INT64_MAX); },
        [](Party *p) { p->mm8GuildNextRefreshTime[HOUSE_172] = Time::fromTicks(INT64_MIN); },
        [](Party *p) {
            p->playing_time = Time::fromDays(INT32_MAX);
            p->mm8GuildNextRefreshTime[HOUSE_172] = Time::fromTicks(-Time::fromDays(INT32_MAX).ticks());
        },
    };
    for (size_t i = 0; i < mutations.size(); ++i) {
        SCOPED_TRACE(i);
        auto party = detachedParty();
        applyMM8PartyItemStores(original, definitions, party.get());
        mutations[i](party.get());
        MM8PartyRecord destination = patternedRecord(17);
        const std::string before = bytesOf(destination);
        EXPECT_THROW(captureMM8PartyItemStores(*party, original, definitions, &destination), Exception);
        EXPECT_EQ(bytesOf(destination), before);
        EXPECT_EQ(bytesOf(original), originalBytes);
        MM8PartyRecord alias = original;
        EXPECT_THROW(captureMM8PartyItemStores(*party, alias, definitions, &alias), Exception);
        EXPECT_EQ(bytesOf(alias), originalBytes);
    }
}

UNIT_TEST(MM8PartyItemStores, WrongTitleGuildShapeAndPlayingTimeRefuseWithoutMutation) {
    const auto definitions = context();
    const MM8PartyRecord original = fixture();
    for (int failure = 0; failure < 3; ++failure) {
        auto party = detachedParty();
        if (failure == 0)
            party->pCharacters.configureForTitle(GameTitle::MM7);
        if (failure == 1)
            party->mm8SpellBooksInGuilds.resize(33);
        if (failure == 2)
            party->playing_time = Time::fromTicks(-1);
        party->pPickedItem.itemId = id(42);
        EXPECT_THROW(applyMM8PartyItemStores(original, definitions, party.get()), Exception);
        EXPECT_EQ(party->pPickedItem.itemId, id(42));
        MM8PartyRecord destination = original;
        EXPECT_THROW(captureMM8PartyItemStores(*party, original, definitions, &destination), Exception);
        EXPECT_EQ(bytesOf(destination), bytesOf(original));
    }
}

UNIT_TEST(MM8PartyItemStores, SignedDayEndpointsAdmitButOneDayBeyondOrUnsafeContextualDifferenceRefuses) {
    const auto definitions = context();
    const MM8PartyRecord original = fixture();
    auto fields = std::make_unique<MM8PartyItemStores>();
    readMM8PartyItemStores(original, fields.get());
    auto ticksAtDay = [](int64_t days) {
        // Round away from zero so conversion reaches the requested whole-day boundary.
        return days * 86400 * 128 / 30 + (days < 0 ? -1 : 1);
    };
    for (int64_t days : {static_cast<int64_t>(INT32_MIN), static_cast<int64_t>(INT32_MAX)}) {
        MM8PartyRecord boundary = original;
        fields->guildRefreshTicks[33] = ticksAtDay(days);
        replaceMM8PartyItemStores(*fields, &boundary);
        auto party = detachedParty();
        party->playing_time = Time();
        applyMM8PartyItemStores(boundary, definitions, party.get());
        EXPECT_EQ(party->mm8GuildNextRefreshTime[HOUSE_172].toDays(), days);
        EXPECT_EQ(bytesOf(capture(*party, boundary, definitions)), bytesOf(boundary));
        if (days == INT32_MIN) {
            // Each timestamp fits individually, but the sold-out UI's deadline-now duration would not fit.
            party->playing_time = Time::fromDays(1);
            MM8PartyRecord destination = original;
            EXPECT_THROW(captureMM8PartyItemStores(*party, boundary, definitions, &destination), Exception);
            EXPECT_EQ(bytesOf(destination), bytesOf(original));
            EXPECT_THROW(applyMM8PartyItemStores(boundary, definitions, party.get()), Exception);
            EXPECT_EQ(party->mm8GuildNextRefreshTime[HOUSE_172].ticks(), ticksAtDay(days));
        }
    }
    for (int64_t days : {static_cast<int64_t>(INT32_MIN) - 1, static_cast<int64_t>(INT32_MAX) + 1}) {
        MM8PartyRecord unsupported = original;
        fields->guildRefreshTicks[33] = ticksAtDay(days);
        replaceMM8PartyItemStores(*fields, &unsupported);
        auto party = detachedParty();
        party->playing_time = Time();
        applyMM8PartyItemStores(original, definitions, party.get());
        EXPECT_THROW(applyMM8PartyItemStores(unsupported, definitions, party.get()), Exception);
        EXPECT_EQ(bytesOf(capture(*party, original, definitions)), bytesOf(original));
    }
}
