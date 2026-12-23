#pragma once

#include <cstddef>

#include "Utility/Memory/Blob.h"

struct IndoorLocation_MM8;
struct OutdoorLocation_MM8;
struct IndoorDelta_MM8;
struct OutdoorDelta_MM8;
class MM8MapEntityContext;

/** Explicit per-entry port resource policy, not an actor/chest/gameplay count limit. */
inline constexpr size_t MM8_MAX_MAP_ENTRY_BYTES = 64 * 1024 * 1024;

/**
 * Bounded raw/native LOD compression decoding. Checks source/declaration/framing before fixed-capacity inflation;
 * exact declared output and compressed-stream EOF are required. Never delegates to an unbounded growth decoder.
 */
Blob decodeMM8MapEntry(const Blob &src);

/** All counted/presized base records, including nested outdoor model data, are checked before vector allocation. */
void decodeMM8IndoorBase(const Blob &src, IndoorLocation_MM8 *dst);
void decodeMM8OutdoorBase(const Blob &src, OutdoorLocation_MM8 *dst);

/**
 * Checks complete MM8 wire shape before allocation, using explicit raw base geometry/door counts and native actor
 * stride. Includes100 native notes and exactly zero or four optional footer bytes. Semantic IDs, note counts,
 * resource references and gameplay admission remain separate. Heap staging leaves dst unchanged on refusal.
 */
void decodeMM8IndoorDelta(const Blob &src, const IndoorLocation_MM8 &base, IndoorDelta_MM8 *dst);
void decodeMM8OutdoorDelta(const Blob &src, const OutdoorLocation_MM8 &base, OutdoorDelta_MM8 *dst);

/**
 * Decodes an original session delta and clears out-of-width spell PID words on ordinary ground items.
 * Returns a replacement wire entry only when a repair was needed.
 */
Blob decodeMM8OriginalIndoorDelta(const Blob &src, const IndoorLocation_MM8 &base, const MM8MapEntityContext &context, IndoorDelta_MM8 *dst);
Blob decodeMM8OriginalOutdoorDelta(const Blob &src, const OutdoorLocation_MM8 &base, const MM8MapEntityContext &context, OutdoorDelta_MM8 *dst);
