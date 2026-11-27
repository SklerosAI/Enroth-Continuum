#include "PeImage.h"

#include <algorithm>
#include <string>
#include <string_view>
#include <utility>

#include "Utility/Exception.h"
#include "Utility/Unaligned.h"

template<class T>
static T readImage(const Blob &image, std::size_t offset) {
    if (offset > image.size() || image.size() - offset < sizeof(T))
        throw Exception("'{}' has a truncated PE header", image.displayPath());
    return readUnaligned<T>(static_cast<const std::byte *>(image.data()) + offset);
}

PeImage::PeImage(Blob image) : _image(std::move(image)) {
    if (readImage<std::uint16_t>(_image, 0) != 0x5A4D) // "MZ".
        throw Exception("'{}' has no DOS header", _image.displayPath());
    const std::uint32_t pe = readImage<std::uint32_t>(_image, 0x3C);
    if (readImage<std::uint32_t>(_image, pe) != 0x4550) // "PE\0\0".
        throw Exception("'{}' has no PE header", _image.displayPath());
    const int sectionCount = readImage<std::uint16_t>(_image, pe + 6);
    _timestamp = readImage<std::uint32_t>(_image, pe + 8);
    const std::size_t optionalHeader = pe + 24;
    if (readImage<std::uint16_t>(_image, optionalHeader) != 0x10B) // PE32.
        throw Exception("'{}' is not a 32-bit PE image", _image.displayPath());
    const std::uint32_t imageBase = readImage<std::uint32_t>(_image, optionalHeader + 28);
    _imageSize = readImage<std::uint32_t>(_image, optionalHeader + 56);
    const std::size_t sectionTable = optionalHeader + readImage<std::uint16_t>(_image, pe + 20);
    for (int i = 0; i < sectionCount; i++) {
        const std::size_t header = sectionTable + 40 * i;
        const std::uint32_t virtualSize = readImage<std::uint32_t>(_image, header + 8);
        const std::uint32_t rawSize = readImage<std::uint32_t>(_image, header + 16);
        Section section;
        section.address = imageBase + readImage<std::uint32_t>(_image, header + 12);
        section.size = virtualSize ? std::min(virtualSize, rawSize) : rawSize; // The rest of a section is zero-filled at load.
        section.fileOffset = readImage<std::uint32_t>(_image, header + 20);
        if (section.fileOffset > _image.size() || _image.size() - section.fileOffset < section.size)
            throw Exception("'{}' section {} lies outside the file", _image.displayPath(), i);
        _sections.push_back(section);
    }
}

std::uint8_t PeImage::u8(std::uint32_t address) const {
    return readUnaligned<std::uint8_t>(at(address, 1));
}

std::int8_t PeImage::i8(std::uint32_t address) const {
    return readUnaligned<std::int8_t>(at(address, 1));
}

std::int16_t PeImage::i16(std::uint32_t address) const {
    return readUnaligned<std::int16_t>(at(address, 2));
}

std::int32_t PeImage::i32(std::uint32_t address) const {
    return readUnaligned<std::int32_t>(at(address, 4));
}

std::uint32_t PeImage::u32(std::uint32_t address) const {
    return readUnaligned<std::uint32_t>(at(address, 4));
}

std::optional<std::string> PeImage::string(std::uint32_t address) const {
    const Section *section = sectionAt(address);
    if (!section)
        return std::nullopt;
    const char *begin = static_cast<const char *>(_image.data()) + section->fileOffset + (address - section->address);
    const std::string_view rest(begin, section->size - (address - section->address));
    const std::size_t length = rest.find('\0');
    if (length == std::string_view::npos)
        throw Exception("'{}' string at 0x{:X} is not terminated", _image.displayPath(), address);
    return std::string(rest.substr(0, length));
}

const PeImage::Section *PeImage::sectionAt(std::uint32_t address) const {
    for (const Section &section : _sections)
        if (address >= section.address && address - section.address < section.size)
            return &section;
    return nullptr;
}

const std::byte *PeImage::at(std::uint32_t address, std::size_t size) const {
    const Section *section = sectionAt(address);
    if (!section || section->size - (address - section->address) < size)
        throw Exception("'{}' has no data at 0x{:X}", _image.displayPath(), address);
    return static_cast<const std::byte *>(_image.data()) + section->fileOffset + (address - section->address);
}
