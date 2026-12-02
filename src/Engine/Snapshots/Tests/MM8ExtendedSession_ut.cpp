#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Evt/EvtProgram.h"
#include "Engine/Graphics/Overlays.h"
#include "Engine/Graphics/Image.h"
#include "Engine/MM8/MM8CustomRecruits.h"
#include "Engine/Objects/Character.h"
#include "Engine/Party.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8ExtendedSession.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8ItemSnapshot.h"
#include "Engine/Snapshots/MM8MapEntityReferences.h"
#include "Engine/Snapshots/MM8NewSessionBacking.h"
#include "Engine/Snapshots/MM8PartyContinuation.h"
#include "Engine/Snapshots/MM8PartyFieldProjection.h"
#include "Engine/Snapshots/MM8PartyGlobals.h"
#include "Engine/Snapshots/MM8PartyServices.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Snapshots/MM8SessionHeader.h"
#include "Engine/Snapshots/MM8SessionSchema.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "Engine/Timer.h"

#include "Library/Binary/BlobSerialization.h"
#include "Library/Lod/LodReader.h"
#include "Library/Lod/LodWriter.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"
#include "Utility/Streams/BlobOutputStream.h"

static MM8ExtendedCharacterContext characterContext() {
    mm8::PortraitRules portraits{};
    portraits.sexes.fill(SEX_MALE);
    for (auto &stem : portraits.stems)
        stem = "synthetic-portrait";
    const std::array<MM8InventoryItemDefinition, 1> items = {{{{static_cast<ItemId>(802), ITEM_TYPE_MISC}, {1, 1}}}};
    const std::array<MM8PresentationExpression, 2> expressions = {{{0, PORTRAIT_INVALID}, {150, PORTRAIT_NORMAL}}};
    const std::array<MM8PresentationTalkFrame, 4> frames = {{
        {21, PORTRAIT_MOUTH_OPEN_A, 40_ticks, 40_ticks}, {22, PORTRAIT_MOUTH_OPEN_O, 16_ticks, 16_ticks},
        {23, PORTRAIT_MOUTH_OPEN_WIDE, 32_ticks, 32_ticks}, {24, PORTRAIT_TALK, 24_ticks, 24_ticks},
    }};
    const std::array<MM8BeaconMapBinding, 1> maps = {{{0, "fixture.blv", static_cast<MapId>(1)}}};
    return {portraits, MM8InventoryContext(items), MM8CharacterPresentationContext(GameTitle::MM8, expressions, frames),
            MM8BeaconContext(GameTitle::MM8, 1, maps)};
}

static mm8::CustomRecruitRules rules() {
    mm8::ClassFormNativeContext native;
    for (auto &caps : native.classes.masteryCaps)
        caps.fill(4);
    native.classes.hpBase.fill(10);
    native.classes.hpPerLevel.fill(2);
    native.classes.spBase.fill(5);
    native.classes.spPerLevel.fill(3);
    native.classes.manaAttribute.fill(mm8::ManaAttribute::Intellect);
    for (int cls = 0; cls < mm8::kClassCount; ++cls) {
        native.names[cls] = "Synthetic native " + std::to_string(cls);
        for (auto &stat : native.classes.startingStats[cls])
            stat = {10, 30, 1, 1};
    }
    native.effectiveRankCaps.fill(60);
    native.combat.ageThresholds = {50, 100, 150, 65535};
    for (auto &percent : native.combat.ageStatPercent)
        percent.fill(100);
    native.combat.statBonusSteps[0] = {10, 2};
    mm8::CustomRecruitRules result;
    result.classForms.emplace(GameTitle::MM8, native, std::span<const mm8::ClassFormDefinition>{});
    return result;
}

