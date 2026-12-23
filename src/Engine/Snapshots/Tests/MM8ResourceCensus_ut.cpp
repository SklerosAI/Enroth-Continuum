#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <ranges>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/Evt/EvtProgram.h"
#include "Engine/GameTitle.h"
#include "Engine/Graphics/FaceEnums.h"
#include "Engine/Graphics/MM8OutdoorTiles.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8HouseMovies.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8MapDecode.h"
#include "Engine/Snapshots/TableSerialization.h"
#include "Engine/Tables/ChestTable.h"
#include "Engine/Tables/DecorationTable.h"
#include "Engine/Tables/HouseTable.h"
#include "Engine/Tables/IconFrameTable.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/Tables/OverlayTable.h"
#include "Engine/Tables/PortraitFrameTable.h"
#include "Engine/Tables/TextureFrameTable.h"
#include "Engine/Tables/TileTable.h"

#include "GUI/MM8HudLayout.h"
#include "GUI/UI/MM8Spellbook.h"

#include "Library/Image/Pcx.h"
#include "Library/Lod/LodReader.h"
#include "Library/Lod/LodWriter.h"
#include "Library/LodFormats/LodFormats.h"
#include "Library/Vid/VidReader.h"

#include "Media/Audio/GameSoundArchive.h"
#include "Media/Audio/SoundList.h"
#include "Media/GameMovieArchives.h"
#include "Media/MM6MovieLookup.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"
#include "Utility/ScopedRollback.h"
#include "Utility/Streams/BlobOutputStream.h"
#include "Utility/String/Ascii.h"
#include "Utility/String/Format.h"
#include "Utility/String/Transformations.h"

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

static void collectMM8FaceBitmaps(const auto &faces, const auto &textures, TextureFrameTable *animations, std::set<std::string> *names) {
    ASSERT_EQ(faces.size(), textures.size());
    for (size_t i = 0; i < faces.size(); ++i) {
        const auto &field = textures[i];
        const std::string name = ascii::toLower(std::string_view(field.begin(), std::find(field.begin(), field.end(), '\0')));
        if (name.empty())
            continue;
        if (faces[i].attributes & std::to_underlying(FACE_ANIMATED)) {
            const int first = animations->animationId(name);
            if (first >= 0) {
                ASSERT_TRUE(animations->frames()[first].flags & FRAME_FIRST);
                for (size_t frame = first; ; ++frame) {
                    ASSERT_LT(frame, animations->frames().size());
                    names->insert(ascii::toLower(animations->frames()[frame].textureName));
                    if (!(animations->frames()[frame].flags & FRAME_HAS_MORE))
                        break;
                }
                continue;
            }
        }
        names->insert(name);
    }
}

