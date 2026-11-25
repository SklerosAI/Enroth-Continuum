#include "MM6BeaconSection.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <span>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace mm6 {

static constexpr std::array<char, 4> BEAC = {'B', 'E', 'A', 'C'};
static constexpr std::size_t PREVIEW_BYTES = 92 * 68 * 4;

static void requireMM6(GameTitle title) {
    if (title != GameTitle::MM6)
        throw std::runtime_error("MM6 BEAC requires the MM6 title");
}

static void requireBeacon(const SavedBeacon &beacon) {
    const std::string_view name = beacon.map;
    if (beacon.character < 0 || beacon.character >= 4 || beacon.slot < 0 || beacon.slot >= 5 ||
        name.size() <= 4 || name.size() > 63 || !(name.ends_with(".odm") || name.ends_with(".blv")) ||
        !std::ranges::all_of(name, [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '_'; }) ||
        beacon.expires.ticks() <= 0 || !std::isfinite(beacon.position.x) || !std::isfinite(beacon.position.y) ||
        !std::isfinite(beacon.position.z) || std::abs(beacon.position.x) > 10000000 ||
        std::abs(beacon.position.y) > 10000000 || std::abs(beacon.position.z) > 10000000 || beacon.rgba.size() != PREVIEW_BYTES)
        throw std::runtime_error("malformed MM6 beacon");
}

static void writeNumber(std::vector<std::uint8_t> *bytes, std::uint64_t value, int size) {
    for (int i = 0; i < size; i++)
        bytes->push_back(static_cast<std::uint8_t>(value >> (8 * i)));
}

static std::uint64_t readNumber(std::span<const std::uint8_t> bytes, std::size_t *offset, int size) {
    if (bytes.size() - *offset < size)
        throw std::runtime_error("truncated MM6 BEAC section");
    std::uint64_t result = 0;
    for (int i = 0; i < size; i++)
        result |= std::uint64_t(bytes[(*offset)++]) << (8 * i);
    return result;
}

static SavedBeacons decodePayload(std::span<const std::uint8_t> bytes) {
    std::size_t offset = 0;
    if (readNumber(bytes, &offset, 1) != 1)
        throw std::runtime_error("unknown MM6 BEAC version");
    const int count = readNumber(bytes, &offset, 1);
    if (count < 1 || count > 20)
        throw std::runtime_error("invalid MM6 BEAC count");
    SavedBeacons result;
    for (int i = 0; i < count; i++) {
        SavedBeacon beacon;
        const int key = readNumber(bytes, &offset, 1);
        beacon.character = key / 5;
        beacon.slot = key % 5;
        const std::size_t nameSize = readNumber(bytes, &offset, 1);
        if (bytes.size() - offset < nameSize)
            throw std::runtime_error("truncated MM6 BEAC map");
        beacon.map.assign(bytes.begin() + offset, bytes.begin() + offset + nameSize);
        offset += nameSize;
        beacon.expires = Time::fromTicks(std::bit_cast<std::int64_t>(readNumber(bytes, &offset, 8)));
        beacon.position.x = std::bit_cast<float>(static_cast<std::uint32_t>(readNumber(bytes, &offset, 4)));
        beacon.position.y = std::bit_cast<float>(static_cast<std::uint32_t>(readNumber(bytes, &offset, 4)));
        beacon.position.z = std::bit_cast<float>(static_cast<std::uint32_t>(readNumber(bytes, &offset, 4)));
        beacon.yaw = static_cast<std::int16_t>(readNumber(bytes, &offset, 2));
        beacon.pitch = static_cast<std::int16_t>(readNumber(bytes, &offset, 2));
        beacon.unknown = readNumber(bytes, &offset, 2);
        if (bytes.size() - offset < PREVIEW_BYTES)
            throw std::runtime_error("truncated MM6 BEAC preview");
        beacon.rgba.assign(bytes.begin() + offset, bytes.begin() + offset + PREVIEW_BYTES);
        offset += PREVIEW_BYTES;
        requireBeacon(beacon);
        if (!result.empty() && result.back().character * 5 + result.back().slot >= key)
            throw std::runtime_error("MM6 BEAC entries are duplicated or out of order");
        result.push_back(std::move(beacon));
    }
    if (offset != bytes.size())
        throw std::runtime_error("MM6 BEAC has trailing bytes");
    return result;
}

std::optional<SaveSection> encodeBeaconSection(const SavedBeacons &beacons, GameTitle title) {
    requireMM6(title);
    if (beacons.empty())
        return std::nullopt;
    if (beacons.size() > 20)
        throw std::runtime_error("too many MM6 beacons");
    SaveSection section{BEAC, false, {1, static_cast<std::uint8_t>(beacons.size())}};
    for (const SavedBeacon &beacon : beacons) {
        requireBeacon(beacon);
        writeNumber(&section.payload, beacon.character * 5 + beacon.slot, 1);
        writeNumber(&section.payload, beacon.map.size(), 1);
        section.payload.insert(section.payload.end(), beacon.map.begin(), beacon.map.end());
        writeNumber(&section.payload, beacon.expires.ticks(), 8);
        writeNumber(&section.payload, std::bit_cast<std::uint32_t>(beacon.position.x), 4);
        writeNumber(&section.payload, std::bit_cast<std::uint32_t>(beacon.position.y), 4);
        writeNumber(&section.payload, std::bit_cast<std::uint32_t>(beacon.position.z), 4);
        writeNumber(&section.payload, static_cast<std::uint16_t>(beacon.yaw), 2);
        writeNumber(&section.payload, static_cast<std::uint16_t>(beacon.pitch), 2);
        writeNumber(&section.payload, beacon.unknown, 2);
        section.payload.insert(section.payload.end(), beacon.rgba.begin(), beacon.rgba.end());
    }
    if (decodePayload(section.payload) != beacons)
        throw std::runtime_error("MM6 BEAC does not round-trip");
    return section;
}

SavedBeacons decodeBeaconSection(const SaveContainer &container, GameTitle title) {
    requireMM6(title);
    const SaveSection *section = nullptr;
    for (const SaveSection &candidate : container.sections) {
        if (candidate.tag != BEAC)
            continue;
        if (section || candidate.required)
            throw std::runtime_error("duplicate or required MM6 BEAC section");
        section = &candidate;
    }
    return section ? decodePayload(section->payload) : SavedBeacons();
}

} // namespace mm6