static mm8::CustomRecruitCatalog catalog(const MM8ExtendedCharacterContext &context, bool inserted = false, uint32_t version = 3) {
    mm8::CustomRecruitDefinition definition;
    definition.identity = {"test:knight", version, std::nullopt, std::nullopt};
    definition.name = "Fresh default";
    definition.biography = "Synthetic independently authored body.";
    definition.level = 3;
    std::vector<mm8::CustomRecruitInstance> instances = {
        {"test:zulu", "test:knight", version}, {"test:alpha", "test:knight", version}
    };
    if (inserted)
        instances.push_back({"test:aaa-new", "test:knight", version});
    return mm8::CustomRecruitCatalog(std::span(&definition, 1), instances, context, rules());
}

static MM8MapEntityContext entities() {
    MM8MapEntityBindings bindings;
    bindings.frames.resize(1);
    bindings.objects.resize(1);
    bindings.npcCount = 551;
    bindings.uniqueNameCount = 1;
    return MM8MapEntityContext(GameTitle::MM8, std::move(bindings));
}

static Blob minimalGames() {
    // A valid empty indoor resource still owns outside sector0. The other nine counted sections stay empty.
    std::string bytes(sizeof(BLVHeader_MM7) + 4 * sizeof(uint32_t), '\0');
    bytes[sizeof(BLVHeader_MM7) + 3 * sizeof(uint32_t)] = 1; // Vertices, faces, extras, then one sector.
    bytes.append(sizeof(BLVSector_MM8), '\0');
    bytes.append(6 * sizeof(uint32_t), '\0'); // Doors, decorations, lights, BSP, spawns and outlines.
    Blob base = Blob::fromString(std::move(bytes));
    Blob result;
    BlobOutputStream output(&result);
    LodWriter writer(&output, {LOD_VERSION_MM6_GAME, "synthetic MM8 session resource", "maps"});
    writer.write("fixture.blv", base);
    writer.close();
    output.close();
    return result;
}

static std::string packetBytes(const MM8SaveEnvelope &packet) {
    Blob bytes;
    serialize(packet, &bytes);
    return std::string(bytes.str());
}

struct ExtendedSessionFixture {
    MM8ExtendedCharacterContext context = characterContext();
    mm8::CustomRecruitCatalog definitions = catalog(context);
    MM8MapEntityContext entityContext = entities();
    MM8OverlayContext overlayContext{GameTitle::MM8, 1};
    Blob originalGames = minimalGames();
    LodReader games{Blob::share(originalGames)};
    std::unique_ptr<NPCStats> npcs = std::make_unique<NPCStats>();
    std::unique_ptr<MM8NpcContext> npcContext;
    std::unique_ptr<Party> party;
    Timer clock;
    ActiveOverlayList overlays;
    GameplayRandomState rng{RANDOM_ENGINE_SEQUENTIAL, {}, 37};
    std::unordered_map<std::string, Blob> deltas;
    EvtProgram globalEvents;
    EvtProgram localEvents;
    MM8DateSchedule dates = makeFreshMM8DateSchedule();

