#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Resources/GameResourceArchive.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Graphics/ImageLoader.h"
#include "GUI/UI/MainMenuResources.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Snapshots/EntitySnapshots.h"
#include "Engine/Tables/MapTable.h"
#include "Media/Audio/GameSoundArchive.h"

#include "Library/Compression/Compression.h"
#include "Library/Binary/BinarySerialization.h"
#include "Library/FileSystem/Lowercase/LowercaseFileSystem.h"
#include "Library/FileSystem/Memory/MemoryFileSystem.h"
#include "Library/FileSystem/Native/NativeFileSystem.h"
#include "Library/Lod/LodSnapshots.h"
#include "Library/Lod/LodWriter.h"
#include "Library/LodFormats/LodFormats.h"
#include "Library/LodFormats/LodFormatSnapshots.h"
#include "Library/Snd/SndSnapshots.h"
#include "Utility/ScopedRollback.h"

#include "Utility/Exception.h"
#include "Utility/Streams/BlobOutputStream.h"

namespace {

Blob makeLod(LodVersion version, std::initializer_list<std::pair<std::string_view, Blob>> entries) {
    Blob result;
    BlobOutputStream stream(&result);
    LodWriter writer(&stream, {version, "synthetic", "data"});
    for (const auto &[name, data] : entries)
        writer.write(name, data);
    writer.close();
    stream.close();
    return result;
}

Blob languageEntry(std::string_view name, std::string_view content) {
    std::array<char, 64> fullName{};
    memcpy(fullName.data(), name.data(), name.size());
    Blob compressed = zlib::compress(Blob::view(content));
    LodImageHeader_MM6 header{};
    header.dataSize = compressed.size();
    header.decompressedSize = content.size();
    header.flags = 0x100;
    Blob tail = Blob::view(reinterpret_cast<const char *>(&header) + sizeof(header.name), sizeof(header) - sizeof(header.name));
    return Blob::concat(Blob::concat(Blob::view(fullName.data(), fullName.size()), tail), compressed);
}

// MM8 language entries keep the same header when their payload is stored without zlib compression.
Blob storedLanguageEntry(std::string_view name, std::string_view content) {
    std::array<char, 64> fullName{};
    memcpy(fullName.data(), name.data(), name.size());
    LodImageHeader_MM6 header{};
    header.dataSize = content.size();
    header.decompressedSize = 0;
    header.flags = 0x100;
    Blob tail = Blob::view(reinterpret_cast<const char *>(&header) + sizeof(header.name), sizeof(header) - sizeof(header.name));
    return Blob::concat(Blob::concat(Blob::view(fullName.data(), fullName.size()), tail), Blob::view(content));
}

Blob makeSnd(std::string_view name, std::string_view content) {
    const uint32_t count = 1;
    SndEntry_MM7 entry{};
    memcpy(entry.name.data(), name.data(), name.size());
    entry.offset = sizeof(count) + sizeof(entry);
    entry.size = content.size();
    entry.decompressedSize = content.size();
    return Blob::concat(Blob::concat(Blob::view(&count, sizeof(count)), Blob::view(&entry, sizeof(entry))), Blob::view(content));
}

} // namespace

UNIT_TEST(GameResourceArchives, LegacyRolesKeepTheirOwnTables) {
    MemoryFileSystem files("legacy");
    files.write("data/icons.lod", makeLod(LOD_VERSION_MM6, {{"table.txt", Blob::fromString("MM6")}}));
    files.write("data/events.lod", makeLod(LOD_VERSION_MM7, {{"table.txt", Blob::fromString("MM7")}}));
    GameResourceArchive archive;
    archive.open(files, GameTitle::MM6, GameResourceRole::TABLES_AND_EVENTS);
    EXPECT_EQ(archive.read("TABLE.TXT").str(), "MM6");
    archive.open(files, GameTitle::MM7, GameResourceRole::TABLES_AND_EVENTS);
    EXPECT_EQ(archive.read("table.txt").str(), "MM7");
    EXPECT_THROW(archive.open(files, GameTitle::MM7, GameResourceRole::LOCALIZED_MEDIA), Exception);
    EXPECT_THROW(archive.open(files, static_cast<GameTitle>(99), GameResourceRole::TABLES_AND_EVENTS), Exception);
}

