#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"
#include "Engine/MM8/Tests/MM8AppearanceTestData.h"

#include "Engine/Graphics/Image.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/Objects/Character.h"
#include "Engine/Snapshots/MM8CharacterBuffs.h"
#include "Engine/Snapshots/MM8CharacterResistances.h"
#include "Engine/Snapshots/MM8CharacterSnapshot.h"
#include "Engine/Snapshots/MM8CharacterUsage.h"
#include "Engine/Snapshots/MM8ExtendedRoster.h"
#include "Engine/Snapshots/MM8ForkState.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static std::string bytesOf(const MM8CharacterRecord &record) {
    return std::string(reinterpret_cast<const char *>(record.bytes().data()), record.bytes().size());
}

static std::string bytesOf(const MM8ExtendedRoster &state) {
    Blob bytes;
    encodeMM8ExtendedRoster(state, GameTitle::MM8, &bytes);
    return std::string(bytes.str());
}

static MM8ExtendedCharacterContext context() {
    mm8::PortraitRules portraits{};
    for (size_t i = 0; i < portraits.stems.size(); ++i)
        portraits.stems[i] = "synthetic-portrait-" + std::to_string(i);
    for (size_t i = 0; i < portraits.sexes.size(); ++i)
        portraits.sexes[i] = i % 2 ? SEX_FEMALE : SEX_MALE;
    const std::array<MM8InventoryItemDefinition, 2> items = {{
        {{static_cast<ItemId>(800), ITEM_TYPE_SINGLE_HANDED}, {1, 1}},
        {{static_cast<ItemId>(802), ITEM_TYPE_MISC}, {1, 1}},
    }};
    const std::array<MM8PresentationExpression, 2> expressions = {{{0, PORTRAIT_INVALID}, {150, PORTRAIT_NORMAL}}};
    const std::array<MM8PresentationTalkFrame, 4> frames = {{
        {21, PORTRAIT_MOUTH_OPEN_A, 40_ticks, 40_ticks}, {22, PORTRAIT_MOUTH_OPEN_O, 16_ticks, 16_ticks},
        {23, PORTRAIT_MOUTH_OPEN_WIDE, 32_ticks, 32_ticks}, {24, PORTRAIT_TALK, 24_ticks, 24_ticks},
    }};
    const std::array<MM8BeaconMapBinding, 1> maps = {{{9, "island.odm", static_cast<MapId>(7)}}};
    return {portraits, MM8InventoryContext(items), MM8CharacterPresentationContext(GameTitle::MM8, expressions, frames),
            MM8BeaconContext(GameTitle::MM8, 20, maps)};
}

