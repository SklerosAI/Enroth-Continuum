#include <array>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/Objects/SpriteEnums.h"
#include "Engine/Pid.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8MapDecode.h"
#include "Engine/Snapshots/MM8MapEntityReferences.h"

#include "Library/Binary/BlobSerialization.h"
#include "Library/Lod/LodReader.h"
#include "Library/LodFormats/LodFormats.h"
#include "Library/LodFormats/LodFormatSnapshots.h"

#include "Utility/Exception.h"
#include "Utility/Unaligned.h"

static void appendWord(std::string *bytes, uint32_t value) {
    const size_t start = bytes->size();
    bytes->resize(start + 4);
    writeUnaligned(value, bytes->data() + start);
}

static Blob minimalIndoorBase() {
    std::string bytes(sizeof(BLVHeader_MM7), '\0');
    for (int i = 0; i < 10; i++)
        appendWord(&bytes, 0);
    return Blob::fromString(std::move(bytes));
}

static constexpr size_t outdoorNormalCountOffset = 5 * 32 + 4 * sizeof(OutdoorTileType_MM7) + 4 + 3 * 128 * 128;
static constexpr size_t outdoorModelsCountOffset = outdoorNormalCountOffset + 4 + 128 * 128 * 2 * 6;

static Blob minimalOutdoorBase() {
    std::string bytes(outdoorModelsCountOffset, '\0');
    appendWord(&bytes, 0); // Models.
    appendWord(&bytes, 0); // Decorations.
    appendWord(&bytes, 0); // Decoration PID list.
    bytes.append(128 * 128 * sizeof(uint32_t), '\0');
    appendWord(&bytes, 0); // Spawn points.
    return Blob::fromString(std::move(bytes));
}

static IndoorDelta_MM8 indoorDeltaFixture() {
    IndoorDelta_MM8 delta{};
    delta.faceAttributes = {0x12345678, 0xFEDCBA98};
    delta.decorationFlags = {31};
    delta.actors.resize(1);
    delta.actorExtraBuffs.resize(1);
    delta.spriteObjects.resize(1);
    delta.chests.resize(1);
    delta.doors.resize(1);
    delta.doorsData = {5, 6, 7};
    delta.lastVisitTime = 92345;
    delta.mapNotes[99].id = -123;
    delta.mapNotes[99].text[297] = 'Z';
    return delta;
}

static IndoorLocation_MM8 indoorDeltaBase() {
    IndoorLocation_MM8 base{};
    base.faces.resize(2);
    base.decorations.resize(1);
    base.doorCount = 1;
    base.header.doorsDataSizeBytes = 6;
    return base;
}

static Blob deltaBytes(const IndoorDelta_MM8 &delta) {
    Blob result;
    serialize(delta, &result);
    return result;
}

UNIT_TEST(MM8MapDecode, CompressedFramingAndOutputAreBoundedBeforeInflation) {
    const std::string raw(20000, 'a');
    Blob compressed = lod::encodeCompressed(Blob::fromString(raw));
    EXPECT_EQ(decodeMM8MapEntry(compressed).str(), raw);
    std::string bytes(compressed.str());
    auto header = readUnaligned<LodCompressionHeader_MM6>(bytes.data());
    header.dataSize = bytes.size(); // Native writer's documented whole-entry size variant.
    writeUnaligned(header, bytes.data());
    EXPECT_EQ(decodeMM8MapEntry(Blob::fromString(bytes)).str(), raw);
    for (uint32_t size : {uint32_t(1), uint32_t(raw.size() + 1), uint32_t(MM8_MAX_MAP_ENTRY_BYTES + 1), uint32_t(0xFFFFFFFF)}) {
        std::string malformed(compressed.str());
        auto changed = readUnaligned<LodCompressionHeader_MM6>(malformed.data());
        changed.decompressedSize = size;
        writeUnaligned(changed, malformed.data());
        EXPECT_THROW(decodeMM8MapEntry(Blob::fromString(std::move(malformed))), Exception);
    }
    bytes = std::string(compressed.str());
    bytes.push_back('x');
    header = readUnaligned<LodCompressionHeader_MM6>(bytes.data());
    header.dataSize++;
    writeUnaligned(header, bytes.data());
    EXPECT_THROW(decodeMM8MapEntry(Blob::fromString(bytes)), Exception); // No ignored compressed-stream suffix.
    header.dataSize = 1;
    writeUnaligned(header, bytes.data());
    EXPECT_THROW(decodeMM8MapEntry(Blob::fromString(bytes)), Exception);
    LodCompressionHeader_MM6 stored = {91969, {'m', 'v', 'i', 'i'}, 5, 0};
    EXPECT_EQ(decodeMM8MapEntry(Blob::concat(Blob::view(&stored, sizeof(stored)), Blob::fromString("plain"))).str(), "plain");
}

