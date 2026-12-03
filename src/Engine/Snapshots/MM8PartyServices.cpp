#include "MM8PartyServices.h"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <limits>
#include <memory>
#include <string>
#include <utility>

#include "Engine/ArenaEnums.h"
#include "Engine/Party.h"
#include "Engine/Snapshots/MM8PartyRecord.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static constexpr size_t bountyTimesOffset = 0x3C;
static constexpr size_t bountyTargetsOffset = 0x760;
static constexpr size_t bountyKilledOffset = 0x76A;
static constexpr size_t bountyProgressOffset = 0x774;
static constexpr size_t arenaOffset = 0x7CF;
static constexpr size_t armageddonOffset = 0x91F74;
static constexpr std::array<ArenaLevel, 4> nativeArenaLevels = {
    ARENA_LEVEL_PAGE, ARENA_LEVEL_SQUIRE, ARENA_LEVEL_KNIGHT, ARENA_LEVEL_LORD
};
static_assert(armageddonOffset + 8 <= MM8PartyRecord::byteSize);

static uint64_t readServiceWord(std::span<const std::byte> bytes, size_t offset, size_t width) {
    uint64_t value = 0;
    for (size_t i = 0; i < width; ++i)
        value |= static_cast<uint64_t>(std::to_integer<unsigned int>(bytes[offset + i])) << (8 * i);
    return value;
}

static void writeServiceWord(std::string *bytes, size_t offset, size_t width, uint64_t value) {
    for (size_t i = 0; i < width; ++i)
        (*bytes)[offset + i] = static_cast<char>(value >> (8 * i));
}

static void requireServiceWidths(const MM8PartyServices &fields) {
    for (size_t i = 0; i < fields.bountyTargets.size(); ++i)
        if (fields.bountyTargets[i] > UINT16_MAX || fields.bountyKilled[i] > UINT16_MAX || fields.bountyProgress[i] > UINT16_MAX)
            throw Exception("MM8 bounty target, killed or progress word exceeds native unsigned16 storage");
    if (fields.arenaSelection < INT8_MIN || fields.arenaSelection > INT8_MAX)
        throw Exception("MM8 arena selection exceeds native signed8 storage");
    for (uint64_t count : fields.arenaWins)
        if (count > UINT8_MAX)
            throw Exception("MM8 arena wins exceed native unsigned8 storage");
    for (int64_t value : {fields.armageddonTicks, fields.armageddonSkill})
        if (value < INT32_MIN || value > INT32_MAX)
            throw Exception("MM8 Armageddon scalar exceeds native signed32 storage");
}

MM8PartyServicesContext::MM8PartyServicesContext(GameTitle title, std::span<const MonsterId> validatedNativeIds) {
    if (title != GameTitle::MM8)
        throw Exception("MM8 service context requires matching native title resources");
    _monsters.reserve(validatedNativeIds.size());
    for (MonsterId id : validatedNativeIds) {
        const int number = std::to_underlying(id);
        if (number < 0 || number > UINT16_MAX)
            throw Exception("MM8 bounty catalog identity exceeds native unsigned16 storage");
        _monsters.push_back(number);
    }
    std::ranges::sort(_monsters);
    _monsters.erase(std::unique(_monsters.begin(), _monsters.end()), _monsters.end());
}

bool MM8PartyServicesContext::containsMonster(MonsterId id) const {
    return id == MONSTER_INVALID || std::ranges::binary_search(_monsters, std::to_underlying(id));
}

MM8PartyServices readMM8PartyServices(const MM8PartyRecord &record) {
    const auto bytes = record.bytes();
    MM8PartyServices fields;
    for (size_t i = 0; i < fields.bountyTargets.size(); ++i) {
        fields.bountyNextGenerationTicks[i] = std::bit_cast<int64_t>(readServiceWord(bytes, bountyTimesOffset + 8 * i, 8));
        fields.bountyTargets[i] = readServiceWord(bytes, bountyTargetsOffset + 2 * i, 2);
        fields.bountyKilled[i] = readServiceWord(bytes, bountyKilledOffset + 2 * i, 2);
        fields.bountyProgress[i] = readServiceWord(bytes, bountyProgressOffset + 2 * i, 2);
    }
    fields.arenaSelection = std::bit_cast<int8_t>(static_cast<uint8_t>(readServiceWord(bytes, arenaOffset, 1)));
    for (size_t i = 0; i < fields.arenaWins.size(); ++i)
        fields.arenaWins[i] = readServiceWord(bytes, arenaOffset + 1 + i, 1);
    fields.armageddonTicks = std::bit_cast<int32_t>(static_cast<uint32_t>(readServiceWord(bytes, armageddonOffset, 4)));
    fields.armageddonSkill = std::bit_cast<int32_t>(static_cast<uint32_t>(readServiceWord(bytes, armageddonOffset + 4, 4)));
    return fields;
}