static MM8ExtendedCharacter character(int index = 50) {
    MM8ExtendedCharacter row;
    row.binding = {"test:instance-" + std::to_string(index), "test:knight", 3, static_cast<size_t>(index)};
    row.firstHirePaid = index % 2;
    auto &body = row.body;
    body.setName(std::string(31, 'N'));
    body.setBiography(std::string(649, 'B'));
    body.setClassType(CLASS_MM8_KNIGHT);
    body.setExperience(9876543);
    body.setBaseLevel(42);
    body.setLevelBonus(-3);
    body.setHealth(123);
    body.setMana(-7);
    body.setSkillPoints(999);
    body.setBirthYear(1140);
    body.setBaseAttribute(ATTRIBUTE_SPEED, 200);
    body.setAttributeBonus(ATTRIBUTE_ACCURACY, -123);
    body.setArmorClassBonus(-4);
    body.setAgeBonus(5);
    body.setRecoveryTicks(65535);
    body.setFace(2);
    body.setPreviousFace(3);
    body.setVoice(4);
    body.setPreviousVoice(5);
    body.setAwardBit(512, true);
    body.setPlayerEventBit(511, true);
    body.setConditionTicks(0, 1234);
    for (int i = 0; i < 39; ++i)
        body.setSkill(*mm8::engineSkill(i), CombinedSkillValue::novice(2));
    for (int i = 1; i <= 132; ++i)
        if (const auto spell = mm8::engineSpell(i))
            body.setSpellKnown(*spell, true);
    body.setQuickSpell(SPELL_MIND_MIND_BLAST);
    body.setSpellbookPage(11);
    MM8CharacterResistances resistances;
    for (int i = 0; i < 11; ++i) {
        resistances.base[i] = 65535 - i;
        resistances.bonus[i] = 32768 + i;
    }
    replaceMM8CharacterResistances(resistances, &body);
    MM8CharacterBuffs buffs;
    for (int i = 0; i < 27; ++i)
        buffs.buffs[i] = {10000 + i, static_cast<uint16_t>(65535 - i), static_cast<uint16_t>(i % 5), 0, 0, 0};
    buffs.buffs[6].overlayId = 65535; // Hammerhands WORD is metadata, independent of physical overlay bank.
    replaceMM8CharacterBuffs(buffs, &body);
    MM8CharacterUsage usage;
    usage.pureStatPotionUsed = {1, 0, 1, 0, 1, 0, 1};
    usage.armageddonCasts = 12;
    usage.divineInterventionCasts = 34;
    replaceMM8CharacterUsage(usage, &body);
    replaceMM8CharacterPresentation({150, 2, 3, 4, 0, 0}, &body);
    MM8CharacterBeacons beacons;
    beacons.beacons[0].unknown = 0x1234; // Dormant absent raw payload is retained too.
    beacons.beacons[0].position = {INT32_MAX, INT32_MIN, 11};
    beacons.beacons[4] = {98765, {1024, -2048, 4096}, -42, 17, 0xBEEF, 9};
    replaceMM8CharacterBeacons(beacons, &body);
    row.beaconRgb[4].resize(92 * 68 * 3);
    for (size_t i = 0; i < row.beaconRgb[4].size(); ++i)
        row.beaconRgb[4][i] = static_cast<uint8_t>(i * 73);
    auto item = body.rawItem(0);
    item.setRawDword(MM8ItemDword::FLAGS, 0xDEADBEEF);
    item.setRawByte(MM8ItemByte::MAX_CHARGES, 16);
    item.setRawByte(MM8ItemByte::PADDING, 0xA5);
    body.replaceRawItem(0, item); // NULL's dormant payload remains item-owned.
    for (const int physical : {3, 125}) {
        MM8ItemRecord leaf;
        leaf.setRawDword(MM8ItemDword::NUMBER, 802);
        leaf.setRawByte(MM8ItemByte::OWNER, 0xD4);
        leaf.setRawByte(MM8ItemByte::PADDING, 0xA5);
        body.replaceRawItem(physical, leaf);
        body.setRawInventoryCell(physical == 3 ? 0 : 125, physical + 1);
    }
    item = body.rawItem(137);
    item.setRawByte(MM8ItemByte::OWNER, 0xCA);
    item.setRawByte(MM8ItemByte::PADDING, 0xFE);
    body.replaceRawItem(137, item);
    std::string bytes = bytesOf(body);
    bytes[0x1D26] = static_cast<char>(0xA5);
    deserialize(Blob::fromString(std::move(bytes)), &body);
    return row;
}

static MM8ExtendedRoster fixture() {
    MM8ExtendedRoster result;
    result.characters = {character(52), character(50), character(51)}; // File order is not saved storage order.
    result.occupiedInstanceIds = {"test:instance-52", "test:instance-50"}; // Custom-only party.
    result.partyBuffs[7].casterInstanceId = "test:instance-52";
    result.partyBuffs[19].powerInstanceId = "test:instance-51";
    result.partyBuffs[16].overlayInstanceId = "test:instance-50";
    result.partyBuffs[3].casterInstanceId = "mm8:roster-49";
    return result;
}

UNIT_TEST(MM8ExtendedRoster, CompleteBodiesInlinePreviewsStableStorageAndCustomOnlyOrderRoundTrip) {
    const auto source = fixture();
    const auto encoded = bytesOf(source);
    MM8ExtendedRoster decoded;
    decodeMM8ExtendedRoster(Blob::view(encoded), GameTitle::MM8, &decoded);
    ASSERT_EQ(decoded.characters.size(), 3);
    EXPECT_EQ(decoded.characters[0].binding.rosterIndex, 52);
    EXPECT_EQ(decoded.characters[1].binding.definitionVersion, 3);
    EXPECT_EQ(decoded.occupiedInstanceIds, source.occupiedInstanceIds);
    EXPECT_EQ(decoded.partyBuffs, source.partyBuffs);
    EXPECT_TRUE(decoded.characters[0].firstHirePaid == source.characters[0].firstHirePaid);
    EXPECT_EQ(bytesOf(decoded), encoded);
    for (size_t i = 0; i < 3; ++i) {
        EXPECT_EQ(bytesOf(decoded.characters[i].body), bytesOf(source.characters[i].body));
        EXPECT_EQ(decoded.characters[i].beaconRgb, source.characters[i].beaconRgb);
    }
    // Destination-owned input may alias the wire bytes. Decode finishes all reads before replacing dst.
    decoded.characters[0].beaconRgb[0].assign(encoded.begin(), encoded.end());
    const auto &aliased = decoded.characters[0].beaconRgb[0];
    decodeMM8ExtendedRoster(Blob::view(aliased.data(), aliased.size()), GameTitle::MM8, &decoded);
    EXPECT_EQ(bytesOf(decoded), encoded);
}

