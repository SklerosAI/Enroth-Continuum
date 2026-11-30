#include <array>
#include <cstddef>
#include <cstring>
#include <functional>
#include <string>
#include <string_view>
#include <utility>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Snapshots/MM8SaveEnvelope.h"

#include "Library/Lod/LodSnapshots.h"
#include "Library/Lod/LodWriter.h"

#include "Utility/Exception.h"
#include "Utility/Streams/BlobOutputStream.h"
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
        if (std::string_view(entry.name.data()) == name)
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