    explicit ExtendedSessionFixture(bool extended = true) {
        clearMM8SessionBacking();
        MM8PartyHeader header;
        header.opaqueFirst = 25;
        header.height = header.defaultHeight = 180;
        header.eyeLevel = header.defaultEyeLevel = 140;
        header.radius = 37;
        header.yawGranularity = 64;
        header.walkSpeed = 384;
        header.yawRotationSpeed = 90;
        header.jumpStrength = 5;
        auto raw = makeMM8NewSessionBacking(GameTitle::MM8, header);
        MM8PartyGlobals globals;
        globals.playingTimeTicks = Time::fromHours(9).ticks();
        replaceMM8PartyGlobals(globals, &raw);
        MM8PartyContinuation continuation;
        continuation.lastRegenerationTicks = globals.playingTimeTicks;
        replaceMM8PartyContinuation(continuation, &raw);
        std::array<MM8BeaconPreviews, 50> previews;
        for (size_t i = 0; i < previews.size(); ++i) {
            previews[i].characterIdentity = "mm8:roster-" + std::to_string(i);
            previews[i].policy = MM8BeaconPreviewPolicy::REQUIRE_LIVE;
        }
        MM8PartyFieldProjection native(raw, context.portraits, context.inventory, context.presentation, context.beacons, previews);
        party = std::make_unique<Party>(native.party());
        applyMM8PartyServices(raw, MM8PartyServicesContext(GameTitle::MM8, {}), party.get());
        beginMM8NewSessionBacking(*party); // Proven native reset boundary, before additional admission.
        party->pCharacters.rosterAt(49).name = "Retained native sentinel";
        party->pCharacters.rosterAt(49).health = 777;
        if (extended) {
            const std::array<MM8ForkCharacterBinding, 2> bindings = {{
                {"test:zulu", "test:knight", 3, 50}, {"test:alpha", "test:knight", 3, 51}
            }}; // Deliberately opposite to the manifest's sorted order.
            std::vector<Character> bodies;
            for (const auto &binding : bindings) {
                auto row = mm8::makeCustomRecruit(definitions, binding, context);
                if (binding.rosterIndex == 51) {
                    MM8CharacterBeacons beacons;
                    beacons.beacons[4] = {Time::fromHours(12).ticks(), {1, -2, 3}, -42, 17, 0xBEEF, 0};
                    replaceMM8CharacterBeacons(beacons, &row.backing->body);
                    row.backing->beaconRgb[4].assign(92 * 68 * 3, 0x6C);
                    applyMM8ExtendedCharacter(*row.backing, context, row.character.get());
                    row.character->vBeacons[4]->_partyPos.x = 1.5f;
                }
                bodies.push_back(std::move(*row.character));
            }
            party->pCharacters = party->pCharacters.withMM8AdditionalCharacters(bodies, bindings, std::array<uint8_t, 2>{1, 0});
            party->pCharacters.setActiveRosterIds(std::array<size_t, 1>{50});
            party->pCharacters.rosterAt(50).name = "Progressed retained Zulu";
            party->pCharacters.rosterAt(50).health = 123;
            party->pCharacters.rosterAt(51).architectAlchemyTraining = true;
            party->pPartyBuffs[PARTY_BUFF_FLY].caster = 51;
            party->pPartyBuffs[PARTY_BUFF_WIZARD_EYE].power = 51;
            party->pPartyBuffs[PARTY_BUFF_TORCHLIGHT].overlayId = 52;
            MM8ItemRecord leaf;
            leaf.setRawDword(MM8ItemDword::NUMBER, 802);
            leaf.setRawByte(MM8ItemByte::OWNER, 0xD4);
            leaf.setRawByte(MM8ItemByte::MAX_CHARGES, 16);
            leaf.setRawByte(MM8ItemByte::PADDING, 0xA5);
            Item item;
            applyMM8ItemFields(leaf, context.inventory.definition(static_cast<ItemId>(802)).fields, &item);
            if (!party->pCharacters.rosterAt(50).inventory.tryAdd(item, {item.itemId, {1, 1}}))
                throw Exception("Synthetic additional item fixture could not be placed");
        }
        npcs->uNumNewNPCs = 551;
        npcs->pOriginalNPCData.resize(551);
        npcs->pNPCData = npcs->pOriginalNPCData;
        npcContext = std::make_unique<MM8NpcContext>(makeMM8NpcContext(GameTitle::MM8, *npcs));
        clock.restorePausedSimulationTime(123_ticks);
        IndoorDelta_MM8 delta{};
        delta.lastVisitTime = globals.playingTimeTicks;
        delta.mapNoteCount = 0;
        Blob bytes;
        serialize(delta, &bytes);
        deltas.emplace("fixture.dlv", std::move(bytes));
    }

    ~ExtendedSessionFixture() { clearMM8SessionBacking(); }
    MM8SessionResources resources(const mm8::CustomRecruitCatalog *provider = nullptr) const {
        return {context.portraits, context.inventory, context.presentation, context.beacons, *npcContext, overlayContext,
                games, {}, {}, &entityContext, nullptr, provider ? provider : &definitions};
    }
    MM8FreshSessionSource source() const {
        return {*party, clock, overlays, *npcs, rng, deltas, globalEvents, localEvents, "fixture.blv", "Synthetic", dates};
    }
};