UNIT_TEST(MM8MapDecode, PseudoImageDeclarationAlsoUsesFixedBoundedInflation) {
    Blob compressed = lod::encodeCompressed(Blob::fromString(std::string(13000, 'p')));
    LodImageHeader_MM6 image{};
    image.dataSize = compressed.size() - sizeof(LodCompressionHeader_MM6);
    image.decompressedSize = 13000;
    image.flags = 256;
    Blob payload = compressed.subBlob(sizeof(LodCompressionHeader_MM6));
    EXPECT_EQ(decodeMM8MapEntry(Blob::concat(Blob::view(&image, sizeof(image)), payload)).size(), 13000);
    image.decompressedSize = 0xFFFFFFFF;
    EXPECT_THROW(decodeMM8MapEntry(Blob::concat(Blob::view(&image, sizeof(image)), payload)), Exception);
    image.decompressedSize = 1;
    EXPECT_THROW(decodeMM8MapEntry(Blob::concat(Blob::view(&image, sizeof(image)), payload)), Exception);
}

UNIT_TEST(MM8MapDecode, IndoorBaseAllCountedVectorsAndSignedByteSizesPreflightBeforeAllocation) {
    Blob valid = minimalIndoorBase();
    IndoorLocation_MM8 destination{};
    decodeMM8IndoorBase(valid, &destination);
    destination.vertices = {{1, 2, 3}};
    for (size_t field = 0; field < 10; field++) {
        if (field == 4)
            continue; // Door count has no base vector and is checked against actual delta bytes later.
        std::string bytes(valid.str());
        writeUnaligned(uint32_t(0xFFFFFFFF), bytes.data() + sizeof(BLVHeader_MM7) + field * 4);
        EXPECT_THROW(decodeMM8IndoorBase(Blob::fromString(std::move(bytes)), &destination), Exception);
        ASSERT_EQ(destination.vertices.size(), 1);
        EXPECT_EQ(destination.vertices[0].x, 1);
    }
    for (int field = 0; field < 4; field++) {
        for (int32_t value : {-1, 1, 0x7FFFFFFF}) {
            std::string bytes(valid.str());
            writeUnaligned(value, bytes.data() + offsetof(BLVHeader_MM7, faceDataSizeBytes) + field * 4);
            EXPECT_THROW(decodeMM8IndoorBase(Blob::fromString(std::move(bytes)), &destination), Exception);
            EXPECT_EQ(destination.vertices[0].z, 3);
        }
    }
    std::string trailing(valid.str());
    trailing.push_back('x');
    EXPECT_THROW(decodeMM8IndoorBase(Blob::fromString(std::move(trailing)), &destination), Exception);
}

UNIT_TEST(MM8MapDecode, OutdoorBaseChecksNormalsModelsAndEachNestedModelVector) {
    Blob valid = minimalOutdoorBase();
    auto destination = std::make_unique<OutdoorLocation_MM8>();
    decodeMM8OutdoorBase(valid, destination.get());
    destination->unk_0 = 123;
    const std::array<size_t, 5> offsets = {outdoorNormalCountOffset, outdoorModelsCountOffset,
        outdoorModelsCountOffset + 4, outdoorModelsCountOffset + 8, valid.size() - 4};
    for (size_t offset : offsets) {
        std::string bytes(valid.str());
        writeUnaligned(uint32_t(0xFFFFFFFF), bytes.data() + offset);
        EXPECT_THROW(decodeMM8OutdoorBase(Blob::fromString(std::move(bytes)), destination.get()), Exception);
        EXPECT_EQ(destination->unk_0, 123);
    }
    for (int field = 0; field < 3; field++) {
        BSPModelData_MM7 model{};
        if (field == 0)
            model.numVertices = 0xFFFFFFFF;
        else if (field == 1)
            model.numFaces = 0xFFFFFFFF;
        else
            model.numNodes = 0xFFFFFFFF;
        std::string bytes(valid.str());
        writeUnaligned(uint32_t(1), bytes.data() + outdoorModelsCountOffset);
        bytes.insert(outdoorModelsCountOffset + 4, reinterpret_cast<const char *>(&model), sizeof(model));
        EXPECT_THROW(decodeMM8OutdoorBase(Blob::fromString(std::move(bytes)), destination.get()), Exception);
        EXPECT_EQ(destination->unk_0, 123);
    }
}

