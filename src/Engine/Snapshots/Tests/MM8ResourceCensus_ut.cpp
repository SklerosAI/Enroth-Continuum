#include <algorithm>
#include <bit>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/GameTitle.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Snapshots/TableSerialization.h"
#include "Engine/Tables/DecorationTable.h"
#include "Engine/Tables/IconFrameTable.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/Tables/OverlayTable.h"
#include "Engine/Tables/PortraitFrameTable.h"
#include "Engine/Tables/TextureFrameTable.h"
#include "Engine/Tables/TileTable.h"

#include "Library/Lod/LodReader.h"
#include "Library/Lod/LodWriter.h"
#include "Library/LodFormats/LodFormats.h"

#include "Media/Audio/SoundList.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"
#include "Utility/Streams/BlobOutputStream.h"
#include "Utility/String/Ascii.h"

static void loadTable(std::string_view name, const Blob &data) {
    // Reads a binary table with the parser the engine picks for it in MM8.
    if (name == "dmonlist.bin") {
        MonsterList table;
        deserialize(data, &table, GameTitle::MM8);
    } else if (name == "dsounds.bin") {
        SoundList table;
        deserialize(data, &table, GameTitle::MM8);
    } else if (name.starts_with("dtile")) {
        TileTable table;
        deserialize(data, &table, GameTitle::MM8);
    } else if (name == "ddeclist.bin") {
        DecorationTable table;
        deserialize(data, &table, GameTitle::MM8);
    } else if (name == "dobjlist.bin") {
        ObjectTable table;
        deserialize(data, &table, GameTitle::MM8);
    } else if (name == "dsft.bin") {
        SpriteFrameTable table;
        deserialize(data, &table, GameTitle::MM8);
    } else if (name == "dift.bin") {
        IconFrameTable table;
        deserialize(data, &table);
    } else if (name == "dtft.bin") {
        TextureFrameTable table;
        deserialize(data, &table);
    } else if (name == "dpft.bin") {
        PortraitFrameTable table;
        deserialize(data, &table);
    } else {
        OverlayTable table;
        deserialize(data, &table);
    }
}

static uint16_t readNativeWord(std::string_view bytes, size_t offset) {
    return static_cast<uint8_t>(bytes[offset]) | (static_cast<uint8_t>(bytes[offset + 1]) << 8);
}

UNIT_TEST(MM8ResourceCensus, ArchivesOpenStrictly) {
    // Every MM8 archive opens with duplicate names refused, and only the language archives hold names longer than the
    // 15 characters the other archives can store.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    struct Archive {
        std::string_view path;
        LodVersion version;
        size_t entries;
        std::ptrdiff_t longNames;
    };
    for (const Archive &archive : {Archive{"data/englisht.lod", LOD_VERSION_MM8, 194, 0},
                                   Archive{"data/englishd.lod", LOD_VERSION_MM8, 3450, 406},
                                   Archive{"data/icons.lod", LOD_VERSION_MM6, 3943, 0},
                                   Archive{"data/bitmaps.lod", LOD_VERSION_MM6, 1818, 0},
                                   Archive{"data/sprites.lod", LOD_VERSION_MM6, 10688, 0},
                                   Archive{"data/games.lod", LOD_VERSION_MM6_GAME, 122, 0}}) {
        SCOPED_TRACE(archive.path);
        LodReader lod;
        ASSERT_NO_THROW(lod.open(data->read(archive.path)));
        EXPECT_EQ(lod.info().version, archive.version);
        const std::vector<std::string> names = lod.ls();
        EXPECT_EQ(names.size(), archive.entries);
        EXPECT_EQ(std::ranges::count_if(names, [](const std::string &name) { return name.size() > 15; }), archive.longNames);
    }
}

