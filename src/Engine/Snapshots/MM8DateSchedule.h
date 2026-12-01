#pragma once

#include <array>
#include <cstdint>

class Blob;

/** Native date-trigger record; names retain native operand identities without inventing calendar interpretations. */
struct MM8DateScheduleRecord {
    int64_t lastFiringTicks = 0;
    uint32_t id = 0;
    uint32_t yearPlusOne = 0;
    uint32_t eventId = 0;
    uint32_t triggerStep = 0;
    std::array<uint8_t, 4> dateOperands = {};
    uint8_t enabled = 0;
    uint8_t enableAfter = 0;
    std::array<uint8_t, 2> padding = {};
    bool operator==(const MM8DateScheduleRecord &) const = default;
};

struct MM8DateSchedule {
    std::array<MM8DateScheduleRecord, 10> records;
    int32_t count = 0;
    bool operator==(const MM8DateSchedule &) const = default;
};

/** Exact324-byte raw storage; arbitrary count, flags, padding and dormant records remain lossless. */
void deserialize(const Blob &src, MM8DateSchedule *dst);
void serialize(const MM8DateSchedule &src, Blob *dst);

/** Native empty constructor defaults over explicit port-zero unspecified bytes; this is not an allzero bank. */
MM8DateSchedule makeFreshMM8DateSchedule();

/**
 * Only the empty-bank capability is implemented. Caller supplies independently established opcode61/62 absence.
 * Nonempty banks, invalid native producer counts and date-opcode maps refuse; generic map timers are unrelated.
 */
void requireMM8EmptyDateSchedule(const MM8DateSchedule &src, bool usesDateOpcodes);
