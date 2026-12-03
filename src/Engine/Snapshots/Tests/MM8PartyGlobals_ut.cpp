#include <array>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Party.h"
#include "Engine/MM8/MM8Currency.h"
#include "Engine/Snapshots/MM8PartyGlobals.h"
#include "Engine/Snapshots/MM8PartyRecord.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static std::string bytesOf(const MM8PartyRecord &record) {
    return std::string(reinterpret_cast<const char *>(record.bytes().data()), record.bytes().size());
}

static MM8PartyRecord patternedRecord(unsigned int seed) {
    std::string bytes(MM8PartyRecord::byteSize, '\0');
    for (size_t i = 0; i < bytes.size(); ++i)
        bytes[i] = static_cast<char>((i * 73 + seed * 31 + (i >> 8)) & 0xFF);
    return MM8PartyRecord(Blob::fromString(std::move(bytes)));
}

static MM8PartyGlobals runtimeFields() {
    MM8PartyGlobals result;
    result.playingTimeTicks = Time(17, 23, 6, 3, 2, 4, 2).ticks();
    result.position = {-2147483648LL, 16777216, -123};
    result.food = -123;
    result.gold = INT32_MAX;
    result.bankGold = 123456;
    result.deaths = 456;
    result.prisonTerms = 789;
    result.bountiesCollected = 91;
    result.daysWithoutRest = 255;
    for (int bit : {1, 8, 9, 300, 512})
        result.questBits.set(bit);
    for (int bit : {1, 8, 9, 295, 300})
        result.autonoteBits.set(bit);
    result.arcomageWins = {1, 0, 1, 0, 1, 1, 0, 0, 1, 0, 1};
    result.fine = INT32_MIN;
    result.totalArcomageWins = 1000000;
    result.totalArcomageLosses = 12345;
    return result;
}

static std::unique_ptr<Party> nativeParty() {
    auto party = std::make_unique<Party>();
    party->pCharacters.configureForTitle(GameTitle::MM8);
    applyMM8PartyGlobals(runtimeFields(), party.get());
    return party;
}

UNIT_TEST(MM8PartyGlobals, RawProjectionPreservesArbitraryPatternsAndSharedOriginalBacking) {
    for (unsigned int seed = 0; seed < 4; ++seed) {
        SCOPED_TRACE(seed);
        MM8PartyRecord record = patternedRecord(seed);
        const MM8PartyRecord retained = record;
        const std::string original = bytesOf(record);
        const MM8PartyGlobals fields = readMM8PartyGlobals(record);
        replaceMM8PartyGlobals(fields, &record);
        EXPECT_EQ(bytesOf(record), original);
        EXPECT_EQ(bytesOf(retained), original);
    }
    for (char value : {'\0', static_cast<char>(0xFF), static_cast<char>(0x80)}) {
        MM8PartyRecord record(Blob::fromString(std::string(MM8PartyRecord::byteSize, value)));
        const std::string original = bytesOf(record);
        replaceMM8PartyGlobals(readMM8PartyGlobals(record), &record);
        EXPECT_EQ(bytesOf(record), original);
    }
}