UNIT_TEST(MM8ResourceCensus, MapTexturesUseNativeBitmaps) {
    // Base maps, terrain banks and events select native bitmaps and decoration definitions.
    const auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    ScopedRollback restoreFiles(&dfs, &data->files());
    ResourceManager resources;
    resources.open(1.0f, 1.0f, GameTitle::MM8);
    TextureFrameTable animations;
    deserialize(resources.eventsData("dtft.bin"), &animations);
    DecorationTable decorations;
    deserialize(resources.eventsData("ddeclist.bin"), &decorations, GameTitle::MM8);

    std::set<std::string> names;
    std::map<std::string, int> unknownDecorations;
    const auto collectDecorations = [&](const auto &location, const std::string &map) {
        for (const auto &field : location.decorationNames) {
            const std::string_view name(field.begin(), std::find(field.begin(), field.end(), '\0'));
            if (!name.empty() && decorations.decorationId(name) == DECORATION_NULL)
                ++unknownDecorations[map];
        }
    };
    int maps = 0;
    for (const std::string &name : data->mapNames(".blv")) {
        SCOPED_TRACE(name);
        IndoorLocation_MM8 location;
        decodeMM8IndoorBase(data->gamesData(name), &location);
        ASSERT_NO_FATAL_FAILURE(collectMM8FaceBitmaps(location.faces, location.faceTextures, &animations, &names));
        collectDecorations(location, name);
        ++maps;
    }
    for (const std::string &name : data->mapNames(".odm")) {
        SCOPED_TRACE(name);
        auto location = std::make_unique<OutdoorLocation_MM8>();
        decodeMM8OutdoorBase(data->gamesData(name), location.get());
        EXPECT_EQ(location->skyTexture.front(), '\0');
        for (const auto &model : location->modelExtras)
            ASSERT_NO_FATAL_FAILURE(collectMM8FaceBitmaps(model.faces, model.faceTextures, &animations, &names));
        collectDecorations(*location, name);
        ++maps;
    }
    EXPECT_EQ(maps, 61);
    EXPECT_EQ(unknownDecorations, (std::map<std::string, int>{{"d42.blv", 31}}));

    for (int bank = 0; bank < 3; ++bank) {
        TileTable tiles;
        deserialize(resources.eventsData(mm8::outdoorTileTable(bank)), &tiles, GameTitle::MM8);
        for (int id = 0; id < tiles.tileCount(); ++id) {
            const std::string name = ascii::toLower(tiles.tile(id).textureName);
            if (!name.empty() && name != "null")
                names.insert(name);
        }
    }
    for (const std::string &script : data->textNames(".evt")) {
        EvtProgram program = EvtProgram::load(resources.eventsData(script), GameTitle::MM8);
        for (const EventTrigger &trigger : program.enumerateTriggers(EVENT_SetTexture))
            names.insert(ascii::toLower(program.instruction(trigger.eventId, trigger.eventStep).str));
        for (const EventTrigger &trigger : program.enumerateTriggers(EVENT_SetSprite)) {
            const EvtInstruction &instruction = program.instruction(trigger.eventId, trigger.eventStep);
            if (instruction.str.empty() || instruction.str == "0" || decorations.decorationId(instruction.str) != DECORATION_NULL)
                continue;
            EXPECT_EQ(script, "out07.evt");
            EXPECT_EQ(instruction.data.sprite_texture_descr.hide, 0);
            EXPECT_GE(instruction.data.sprite_texture_descr.cog, 20);
            EXPECT_LE(instruction.data.sprite_texture_descr.cog, 24);
        }
    }
    for (std::string_view name : {"plansky1", "plansky3", "pending"})
        names.emplace(name);
    for (std::string_view liquid : {"hdwtr", "hdlav", "hwoil"})
        for (int frame = 0; frame < 7; ++frame)
            names.insert(fmt::format("{}{:03}", liquid, frame));

    LodReader bitmaps(data->read("data/bitmaps.lod"));
    EXPECT_EQ(names.size(), 1064);
    for (const std::string &name : names) {
        SCOPED_TRACE(name);
        ASSERT_TRUE(bitmaps.exists(name));
        const Sizei size = lod::decodeImageSize(bitmaps.read(name));
        EXPECT_NE(size, Sizei());
        EXPECT_EQ(resources.bitmapSize(name), size);
    }
}

