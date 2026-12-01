#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <utility>

#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8Spells.h"
#include "Engine/Snapshots/EntitySnapshots.h"

#include "Utility/Exception.h"

static constexpr size_t spell1Offset = offsetof(MonsterInfo_MM7, spell1Id) - offsetof(MonsterInfo_MM7, specialAttackType);
static constexpr size_t spell2Offset = offsetof(MonsterInfo_MM7, spell2Id) - offsetof(MonsterInfo_MM7, specialAttackType);

static MonsterInfo_MM8 nativeMonster(uint8_t first, uint8_t second) {
    MonsterInfo_MM8 result{};
    result.name.value = 0x12345678;
    result.internalName.value = 0x76543210;
    result.levelToHostilityType.fill(23);
    result.field_12 = 17;
    result.specialAttackToSpell2Id.fill(7);
    result.specialAttackToSpell2Id[spell1Offset] = first;
    result.specialAttackToSpell2Id[spell2Offset] = second;
    result.resistances = {0, 1, 199, 65000, 9, 65, 4, 88, 123, 11};
    result.specialAbility = {3, 4, 5, 6, 7};
    result.id = 43;
    result.bloodSplatOnDeath = 33;
    result.spell1SkillMastery = 0x82;
    result.spell2SkillMastery = 0x104;
    result.field_3C_some_special_attack = -31;
    result.hp = 0xFFFFFFFF;
    result.ac = 194;
    result.exp = 0x12345678;
    result.baseSpeed = 93;
    result.recoveryTime = -4321;
    result.attackPreferences = 0xFEDCBA98;
    return result;
}

UNIT_TEST(MM8ActorSpellWire, NativeMindSelfDarkAndRacialNumbersBecomeSemanticIdsExactlyOnce) {
    constexpr std::array<std::pair<uint8_t, SpellId>, 16> cases = {{
        {0, SPELL_NONE}, {1, SPELL_FIRE_TORCH_LIGHT}, {55, SPELL_SPIRIT_RESSURECTION},
        {56, SPELL_MIND_TELEPATHY}, {57, SPELL_MIND_REMOVE_FEAR}, {58, SPELL_MIND_PROTECTION_FROM_MIND},
        {59, SPELL_MIND_MIND_BLAST}, {60, SPELL_MIND_CHARM},
        {82, SPELL_LIGHT_SUMMON_WISP}, {96, SPELL_DARK_DARK_GRASP},
        {100, SPELL_DARK_ELF_GLAMOUR}, {103, SPELL_DARK_ELF_DARKFIRE_BOLT},
        {111, SPELL_VAMPIRE_LIFEDRAIN}, {114, SPELL_VAMPIRE_MISTFORM},
        {122, SPELL_DRAGON_FEAR}, {125, SPELL_DRAGON_WING_BUFFET},
    }};
    for (const auto &[native, semantic] : cases) {
        SCOPED_TRACE(static_cast<int>(native));
        const auto original = nativeMonster(native, 59);
        MonsterInfo_MM7 carrier{};
        reconstruct(original, &carrier);
        EXPECT_EQ(carrier.spell1Id, std::to_underlying(semantic));
        EXPECT_EQ(carrier.spell2Id, std::to_underlying(SPELL_MIND_MIND_BLAST));
        MonsterInfo_MM8 written{};
        snapshot(carrier, &written);
        EXPECT_EQ(std::memcmp(&written, &original, sizeof(original)), 0);
    }
}

UNIT_TEST(MM8ActorSpellWire, EveryNativeByteEitherRoundTripsItsMappedIdentityOrRefusesWithoutMutation) {
    for (int value = 0; value <= 255; value++) {
        const auto original = nativeMonster(59, value);
        MonsterInfo_MM7 carrier;
        std::memset(&carrier, 0x51, sizeof(carrier));
        const auto before = carrier;
        const auto semantic = value == 0 ? std::optional(SPELL_NONE) : mm8::engineSpell(value);
        if (semantic) {
            reconstruct(original, &carrier);
            EXPECT_EQ(carrier.spell2Id, std::to_underlying(*semantic));
            MonsterInfo_MM8 written{};
            snapshot(carrier, &written);
            EXPECT_EQ(std::memcmp(&written, &original, sizeof(original)), 0);
        } else {
            EXPECT_THROW(reconstruct(original, &carrier), Exception);
            EXPECT_EQ(std::memcmp(&carrier, &before, sizeof(carrier)), 0);
        }
    }
}