UNIT_TEST(MM8PartyGlobals, NativeWidthsEndianAndBitOrderChangeOnlyTheAuditedBytes) {
    MM8PartyRecord record = patternedRecord(13);
    const MM8PartyRecord retained = record;
    const std::string original = bytesOf(record);
    MM8PartyGlobals fields;
    fields.playingTimeTicks = INT64_MIN;
    fields.position = {INT32_MIN, INT32_MAX, 0x12345678};
    fields.food = INT32_MIN;
    fields.gold = UINT32_MAX;
    fields.bankGold = 0x87654321;
    fields.deaths = 0x80000000;
    fields.prisonTerms = 0xFEDCBA98;
    fields.bountiesCollected = UINT32_MAX;
    fields.daysWithoutRest = 255;
    for (int bit : {1, 8, 9, 512})
        fields.questBits.set(bit);
    for (int bit : {1, 8, 9, 300})
        fields.autonoteBits.set(bit);
    fields.arcomageWins.fill(255);
    fields.fine = INT32_MAX;
    fields.totalArcomageWins = INT32_MIN;
    fields.totalArcomageLosses = INT32_MAX;
    replaceMM8PartyGlobals(fields, &record);
    EXPECT_EQ(readMM8PartyGlobals(record), fields);
    EXPECT_EQ(bytesOf(retained), original);
    const std::string changed = bytesOf(record);
    EXPECT_EQ(static_cast<unsigned char>(changed[0x2C + 7]), 0x80);
    EXPECT_EQ(static_cast<unsigned char>(changed[0x6C4 + 8]), 0x78);
    EXPECT_EQ(static_cast<unsigned char>(changed[0x6C4 + 11]), 0x12);
    EXPECT_EQ(static_cast<unsigned char>(changed[0x744 + 4]), 0x21);
    EXPECT_EQ(static_cast<unsigned char>(changed[0x744 + 7]), 0x87);
    EXPECT_EQ(static_cast<unsigned char>(changed[0x77F]), 0x81);
    EXPECT_EQ(static_cast<unsigned char>(changed[0x780]), 0x80);
    EXPECT_EQ(static_cast<unsigned char>(changed[0x77F + 63]), 0x01);
    EXPECT_EQ(static_cast<unsigned char>(changed[0x818]), 0x81);
    EXPECT_EQ(static_cast<unsigned char>(changed[0x819]), 0x80);
    EXPECT_EQ(static_cast<unsigned char>(changed[0x818 + 37]) & 0xF0, 0x10);
    EXPECT_EQ(static_cast<unsigned char>(changed[0x818 + 37]) & 0x0F, static_cast<unsigned char>(original[0x818 + 37]) & 0x0F);

    std::vector<bool> owned(MM8PartyRecord::byteSize);
    for (const auto &[offset, width] : std::array<std::pair<size_t, size_t>, 11>{{
             {0x2C, 8}, {0x6C4, 12}, {0x738, 4}, {0x744, 12}, {0x754, 8},
             {0x77E, 1}, {0x77F, 64}, {0x7BF, 11}, {0x818, 38}, {0x92064, 4}, {0x890, 8}}})
        for (size_t i = 0; i < width; ++i)
            owned[offset + i] = true;
    for (size_t i = 0; i < owned.size(); ++i)
        if (!owned[i])
            ASSERT_EQ(changed[i], original[i]) << i;
}

UNIT_TEST(MM8PartyGlobals, RawWidthRefusalsLeaveOriginalAndDestinationUnchanged) {
    using Mutation = std::function<void(MM8PartyGlobals *)>;
    std::vector<Mutation> mutations;
    for (size_t axis = 0; axis < 3; ++axis) {
        mutations.push_back([axis](auto *f) { f->position[axis] = static_cast<int64_t>(INT32_MIN) - 1; });
        mutations.push_back([axis](auto *f) { f->position[axis] = static_cast<int64_t>(INT32_MAX) + 1; });
    }
    mutations.push_back([](auto *f) { f->food = static_cast<int64_t>(INT32_MIN) - 1; });
    mutations.push_back([](auto *f) { f->food = static_cast<int64_t>(INT32_MAX) + 1; });
    mutations.push_back([](auto *f) { f->fine = static_cast<int64_t>(INT32_MIN) - 1; });
    mutations.push_back([](auto *f) { f->fine = static_cast<int64_t>(INT32_MAX) + 1; });
    for (auto member : {&MM8PartyGlobals::gold, &MM8PartyGlobals::bankGold, &MM8PartyGlobals::deaths,
                        &MM8PartyGlobals::prisonTerms, &MM8PartyGlobals::bountiesCollected})
        mutations.push_back([member](auto *f) { f->*member = static_cast<uint64_t>(UINT32_MAX) + 1; });
    for (auto member : {&MM8PartyGlobals::totalArcomageWins, &MM8PartyGlobals::totalArcomageLosses}) {
        mutations.push_back([member](auto *f) { f->*member = static_cast<int64_t>(INT32_MIN) - 1; });
        mutations.push_back([member](auto *f) { f->*member = static_cast<int64_t>(INT32_MAX) + 1; });
    }
    mutations.push_back([](auto *f) { f->daysWithoutRest = 256; });
    for (size_t i = 0; i < mutations.size(); ++i) {
        SCOPED_TRACE(i);
        MM8PartyRecord destination = patternedRecord(42);
        const MM8PartyRecord retained = destination;
        const std::string original = bytesOf(destination);
        MM8PartyGlobals fields = readMM8PartyGlobals(destination);
        mutations[i](&fields);
        EXPECT_THROW(replaceMM8PartyGlobals(fields, &destination), Exception);
        EXPECT_EQ(bytesOf(destination), original);
        EXPECT_EQ(bytesOf(retained), original);
    }
}