UNIT_TEST(MM8ResourceCensus, SpriteSequencesUseNativeImagesAndPalettes) {
    // Every referenced decoration, monster, object and overlay animation resolves all of its octants and palettes.
    const auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    ScopedRollback restoreFiles(&dfs, &data->files());
    ResourceManager resources;
    resources.open(1.0f, 1.0f, GameTitle::MM8);
    DecorationTable decorations;
    ObjectTable objects;
    OverlayTable overlays;
    MonsterList monsters;
    SpriteFrameTable frames;
    deserialize(resources.eventsData("ddeclist.bin"), &decorations, GameTitle::MM8);
    deserialize(resources.eventsData("dobjlist.bin"), &objects, GameTitle::MM8);
    deserialize(resources.eventsData("doverlay.bin"), &overlays);
    deserialize(resources.eventsData("dmonlist.bin"), &monsters, GameTitle::MM8);
    deserialize(data->textData("dsft.bin"), &frames, GameTitle::MM8);

    std::set<int> starts;
    for (const DecorationData &decoration : decorations.decorations)
        starts.insert(decoration.uSpriteID);
    for (const ObjectData &object : objects.pObjects)
        if (!object.NoSprite())
            starts.insert(object.uSpriteID);
    for (const OverlayData &overlay : overlays.overlays)
        starts.insert(overlay.uSpriteFramesetID);
    const auto addGroup = [&](std::string_view group) {
        if (group.empty())
            return;
        const int first = frames.FastFindSprite(group);
        ASSERT_TRUE(ascii::noCaseEquals(frames.pSpriteSFrames[first].spriteName, group)) << group; // "null" is frame 0.
        starts.insert(first);
    };
    for (const MonsterDesc &monster : monsters.monsters)
        for (const std::string &group : monster.spriteNames)
            addGroup(group);
    for (std::string_view group : {"spell11", "spell84"})
        addGroup(group);

    std::set<int> visited;
    std::set<int> palettes;
    std::set<std::string> images;
    for (int first : starts) {
        ASSERT_GE(first, 0);
        ASSERT_LT(first, frames.pSpriteSFrames.size());
        const SpriteFrameFlags layout = frames.pSpriteSFrames[first].flags;
        for (int id = first; ; ++id) {
            ASSERT_LT(id, frames.pSpriteSFrames.size());
            const SpriteFrame &frame = frames.pSpriteSFrames[id];
            visited.insert(id);
            if (frame.paletteId)
                palettes.insert(frame.paletteId);
            if (frame.textureName != "null") {
                for (int view = 0; view < 8; ++view)
                    images.insert(ascii::toLower(frame.imageName(layout, view, GameTitle::MM8, &resources)));
            }
            if (!(frame.flags & SPRITE_FRAME_HAS_MORE))
                break;
        }
    }
    EXPECT_EQ(visited.size(), 7367);
    EXPECT_EQ(images.size(), 8823);
    EXPECT_EQ(palettes.size(), 169);

    const LodReader sprites(data->read("data/sprites.lod"));
    for (const std::string &name : images) {
        SCOPED_TRACE(name);
        ASSERT_TRUE(sprites.exists(name));
        const Sizei size = lod::decodeSpriteSize(sprites.read(name));
        EXPECT_NE(size, Sizei());
        EXPECT_EQ(resources.spriteSize(name), size);
    }
    const LodReader bitmaps(data->read("data/bitmaps.lod"));
    for (int id : palettes) {
        SCOPED_TRACE(id);
        const std::string name = fmt::format("pal{:03}", id);
        ASSERT_TRUE(bitmaps.exists(name));
        const Palette palette = resources.palette(id);
        EXPECT_TRUE(std::ranges::any_of(std::views::iota(0, 256), [&](int index) {
            return palette.colors[index] != Color(index, index, index, 255);
        }));
    }
}

