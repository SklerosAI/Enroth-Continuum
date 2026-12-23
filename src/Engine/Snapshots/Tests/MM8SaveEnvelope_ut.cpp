#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Snapshots/MM8SaveEnvelope.h"

#include "Library/Lod/LodReader.h"
#include "Library/Lod/LodSnapshots.h"
#include "Library/Lod/LodWriter.h"

#include "Utility/Exception.h"
#include "Utility/Streams/BlobOutputStream.h"
#include "Utility/String/Ascii.h"
#include "Utility/Unaligned.h"

static Blob syntheticNativeEnvelope() {
    Blob bytes;
    BlobOutputStream stream(&bytes);
    LodInfo info;
    info.version = LOD_VERSION_MM7;
    info.description = "newmaps for MMVII";
    info.rootName = "chapter";
    LodWriter writer(&stream, std::move(info));
    constexpr std::array<std::pair<std::string_view, size_t>, 7> records = {{
        {"header.bin", 100}, {"party.bin", 598132}, {"clock.bin", 40}, {"overlay.bin", 1008},
        {"npcdata.bin", 41876}, {"npcgroup.bin", 102}, {"schedule.bin", 324},
    }};
    for (const auto &[name, size] : records)
        writer.write(name, Blob::fromString(std::string(size, static_cast<char>(size % 251))));
    writer.write("unknown.bin", Blob::fromString(std::string("opaque\0payload", 14)));
    writer.write("out01.ddm", Blob::fromString("opaque native map delta"));
    writer.close();
    stream.close();
    return bytes;
}

static size_t recordPosition(const std::string &archive, std::string_view name) {
    const auto header = readUnaligned<LodHeader_MM6>(archive.data());
    const auto root = readUnaligned<LodEntry_MM6>(archive.data() + sizeof(header));
    for (size_t i = 0; i < root.numItems; i++) {
        size_t position = root.dataOffset + i * sizeof(LodEntry_MM6);
        const auto entry = readUnaligned<LodEntry_MM6>(archive.data() + position);
        if (std::string_view(entry.name.data(), std::ranges::find(entry.name, '\0') - entry.name.begin()) == name)
            return position;
    }
    throw Exception("Synthetic fixture has no entry '{}'", name);
}

UNIT_TEST(MM8SaveEnvelope, ExactRoundTripPreservesOpaqueMetadataAndUnknownPayloads) {
    std::string original(syntheticNativeEnvelope().str());
    // The generic writer would normalize names and discard this reserved metadata and suffix on a rewrite.
    auto header = readUnaligned<LodHeader_MM6>(original.data());
    header.unk_1[31] = 97;
    writeUnaligned(header, original.data());
    const size_t entryPosition = recordPosition(original, "unknown.bin");
    auto entry = readUnaligned<LodEntry_MM6>(original.data() + entryPosition);
    entry.name[0] = 'U';
    entry.unk_0 = 0x12345678;
    entry.priority = 333;
    writeUnaligned(entry, original.data() + entryPosition);
    original.append("opaque suffix");

    MM8SaveEnvelope envelope;
    deserialize(Blob::fromString(original), &envelope);
    ASSERT_EQ(envelope.entries().size(), 9);
    EXPECT_EQ(envelope.read("UNKNOWN.BIN").str(), std::string_view("opaque\0payload", 14));
    EXPECT_EQ(envelope.read("schedule.bin").size(), 324);
    EXPECT_EQ(envelope.read("party.bin").size(), 598132);
    Blob rewritten;
    serialize(envelope, &rewritten);
    EXPECT_EQ(rewritten.str(), original);
}

UNIT_TEST(MM8SaveEnvelope, FixedSizeReplacementPreservesEveryUnrelatedByte) {
    Blob original = syntheticNativeEnvelope();
    MM8SaveEnvelope envelope;
    deserialize(original, &envelope);
    const MM8SaveEnvelopeEntry *target = nullptr;
    for (const auto &entry : envelope.entries())
        if (entry.name == "header.bin")
            target = &entry;
    ASSERT_NE(target, nullptr);
    std::string expected(original.str());
    const std::string replacement(100, 'x');
    expected.replace(target->offset, target->size, replacement);
    envelope.replace("HEADER.BIN", Blob::fromString(replacement));
    EXPECT_EQ(envelope.read("header.bin").str(), replacement);
    EXPECT_THROW(envelope.replace("header.bin", Blob::fromString("short")), Exception);
    EXPECT_THROW(envelope.replace("missing.bin", Blob::fromString("unknown")), Exception);
    Blob rewritten;
    serialize(envelope, &rewritten);
    EXPECT_EQ(rewritten.str(), expected);
    MM8SaveEnvelope acceptedAgain;
    deserialize(rewritten, &acceptedAgain);
    EXPECT_EQ(acceptedAgain.read("party.bin").str(), envelope.read("party.bin").str());
    EXPECT_EQ(acceptedAgain.read("schedule.bin").str(), envelope.read("schedule.bin").str());
    EXPECT_EQ(acceptedAgain.read("unknown.bin").str(), envelope.read("unknown.bin").str());
}