UNIT_TEST(MM8ResourceArchives, LanguageHeaderIsSelectedByArchiveMetadata) {
    MemoryFileSystem files("mm8");
    files.write("data/englisht.lod", makeLod(LOD_VERSION_MM8, {{"table.txt", languageEntry("table.txt", "MM8 table")}}));
    // A legacy-version icons LOD in the same title must not have a language header stripped.
    files.write("data/icons.lod", makeLod(LOD_VERSION_MM7, {{"icon", Blob::fromString("legacy header")}}));
    GameResourceArchive archive;
    archive.open(files, GameTitle::MM8, GameResourceRole::TABLES_AND_EVENTS);
    EXPECT_EQ(lod::decodeMaybeCompressed(archive.read("TABLE.TXT")).str(), "MM8 table");
    archive.open(files, GameTitle::MM8, GameResourceRole::ICONS);
    EXPECT_EQ(archive.read("icon").str(), "legacy header");
}

UNIT_TEST(MM8ResourceArchives, TruncatedLanguageEntryIsRefused) {
    MemoryFileSystem files("mm8");
    files.write("data/englisht.lod", makeLod(LOD_VERSION_MM8, {{"table.txt", Blob::fromString("bad header")}}));
    files.write("data/events.lod", makeLod(LOD_VERSION_MM7, {{"table.txt", Blob::fromString("wrong-title fallback")}}));
    GameResourceArchive archive;
    archive.open(files, GameTitle::MM8, GameResourceRole::TABLES_AND_EVENTS);
    EXPECT_THROW_MESSAGE((void)archive.read("table.txt"), "shorter than its header");
}

UNIT_TEST(MM8ResourceArchives, FullWidthLanguageNamesWithSharedPrefixesRemainDistinct) {
    // A full directory name selects the entry even when its normalized payload name has the same short prefix as another entry.
    const std::string prefix(59, 'p');
    const std::string first = prefix + "a.wav";
    const std::string second = prefix + "b.wav";
    MemoryFileSystem files("language");
    Blob fixture = makeLod(LOD_VERSION_MM8, {
        {first.substr(0, 63), storedLanguageEntry(first, "first payload")},
        {second.substr(0, 63), languageEntry(second, "second payload")},
    });
    std::string bytes(fixture.str());
    const size_t directory = sizeof(LodHeader_MM6) + sizeof(LodEntry_MM6);
    bytes[directory + 63] = 'v';
    bytes[directory + sizeof(LodFileEntry_MM8) + 63] = 'v';
    const Blob fullNames = Blob::fromString(std::move(bytes));
    files.write("data/englisht.lod", fullNames);
    files.write("data/englishd.lod", fullNames);

    GameResourceArchive tables;
    tables.open(files, GameTitle::MM8, GameResourceRole::TABLES_AND_EVENTS);
    EXPECT_FALSE(tables.exists(prefix.substr(0, 15)));
    EXPECT_FALSE(tables.exists(first.substr(0, 63)));
    Blob entry = tables.read(std::string(59, 'P') + "A.WAV");
    EXPECT_EQ(entry.str().substr(0, 15), prefix.substr(0, 15));
    EXPECT_EQ(lod::decodeMaybeCompressed(entry).str(), "first payload");
    EXPECT_EQ(lod::decodeMaybeCompressed(tables.read(second)).str(), "second payload");

    GameSoundArchive sounds;
    sounds.open(files, GameTitle::MM8);
    EXPECT_FALSE(sounds.exists(prefix));
    EXPECT_EQ(sounds.read(std::string(59, 'P') + "A").str(), "first payload");
    EXPECT_EQ(sounds.read(second).str(), "second payload");
}

UNIT_TEST(MM8ResourceArchives, StrictProvidersRejectExactAndCaseFoldedDirectoryDuplicates) {
    // Two entries claiming the same full name make each strict provider refuse the archive.
    const std::string first = "synthetic_common_prefix_a.wav";
    const std::string second = "synthetic_common_prefix_b.wav";
    const Blob fixture = makeLod(LOD_VERSION_MM8, {
        {first, storedLanguageEntry(first, "first payload")},
        {second, languageEntry(second, "second payload")},
    });
    const size_t secondName = sizeof(LodHeader_MM6) + sizeof(LodEntry_MM6) + sizeof(LodFileEntry_MM8);
    for (char initial : {'s', 'S'}) {
        std::string bytes(fixture.str());
        bytes.replace(secondName, first.size(), first);
        bytes[secondName] = initial;
        const Blob duplicated = Blob::fromString(std::move(bytes));
        MemoryFileSystem files("duplicates");
        files.write("data/englisht.lod", duplicated);
        files.write("data/englishd.lod", duplicated);
        GameResourceArchive resources;
        EXPECT_THROW_MESSAGE(resources.open(files, GameTitle::MM8, GameResourceRole::TABLES_AND_EVENTS), "duplicate entries");
        EXPECT_THROW_MESSAGE(resources.open(files, GameTitle::MM8, GameResourceRole::LOCALIZED_MEDIA), "duplicate entries");
        GameSoundArchive sounds;
        EXPECT_THROW_MESSAGE(sounds.open(files, GameTitle::MM8), "duplicate entries");
    }
}