UNIT_TEST(MM8ResourceCensus, InterfacePicturesAndFontsUseNativeProviders) {
    // Item, spellbook and interface art must resolve in the archive selected by its consumer.
    const auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    ScopedRollback restoreFiles(&dfs, &data->files());
    ResourceManager resources;
    resources.open(1.0f, 1.0f, GameTitle::MM8);
    auto items = std::make_unique<ItemTable>();
    items->LoadItems(resources.eventsData("items.txt"), GameTitle::MM8);
    int pictures = 0;
    std::set<std::string> icons;
    for (const ItemData &item : items->items) {
        if (item.iconName.empty() || ascii::noCaseEquals(item.iconName, "null"))
            continue;
        icons.insert(ascii::toLower(item.iconName));
        ++pictures;
    }
    EXPECT_EQ(pictures, 620);

    ScopedRollback restoreChests(&chestTable, decltype(chestTable)());
    initializeChests(GameTitle::MM8);
    for (const ChestData &chest : chestTable)
        icons.insert(chest.textureName);

    IconFrameTable animations;
    deserialize(resources.eventsData("dift.bin"), &animations);
    for (std::string_view animation : {"spell21", "spell27", "sp109", "spell96", "turnhour", "turnstart", "turnstop"}) {
        SCOPED_TRACE(animation);
        const int first = animations.animationId(animation);
        ASSERT_GE(first, 0);
        ASSERT_TRUE(animations.frames()[first].flags & FRAME_FIRST);
        for (size_t frame = first; ; ++frame) {
            ASSERT_LT(frame, animations.frames().size());
            const IconFrameData &entry = animations.frames()[frame];
            icons.insert(ascii::toLower(entry.textureName));
            if (!(entry.flags & FRAME_HAS_MORE))
                break;
        }
    }
    std::set<std::string> localized = {std::string(mm8SharedExitIcon)};
    localized.emplace(mm8MainMenuBackground.name);
    for (const MM8HudButton &button : mm8MainMenuButtons)
        for (std::string_view name : {button.normal, button.pressed, button.hover})
            localized.emplace(name);
    for (int page = 0; page < MM8_SPELLBOOK_PAGE_COUNT; ++page) {
        localized.insert(mm8SpellbookPageName(page));
        for (bool selected : {false, true}) {
            icons.insert(mm8SpellbookTabName(page, selected));
            for (int slot = 1; slot <= mm8SpellbookSpellCount(page); ++slot)
                icons.insert(mm8SpellbookPictureName(page, slot, selected));
        }
    }
    std::array<std::pair<std::string_view, std::set<std::string> *>, 2> providers = {{
        {"data/icons.lod", &icons}, {"data/englishd.lod", &localized},
    }};
    for (const auto &[path, names] : providers) {
        const bool language = names == &localized;
        const LodReader directory(data->read(path));
        int fonts = 0;
        for (const std::string &name : directory.ls()) {
            const Blob raw = directory.read(name);
            const Blob entry = language ? lod::convertLanguageEntry(raw) : Blob::share(raw);
            if (lod::detectImage(entry) || name.ends_with(".pcx")) {
                names->insert(name);
            } else if (!language && name.ends_with(".fnt")) {
                ++fonts;
                EXPECT_GT(resources.font(name).height(), 0) << name;
            }
        }
        EXPECT_EQ(fonts, language ? 0 : 14);
        for (const std::string &name : *names) {
            SCOPED_TRACE(path);
            SCOPED_TRACE(name);
            ASSERT_TRUE(directory.exists(name));
            const Sizei size = language ? resources.localizedIconSize(name) : resources.iconSize(name);
            const Blob raw = directory.read(name);
            const Blob entry = language ? lod::convertLanguageEntry(raw) : Blob::share(raw);
            const Sizei expected = name.ends_with(".pcx") ? pcx::decodeSize(lod::decodeMaybeCompressed(entry)) : lod::decodeImageSize(entry);
            EXPECT_NE(size, Sizei());
            EXPECT_EQ(size, expected);
        }
    }
}

