#include "MM8PartyHeader.h"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>

#include "Engine/Party.h"
#include "Engine/Snapshots/MM8PartyRecord.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static constexpr std::array<int64_t MM8PartyHeader::*, 9> fields = {
    &MM8PartyHeader::height, &MM8PartyHeader::defaultHeight, &MM8PartyHeader::eyeLevel, &MM8PartyHeader::defaultEyeLevel,
    &MM8PartyHeader::radius, &MM8PartyHeader::yawGranularity, &MM8PartyHeader::walkSpeed,
    &MM8PartyHeader::yawRotationSpeed, &MM8PartyHeader::jumpStrength,
};
static constexpr std::array<int Party::*, 9> owners = {
    &Party::height, &Party::mm8DefaultHeight, &Party::eyeLevel, &Party::mm8DefaultEyeLevel,
    &Party::radius, &Party::_yawGranularity, &Party::walkSpeed, &Party::_yawRotationSpeed, &Party::jump_strength,
};

static uint32_t readWord(const MM8PartyRecord &record, size_t offset) {
    uint32_t word = 0;
    for (size_t byte = 0; byte < 4; ++byte)
        word |= std::to_integer<uint32_t>(record.bytes()[offset + byte]) << (8 * byte);
    return word;
}

static void writeWord(std::string *bytes, size_t offset, uint32_t word) {
    for (size_t byte = 0; byte < 4; ++byte)
        (*bytes)[offset + byte] = static_cast<char>(word >> (8 * byte));
}

static void requireWidths(const MM8PartyHeader &header) {
    if (header.opaqueFirst > UINT32_MAX || header.opaqueLast > UINT32_MAX)
        throw Exception("MM8 party header opaque word exceeds native width");
    for (auto field : fields)
        if (header.*field < INT32_MIN || header.*field > INT32_MAX)
            throw Exception("MM8 party header field exceeds signed32 native storage");
}

static void requireNativeParty(const Party &party) {
    if (party.pCharacters.gameTitle() != GameTitle::MM8 || party.pCharacters.rosterSize() != MM8PartyRecord::rosterSize)
        throw Exception("MM8 header projection requires the native fifty-record title owner");
}

MM8PartyHeader readMM8PartyHeader(const MM8PartyRecord &record) {
    MM8PartyHeader result;
    result.opaqueFirst = readWord(record, 0);
    result.opaqueLast = readWord(record, 40);
    for (size_t index = 0; index < fields.size(); ++index)
        result.*fields[index] = std::bit_cast<int32_t>(readWord(record, 4 + 4 * index));
    return result;
}

void replaceMM8PartyHeader(const MM8PartyHeader &header, MM8PartyRecord *record) {
    requireWidths(header);
    const auto source = record->bytes();
    std::string bytes(reinterpret_cast<const char *>(source.data()), source.size());
    writeWord(&bytes, 0, static_cast<uint32_t>(header.opaqueFirst));
    writeWord(&bytes, 40, static_cast<uint32_t>(header.opaqueLast));
    for (size_t index = 0; index < fields.size(); ++index)
        writeWord(&bytes, 4 + 4 * index, static_cast<uint32_t>(header.*fields[index]));
    MM8PartyRecord staged(Blob::fromString(std::move(bytes)));
    *record = std::move(staged);
}

void applyMM8PartyHeader(const MM8PartyRecord &record, Party *party) {
    requireNativeParty(*party);
    const auto header = readMM8PartyHeader(record);
    auto staged = std::make_unique<Party>(*party);
    for (size_t index = 0; index < fields.size(); ++index)
        staged.get()->*owners[index] = static_cast<int>(header.*fields[index]);
    *party = std::move(*staged);
}

void captureMM8PartyHeader(const Party &party, const MM8PartyRecord &original, MM8PartyRecord *record) {
    requireNativeParty(party);
    auto header = readMM8PartyHeader(original);
    for (size_t index = 0; index < fields.size(); ++index)
        header.*fields[index] = party.*owners[index];
    MM8PartyRecord staged = original;
    replaceMM8PartyHeader(header, &staged);
    *record = std::move(staged);
}
