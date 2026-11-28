#include <array>
#include <string>

#include "Testing/Unit/UnitTest.h"

#include "Library/Compression/Compression.h"
#include "Library/LodFormats/LodFormats.h"
#include "Library/LodFormats/LodFormatSnapshots.h"

#include "Utility/Memory/MemSet.h"
#include "Utility/Exception.h"

static Blob makeLanguageEntry(std::string_view name, const LodImageHeader_MM6 &header, const Blob &payload) {
    std::array<char, 64> fullName = {};
    std::ranges::copy(name, fullName.begin());
    Blob headerTail = Blob::view(reinterpret_cast<const char *>(&header) + sizeof(header.name), sizeof(header) - sizeof(header.name));
    return Blob::concat(Blob::concat(Blob::view(fullName.data(), fullName.size()), headerTail), payload);
}

UNIT_TEST(LodFormats, LanguageEntryText) {
    // Text entries of MM8 language archives have a 64-byte name in their header and couldn't be decompressed.
    std::string text = "Table text\tthat is long enough to compress\r\n";
    Blob compressed = zlib::compress(Blob::view(text));

    LodImageHeader_MM6 header;
    memzero(&header);
    header.dataSize = compressed.size();
    header.decompressedSize = text.size();
    header.flags = 0x100;

    Blob entry = makeLanguageEntry("a_table_name_longer_than_sixteen.txt", header, compressed);
    EXPECT_FALSE(lod::detectCompressedPseudoImage(entry));

    Blob converted = lod::convertLanguageEntry(entry);
    EXPECT_TRUE(lod::detectCompressedPseudoImage(converted));
    EXPECT_EQ(lod::decodeMaybeCompressed(converted).str(), text);
}

UNIT_TEST(LodFormats, LanguageEntryImage) {
    // Interface images of MM8 language archives have a 64-byte name in their header and couldn't be decoded.
    std::array<uint8_t, 4> pixels = {0, 1, 2, 3};
    std::array<uint8_t, 0x300> palette = {};
    palette[3] = 255;

    LodImageHeader_MM6 header;
    memzero(&header);
    header.size = 4;
    header.dataSize = pixels.size();
    header.width = 2;
    header.height = 2;

    Blob payload = Blob::concat(Blob::view(pixels.data(), pixels.size()), Blob::view(palette.data(), palette.size()));
    Blob converted = lod::convertLanguageEntry(makeLanguageEntry("button", header, payload));

    LodImage image = lod::decodeImage(converted);
    EXPECT_EQ(image.image.width(), 2);
    EXPECT_EQ(image.image.height(), 2);
    EXPECT_EQ(image.image[1][1], 3);
    EXPECT_EQ(image.palette.colors[1], Color(255, 0, 0));
}

UNIT_TEST(LodFormats, LanguageEntryTooShort) {
    EXPECT_THROW((void) lod::convertLanguageEntry(Blob::fromString(std::string(95, '\0'))), Exception);
}

UNIT_TEST(LodFormats, PaletteWithItsOwnId) {
    // MM8's bitmaps.lod pal857 has its palette id in its header, and the renderer refused it at startup.
    LodImageHeader_MM6 header;
    memzero(&header);
    header.paletteId = 857;

    std::array<char, 0x300> colors = {};
    colors[0] = 10;
    colors[0x2FF] = 20;
    Blob entry = Blob::concat(Blob::view(&header, sizeof(header)), Blob::view(colors.data(), colors.size()));

    bool isPalette = false;
    EXPECT_TRUE(lod::detectImage(entry, &isPalette));
    EXPECT_TRUE(isPalette);
    Palette palette = lod::decodePalette(entry);
    EXPECT_EQ(palette.colors[0].r, 10);
    EXPECT_EQ(palette.colors[255].b, 20);
}
