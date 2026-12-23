#include <array>
#include <set>
#include <string>
#include <string_view>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/UnitTest.h"

#include "Library/Lod/LodReader.h"
#include "Library/LodFormats/LodFont.h"
#include "Library/LodFormats/LodFormats.h"
#include "Utility/Memory/Blob.h"

static constexpr std::array<std::string_view, 12> loadedFonts = { // Every font GUIFont::LoadFont reads.
    "arrus.fnt", "autonote.fnt", "book.fnt", "book2.fnt", "cchar.fnt", "comic.fnt", "create.fnt", "endgame.fnt",
    "lucida.fnt", "quick.fnt", "smallnum.fnt", "spell.fnt",
};

UNIT_TEST(MM8LanguageResources, FontsInIconsMatchTheLanguageArchive) {
    // The fonts the engine reads from icons.lod are the same fonts MM8 ships in its language archive.
    const auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    LodReader icons;
    icons.open(data->read("data/icons.lod"));
    for (std::string_view font : loadedFonts) {
        SCOPED_TRACE(font);
        EXPECT_EQ(lod::decodeMaybeCompressed(icons.read(font)).str(), data->textData(font).str());
    }
}

UNIT_TEST(MM8LanguageResources, EveryCharacterOfTheTextTablesHasAGlyph) {
    // Text tables are single-byte Windows-1252, and every byte they use, curly quotes and dashes included, is a glyph
    // with a width in every font the engine draws with.
    const auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    std::set<unsigned char> used;
    for (std::string_view extension : {".txt", ".str"})
        for (const std::string &table : data->textNames(extension)) {
            const Blob text = data->textData(table);
            for (char c : text.str())
                if (c != '\t' && c != '\r' && c != '\n' && c != '\0')
                    used.insert(static_cast<unsigned char>(c));
        }
    ASSERT_TRUE(used.contains(0x92)); // The right single quote, so the tables were read as Windows-1252 bytes.
    LodReader icons;
    icons.open(data->read("data/icons.lod"));
    for (std::string_view name : loadedFonts) {
        SCOPED_TRACE(name);
        const LodFont font = lod::decodeFont(lod::decodeMaybeCompressed(icons.read(name)));
        for (unsigned char c : used) {
            EXPECT_TRUE(font.supports(static_cast<char>(c))) << static_cast<int>(c);
            EXPECT_GT(font.metrics(static_cast<char>(c)).width, 0) << static_cast<int>(c);
        }
    }
}
