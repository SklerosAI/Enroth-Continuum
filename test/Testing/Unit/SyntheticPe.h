#pragma once

#include <cstdint>

#include "Utility/Memory/Blob.h"

/**
 * Builds a minimal 32-bit PE image with an image base of `0x400000` and a single section, for unit tests of readers
 * that address an executable's data by virtual address.
 *
 * @param timestamp                     Link time written to the PE file header.
 * @param imageSize                     `SizeOfImage` written to the optional header.
 * @param sectionAddress                Virtual address of the section, image base included.
 * @param sectionData                   Section bytes backed by the file.
 * @param virtualSize                   Virtual size of the section. Bytes past `sectionData` are not in the file.
 * @return                              The image.
 */
Blob makeSyntheticPe(std::uint32_t timestamp, std::uint32_t imageSize, std::uint32_t sectionAddress,
                     const Blob &sectionData, std::uint32_t virtualSize);