UNIT_TEST(MM8ExtendedRoster, EmptyExtraBankIsExplicitAndNativeMixedOrderIsIndependentOfDefinitions) {
    MM8ExtendedRoster state;
    state.occupiedInstanceIds = {"mm8:roster-49", "mm8:roster-0"};
    const auto encoded = bytesOf(state);
    MM8ExtendedRoster decoded;
    decodeMM8ExtendedRoster(Blob::view(encoded), GameTitle::MM8, &decoded);
    EXPECT_EQ(bytesOf(decoded), encoded);
    auto mixed = fixture();
    mixed.occupiedInstanceIds = {"test:instance-50", "mm8:roster-49", "test:instance-52", "mm8:roster-0", "test:instance-51"};
    decodeMM8ExtendedRoster(Blob::fromString(bytesOf(mixed)), GameTitle::MM8, &decoded);
    EXPECT_EQ(decoded.occupiedInstanceIds, mixed.occupiedInstanceIds);
}

UNIT_TEST(MM8ExtendedRoster, MalformedWidthsFlagsCountsTruncationAndTrailingBytesAreAtomic) {
    const auto source = fixture();
    const auto original = bytesOf(source);
    std::vector<std::string> invalid;
    for (const size_t offset : {size_t{0}, size_t{4}, size_t{8}, size_t{12}, size_t{16}, size_t{20}, size_t{32}, size_t{36}, size_t{40}}) {
        auto bytes = original;
        bytes[offset] = static_cast<char>(0xFF);
        invalid.push_back(std::move(bytes));
    }
    for (const size_t length : {size_t{0}, size_t{23}, size_t{24}, size_t{100}, original.size() - 1})
        invalid.push_back(original.substr(0, length));
    invalid.push_back(original + "x");
    auto destination = source;
    for (const auto &bytes : invalid) {
        EXPECT_THROW(decodeMM8ExtendedRoster(Blob::view(bytes), GameTitle::MM8, &destination), Exception);
        EXPECT_EQ(bytesOf(destination), original);
    }
    EXPECT_THROW(decodeMM8ExtendedRoster(Blob::view(original), GameTitle::MM7, &destination), Exception);
    Blob output = Blob::fromString("unchanged");
    EXPECT_THROW(encodeMM8ExtendedRoster(source, GameTitle::MM6, &output), Exception);
    EXPECT_EQ(output.str(), "unchanged");
}

UNIT_TEST(MM8ExtendedRoster, IdentityVersionStorageAndAllReferenceRolesRefuseWithoutOutputMutation) {
    using Mutation = std::function<void(MM8ExtendedRoster *)>;
    const std::vector<Mutation> mutations = {
        [](auto *s) { s->characters[0].binding.instanceId = "mm8:roster-0"; },
        [](auto *s) { s->characters[0].binding.definitionId = "mm8:replacement"; },
        [](auto *s) { s->characters[0].binding.instanceId = "Bad:identity"; },
        [](auto *s) { s->characters[0].binding.definitionVersion = 0; },
        [](auto *s) { s->characters[0].binding.rosterIndex = 49; },
        [](auto *s) { s->characters[0].binding.rosterIndex = 53; },
        [](auto *s) { s->characters[0].binding.rosterIndex = s->characters[1].binding.rosterIndex; },
        [](auto *s) { s->characters[0].binding.instanceId = s->characters[1].binding.instanceId; },
        [](auto *s) { s->occupiedInstanceIds.clear(); },
        [](auto *s) { s->occupiedInstanceIds.push_back(s->occupiedInstanceIds[0]); },
        [](auto *s) { s->occupiedInstanceIds[0] = "missing:instance"; },
        [](auto *s) { s->partyBuffs[19].powerInstanceId = "missing:instance"; },
        [](auto *s) { s->partyBuffs[7].powerInstanceId = "test:instance-52"; },
        [](auto *s) { s->partyBuffs[19].overlayInstanceId = "test:instance-52"; },
        [](auto *s) { s->characters[2].beaconRgb[4].pop_back(); },
        [](auto *s) { s->characters[2].beaconRgb[0] = s->characters[2].beaconRgb[4]; },
    };
    for (const auto &mutation : mutations) {
        auto state = fixture();
        mutation(&state);
        Blob output = Blob::fromString("unchanged");
        EXPECT_THROW(encodeMM8ExtendedRoster(state, GameTitle::MM8, &output), Exception);
        EXPECT_EQ(output.str(), "unchanged");
    }
}