UNIT_TEST(MM8ExtendedSession, NativeOnlyPacketRemainsByteIdenticalWithAnUnadmittedCustomProvider) {
    ExtendedSessionFixture fixture(false);
    auto withDefinitions = fixture.resources();
    auto withoutDefinitions = withDefinitions;
    withoutDefinitions.customRecruits = nullptr;
    const auto a = captureMM8FreshSession(fixture.source(), withoutDefinitions);
    const auto b = captureMM8FreshSession(fixture.source(), withDefinitions);
    EXPECT_EQ(packetBytes(a), packetBytes(b));
    EXPECT_FALSE(readMM8SessionOwnerFeatures(b).requiresExtendedRoster);
    const MM8StagedSession loaded(Blob::fromString(packetBytes(b)), withDefinitions);
    EXPECT_EQ(loaded.party().pCharacters.rosterSize(), 50);
    EXPECT_EQ(loaded.party().pCharacters.rosterAt(49).health, 777);
}

UNIT_TEST(MM8ExtendedSession, CompleteCustomOnlyPacketRestoresStableBodiesTraitsReceiptsAndThreeReferenceRoles) {
    ExtendedSessionFixture fixture;
    const auto resources = fixture.resources();
    auto packet = captureMM8FreshSession(fixture.source(), resources);
    EXPECT_TRUE(readMM8SessionOwnerFeatures(packet).requiresExtendedRoster);
    MM8ExtendedRoster original;
    decodeMM8ExtendedRoster(packet.read(MM8_EXTENDED_ROSTER_ENTRY), GameTitle::MM8, &original);
    // Opaque backing is retained over subsequent updates, rather than regenerated from a definition template.
    Blob body;
    serialize(original.characters[1].body, &body);
    std::string raw(body.str());
    raw[0x1D26] = static_cast<char>(0xA5);
    deserialize(Blob::fromString(std::move(raw)), &original.characters[1].body);
    Blob extension;
    encodeMM8ExtendedRoster(original, GameTitle::MM8, &extension);
    packet.upsert(MM8_EXTENDED_ROSTER_ENTRY, std::move(extension));
    const MM8StagedSession loaded(Blob::fromString(packetBytes(packet)), resources);
    ASSERT_EQ(loaded.party().pCharacters.rosterSize(), 52);
    EXPECT_EQ(loaded.party().pCharacters.size(), 1);
    EXPECT_EQ(loaded.party().pCharacters.rosterIdAt(0), 50);
    EXPECT_EQ(loaded.party().pCharacters.rosterAt(51).vBeacons[4]->_partyPos.x, 2);
    EXPECT_EQ(loaded.party().pCharacters.rosterAt(51).vBeacons[4]->unknown, 0xBEEF);
    EXPECT_EQ(loaded.party().pCharacters.rosterAt(51).vBeacons[4]->image->rgba().pixels()[0], Color(0x6C, 0x6C, 0x6C, 255));
    EXPECT_EQ(fixture.party->pCharacters.rosterAt(51).vBeacons[4]->_partyPos.x, 1.5f);
    EXPECT_EQ(loaded.party().pCharacters.rosterAt(50).name, "Progressed retained Zulu");
    EXPECT_EQ(loaded.party().pCharacters.rosterAt(50).health, 123);
    EXPECT_TRUE(loaded.party().pCharacters.mm8FirstHirePaid(50));
    EXPECT_FALSE(loaded.party().pCharacters.mm8FirstHirePaid(51));
    EXPECT_TRUE(loaded.party().pCharacters.rosterAt(51).architectAlchemyTraining);
    EXPECT_EQ(loaded.party().pPartyBuffs[PARTY_BUFF_FLY].caster, 51);
    EXPECT_EQ(loaded.party().pPartyBuffs[PARTY_BUFF_WIZARD_EYE].power, 51);
    EXPECT_EQ(loaded.party().pPartyBuffs[PARTY_BUFF_TORCHLIGHT].overlayId, 52);
    fixture.party = std::make_unique<Party>(loaded.party());
    beginMM8ImportedSessionBacking(*fixture.party, loaded);
    fixture.party->pCharacters.setMM8FirstHirePaid(50, false);
    EXPECT_THROW(captureMM8RetainedSession(fixture.source(), resources, loaded.originalPacket()), Exception);
    fixture.party->pCharacters.setMM8FirstHirePaid(50, true);
    auto &from = fixture.party->pCharacters.rosterAt(50).inventory;
    Item moved = from.take(from.entry(0));
    ASSERT_TRUE(fixture.party->pCharacters.rosterAt(49).inventory.tryAdd(moved, {moved.itemId, {1, 1}}));
    fixture.party->pCharacters.setMM8FirstHirePaid(51, true);
    const auto recaptured = captureMM8RetainedSession(fixture.source(), resources, loaded.originalPacket());
    const MM8StagedSession again(Blob::fromString(packetBytes(recaptured)), resources);
    EXPECT_EQ(again.party().pCharacters.rosterAt(50).inventory.size(), 0);
    EXPECT_EQ(again.party().pCharacters.rosterAt(49).inventory.size(), 1);
    EXPECT_EQ(again.party().pCharacters.rosterAt(49).inventory.entry(0)->mm8RawRecord->rawByte(MM8ItemByte::PADDING), 0xA5);
    EXPECT_TRUE(again.party().pCharacters.mm8FirstHirePaid(51));
    MM8ExtendedRoster after;
    decodeMM8ExtendedRoster(recaptured.read(MM8_EXTENDED_ROSTER_ENTRY), GameTitle::MM8, &after);
    EXPECT_EQ(after.characters[0].body.rawItem(0).rawByte(MM8ItemByte::MAX_CHARGES), 16);
    EXPECT_EQ(after.characters[0].body.rawItem(0).rawByte(MM8ItemByte::PADDING), 0xA5);
    EXPECT_EQ(after.characters[1].body.bytes()[0x1D26], std::byte{0xA5});
}

