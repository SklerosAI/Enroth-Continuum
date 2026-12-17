#include "MM8PartyContinuation.h"

#include "MM8SpriteCarrier.h"

#include <bit>
#include <cmath>
#include <cstddef>
#include <limits>
#include <memory>
#include <span>
#include <string>
#include <type_traits>
#include <utility>

#include "Engine/Party.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

#include "MM8PartyRecord.h"

static_assert(std::is_nothrow_move_assignable_v<Party>);

static uint64_t readUnsigned(std::span<const std::byte> bytes, size_t offset, size_t width) {
    uint64_t value = 0;
    for (size_t i = 0; i < width; ++i)
        value |= static_cast<uint64_t>(std::to_integer<unsigned int>(bytes[offset + i])) << (8 * i);
    return value;
}

static int64_t readSigned(std::span<const std::byte> bytes, size_t offset, size_t width) {
    const uint64_t value = readUnsigned(bytes, offset, width);
    return width == 8 ? std::bit_cast<int64_t>(value) : std::bit_cast<int32_t>(static_cast<uint32_t>(value));
}

static void writeInteger(std::string *bytes, size_t offset, size_t width, uint64_t value) {
    for (size_t i = 0; i < width; ++i)
        (*bytes)[offset + i] = static_cast<char>((value >> (8 * i)) & 255);
}

static void requireWidths(const MM8PartyContinuation &fields) {
    for (int64_t value : {fields.yaw, fields.pitch, fields.stableFlightZ, fields.standingFacet, fields.hazardDeadlineTicks, fields.fallStartZ,
                          fields.velocity[0], fields.velocity[1], fields.velocity[2], fields.carriedSpriteIndex})
        if (value < INT32_MIN || value > INT32_MAX)
            throw Exception("MM8 continuation scalar exceeds its signed32 backing");
    if (fields.flying > UINT32_MAX || fields.partyFlags > UINT32_MAX)
        throw Exception("MM8 continuation flags exceed their unsigned32 backing");
    for (uint64_t value : fields.artifacts)
        if (value > UINT8_MAX)
            throw Exception("MM8 artifact receipt exceeds its native byte");
}

template<size_t Size>
static void readTimes(std::span<const std::byte> bytes, size_t offset, std::array<int64_t, Size> *dst) {
    for (size_t i = 0; i < Size; ++i)
        (*dst)[i] = readSigned(bytes, offset + 8 * i, 8);
}

template<size_t Size>
static void writeTimes(std::string *bytes, size_t offset, const std::array<int64_t, Size> &src) {
    for (size_t i = 0; i < Size; ++i)
        writeInteger(bytes, offset + 8 * i, 8, static_cast<uint64_t>(src[i]));
}

static void requireTimeCapacity(int64_t ticks) {
    if (ticks < INT64_MIN / Duration::GAME_SECONDS_IN_REALTIME_SECOND ||
        ticks > INT64_MAX / Duration::GAME_SECONDS_IN_REALTIME_SECOND)
        throw Exception("MM8 continuation time exceeds runtime conversion capacity");
    const int64_t days = (ticks * Duration::GAME_SECONDS_IN_REALTIME_SECOND / Duration::TICKS_PER_REALTIME_SECOND) / 86400;
    if (days < std::numeric_limits<int>::min() || days > std::numeric_limits<int>::max())
        throw Exception("MM8 continuation time exceeds runtime signed civil-day capacity");
}

static int64_t requireEventTime(int64_t ticks) {
    constexpr int64_t epoch = Duration::fromYears(1172).ticks();
    if (ticks < 0 || ticks > INT64_MAX - epoch)
        throw Exception("MM8 event/regen timestamp is outside supported nonnegative runtime time");
    requireTimeCapacity(ticks);
    requireTimeCapacity(ticks + epoch);
    return ticks + epoch;
}