UNIT_TEST(MM8ResourceCensus, LanguagePayloadsDecode) {
    // Every entry of both MM8 language archives carries its own name in a 64-byte header, two of them in another case,
    // and decodes after the header is converted: tables, scripts and fonts in EnglishT, sounds, interface images and
    // PCX pictures in EnglishD.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    for (std::string_view path : {"data/englisht.lod", "data/englishd.lod"}) {
        SCOPED_TRACE(path);
        LodReader lod(data->read(path));
        std::vector<std::string> wrongHeaderNames;
        std::vector<std::string> undecodable;
        int sounds = 0;
        int fonts = 0;
        int images = 0;
        int pictures = 0;
        for (const std::string &name : lod.ls()) {
            const Blob raw = lod.read(name);
            const char *header = static_cast<const char *>(raw.data());
            if (!ascii::noCaseEquals(std::string_view(header, strnlen(header, std::min<size_t>(raw.size(), 64))), name))
                wrongHeaderNames.push_back(name);
            try {
                const Blob converted = lod::convertLanguageEntry(raw);
                const std::string lower = ascii::toLower(name);
                if (lower.ends_with(".wav")) {
                    sounds += lod::decodeMaybeCompressed(converted).str().starts_with("RIFF");
                } else if (lower.ends_with(".fnt")) {
                    fonts += lod::detectFont(lod::decodeMaybeCompressed(converted));
                } else if (lower.ends_with(".pcx")) {
                    pictures += !lod::decodeMaybeCompressed(converted).empty();
                } else if (path == "data/englishd.lod") {
                    images += lod::decodeImageSize(converted) != Sizei();
                } else {
                    (void) lod::decodeMaybeCompressed(converted);
                }
            } catch (const Exception &) {
                undecodable.push_back(name);
            }
        }
        EXPECT_EQ(wrongHeaderNames, std::vector<std::string>());
        EXPECT_EQ(undecodable, std::vector<std::string>());
        if (path == "data/englisht.lod") {
            EXPECT_EQ(fonts, 14);
            EXPECT_EQ(pictures, 1);
        } else {
            EXPECT_EQ(sounds, 3250);
            EXPECT_EQ(images, 194);
            EXPECT_EQ(pictures, 6);
        }
    }
}

UNIT_TEST(MM8ResourceCensus, LanguageArchiveRefusesNamesThatDifferOnlyInCase) {
    // A language archive with two entries whose names differ only in case is refused. When duplicates are allowed,
    // the first entry in directory order is the one read.
    LodInfo info;
    info.version = LOD_VERSION_MM8;
    info.description = "Language LOD";
    info.rootName = "language";
    Blob lod;
    BlobOutputStream stream(&lod, "language.lod");
    LodWriter writer(&stream, info);
    writer.write("a.wav", Blob::fromString("first"));
    writer.write("b.wav", Blob::fromString("second"));
    writer.close();
    stream.close();
    std::string bytes(lod.str());
    const size_t second = bytes.find("b.wav");
    ASSERT_NE(second, std::string::npos);
    bytes[second] = 'A'; // LodWriter folds names to lower case, so the duplicate is made in the written directory.
    const Blob duplicated = Blob::fromString(std::move(bytes));

    EXPECT_THROW(LodReader(Blob::copy(duplicated)), Exception);
    LodReader reader(Blob::copy(duplicated), LOD_ALLOW_DUPLICATES);
    EXPECT_EQ(reader.directoryEntryCount(), 2u);
    EXPECT_EQ(reader.entryNameAtDirectoryIndex(2), "A.wav");
    EXPECT_EQ(reader.ls(), std::vector<std::string>({"a.wav"}));
    EXPECT_EQ(reader.read("A.WAV").str(), "first");
}

UNIT_TEST(MM8ResourceCensus, BinaryTablesRejectTrailingAndMissingBytes) {
    // Every binary table MM8 reads loads exactly as shipped and refuses a byte more or a byte less, so a table whose
    // record size the reader gets wrong can't load with its records shifted.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    for (std::string_view name : {"ddeclist.bin", "dift.bin", "dmonlist.bin", "dobjlist.bin", "doverlay.bin", "dpft.bin",
                                  "dsft.bin", "dsounds.bin", "dtft.bin", "dtile.bin", "dtile2.bin", "dtile3.bin"}) {
        SCOPED_TRACE(name);
        const Blob table = data->textData(name);
        EXPECT_NO_THROW(loadTable(name, table));
        EXPECT_THROW(loadTable(name, Blob::concat(table, Blob::fromString(std::string(1, '\0')))), Exception);
        EXPECT_THROW(loadTable(name, table.subBlob(0, table.size() - 1)), Exception);
    }
}

