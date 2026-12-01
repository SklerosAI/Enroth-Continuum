#include "MM8PartyItemStores.h"

#include <bit>
#include <cstddef>
#include <cstring>
#include <limits>
#include <memory>
#include <span>
#include <string>
#include <type_traits>
#include <utility>

#include "Engine/Party.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

#include "MM8InventorySnapshot.h"
#include "MM8PartyRecord.h"

static_assert(std::is_nothrow_move_assignable_v<Party>);
static constexpr size_t cursorOffset = 0x5BBD4;
static constexpr size_t normalOffset = 0x5BBFC;
static constexpr size_t specialOffset = 0x6156C;
static constexpr size_t guildOffset = 0x66EDC;
static constexpr size_t shopTimeOffset = 0x8C;
static constexpr size_t guildTimeOffset = 0x234;
static_assert(normalOffset + 53 * 12 * 36 == specialOffset);
static_assert(specialOffset + 53 * 12 * 36 == guildOffset);
static_assert(guildOffset + 34 * 12 * 12 * 36 == 0x91F5C);
static_assert(shopTimeOffset + 53 * 8 == guildTimeOffset);

static int64_t readTicks(std::span<const std::byte> bytes, size_t offset) {
    uint64_t value = 0;
    for (size_t i = 0; i < 8; ++i)
        value |= static_cast<uint64_t>(std::to_integer<unsigned int>(bytes[offset + i])) << (8 * i);
    return std::bit_cast<int64_t>(value);
}

static void writeTicks(std::string *bytes, size_t offset, int64_t ticks) {
    const uint64_t value = std::bit_cast<uint64_t>(ticks);
    for (size_t i = 0; i < 8; ++i)
        (*bytes)[offset + i] = static_cast<char>((value >> (8 * i)) & 0xFF);
}

static void readLeaf(std::span<const std::byte> bytes, size_t offset, MM8ItemRecord *dst) {
    deserialize(Blob::view(bytes.data() + offset, MM8ItemRecord::byteSize), dst);
}

static void writeLeaf(std::string *bytes, size_t offset, const MM8ItemRecord &src) {
    std::memcpy(bytes->data() + offset, src.bytes().data(), MM8ItemRecord::byteSize);
}

static void requireRuntimeParty(const Party &party) {
    if (party.pCharacters.gameTitle() != GameTitle::MM8 || party.mm8SpellBooksInGuilds.size() != 34)
        throw Exception("MM8 party item stores need an MM8 party and exactly34 guild stock owners");
    for (const auto &guild : party.mm8SpellBooksInGuilds)
        if (guild.size() != 12)
            throw Exception("MM8 party item stores need all twelve physical guild groups");
}

static void requireTimeCapacity(int64_t ticks) {
    if (ticks < INT64_MIN / Duration::GAME_SECONDS_IN_REALTIME_SECOND ||
        ticks > INT64_MAX / Duration::GAME_SECONDS_IN_REALTIME_SECOND)
        throw Exception("MM8 stock deadline cannot safely use runtime time conversions");
    const int64_t days = (ticks * Duration::GAME_SECONDS_IN_REALTIME_SECOND / Duration::TICKS_PER_REALTIME_SECOND) / 86400;
    if (days < std::numeric_limits<int>::min() || days > std::numeric_limits<int>::max())
        throw Exception("MM8 stock deadline exceeds runtime signed civil-day capacity");
}

static void requireDeadline(int64_t ticks, int64_t playingTicks) {
    requireTimeCapacity(ticks);
    if (ticks < INT64_MIN + playingTicks)
        throw Exception("MM8 stock deadline difference exceeds native signed64 capacity");
    requireTimeCapacity(ticks - playingTicks);
}

static void requirePlayingTime(const Party &party) {
    if (party.playing_time.ticks() < 0)
        throw Exception("MM8 store projection needs nonnegative runtime playing time");
    requireTimeCapacity(party.playing_time.ticks());
}

static void requireStoreNumber(int64_t number) {
    if (number < 0 || number > 802)
        throw Exception("MM8 party stock/cursor supports only concrete or NULL items, not random markers");
}

static void applyLeaf(const MM8ItemRecord &src, const MM8InventoryContext &context, Item *dst) {
    requireStoreNumber(src.rawDword(MM8ItemDword::NUMBER));
    applyMM8WorldItem(src, context, dst);
}

static MM8ItemRecord captureLeaf(const Item &src, const MM8InventoryContext &context) {
    requireStoreNumber(std::to_underlying(src.itemId));
    if (!src.mm8RawRecord)
        throw Exception("MM8 party store capture needs current native backing, including NULL items");
    return captureMM8WorldItem(src, context);
}

void readMM8PartyItemStores(const MM8PartyRecord &src, MM8PartyItemStores *dst) {
    const auto bytes = src.bytes();
    readLeaf(bytes, cursorOffset, &dst->cursor);
    for (size_t house = 0; house < dst->normal.size(); ++house) {
        dst->shopRefreshTicks[house] = readTicks(bytes, shopTimeOffset + 8 * house);
        for (size_t slot = 0; slot < 12; ++slot) {
            readLeaf(bytes, normalOffset + 36 * (12 * house + slot), &dst->normal[house][slot]);
            readLeaf(bytes, specialOffset + 36 * (12 * house + slot), &dst->special[house][slot]);
        }
    }
    for (size_t house = 0; house < dst->guild.size(); ++house) {
        dst->guildRefreshTicks[house] = readTicks(bytes, guildTimeOffset + 8 * house);
        for (size_t group = 0; group < 12; ++group)
            for (size_t slot = 0; slot < 12; ++slot)
                readLeaf(bytes, guildOffset + 36 * (144 * house + 12 * group + slot), &dst->guild[house][group][slot]);
    }
}