UNIT_TEST(MM8SaveEnvelope, RejectsMalformedStructureWithoutReplacingPriorEnvelope) {
    Blob valid = syntheticNativeEnvelope();
    MM8SaveEnvelope envelope;
    deserialize(valid, &envelope);
    using Mutation = std::function<void(std::string *)>;
    const std::array<Mutation, 14> mutations = {
        [](auto *s) { s->resize(10); },
        [](auto *s) { s->pop_back(); },
        [](auto *s) { (*s)[0] = 'X'; },
        [](auto *s) { (*s)[4] = 'X'; },
        [](auto *s) {
            auto header = readUnaligned<LodHeader_MM6>(s->data());
            header.numDirectories = 2;
            writeUnaligned(header, s->data());
        },
        [](auto *s) {
            auto root = readUnaligned<LodEntry_MM6>(s->data() + sizeof(LodHeader_MM6));
            root.dataSize = 1;
            writeUnaligned(root, s->data() + sizeof(LodHeader_MM6));
        },
        [](auto *s) {
            auto root = readUnaligned<LodEntry_MM6>(s->data() + sizeof(LodHeader_MM6));
            root.dataOffset = 0;
            writeUnaligned(root, s->data() + sizeof(LodHeader_MM6));
        },
        [](auto *s) {
            const size_t position = recordPosition(*s, "unknown.bin");
            auto entry = readUnaligned<LodEntry_MM6>(s->data() + position);
            entry.dataSize = 0xFFFFFFFF;
            writeUnaligned(entry, s->data() + position);
        },
        [](auto *s) {
            const size_t position = recordPosition(*s, "unknown.bin");
            auto entry = readUnaligned<LodEntry_MM6>(s->data() + position);
            entry.numItems = 1;
            writeUnaligned(entry, s->data() + position);
        },
        [](auto *s) {
            const size_t position = recordPosition(*s, "party.bin");
            auto entry = readUnaligned<LodEntry_MM6>(s->data() + position);
            entry.dataSize--;
            writeUnaligned(entry, s->data() + position);
        },
        [](auto *s) {
            const size_t position = recordPosition(*s, "unknown.bin");
            auto entry = readUnaligned<LodEntry_MM6>(s->data() + position);
            entry.name = {};
            std::memcpy(entry.name.data(), "PARTY.BIN", 9); // Case-insensitive duplicate, not a distinct owner.
            writeUnaligned(entry, s->data() + position);
        },
        [](auto *s) {
            const size_t position = recordPosition(*s, "unknown.bin");
            auto entry = readUnaligned<LodEntry_MM6>(s->data() + position);
            entry.name = {};
            std::memcpy(entry.name.data(), "ec8party.bin", 12);
            writeUnaligned(entry, s->data() + position);
        },
        [](auto *s) {
            const size_t position = recordPosition(*s, "unknown.bin");
            auto entry = readUnaligned<LodEntry_MM6>(s->data() + position);
            entry.dataOffset = readUnaligned<LodEntry_MM6>(s->data() + recordPosition(*s, "party.bin")).dataOffset;
            writeUnaligned(entry, s->data() + position);
        },
        [](auto *s) {
            const size_t position = recordPosition(*s, "unknown.bin");
            auto entry = readUnaligned<LodEntry_MM6>(s->data() + position);
            entry.dataOffset = 0; // Payload points into the directory index itself.
            writeUnaligned(entry, s->data() + position);
        },
    };
    for (size_t i = 0; i < mutations.size(); i++) {
        SCOPED_TRACE(i);
        std::string malformed(valid.str());
        mutations[i](&malformed);
        EXPECT_THROW(deserialize(Blob::fromString(std::move(malformed)), &envelope), Exception);
        Blob unchanged;
        serialize(envelope, &unchanged);
        EXPECT_EQ(unchanged.str(), valid.str());
    }
}

UNIT_TEST(MM8SaveEnvelope, RefusesMissingRequiredOwnersAndUninitializedWrite) {
    Blob original = syntheticNativeEnvelope();
    MM8SaveEnvelope empty;
    Blob output;
    EXPECT_THROW(serialize(empty, &output), Exception);
    constexpr std::array<std::string_view, 7> required = {
        "header.bin", "party.bin", "clock.bin", "overlay.bin", "npcdata.bin", "npcgroup.bin", "schedule.bin",
    };
    for (std::string_view name : required) {
        SCOPED_TRACE(name);
        std::string missing(original.str());
        missing[recordPosition(missing, name)] = 'x';
        EXPECT_THROW(deserialize(Blob::fromString(std::move(missing)), &empty), Exception);
        EXPECT_TRUE(empty.entries().empty());
        std::string wrongSize(original.str());
        const size_t position = recordPosition(wrongSize, name);
        auto entry = readUnaligned<LodEntry_MM6>(wrongSize.data() + position);
        entry.dataSize--;
        writeUnaligned(entry, wrongSize.data() + position);
        EXPECT_THROW(deserialize(Blob::fromString(std::move(wrongSize)), &empty), Exception);
        EXPECT_TRUE(empty.entries().empty());
    }
}