UNIT_TEST(MM8ResourceArchives, LocalizedImageUsesItsImageHeaderAndDirectoryKey) {
    // The language image retains its dimensions, pixels and palette when looked up by its directory key.
    LodImageHeader_MM6 header{};
    header.size = 2;
    header.dataSize = 2;
    header.width = 2;
    header.height = 1;
    const std::string name = "synthetic_localized_button";
    const std::string payloadName = "synthetic_picture_header";
    std::array<char, 64> fullName{};
    std::ranges::copy(payloadName, fullName.begin());
    const std::array<uint8_t, 2> pixels = {1, 0};
    std::array<uint8_t, 0x300> palette{};
    palette[3] = 47;
    const Blob tail = Blob::view(reinterpret_cast<const char *>(&header) + sizeof(header.name), sizeof(header) - sizeof(header.name));
    const Blob entry = Blob::concat(Blob::concat(Blob::view(fullName.data(), fullName.size()), tail),
                                    Blob::concat(Blob::view(pixels.data(), pixels.size()), Blob::view(palette.data(), palette.size())));
    MemoryFileSystem files("language");
    files.write("data/englishd.lod", makeLod(LOD_VERSION_MM8, {{name, Blob::share(entry)}}));
    GameResourceArchive archive;
    archive.open(files, GameTitle::MM8, GameResourceRole::LOCALIZED_MEDIA);
    EXPECT_FALSE(archive.exists(payloadName));
    const LodImage image = lod::decodeImage(archive.read(name));
    EXPECT_EQ(image.image.size(), Sizei(2, 1));
    EXPECT_EQ(image.image[0][0], 1);
    EXPECT_EQ(image.image[0][1], 0);
    EXPECT_EQ(image.palette.colors[1], Color(47, 0, 0));
}

UNIT_TEST(MM8ResourceArchives, SoundSourceChangesTitleWithoutReusingEntries) {
    MemoryFileSystem files("sounds");
    files.write("sounds/audio.snd", makeSnd("legacy.wav", "RIFF legacy sample"));
    const std::string longName = "voice_shared_prefix_character_one.wav";
    const std::string otherName = "voice_shared_prefix_character_two.wav";
    files.write("data/englishd.lod", makeLod(LOD_VERSION_MM8, {
        {longName, languageEntry(longName, "RIFF MM8 voice one")},
        {otherName, languageEntry(otherName, "RIFF MM8 voice two")}
    }));
    GameSoundArchive archive;
    for (GameTitle title : {GameTitle::MM6, GameTitle::MM8, GameTitle::MM7, GameTitle::MM8}) {
        archive.open(files, title);
        if (title == GameTitle::MM8) {
            EXPECT_FALSE(archive.exists("legacy.wav"));
            EXPECT_EQ(archive.read(longName).str(), "RIFF MM8 voice one");
            EXPECT_EQ(archive.read(otherName).str(), "RIFF MM8 voice two");
            EXPECT_TRUE(archive.exists("VOICE_SHARED_PREFIX_CHARACTER_ONE"));
            EXPECT_EQ(archive.read("VOICE_SHARED_PREFIX_CHARACTER_ONE").str(), "RIFF MM8 voice one");
        } else {
            EXPECT_FALSE(archive.exists(longName));
            EXPECT_EQ(archive.read("LEGACY.WAV").str(), "RIFF legacy sample");
        }
    }
}

UNIT_TEST(MM8ResourceArchives, StoredAndCompressedSoundsUseTheActualLocalizedProviderWithoutLegacyLeakage) {
    MemoryFileSystem files("sounds");
    const std::string raw("RIFF\0\0\0\0WAVEraw", 15);
    const std::string packed("RIFF\1\0\0\0WAVEpacked", 18);
    files.write("sounds/audio.snd", makeSnd("raw.wav", "foreign legacy raw"));
    files.write("data/englishd.lod", makeLod(LOD_VERSION_MM8, {
        {"raw.wav", storedLanguageEntry("raw.wav", raw)},
        {"packed.wav", languageEntry("packed.wav", packed)}
    }));
    GameSoundArchive archive;
    archive.open(files, GameTitle::MM8);
    EXPECT_TRUE(archive.exists("RAW"));
    EXPECT_TRUE(archive.exists("packed.wav"));
    EXPECT_EQ(archive.read("RAW").str(), raw);
    EXPECT_EQ(archive.read("raw.wav").str(), raw);
    EXPECT_EQ(archive.read("PACKED.WAV").str(), packed);
    archive.open(files, GameTitle::MM7);
    EXPECT_EQ(archive.read("RAW.WAV").str(), "foreign legacy raw");
    EXPECT_FALSE(archive.exists("packed.wav"));
    archive.open(files, GameTitle::MM8);
    EXPECT_EQ(archive.read("raw").str(), raw);
    EXPECT_EQ(archive.read("packed").str(), packed);
}

