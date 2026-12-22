#include "MM8PartyGlobals.h"

#include <cmath>
#include <cstddef>
#include <limits>
#include <span>
#include <string>
#include <utility>

#include "Engine/GameTitle.h"
#include "Engine/MM8/MM8Currency.h"
#include "Engine/Party.h"
#include "Engine/Snapshots/MM8PartyRecord.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static_assert(std::to_underlying(QBIT_FIRST) == 1 && std::to_underlying(QBIT_LAST) == 512);

static constexpr size_t timeOffset = 0x2C;
static constexpr size_t positionOffset = 0x6C4;
static constexpr size_t foodOffset = 0x738;
static constexpr size_t countersOffset = 0x744;
static constexpr size_t daysOffset = 0x77E;
static constexpr size_t questsOffset = 0x77F;
static constexpr size_t arcomageOffset = 0x7BF;
static constexpr size_t autonotesOffset = 0x818;
static constexpr size_t fineOffset = 0x92064;
static constexpr size_t arcomageTotalsOffset = 0x890;

static uint64_t readUnsigned(std::span<const std::byte> bytes, size_t offset, size_t width) {
    uint64_t result = 0;
    for (size_t i = 0; i < width; ++i)
        result |= static_cast<uint64_t>(std::to_integer<unsigned int>(bytes[offset + i])) << (8 * i);
    return result;
}

static int64_t readSigned(std::span<const std::byte> bytes, size_t offset, size_t width) {
    const uint64_t value = readUnsigned(bytes, offset, width);
    if (width == 8)
        return value <= static_cast<uint64_t>(INT64_MAX) ? static_cast<int64_t>(value) : -1 - static_cast<int64_t>(~value);
    return value <= INT32_MAX ? static_cast<int64_t>(value) : static_cast<int64_t>(value) - 0x100000000LL;
}

static void writeUnsigned(std::string *bytes, size_t offset, size_t width, uint64_t value) {
    for (size_t i = 0; i < width; ++i)
        (*bytes)[offset + i] = static_cast<char>((value >> (8 * i)) & 0xFF);
}

template<int Count>
static IndexedBitset<1, Count> readBits(std::span<const std::byte> bytes, size_t offset) {
    IndexedBitset<1, Count> result;
    for (int id = 1; id <= Count; ++id)
        result.set(id, (std::to_integer<unsigned int>(bytes[offset + (id - 1) / 8]) >> (7 - (id - 1) % 8)) & 1);
    return result;
}

template<int Count>
static void writeBits(const IndexedBitset<1, Count> &bits, size_t offset, std::string *bytes) {
    for (int id : bits.indices()) {
        const size_t byte = offset + (id - 1) / 8;
        const unsigned int mask = 1u << (7 - (id - 1) % 8);
        unsigned int value = static_cast<unsigned char>((*bytes)[byte]);
        value = bits[id] ? value | mask : value & ~mask;
        (*bytes)[byte] = static_cast<char>(value);
    }
}

static void requireSigned32(int64_t value) {
    if (value < INT32_MIN || value > INT32_MAX)
        throw Exception("MM8 party field exceeds its signed32 native backing");
}

static void requireUnsigned32(uint64_t value) {
    if (value > UINT32_MAX)
        throw Exception("MM8 party counter exceeds its unsigned32 native backing");
}

static void requireNativeWidths(const MM8PartyGlobals &fields) {
    for (int64_t value : fields.position)
        requireSigned32(value);
    requireSigned32(fields.food);
    requireUnsigned32(fields.gold);
    requireUnsigned32(fields.bankGold);
    requireUnsigned32(fields.deaths);
    requireUnsigned32(fields.prisonTerms);
    requireUnsigned32(fields.bountiesCollected);
    if (fields.daysWithoutRest > UINT8_MAX)
        throw Exception("MM8 days without rest exceed their native byte");
    requireSigned32(fields.fine);
    requireSigned32(fields.totalArcomageWins);
    requireSigned32(fields.totalArcomageLosses);
}

static void requireNativeParty(const Party &party) {
    if (party.pCharacters.gameTitle() != GameTitle::MM8 || party.pCharacters.rosterSize() != MM8PartyRecord::rosterSize)
        throw Exception("MM8 party globals need an MM8 party with exactly the native50 records");
}