static Blob envelopeBytes(const MM8SaveEnvelope &envelope) {
    Blob result;
    serialize(envelope, &result);
    return result;
}

static std::vector<MM8SaveEnvelopeFile> completeFiles() {
    MM8SaveEnvelope source;
    deserialize(syntheticNativeEnvelope(), &source);
    std::vector<MM8SaveEnvelopeFile> result;
    for (const auto &entry : source.entries())
        result.push_back({entry.name, source.read(entry.name)});
    return result;
}

static Blob opaqueGappedEnvelope() {
    Blob source = syntheticNativeEnvelope();
    MM8SaveEnvelope envelope;
    deserialize(source, &envelope);
    auto header = readUnaligned<LodHeader_MM6>(source.data());
    auto root = readUnaligned<LodEntry_MM6>(static_cast<const char *>(source.data()) + sizeof(header));
    header.unk_0 = 0xFFFFFFFF;
    header.unk_1.fill(static_cast<char>(0xA7));
    root.unk_0 = 0xFEDCBA98;
    root.priority = 0xFFFF;
    root.name[15] = 'R'; // Nonzero tail after the root name's terminator.
    root.dataOffset += 7;
    std::string bytes(root.dataOffset + root.numItems * sizeof(LodEntry_MM6), '\0');
    bytes.replace(sizeof(header) + sizeof(root), 7, "PREFIX!");
    for (size_t i = envelope.entries().size(); i-- > 0;) {
        bytes.append("<gap" + std::to_string(i) + ">");
        auto record = readUnaligned<LodEntry_MM6>(static_cast<const char *>(source.data()) + 288 + i * sizeof(LodEntry_MM6));
        record.unk_0 = 0xFFFFFFFF;
        record.priority = 0xFFFF;
        record.name[15] = static_cast<char>(0x81 + i);
        record.dataOffset = bytes.size() - root.dataOffset;
        writeUnaligned(record, bytes.data() + root.dataOffset + i * sizeof(record));
        bytes.append(envelope.read(envelope.entries()[i].name).str());
    }
    bytes.append("ROOTTAIL");
    root.dataSize = bytes.size() - root.dataOffset;
    bytes.append("OUTSIDE-ROOT");
    writeUnaligned(header, bytes.data());
    writeUnaligned(root, bytes.data() + sizeof(header));
    return Blob::fromString(std::move(bytes));
}

// Compare only unowned regions, independently of any rewritten payload lengths or directory offsets.
static std::vector<std::string> opaqueRegions(const Blob &bytes) {
    MM8SaveEnvelope envelope;
    deserialize(bytes, &envelope);
    const auto root = readUnaligned<LodEntry_MM6>(static_cast<const char *>(bytes.data()) + sizeof(LodHeader_MM6));
    std::vector<std::string> result = {std::string(bytes.str().substr(0, sizeof(LodHeader_MM6))),
        std::string(bytes.str().substr(288, root.dataOffset - 288))};
    auto rootMetadata = root;
    rootMetadata.dataSize = 0;
    rootMetadata.numItems = 0;
    result.emplace_back(reinterpret_cast<const char *>(&rootMetadata), sizeof(rootMetadata));
    std::vector<MM8SaveEnvelopeEntry> physical(envelope.entries().begin(), envelope.entries().end());
    std::ranges::sort(physical, {}, &MM8SaveEnvelopeEntry::offset);
    size_t cursor = root.dataOffset + root.numItems * sizeof(LodEntry_MM6);
    for (const auto &entry : physical) {
        if (!entry.size)
            continue;
        result.emplace_back(bytes.str().substr(cursor, entry.offset - cursor));
        cursor = entry.offset + entry.size;
    }
    result.emplace_back(bytes.str().substr(cursor, root.dataOffset + root.dataSize - cursor));
    result.emplace_back(bytes.str().substr(root.dataOffset + root.dataSize));
    return result;
}