void replaceMM8PartyItemStores(const MM8PartyItemStores &fields, MM8PartyRecord *dst) {
    const auto original = dst->bytes();
    std::string bytes(reinterpret_cast<const char *>(original.data()), original.size());
    writeLeaf(&bytes, cursorOffset, fields.cursor);
    for (size_t house = 0; house < fields.normal.size(); ++house) {
        writeTicks(&bytes, shopTimeOffset + 8 * house, fields.shopRefreshTicks[house]);
        for (size_t slot = 0; slot < 12; ++slot) {
            writeLeaf(&bytes, normalOffset + 36 * (12 * house + slot), fields.normal[house][slot]);
            writeLeaf(&bytes, specialOffset + 36 * (12 * house + slot), fields.special[house][slot]);
        }
    }
    for (size_t house = 0; house < fields.guild.size(); ++house) {
        writeTicks(&bytes, guildTimeOffset + 8 * house, fields.guildRefreshTicks[house]);
        for (size_t group = 0; group < 12; ++group)
            for (size_t slot = 0; slot < 12; ++slot)
                writeLeaf(&bytes, guildOffset + 36 * (144 * house + 12 * group + slot), fields.guild[house][group][slot]);
    }
    MM8PartyRecord staged(Blob::fromString(std::move(bytes)));
    *dst = std::move(staged);
}

void applyMM8PartyItemStores(const MM8PartyRecord &src, const MM8InventoryContext &context, Party *dst) {
    requireRuntimeParty(*dst);
    requirePlayingTime(*dst);
    auto fields = std::make_unique<MM8PartyItemStores>();
    readMM8PartyItemStores(src, fields.get());
    auto staged = std::make_unique<Party>(*dst);
    applyLeaf(fields->cursor, context, &staged->pPickedItem);
    for (int row = 1; row <= 52; ++row) {
        const HouseId house = static_cast<HouseId>(row);
        requireDeadline(fields->shopRefreshTicks[row], staged->playing_time.ticks());
        staged->PartyTimes.shopNextRefreshTime[house] = Time::fromTicks(fields->shopRefreshTicks[row]);
        for (size_t slot = 0; slot < 12; ++slot) {
            applyLeaf(fields->normal[row][slot], context, &staged->standartItemsInShops[house][slot]);
            applyLeaf(fields->special[row][slot], context, &staged->specialItemsInShops[house][slot]);
        }
    }
    for (size_t row = 0; row < 34; ++row) {
        const HouseId house = static_cast<HouseId>(139 + row);
        requireDeadline(fields->guildRefreshTicks[row], staged->playing_time.ticks());
        staged->mm8GuildNextRefreshTime[house] = Time::fromTicks(fields->guildRefreshTicks[row]);
        for (size_t group = 0; group < 12; ++group)
            for (size_t slot = 0; slot < 12; ++slot)
                applyLeaf(fields->guild[row][group][slot], context, &staged->mm8SpellBooksInGuilds[row][group][slot]);
    }
    *dst = std::move(*staged);
}

void captureMM8PartyItemStores(const Party &src, const MM8PartyRecord &original,
                             const MM8InventoryContext &context, MM8PartyRecord *dst) {
    requireRuntimeParty(src);
    requirePlayingTime(src);
    auto fields = std::make_unique<MM8PartyItemStores>();
    readMM8PartyItemStores(original, fields.get());
    fields->cursor = captureLeaf(src.pPickedItem, context);
    for (int row = 1; row <= 52; ++row) {
        const HouseId house = static_cast<HouseId>(row);
        fields->shopRefreshTicks[row] = src.PartyTimes.shopNextRefreshTime[house].ticks();
        requireDeadline(fields->shopRefreshTicks[row], src.playing_time.ticks());
        for (size_t slot = 0; slot < 12; ++slot) {
            fields->normal[row][slot] = captureLeaf(src.standartItemsInShops[house][slot], context);
            fields->special[row][slot] = captureLeaf(src.specialItemsInShops[house][slot], context);
        }
    }
    for (size_t row = 0; row < 34; ++row) {
        const HouseId house = static_cast<HouseId>(139 + row);
        fields->guildRefreshTicks[row] = src.mm8GuildNextRefreshTime[house].ticks();
        requireDeadline(fields->guildRefreshTicks[row], src.playing_time.ticks());
        for (size_t group = 0; group < 12; ++group)
            for (size_t slot = 0; slot < 12; ++slot)
                fields->guild[row][group][slot] = captureLeaf(src.mm8SpellBooksInGuilds[row][group][slot], context);
    }
    MM8PartyRecord staged = original;
    replaceMM8PartyItemStores(*fields, &staged);
    *dst = std::move(staged);
}
