#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8Spells.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8InventorySnapshot.h"
#include "Engine/Snapshots/MM8MapDecode.h"
#include "Engine/Snapshots/MM8MapEntityReferences.h"

#include "Library/Binary/BlobSerialization.h"

#include "Utility/Exception.h"
#include "Utility/ScopedRollback.h"
#include "Utility/Unaligned.h"

static SpriteObject_MM8 nativeSprite(int32_t spell, bool patterned = true) {
    SpriteObject_MM7 fields{};
    if (patterned) {
        std::array<std::byte, sizeof(SpriteObject_MM7)> bytes;
        bytes.fill(std::byte(0xA7));
        fields = std::bit_cast<SpriteObject_MM7>(bytes);
    }
    fields.uSpellID = spell;
    SpriteObject_MM8 result;
    std::memcpy(result.bytes.data(), &fields, sizeof(fields));
    return result;
}

static int32_t nativeSpell(const SpriteObject_MM8 &wire) {
    return readUnaligned<SpriteObject_MM7>(wire.bytes.data()).uSpellID;
}

UNIT_TEST(MM8SpriteSpellWire, BookAndPseudoSpellsTranslateExactlyOnceAndKeepEveryOtherWireByte) {
    constexpr std::array<std::pair<int32_t, SpellId>, 15> cases = {{
        {0, SPELL_NONE}, {56, SPELL_MIND_TELEPATHY}, {57, SPELL_MIND_REMOVE_FEAR}, {59, SPELL_MIND_MIND_BLAST},
        {82, SPELL_LIGHT_SUMMON_WISP}, {96, SPELL_DARK_DARK_GRASP}, {100, SPELL_DARK_ELF_GLAMOUR},
        {103, SPELL_DARK_ELF_DARKFIRE_BOLT}, {111, SPELL_VAMPIRE_LIFEDRAIN}, {125, SPELL_DRAGON_WING_BUFFET},
        {133, SPELL_BOW_ARROW}, {134, SPELL_101}, {135, SPELL_BLASTER_PROJECTILE}, {136, SPELL_MM8_CANNONBALL}, {137, SPELL_DRAGON_RANGED_ATTACK},
    }};
    for (const auto &[native, semantic] : cases) {
        const auto original = nativeSprite(native);
        SpriteObject_MM7 carrier{};
        std::optional<int32_t> opaque = 987;
        reconstruct(original, &carrier, &opaque);
        EXPECT_EQ(carrier.uSpellID, std::to_underlying(semantic));
        EXPECT_FALSE(opaque);
        auto expected = readUnaligned<SpriteObject_MM7>(original.bytes.data());
        expected.uSpellID = std::to_underlying(semantic);
        EXPECT_EQ(std::memcmp(&carrier, &expected, sizeof(carrier)), 0);
        SpriteObject_MM8 written;
        snapshot(carrier, opaque, &written);
        EXPECT_EQ(written.bytes, original.bytes);
    }
}

UNIT_TEST(MM8SpriteSpellWire, AllByteIdsAndSignedDormantMetadataRoundTripWithoutNumericCollisions) {
    std::vector<int32_t> values;
    for (int32_t id = 0; id <= 255; id++)
        values.push_back(id);
    values.insert(values.end(), {-1, -108, std::numeric_limits<int32_t>::min(), std::numeric_limits<int32_t>::max()});
    for (int32_t id : values) {
        SCOPED_TRACE(id);
        const auto original = nativeSprite(id);
        SpriteObject_MM7 carrier{};
        std::optional<int32_t> opaque;
        reconstruct(original, &carrier, &opaque);
        const bool pseudo = id == 133 || id == 134 || id == 135 || id == 136 || id == 137;
        const bool book = id >= 1 && id <= 132 && mm8::engineSpell(id).has_value();
        if (id == 0 || pseudo || book) {
            EXPECT_FALSE(opaque);
        } else {
            EXPECT_EQ(carrier.uSpellID, MM8_OPAQUE_SPRITE_SPELL_ID);
            EXPECT_EQ(opaque, id);
        }
        SpriteObject_MM8 written;
        snapshot(carrier, opaque, &written);
        EXPECT_EQ(written.bytes, original.bytes);
    }
    SpriteObject_MM7 semantic{};
    semantic.uSpellID = std::to_underlying(SPELL_DARK_ELF_DARKFIRE_BOLT); // Engine108 is native103, not dormant native108.
    SpriteObject_MM8 wire;
    snapshot(semantic, {}, &wire);
    EXPECT_EQ(nativeSpell(wire), 103);
}