UNIT_TEST(MM8ResourceArchives, TruncatedLocalizedSoundHeaderCannotReturnRawPayloadOrFallbackToLegacy) {
    MemoryFileSystem files("sounds");
    files.write("sounds/audio.snd", makeSnd("broken.wav", "legacy fallback must not be returned"));
    files.write("data/englishd.lod", makeLod(LOD_VERSION_MM8, {{"broken.wav", Blob::fromString("RIFFshort")}}));
    GameSoundArchive archive;
    archive.open(files, GameTitle::MM8);
    EXPECT_TRUE(archive.exists("broken"));
    EXPECT_THROW((void)archive.read("broken"), Exception);
    EXPECT_THROW((void)archive.read("missing"), Exception);
}

UNIT_TEST(MM8ResourceArchives, OwnedTablesAndSoundUseRuntimeProviders) {
    const char *path = std::getenv("OPENENROTH_MM8_PATH");
    if (!path)
        GTEST_SKIP() << "Set OPENENROTH_MM8_PATH to the MM8 data folder";
    NativeFileSystem native{Path(path)};
    LowercaseFileSystem files(&native);
    GameResourceArchive tables;
    tables.open(files, GameTitle::MM8, GameResourceRole::TABLES_AND_EVENTS);
    const Blob globalEvents = lod::decodeMaybeCompressed(tables.read("global.evt"));
    ASSERT_FALSE(globalEvents.empty());
    EXPECT_NO_THROW((void)EvtProgram::load(globalEvents, GameTitle::MM8));
    EXPECT_FALSE(lod::decodeMaybeCompressed(tables.read("roster.txt")).empty());
    std::vector<SoundInfo_MM8> descriptors;
    deserialize(lod::decodeMaybeCompressed(tables.read("dsounds.bin")), &descriptors);
    GameSoundArchive sounds;
    sounds.open(files, GameTitle::MM8);
    int wavCount = 0;
    for (const SoundInfo_MM8 &descriptor : descriptors) {
        const std::string name(descriptor.name.data(), std::find(descriptor.name.begin(), descriptor.name.end(), '\0'));
        if (descriptor.soundId == 0 && name == "null")
            continue;
        SCOPED_TRACE(name);
        ASSERT_TRUE(sounds.exists(name));
        const Blob decoded = sounds.read(name);
        ASSERT_GE(decoded.size(), 12);
        EXPECT_EQ(decoded.str().substr(0, 4), "RIFF");
        EXPECT_EQ(decoded.str().substr(8, 4), "WAVE");
        ++wavCount;
    }
    EXPECT_GT(wavCount, 0);
}

UNIT_TEST(MM8ResourceArchives, MapRowsRejectInvalidIndexesBeforeAccessOrUnusedRowSkipping) {
    for (int id : {-1, 0, 999}) {
        for (const std::string &fileName : {std::string(), std::string("map.odm")}) {
            const Blob table = Blob::fromString("header\r\nheader\r\nheader\r\n" + std::to_string(id) + "\tname\t" + fileName + "\r\n");
            MapTable maps;
            EXPECT_THROW_MESSAGE(maps.Initialize(table, GameTitle::MM8), "map id");
        }
    }
}

UNIT_TEST(MM8ResourceArchives, OwnedMapMetadataCoversEveryBaseMap) {
    const char *path = std::getenv("OPENENROTH_MM8_PATH");
    if (!path)
        GTEST_SKIP() << "Set OPENENROTH_MM8_PATH to the MM8 data folder";
    NativeFileSystem native{Path(path)};
    LowercaseFileSystem files(&native);
    GameResourceArchive tables;
    tables.open(files, GameTitle::MM8, GameResourceRole::TABLES_AND_EVENTS);
    MapTable maps;
    maps.Initialize(lod::decodeMaybeCompressed(tables.read("mapstats.txt")), GameTitle::MM8);
    std::set<std::string> declared;
    for (const MapData &map : maps.pInfos) {
        if (map.fileName.empty())
            continue;
        EXPECT_TRUE(declared.insert(map.fileName).second) << map.fileName;
        EXPECT_NE(maps.GetMapInfo(map.fileName), MAP_INVALID) << map.fileName;
    }
    LodReader games(files.read("data/games.lod"));
    std::set<std::string> actual;
    for (const std::string &name : games.ls())
        if (name.ends_with(".blv") || name.ends_with(".odm"))
            actual.insert(name);
    ASSERT_FALSE(actual.empty());
    EXPECT_EQ(declared, actual);
}