UNIT_TEST(MM8SaveEnvelope, VariableReplacementPreservesPhysicalOrderOpaqueGapsAndFullWidthMetadata) {
    Blob original = opaqueGappedEnvelope();
    MM8SaveEnvelope envelope;
    deserialize(original, &envelope);
    const auto opaque = opaqueRegions(original);
    const std::array<std::pair<std::string, std::string>, 4> changes = {{
        {"unknown.bin", std::string(103, 'L')}, {"out01.ddm", "x"},
        {"unknown.bin", "tiny"}, {"out01.ddm", std::string(193, 'D')},
    }};
    for (const auto &[name, payload] : changes) {
        envelope.replace(name, Blob::fromString(payload));
        EXPECT_EQ(envelope.read(name).str(), payload);
        Blob rewritten = envelopeBytes(envelope);
        EXPECT_EQ(opaqueRegions(rewritten), opaque);
        EXPECT_EQ(envelope.entries().size(), 9);
        // Physical order is reversed relative to directory order, and is retained after each rewrite.
        EXPECT_GT(envelope.entries().front().offset, envelope.entries().back().offset);
        for (const auto &entry : envelope.entries()) {
            const size_t before = recordPosition(std::string(original.str()), entry.name);
            const size_t after = recordPosition(std::string(rewritten.str()), entry.name);
            auto expected = readUnaligned<LodEntry_MM6>(static_cast<const char *>(original.data()) + before);
            auto actual = readUnaligned<LodEntry_MM6>(static_cast<const char *>(rewritten.data()) + after);
            actual.dataOffset = expected.dataOffset;
            actual.dataSize = expected.dataSize;
            EXPECT_EQ(std::memcmp(&actual, &expected, sizeof(actual)), 0);
        }
    }
    MM8SaveEnvelope baseline;
    deserialize(original, &baseline);
    EXPECT_EQ(envelope.read("party.bin").str(), baseline.read("party.bin").str());
    EXPECT_EQ(envelope.read("schedule.bin").str(), baseline.read("schedule.bin").str());
}

UNIT_TEST(MM8SaveEnvelope, AddsAndRemovesOnlyExplicitOptionalOwnersWithCurrentOffsetsAndCopyIsolation) {
    MM8SaveEnvelope envelope;
    deserialize(opaqueGappedEnvelope(), &envelope);
    Blob initial = envelopeBytes(envelope);
    MM8SaveEnvelope originalCopy;
    deserialize(initial, &originalCopy);
    const std::array<std::string, 3> additions = {"aaa.ddm", "p.pcx", "zzz.dlv"};
    for (const auto &name : additions)
        envelope.upsert(name, Blob::fromString("new-" + name));
    ASSERT_EQ(envelope.entries().size(), 12);
    EXPECT_TRUE(std::ranges::is_sorted(envelope.entries(), {}, [](const auto &entry) { return ascii::toLower(entry.name); }));
    for (const auto &name : additions) {
        EXPECT_EQ(envelope.read(name).str(), "new-" + name);
        envelope.replace(name, Blob::fromString(std::string(71, name.front())));
        EXPECT_EQ(envelope.read(name).size(), 71);
        envelope.removeOwnedOptional(name);
        EXPECT_THROW(envelope.read(name), Exception);
    }
    for (const auto &entry : originalCopy.entries())
        EXPECT_EQ(envelope.read(entry.name).str(), originalCopy.read(entry.name).str());
    EXPECT_EQ(envelopeBytes(originalCopy).str(), initial.str());
    EXPECT_EQ(opaqueRegions(envelopeBytes(envelope)), opaqueRegions(initial));
    Blob before = envelopeBytes(envelope);
    EXPECT_THROW(envelope.removeOwnedOptional("party.bin"), Exception);
    EXPECT_THROW(envelope.removeOwnedOptional("absent.ddm"), Exception);
    EXPECT_THROW(envelope.replace("header.bin", Blob::fromString("x")), Exception);
    EXPECT_EQ(envelopeBytes(envelope).str(), before.str());
    LodReader reader(envelopeBytes(envelope));
    EXPECT_EQ(reader.read("unknown.bin").str(), envelope.read("unknown.bin").str());
}

UNIT_TEST(MM8SaveEnvelope, EmptyInteriorAnchorsRelocateAndCanBecomePayloadsWithoutDroppingPadding) {
    MM8SaveEnvelope envelope;
    deserialize(opaqueGappedEnvelope(), &envelope);
    envelope.upsert("empty.bin", Blob());
    std::string bytes(envelopeBytes(envelope).str());
    size_t position = recordPosition(bytes, "empty.bin");
    auto empty = readUnaligned<LodEntry_MM6>(bytes.data() + position);
    const auto party = readUnaligned<LodEntry_MM6>(bytes.data() + recordPosition(bytes, "party.bin"));
    empty.dataOffset = party.dataOffset + 20; // Empty anchors can legally point inside another payload.
    writeUnaligned(empty, bytes.data() + position);
    deserialize(Blob::fromString(bytes), &envelope);
    EXPECT_EQ(envelopeBytes(envelope).str(), bytes); // No-op retains even this anchor exactly.
    const auto opaque = opaqueRegions(envelopeBytes(envelope));
    envelope.replace("out01.ddm", Blob::fromString("s"));
    Blob result = envelopeBytes(envelope);
    auto root = readUnaligned<LodEntry_MM6>(static_cast<const char *>(result.data()) + sizeof(LodHeader_MM6));
    empty = readUnaligned<LodEntry_MM6>(static_cast<const char *>(result.data()) + recordPosition(std::string(result.str()), "empty.bin"));
    EXPECT_EQ(empty.dataOffset, root.dataSize);
    EXPECT_TRUE(envelope.read("empty.bin").empty());
    EXPECT_EQ(opaqueRegions(result), opaque);
    envelope.replace("empty.bin", Blob::fromString("now nonempty"));
    EXPECT_EQ(envelope.read("empty.bin").str(), "now nonempty");
    envelope.replace("empty.bin", Blob());
    EXPECT_TRUE(envelope.read("empty.bin").empty());
    envelope.removeOwnedOptional("empty.bin");
    EXPECT_EQ(opaqueRegions(envelopeBytes(envelope)), opaque);
}