UNIT_TEST(MM8MapDecode, NativeActorStrideAllEntityCountsDoorsAndNoteFootersAreCheckedAtomically) {
    auto base = indoorDeltaBase();
    auto source = indoorDeltaFixture();
    Blob valid = deltaBytes(source);
    IndoorDelta_MM8 destination{};
    decodeMM8IndoorDelta(valid, base, &destination);
    EXPECT_EQ(deltaBytes(destination).str(), valid.str());
    EXPECT_FALSE(destination.mapNoteCount);
    const size_t actors = sizeof(LocationHeader_MM7) + 875 + 2 * 4 + 2;
    const size_t sprites = actors + 4 + sizeof(Actor_MM8);
    const size_t chests = sprites + 4 + sizeof(SpriteObject_MM7);
    for (size_t offset : {actors, sprites, chests}) {
        std::string bytes(valid.str());
        writeUnaligned(uint32_t(0xFFFFFFFF), bytes.data() + offset);
        EXPECT_THROW(decodeMM8IndoorDelta(Blob::fromString(std::move(bytes)), base, &destination), Exception);
        EXPECT_EQ(deltaBytes(destination).str(), valid.str());
    }
    for (size_t removed : {1, 2, 3, 306, 30600}) {
        EXPECT_THROW(decodeMM8IndoorDelta(valid.subBlob(0, valid.size() - removed), base, &destination), Exception);
        EXPECT_EQ(deltaBytes(destination).str(), valid.str());
    }
    for (size_t suffix : {1, 2, 3, 5, 8}) {
        std::string bytes(valid.str());
        bytes.append(suffix, '\0');
        EXPECT_THROW(decodeMM8IndoorDelta(Blob::fromString(std::move(bytes)), base, &destination), Exception);
    }
    std::string withCount(valid.str());
    appendWord(&withCount, 0xFFFFFFFF); // Count semantics remain a later validator's responsibility.
    decodeMM8IndoorDelta(Blob::fromString(withCount), base, &destination);
    EXPECT_EQ(destination.mapNoteCount, -1);
    EXPECT_EQ(deltaBytes(destination).str(), withCount);
    base.doorCount = 0xFFFFFFFF;
    EXPECT_THROW(decodeMM8IndoorDelta(valid, base, &destination), Exception);
    EXPECT_EQ(deltaBytes(destination).str(), withCount);
    base = indoorDeltaBase();
    base.header.doorsDataSizeBytes = -2;
    EXPECT_THROW(decodeMM8IndoorDelta(valid, base, &destination), Exception);
}

UNIT_TEST(MM8MapDecode, LateActorConversionAndOutdoorContextFailureCannotReplaceDestination) {
    auto base = indoorDeltaBase();
    Blob valid = deltaBytes(indoorDeltaFixture());
    std::string bytes(valid.str());
    const size_t firstActor = sizeof(LocationHeader_MM7) + 875 + 2 * 4 + 2 + 4;
    auto actor = readUnaligned<Actor_MM8>(bytes.data() + firstActor);
    actor.buffs[24].expireTime = 1;
    writeUnaligned(actor, bytes.data() + firstActor);
    IndoorDelta_MM8 destination{};
    destination.lastVisitTime = 7878;
    EXPECT_THROW(decodeMM8IndoorDelta(Blob::fromString(std::move(bytes)), base, &destination), Exception);
    EXPECT_EQ(destination.lastVisitTime, 7878);
    auto outdoor = std::make_unique<OutdoorLocation_MM8>();
    OutdoorDelta_MM8 delta{};
    delta.lastVisitTime = 6789;
    Blob outdoorBytes;
    serialize(delta, &outdoorBytes);
    decodeMM8OutdoorDelta(outdoorBytes, *outdoor, &delta);
    EXPECT_EQ(delta.lastVisitTime, 6789);
    outdoor->models.resize(2);
    outdoor->models[0].numFaces = 0xFFFFFFFF;
    EXPECT_THROW(decodeMM8OutdoorDelta(outdoorBytes, *outdoor, &delta), Exception);
    EXPECT_EQ(delta.lastVisitTime, 6789);
}