UNIT_TEST(MM8SpriteSpellWire, MissingOrConflictingProvenanceAndUnsupportedSemanticEditsRefuseAtomically) {
    SpriteObject_MM7 carrier{};
    std::optional<int32_t> opaque;
    reconstruct(nativeSprite(108), &carrier, &opaque);
    SpriteObject_MM8 destination = nativeSprite(59);
    const auto before = destination;
    EXPECT_THROW(snapshot(carrier, {}, &destination), Exception);
    EXPECT_EQ(destination.bytes, before.bytes);
    EXPECT_THROW(snapshot(carrier, std::optional<int32_t>(59), &destination), Exception);
    EXPECT_EQ(destination.bytes, before.bytes);
    carrier.uSpellID = std::to_underlying(SPELL_DARK_ELF_DARKFIRE_BOLT);
    EXPECT_THROW(snapshot(carrier, opaque, &destination), Exception);
    EXPECT_EQ(destination.bytes, before.bytes);
    for (int32_t unsupported : {82, 96, 136, 200, -2}) {
        carrier.uSpellID = unsupported;
        EXPECT_THROW(snapshot(carrier, {}, &destination), Exception);
        EXPECT_EQ(destination.bytes, before.bytes);
    }
}

UNIT_TEST(MM8SpriteSpellWire, RuntimeCopyRemovalAndCaptureRetainCurrentOpaqueOwnerAndKnownEditsSupersedeIt) {
    const MM8InventoryContext items({});
    SpriteObject_MM7 carrier{};
    std::optional<int32_t> opaque;
    reconstruct(nativeSprite(108, false), &carrier, &opaque);
    SpriteObject runtime;
    reconstructMM8SpriteObject(carrier, &runtime, items, opaque);
    EXPECT_EQ(runtime.mm8OpaqueSpellId, 108);
    EXPECT_EQ(std::to_underlying(runtime.uSpellID), -1);
    SpriteObject copy = runtime;
    copy.uObjectDescID = 1;
    auto party = std::make_unique<Party>();
    party->bTurnBasedModeOn = false;
    ScopedRollback partyOwner(&pParty, party.get());
    ScopedRollback spriteOwner(&pSpriteObjects, std::vector<SpriteObject>{copy});
    SpriteObject::Remove(0);
    EXPECT_EQ(pSpriteObjects[0].uObjectDescID, 0);
    EXPECT_EQ(pSpriteObjects[0].mm8OpaqueSpellId, 108);
    SpriteObject_MM7 captured{};
    std::optional<int32_t> capturedOwner;
    snapshotMM8SpriteObject(pSpriteObjects[0], &captured, items, &capturedOwner);
    SpriteObject_MM8 written;
    snapshot(captured, capturedOwner, &written);
    EXPECT_EQ(nativeSpell(written), 108);
    EXPECT_THROW(snapshot(pSpriteObjects[0], &captured), Exception); // No cross-title loss of the opaque owner.
    EXPECT_THROW(snapshotMM8SpriteObject(pSpriteObjects[0], &captured, items), Exception);
    pSpriteObjects[0].uSpellID = SPELL_DARK_ELF_DARKFIRE_BOLT;
    snapshotMM8SpriteObject(pSpriteObjects[0], &captured, items, &capturedOwner);
    EXPECT_FALSE(capturedOwner);
    snapshot(captured, capturedOwner, &written);
    EXPECT_EQ(nativeSpell(written), 103);
    const auto capturedBefore = captured;
    const auto ownerBefore = capturedOwner;
    pSpriteObjects[0].containing_item.maxCharges = 300;
    EXPECT_THROW(snapshotMM8SpriteObject(pSpriteObjects[0], &captured, items, &capturedOwner), Exception);
    EXPECT_EQ(std::memcmp(&captured, &capturedBefore, sizeof(captured)), 0);
    EXPECT_EQ(capturedOwner, ownerBefore);
    reconstruct(nativeSprite(59, false), &carrier, &opaque);
    reconstructMM8SpriteObject(carrier, &pSpriteObjects[0], items, opaque);
    SpriteObject::Remove(0);
    snapshotMM8SpriteObject(pSpriteObjects[0], &captured, items, &capturedOwner);
    snapshot(captured, capturedOwner, &written);
    EXPECT_EQ(nativeSpell(written), 59); // Removed known spells still use inverse mapping, never raw-copy semantic57.
    auto cleared = SpriteObject();
    EXPECT_FALSE(cleared.mm8OpaqueSpellId); // Fresh producers replace the complete reused slot owner.
}

