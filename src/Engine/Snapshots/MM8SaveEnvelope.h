#pragma once

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "Utility/Memory/Blob.h"

/** An entry's location in a structurally accepted native MM8 save LOD. Payload semantics remain unverified. */
struct MM8SaveEnvelopeEntry {
    std::string name;
    size_t offset = 0;
    size_t size = 0;
};

/**
 * Lossless inspection and fixed-size rewriting of an MM8-shaped native save envelope. Keeps all original bytes,
 * including opaque party/schedule payloads, unknown entries, ordering, padding and reserved metadata.
 * This does not decode a playable session or establish native save compatibility, and has no runtime admission.
 */
class MM8SaveEnvelope {
 public:
    std::span<const MM8SaveEnvelopeEntry> entries() const { return _entries; }
    Blob read(std::string_view name) const;

    /** Replaces an existing payload of exactly the same size. Variable-size layout changes are refused. */
    void replace(std::string_view name, Blob bytes);

 private:
    friend void deserialize(const Blob &src, MM8SaveEnvelope *dst);
    friend void serialize(const MM8SaveEnvelope &src, Blob *dst);
    const MM8SaveEnvelopeEntry &find(std::string_view name) const;

    Blob _archive;
    std::vector<MM8SaveEnvelopeEntry> _entries;
    std::unordered_map<std::string, Blob> _replacements;
};

/** Validates structure, non-overlapping payloads, unique case-insensitive names and MM8 fixed entry sizes. */
void deserialize(const Blob &src, MM8SaveEnvelope *dst);

/** Preserves the original archive byte for byte except explicitly replaced, equal-sized payloads. */
void serialize(const MM8SaveEnvelope &src, Blob *dst);
