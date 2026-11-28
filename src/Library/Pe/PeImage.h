#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "Utility/Memory/Blob.h"

/**
 * A 32-bit Windows PE executable, read by virtual address the way the code inside it addresses its own data.
 */
class PeImage {
 public:
    /**
     * @param image                     Contents of the executable.
     * @throws Exception                When `image` is not a 32-bit PE image, or a section lies outside the file.
     */
    explicit PeImage(Blob image);

    /**
     * @return                          Link time from the PE file header, in seconds since 1970.
     */
    [[nodiscard]] std::uint32_t timestamp() const {
        return _timestamp;
    }

    /**
     * @return                          `SizeOfImage` from the PE optional header.
     */
    [[nodiscard]] std::uint32_t imageSize() const {
        return _imageSize;
    }

    [[nodiscard]] const std::string &displayPath() const {
        return _image.displayPath();
    }

    [[nodiscard]] std::uint8_t u8(std::uint32_t address) const;
    [[nodiscard]] std::int8_t i8(std::uint32_t address) const;
    [[nodiscard]] std::int16_t i16(std::uint32_t address) const;
    [[nodiscard]] std::int32_t i32(std::uint32_t address) const;
    [[nodiscard]] std::uint32_t u32(std::uint32_t address) const;

    /**
     * @param address                   Address of a zero-terminated string.
     * @return                          The string, or `std::nullopt` when the address is not backed by the file, as
     *                                  for buffers the program fills at runtime.
     */
    [[nodiscard]] std::optional<std::string> string(std::uint32_t address) const;

 private:
    struct Section {
        std::uint32_t address = 0;
        std::uint32_t size = 0;
        std::uint32_t fileOffset = 0;
    };

    [[nodiscard]] const Section *sectionAt(std::uint32_t address) const;
    [[nodiscard]] const std::byte *at(std::uint32_t address, std::size_t size) const;

 private:
    Blob _image;
    std::vector<Section> _sections;
    std::uint32_t _timestamp = 0;
    std::uint32_t _imageSize = 0;
};
