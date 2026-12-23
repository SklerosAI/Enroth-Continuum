#include "MM8SaveEnvelope.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <limits>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include "Library/Lod/LodSnapshots.h"

#include "Utility/Exception.h"
#include "Utility/String/Ascii.h"
#include "Utility/Unaligned.h"

#include "Utility/AcceptanceRed.h"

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

static size_t checkedWireSize(size_t value) {
    if (value > std::numeric_limits<uint32_t>::max())
        throw Exception("MM8 save envelope exceeds its 32-bit wire size");
    return value;
}

static void appendBytes(std::string *dst, std::string_view bytes) {
    if (bytes.size() > std::numeric_limits<uint32_t>::max() - checkedWireSize(dst->size()))
        throw Exception("MM8 save envelope exceeds its 32-bit wire size");
    if (!bytes.empty())
        dst->append(bytes);
}

static void validateOutputCount(size_t count, MM8SaveOutputPolicy policy) {
    switch (policy) {
    case MM8SaveOutputPolicy::NATIVE_COMPATIBLE:
        if (count > 300) // MM8-Rel.exe 0x460ACE checks the original reader's fixed 300-entry buffer.
            throw Exception("MM8 native-compatible output supports at most 300 entries");
        break;
    case MM8SaveOutputPolicy::PORT_SESSION:
        if (count > std::numeric_limits<uint16_t>::max())
            throw Exception("MM8 port-session output exceeds its 16-bit directory count");
        break;
    default:
        throw Exception("Unknown MM8 save output policy");
    }
}

static void validateNewName(std::string_view name) {
    if (name.empty() || name.size() > 15 || name == "." || name == ".." || ascii::toLower(name) == "ec8party.bin")
        throw Exception("Invalid new MM8 save entry name");
    for (unsigned char c : name)
        if (c < 33 || c > 126 || c == '/' || c == '\\' || c == ':')
            throw Exception("Invalid new MM8 save entry name");
}

static void validateRequiredSize(std::string_view name, size_t size, bool removing) {
    for (const auto &[required, expected] : requiredEntries)
        if (ascii::toLower(name) == required && (removing || size != expected))
            throw Exception("MM8 save envelope entry '{}' must retain {} bytes", required, expected);
    checkedWireSize(size);
}

Blob MM8SaveEnvelope::read(std::string_view name) const {
    const auto &entry = find(name);
    return _archive.subBlob(entry.offset, entry.size);
}

void MM8SaveEnvelope::replace(std::string_view name, Blob bytes, MM8SaveOutputPolicy policy) {
    find(name);
    rewrite(name, &bytes, false, policy);
}

void MM8SaveEnvelope::upsert(std::string_view name, Blob bytes, MM8SaveOutputPolicy policy) {
    rewrite(name, &bytes, true, policy);
}

void MM8SaveEnvelope::removeOwnedOptional(std::string_view name, MM8SaveOutputPolicy policy) {
    find(name);
    rewrite(name, nullptr, false, policy);
}

