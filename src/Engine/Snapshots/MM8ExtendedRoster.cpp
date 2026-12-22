#include "MM8ExtendedRoster.h"

#include <algorithm>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/ImageLoader.h"
#include "Engine/Objects/Character.h"
#include "Engine/Spells/SpellBuff.h"
#include "Engine/Snapshots/MM8CharacterBuffs.h"
#include "Engine/Snapshots/MM8CharacterResistances.h"
#include "Engine/Snapshots/MM8CharacterSnapshot.h"
#include "Engine/Snapshots/MM8CharacterUsage.h"
#include "Engine/Snapshots/MM8ForkState.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static constexpr size_t maximumBytes = 16 * 1024 * 1024;
static constexpr size_t previewBytes = 92 * 68 * 3;
static constexpr size_t headerBytes = 24;
static constexpr size_t rowHeaderBytes = 20;
static_assert(std::is_nothrow_move_assignable_v<Character>);
static_assert(std::is_nothrow_move_assignable_v<MM8ExtendedCharacter>);
static_assert(std::is_nothrow_move_assignable_v<MM8ExtendedRoster>);

static void requireTitle(GameTitle title) {
    if (title != GameTitle::MM8)
        throw Exception("MM8 extended roster requires the MM8 title");
}

static bool identityComponent(std::string_view text) {
    return !text.empty() && text.front() >= 'a' && text.front() <= 'z' &&
        std::ranges::all_of(text, [](char c) {
            return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-';
        });
}

static void requireIdentity(std::string_view id, bool custom) {
    const size_t separator = id.find(':');
    if (id.size() > 128 || separator == std::string_view::npos || separator != id.rfind(':') ||
        !identityComponent(id.substr(0, separator)) || !identityComponent(id.substr(separator + 1)) ||
        (custom && id.substr(0, separator) == "mm8"))
        throw Exception("MM8 extended roster contains a malformed or reserved identity");
}

static void requireBinding(const MM8ForkCharacterBinding &binding) {
    requireIdentity(binding.instanceId, true);
    requireIdentity(binding.definitionId, true);
    if (!binding.definitionVersion || binding.rosterIndex < 50 || binding.rosterIndex > UINT32_MAX)
        throw Exception("MM8 extra character has an invalid version or saved storage binding");
}

static void requirePreviews(const MM8ExtendedCharacter &character) {
    const auto beacons = readMM8CharacterBeacons(character.body);
    for (size_t slot = 0; slot < 5; ++slot) {
        const auto ticks = beacons.beacons[slot].expireTimeTicks;
        if (ticks < 0 || character.beaconRgb[slot].size() != (ticks > 0 ? previewBytes : 0))
            throw Exception("MM8 extra character needs exactly one inlineRGB preview per present beacon");
    }
}

MM8BuffMetadataRole mm8ExtendedBuffMetadataRole(PartyBuff buff) {
    switch (buff) {
    case PARTY_BUFF_DETECT_LIFE:
    case PARTY_BUFF_FEATHER_FALL:
    case PARTY_BUFF_WIZARD_EYE:
        return MM8BuffMetadataRole::POWER;
    case PARTY_BUFF_FLY:
    case PARTY_BUFF_IMMOLATION:
    case PARTY_BUFF_WATER_WALK:
        return MM8BuffMetadataRole::NONE;
    case PARTY_BUFF_RESIST_AIR:
    case PARTY_BUFF_RESIST_BODY:
    case PARTY_BUFF_DAY_OF_GODS:
    case PARTY_BUFF_RESIST_EARTH:
    case PARTY_BUFF_RESIST_FIRE:
    case PARTY_BUFF_HASTE:
    case PARTY_BUFF_HEROISM:
    case PARTY_BUFF_INVISIBILITY:
    case PARTY_BUFF_RESIST_MIND:
    case PARTY_BUFF_PROTECTION_FROM_MAGIC:
    case PARTY_BUFF_SHIELD:
    case PARTY_BUFF_STONE_SKIN:
    case PARTY_BUFF_TORCHLIGHT:
    case PARTY_BUFF_RESIST_WATER:
        return MM8BuffMetadataRole::OVERLAY;
    default:
        throw Exception("MM8 extra roster buff receipt has an unknown native slot");
    }
}

