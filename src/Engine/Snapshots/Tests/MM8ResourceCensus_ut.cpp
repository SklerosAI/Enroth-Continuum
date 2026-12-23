#include <algorithm>
#include <bit>
#include <cstdint>
#include <cstring>
#include <memory>
#include <set>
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

static uint32_t readNativeDword(std::string_view bytes, size_t offset) {
    return readNativeWord(bytes, offset) | (static_cast<uint32_t>(readNativeWord(bytes, offset + 2)) << 16);
}

static int16_t readNativeSignedWord(std::string_view bytes, size_t offset) {
    return std::bit_cast<int16_t>(readNativeWord(bytes, offset));
}

static std::string_view readNativeName(std::string_view record, size_t offset, size_t width) {
    const auto field = record.substr(offset, width);
    return field.substr(0, field.find('\0'));
}

UNIT_TEST(MM8ResourceCensus, ObjectAndOverlayRecordsProjectConsumedFields) {
    const auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    const Blob objects = data->textData("dobjlist.bin");
    ObjectTable objectTable;
    deserialize(objects, &objectTable, GameTitle::MM8);
    ASSERT_EQ(objectTable.pObjects.size(), 274u);
    ASSERT_EQ(objects.size(), 4 + 56 * objectTable.pObjects.size());
    for (size_t i = 0; i < objectTable.pObjects.size(); ++i) {
        SCOPED_TRACE(i);
        const auto row = objects.str().substr(4 + 56 * i, 56);
        const auto &object = objectTable.pObjects[i];
        EXPECT_EQ(std::to_underlying(object.uObjectID), readNativeWord(row, 32));
        EXPECT_EQ(object.uRadius, readNativeSignedWord(row, 34));
        EXPECT_EQ(object.uHeight, readNativeSignedWord(row, 36));
        EXPECT_EQ(static_cast<uint16_t>(static_cast<int16_t>(object.uFlags)), readNativeWord(row, 38));
        EXPECT_EQ(object.uSpriteID, readNativeWord(row, 40));
        EXPECT_EQ(object.uLifetime.ticks(), readNativeSignedWord(row, 42));
        EXPECT_EQ(object.uSpeed, readNativeSignedWord(row, 48));
        EXPECT_EQ(object.uParticleTrailColor, Color(static_cast<uint8_t>(row[50]), static_cast<uint8_t>(row[51]), static_cast<uint8_t>(row[52])));
    }

    const Blob overlays = data->textData("doverlay.bin");
    OverlayTable overlayTable;
    deserialize(overlays, &overlayTable);
    ASSERT_EQ(overlayTable.overlays.size(), 96u);
    ASSERT_EQ(overlays.size(), 4 + 8 * overlayTable.overlays.size());
    for (size_t i = 0; i < overlayTable.overlays.size(); ++i) {
        SCOPED_TRACE(i);
        const auto row = overlays.str().substr(4 + 8 * i, 8);
        const auto &overlay = overlayTable.overlays[i];
        EXPECT_EQ(overlay.uOverlayID, readNativeWord(row, 0));
        EXPECT_EQ(overlay.uOverlayType, readNativeWord(row, 2));
        EXPECT_EQ(overlay.uSpriteFramesetID, readNativeWord(row, 4));
    }
}