void MM8SaveEnvelope::rewrite(std::string_view name, const Blob *replacement, bool allowInsertion, MM8SaveOutputPolicy policy) {
    if (_entries.empty())
        throw Exception("Cannot rewrite an uninitialized MM8 save envelope");
    const std::string key = ascii::toLower(name);
    const auto target = std::ranges::find_if(_entries, [&](const auto &entry) { return ascii::toLower(entry.name) == key; });
    const bool inserting = target == _entries.end();
    if (inserting && (!allowInsertion || !replacement))
        throw Exception("MM8 save envelope has no entry '{}'", name);
    if (inserting)
        validateNewName(name);
    validateRequiredSize(name, replacement ? replacement->size() : 0, !replacement);
    const size_t count = _entries.size() + (inserting ? 1 : 0) - (replacement ? 0 : 1);
    validateOutputCount(count, policy);

    if (!inserting && replacement && replacement->size() == target->size) {
        std::string bytes(_archive.str());
        if (target->size)
            std::memcpy(bytes.data() + target->offset, replacement->data(), target->size);
        MM8SaveEnvelope staged;
        deserialize(Blob::fromString(std::move(bytes)), &staged);
        *this = std::move(staged);
        return;
    }

    const auto root = readUnaligned<LodEntry_MM6>(static_cast<const char *>(_archive.data()) + sizeof(LodHeader_MM6));
    struct PlannedEntry {
        LodEntry_MM6 record;
        Blob payload;
        size_t originalIndex;
        bool emitted = false;
    };
    std::vector<PlannedEntry> plan;
    plan.reserve(count);
    for (size_t i = 0; i < _entries.size(); i++) {
        const auto &entry = _entries[i];
        if (!replacement && ascii::toLower(entry.name) == key)
            continue;
        const size_t directoryPosition = acceptanceRed("original-directory") ? i : _directoryPositions[i];
        auto record = readUnaligned<LodEntry_MM6>(static_cast<const char *>(_archive.data()) + root.dataOffset + directoryPosition * sizeof(LodEntry_MM6));
        Blob payload = replacement && ascii::toLower(entry.name) == key ? Blob::share(*replacement) : _archive.subBlob(entry.offset, entry.size);
        record.dataSize = checkedWireSize(payload.size());
        plan.push_back({record, std::move(payload), i});
    }
    if (inserting) {
        LodEntry_MM6 record = {};
        std::memcpy(record.name.data(), name.data(), name.size());
        record.dataSize = checkedWireSize(replacement->size());
        auto position = std::ranges::find_if(plan, [&](const auto &entry) { return ascii::toLower(readName(entry.record.name)) > key; });
        plan.insert(position, {record, Blob::share(*replacement), _entries.size()});
    }

    std::string bytes(_archive.str().substr(0, root.dataOffset));
    appendBytes(&bytes, std::string(plan.size() * sizeof(LodEntry_MM6), '\0'));
    std::vector<size_t> plannedIndexes(_entries.size(), plan.size());
    for (size_t i = 0; i < plan.size(); ++i)
        if (plan[i].originalIndex < _entries.size())
            plannedIndexes[plan[i].originalIndex] = i;
    std::vector<size_t> physicalOrder;
    for (size_t i = 0; i < _entries.size(); i++)
        if (_entries[i].size)
            physicalOrder.push_back(i);
    std::ranges::sort(physicalOrder, [&](size_t a, size_t b) { return _entries[a].offset < _entries[b].offset; });
    size_t cursor = root.dataOffset + (acceptanceRed("original-directory") ? _entries.size() * sizeof(LodEntry_MM6) : static_cast<size_t>(root.numItems) * sizeof(LodEntry_MM6));
    for (size_t i : physicalOrder) {
        const auto &original = _entries[i];
        appendBytes(&bytes, _archive.str().substr(cursor, original.offset - cursor));
        const size_t plannedIndex = plannedIndexes[i];
        if (plannedIndex != plan.size()) {
            auto &entry = plan[plannedIndex];
            entry.record.dataOffset = checkedWireSize(bytes.size() - root.dataOffset);
            appendBytes(&bytes, entry.payload.str());
            entry.emitted = true;
        }
        cursor = original.offset + original.size;
    }
    const size_t oldRootEnd = static_cast<size_t>(root.dataOffset) + root.dataSize;
    appendBytes(&bytes, _archive.str().substr(cursor, oldRootEnd - cursor));
    for (auto &entry : plan) {
        if (!entry.emitted && !entry.payload.empty()) {
            entry.record.dataOffset = checkedWireSize(bytes.size() - root.dataOffset);
            appendBytes(&bytes, entry.payload.str());
        }
    }
    const size_t rootSize = checkedWireSize(bytes.size() - root.dataOffset);
    for (size_t i = 0; i < plan.size(); i++) {
        if (!plan[i].record.dataSize)
            plan[i].record.dataOffset = rootSize;
        writeUnaligned(plan[i].record, bytes.data() + root.dataOffset + i * sizeof(LodEntry_MM6));
    }
    auto updatedRoot = root;
    updatedRoot.dataSize = rootSize;
    updatedRoot.numItems = count;
    writeUnaligned(updatedRoot, bytes.data() + sizeof(LodHeader_MM6));
    appendBytes(&bytes, _archive.str().substr(oldRootEnd));
    MM8SaveEnvelope staged;
    deserialize(Blob::fromString(std::move(bytes)), &staged);
    *this = std::move(staged);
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
    staged._directoryPositions.reserve(root.numItems);
    std::unordered_set<std::string> names;
    bool nativeHeaderStubSeen = false;
    for (size_t i = 0; i < root.numItems; i++) {
        const auto record = readUnaligned<LodEntry_MM6>(bytes + root.dataOffset + i * sizeof(LodEntry_MM6));
        const std::string name = readName(record.name);
        if (name.empty() || record.numItems != 0 || record.dataOffset < indexSize ||
            !regionFits(record.dataOffset, record.dataSize, root.dataSize))
            throw Exception("MM8 save envelope has an invalid entry at directory position {}", i);
        if (!names.insert(ascii::toLower(name)).second) {
            // The original game appends a second header.bin stub that holds only the map name. The sorted first one is the header.
            if (acceptanceRed("original-header") || ascii::toLower(name) != "header.bin" || std::exchange(nativeHeaderStubSeen, true))
                throw Exception("MM8 save envelope has duplicate entry '{}'", name);
            continue;
        }
        staged._entries.push_back({name, static_cast<size_t>(root.dataOffset) + record.dataOffset, record.dataSize});
        staged._directoryPositions.push_back(i);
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
    *dst = Blob::share(src._archive);
}

void buildMM8SaveEnvelope(std::span<const MM8SaveEnvelopeFile> files, MM8SaveEnvelope *dst, MM8SaveOutputPolicy policy) {
    validateOutputCount(files.size(), policy);
    std::vector<const MM8SaveEnvelopeFile *> ordered;
    std::unordered_set<std::string> names;
    size_t rootSize = files.size() * sizeof(LodEntry_MM6);
    for (const auto &file : files) {
        validateNewName(file.name);
        validateRequiredSize(file.name, file.bytes.size(), false);
        if (!names.insert(ascii::toLower(file.name)).second)
            throw Exception("MM8 save envelope has duplicate entry '{}'", file.name);
        if (file.bytes.size() > std::numeric_limits<uint32_t>::max() - rootSize)
            throw Exception("MM8 save envelope exceeds its 32-bit wire size");
        rootSize += file.bytes.size();
        ordered.push_back(&file);
    }
    checkedWireSize(sizeof(LodHeader_MM6) + sizeof(LodEntry_MM6) + rootSize);
    for (const auto &[name, size] : requiredEntries)
        if (!names.contains(std::string(name)))
            throw Exception("MM8 save envelope has no entry '{}'", name);
    std::ranges::sort(ordered, [](const auto *a, const auto *b) { return ascii::toLower(a->name) < ascii::toLower(b->name); });

    // Explicit port writer policy for unspecified container bytes, not a claim that native stack tails were zero.
    LodHeader_MM6 header = {};
    header.signature = {'L', 'O', 'D', '\0'};
    std::memcpy(header.version.data(), "MMVII", 5);
    constexpr std::string_view description = "newmaps for MMVII";
    std::memcpy(header.description.data(), description.data(), description.size());
    header.size = 100;
    header.numDirectories = 1;
    LodEntry_MM6 root = {};
    std::memcpy(root.name.data(), "current", 7);
    root.dataOffset = sizeof(header) + sizeof(root);
    root.dataSize = rootSize;
    root.numItems = files.size();
    std::string bytes(root.dataOffset + ordered.size() * sizeof(LodEntry_MM6), '\0');
    writeUnaligned(header, bytes.data());
    writeUnaligned(root, bytes.data() + sizeof(header));
    for (size_t i = 0; i < ordered.size(); i++) {
        const auto &file = *ordered[i];
        LodEntry_MM6 record = {};
        std::memcpy(record.name.data(), file.name.data(), file.name.size());
        record.dataOffset = bytes.size() - root.dataOffset;
        record.dataSize = file.bytes.size();
        writeUnaligned(record, bytes.data() + root.dataOffset + i * sizeof(record));
        appendBytes(&bytes, file.bytes.str());
    }
    MM8SaveEnvelope staged;
    deserialize(Blob::fromString(std::move(bytes)), &staged);
    *dst = std::move(staged);
}