static bool hasCompositeOverlayAlternative(PartyBuff buff) {
    return buff == PARTY_BUFF_FEATHER_FALL || buff == PARTY_BUFF_WIZARD_EYE;
}

MM8BuffMetadataRole mm8ExtendedBuffMetadataRole(PartyBuff buff, const SpellBuff &value, bool overlayIdentityReceipt) {
    const auto ordinary = mm8ExtendedBuffMetadataRole(buff);
    if (hasCompositeOverlayAlternative(buff) && value.expireTime.isValid() && value.power == 0 &&
        (value.skillMastery == MASTERY_EXPERT || value.skillMastery == MASTERY_MASTER || value.skillMastery == MASTERY_GRANDMASTER) &&
        value.caster == -1 &&
        (value.overlayId != 0 || overlayIdentityReceipt))
        return MM8BuffMetadataRole::OVERLAY;
    return ordinary;
}

static size_t validateState(const MM8ExtendedRoster &state) {
    if (state.characters.size() > maximumBytes / (rowHeaderBytes + MM8CharacterRecord::byteSize) ||
        state.occupiedInstanceIds.empty() || state.occupiedInstanceIds.size() > 5)
        throw Exception("MM8 extended roster exceeds its character/occupied capacity");
    std::set<std::string_view> ids;
    // These are stable native INSTANCE keys, never definition insertion order or occupied slot numbers.
    std::vector<std::string> nativeIds;
    nativeIds.reserve(50);
    for (int index = 0; index < 50; ++index) {
        nativeIds.push_back("mm8:roster-" + std::to_string(index));
        ids.insert(nativeIds.back());
    }
    std::set<size_t> storage;
    size_t bytes = headerBytes;
    for (const auto &character : state.characters) {
        requireBinding(character.binding);
        if (character.binding.rosterIndex >= 50 + state.characters.size() ||
            !ids.insert(character.binding.instanceId).second || !storage.insert(character.binding.rosterIndex).second)
            throw Exception("MM8 extra roster contains duplicate identities or non-dense saved storage");
        requirePreviews(character);
        bytes += rowHeaderBytes + character.binding.instanceId.size() + character.binding.definitionId.size() + MM8CharacterRecord::byteSize;
        for (const auto &preview : character.beaconRgb)
            bytes += preview.size();
        if (bytes > maximumBytes)
            throw Exception("MM8 extended roster exceeds its bounded byte size");
    }
    const auto requireReference = [&](std::string_view id, bool optional) {
        if (optional && id.empty())
            return;
        requireIdentity(id, false);
        if (!ids.contains(id))
            throw Exception("MM8 extended roster references an absent retained instance");
    };
    std::set<std::string_view> occupied;
    for (const auto &id : state.occupiedInstanceIds) {
        requireReference(id, false);
        if (!occupied.insert(id).second)
            throw Exception("MM8 extended roster has duplicate occupied identities");
        bytes += 2 + id.size();
    }
    for (size_t slot = 0; slot < state.partyBuffs.size(); ++slot) {
        const auto &receipt = state.partyBuffs[slot];
        const auto role = mm8ExtendedBuffMetadataRole(static_cast<PartyBuff>(slot));
        if ((!receipt.powerInstanceId.empty() && role != MM8BuffMetadataRole::POWER) ||
            (!receipt.overlayInstanceId.empty() && role != MM8BuffMetadataRole::OVERLAY &&
             !hasCompositeOverlayAlternative(static_cast<PartyBuff>(slot))) ||
            (!receipt.powerInstanceId.empty() && !receipt.overlayInstanceId.empty()))
            throw Exception("MM8 party buff receipt assigns provenance to a non-identity payload");
        for (const auto *id : {&receipt.casterInstanceId, &receipt.powerInstanceId, &receipt.overlayInstanceId}) {
            requireReference(*id, true);
            bytes += 2 + id->size();
        }
    }
    if (bytes > maximumBytes)
        throw Exception("MM8 extended roster exceeds its bounded byte size");
    return bytes;
}

static void appendWord(std::string *bytes, uint32_t value, size_t width = 4) {
    for (size_t i = 0; i < width; ++i)
        bytes->push_back(static_cast<char>(value >> (8 * i)));
}