UNIT_TEST(MM8ResourceCensus, MonsterAndSoundRecordsProjectConsumedFields) {
    const auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    const Blob monsters = data->textData("dmonlist.bin");
    MonsterList monsterTable;
    deserialize(monsters, &monsterTable, GameTitle::MM8);
    ASSERT_EQ(readNativeDword(monsters.str(), 0), 198u);
    ASSERT_EQ(monsters.size(), 4 + 184 * 198u);
    for (int id = 1; id <= 198; ++id) {
        SCOPED_TRACE(id);
        const auto row = monsters.str().substr(4 + 184 * (id - 1), 184);
        const auto &monster = monsterTable.monsters[static_cast<MonsterId>(id)];
        EXPECT_EQ(monster.monsterHeight, readNativeWord(row, 0));
        EXPECT_EQ(monster.monsterRadius, readNativeWord(row, 2));
        EXPECT_EQ(monster.movementSpeed, readNativeWord(row, 4));
        EXPECT_EQ(monster.toHitRadius, readNativeSignedWord(row, 6));
        EXPECT_EQ(monster.tintColor, Color::fromC32(readNativeDword(row, 8)));
        for (auto sound : monster.soundSampleIds.indices())
            EXPECT_EQ(std::to_underlying(monster.soundSampleIds[sound]), readNativeWord(row, 12 + 2 * std::to_underlying(sound)));
        EXPECT_TRUE(monster.internalMonsterName == readNativeName(row, 20, 64));
        for (auto animation : monster.spriteNames.indices())
            EXPECT_TRUE(monster.spriteNames[animation] == readNativeName(row, 84 + 10 * std::to_underlying(animation), 10));
    }

    const Blob sounds = data->textData("dsounds.bin");
    SoundList soundTable;
    deserialize(sounds, &soundTable, GameTitle::MM8);
    ASSERT_EQ(readNativeDword(sounds.str(), 0), 3448u);
    ASSERT_EQ(sounds.size(), 4 + 152 * 3448u);
    std::set<uint32_t> seen;
    for (size_t i = 0; i < 3448; ++i) {
        SCOPED_TRACE(i);
        const auto row = sounds.str().substr(4 + 152 * i, 152);
        const auto id = readNativeDword(row, 64);
        if (!seen.insert(id).second)
            continue;
        const auto *sound = soundTable.soundInfo(static_cast<SoundId>(id));
        ASSERT_NE(sound, nullptr);
        EXPECT_EQ(std::to_underlying(sound->soundId), id);
        EXPECT_TRUE(sound->name == readNativeName(row, 0, 64));
        EXPECT_EQ(std::to_underlying(sound->type), readNativeDword(row, 68));
        EXPECT_EQ(static_cast<uint32_t>(static_cast<SoundFlags::underlying_type>(sound->flags)), readNativeDword(row, 72));
    }
    EXPECT_EQ(seen.size(), 3438u);
}

UNIT_TEST(MM8ResourceCensus, SpriteAndPortraitRecordsProjectDurationsAndFlags) {
    const auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    const Blob sprites = data->textData("dsft.bin");
    SpriteFrameTable spriteTable;
    deserialize(sprites, &spriteTable, GameTitle::MM8);
    ASSERT_EQ(spriteTable.pSpriteSFrames.size(), 7641u);
    ASSERT_GE(sprites.size(), 8 + 60 * spriteTable.pSpriteSFrames.size());
    for (size_t i = 0; i < spriteTable.pSpriteSFrames.size(); ++i) {
        SCOPED_TRACE(i);
        const auto row = sprites.str().substr(8 + 60 * i, 60);
        const auto &frame = spriteTable.pSpriteSFrames[i];
        EXPECT_TRUE(frame.spriteName == ascii::toLower(readNativeName(row, 0, 12)));
        EXPECT_TRUE(frame.textureName == ascii::toLower(readNativeName(row, 12, 12)));
        EXPECT_EQ(frame.scale, std::bit_cast<int32_t>(readNativeDword(row, 40)) / 65536.0f);
        EXPECT_EQ(static_cast<uint32_t>(static_cast<SpriteFrameFlags::underlying_type>(frame.flags)), readNativeDword(row, 44));
        EXPECT_EQ(frame.glowRadius, readNativeSignedWord(row, 48));
        EXPECT_EQ(frame.paletteId, readNativeSignedWord(row, 50));
        EXPECT_EQ(frame.frameLength.ticks(), 8 * readNativeSignedWord(row, 54));
        EXPECT_EQ(frame.animationLength.ticks(), 8 * readNativeSignedWord(row, 56));
    }

    const Blob portraits = data->textData("dpft.bin");
    PortraitFrameTable portraitTable;
    deserialize(portraits, &portraitTable);
    ASSERT_EQ(portraitTable.pFrames.size(), 76u);
    ASSERT_EQ(portraits.size(), 4 + 10 * portraitTable.pFrames.size());
    for (size_t i = 0; i < portraitTable.pFrames.size(); ++i) {
        SCOPED_TRACE(i);
        const auto row = portraits.str().substr(4 + 10 * i, 10);
        const auto &frame = portraitTable.pFrames[i];
        EXPECT_EQ(std::to_underlying(frame.portrait), readNativeWord(row, 0));
        EXPECT_EQ(frame.textureIndex, readNativeWord(row, 2));
        EXPECT_EQ(frame.frameLength.ticks(), 8 * readNativeSignedWord(row, 4));
        EXPECT_EQ(frame.animationLength.ticks(), 8 * readNativeSignedWord(row, 6));
        EXPECT_EQ(static_cast<FrameFlags::underlying_type>(frame.flags), readNativeSignedWord(row, 8));
    }
}

