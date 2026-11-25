#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"
#include "Testing/Unit/MM6TestData.h"

#include "Engine/MM6/MM6Archive.h"
#include "Engine/MM6/MM6GameArchives.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM6IndoorSnapshot.h"
#include "Engine/Snapshots/MM6OutdoorDeltaSnapshot.h"
#include "Engine/Snapshots/MM6OutdoorSnapshot.h"

#include "Library/FileSystem/Memory/MemoryFileSystem.h"
#include "Library/Lod/LodReader.h"
#include "Library/Lod/LodWriter.h"

#include "Utility/Sha256.h"
#include "Utility/String/Ascii.h"
#include "Utility/Streams/BlobOutputStream.h"

static Blob testArchive(std::initializer_list<std::pair<std::string_view, std::string_view>> entries) {
    Blob result;
    BlobOutputStream stream(&result, "test.games.lod");
    LodWriter writer(&stream, {LOD_VERSION_MM6_GAME, "test", "maps"});
    for (const auto &[name, value] : entries)
        writer.write(name, Blob::fromString(std::string(value)));
    writer.close();
    stream.close();
    return result;
}

UNIT_TEST(MM6GameArchives, TitlePolicyOrderAndExistingEntries) {
    const Blob base = testArchive({{"a.blv", "a"}, {"z.odm", "z"}});
    MemoryFileSystem data("test-data");
    data.write("data/games.lod", base);
    data.write("data/10first.games.lod", testArchive({{"Z.ODM", "first"}, {"new.blv", "ignored"}}));
    data.write("data/20last.GAMES.LOD", testArchive({{"z.odm", "last"}}));
    data.write("data/other.icons.lod", Blob::fromString("not a Games archive"));
    data.write("data/folder.games.lod/child", Blob::fromString("not an archive file"));
    for (const auto &[title, enabled] : {std::pair(GameTitle::MM6, false), std::pair(GameTitle::MM7, true), std::pair(GameTitle::MM6, true)}) {
        LodReader games(Blob::share(base));
        mm6::applyGameArchives(&games, data, title, enabled);
        EXPECT_EQ(games.read("Z.ODM").str(), title == GameTitle::MM6 && enabled ? "last" : "z");
        EXPECT_EQ(games.read("a.blv").str(), "a");
        EXPECT_FALSE(games.exists("new.blv"));
        EXPECT_EQ(games.directoryEntryCount(), 2);
        EXPECT_EQ(games.entryNameAtDirectoryIndex(1), "a.blv");
        EXPECT_EQ(games.entryNameAtDirectoryIndex(2), "z.odm");
    }
    data.write("data/30invalid.games.lod", Blob::fromString("invalid"));
    LodReader games(Blob::share(base));
    EXPECT_NO_THROW(mm6::applyGameArchives(&games, data, GameTitle::MM7, true));
    EXPECT_NO_THROW(mm6::applyGameArchives(&games, data, GameTitle::MM6, false));
    EXPECT_THROW(mm6::applyGameArchives(&games, data, GameTitle::MM6, true), std::exception);
}

UNIT_TEST(MM6GameArchives, LocalReferenceMapsKeepOriginalDirectoryIndices) {
    auto data = MM6TestData::open();
    if (!data)
        GTEST_SKIP() << mm6TestDataMissing;
    const char *reference = std::getenv("ENROTH_MM6_PATCH_REFERENCE");
    if (!reference || !*reference)
        GTEST_SKIP() << "Set ENROTH_MM6_PATCH_REFERENCE to the local decoded patch reference";
    const std::filesystem::path directory = std::filesystem::path(reference) / "games";
    ASSERT_TRUE(std::filesystem::is_directory(directory));
    Blob archive;
    BlobOutputStream stream(&archive, "reference.games.lod");
    LodWriter writer(&stream, data->games().info());
    std::vector<std::pair<std::string, std::string>> expected;
    for (const auto &entry : std::filesystem::directory_iterator(directory)) {
        const std::string extension = ascii::toLower(entry.path().extension().string());
        if (!entry.is_regular_file() || (extension != ".blv" && extension != ".dlv" && extension != ".odm" && extension != ".ddm"))
            continue;
        std::ifstream file(entry.path(), std::ios::binary);
        ASSERT_TRUE(file);
        const std::string value{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
        const std::string name = entry.path().filename().string();
        ASSERT_TRUE(data->games().exists(name));
        expected.emplace_back(name, sha256(value));
        writer.write(name, Blob::fromString(value));
    }
    writer.close();
    stream.close();
    MemoryFileSystem files("owner-map-overrides");
    files.write("data/00 reference.games.lod", archive);
    LodReader games(data->read("data/games.lod"));
    mm6::applyGameArchives(&games, files, GameTitle::MM6, true);
    ASSERT_EQ(expected.size(), 26);
    for (const auto &[name, hash] : expected) {
        SCOPED_TRACE(name);
        EXPECT_EQ(sha256(games.read(name).str()), hash);
        const std::string lowerName = ascii::toLower(name);
        const std::string stem = lowerName.substr(0, lowerName.size() - 4);
        if (lowerName.ends_with(".blv") || lowerName.ends_with(".dlv")) {
            const std::string baseName = stem + ".blv";
            const MM6IndoorSnapshot base = deserializeMM6IndoorBase(decodeMM6IndoorBaseArchiveEntry(baseName, games.read(baseName)));
            EXPECT_NO_THROW(deserializeMM6IndoorDelta(decodeMM6ArchiveEntry(games.read(stem + ".dlv")), base));
        } else {
            ASSERT_TRUE(lowerName.ends_with(".odm") || lowerName.ends_with(".ddm"));
            OutdoorLocation_MM7 base;
            EXPECT_NO_THROW(deserializeMM6Outdoor(decodeMM6ArchiveEntry(games.read(stem + ".odm")), &base));
            EXPECT_NO_THROW(decodeMM6OutdoorDelta(decodeMM6ArchiveEntry(games.read(stem + ".ddm"))));
        }
    }
    ASSERT_EQ(games.directoryEntryCount(), data->games().directoryEntryCount());
    EXPECT_EQ(games.ls(), data->games().ls());
    for (size_t index = 1; index <= games.directoryEntryCount(); ++index)
        EXPECT_EQ(games.entryNameAtDirectoryIndex(index), data->games().entryNameAtDirectoryIndex(index));
}