static void requireRuntimeFields(const MM8PartyContinuation &fields, const Party &party, const MM8SpriteCarrierContext *carrier) {
    if (party.pCharacters.gameTitle() != GameTitle::MM8)
        throw Exception("MM8 continuation projection needs an MM8 Party");
    requireWidths(fields);
    if (carrier)
        carrier->requireMatch(fields.partyFlags, fields.carriedSpriteIndex);
    else if (fields.partyFlags & 0x800)
        throw Exception("Active native MM8 sprite carrying requires a complete current-map owner");
    if (fields.flying > 1)
        throw Exception("MM8 flying field is not a canonical runtime boolean");
    for (uint64_t value : fields.artifacts)
        if (value > 1)
            throw Exception("MM8 artifact receipt is not a canonical runtime boolean");
    for (int64_t value : fields.velocity)
        if (static_cast<double>(static_cast<float>(value)) != static_cast<double>(value))
            throw Exception("Native MM8 velocity has no exact runtime float representation");
    const int64_t newTime = requireEventTime(party.playing_time.ticks());
    const int64_t oldTime = requireEventTime(fields.lastRegenerationTicks);
    constexpr int64_t interval = Duration::fromMinutes(5).ticks();
    const int64_t loUp = (oldTime + interval - 1) / interval * interval;
    const int64_t hiDown = (newTime - 1) / interval * interval;
    const int64_t intervals = (hiDown - loUp) / interval + 1;
    if (intervals < INT32_MIN || intervals > INT32_MAX)
        throw Exception("MM8 regeneration interval count exceeds runtime signed-int capacity");
    for (size_t i = 1; i < fields.banTicks.size(); ++i) {
        const int64_t ticks = fields.banTicks[i];
        requireTimeCapacity(ticks);
        const int64_t now = party.playing_time.ticks();
        if (ticks < INT64_MIN + now)
            throw Exception("MM8 ban deadline difference exceeds signed64 capacity");
        requireTimeCapacity(ticks - now);
    }
    for (int64_t ticks : fields.counterTicks)
        requireEventTime(ticks);
    for (int64_t ticks : fields.historyTicks)
        requireEventTime(ticks);
    for (int64_t ticks : fields.specialDateTicks)
        requireEventTime(ticks);
}

static int64_t captureVelocity(float value) {
    const double widened = value;
    if (!std::isfinite(widened) || widened < INT32_MIN || widened > INT32_MAX || std::trunc(widened) != widened)
        throw Exception("Runtime MM8 velocity has no exact native signed32 representation");
    return static_cast<int64_t>(widened);
}

MM8PartyContinuation readMM8PartyContinuation(const MM8PartyRecord &src) {
    const auto bytes = src.bytes();
    MM8PartyContinuation result;
    result.yaw = readSigned(bytes, 0x6D0, 4);
    result.pitch = readSigned(bytes, 0x6D4, 4);
    for (size_t i = 0; i < 3; ++i)
        result.velocity[i] = readSigned(bytes, 0x6F0 + 4 * i, 4);
    result.stableFlightZ = readSigned(bytes, 0x700, 4);
    result.standingFacet = readSigned(bytes, 0x704, 4);
    result.hazardDeadlineTicks = readSigned(bytes, 0x70C, 4);
    result.fallStartZ = readSigned(bytes, 0x710, 4);
    result.flying = readUnsigned(bytes, 0x714, 4);
    result.partyFlags = readUnsigned(bytes, 0x5BBF8, 4);
    result.carriedSpriteIndex = readSigned(bytes, 0x9E8, 4);
    for (size_t i = 0; i < result.artifacts.size(); ++i)
        result.artifacts[i] = readUnsigned(bytes, 0x7D4 + i, 1);
    result.lastRegenerationTicks = readSigned(bytes, 0x34, 8);
    readTimes(bytes, 0x344, &result.banTicks);
    readTimes(bytes, 0x4EC, &result.counterTicks);
    readTimes(bytes, 0x53C, &result.historyTicks);
    readTimes(bytes, 0x624, &result.specialDateTicks);
    return result;
}

void replaceMM8PartyContinuation(const MM8PartyContinuation &fields, MM8PartyRecord *dst) {
    requireWidths(fields);
    const auto original = dst->bytes();
    std::string bytes(reinterpret_cast<const char *>(original.data()), original.size());
    writeInteger(&bytes, 0x6D0, 4, static_cast<uint64_t>(fields.yaw));
    writeInteger(&bytes, 0x6D4, 4, static_cast<uint64_t>(fields.pitch));
    for (size_t i = 0; i < 3; ++i)
        writeInteger(&bytes, 0x6F0 + 4 * i, 4, static_cast<uint64_t>(fields.velocity[i]));
    writeInteger(&bytes, 0x700, 4, static_cast<uint64_t>(fields.stableFlightZ));
    writeInteger(&bytes, 0x70C, 4, static_cast<uint64_t>(fields.hazardDeadlineTicks));
    writeInteger(&bytes, 0x704, 4, static_cast<uint64_t>(fields.standingFacet));
    writeInteger(&bytes, 0x710, 4, static_cast<uint64_t>(fields.fallStartZ));
    writeInteger(&bytes, 0x714, 4, fields.flying);
    writeInteger(&bytes, 0x5BBF8, 4, fields.partyFlags);
    writeInteger(&bytes, 0x9E8, 4, static_cast<uint64_t>(fields.carriedSpriteIndex));
    for (size_t i = 0; i < fields.artifacts.size(); ++i)
        writeInteger(&bytes, 0x7D4 + i, 1, fields.artifacts[i]);
    writeInteger(&bytes, 0x34, 8, static_cast<uint64_t>(fields.lastRegenerationTicks));
    writeTimes(&bytes, 0x344, fields.banTicks);
    writeTimes(&bytes, 0x4EC, fields.counterTicks);
    writeTimes(&bytes, 0x53C, fields.historyTicks);
    writeTimes(&bytes, 0x624, fields.specialDateTicks);
    MM8PartyRecord staged(Blob::fromString(std::move(bytes)));
    *dst = std::move(staged);
}