UNIT_TEST(MM8SaveEnvelope, FreshBuilderUsesNativeSaveShapeAndRequiresCompleteUniqueLedger) {
    auto files = completeFiles();
    std::ranges::reverse(files);
    files.push_back({"UPPER.PCX", Blob::fromString("picture")});
    MM8SaveEnvelope envelope;
    buildMM8SaveEnvelope(files, &envelope);
    Blob bytes = envelopeBytes(envelope);
    const auto header = readUnaligned<LodHeader_MM6>(bytes.data());
    const auto root = readUnaligned<LodEntry_MM6>(static_cast<const char *>(bytes.data()) + sizeof(header));
    EXPECT_EQ(std::string(header.version.data()), "MMVII");
    EXPECT_EQ(std::string(header.description.data()), "newmaps for MMVII");
    EXPECT_EQ(std::string(root.name.data()), "current");
    EXPECT_EQ(header.size, 100);
    EXPECT_EQ(root.dataOffset, 288);
    EXPECT_EQ(root.numItems, files.size());
    EXPECT_EQ(root.unk_0, 0);
    EXPECT_EQ(root.priority, 0);
    EXPECT_TRUE(std::ranges::all_of(header.unk_1, [](char c) { return c == 0; }));
    size_t offset = root.numItems * 32;
    LodReader reader(Blob::share(bytes));
    for (const auto &entry : envelope.entries()) {
        EXPECT_EQ(entry.offset, root.dataOffset + offset);
        EXPECT_EQ(reader.read(entry.name).str(), envelope.read(entry.name).str());
        offset += entry.size;
    }
    EXPECT_EQ(root.dataSize, offset);
    for (const auto &file : files)
        EXPECT_EQ(envelope.read(file.name).str(), file.bytes.str());
    Blob before = envelopeBytes(envelope);
    files.push_back({"PARTY.BIN", Blob::fromString(std::string(598132, 'x'))});
    EXPECT_THROW(buildMM8SaveEnvelope(files, &envelope), Exception);
    EXPECT_EQ(envelopeBytes(envelope).str(), before.str());
    files = completeFiles();
    files.erase(std::ranges::find(files, "schedule.bin", &MM8SaveEnvelopeFile::name));
    EXPECT_THROW(buildMM8SaveEnvelope(files, &envelope), Exception);
    EXPECT_EQ(envelopeBytes(envelope).str(), before.str());
}

UNIT_TEST(MM8SaveEnvelope, NewNamesAreCheckedAndImportedNamesRemainLossless) {
    MM8SaveEnvelope envelope;
    deserialize(syntheticNativeEnvelope(), &envelope);
    Blob before = envelopeBytes(envelope);
    const std::array<std::string, 12> invalid = {"", ".", "..", "c:a", "sixteenchars.bin", "../a", "a/b", "a\\b", "a b", "ec8party.bin",
        std::string("x\0y", 3), std::string("x\x80", 2)};
    for (const auto &name : invalid) {
        SCOPED_TRACE(name);
        EXPECT_THROW(envelope.upsert(name, Blob()), Exception);
        EXPECT_EQ(envelopeBytes(envelope).str(), before.str());
        auto files = completeFiles();
        files.push_back({name, Blob()});
        EXPECT_THROW(buildMM8SaveEnvelope(files, &envelope), Exception);
        EXPECT_EQ(envelopeBytes(envelope).str(), before.str());
    }
    envelope.upsert("fifteenchar.bin", Blob::fromString("boundary"));
    EXPECT_EQ(envelope.read("FIFTEENCHAR.BIN").str(), "boundary");
    envelope.upsert("FIFTEENCHAR.BIN", Blob::fromString("same owner"));
    EXPECT_EQ(envelope.entries().size(), 10); // Case-insensitive upsert cannot create an alias.
    EXPECT_EQ(envelope.entries().back().name, "unknown.bin");
}