UNIT_TEST(MM8PartyGlobals, RuntimeProjectionCapturesExactlyAndDerivesMM8CalendarWithoutGlobalEpoch) {
    auto party = nativeParty();
    party->height = 222;
    party->velocity = Vec3f(1, 2, 3);
    party->pCharacters.rosterAt(49).name = "untouched roster";
    party->last_regenerated = Time::fromTicks(333);
    party->_autonoteBits.set(8);
    party->pArcomageWins.fill(true);
    const MM8PartyGlobals fields = runtimeFields();
    const int oldEpoch = gameStartingYear;
    gameStartingYear = 1168;
    applyMM8PartyGlobals(fields, party.get());
    gameStartingYear = oldEpoch;
    EXPECT_EQ(captureMM8PartyGlobals(*party), fields);
    const CivilTime expected = Time::fromTicks(fields.playingTimeTicks).toCivilTime(1172);
    EXPECT_EQ(party->uCurrentYear, expected.year);
    EXPECT_EQ(party->uCurrentMonth, expected.month - 1);
    EXPECT_EQ(party->uCurrentMonthWeek, expected.week - 1);
    EXPECT_EQ(party->uCurrentDayOfMonth, expected.day - 1);
    EXPECT_EQ(party->uCurrentHour, expected.hour);
    EXPECT_EQ(party->uCurrentMinute, expected.minute);
    EXPECT_EQ(party->uCurrentTimeSecond, expected.second);
    EXPECT_EQ(party->height, 222);
    EXPECT_EQ(party->velocity, Vec3f(1, 2, 3));
    EXPECT_EQ(party->pCharacters.rosterAt(49).name, "untouched roster");
    EXPECT_EQ(party->last_regenerated, Time::fromTicks(333));
    EXPECT_TRUE(party->_autonoteBits[8]);
    for (bool win : party->pArcomageWins)
        EXPECT_TRUE(win);
    MM8PartyRecord backing = patternedRecord(99);
    replaceMM8PartyGlobals(captureMM8PartyGlobals(*party), &backing);
    EXPECT_EQ(readMM8PartyGlobals(backing), fields);
}

UNIT_TEST(MM8PartyGlobals, UnsupportedRuntimeFieldsRefuseBeforeAnyPartyMutation) {
    using Mutation = std::function<void(MM8PartyGlobals *)>;
    std::vector<Mutation> mutations = {
        [](auto *f) { f->playingTimeTicks = -1; },
        [](auto *f) { f->playingTimeTicks = INT64_MAX; },
        [](auto *f) { f->playingTimeTicks = (static_cast<int64_t>(INT32_MAX) + 1) * 86400 * 128 / 30 + 1; },
        [](auto *f) { f->position[0] = 16777217; },
        [](auto *f) { f->position[1] = INT32_MAX; },
        [](auto *f) { f->position[2] = static_cast<int64_t>(INT32_MIN) - 1; },
        [](auto *f) { f->food = static_cast<int64_t>(INT32_MAX) + 1; },
        [](auto *f) { f->fine = static_cast<int64_t>(INT32_MIN) - 1; },
        [](auto *f) { f->daysWithoutRest = 256; },
        [](auto *f) { f->arcomageWins[10] = 2; },
    };
    for (auto member : {&MM8PartyGlobals::deaths, &MM8PartyGlobals::prisonTerms})
        mutations.push_back([member](auto *f) { f->*member = static_cast<uint64_t>(INT32_MAX) + 1; });
    for (auto member : {&MM8PartyGlobals::totalArcomageWins, &MM8PartyGlobals::totalArcomageLosses}) {
        mutations.push_back([member](auto *f) { f->*member = -1; });
        mutations.push_back([member](auto *f) { f->*member = 1000001; });
    }
    auto party = nativeParty();
    const MM8PartyGlobals before = captureMM8PartyGlobals(*party);
    const int oldYear = party->uCurrentYear;
    party->pCharacters.rosterAt(49).name = "unchanged";
    for (size_t i = 0; i < mutations.size(); ++i) {
        SCOPED_TRACE(i);
        MM8PartyGlobals fields = before;
        mutations[i](&fields);
        EXPECT_THROW(applyMM8PartyGlobals(fields, party.get()), Exception);
        EXPECT_EQ(captureMM8PartyGlobals(*party), before);
        EXPECT_EQ(party->uCurrentYear, oldYear);
        EXPECT_EQ(party->pCharacters.rosterAt(49).name, "unchanged");
    }
    auto legacy = std::make_unique<Party>();
    legacy->pCharacters.configureForTitle(GameTitle::MM7);
    legacy->uNumGold = 123;
    EXPECT_THROW(applyMM8PartyGlobals(before, legacy.get()), Exception);
    EXPECT_EQ(legacy->uNumGold, 123);
    EXPECT_THROW(captureMM8PartyGlobals(*legacy), Exception);
}