UNIT_TEST(MM8ResourceCensus, SoundAndMovieReferencesUseNativeProviders) {
    // Native sound-table entries, scheduled movies and house animations use the MM8 audio and video archives.
    const auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    ScopedRollback restoreFiles(&dfs, &data->files());
    ResourceManager resources;
    resources.open(1.0f, 1.0f, GameTitle::MM8);
    GameSoundArchive sounds;
    sounds.open(data->files(), GameTitle::MM8);
    SoundList list;
    deserialize(resources.eventsData("dsounds.bin"), &list, GameTitle::MM8);
    MonsterList monsters;
    deserialize(resources.eventsData("dmonlist.bin"), &monsters, GameTitle::MM8);
    int silentMonsterSlots = 0;
    for (const MonsterDesc &monster : monsters.monsters)
        for (SoundId id : monster.soundSampleIds)
            silentMonsterSlots += std::to_underlying(id) != 0 && !list.soundInfo(id);
    EXPECT_EQ(silentMonsterSlots, 57);
    DecorationTable decorations;
    deserialize(resources.eventsData("ddeclist.bin"), &decorations, GameTitle::MM8);
    for (const DecorationData &decoration : decorations.decorations)
        if (std::to_underlying(decoration.uSoundID) > 0)
            EXPECT_NE(list.soundInfo(decoration.uSoundID), nullptr);
    LodReader language(data->read("data/englishd.lod"));
    std::set<std::string> samples;
    int namedIds = 0;
    for (const SoundInfo &sound : list.sounds() | std::views::values) {
        if (sound.name.empty() || ascii::noCaseEquals(sound.name, "null"))
            continue;
        samples.insert(ascii::toLower(sound.name) + ".wav");
        ++namedIds;
    }
    EXPECT_EQ(namedIds, 3437);
    for (const std::string &name : language.ls())
        if (name.ends_with(".wav"))
            samples.insert(name);
    EXPECT_EQ(samples.size(), 3250);
    for (const std::string &name : samples) {
        SCOPED_TRACE(name);
        ASSERT_TRUE(language.exists(name));
        const Blob decoded = sounds.read(name.substr(0, name.size() - 4));
        EXPECT_TRUE(decoded.str().starts_with("RIFF"));
        EXPECT_EQ(decoded.str(), lod::decodeMaybeCompressed(lod::convertLanguageEntry(language.read(name))).str());
    }

    const auto paths = gameMovieArchivePaths(GameTitle::MM8);
    const VidReader first(data->read(paths[0]));
    const VidReader second(data->read(paths[1]));
    const auto movies = mm8::decodeHouseMovies(mm8::Executable(data->read("mm8-rel.exe")));
    ScopedRollback restoreHouses(&houseTable, decltype(houseTable)());
    initializeHouses(resources.eventsData("2devents.txt"), GameTitle::MM8);

    std::set<int> silentHouses;
    std::set<std::string> requested = {"3dologo", "new world logo", "jvc", "intro", "losegame", "wingame"};
    for (HouseId id : houseTable.indices()) {
        const HouseData &house = houseTable[id];
        if (house.name.empty())
            continue;
        const std::string &name = movies.at(house.uAnimationID).name;
        if (lookupMovieBlob(GameTitle::MM8, first, second, name))
            requested.insert(ascii::toLower(name));
        else
            silentHouses.insert(std::to_underlying(id));
    }
    EXPECT_EQ(silentHouses, std::set<int>({215, 499}));

    int scriptMovies = 0;
    for (const std::string &script : data->textNames(".evt")) {
        EvtProgram program = EvtProgram::load(resources.eventsData(script), GameTitle::MM8);
        for (const EventTrigger &trigger : program.enumerateTriggers(EVENT_PlaySound))
            EXPECT_NE(list.soundInfo(program.instruction(trigger.eventId, trigger.eventStep).data.sound_descr.sound_id), nullptr);
        for (const EventTrigger &trigger : program.enumerateTriggers(EVENT_ShowMovie)) {
            requested.insert(ascii::toLower(trimRemoveQuotes(program.instruction(trigger.eventId, trigger.eventStep).str)));
            ++scriptMovies;
        }
    }
    EXPECT_EQ(scriptMovies, 8);
    for (const std::string &name : requested) {
        SCOPED_TRACE(name);
        const Blob payload = lookupMovieBlob(GameTitle::MM8, first, second, name);
        EXPECT_TRUE(payload.str().starts_with("SMK") || payload.str().starts_with("BIK"));
    }
}
