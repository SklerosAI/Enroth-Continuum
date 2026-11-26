#include <cstdint>
#include <stdexcept>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/MM6/MM6SaveThumbnailSection.h"

namespace {

mm6::SaveContainer sampleThumbnailContainer(std::uint16_t version) {
    return {{{{'T', 'E', 'S', 'T'}, false, {1, 4, 9}}}, version};
}

std::vector<std::uint8_t> thumbnailPixels(std::uint8_t seed) {
    std::vector<std::uint8_t> result(mm6::SAVE_THUMBNAIL_BYTES);
    for (std::size_t i = 0; i < result.size(); ++i)
        result[i] = (seed + i) % 251;
    return result;
}

} // namespace

UNIT_TEST(MM6SaveThumbnail, RoundTripsPixelsAndPreservesExistingSections) {
    const auto pixels = thumbnailPixels(7);
    for (std::uint16_t version : {5, 7}) {
        const auto source = sampleThumbnailContainer(version);
        const auto bytes = mm6::encodeSaveContainer(source);
        const auto decorated = mm6::withSaveThumbnail(bytes, pixels, GameTitle::MM6);
        auto decoded = mm6::decodeSaveContainer(decorated);
        EXPECT_EQ(decoded.version, version);
        ASSERT_EQ(decoded.sections.size(), 2);
        EXPECT_EQ(decoded.sections.front(), source.sections.front());
        EXPECT_FALSE(decoded.sections.back().required);
        EXPECT_EQ(mm6::decodeSaveThumbnailSection(decoded, GameTitle::MM6), pixels);
        mm6::removeSaveThumbnailSection(&decoded, GameTitle::MM6);
        EXPECT_EQ(decoded, source);
    }
}

UNIT_TEST(MM6SaveThumbnail, OlderSavesAndEmptyCaptureRemainUnchanged) {
    const auto source = sampleThumbnailContainer(5);
    const auto bytes = mm6::encodeSaveContainer(source);
    EXPECT_EQ(mm6::withSaveThumbnail(bytes, {}, GameTitle::MM6), bytes);
    EXPECT_TRUE(mm6::decodeSaveThumbnailSection(source, GameTitle::MM6).empty());
    EXPECT_FALSE(mm6::encodeSaveThumbnailSection({}, GameTitle::MM6));
}

UNIT_TEST(MM6SaveThumbnail, ReplacementKeepsOneFinalPreview) {
    const auto source = mm6::encodeSaveContainer(sampleThumbnailContainer(7));
    const auto first = mm6::withSaveThumbnail(source, thumbnailPixels(1), GameTitle::MM6);
    const auto second = mm6::withSaveThumbnail(first, thumbnailPixels(2), GameTitle::MM6);
    const auto decoded = mm6::decodeSaveContainer(second);
    EXPECT_EQ(decoded.sections.size(), 2);
    EXPECT_EQ(mm6::decodeSaveThumbnailSection(decoded, GameTitle::MM6), thumbnailPixels(2));
    EXPECT_NE(first, second);
}

UNIT_TEST(MM6SaveThumbnail, RejectsForeignTitleAndWrongByteCounts) {
    const auto pixels = thumbnailPixels(1);
    EXPECT_THROW((void) mm6::encodeSaveThumbnailSection(pixels, GameTitle::MM7), std::runtime_error);
    EXPECT_THROW((void) mm6::encodeSaveThumbnailSection(std::vector<std::uint8_t>(1), GameTitle::MM6), std::runtime_error);
    EXPECT_THROW((void) mm6::encodeSaveThumbnailSection(std::vector<std::uint8_t>(mm6::SAVE_THUMBNAIL_BYTES + 1), GameTitle::MM6), std::runtime_error);
    EXPECT_THROW((void) mm6::withSaveThumbnail(mm6::encodeSaveContainer(sampleThumbnailContainer(3)), pixels, GameTitle::MM6), std::runtime_error);
}

UNIT_TEST(MM6SaveThumbnail, RejectsRequiredDuplicateAndMisorderedPreview) {
    auto source = sampleThumbnailContainer(7);
    const auto preview = *mm6::encodeSaveThumbnailSection(thumbnailPixels(1), GameTitle::MM6);
    source.sections.push_back(preview);
    source.sections.back().required = true;
    EXPECT_THROW((void) mm6::decodeSaveThumbnailSection(source, GameTitle::MM6), std::runtime_error);
    source.sections.back().required = false;
    source.sections.push_back(preview);
    EXPECT_THROW((void) mm6::decodeSaveThumbnailSection(source, GameTitle::MM6), std::runtime_error);
    source.sections.pop_back();
    source.sections.push_back(source.sections.front());
    EXPECT_THROW((void) mm6::decodeSaveThumbnailSection(source, GameTitle::MM6), std::runtime_error);
}

UNIT_TEST(MM6SaveThumbnail, RejectsTruncatedPayloadAndCorruptContainer) {
    auto source = sampleThumbnailContainer(7);
    source.sections.push_back(*mm6::encodeSaveThumbnailSection(thumbnailPixels(1), GameTitle::MM6));
    auto bytes = mm6::encodeSaveContainer(source);
    bytes.back() ^= 1;
    EXPECT_THROW((void) mm6::decodeSaveContainer(bytes), std::runtime_error);
    source.sections.back().payload.pop_back();
    EXPECT_THROW((void) mm6::decodeSaveThumbnailSection(source, GameTitle::MM6), std::runtime_error);
}