static uint32_t takeWord(std::string_view bytes, size_t *offset, size_t width = 4) {
    if (*offset > bytes.size() || width > bytes.size() - *offset)
        throw Exception("MM8 extended roster is truncated");
    uint32_t result = 0;
    for (size_t i = 0; i < width; ++i)
        result |= static_cast<uint32_t>(static_cast<unsigned char>(bytes[(*offset)++])) << (8 * i);
    return result;
}

static std::string_view takeBytes(std::string_view bytes, size_t *offset, size_t count) {
    if (*offset > bytes.size() || count > bytes.size() - *offset)
        throw Exception("MM8 extended roster is truncated");
    auto result = bytes.substr(*offset, count);
    *offset += count;
    return result;
}

static void appendIdentity(std::string *bytes, std::string_view id) {
    appendWord(bytes, static_cast<uint32_t>(id.size()), 2);
    bytes->append(id);
}

static std::string takeIdentity(std::string_view bytes, size_t *offset) {
    const size_t count = takeWord(bytes, offset, 2);
    if (count > 128)
        throw Exception("MM8 extended roster identity exceeds its bounded width");
    return std::string(takeBytes(bytes, offset, count));
}

void encodeMM8ExtendedRoster(const MM8ExtendedRoster &state, GameTitle title, Blob *dst) {
    requireTitle(title);
    const size_t size = validateState(state);
    std::string bytes = "EC8C";
    bytes.reserve(size);
    appendWord(&bytes, 1);
    appendWord(&bytes, 8);
    appendWord(&bytes, static_cast<uint32_t>(state.characters.size()));
    appendWord(&bytes, static_cast<uint32_t>(state.occupiedInstanceIds.size()));
    appendWord(&bytes, 20);
    for (const auto &character : state.characters) {
        appendWord(&bytes, static_cast<uint32_t>(character.binding.rosterIndex));
        appendWord(&bytes, character.binding.definitionVersion);
        appendWord(&bytes, character.firstHirePaid);
        appendWord(&bytes, static_cast<uint32_t>(character.binding.instanceId.size()), 2);
        appendWord(&bytes, static_cast<uint32_t>(character.binding.definitionId.size()), 2);
        uint32_t mask = 0;
        for (int slot = 0; slot < 5; ++slot)
            if (!character.beaconRgb[slot].empty())
                mask |= 1u << slot;
        appendWord(&bytes, mask);
        bytes += character.binding.instanceId;
        bytes += character.binding.definitionId;
        bytes.append(reinterpret_cast<const char *>(character.body.bytes().data()), MM8CharacterRecord::byteSize);
        for (const auto &preview : character.beaconRgb)
            if (!preview.empty())
                bytes.append(reinterpret_cast<const char *>(preview.data()), preview.size());
    }
    for (const auto &id : state.occupiedInstanceIds)
        appendIdentity(&bytes, id);
    for (const auto &receipt : state.partyBuffs) {
        appendIdentity(&bytes, receipt.casterInstanceId);
        appendIdentity(&bytes, receipt.powerInstanceId);
        appendIdentity(&bytes, receipt.overlayInstanceId);
    }
    *dst = Blob::fromString(std::move(bytes));
}