UNIT_TEST(MM8ExtendedSession, ManifestInsertionDoesNotRebindSavedStorageAndMissingVersionsRefuse) {
    ExtendedSessionFixture fixture;
    const auto packet = captureMM8FreshSession(fixture.source(), fixture.resources());
    const auto inserted = catalog(fixture.context, true);
    const MM8StagedSession loaded(Blob::fromString(packetBytes(packet)), fixture.resources(&inserted));
    EXPECT_EQ(loaded.party().pCharacters.rosterSize(), 52); // New manifest-only instances remain unadmitted.
    EXPECT_EQ(loaded.party().pCharacters.mm8BindingForRoster(50).instanceId, "test:zulu");
    EXPECT_EQ(loaded.party().pCharacters.mm8BindingForRoster(51).instanceId, "test:alpha");
    const auto incompatible = catalog(fixture.context, false, 4);
    EXPECT_THROW(MM8StagedSession(Blob::fromString(packetBytes(packet)), fixture.resources(&incompatible)), Exception);
    auto missing = fixture.resources();
    missing.customRecruits = nullptr;
    EXPECT_THROW(MM8StagedSession(Blob::fromString(packetBytes(packet)), missing), Exception);
}

UNIT_TEST(MM8ExtendedSession, RequiredOwnerAndLateShadowFailuresPreserveThePreviouslyStagedSession) {
    ExtendedSessionFixture fixture;
    const auto resources = fixture.resources();
    const auto original = captureMM8FreshSession(fixture.source(), resources);
    auto retained = std::make_unique<MM8StagedSession>(Blob::fromString(packetBytes(original)), resources);
    const auto pointer = retained.get();
    const std::vector<std::function<void(MM8SaveEnvelope *)>> changes = {
        [](auto *p) { p->removeOwnedOptional(MM8_EXTENDED_ROSTER_ENTRY); },
        [](auto *p) { p->removeOwnedOptional(MM8_SESSION_SCHEMA_ENTRY); },
        [](auto *p) { p->upsert(MM8_SESSION_SCHEMA_ENTRY, makeMM8SessionSchema(GameTitle::MM8)); },
        [](auto *p) {
            MM8ExtendedRoster extra;
            decodeMM8ExtendedRoster(p->read(MM8_EXTENDED_ROSTER_ENTRY), GameTitle::MM8, &extra);
            extra.occupiedInstanceIds[0] = "mm8:roster-0"; // Native core has no occupied member.
            Blob bytes;
            encodeMM8ExtendedRoster(extra, GameTitle::MM8, &bytes);
            p->upsert(MM8_EXTENDED_ROSTER_ENTRY, std::move(bytes));
        },
        [](auto *p) {
            MM8ExtendedRoster extra;
            decodeMM8ExtendedRoster(p->read(MM8_EXTENDED_ROSTER_ENTRY), GameTitle::MM8, &extra);
            extra.partyBuffs[19].powerInstanceId = "mm8:roster-49"; // Native shadow0 cannot claim native50.
            Blob bytes;
            encodeMM8ExtendedRoster(extra, GameTitle::MM8, &bytes);
            p->upsert(MM8_EXTENDED_ROSTER_ENTRY, std::move(bytes));
        },
    };
    for (const auto &change : changes) {
        MM8SaveEnvelope invalid;
        deserialize(Blob::fromString(packetBytes(original)), &invalid);
        change(&invalid);
        EXPECT_THROW(retained = std::make_unique<MM8StagedSession>(Blob::fromString(packetBytes(invalid)), resources), Exception);
        EXPECT_EQ(retained.get(), pointer);
        EXPECT_EQ(retained->party().pCharacters.rosterAt(50).health, 123);
        EXPECT_EQ(packetBytes(retained->originalPacket()), packetBytes(original));
    }
}