UNIT_TEST(MM8ExtendedRoster, CompleteCopiedBindingsRejectMissingDefinitionsVersionsAndNativeSlotTheft) {
    const auto state = fixture();
    auto bindings = makeMM8NativeForkContext().bindings();
    for (const auto &row : state.characters)
        bindings.push_back(row.binding);
    std::ranges::reverse(bindings);
    EXPECT_NO_THROW(validateMM8ExtendedRosterBindings(state, bindings));
    auto invalid = bindings;
    invalid[0].definitionVersion++;
    EXPECT_THROW(validateMM8ExtendedRosterBindings(state, invalid), Exception);
    invalid = bindings;
    invalid[0].definitionId = "test:changed";
    EXPECT_THROW(validateMM8ExtendedRosterBindings(state, invalid), Exception);
    invalid = bindings;
    invalid[0].rosterIndex = 0;
    EXPECT_THROW(validateMM8ExtendedRosterBindings(state, invalid), Exception);
    invalid = bindings;
    invalid.pop_back();
    EXPECT_THROW(validateMM8ExtendedRosterBindings(state, invalid), Exception);
}

UNIT_TEST(MM8ExtendedRoster, EveryCharacterGroupCurrentItemsAndInlinePixelsRoundTripWithoutGlobals) {
    const auto resources = context();
    const auto original = character();
    Character runtime;
    applyMM8ExtendedCharacter(original, resources, &runtime);
    EXPECT_EQ(runtime.uLevel, 42);
    EXPECT_EQ(runtime.name.size(), 31);
    EXPECT_EQ(runtime.mm8Biography.size(), 649);
    EXPECT_EQ(runtime._stats[ATTRIBUTE_SPEED], 200);
    EXPECT_EQ(runtime.conditions.get(CONDITION_CURSED).ticks(), 1234);
    EXPECT_EQ(runtime.timeToRecovery.ticks(), 65535);
    EXPECT_EQ(runtime.uSex, SEX_MALE);
    EXPECT_TRUE(runtime._achievedAwardsBits.test(static_cast<AwardId>(512)));
    EXPECT_TRUE(runtime._characterEventBits.test(511));
    EXPECT_EQ(runtime.inventory.size(), 2);
    EXPECT_TRUE(runtime.vBeacons[4]);
    EXPECT_EQ(runtime.vBeacons[4]->image->size(), Sizei(92, 68));
    EXPECT_EQ(runtime.vBeacons[4]->image->rgba().pixels()[1], Color(219, 36, 109, 255));
    EXPECT_EQ(captureMM8CharacterBuffs(runtime), readMM8CharacterBuffs(original.body));
    EXPECT_EQ(captureMM8CharacterUsage(runtime), readMM8CharacterUsage(original.body));
    MM8ExtendedCharacter captured;
    captureMM8ExtendedCharacter(runtime, original, resources, &captured);
    EXPECT_EQ(bytesOf(captured.body), bytesOf(original.body));
    EXPECT_EQ(captured.beaconRgb, original.beaconRgb);
    auto copied = runtime;
    copied.inventory.entry(125)->maxCharges = 16;
    copied.health = 777;
    captureMM8ExtendedCharacter(copied, captured, resources, &captured); // Aliased output/source.
    EXPECT_EQ(captured.body.health(), 777);
    EXPECT_EQ(captured.body.rawItem(125).rawByte(MM8ItemByte::MAX_CHARGES), 16);
    EXPECT_EQ(captured.body.rawItem(137).rawByte(MM8ItemByte::PADDING), 0xFE);
    EXPECT_EQ(bytesOf(original.body), bytesOf(character().body));
}

UNIT_TEST(MM8ExtendedRoster, LateNativeBodyAndBeaconFailureNeverPublishPartialRuntimeState) {
    const auto resources = context();
    const auto original = character();
    Character destination;
    applyMM8ExtendedCharacter(original, resources, &destination);
    const auto image = destination.vBeacons[4]->image;
    const std::vector<std::function<void(MM8ExtendedCharacter *)>> mutations = {
        [](auto *c) { c->body.setRosterReceiptBit(400); },
        [](auto *c) { auto f = readMM8CharacterBeacons(c->body); f.beacons[4].mapIndex = 19; replaceMM8CharacterBeacons(f, &c->body); },
        [](auto *c) { auto f = readMM8CharacterBeacons(c->body); f.beacons[4].position[0] = 16777217; replaceMM8CharacterBeacons(f, &c->body); },
        [](auto *c) { auto f = readMM8CharacterPresentation(c->body); f.talkFrame = 999; replaceMM8CharacterPresentation(f, &c->body); },
        [](auto *c) { auto f = readMM8CharacterBuffs(c->body); f.buffs[26].caster = 1; replaceMM8CharacterBuffs(f, &c->body); },
    };
    for (const auto &mutation : mutations) {
        auto bad = original;
        bad.body.setHealth(888);
        mutation(&bad);
        EXPECT_THROW(applyMM8ExtendedCharacter(bad, resources, &destination), Exception);
        EXPECT_EQ(destination.health, 123);
        EXPECT_EQ(destination.vBeacons[4]->image, image);
    }
}