UNIT_TEST(MM8SaveEnvelope, NativeOutputEntryCapIsDistinctFromLosslessStructuralDecode) {
    auto files = completeFiles();
    while (files.size() < 300)
        files.push_back({"x" + std::to_string(files.size()), Blob()});
    MM8SaveEnvelope envelope;
    buildMM8SaveEnvelope(files, &envelope);
    Blob before = envelopeBytes(envelope);
    EXPECT_EQ(envelope.entries().size(), 300);
    EXPECT_THROW(envelope.upsert("overflow.bin", Blob()), Exception);
    EXPECT_EQ(envelopeBytes(envelope).str(), before.str());
    files.push_back({"overflow.bin", Blob()});
    EXPECT_THROW(buildMM8SaveEnvelope(files, &envelope), Exception);
    EXPECT_EQ(envelopeBytes(envelope).str(), before.str());

    // A larger imported wire index remains inspectable, but cannot be emitted through a mutation.
    std::string imported(before.str());
    auto root = readUnaligned<LodEntry_MM6>(imported.data() + sizeof(LodHeader_MM6));
    imported.insert(root.dataOffset + root.numItems * 32, 32, '\0');
    for (size_t i = 0; i < root.numItems; i++) {
        auto record = readUnaligned<LodEntry_MM6>(imported.data() + root.dataOffset + i * 32);
        record.dataOffset += 32;
        writeUnaligned(record, imported.data() + root.dataOffset + i * 32);
    }
    LodEntry_MM6 extra = {};
    std::memcpy(extra.name.data(), "overflow.bin", 12);
    root.dataSize += 32;
    extra.dataOffset = root.dataSize;
    writeUnaligned(extra, imported.data() + root.dataOffset + root.numItems * 32);
    root.numItems++;
    writeUnaligned(root, imported.data() + sizeof(LodHeader_MM6));
    deserialize(Blob::fromString(imported), &envelope);
    EXPECT_EQ(envelope.entries().size(), 301);
    EXPECT_EQ(envelopeBytes(envelope).str(), imported);
    EXPECT_THROW(envelope.replace("unknown.bin", Blob::fromString("changed")), Exception);
    EXPECT_EQ(envelopeBytes(envelope).str(), imported);
    envelope.removeOwnedOptional("overflow.bin");
    EXPECT_EQ(envelope.entries().size(), 300);
}

UNIT_TEST(MM8SaveEnvelope, AliasedPayloadsAndFreshOutputPublishOnlyAfterCompleteValidation) {
    MM8SaveEnvelope envelope;
    deserialize(opaqueGappedEnvelope(), &envelope);
    Blob source = envelope.read("party.bin");
    envelope.replace("unknown.bin", source.subBlob(13, 113));
    EXPECT_EQ(envelope.read("unknown.bin").str(), source.subBlob(13, 113).str());
    envelope.replace("unknown.bin", envelope.read("unknown.bin").subBlob(4, 20));
    EXPECT_EQ(envelope.read("unknown.bin").str(), source.subBlob(17, 20).str());
    auto files = completeFiles();
    for (auto &file : files)
        file.bytes = envelope.read(file.name);
    buildMM8SaveEnvelope(files, &envelope); // Every payload points into the old destination backing.
    EXPECT_EQ(envelope.read("unknown.bin").str(), source.subBlob(17, 20).str());
    Blob before = envelopeBytes(envelope);
    std::ranges::find(files, "schedule.bin", &MM8SaveEnvelopeFile::name)->bytes = Blob::fromString("late malformed fixed owner");
    EXPECT_THROW(buildMM8SaveEnvelope(files, &envelope), Exception);
    EXPECT_EQ(envelopeBytes(envelope).str(), before.str());
}

UNIT_TEST(MM8SaveEnvelope, ImportedFullNameUnsortedIndexAndUnsignedBoundsStayExplicit) {
    std::string original(syntheticNativeEnvelope().str());
    const size_t position = recordPosition(original, "unknown.bin");
    auto record = readUnaligned<LodEntry_MM6>(original.data() + position);
    std::memcpy(record.name.data(), "1234567890abcdef", 16); // Imported full-width name without a terminator.
    writeUnaligned(record, original.data() + position);
    MM8SaveEnvelope envelope;
    deserialize(Blob::fromString(original), &envelope);
    EXPECT_EQ(envelopeBytes(envelope).str(), original);
    envelope.replace("1234567890abcdef", Blob::fromString("longer replacement than original"));
    EXPECT_EQ(envelope.entries().back().name, "1234567890abcdef"); // Existing unsorted directory is not reordered.
    envelope.upsert("aardvark.ddm", Blob::fromString("addition"));
    EXPECT_EQ(envelope.entries().back().name, "1234567890abcdef");
    Blob before = envelopeBytes(envelope);
    for (int field = 0; field < 4; field++) {
        std::string malformed(before.str());
        auto root = readUnaligned<LodEntry_MM6>(malformed.data() + sizeof(LodHeader_MM6));
        if (field == 0 || field == 1) {
            if (field == 0)
                root.dataOffset = 0xFFFFFFFF;
            else
                root.dataSize = 0xFFFFFFFF;
            writeUnaligned(root, malformed.data() + sizeof(LodHeader_MM6));
        } else {
            const size_t offset = recordPosition(malformed, "1234567890abcdef");
            auto entry = readUnaligned<LodEntry_MM6>(malformed.data() + offset);
            if (field == 2)
                entry.dataOffset = 0xFFFFFFFF;
            else
                entry.dataSize = 0xFFFFFFFF;
            writeUnaligned(entry, malformed.data() + offset);
        }
        EXPECT_THROW(deserialize(Blob::fromString(std::move(malformed)), &envelope), Exception);
        EXPECT_EQ(envelopeBytes(envelope).str(), before.str());
    }
}