UNIT_TEST(MM8ExtendedSession, SameCountDifferentInstanceBindingsCannotReplaceOrCommitAProvenanceReceipt) {
    ExtendedSessionFixture fixture;
    const auto packet = captureMM8FreshSession(fixture.source(), fixture.resources());
    const MM8StagedSession loaded(Blob::fromString(packetBytes(packet)), fixture.resources());
    auto different = std::make_unique<Party>(loaded.party());
    auto native = different->pCharacters.nativeMM8View();
    const std::array<Character, 2> bodies = {different->pCharacters.rosterAt(50), different->pCharacters.rosterAt(51)};
    const std::array<MM8ForkCharacterBinding, 2> bindings = {{
        {"test:other", "test:knight", 3, 50}, {"test:alpha", "test:knight", 3, 51}
    }};
    different->pCharacters = native.withMM8AdditionalCharacters(bodies, bindings, std::array<uint8_t, 2>{1, 0});
    EXPECT_THROW(beginMM8ImportedSessionBacking(*different, loaded), Exception);
    EXPECT_NO_THROW(retainMM8NewSessionBacking(*fixture.party));
    fixture.party = std::make_unique<Party>(loaded.party());
    beginMM8ImportedSessionBacking(*fixture.party, loaded);
    auto originalCharacters = fixture.party->pCharacters;
    fixture.party->pCharacters = different->pCharacters;
    EXPECT_THROW(MM8SessionBackingCommit(*fixture.party, loaded), Exception);
    fixture.party->pCharacters = std::move(originalCharacters);
    EXPECT_EQ(packetBytes(*retainMM8SessionPacket(*fixture.party)), packetBytes(packet));
}

UNIT_TEST(MM8ExtendedSession, FeeSettlementIsIndependentOfStartingOrScriptedMembership) {
    ExtendedSessionFixture fixture;
    fixture.party->pCharacters.setMM8FirstHirePaid(50, false);
    const auto resources = fixture.resources();
    const auto packet = captureMM8FreshSession(fixture.source(), resources);
    const MM8StagedSession loaded(Blob::fromString(packetBytes(packet)), resources);
    EXPECT_EQ(loaded.party().pCharacters.rosterIdAt(0), 50);
    EXPECT_FALSE(loaded.party().pCharacters.mm8FirstHirePaid(50));
}