static CivilTime requireRuntimeFields(const MM8PartyGlobals &fields) {
    requireNativeWidths(fields);
    if (fields.playingTimeTicks < 0 || fields.playingTimeTicks > INT64_MAX / Duration::GAME_SECONDS_IN_REALTIME_SECOND)
        throw Exception("MM8 playing time cannot safely use runtime time conversions");
    const int64_t seconds = fields.playingTimeTicks * Duration::GAME_SECONDS_IN_REALTIME_SECOND / Duration::TICKS_PER_REALTIME_SECOND;
    if (seconds / 86400 > std::numeric_limits<int>::max())
        throw Exception("MM8 playing time exceeds runtime civil-day capacity");
    for (int64_t value : fields.position)
        if (static_cast<double>(static_cast<float>(value)) != static_cast<double>(value))
            throw Exception("Native MM8 position is not exactly representable by runtime float coordinates");
    for (uint64_t value : {fields.deaths, fields.prisonTerms})
        if (value > static_cast<uint64_t>(std::numeric_limits<int>::max()))
            throw Exception("Native MM8 counter exceeds runtime signed-int capacity");
    for (int64_t value : {fields.totalArcomageWins, fields.totalArcomageLosses})
        if (value < 0 || value > 1000000)
            throw Exception("MM8 Arcomage total exceeds the supported native capped counter domain");
    for (uint8_t value : fields.arcomageWins)
        if (value > 1)
            throw Exception("Native MM8 venue byte is not a runtime boolean");
    return Time::fromTicks(fields.playingTimeTicks).toCivilTime(1172);
}

static int64_t captureCoordinate(float coordinate) {
    const double value = coordinate;
    if (!std::isfinite(value) || value < INT32_MIN || value > INT32_MAX || std::trunc(value) != value)
        throw Exception("Runtime MM8 position has no exact signed32 native coordinate");
    return static_cast<int64_t>(value);
}

MM8PartyGlobals readMM8PartyGlobals(const MM8PartyRecord &record) {
    const auto bytes = record.bytes();
    MM8PartyGlobals result;
    result.playingTimeTicks = readSigned(bytes, timeOffset, 8);
    for (size_t i = 0; i < result.position.size(); ++i)
        result.position[i] = readSigned(bytes, positionOffset + 4 * i, 4);
    result.food = readSigned(bytes, foodOffset, 4);
    result.gold = readUnsigned(bytes, countersOffset, 4);
    result.bankGold = readUnsigned(bytes, countersOffset + 4, 4);
    result.deaths = readUnsigned(bytes, countersOffset + 8, 4);
    result.prisonTerms = readUnsigned(bytes, countersOffset + 16, 4);
    result.bountiesCollected = readUnsigned(bytes, countersOffset + 20, 4);
    result.daysWithoutRest = readUnsigned(bytes, daysOffset, 1);
    result.questBits = readBits<512>(bytes, questsOffset);
    result.autonoteBits = readBits<300>(bytes, autonotesOffset);
    for (size_t i = 0; i < result.arcomageWins.size(); ++i)
        result.arcomageWins[i] = static_cast<uint8_t>(readUnsigned(bytes, arcomageOffset + i, 1));
    result.fine = readSigned(bytes, fineOffset, 4);
    result.totalArcomageWins = readSigned(bytes, arcomageTotalsOffset, 4);
    result.totalArcomageLosses = readSigned(bytes, arcomageTotalsOffset + 4, 4);
    return result;
}

void replaceMM8PartyGlobals(const MM8PartyGlobals &fields, MM8PartyRecord *record) {
    requireNativeWidths(fields);
    std::string bytes(reinterpret_cast<const char *>(record->bytes().data()), MM8PartyRecord::byteSize);
    writeUnsigned(&bytes, timeOffset, 8, static_cast<uint64_t>(fields.playingTimeTicks));
    for (size_t i = 0; i < fields.position.size(); ++i)
        writeUnsigned(&bytes, positionOffset + 4 * i, 4, static_cast<uint64_t>(fields.position[i]));
    writeUnsigned(&bytes, foodOffset, 4, static_cast<uint64_t>(fields.food));
    writeUnsigned(&bytes, countersOffset, 4, fields.gold);
    writeUnsigned(&bytes, countersOffset + 4, 4, fields.bankGold);
    writeUnsigned(&bytes, countersOffset + 8, 4, fields.deaths);
    writeUnsigned(&bytes, countersOffset + 16, 4, fields.prisonTerms);
    writeUnsigned(&bytes, countersOffset + 20, 4, fields.bountiesCollected);
    writeUnsigned(&bytes, daysOffset, 1, fields.daysWithoutRest);
    writeBits(fields.questBits, questsOffset, &bytes);
    writeBits(fields.autonoteBits, autonotesOffset, &bytes);
    for (size_t i = 0; i < fields.arcomageWins.size(); ++i)
        writeUnsigned(&bytes, arcomageOffset + i, 1, fields.arcomageWins[i]);
    writeUnsigned(&bytes, fineOffset, 4, static_cast<uint64_t>(fields.fine));
    writeUnsigned(&bytes, arcomageTotalsOffset, 4, static_cast<uint64_t>(fields.totalArcomageWins));
    writeUnsigned(&bytes, arcomageTotalsOffset + 4, 4, static_cast<uint64_t>(fields.totalArcomageLosses));
    MM8PartyRecord staged(Blob::fromString(std::move(bytes)));
    *record = staged;
}