void applyMM8PartyContinuation(const MM8PartyRecord &src, Party *dst, const MM8SpriteCarrierContext *carrier) {
    const MM8PartyContinuation fields = readMM8PartyContinuation(src);
    requireRuntimeFields(fields, *dst, carrier);
    auto staged = std::make_unique<Party>(*dst);
    staged->_viewYaw = static_cast<int>(fields.yaw);
    staged->_viewPitch = static_cast<int>(fields.pitch);
    staged->velocity = Vec3f(fields.velocity[0], fields.velocity[1], fields.velocity[2]);
    staged->sPartySavedFlightZ = static_cast<int>(fields.stableFlightZ);
    // Native DoPrepareWorld46411C clears Party+704 before loading either map kind. Never publish a saved
    // map-local contact index; the world builder selects its indoor comparison seed or outdoor no-contact state.
    staged->floor_face_id = -1;
    staged->_6FC_water_lava_timer = Time::fromTicks(fields.hazardDeadlineTicks);
    staged->uFallStartZ = static_cast<int>(fields.fallStartZ);
    staged->bFlying = static_cast<unsigned int>(fields.flying);
    staged->uFlags = PartyFlags(std::bit_cast<int32_t>(static_cast<uint32_t>(fields.partyFlags)));
    staged->mm8CarriedSpriteIndex = static_cast<int32_t>(fields.carriedSpriteIndex);
    for (size_t i = 0; i < fields.artifacts.size(); ++i)
        staged->mm8GeneratedArtifacts[i] = fields.artifacts[i] != 0;
    staged->last_regenerated = Time::fromTicks(fields.lastRegenerationTicks);
    for (int row = 1; row <= 52; ++row)
        staged->PartyTimes.shopBanTimes[static_cast<HouseId>(row)] = Time::fromTicks(fields.banTicks[row]);
    for (size_t i = 0; i < fields.counterTicks.size(); ++i)
        staged->PartyTimes.CounterEventValues[i] = Time::fromTicks(fields.counterTicks[i]);
    for (size_t i = 0; i < fields.historyTicks.size(); ++i)
        staged->PartyTimes.HistoryEventTimes[i] = Time::fromTicks(fields.historyTicks[i]);
    for (size_t i = 0; i < fields.specialDateTicks.size(); ++i)
        staged->PartyTimes._s_times[i] = Time::fromTicks(fields.specialDateTicks[i]);
    *dst = std::move(*staged);
}

void captureMM8PartyContinuation(const Party &src, const MM8PartyRecord &original, MM8PartyRecord *dst,
                                  const MM8SpriteCarrierContext *carrier) {
    MM8PartyContinuation fields = readMM8PartyContinuation(original);
    fields.yaw = src._viewYaw;
    fields.pitch = src._viewPitch;
    fields.velocity = {captureVelocity(src.velocity.x), captureVelocity(src.velocity.y), captureVelocity(src.velocity.z)};
    fields.stableFlightZ = src.sPartySavedFlightZ;
    fields.hazardDeadlineTicks = src._6FC_water_lava_timer.ticks();
    fields.fallStartZ = src.uFallStartZ;
    fields.flying = src.bFlying;
    fields.partyFlags = std::bit_cast<uint32_t>(std::to_underlying(src.uFlags));
    fields.carriedSpriteIndex = src.mm8CarriedSpriteIndex;
    for (size_t i = 0; i < fields.artifacts.size(); ++i)
        fields.artifacts[i] = src.mm8GeneratedArtifacts[i];
    fields.lastRegenerationTicks = src.last_regenerated.ticks();
    for (int row = 1; row <= 52; ++row)
        fields.banTicks[row] = src.PartyTimes.shopBanTimes[static_cast<HouseId>(row)].ticks();
    for (size_t i = 0; i < fields.counterTicks.size(); ++i)
        fields.counterTicks[i] = src.PartyTimes.CounterEventValues[i].ticks();
    for (size_t i = 0; i < fields.historyTicks.size(); ++i)
        fields.historyTicks[i] = src.PartyTimes.HistoryEventTimes[i].ticks();
    for (size_t i = 0; i < fields.specialDateTicks.size(); ++i)
        fields.specialDateTicks[i] = src.PartyTimes._s_times[i].ticks();
    requireRuntimeFields(fields, src, carrier);
    MM8PartyRecord staged = original;
    replaceMM8PartyContinuation(fields, &staged);
    *dst = std::move(staged);
}