UNIT_TEST(MM8ResourceCensus, BinaryTableCountsMatchTheLedger) {
    // The engine's MM8 readers find as many records in each table as the independent ledger decoder does.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    DecorationTable decorations;
    deserialize(data->textData("ddeclist.bin"), &decorations, GameTitle::MM8);
    EXPECT_EQ(decorations.decorations.size(), 286);
    ObjectTable objects;
    deserialize(data->textData("dobjlist.bin"), &objects, GameTitle::MM8);
    EXPECT_EQ(objects.pObjects.size(), 274);
    OverlayTable overlays;
    deserialize(data->textData("doverlay.bin"), &overlays);
    EXPECT_EQ(overlays.overlays.size(), 96);
    SpriteFrameTable sprites;
    deserialize(data->textData("dsft.bin"), &sprites, GameTitle::MM8);
    EXPECT_EQ(sprites.pSpriteSFrames.size(), 7641);
    for (auto [name, count] : {std::pair<std::string_view, size_t>{"dtile.bin", 882}, {"dtile2.bin", 450}, {"dtile3.bin", 450}}) {
        TileTable tiles;
        deserialize(data->textData(name), &tiles, GameTitle::MM8);
        EXPECT_EQ(tiles.tileCount(), count) << name;
    }
}

UNIT_TEST(MM8ResourceCensus, DecorationFieldsMatchTheNativeRecords) {
    // Decoration names and hints keep their original fields, and colored lights keep unsigned RGB channels.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    const Blob source = data->textData("ddeclist.bin");
    DecorationTable table;
    deserialize(source, &table, GameTitle::MM8);
    ASSERT_EQ(source.size(), 4 + 84 * table.decorations.size());
    for (size_t i = 0; i < table.decorations.size(); ++i) {
        SCOPED_TRACE(i);
        const std::string_view record = source.str().substr(4 + 84 * i, 84);
        const std::string_view name = record.substr(0, 32);
        const std::string_view hint = record.substr(32, 32);
        const DecorationData &decoration = table.decorations[i];
        EXPECT_TRUE(decoration.internalName == name.substr(0, name.find('\0')));
        EXPECT_TRUE(decoration.hint == hint.substr(0, hint.find('\0')));
        EXPECT_EQ(decoration.uType, std::bit_cast<int16_t>(readNativeWord(record, 64)));
        EXPECT_EQ(decoration.uDecorationHeight, readNativeWord(record, 66));
        EXPECT_EQ(decoration.uRadius, std::bit_cast<int16_t>(readNativeWord(record, 68)));
        EXPECT_EQ(decoration.uLightRadius, std::bit_cast<int16_t>(readNativeWord(record, 70)));
        EXPECT_EQ(decoration.uSpriteID, readNativeWord(record, 72));
        EXPECT_EQ(static_cast<DecorationDataFlags::underlying_type>(decoration.uFlags), readNativeWord(record, 74));
        EXPECT_EQ(std::to_underlying(decoration.uSoundID), std::bit_cast<int16_t>(readNativeWord(record, 76)));
        EXPECT_EQ(decoration.uColoredLight, Color(static_cast<uint8_t>(record[80]), static_cast<uint8_t>(record[81]),
                                                  static_cast<uint8_t>(record[82])));
    }
}

UNIT_TEST(MM8ResourceCensus, SpriteFrameIndexMatchesTheNativeRecords) {
    // MM8 sprite lookup uses the shipped name index, whose entries select frames from the physical array.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    const Blob source = data->textData("dsft.bin");
    SpriteFrameTable table;
    deserialize(source, &table, GameTitle::MM8);
    const size_t indexOffset = 8 + 60 * table.pSpriteSFrames.size();
    ASSERT_EQ(source.size(), indexOffset + 2 * table.pSpriteEFrames.size());
    for (size_t i = 0; i < table.pSpriteEFrames.size(); ++i) {
        SCOPED_TRACE(i);
        const uint16_t index = readNativeWord(source.str(), indexOffset + 2 * i);
        EXPECT_LT(index, table.pSpriteSFrames.size());
        EXPECT_EQ(table.pSpriteEFrames[i], index);
    }
}

UNIT_TEST(MM8ResourceCensus, LanguageDataArchiveHoldsNoFont) {
    // MM8-Rel.exe looks for fonts in EnglishD.lod before EnglishT.lod, so a font there would be drawn instead of the
    // one the engine reads from icons.lod.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    LodReader localized(data->read("data/englishd.lod"));
    for (std::string_view font : {"arrus.fnt", "autonote.fnt", "book.fnt", "book2.fnt", "cchar.fnt", "comic.fnt",
                                  "create.fnt", "endgame.fnt", "lucida.fnt", "quick.fnt", "smallnum.fnt", "spell.fnt"})
        EXPECT_FALSE(localized.exists(font)) << font;
}