void applyMM8PartyGlobals(const MM8PartyGlobals &fields, Party *party) {
    requireNativeParty(*party);
    const CivilTime time = requireRuntimeFields(fields);
    party->playing_time = Time::fromTicks(fields.playingTimeTicks);
    party->pos = Vec3f(static_cast<float>(fields.position[0]), static_cast<float>(fields.position[1]), static_cast<float>(fields.position[2]));
    party->uNumFoodRations = static_cast<int>(fields.food);
    party->uNumGold = mm8::currencyStorage(static_cast<uint32_t>(fields.gold));
    party->uNumGoldInBank = mm8::currencyStorage(static_cast<uint32_t>(fields.bankGold));
    party->uNumDeaths = static_cast<int>(fields.deaths);
    party->uNumPrisonTerms = static_cast<int>(fields.prisonTerms);
    party->uNumBountiesCollected = mm8::currencyStorage(static_cast<uint32_t>(fields.bountiesCollected));
    party->days_played_without_rest = static_cast<unsigned char>(fields.daysWithoutRest);
    for (QuestBit bit : party->_questBits.indices()) // TEMP red: the stash bits don't come back from a save.
        party->_questBits.set(bit, std::to_underlying(bit) >= 268 && std::to_underlying(bit) <= 280 ? false
                                                                                                  : fields.questBits[std::to_underlying(bit)]);
    party->mm8AutonoteBits = fields.autonoteBits;
    for (size_t i = 0; i < fields.arcomageWins.size(); ++i)
        party->mm8ArcomageWins[i] = fields.arcomageWins[i] != 0;
    party->uFine = static_cast<int>(fields.fine);
    party->uNumArcomageWins = static_cast<int>(fields.totalArcomageWins);
    party->uNumArcomageLoses = static_cast<int>(fields.totalArcomageLosses);
    party->uCurrentYear = time.year;
    party->uCurrentMonth = time.month - 1;
    party->uCurrentMonthWeek = time.week - 1;
    party->uCurrentDayOfMonth = time.day - 1;
    party->uCurrentHour = time.hour;
    party->uCurrentMinute = time.minute;
    party->uCurrentTimeSecond = time.second;
}

MM8PartyGlobals captureMM8PartyGlobals(const Party &party) {
    requireNativeParty(party);
    MM8PartyGlobals result;
    result.playingTimeTicks = party.playing_time.ticks();
    result.position = {captureCoordinate(party.pos.x), captureCoordinate(party.pos.y), captureCoordinate(party.pos.z)};
    result.food = party.uNumFoodRations;
    result.gold = mm8::currencyBits(party.uNumGold);
    result.bankGold = mm8::currencyBits(party.uNumGoldInBank);
    result.deaths = static_cast<uint64_t>(party.uNumDeaths);
    result.prisonTerms = static_cast<uint64_t>(party.uNumPrisonTerms);
    result.bountiesCollected = mm8::currencyBits(party.uNumBountiesCollected);
    result.daysWithoutRest = party.days_played_without_rest;
    for (QuestBit bit : party._questBits.indices())
        result.questBits.set(std::to_underlying(bit), party._questBits[bit]);
    result.autonoteBits = party.mm8AutonoteBits;
    for (size_t i = 0; i < result.arcomageWins.size(); ++i)
        result.arcomageWins[i] = party.mm8ArcomageWins[i];
    result.fine = party.uFine;
    result.totalArcomageWins = party.uNumArcomageWins;
    result.totalArcomageLosses = party.uNumArcomageLoses;
    (void) requireRuntimeFields(result);
    return result;
}