UNIT_TEST(MM8MapDecode, OriginalGroundItemsClearOnlyWideSpellWords) {
    // Original ground items with unused wide spell words were refused before the map could load.
    MM8MapEntityBindings bindings;
    bindings.frames.resize(1);
    bindings.objects = {{}, {41, 0, false, false}, {42, 0, false, true}};
    bindings.npcCount = 551;
    bindings.uniqueNameCount = 131;
    const MM8MapEntityContext context(GameTitle::MM8, std::move(bindings));

    SpriteObject_MM7 item{};
    item.spriteId = 41;
    item.objectDescId = 1;
    item.containing_item.itemId = 3;
    item.spell_caster_pid = 0x23450003;
    item.spell_target_pid = 0x34560003;
    auto source = indoorDeltaFixture();
    source.spriteObjects.assign(8, item);
    source.spriteObjects[1].spell_caster_pid = Pid::actor(0).packed();
    source.spriteObjects[2].objectDescId = 2;
    source.spriteObjects[2].spriteId = 42;
    source.spriteObjects[3].uAttributes = std::to_underlying(SPRITE_ATTACHED_TO_HEAD);
    source.spriteObjects[4].uAttributes = std::to_underlying(SPRITE_MISSILE);
    source.spriteObjects[5].uSpellID = 2;
    source.spriteObjects[6].containing_item.itemId = 0;
    source.spriteObjects[7].velocity.x = 1;
    const Blob wire = deltaBytes(source);
    const auto base = indoorDeltaBase();
    IndoorDelta_MM8 decoded{};
    decodeMM8IndoorDelta(wire, base, &decoded);
    EXPECT_EQ(deltaBytes(decoded).str(), wire.str());

    const Blob repaired = decodeMM8OriginalIndoorDelta(wire, base, context, &decoded);
    ASSERT_FALSE(repaired.empty());
    EXPECT_EQ(decoded.spriteObjects[0].spell_caster_pid, 0);
    EXPECT_EQ(decoded.spriteObjects[0].spell_target_pid, 0);
    EXPECT_EQ(decoded.spriteObjects[1].spell_caster_pid, Pid::actor(0).packed());
    EXPECT_EQ(decoded.spriteObjects[1].spell_target_pid, 0);
    EXPECT_EQ(deltaBytes(source).str(), wire.str());
    source.spriteObjects[0].spell_caster_pid = 0;
    source.spriteObjects[0].spell_target_pid = 0;
    source.spriteObjects[1].spell_target_pid = 0;
    EXPECT_EQ(repaired.str(), deltaBytes(source).str());
    EXPECT_TRUE(decodeMM8OriginalIndoorDelta(repaired, base, context, &decoded).empty());

    auto outdoorBase = std::make_unique<OutdoorLocation_MM8>();
    OutdoorDelta_MM8 outdoor{};
    outdoor.spriteObjects = {item};
    Blob outdoorWire;
    serialize(outdoor, &outdoorWire);
    const Blob repairedOutdoor = decodeMM8OriginalOutdoorDelta(outdoorWire, *outdoorBase, context, &outdoor);
    ASSERT_FALSE(repairedOutdoor.empty());
    EXPECT_EQ(outdoor.spriteObjects[0].spell_caster_pid, 0);
    EXPECT_EQ(outdoor.spriteObjects[0].spell_target_pid, 0);
}

UNIT_TEST(MM8MapDecode, OwnedAllBasesAndDeltasUseBoundedReaderAndRoundTripExactNativeWire) {
    const auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    LodReader games(data->read("data/games.lod"));
    for (const auto &name : data->mapNames(".blv")) {
        SCOPED_TRACE(name);
        auto base = std::make_unique<IndoorLocation_MM8>();
        decodeMM8IndoorBase(games.read(name), base.get());
        const Blob source = games.read(name.substr(0, name.size() - 3) + "dlv");
        auto delta = std::make_unique<IndoorDelta_MM8>();
        decodeMM8IndoorDelta(source, *base, delta.get());
        EXPECT_EQ(deltaBytes(*delta).str(), decodeMM8MapEntry(source).str());
    }
    for (const auto &name : data->mapNames(".odm")) {
        SCOPED_TRACE(name);
        auto base = std::make_unique<OutdoorLocation_MM8>();
        decodeMM8OutdoorBase(games.read(name), base.get());
        const Blob source = games.read(name.substr(0, name.size() - 3) + "ddm");
        auto delta = std::make_unique<OutdoorDelta_MM8>();
        decodeMM8OutdoorDelta(source, *base, delta.get());
        Blob written;
        serialize(*delta, &written);
        EXPECT_EQ(written.str(), decodeMM8MapEntry(source).str());
    }
}