void decodeMM8ExtendedRoster(const Blob &source, GameTitle title, MM8ExtendedRoster *dst) {
    requireTitle(title);
    const auto bytes = source.str();
    if (bytes.size() < headerBytes || bytes.size() > maximumBytes || bytes.substr(0, 4) != "EC8C")
        throw Exception("Invalid MM8 extended roster envelope");
    size_t offset = 4;
    if (takeWord(bytes, &offset) != 1 || takeWord(bytes, &offset) != 8)
        throw Exception("Unsupported MM8 extended roster version or title");
    const size_t count = takeWord(bytes, &offset);
    const size_t occupied = takeWord(bytes, &offset);
    if (occupied < 1 || occupied > 5 || takeWord(bytes, &offset) != 20 ||
        count > (bytes.size() - offset) / (rowHeaderBytes + MM8CharacterRecord::byteSize))
        throw Exception("Invalid MM8 extended roster count");
    MM8ExtendedRoster state;
    state.characters.reserve(count);
    for (size_t i = 0; i < count; ++i) {
        MM8ExtendedCharacter character;
        character.binding.rosterIndex = takeWord(bytes, &offset);
        character.binding.definitionVersion = takeWord(bytes, &offset);
        const auto flags = takeWord(bytes, &offset);
        const size_t instanceLength = takeWord(bytes, &offset, 2);
        const size_t definitionLength = takeWord(bytes, &offset, 2);
        const auto mask = takeWord(bytes, &offset);
        if (flags > 1 || (mask & ~31u) || instanceLength > 128 || definitionLength > 128)
            throw Exception("Invalid MM8 extended character flags or identity lengths");
        character.firstHirePaid = false; // TEMP red: a reload forgets the first-hire receipt.
        character.binding.instanceId = takeBytes(bytes, &offset, instanceLength);
        character.binding.definitionId = takeBytes(bytes, &offset, definitionLength);
        const auto body = takeBytes(bytes, &offset, MM8CharacterRecord::byteSize);
        deserialize(Blob::view(body.data(), body.size()), &character.body);
        for (int slot = 0; slot < 5; ++slot) {
            if (!(mask & (1u << slot)))
                continue;
            const auto pixels = takeBytes(bytes, &offset, previewBytes);
            character.beaconRgb[slot].assign(pixels.begin(), pixels.end());
        }
        state.characters.push_back(std::move(character));
    }
    for (size_t i = 0; i < occupied; ++i)
        state.occupiedInstanceIds.push_back(takeIdentity(bytes, &offset));
    for (auto &receipt : state.partyBuffs) {
        receipt.casterInstanceId = takeIdentity(bytes, &offset);
        receipt.powerInstanceId = takeIdentity(bytes, &offset);
        receipt.overlayInstanceId = takeIdentity(bytes, &offset);
    }
    if (offset != bytes.size())
        throw Exception("MM8 extended roster has trailing bytes");
    validateState(state);
    *dst = std::move(state);
}

void validateMM8ExtendedRosterBindings(const MM8ExtendedRoster &state, std::span<const MM8ForkCharacterBinding> bindings) {
    validateState(state);
    if (bindings.size() != 50 + state.characters.size())
        throw Exception("MM8 extended roster needs complete retained instance bindings");
    const MM8ForkContext validated(GameTitle::MM8, bindings);
    std::map<std::string_view, const MM8ForkCharacterBinding *> byId;
    std::set<size_t> storage;
    for (const auto &binding : validated.bindings()) {
        if (binding.rosterIndex >= bindings.size())
            throw Exception("MM8 extended roster context contains an out-of-range storage binding");
        storage.insert(binding.rosterIndex);
        byId.emplace(binding.instanceId, &binding);
    }
    if (storage.size() != bindings.size())
        throw Exception("MM8 extended roster context has missing storage bindings");
    for (const auto &character : state.characters) {
        const auto match = byId.find(character.binding.instanceId);
        if (match == byId.end() || match->second->definitionId != character.binding.definitionId ||
            match->second->definitionVersion != character.binding.definitionVersion || match->second->rosterIndex != character.binding.rosterIndex)
            throw Exception("MM8 extra character definition/version/storage differs from its copied provider binding");
    }
}

static void requireCoveredState(const Character &character) {
    // Match the native-core legacy-state fence. Additional bodies have their own stable instance/paid receipt,
    // never a native400+roster recruitment bit, and use the same MM8 class/item/vital and live Fire Spike rules.
    if (character._some_attack_bonus || character._melee_dmg_bonus || character._ranged_atk_bonus || character._ranged_dmg_bonus ||
        character.uFullHealthBonus || character._health_related || character.uFullManaBonus || character._mana_related ||
        character.sResPhysicalBase || character.sResPhysicalBonus || character.uNumFireSpikeCasts || character.mm8RosterReceiptBit)
        throw Exception("MM8 extra character has unowned legacy state or a reserved native recruitment receipt");
}

class ExtendedBeaconLoader : public ImageLoader {
 public:
    ExtendedBeaconLoader(std::string name, const std::vector<uint8_t> &rgb) : ImageLoader(nullptr, name), _rgb(rgb) {}
    virtual Sizei loadSize() override { return {92, 68}; }
    virtual RgbaImage loadRgba() override {
        auto image = RgbaImage::uninitialized(92, 68);
        for (size_t i = 0; i < image.pixels().size(); ++i)
            image.pixels()[i] = Color(_rgb[3 * i], _rgb[3 * i + 1], _rgb[3 * i + 2], 255);
        return image;
    }
 private:
    std::vector<uint8_t> _rgb;
};