UNIT_TEST(MM8SaveEnvelope, RemovingOriginalPayloadsRetainsAdjacentGapsAndUnselectedOwners) {
    MM8SaveEnvelope envelope;
    deserialize(opaqueGappedEnvelope(), &envelope);
    auto concatenate = [](const std::vector<std::string> &regions) {
        std::string result;
        for (const auto &region : regions)
            result.append(region);
        return result;
    };
    Blob original = envelopeBytes(envelope);
    const std::string opaque = concatenate(opaqueRegions(original));
    MM8SaveEnvelope baseline;
    deserialize(original, &baseline);
    for (std::string_view removed : {"out01.ddm", "unknown.bin"}) {
        envelope.removeOwnedOptional(removed); // Original physical middle and first, both surrounded by opaque gaps.
        EXPECT_THROW(envelope.read(removed), Exception);
        EXPECT_EQ(concatenate(opaqueRegions(envelopeBytes(envelope))), opaque);
        for (const auto &entry : envelope.entries())
            EXPECT_EQ(envelope.read(entry.name).str(), baseline.read(entry.name).str());
    }
    EXPECT_EQ(envelope.entries().size(), 7);
}

UNIT_TEST(MM8SaveEnvelope, FullBeaconAndMapLedgerRequiresExplicitPortPolicyForWritesAndMutations) {
    // Envelope-only fixture: ten metadata owners including unknown.bin,61opaque deltas and250preview payloads.
    auto files = completeFiles(); // Seven fixed owners,unknown.bin andout01.ddm.
    files.push_back({"owner-a.bin", Blob::fromString("declared metadata A")});
    files.push_back({"owner-b.bin", Blob::fromString("declared metadata B")});
    for (int map = 0; map < 60; ++map)
        files.push_back({"delta" + std::to_string(map) + ".ddm", Blob()});
    for (int roster = 0; roster < 50; ++roster) {
        for (int slot = 0; slot < 5; ++slot) {
            const std::string name = "lloyd" + std::string(roster < 10 ? "0" : "") +
                                     std::to_string(roster) + std::to_string(slot) + ".pcx";
            files.push_back({name, Blob::fromString("opaque preview " + std::to_string(5 * roster + slot))});
        }
    }
    ASSERT_EQ(files.size(), 321);
    MM8SaveEnvelope envelope;
    deserialize(syntheticNativeEnvelope(), &envelope);
    const Blob nativeBefore = envelopeBytes(envelope);
    EXPECT_THROW(buildMM8SaveEnvelope(files, &envelope), Exception);
    EXPECT_EQ(envelopeBytes(envelope).str(), nativeBefore.str());
    buildMM8SaveEnvelope(files, &envelope, MM8SaveOutputPolicy::PORT_SESSION);
    ASSERT_EQ(envelope.entries().size(), 321);
    const Blob portBytes = envelopeBytes(envelope);
    const auto root = readUnaligned<LodEntry_MM6>(static_cast<const char *>(portBytes.data()) + sizeof(LodHeader_MM6));
    EXPECT_EQ(root.numItems, 321);
    MM8SaveEnvelope decoded;
    deserialize(portBytes, &decoded);
    EXPECT_EQ(envelopeBytes(decoded).str(), portBytes.str());
    for (const auto &file : files) {
        SCOPED_TRACE(file.name);
        EXPECT_EQ(decoded.read(file.name).str(), file.bytes.str());
    }

    // Reading or explicitly building a larger envelope does not silently change default mutation policy.
    const std::string grownUnknown = std::string("opaque\0payload", 14) + std::string(257, 'P');
    EXPECT_THROW(decoded.replace("unknown.bin", Blob::fromString(grownUnknown)), Exception);
    EXPECT_EQ(envelopeBytes(decoded).str(), portBytes.str());
    decoded.replace("unknown.bin", Blob::fromString(grownUnknown), MM8SaveOutputPolicy::PORT_SESSION);
    EXPECT_EQ(decoded.read("unknown.bin").str(), grownUnknown);
    EXPECT_EQ(decoded.entries().size(), 321);
    for (int owner = 0; owner < 4; ++owner)
        decoded.upsert("extra" + std::to_string(owner) + ".bin", Blob(), MM8SaveOutputPolicy::PORT_SESSION);
    ASSERT_EQ(decoded.entries().size(), 325);
    const Blob grown = envelopeBytes(decoded);
    MM8SaveEnvelope roundTrip;
    deserialize(grown, &roundTrip);
    EXPECT_EQ(envelopeBytes(roundTrip).str(), grown.str());
    for (const auto &file : files) {
        SCOPED_TRACE(file.name);
        const std::string_view expected = file.name == "unknown.bin" ? std::string_view(grownUnknown) : file.bytes.str();
        EXPECT_EQ(roundTrip.read(file.name).str(), expected);
    }
    EXPECT_THROW(roundTrip.upsert("native.bin", Blob()), Exception);
    EXPECT_EQ(envelopeBytes(roundTrip).str(), grown.str());
    EXPECT_THROW(roundTrip.removeOwnedOptional("extra3.bin"), Exception);
    EXPECT_EQ(envelopeBytes(roundTrip).str(), grown.str());
    roundTrip.removeOwnedOptional("extra3.bin", MM8SaveOutputPolicy::PORT_SESSION);
    EXPECT_EQ(roundTrip.entries().size(), 324);
    EXPECT_EQ(roundTrip.read("unknown.bin").str(), grownUnknown);
}

