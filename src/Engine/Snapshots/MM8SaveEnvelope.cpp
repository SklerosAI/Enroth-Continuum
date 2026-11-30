#include "MM8SaveEnvelope.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include "Library/Lod/LodSnapshots.h"

#include "Utility/Exception.h"
#include "Utility/String/Ascii.h"
#include "Utility/Unaligned.h"

// MM8-Rel.exe's save routine writes these fixed byte counts. Their payload meanings are not inferred here.
static constexpr std::array<std::pair<std::string_view, size_t>, 7> requiredEntries = {{
    {"header.bin", 100}, {"party.bin", 598132}, {"clock.bin", 40}, {"overlay.bin", 1008},
    {"npcdata.bin", 41876}, {"npcgroup.bin", 102}, {"schedule.bin", 324},
}};

template<size_t N>
static std::string readName(const std::array<char, N> &bytes) {
    const auto end = std::ranges::find(bytes, '\0');
    return std::string(bytes.begin(), end);
}

static bool regionFits(size_t offset, size_t size, size_t limit) {
    return offset <= limit && size <= limit - offset;
}

const MM8SaveEnvelopeEntry &MM8SaveEnvelope::find(std::string_view name) const {
    const std::string normalized = ascii::toLower(name);
    for (const auto &entry : _entries)
        if (ascii::toLower(entry.name) == normalized)
            return entry;
    throw Exception("MM8 save envelope has no entry '{}'", name);
}

Blob MM8SaveEnvelope::read(std::string_view name) const {
    const auto &entry = find(name);
    auto replacement = _replacements.find(ascii::toLower(entry.name));
    if (replacement != _replacements.end())
        return Blob::share(replacement->second);
    return _archive.subBlob(entry.offset, entry.size);
}

void MM8SaveEnvelope::replace(std::string_view name, Blob bytes) {
    const auto &entry = find(name);
    if (bytes.size() != entry.size)
        throw Exception("MM8 save envelope entry '{}' needs {} bytes, got {}", entry.name, entry.size, bytes.size());
    _replacements.insert_or_assign(ascii::toLower(entry.name), std::move(bytes));
}

void deserialize(const Blob &src, MM8SaveEnvelope *dst) {
    constexpr size_t indexStart = sizeof(LodHeader_MM6) + sizeof(LodEntry_MM6);
    if (src.size() < indexStart)
        throw Exception("MM8 save envelope has a truncated header");
    const auto *bytes = static_cast<const char *>(src.data());
    const LodHeader_MM6 header = readUnaligned<LodHeader_MM6>(bytes);
    const LodEntry_MM6 root = readUnaligned<LodEntry_MM6>(bytes + sizeof(header));
    if (header.signature != std::array<char, 4>{'L', 'O', 'D', '\0'} || readName(header.version) != "MMVII" ||
        header.numDirectories != 1)
        throw Exception("MM8 save envelope needs a single-directory MMVII LOD");
    const size_t indexSize = static_cast<size_t>(root.numItems) * sizeof(LodEntry_MM6);
    if (root.dataOffset < indexStart || !regionFits(root.dataOffset, root.dataSize, src.size()) ||
        root.dataSize < indexSize)
        throw Exception("MM8 save envelope has an invalid directory region");

    MM8SaveEnvelope staged;
    staged._archive = Blob::share(src);
    staged._entries.reserve(root.numItems);
    std::unordered_set<std::string> names;
    for (size_t i = 0; i < root.numItems; i++) {
        const auto record = readUnaligned<LodEntry_MM6>(bytes + root.dataOffset + i * sizeof(LodEntry_MM6));
        const std::string name = readName(record.name);
        if (name.empty() || record.numItems != 0 || record.dataOffset < indexSize ||
            !regionFits(record.dataOffset, record.dataSize, root.dataSize))
            throw Exception("MM8 save envelope has an invalid entry at directory position {}", i);
        if (!names.insert(ascii::toLower(name)).second)
            throw Exception("MM8 save envelope has duplicate entry '{}'", name);
        staged._entries.push_back({name, static_cast<size_t>(root.dataOffset) + record.dataOffset, record.dataSize});
    }

    // Check regions in offset order without changing the archive's directory order.
    std::vector<MM8SaveEnvelopeEntry> regions = staged._entries;
    std::ranges::sort(regions, {}, &MM8SaveEnvelopeEntry::offset);
    size_t previousEnd = root.dataOffset + indexSize;
    for (const auto &entry : regions) {
        if (entry.size == 0)
            continue;
        if (entry.offset < previousEnd)
            throw Exception("MM8 save envelope entry '{}' overlaps another payload", entry.name);
        previousEnd = entry.offset + entry.size;
    }
    if (names.contains("ec8party.bin"))
        throw Exception("MM8 native save envelope contains a conflicting port party record");
    for (const auto &[name, size] : requiredEntries) {
        const auto &entry = staged.find(name);
        if (entry.size != size)
            throw Exception("MM8 save envelope entry '{}' has {} bytes, expected {}", name, entry.size, size);
    }
    *dst = std::move(staged);
}

void serialize(const MM8SaveEnvelope &src, Blob *dst) {
    if (src._entries.empty())
        throw Exception("Cannot write an uninitialized MM8 save envelope");
    if (src._replacements.empty()) {
        *dst = Blob::share(src._archive);
        return;
    }
    std::string bytes(src._archive.str());
    for (const auto &[name, replacement] : src._replacements) {
        const auto &entry = src.find(name);
        if (replacement.size() != entry.size)
            throw Exception("MM8 save envelope replacement changed size");
        if (entry.size)
            std::memcpy(bytes.data() + entry.offset, replacement.data(), entry.size);
    }
    *dst = Blob::fromString(std::move(bytes));
}