static MM8BeaconPreviews previewsFor(const MM8ExtendedCharacter &character) {
    requirePreviews(character);
    MM8BeaconPreviews result;
    result.policy = MM8BeaconPreviewPolicy::REQUIRE_LIVE;
    result.characterIdentity = character.binding.instanceId;
    for (int slot = 0; slot < 5; ++slot)
        if (!character.beaconRgb[slot].empty())
            result.images[slot] = GraphicsImage::Create(std::make_unique<ExtendedBeaconLoader>(
                character.binding.instanceId + ":beacon-" + std::to_string(slot), character.beaconRgb[slot]));
    return result;
}

void applyMM8ExtendedCharacter(const MM8ExtendedCharacter &src, const MM8ExtendedCharacterContext &context, Character *dst) {
    requireBinding(src.binding);
    if (src.body.rosterReceiptBit())
        throw Exception("MM8 extra character cannot use a native recruitment quest-bit receipt");
    const auto previews = previewsFor(src);
    auto staged = std::make_unique<Character>(*dst);
    requireCoveredState(*staged);
    applyMM8CharacterProgression(src.body, staged.get());
    applyMM8CharacterFlags(src.body, staged.get());
    applyMM8CharacterAttributes(src.body, staged.get());
    applyMM8CharacterConditions(src.body, staged.get());
    applyMM8CharacterAppearance(src.body, context.portraits, staged.get());
    applyMM8CharacterRecovery(src.body, staged.get());
    applyMM8CharacterResistances(src.body, staged.get());
    applyMM8CharacterBuffs(readMM8CharacterBuffs(src.body), staged.get());
    applyMM8CharacterUsage(readMM8CharacterUsage(src.body), staged.get());
    applyMM8Inventory(src.body, context.inventory, &staged->inventory);
    applyMM8CharacterPresentation(readMM8CharacterPresentation(src.body), context.presentation, staged.get());
    applyMM8CharacterBeacons(src.body, context.beacons, previews, staged.get());
    *dst = std::move(*staged);
}

void captureMM8ExtendedCharacter(const Character &src, const MM8ExtendedCharacter &original,
                                 const MM8ExtendedCharacterContext &context, MM8ExtendedCharacter *dst) {
    requireBinding(original.binding);
    if (src.mm8ClassForm || src.mm8Appearance || src.mm8PreviousAppearance)
        throw Exception("MM8 extended character capture requires a complete class-form owner before preserving registered identity");
    requireCoveredState(src);
    MM8ExtendedCharacter staged = original;
    auto &record = staged.body;
    captureMM8CharacterProgression(src, record, &record);
    captureMM8CharacterFlags(src, record, &record);
    captureMM8CharacterAttributes(src, record, &record);
    captureMM8CharacterConditions(src, record, &record);
    captureMM8CharacterAppearance(src, record, context.portraits, &record);
    captureMM8CharacterRecovery(src, record, &record);
    captureMM8CharacterResistances(src, record, &record);
    replaceMM8CharacterBuffs(captureMM8CharacterBuffs(src), &record);
    replaceMM8CharacterUsage(captureMM8CharacterUsage(src), &record);
    captureMM8Inventory(src.inventory, record, context.inventory, &record);
    replaceMM8CharacterPresentation(captureMM8CharacterPresentation(src, context.presentation), &record);
    MM8BeaconPreviews previews;
    previews.policy = MM8BeaconPreviewPolicy::REQUIRE_LIVE;
    previews.characterIdentity = original.binding.instanceId;
    for (int slot = 0; slot < 5; ++slot) {
        auto &pixels = staged.beaconRgb[slot];
        pixels.clear();
        const auto &beacon = src.vBeacons[slot];
        if (!beacon)
            continue;
        if (!beacon->image || beacon->image->size() != Sizei(92, 68) || beacon->image->rgba().size() != Sizei(92, 68))
            throw Exception("MM8 extra character needs decoded92x68 current beacon preview pixels");
        previews.images[slot] = beacon->image;
        pixels.reserve(previewBytes);
        for (const auto color : beacon->image->rgba().pixels()) {
            pixels.push_back(color.r);
            pixels.push_back(color.g);
            pixels.push_back(color.b);
        }
    }
    captureMM8CharacterBeacons(src, record, context.beacons, previews, &record);
    requirePreviews(staged);
    *dst = std::move(staged);
}