void replaceMM8PartyServices(const MM8PartyServices &fields, MM8PartyRecord *record) {
    requireServiceWidths(fields);
    const auto original = record->bytes();
    std::string bytes(reinterpret_cast<const char *>(original.data()), original.size());
    for (size_t i = 0; i < fields.bountyTargets.size(); ++i) {
        writeServiceWord(&bytes, bountyTimesOffset + 8 * i, 8, static_cast<uint64_t>(fields.bountyNextGenerationTicks[i]));
        writeServiceWord(&bytes, bountyTargetsOffset + 2 * i, 2, fields.bountyTargets[i]);
        writeServiceWord(&bytes, bountyKilledOffset + 2 * i, 2, fields.bountyKilled[i]);
        writeServiceWord(&bytes, bountyProgressOffset + 2 * i, 2, fields.bountyProgress[i]);
    }
    writeServiceWord(&bytes, arenaOffset, 1, static_cast<uint64_t>(fields.arenaSelection));
    for (size_t i = 0; i < fields.arenaWins.size(); ++i)
        writeServiceWord(&bytes, arenaOffset + 1 + i, 1, fields.arenaWins[i]);
    writeServiceWord(&bytes, armageddonOffset, 4, static_cast<uint64_t>(fields.armageddonTicks));
    writeServiceWord(&bytes, armageddonOffset + 4, 4, static_cast<uint64_t>(fields.armageddonSkill));
    MM8PartyRecord staged(Blob::fromString(std::move(bytes)));
    *record = std::move(staged);
}

static void requireRuntimeServices(const MM8PartyServices &fields, const MM8PartyServicesContext &context, const Party &party) {
    if (party.pCharacters.gameTitle() != GameTitle::MM8 || party.pCharacters.rosterSize() != MM8PartyRecord::rosterSize)
        throw Exception("Native MM8 services require exactly the original fifty-record Party owner");
    requireServiceWidths(fields);
    for (size_t i = 0; i < fields.bountyTargets.size(); ++i)
        if (fields.bountyKilled[i] > 1 || !context.containsMonster(static_cast<MonsterId>(fields.bountyTargets[i])))
            throw Exception("MM8 bounty has a noncanonical killed word or unbound target identity");
    if (fields.arenaSelection != 0 && fields.arenaSelection != -1 && (fields.arenaSelection < 85 || fields.arenaSelection > 88))
        throw Exception("Native MM8 arena byte has no supported state/tier meaning");
    if (fields.armageddonTicks < 0 || fields.armageddonTicks > 417 || fields.armageddonSkill < 0 || fields.armageddonSkill > INT32_MAX - 50)
        throw Exception("MM8 Armageddon timer or damage arithmetic is outside the runtime subset");
}

void applyMM8PartyServices(const MM8PartyRecord &record, const MM8PartyServicesContext &context, Party *dst) {
    const auto fields = readMM8PartyServices(record);
    requireRuntimeServices(fields, context, *dst);
    auto staged = std::make_unique<Party>(*dst);
    for (size_t i = 0; i < fields.bountyTargets.size(); ++i)
        staged->mm8BountyBoards[i] = {Time::fromTicks(fields.bountyNextGenerationTicks[i]), static_cast<MonsterId>(fields.bountyTargets[i]),
                                     fields.bountyKilled[i] != 0, static_cast<uint16_t>(fields.bountyProgress[i])};
    staged->arenaState = fields.arenaSelection == 0 ? ARENA_STATE_INITIAL : fields.arenaSelection == -1 ? ARENA_STATE_WON : ARENA_STATE_FIGHTING;
    staged->arenaLevel = fields.arenaSelection >= 85 ? nativeArenaLevels[fields.arenaSelection - 85] : ARENA_LEVEL_INVALID;
    for (size_t i = 0; i < fields.arenaWins.size(); ++i)
        staged->uNumArenaWins[nativeArenaLevels[i]] = fields.arenaWins[i];
    staged->armageddon_timer = Duration::fromTicks(fields.armageddonTicks);
    staged->armageddonDamage = fields.armageddonSkill;
    // This port-only per-frame budget has no native wire owner. The map-load coordinator cancels the effect.
    staged->armageddonForceCount = 0;
    *dst = std::move(*staged);
}

void captureMM8PartyServices(const Party &src, const MM8PartyRecord &original,
                             const MM8PartyServicesContext &context, MM8PartyRecord *dst) {
    MM8PartyServices fields;
    for (size_t i = 0; i < fields.bountyTargets.size(); ++i) {
        fields.bountyNextGenerationTicks[i] = src.mm8BountyBoards[i].nextGeneration.ticks();
        const int id = std::to_underlying(src.mm8BountyBoards[i].target);
        if (id < 0)
            throw Exception("MM8 bounty target has no native unsigned16 identity");
        fields.bountyTargets[i] = id;
        fields.bountyKilled[i] = src.mm8BountyBoards[i].killed;
        fields.bountyProgress[i] = src.mm8BountyBoards[i].progress;
    }
    if ((src.arenaState == ARENA_STATE_INITIAL || src.arenaState == ARENA_STATE_WON) && src.arenaLevel == ARENA_LEVEL_INVALID) {
        fields.arenaSelection = src.arenaState == ARENA_STATE_INITIAL ? 0 : -1;
    } else if (src.arenaState == ARENA_STATE_FIGHTING) {
        const auto level = std::ranges::find(nativeArenaLevels, src.arenaLevel);
        if (level == nativeArenaLevels.end())
            throw Exception("MM8 fighting arena state has no native tier");
        fields.arenaSelection = 85 + (level - nativeArenaLevels.begin());
    } else {
        throw Exception("MM8 arena state/level pair has no exact native encoding");
    }
    for (size_t i = 0; i < fields.arenaWins.size(); ++i)
        fields.arenaWins[i] = src.uNumArenaWins[nativeArenaLevels[i]];
    fields.armageddonTicks = src.armageddon_timer.ticks();
    fields.armageddonSkill = src.armageddonDamage;
    requireRuntimeServices(fields, context, src);
    MM8PartyRecord staged = original;
    replaceMM8PartyServices(fields, &staged);
    *dst = std::move(staged);
}