UNIT_TEST(MM8SpriteSpellWire, UnknownActiveCollisionCannotPassNamedResourceValidationButDormantMetadataCan) {
    MM8MapEntityBindings bindings;
    bindings.frames.resize(1);
    bindings.objects = {{0, 0, true, false}, {10, 0, true, true}};
    bindings.spells = {0, std::to_underlying(SPELL_DARK_ELF_DARKFIRE_BOLT)};
    bindings.npcCount = 551;
    bindings.uniqueNameCount = 131;
    const MM8MapEntityContext context(GameTitle::MM8, std::move(bindings));
    SpriteObject_MM7 carrier{};
    std::optional<int32_t> opaque;
    reconstruct(nativeSprite(108, false), &carrier, &opaque);
    carrier.spriteId = 10;
    MM8MapEntityShape shape;
    shape.occupiedCharacterCount = 1;
    EXPECT_NO_THROW(validateMM8MapEntityReferences({}, std::span(&carrier, 1), context, shape));
    carrier.objectDescId = 1;
    EXPECT_THROW(validateMM8MapEntityReferences({}, std::span(&carrier, 1), context, shape), Exception);
    reconstruct(nativeSprite(103, false), &carrier, &opaque); // Proven native Darkfire maps to that named semantic row.
    carrier.spriteId = 10;
    carrier.objectDescId = 1;
    EXPECT_NO_THROW(validateMM8MapEntityReferences({}, std::span(&carrier, 1), context, shape));
}

UNIT_TEST(MM8SpriteSpellWire, IndoorAndOutdoorDeltasTranslateOnlyAtWireBoundaryAndKeepOpaqueRows) {
    IndoorLocation_MM8 indoorBase{};
    IndoorDelta_MM8 indoor{};
    indoor.spriteObjects.resize(2);
    indoor.spriteObjects[0].uSpellID = std::to_underlying(SPELL_MIND_MIND_BLAST);
    indoor.spriteObjects[1].uSpellID = MM8_OPAQUE_SPRITE_SPELL_ID;
    indoor.opaqueSpriteSpellIds = {std::nullopt, 108};
    Blob bytes;
    serialize(indoor, &bytes);
    constexpr size_t firstIndoorSprite = sizeof(LocationHeader_MM7) + 875 + 4 + 4;
    EXPECT_EQ(readUnaligned<SpriteObject_MM7>(static_cast<const char *>(bytes.data()) + firstIndoorSprite).uSpellID, 59);
    EXPECT_EQ(readUnaligned<SpriteObject_MM7>(static_cast<const char *>(bytes.data()) + firstIndoorSprite + 112).uSpellID, 108);
    IndoorDelta_MM8 decoded{};
    decodeMM8IndoorDelta(bytes, indoorBase, &decoded);
    EXPECT_EQ(decoded.spriteObjects[0].uSpellID, std::to_underlying(SPELL_MIND_MIND_BLAST));
    EXPECT_EQ(decoded.opaqueSpriteSpellIds, indoor.opaqueSpriteSpellIds);
    Blob again;
    serialize(decoded, &again);
    EXPECT_EQ(again.str(), bytes.str());
    decoded.opaqueSpriteSpellIds.resize(1);
    EXPECT_THROW(serialize(decoded, &again), Exception);
    auto outdoorBase = std::make_unique<OutdoorLocation_MM8>();
    OutdoorDelta_MM8 outdoor{};
    outdoor.spriteObjects = indoor.spriteObjects;
    outdoor.opaqueSpriteSpellIds = {std::nullopt, 118}; // Native118 stays opaque despite the new semantic118 cannon.
    serialize(outdoor, &bytes);
    OutdoorDelta_MM8 restored{};
    decodeMM8OutdoorDelta(bytes, *outdoorBase, &restored);
    EXPECT_EQ(restored.opaqueSpriteSpellIds, outdoor.opaqueSpriteSpellIds);
    serialize(restored, &again);
    EXPECT_EQ(again.str(), bytes.str());
    restored.opaqueSpriteSpellIds.clear(); // All-semantic baseline cannot silently reinterpret an opaque marker.
    EXPECT_THROW(serialize(restored, &again), Exception);
}