UNIT_TEST(MM8SaveEnvelope, ExplicitPortPolicyAcceptsTheWireCountMaximumAndRejectsOverflowAtomically) {
    auto files = completeFiles();
    files.reserve(65536);
    while (files.size() < 65535)
        files.push_back({"x" + std::to_string(files.size()), Blob::fromString("x")});
    MM8SaveEnvelope envelope;
    buildMM8SaveEnvelope(files, &envelope, MM8SaveOutputPolicy::PORT_SESSION);
    ASSERT_EQ(envelope.entries().size(), 65535);
    const Blob maximum = envelopeBytes(envelope);
    const auto root = readUnaligned<LodEntry_MM6>(static_cast<const char *>(maximum.data()) + sizeof(LodHeader_MM6));
    EXPECT_EQ(root.numItems, 65535); // Native directory count is exactly an unsigned16word.
    MM8SaveEnvelope decoded;
    deserialize(maximum, &decoded);
    EXPECT_EQ(decoded.entries().size(), 65535);
    EXPECT_EQ(envelopeBytes(decoded).str(), maximum.str());
    decoded.replace("unknown.bin", Blob::fromString("port payload may grow at the entry-count boundary"), MM8SaveOutputPolicy::PORT_SESSION);
    ASSERT_EQ(decoded.entries().size(), 65535);
    const Blob beforeOverflow = envelopeBytes(decoded);
    EXPECT_THROW(decoded.upsert("overflow.bin", Blob(), MM8SaveOutputPolicy::PORT_SESSION), Exception);
    EXPECT_EQ(decoded.entries().size(), 65535);
    EXPECT_EQ(envelopeBytes(decoded).str(), beforeOverflow.str());
    files.push_back({"overflow.bin", Blob()});
    ASSERT_EQ(files.size(), 65536);
    EXPECT_THROW(buildMM8SaveEnvelope(files, &decoded, MM8SaveOutputPolicy::PORT_SESSION), Exception);
    EXPECT_EQ(decoded.entries().size(), 65535);
    EXPECT_EQ(envelopeBytes(decoded).str(), beforeOverflow.str());
}

UNIT_TEST(MM8SaveEnvelope, UnknownOutputPolicyRefusesEveryWriteWithoutChangingTheArchive) {
    const auto invalid = static_cast<MM8SaveOutputPolicy>(-1);
    const auto files = completeFiles();
    MM8SaveEnvelope envelope;
    deserialize(syntheticNativeEnvelope(), &envelope);
    const Blob before = envelopeBytes(envelope);
    EXPECT_THROW(buildMM8SaveEnvelope(files, &envelope, invalid), Exception);
    EXPECT_EQ(envelopeBytes(envelope).str(), before.str());
    EXPECT_THROW(envelope.replace("unknown.bin", Blob::fromString("changed"), invalid), Exception);
    EXPECT_EQ(envelopeBytes(envelope).str(), before.str());
    EXPECT_THROW(envelope.upsert("extra.bin", Blob(), invalid), Exception);
    EXPECT_EQ(envelopeBytes(envelope).str(), before.str());
    EXPECT_THROW(envelope.removeOwnedOptional("unknown.bin", invalid), Exception);
    EXPECT_EQ(envelopeBytes(envelope).str(), before.str());
}

UNIT_TEST(MM8SaveEnvelope, NativeHeaderStubKeepsLaterEntriesThroughAnInsertion) {
    // Original MM8 saves would not load, because skipping their second header.bin stub shifted every later directory record.
    Blob bytes;
    BlobOutputStream stream(&bytes);
    LodInfo info;
    info.version = LOD_VERSION_MM7;
    info.description = "newmaps for MMVII";
    info.rootName = "chapter";
    LodWriter writer(&stream, std::move(info));
    for (const auto &file : completeFiles())
        writer.write(file.name, file.bytes);
    writer.write("headez.bin", Blob::fromString("out01.odm"));
    writer.close();
    stream.close();
    std::string archive(bytes.str());
    std::memcpy(archive.data() + recordPosition(archive, "headez.bin"), "header.bin", 10);

    MM8SaveEnvelope envelope;
    deserialize(Blob::fromString(archive), &envelope);
    EXPECT_EQ(envelope.read("header.bin").size(), 100);
    envelope.upsert("ec8added.bin", Blob::fromString("added"), MM8SaveOutputPolicy::PORT_SESSION);

    for (const auto &file : completeFiles())
        EXPECT_EQ(envelope.read(file.name).str(), file.bytes.str());
    EXPECT_EQ(envelope.read("ec8added.bin").str(), "added");
    EXPECT_EQ(envelope.entries().size(), completeFiles().size() + 1);
}