UNIT_TEST(MM8ActorSpellWire, SemanticCarrierUsesInverseMappingInsteadOfAnotherNativeDecode) {
    MonsterInfo_MM7 carrier{};
    carrier.spell1Id = std::to_underlying(SPELL_MIND_MIND_BLAST); // Engine57, native59.
    carrier.spell2Id = std::to_underlying(SPELL_LIGHT_SUMMON_WISP); // Engine103, native82, not racial103.
    MonsterInfo_MM8 native{};
    snapshot(carrier, &native);
    EXPECT_EQ(native.specialAttackToSpell2Id[spell1Offset], 59);
    EXPECT_EQ(native.specialAttackToSpell2Id[spell2Offset], 82);
    MonsterInfo_MM7 restored{};
    reconstruct(native, &restored);
    EXPECT_EQ(restored.spell1Id, 57);
    EXPECT_EQ(restored.spell2Id, 103);
    MonsterInfo_MM8 repeated{};
    snapshot(restored, &repeated);
    EXPECT_EQ(std::memcmp(&repeated, &native, sizeof(native)), 0);
}

UNIT_TEST(MM8ActorSpellWire, InverseUnknownSecondSpellAndLateResistanceRefuseTransactionally) {
    MonsterInfo_MM8 destination;
    std::memset(&destination, 0x73, sizeof(destination));
    const auto before = destination;
    MonsterInfo_MM7 carrier{};
    reconstruct(nativeMonster(59, 96), &carrier);
    for (int unknown : {82, 96, 100, 101, 102, 117, 200, 255}) {
        auto invalid = carrier;
        invalid.spell2Id = unknown;
        EXPECT_THROW(snapshot(invalid, &destination), Exception);
        EXPECT_EQ(std::memcmp(&destination, &before, sizeof(before)), 0);
    }
    auto invalid = carrier;
    invalid.resPhysical = 201; // Failure after both valid spell mappings and the preceding nine resistances.
    EXPECT_THROW(snapshot(invalid, &destination), Exception);
    EXPECT_EQ(std::memcmp(&destination, &before, sizeof(before)), 0);
    MonsterInfo_MM7 reverse;
    std::memset(&reverse, 0x83, sizeof(reverse));
    const auto reverseBefore = reverse;
    auto nativeInvalid = nativeMonster(59, 96);
    nativeInvalid.resistances[9] = 200;
    EXPECT_THROW(reconstruct(nativeInvalid, &reverse), Exception);
    EXPECT_EQ(std::memcmp(&reverse, &reverseBefore, sizeof(reverse)), 0);
}

UNIT_TEST(MM8ActorSpellWire, WholeActorAndExtraBuffOwnersRemainUntouchedOnLateFieldRefusal) {
    Actor_MM8 native{};
    native.name[0] = 'N';
    native.hp = 246;
    native.npcId = 73;
    native.monsterInfo = nativeMonster(59, 96);
    native.buffs[21].expireTime = 200;
    native.buffs[23].power = 123;
    native.items[3].itemId = 187;
    native.group = 0x12345678;
    Actor_MM7 carrier;
    ActorExtraBuffs_MM8 extras;
    reconstruct(native, &carrier, &extras);
    EXPECT_EQ(carrier.monsterInfo.spell1Id, std::to_underlying(SPELL_MIND_MIND_BLAST));
    EXPECT_EQ(carrier.monsterInfo.spell2Id, std::to_underlying(SPELL_DARK_DARK_GRASP));
    Actor_MM8 written;
    snapshot(carrier, extras, &written);
    EXPECT_EQ(std::memcmp(&written, &native, sizeof(native)), 0);
    const auto carrierBefore = carrier;
    const auto extrasBefore = extras;
    auto badNative = native;
    badNative.name[0] = 'X'; // A prefix copy before the nested conversion must not leak on refusal.
    badNative.monsterInfo.specialAttackToSpell2Id[spell2Offset] = 255;
    EXPECT_THROW(reconstruct(badNative, &carrier, &extras), Exception);
    EXPECT_EQ(std::memcmp(&carrier, &carrierBefore, sizeof(carrier)), 0);
    EXPECT_EQ(std::memcmp(&extras, &extrasBefore, sizeof(extras)), 0);
    const auto writtenBefore = written;
    auto badCarrier = carrier;
    badCarrier.name[0] = 'Y';
    badCarrier.monsterInfo.spell2Id = std::to_underlying(SPELL_BOW_ARROW);
    EXPECT_THROW(snapshot(badCarrier, extras, &written), Exception);
    EXPECT_EQ(std::memcmp(&written, &writtenBefore, sizeof(written)), 0);
    badNative = native;
    badNative.monsterInfo.resistances[9] = 201;
    EXPECT_THROW(reconstruct(badNative, &carrier, &extras), Exception);
    EXPECT_EQ(std::memcmp(&carrier, &carrierBefore, sizeof(carrier)), 0);
    EXPECT_EQ(std::memcmp(&extras, &extrasBefore, sizeof(extras)), 0);
}
