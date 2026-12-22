#include "MM8FortuneState.h"

#include <algorithm>
#include <bit>
#include <ranges>
#include <set>
#include <string>
#include <string_view>
#include <utility>

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

namespace mm8 {
namespace {
constexpr size_t byteLimit = 4 * 1024 * 1024;
constexpr uint32_t rowLimit = 8192;

void require(bool value) {
    if (!value)
        throw Exception("Invalid or unsupported MM8 Fortune's Turn receipt");
}

struct Writer {
    std::string bytes = "EC8T";
    void word(uint32_t value) {
        require(bytes.size() <= byteLimit - 4);
        for (int i = 0; i < 4; ++i)
            bytes.push_back(static_cast<char>(value >> (i * 8)));
    }
    void text(std::string_view value) {
        require(value.size() <= 128);
        for (unsigned char c : value)
            require(c >= 33 && c <= 126);
        word(static_cast<uint32_t>(value.size()));
        require(value.size() <= byteLimit - bytes.size());
        bytes += value;
    }
    void item(const MM8ItemRecord &record) {
        Blob native;
        serialize(record, &native);
        require(native.size() <= byteLimit - bytes.size());
        bytes += native.str();
    }
};

struct Reader {
    std::string_view bytes;
    size_t offset = 4;
    uint32_t word() {
        require(offset <= bytes.size() && bytes.size() - offset >= 4);
        uint32_t value = 0;
        for (int i = 0; i < 4; ++i)
            value |= static_cast<uint32_t>(static_cast<unsigned char>(bytes[offset++])) << (i * 8);
        return value;
    }
    std::string text(bool empty = false) {
        const auto size = word();
        require(size <= 128 && (empty || size) && size <= bytes.size() - offset);
        std::string value(bytes.substr(offset, size));
        offset += size;
        for (unsigned char c : value)
            require(c >= 33 && c <= 126);
        return value;
    }
    MM8ItemRecord item() {
        require(MM8ItemRecord::byteSize <= bytes.size() - offset);
        MM8ItemRecord value;
        deserialize(Blob::view(bytes.substr(offset, MM8ItemRecord::byteSize)), &value);
        offset += MM8ItemRecord::byteSize;
        return value;
    }
    uint32_t count(uint32_t limit) {
        const auto value = word();
        require(value <= limit && value <= (bytes.size() - offset) / 4);
        return value;
    }
};

void validate(const FortuneState &state) {
    require(state.chests.size() <= rowLimit && state.offers.size() <= rowLimit);
    for (const auto &[key, chest] : state.chests) {
        require(!key.empty() && !chest.mapName.empty() && chest.chest < 65536 &&
                chest.fixedSlots.size() <= 140 && !chest.markers.empty() && chest.markers.size() <= 140);
        require(key == chest.mapName + ":chest:" + std::to_string(chest.chest));
        std::set<uint32_t> slots;
        for (auto slot : chest.fixedSlots)
            require(slot < 140 && slots.insert(slot).second);
        for (const auto &marker : chest.markers) {
            const int32_t id = std::bit_cast<int32_t>(marker.original.rawDword(MM8ItemDword::NUMBER));
            require(marker.slot < 140 && slots.insert(marker.slot).second && id >= -7 && id <= -1);
        }
    }
    for (const auto &[key, offer] : state.offers) {
        const int32_t id = std::bit_cast<int32_t>(offer.currentOffer.rawDword(MM8ItemDword::NUMBER));
        require(!key.empty() && !offer.mapName.empty() && static_cast<uint32_t>(offer.kind) <= 3 &&
                offer.treasureLevel >= 0 && offer.treasureLevel <= 7 && offer.itemType >= 0 && offer.itemType <= 65535 &&
                id >= 0 && id <= 802 && offer.bookshelfChoices.size() <= 140);
        for (int32_t choice : offer.bookshelfChoices)
            require(choice >= 0 && choice <= 802);
    }
}
} // namespace

Blob encodeFortuneState(const FortuneState &state) {
    validate(state);
    const uint32_t version = std::ranges::any_of(state.chests | std::views::values, &FortuneChest::identifiesLoot) ? 2 : 1;
    Writer out;
    out.word(version);
    out.word(8);
    out.word(static_cast<uint32_t>(state.chests.size()));
    for (const auto &[key, chest] : state.chests) {
        out.text(key);
        out.text(chest.mapName);
        out.word(chest.chest);
        if (version == 2)
            out.word(uint32_t(chest.identifiesLoot));
        out.word(static_cast<uint32_t>(chest.fixedSlots.size()));
        for (auto slot : chest.fixedSlots)
            out.word(slot);
        out.word(static_cast<uint32_t>(chest.markers.size()));
        for (const auto &marker : chest.markers) {
            out.word(marker.slot);
            out.item(marker.original);
        }
    }
    out.word(static_cast<uint32_t>(state.offers.size()));
    for (const auto &[key, offer] : state.offers) {
        out.text(key);
        out.word(static_cast<uint32_t>(offer.kind));
        out.text(offer.mapName);
        for (auto value : {offer.objectPid, offer.event, offer.instruction, offer.transaction, uint32_t(offer.consumed)})
            out.word(value);
        out.item(offer.currentOffer);
        out.word(offer.gold);
        out.word(static_cast<uint32_t>(offer.treasureLevel));
        out.word(static_cast<uint32_t>(offer.itemType));
        out.word(static_cast<uint32_t>(offer.bookshelfChoices.size()));
        for (auto choice : offer.bookshelfChoices)
            out.word(static_cast<uint32_t>(choice));
        out.text(offer.recipientInstance);
    }
    return Blob::fromString(std::move(out.bytes));
}

void decodeFortuneState(const Blob &bytes, FortuneState *state) {
    require(bytes.size() >= 20 && bytes.size() <= byteLimit && bytes.str().substr(0, 4) == "EC8T");
    Reader in{bytes.str()};
    const auto version = in.word();
    require((version == 1 || version == 2) && in.word() == 8);
    FortuneState result;
    const auto chests = in.count(rowLimit);
    for (uint32_t i = 0; i < chests; ++i) {
        auto key = in.text();
        FortuneChest chest;
        chest.mapName = in.text();
        chest.chest = in.word();
        if (version == 2) {
            const auto identifiesLoot = in.word();
            require(identifiesLoot <= 1);
            chest.identifiesLoot = identifiesLoot;
        }
        const auto fixed = in.count(140);
        for (uint32_t j = 0; j < fixed; ++j)
            chest.fixedSlots.push_back(in.word());
        const auto markers = in.count(140);
        for (uint32_t j = 0; j < markers; ++j) {
            const auto slot = in.word();
            chest.markers.push_back({slot, in.item()});
        }
        require(result.chests.emplace(std::move(key), std::move(chest)).second);
    }
    const auto offers = in.count(rowLimit);
    for (uint32_t i = 0; i < offers; ++i) {
        auto key = in.text();
        FortuneOffer offer;
        offer.kind = static_cast<FortuneSource>(in.word());
        offer.mapName = in.text();
        offer.objectPid = in.word();
        offer.event = in.word();
        offer.instruction = in.word();
        offer.transaction = in.word();
        const auto consumed = in.word();
        require(consumed <= 1);
        offer.consumed = consumed;
        offer.currentOffer = in.item();
        offer.gold = in.word();
        offer.treasureLevel = std::bit_cast<int32_t>(in.word());
        offer.itemType = std::bit_cast<int32_t>(in.word());
        const auto choices = in.count(140);
        for (uint32_t j = 0; j < choices; ++j)
            offer.bookshelfChoices.push_back(std::bit_cast<int32_t>(in.word()));
        offer.recipientInstance = in.text(true);
        require(result.offers.emplace(std::move(key), std::move(offer)).second);
    }
    require(in.offset == bytes.size());
    require(version == 1 || std::ranges::any_of(result.chests | std::views::values, &FortuneChest::identifiesLoot));
    validate(result);
    *state = std::move(result);
}
} // namespace mm8