UNIT_TEST(MM8ResourceCensus, NativeTileRowsKeepTheirSourceIdentityAndFirstLookup) {
    const auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    for (std::string_view name : {"dtile.bin", "dtile2.bin", "dtile3.bin"}) {
        SCOPED_TRACE(name);
        const Blob source = data->textData(name);
        TileTable table;
        deserialize(source, &table, GameTitle::MM8);
        ASSERT_EQ(source.size(), 4 + 26 * table.tileCount());
        std::set<std::pair<Tileset, TileVariant>> keys;
        for (size_t i = 0; i < table.tileCount(); ++i) {
            SCOPED_TRACE(i);
            const auto row = source.str().substr(4 + 26 * i, 26);
            const auto &tile = table.tile(i);
            auto texture = ascii::toLower(readNativeName(row, 0, 16));
            if (texture.starts_with("wtrdr"))
                texture.insert(0, "h");
            EXPECT_TRUE(tile.textureName == texture);
            EXPECT_EQ(tile.sourceTileset, readNativeWord(row, 20));
            EXPECT_EQ(tile.sourceVariant, readNativeWord(row, 22));
            EXPECT_EQ(static_cast<TileFlags::underlying_type>(tile.flags), readNativeWord(row, 24));
            if (tile.tileset != TILESET_INVALID && tile.variant != TILE_VARIANT_INVALID && !texture.empty() && keys.emplace(tile.tileset, tile.variant).second)
                EXPECT_EQ(table.tileId(tile.tileset, tile.variant), i);
        }
    }
}

UNIT_TEST(MM8ResourceCensus, IconAndTextureAnimationsDecodeTheirDifferentStartBits) {
    const auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    const Blob icons = data->textData("dift.bin");
    IconFrameTable iconTable;
    deserialize(icons, &iconTable);
    ASSERT_EQ(readNativeDword(icons.str(), 0), 411u);
    ASSERT_EQ(icons.size(), 4 + 32 * 411u);
    std::set<std::string> names;
    for (size_t i = 0; i < 411; ++i) {
        SCOPED_TRACE(i);
        const auto row = icons.str().substr(4 + 32 * i, 32);
        auto name = ascii::toLower(readNativeName(row, 0, 12));
        if (name.empty() || !names.insert(name).second)
            continue;
        ASSERT_EQ(iconTable.animationId(name), i);
        if (readNativeWord(row, 28) & 4)
            EXPECT_EQ(iconTable.animationLength(i).ticks(), 8 * readNativeSignedWord(row, 26));
    }

    const Blob textures = data->textData("dtft.bin");
    TextureFrameTable textureTable;
    deserialize(textures, &textureTable);
    ASSERT_EQ(readNativeDword(textures.str(), 0), 25u);
    ASSERT_EQ(textures.size(), 4 + 20 * 25u);
    names.clear();
    for (size_t i = 0; i < 25; ++i) {
        SCOPED_TRACE(i);
        const auto row = textures.str().substr(4 + 20 * i, 20);
        EXPECT_EQ(textureTable.animationFrameLength(i).ticks(), 8 * readNativeSignedWord(row, 14));
        auto name = ascii::toLower(readNativeName(row, 0, 12));
        if (!name.empty() && names.insert(name).second)
            EXPECT_EQ(textureTable.animationId(name), i);
        if (readNativeWord(row, 18) & 2)
            EXPECT_EQ(textureTable.animationLength(i).ticks(), 8 * readNativeSignedWord(row, 16));
    }
}
