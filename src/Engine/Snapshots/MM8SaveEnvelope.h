#pragma once

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Utility/Memory/Blob.h"

/** An entry's location in a structurally accepted native MM8 save LOD. Payload semantics remain unverified. */
struct MM8SaveEnvelopeEntry {
    std::string name;
    size_t offset = 0;
    size_t size = 0;
};

/** An explicitly supplied file in a complete new native-shaped container. Names must be unique ignoring ASCII case. */
struct MM8SaveEnvelopeFile {
    std::string name;
    Blob bytes;
};

/** Native readers have a 300-entry buffer. Port sessions explicitly opt into the uint16 directory domain. */
enum class MM8SaveOutputPolicy { NATIVE_COMPATIBLE, PORT_SESSION };

/**
 * Lossless inspection and rewriting of an MM8-shaped native save envelope. Keeps all original bytes,
 * including opaque party/schedule payloads, unknown entries, ordering, padding and reserved metadata.
 * This does not decode a playable session or establish native save compatibility, and has no runtime admission.
 */
class MM8SaveEnvelope {
 public:
    std::span<const MM8SaveEnvelopeEntry> entries() const { return _entries; }
    Blob read(std::string_view name) const;

    /** Replaces an existing payload, preserving all unrelated bytes. Required entries retain their fixed sizes. */
    void replace(std::string_view name, Blob bytes, MM8SaveOutputPolicy policy = MM8SaveOutputPolicy::NATIVE_COMPATIBLE);

    /** Replaces an existing case-insensitive owner or inserts a new, printable ASCII filename of at most 15 bytes. */
    void upsert(std::string_view name, Blob bytes, MM8SaveOutputPolicy policy = MM8SaveOutputPolicy::NATIVE_COMPATIBLE);

    /** Caller explicitly owns this optional entry and authorizes removal. Required entries cannot be removed. */
    void removeOwnedOptional(std::string_view name, MM8SaveOutputPolicy policy = MM8SaveOutputPolicy::NATIVE_COMPATIBLE);

 private:
    friend void deserialize(const Blob &src, MM8SaveEnvelope *dst);
    friend void serialize(const MM8SaveEnvelope &src, Blob *dst);
    friend void buildMM8SaveEnvelope(std::span<const MM8SaveEnvelopeFile> files, MM8SaveEnvelope *dst, MM8SaveOutputPolicy policy);
    const MM8SaveEnvelopeEntry &find(std::string_view name) const;
    void rewrite(std::string_view name, const Blob *replacement, bool allowInsertion, MM8SaveOutputPolicy policy);

    Blob _archive;
    std::vector<MM8SaveEnvelopeEntry> _entries;
    std::vector<size_t> _directoryPositions; // Parallel to _entries. A skipped native header stub leaves a gap.
};

/** Validates structure, non-overlapping payloads, unique case-insensitive names and MM8 fixed entry sizes. */
void deserialize(const Blob &src, MM8SaveEnvelope *dst);

/**
 * Returns the current immutable archive. Mutations stage and validate before publication. No-op and equal-size edits
 * preserve all unrelated bytes exactly. Variable edits retain original metadata, directory order, physical gaps and
 * outside-root suffix; empty entry offsets relocate to the rebuilt root end. Newly inserted entries use ASCII lexical
 * placement without reordering existing entries. This does not establish native lookup compatibility for unsorted input.
 */
void serialize(const MM8SaveEnvelope &src, Blob *dst);

/**
 * Builds a complete native-shaped MMVII/32-byte-entry container, root "current", with sorted ASCII filenames.
 * All seven fixed owners must be supplied. Unspecified container metadata is explicitly initialized to zero by this
 * port's writer policy; no native session payload is fabricated. Native-compatible output defaults to 300 entries.
 * Explicit port-session output permits the uint16 directory bound and does not establish native-reader compatibility.
 * The session layer owns required capability declarations and file-size limits. Structural decode and no-op
 * serialization retain larger imported containers losslessly. No IO or admission.
 */
void buildMM8SaveEnvelope(std::span<const MM8SaveEnvelopeFile> files, MM8SaveEnvelope *dst,
                         MM8SaveOutputPolicy policy = MM8SaveOutputPolicy::NATIVE_COMPATIBLE);
