#include "MM8DateSchedule.h"

#include <bit>
#include <limits>
#include <string>
#include <utility>

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static constexpr int64_t maximumDateTicks = ((int64_t{std::numeric_limits<int32_t>::max()} + 1) * 128 - 1) / 30;

static uint64_t readDateWord(const unsigned char *bytes, size_t width) {
    uint64_t result = 0;
    for (size_t i = 0; i < width; i++)
        result |= static_cast<uint64_t>(bytes[i]) << (8 * i);
    return result;
}

static void writeDateWord(char *bytes, size_t width, uint64_t value) {
    for (size_t i = 0; i < width; i++)
        bytes[i] = static_cast<char>(value >> (8 * i));
}

void deserialize(const Blob &src, MM8DateSchedule *dst) {
    if (src.size() != 324)
        throw Exception("Native MM8 date schedule needs exactly324 bytes");
    MM8DateSchedule staged;
    const auto *bytes = static_cast<const unsigned char *>(src.data());
    for (size_t i = 0; i < staged.records.size(); i++) {
        auto &record = staged.records[i];
        const auto *row = bytes + i * 32;
        record.lastFiringTicks = std::bit_cast<int64_t>(readDateWord(row, 8));
        record.id = readDateWord(row + 8, 4);
        record.yearPlusOne = readDateWord(row + 12, 4);
        record.eventId = readDateWord(row + 16, 4);
        record.triggerStep = readDateWord(row + 20, 4);
        for (size_t j = 0; j < 4; j++)
            record.dateOperands[j] = row[24 + j];
        record.enabled = row[28];
        record.enableAfter = row[29];
        record.padding = {row[30], row[31]};
    }
    staged.count = std::bit_cast<int32_t>(static_cast<uint32_t>(readDateWord(bytes + 320, 4)));
    *dst = staged;
}

void serialize(const MM8DateSchedule &src, Blob *dst) {
    std::string bytes(324, '\0');
    for (size_t i = 0; i < src.records.size(); i++) {
        const auto &record = src.records[i];
        auto *row = bytes.data() + i * 32;
        writeDateWord(row, 8, static_cast<uint64_t>(record.lastFiringTicks));
        writeDateWord(row + 8, 4, record.id);
        writeDateWord(row + 12, 4, record.yearPlusOne);
        writeDateWord(row + 16, 4, record.eventId);
        writeDateWord(row + 20, 4, record.triggerStep);
        for (size_t j = 0; j < 4; j++)
            row[24 + j] = static_cast<char>(record.dateOperands[j]);
        row[28] = static_cast<char>(record.enabled);
        row[29] = static_cast<char>(record.enableAfter);
        row[30] = static_cast<char>(record.padding[0]);
        row[31] = static_cast<char>(record.padding[1]);
    }
    writeDateWord(bytes.data() + 320, 4, static_cast<uint32_t>(src.count));
    *dst = Blob::fromString(std::move(bytes));
}

MM8DateSchedule makeFreshMM8DateSchedule() {
    MM8DateSchedule result;
    for (auto &record : result.records) {
        record.id = std::numeric_limits<uint32_t>::max();
        record.yearPlusOne = std::numeric_limits<uint32_t>::max();
    }
    return result;
}

void validateMM8DateScheduleForRuntime(const MM8DateSchedule &src) {
    if (src.count < 0 || src.count > 9)
        throw Exception("Native MM8 date schedule count is outside the supported producer range");
    for (int32_t i = 0; i < src.count; ++i) {
        const auto &record = src.records[i];
        if (!record.enabled)
            continue;
        if (record.lastFiringTicks < 0 || record.lastFiringTicks > maximumDateTicks)
            throw Exception("MM8 date evaluation exceeds native signed32 calendar seconds");
        if (record.eventId > std::numeric_limits<uint16_t>::max() || record.triggerStep > std::numeric_limits<uint8_t>::max())
            throw Exception("MM8 date callback exceeds native EVT event/step widths");
    }
}

void validateMM8DateScheduleForRuntime(const MM8DateSchedule &src, int64_t playingTicks) {
    validateMM8DateScheduleForRuntime(src);
    for (int32_t i = 0; i < src.count; ++i)
        if (src.records[i].enabled && (playingTicks < 0 || playingTicks > maximumDateTicks))
            throw Exception("MM8 enabled date bank exceeds the current native signed32 calendar range");
}
