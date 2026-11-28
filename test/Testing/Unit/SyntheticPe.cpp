#include "SyntheticPe.h"

#include <cstring>
#include <string>
#include <utility>

template<class T>
static void put(std::string *image, std::size_t offset, T value) {
    std::memcpy(image->data() + offset, &value, sizeof(T));
}

Blob makeSyntheticPe(std::uint32_t timestamp, std::uint32_t imageSize, std::uint32_t sectionAddress,
                     const Blob &sectionData, std::uint32_t virtualSize) {
    constexpr std::uint32_t imageBase = 0x400000;
    constexpr std::size_t pe = 0x40;
    constexpr std::size_t optionalHeader = pe + 24;
    constexpr std::size_t optionalHeaderSize = 0xE0;
    constexpr std::size_t sectionTable = optionalHeader + optionalHeaderSize;
    constexpr std::size_t dataOffset = 0x200;

    std::string image(dataOffset, '\0');
    put<std::uint16_t>(&image, 0, 0x5A4D); // "MZ".
    put<std::uint32_t>(&image, 0x3C, pe);
    put<std::uint32_t>(&image, pe, 0x4550); // "PE\0\0".
    put<std::uint16_t>(&image, pe + 4, 0x14C); // i386.
    put<std::uint16_t>(&image, pe + 6, 1);
    put<std::uint32_t>(&image, pe + 8, timestamp);
    put<std::uint16_t>(&image, pe + 20, optionalHeaderSize);
    put<std::uint16_t>(&image, optionalHeader, 0x10B); // PE32.
    put<std::uint32_t>(&image, optionalHeader + 28, imageBase);
    put<std::uint32_t>(&image, optionalHeader + 56, imageSize);
    std::memcpy(image.data() + sectionTable, ".data", 5);
    put<std::uint32_t>(&image, sectionTable + 8, virtualSize);
    put<std::uint32_t>(&image, sectionTable + 12, sectionAddress - imageBase);
    put<std::uint32_t>(&image, sectionTable + 16, sectionData.size());
    put<std::uint32_t>(&image, sectionTable + 20, dataOffset);
    image.append(sectionData.str());
    return Blob::fromString(std::move(image));
}