UNIT_TEST(MM8PartyGlobals, RuntimeCaptureRejectsFractionalNonfiniteAndOutOfRangeCoordinatesAndCounters) {
    using Mutation = std::function<void(Party *)>;
    std::vector<Mutation> mutations;
    for (float value : {0.5f, -0.5f, 2147483648.0f, -4294967296.0f,
                        std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity(),
                        std::numeric_limits<float>::quiet_NaN()}) {
        mutations.push_back([value](auto *p) { p->pos.x = value; });
        mutations.push_back([value](auto *p) { p->pos.y = value; });
        mutations.push_back([value](auto *p) { p->pos.z = value; });
    }
    for (auto member : {&Party::uNumDeaths, &Party::uNumPrisonTerms})
        mutations.push_back([member](auto *p) { p->*member = -1; });
    mutations.push_back([](auto *p) { p->playing_time = Time::fromTicks(-1); });
    mutations.push_back([](auto *p) { p->playing_time = Time::fromTicks(INT64_MAX); });
    for (size_t i = 0; i < mutations.size(); ++i) {
        SCOPED_TRACE(i);
        auto party = nativeParty();
        party->pCharacters.rosterAt(49).name = "unchanged";
        mutations[i](party.get());
        EXPECT_THROW(captureMM8PartyGlobals(*party), Exception);
        EXPECT_EQ(party->pCharacters.rosterAt(49).name, "unchanged");
    }
}

UNIT_TEST(MM8PartyGlobals, NativeArcomageTotalsKeepFullRawBitsAndCappedRuntimeValues) {
    auto record = patternedRecord(73);
    auto fields = readMM8PartyGlobals(record);
    fields.totalArcomageWins = INT32_MIN;
    fields.totalArcomageLosses = INT32_MAX;
    replaceMM8PartyGlobals(fields, &record);
    EXPECT_EQ(record.bytes()[0x893], std::byte(0x80));
    EXPECT_EQ(record.bytes()[0x894], std::byte(0xFF));
    EXPECT_EQ(readMM8PartyGlobals(record), fields);
    auto party = nativeParty();
    for (int count : {0, 1, 999999, 1000000}) {
        auto supported = runtimeFields();
        supported.totalArcomageWins = count;
        supported.totalArcomageLosses = 1000000 - count;
        applyMM8PartyGlobals(supported, party.get());
        EXPECT_EQ(party->uNumArcomageWins, count);
        EXPECT_EQ(party->uNumArcomageLoses, 1000000 - count);
        EXPECT_EQ(captureMM8PartyGlobals(*party), supported);
    }
}

UNIT_TEST(MM8PartyGlobals, CurrencyWordsKeepAllNativeBitsThroughRuntimeAndOriginalBacking) {
    for (uint32_t gold : {0u, uint32_t{INT32_MAX}, 0x80000000u, UINT32_MAX}) {
        for (uint32_t bank : {0u, uint32_t{INT32_MAX}, 0x80000000u, UINT32_MAX}) {
            auto party = nativeParty();
            auto record = patternedRecord(81);
            auto fields = runtimeFields();
            fields.gold = gold;
            fields.bankGold = bank;
            replaceMM8PartyGlobals(fields, &record);
            const std::string original = bytesOf(record);
            applyMM8PartyGlobals(readMM8PartyGlobals(record), party.get());
            EXPECT_EQ(mm8::currencyBits(party->uNumGold), gold);
            EXPECT_EQ(mm8::currencyBits(party->uNumGoldInBank), bank);
            EXPECT_EQ(captureMM8PartyGlobals(*party).gold, gold);
            EXPECT_EQ(captureMM8PartyGlobals(*party).bankGold, bank);
            replaceMM8PartyGlobals(captureMM8PartyGlobals(*party), &record);
            EXPECT_EQ(bytesOf(record), original);
        }
    }
}

UNIT_TEST(MM8PartyGlobals, BountyGoldCounterRetainsEveryNativeDwordBit) {
    auto party = nativeParty();
    for (uint64_t total : {uint64_t{INT32_MAX} + 1, uint64_t{UINT32_MAX}}) {
        auto fields = runtimeFields();
        fields.bountiesCollected = total;
        applyMM8PartyGlobals(fields, party.get());
        EXPECT_EQ(mm8::currencyBits(party->uNumBountiesCollected), total);
        EXPECT_EQ(captureMM8PartyGlobals(*party).bountiesCollected, total);
    }
}