UNIT_TEST(MM8ResourceArchives, LocalizedImagesRefuseForeignTitle) {
    ResourceManager resources;
    EXPECT_THROW_MESSAGE((void)resources.localizedIcon("title.pcx"), "MM8 media archive");
    EXPECT_THROW_MESSAGE((void)resources.localizedIconSize("title.pcx"), "MM8 media archive");
}

UNIT_TEST(MM8ResourceArchives, OwnedLocalizedImagesUseTheExplicitMediaSource) {
    const char *path = std::getenv("OPENENROTH_MM8_PATH");
    if (!path)
        GTEST_SKIP() << "Set OPENENROTH_MM8_PATH to the MM8 data folder";
    NativeFileSystem native{Path(path)};
    LowercaseFileSystem files(&native);
    ScopedRollback<FileSystem *> dataFiles(&dfs, &files);
    ResourceManager resources;
    resources.open(1.0f, 1.0f, GameTitle::MM8);
    for (std::string_view name : {"makeme.pcx", "title.pcx"}) {
        SCOPED_TRACE(name);
        LocalizedIcon_LOD_Loader loader(&resources, name);
        const RgbaImage image = loader.loadRgba();
        ASSERT_TRUE(image);
        EXPECT_EQ(image.size(), loader.loadSize());
        EXPECT_EQ(image.width(), 640);
        EXPECT_EQ(image.height(), 480);
    }
    const MainMenuResources menu = mainMenuResources(GameTitle::MM8);
    ASSERT_TRUE(menu.localized);
    EXPECT_FALSE(mainMenuResources(GameTitle::MM6).localized);
    EXPECT_FALSE(mainMenuResources(GameTitle::MM7).localized);
    for (const MainMenuButtonResource &button : menu.buttons) {
        for (std::string_view name : {button.icon, button.pressedIcon}) {
            SCOPED_TRACE(name);
            const RgbaImage image = resources.localizedIcon(name);
            ASSERT_TRUE(image);
            EXPECT_EQ(image.size(), menu.buttonSize);
            EXPECT_EQ(resources.localizedIconSize(name), menu.buttonSize);
        }
    }
}

UNIT_TEST(MM8ResourceArchives, OwnedLanguageEntriesKeepTheirProviderAndFullName) {
    // Language entries are keyed by their directory names, including voices that share a legacy-length prefix.
    const char *path = std::getenv("OPENENROTH_MM8_PATH");
    if (!path)
        GTEST_SKIP() << "Set OPENENROTH_MM8_PATH to the MM8 data folder";
    NativeFileSystem native{Path(path)};
    LowercaseFileSystem files(&native);
    GameSoundArchive sounds;
    sounds.open(files, GameTitle::MM8);
    for (auto [role, provider] : {std::pair{GameResourceRole::TABLES_AND_EVENTS, "data/englisht.lod"},
                                 std::pair{GameResourceRole::LOCALIZED_MEDIA, "data/englishd.lod"}}) {
        LodReader original(files.read(provider));
        GameResourceArchive selected;
        selected.open(files, GameTitle::MM8, role);
        const std::vector<std::string> names = original.ls();
        ASSERT_FALSE(names.empty());
        for (const std::string &name : names) {
            SCOPED_TRACE(name);
            ASSERT_TRUE(selected.exists(name)) << provider;
            const Blob raw = original.read(name);
            const Blob entry = selected.read(name);
            ASSERT_GE(raw.size(), 96);
            ASSERT_GE(entry.size(), 48);
            EXPECT_TRUE(entry.str().substr(16) == raw.str().substr(64));
            if (role == GameResourceRole::LOCALIZED_MEDIA && name.ends_with(".wav")) {
                const Blob payload = lod::decodeMaybeCompressed(entry);
                const Blob sample = sounds.read(std::string_view(name).substr(0, name.size() - 4));
                EXPECT_TRUE(sample.str() == payload.str());
            }
        }
    }
}