UNIT_TEST(MM8ExtendedRoster, LateRuntimeRefusalsKeepWholeBodyAndPixelsUnchanged) {
    const auto resources = context();
    const auto original = character();
    Character runtime;
    applyMM8ExtendedCharacter(original, resources, &runtime);
    const std::vector<std::function<void(Character *)>> mutations = {
        [](auto *c) { c->vBeacons[4]->_partyPos.z = 1.5f; },
        [](auto *c) { c->vBeacons[4]->image.reset(); },
        [](auto *c) { c->vBeacons[4].reset(); },
        [](auto *c) { c->uNumFireSpikeCasts = 1; },
        [](auto *c) { c->sResPhysicalBase = 1; },
        [](auto *c) { c->_ranged_dmg_bonus = 1; },
        [](auto *c) { c->mm8RosterReceiptBit = 400; },
        [](auto *c) { c->mm8ClassForm = mm8::ClassFormRef{"test:requires-complete-owner", 3}; },
        [](auto *c) { c->mm8Appearance = mm8test::appearanceChoice(); },
        [](auto *c) { c->mm8PreviousAppearance = mm8test::appearanceChoice(true); },
    };
    for (const auto &mutation : mutations) {
        auto bad = runtime;
        mutation(&bad);
        auto destination = original;
        EXPECT_THROW(captureMM8ExtendedCharacter(bad, destination, resources, &destination), Exception);
        EXPECT_EQ(bytesOf(destination.body), bytesOf(original.body));
        EXPECT_EQ(destination.beaconRgb, original.beaconRgb);
    }
    runtime.cleanupMM8Beacons(Time::fromTicks(100000));
    auto cleaned = original;
    captureMM8ExtendedCharacter(runtime, cleaned, resources, &cleaned);
    EXPECT_TRUE(cleaned.beaconRgb[4].empty());
    EXPECT_EQ(readMM8CharacterBeacons(cleaned.body).beacons[4], MM8CharacterBeacon());
}

UNIT_TEST(MM8ExtendedRoster, AllTwentyBuffProvenanceRolesMatchOrdinaryNativeCastOperands) {
    for (int slot = 0; slot < 20; ++slot) {
        const bool power = slot == 3 || slot == 5 || slot == 19;
        const bool none = slot == 7 || slot == 10 || slot == 18;
        EXPECT_EQ(mm8ExtendedBuffMetadataRole(static_cast<PartyBuff>(slot)),
                  power ? MM8BuffMetadataRole::POWER : none ? MM8BuffMetadataRole::NONE : MM8BuffMetadataRole::OVERLAY);
        auto state = fixture();
        auto &receipt = state.partyBuffs[slot];
        receipt.casterInstanceId = "test:instance-52";
        if (power)
            receipt.powerInstanceId = "test:instance-51";
        else if (!none)
            receipt.overlayInstanceId = "test:instance-50";
        EXPECT_NO_THROW(bytesOf(state));
    }
    EXPECT_THROW(mm8ExtendedBuffMetadataRole(static_cast<PartyBuff>(20)), Exception);
}

UNIT_TEST(MM8ExtendedRoster, AlternateBoonOverlayReferencesAreExclusiveAndRequireRetainedIdentity) {
    auto state = fixture();
    for (int slot : {5, 19}) {
        auto &receipt = state.partyBuffs[slot];
        receipt.powerInstanceId.clear();
        receipt.overlayInstanceId = "test:instance-51";
    }
    EXPECT_NO_THROW(bytesOf(state));
    for (int slot : {5, 19}) {
        auto bad = state;
        bad.partyBuffs[slot].powerInstanceId = "test:instance-50";
        EXPECT_THROW(bytesOf(bad), Exception);
        bad = state;
        bad.partyBuffs[slot].overlayInstanceId = "missing:instance";
        EXPECT_THROW(bytesOf(bad), Exception);
    }
    state.partyBuffs[3].overlayInstanceId = "test:instance-51";
    EXPECT_THROW(bytesOf(state), Exception);
}
