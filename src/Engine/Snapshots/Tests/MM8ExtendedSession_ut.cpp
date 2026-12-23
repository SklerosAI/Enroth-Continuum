#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>

#ifndef _WIN32
#include <stdlib.h>
#endif
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Evt/EvtProgram.h"
#include "Engine/Graphics/Overlays.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/ImageLoader.h"
#include "Engine/MM8/MM8CustomRecruits.h"
#include "Engine/MM8/MM8ClassForms.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8SessionCompatibility.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8RosterAdmission.h"
#include "Engine/Snapshots/MM8ClassFormState.h"
#include "Engine/MM8/Tests/MM8AppearanceTestData.h"
#include "Engine/Objects/Character.h"
#include "Engine/Party.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8ExtendedSession.h"
#include "Engine/Snapshots/MM8ExtendedRoster.h"
#include "Engine/Snapshots/MM8ForkState.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8ItemSnapshot.h"
#include "Engine/Snapshots/MM8MapEntityReferences.h"
#include "Engine/Snapshots/MM8NewSessionBacking.h"
#include "Engine/Snapshots/MM8PartyContinuation.h"
#include "Engine/Snapshots/MM8PartyFieldProjection.h"
#include "Engine/Snapshots/MM8PartyGlobals.h"
#include "Engine/Snapshots/MM8PartyBuffs.h"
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

static mm8::ClassFormNativeContext classRulesContext() {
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
    return native;
}

static mm8::CustomRecruitRules rules() {
    mm8::CustomRecruitRules result;
    result.classForms.emplace(GameTitle::MM8, classRulesContext(), std::span<const mm8::ClassFormDefinition>{});
    return result;
}

static mm8::CustomRecruitCatalog catalog(const MM8ExtendedCharacterContext &context, bool inserted = false, uint32_t version = 3,
                                        std::vector<uint32_t> compatible = {}) {
    mm8::CustomRecruitDefinition definition;
    definition.identity = {"test:knight", version, std::nullopt, std::nullopt};
    definition.compatibleVersions = std::move(compatible);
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

static mm8::ClassFormCatalog sessionClasses(bool registered = true, uint32_t version = 7, int shadow = 4, std::vector<uint32_t> compatible = {});

UNIT_TEST(MM8ExtendedSession, OriginalStandingFacetSurvivesResaveWithoutBecomingLiveContact) {
    // A manual save with a saved floor contact was refused before its map could load.
    ExtendedSessionFixture fixture(false);
    const auto resources = fixture.resources();
    auto packet = captureMM8FreshSession(fixture.source(), resources);
    std::string partyBytes(packet.read("party.bin").str());
    constexpr std::string_view standingFacet = "\x67\x45\x23\x01";
    partyBytes.replace(0x704, standingFacet.size(), standingFacet);
    packet.replace("party.bin", Blob::fromString(partyBytes));
    EXPECT_THROW(MM8StagedSession(Blob::fromString(packetBytes(packet)), resources), Exception);

    packet.removeOwnedOptional(MM8_FORK_STATE_ENTRY);
    packet.removeOwnedOptional(MM8_SESSION_SCHEMA_ENTRY);
    packet.upsert(MM8_NATIVE_IMPORT_ENTRY, Blob::fromString(std::string(MM8_NATIVE_IMPORT_VERSION)));
    const MM8StagedSession loaded(Blob::fromString(packetBytes(packet)), resources);
    EXPECT_EQ(loaded.party().floor_face_id, -1);

    partyBytes[0x6FC] = '\x35';
    packet.replace("party.bin", Blob::fromString(partyBytes));
    EXPECT_THROW(MM8StagedSession(Blob::fromString(packetBytes(packet)), resources), Exception);

    fixture.party = std::make_unique<Party>(loaded.party());
    beginMM8ImportedSessionBacking(*fixture.party, loaded);
    fixture.party->floor_face_id = 12;
    const auto resaved = captureMM8RetainedSession(fixture.source(), resources, loaded.originalPacket());
    EXPECT_EQ(resaved.read("party.bin").str().substr(0x704, standingFacet.size()), standingFacet);
    const MM8StagedSession reloaded(Blob::fromString(packetBytes(resaved)), resources);
    EXPECT_EQ(reloaded.party().floor_face_id, -1);
}

UNIT_TEST(MM8ExtendedSession, OriginalGroundItemPidRepairFollowsTheRetainedMap) {
    // A stale spell word on a ground item prevented an original save from loading.
    ExtendedSessionFixture fixture(false);
    MM8MapEntityBindings bindings = fixture.entityContext.bindings();
    bindings.objects.push_back({41, 0, false, false});
    fixture.entityContext = MM8MapEntityContext(GameTitle::MM8, std::move(bindings));
    const auto resources = fixture.resources();
    auto packet = captureMM8FreshSession(fixture.source(), resources);
    IndoorDelta_MM8 delta{};
    delta.lastVisitTime = fixture.party->playing_time.ticks();
    auto &item = delta.spriteObjects.emplace_back();
    item.spriteId = 41;
    item.objectDescId = 1;
    item.containing_item.itemId = 802;
    item.spell_caster_pid = 0x01230007;
    item.spell_target_pid = 0x02340006;
    Blob wire;
    serialize(delta, &wire);
    packet.replace("fixture.dlv", Blob::share(wire));
    EXPECT_THROW(MM8StagedSession(Blob::fromString(packetBytes(packet)), resources), Exception);

    packet.removeOwnedOptional(MM8_FORK_STATE_ENTRY);
    packet.removeOwnedOptional(MM8_SESSION_SCHEMA_ENTRY);
    packet.upsert(MM8_NATIVE_IMPORT_ENTRY, Blob::fromString(std::string(MM8_NATIVE_IMPORT_VERSION)));
    const MM8StagedSession loaded(Blob::fromString(packetBytes(packet)), resources);
    ASSERT_NE(loaded.indoorDelta(), nullptr);
    const auto &liveItem = loaded.indoorDelta()->spriteObjects.at(0);
    EXPECT_EQ(liveItem.containing_item.itemId, 802);
    EXPECT_EQ(liveItem.spell_caster_pid, 0);
    EXPECT_EQ(liveItem.spell_target_pid, 0);
    EXPECT_EQ(packet.read("fixture.dlv").str(), wire.str());
    EXPECT_EQ(loaded.originalPacket().read("fixture.dlv").str(), loaded.mapDeltas().at("fixture.dlv").str());
    EXPECT_NE(loaded.mapDeltas().at("fixture.dlv").str(), wire.str());

    fixture.party = std::make_unique<Party>(loaded.party());
    fixture.deltas.insert_or_assign("fixture.dlv", Blob::share(loaded.mapDeltas().at("fixture.dlv")));
    beginMM8ImportedSessionBacking(*fixture.party, loaded);
    const auto continuation = captureMM8RetainedSession(fixture.source(), resources, loaded.originalPacket());
    EXPECT_NO_THROW(MM8StagedSession(Blob::fromString(packetBytes(continuation)), resources));
}

UNIT_TEST(MM8ExtendedSession, NativeTextShorteningRetainsOpaqueTailsWithoutAdmittingOtherUnownedBytes) {
    ExtendedSessionFixture fixture(false);
    const auto resources = fixture.resources();
    auto packet = captureMM8FreshSession(fixture.source(), resources);
    MM8PartyRecord party(packet.read("party.bin"));
    auto body = party.character(49);
    body.setName(std::string(31, 'n'));
    body.setBiography(std::string(649, 'b'));
    body.setName("short");
    body.setBiography("");
    party.replaceCharacter(49, body);
    Blob bytes;
    serialize(party, &bytes);
    packet.upsert("party.bin", std::move(bytes));
    const MM8StagedSession loaded(Blob::fromString(packetBytes(packet)), resources);
    EXPECT_EQ(loaded.party().pCharacters.rosterAt(49).name, "short");
    EXPECT_TRUE(loaded.party().pCharacters.rosterAt(49).mm8Biography.empty());
    EXPECT_EQ(loaded.originalPacket().read("party.bin").str(), packet.read("party.bin").str());

    Blob bodyBytes;
    serialize(body, &bodyBytes);
    std::string raw(bodyBytes.str());
    raw[0x1D26] = static_cast<char>(0xA5); // Unowned native body padding is outside both text fields.
    deserialize(Blob::fromString(std::move(raw)), &body);
    party.replaceCharacter(49, body);
    serialize(party, &bytes);
    packet.upsert("party.bin", std::move(bytes));
    EXPECT_THROW(MM8StagedSession(Blob::fromString(packetBytes(packet)), resources), Exception);
}

UNIT_TEST(MM8ExtendedSession, NativeOnlyPacketRemainsByteIdenticalWithAnUnadmittedCustomProvider) {
    ExtendedSessionFixture fixture(false);
    const auto classes = sessionClasses();
    auto withDefinitions = fixture.resources();
    withDefinitions.classForms = &classes;
    auto withoutDefinitions = withDefinitions;
    withoutDefinitions.customRecruits = nullptr;
    withoutDefinitions.classForms = nullptr;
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

static std::string stagingRefusal(const std::string &bytes, const MM8SessionResources &resources) {
    try {
        (void)MM8StagedSession(Blob::fromString(bytes), resources);
    } catch (const mm8::SessionCompatibilityError &error) {
        return error.what();
    }
    return {};
}

UNIT_TEST(MM8ExtendedSession, CompatibleDefinitionVersionLoadsSavedBodiesAsTheCurrentVersion) {
    // A save made with an earlier recruit version loads when the current definition lists that version as compatible.
    ExtendedSessionFixture fixture;
    const auto saved = packetBytes(captureMM8FreshSession(fixture.source(), fixture.resources()));
    const auto upgraded = catalog(fixture.context, false, 4, {3});
    const MM8StagedSession loaded(Blob::fromString(saved), fixture.resources(&upgraded));
    for (size_t roster : {50u, 51u})
        EXPECT_EQ(loaded.party().pCharacters.mm8BindingForRoster(roster).definitionVersion, 4u);
    EXPECT_EQ(loaded.party().pCharacters.rosterAt(50).name, "Progressed retained Zulu");
    EXPECT_EQ(loaded.party().pCharacters.rosterAt(50).health, 123);
    EXPECT_TRUE(loaded.party().pCharacters.rosterAt(51).architectAlchemyTraining);
    EXPECT_EQ(loaded.party().pCharacters.rosterAt(49).name, "Retained native sentinel");
    MM8ExtendedRoster extension;
    decodeMM8ExtendedRoster(loaded.originalPacket().read(MM8_EXTENDED_ROSTER_ENTRY), GameTitle::MM8, &extension);
    ASSERT_EQ(extension.characters.size(), 2u);
    for (const auto &row : extension.characters)
        EXPECT_EQ(row.binding.definitionVersion, 4u);
    MM8ForkState fork;
    decodeMM8ForkState(loaded.originalPacket().read(MM8_FORK_STATE_ENTRY), GameTitle::MM8, &fork);
    for (std::string_view id : {"test:zulu", "test:alpha"}) {
        const auto character = std::ranges::find(fork.characters, id, &MM8ForkCharacterState::instanceId);
        ASSERT_NE(character, fork.characters.end());
        EXPECT_EQ(character->definitionVersion, 4u);
    }
    const auto migrated = packetBytes(loaded.originalPacket());
    EXPECT_NE(migrated, saved);
    EXPECT_EQ(packetBytes(MM8StagedSession(Blob::fromString(saved), fixture.resources(&upgraded)).originalPacket()), migrated);
    EXPECT_EQ(packetBytes(MM8StagedSession(Blob::fromString(migrated), fixture.resources(&upgraded)).originalPacket()), migrated);
    const auto skipped = catalog(fixture.context, false, 5, {4});
    EXPECT_EQ(stagingRefusal(saved, fixture.resources(&skipped)), "MM8 save needs recruit definition 'test:knight' version 3 for 'test:zulu'. "
        "The loaded pack has version 5, which does not accept saves made with version 3");
    EXPECT_EQ(stagingRefusal(migrated, fixture.resources(&skipped)), "");
    mm8::CustomRecruitDefinition other;
    other.identity = {"test:other", 3, std::nullopt, std::nullopt};
    other.name = "Other";
    const std::array<mm8::CustomRecruitInstance, 1> otherInstances = {{{"test:other-one", "test:other", 3}}};
    const mm8::CustomRecruitCatalog unrelated(std::span(&other, 1), otherInstances, fixture.context, rules());
    EXPECT_EQ(stagingRefusal(saved, fixture.resources(&unrelated)),
        "MM8 save needs recruit definition 'test:knight' version 3 for 'test:zulu', and no loaded recruit pack defines it");
    auto noPack = fixture.resources();
    noPack.customRecruits = nullptr;
    EXPECT_EQ(stagingRefusal(saved, noPack),
        "MM8 save needs recruit definition 'test:knight' version 3 for 'test:zulu', and no loaded recruit pack defines it");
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

static mm8::ClassFormCatalog sessionClasses(bool registered, uint32_t version, int shadow, std::vector<uint32_t> compatible) {
    const auto native = classRulesContext();
    const mm8::ClassFormCatalog nativeOnly(GameTitle::MM8, native, {});
    if (!registered)
        return nativeOnly;
    mm8::ClassFormDefinition first;
    first.identity = {shadow, mm8::ClassFormRef{"test:dragoon", version}};
    first.rules = nativeOnly.resolve(shadow).rules;
    first.rules.name = "Synthetic Dragoon";
    first.rules.hpBase = 97;
    first.rules.effectiveRankCaps[12] = 0; // Historical learned state must survive a form which masks it.
    first.compatibleVersions = std::move(compatible);
    auto second = first;
    second.identity.nativeShadow = shadow + 1;
    second.identity.form->id = "test:elder-dragoon";
    second.rules.hpBase = 111;
    first.promotions.push_back({second.identity});
    return mm8::ClassFormCatalog(GameTitle::MM8, native, std::array{first, second});
}

static void assignSessionForms(ExtendedSessionFixture *fixture) {
    fixture->party->pCharacters.rosterAt(0).classType = CLASS_MM8_KNIGHT;
    fixture->party->pCharacters.rosterAt(0).mm8ClassForm = mm8::ClassFormRef{"test:dragoon", 7};
    fixture->party->pCharacters.rosterAt(51).classType = CLASS_MM8_CHAMPION;
    fixture->party->pCharacters.rosterAt(51).mm8ClassForm = mm8::ClassFormRef{"test:elder-dragoon", 7};
    fixture->party->pCharacters.rosterAt(51).pActiveSkills[SKILL_FIRE] = CombinedSkillValue(63, MASTERY_GRANDMASTER);
}

UNIT_TEST(MM8ExtendedSession, CompleteClassOwnerRestoresInactiveFormsAndPreservesHistoricalLearnedState) {
    ExtendedSessionFixture fixture;
    const auto classes = sessionClasses();
    auto resources = fixture.resources();
    resources.classForms = &classes;
    const auto baseline = captureMM8FreshSession(fixture.source(), resources);
    EXPECT_FALSE(readMM8SessionOwnerFeatures(baseline).requiresClassForms);
    assignSessionForms(&fixture);
    const auto packet = captureMM8FreshSession(fixture.source(), resources);
    EXPECT_TRUE(readMM8SessionOwnerFeatures(packet).requiresClassForms);
    MM8ClassFormState state;
    decodeMM8ClassFormState(packet.read(MM8_CLASS_FORM_STATE_ENTRY), GameTitle::MM8, &state);
    EXPECT_EQ(state.characters.size(), 52u);
    const MM8StagedSession loaded(Blob::fromString(packetBytes(packet)), resources);
    const auto &native = loaded.party().pCharacters.rosterAt(0);
    const auto &inactive = loaded.party().pCharacters.rosterAt(51);
    EXPECT_EQ(native.mm8ClassForm, fixture.party->pCharacters.rosterAt(0).mm8ClassForm);
    EXPECT_EQ(inactive.mm8ClassForm, fixture.party->pCharacters.rosterAt(51).mm8ClassForm);
    EXPECT_EQ(inactive.pActiveSkills[SKILL_FIRE], fixture.party->pCharacters.rosterAt(51).pActiveSkills[SKILL_FIRE]);
    EXPECT_EQ(loaded.party().pCharacters.rosterIdAt(0), 50u);
    EXPECT_EQ(inactive.vBeacons[4]->_partyPos.x, 2);
    EXPECT_EQ(fixture.party->pCharacters.rosterAt(51).vBeacons[4]->_partyPos.x, 1.5f);
    EXPECT_EQ(loaded.party().pPartyBuffs[PARTY_BUFF_FLY].caster, 51);
    EXPECT_EQ(loaded.party().pCharacters.rosterAt(50).health, 123);
    EXPECT_EQ(MM8PartyRecord(packet.read("party.bin")).character(0).classType(), CLASS_MM8_KNIGHT);
    EXPECT_THROW(requireMM8SupportedPartyState(*fixture.party), Exception);
    EXPECT_THROW(captureMM8FreshParty(*fixture.party, resources.portraits, resources.inventory,
        resources.presentation, resources.beacons), Exception);
    EXPECT_THROW(captureMM8FreshAdditionalCharacters(*fixture.party, fixture.definitions, fixture.context), Exception);
    auto wrongSource = std::make_unique<Party>(*fixture.party);
    auto view = prepareMM8CharacterCapture(*fixture.party, &classes, nullptr);
    EXPECT_THROW(view->requireSource(*wrongSource), Exception);
    fixture.party->pCharacters.rosterAt(51).mm8ClassForm->version = 8;
    EXPECT_THROW(view->requireSource(*fixture.party), Exception);
    EXPECT_THROW(captureMM8FreshSession(fixture.source(), resources), mm8::SessionCompatibilityError);
    EXPECT_EQ(fixture.party->pCharacters.rosterAt(51).mm8ClassForm->version, 8u);
}

UNIT_TEST(MM8ExtendedSession, RetainedClassOwnerStaysRequiredAfterConversionAndKeepsUnknownEntries) {
    ExtendedSessionFixture fixture;
    const auto classes = sessionClasses();
    auto resources = fixture.resources();
    resources.classForms = &classes;
    assignSessionForms(&fixture);
    auto packet = captureMM8FreshSession(fixture.source(), resources);
    packet.upsert("unknown.bin", Blob::fromString("independent opaque owner"));
    const MM8StagedSession loaded(Blob::fromString(packetBytes(packet)), resources);
    fixture.party = std::make_unique<Party>(loaded.party());
    beginMM8ImportedSessionBacking(*fixture.party, loaded);
    fixture.party->pCharacters.rosterAt(0).classType = CLASS_MM8_CHAMPION;
    fixture.party->pCharacters.rosterAt(0).mm8ClassForm = mm8::ClassFormRef{"test:elder-dragoon", 7};
    fixture.party->pCharacters.rosterAt(0).health = 321;
    const auto promoted = captureMM8RetainedSession(fixture.source(), resources, packet);
    const MM8StagedSession next(Blob::fromString(packetBytes(promoted)), resources);
    EXPECT_EQ(next.party().pCharacters.rosterAt(0).mm8ClassForm, fixture.party->pCharacters.rosterAt(0).mm8ClassForm);
    EXPECT_EQ(next.party().pCharacters.rosterAt(0).health, 321);
    for (auto &character : fixture.party->pCharacters.roster())
        character.mm8ClassForm.reset();
    const auto converted = captureMM8RetainedSession(fixture.source(), resources, packet);
    EXPECT_TRUE(readMM8SessionOwnerFeatures(converted).requiresClassForms);
    EXPECT_EQ(converted.read("unknown.bin").str(), "independent opaque owner");
    const MM8StagedSession nativeAgain(Blob::fromString(packetBytes(converted)), resources);
    EXPECT_FALSE(nativeAgain.party().pCharacters.rosterAt(0).mm8ClassForm);
    EXPECT_FALSE(nativeAgain.party().pCharacters.rosterAt(51).mm8ClassForm);
    auto missing = resources;
    missing.classForms = nullptr;
    EXPECT_THROW(MM8StagedSession(Blob::fromString(packetBytes(converted)), missing), mm8::SessionCompatibilityError);
}

UNIT_TEST(MM8ExtendedSession, ClassResourceFailuresDifferFromMalformedBodyBindingsAndDoNotReplaceReceipts) {
    ExtendedSessionFixture fixture;
    const auto classes = sessionClasses();
    auto resources = fixture.resources();
    resources.classForms = &classes;
    assignSessionForms(&fixture);
    const auto packet = captureMM8FreshSession(fixture.source(), resources);
    const MM8StagedSession loaded(Blob::fromString(packetBytes(packet)), resources);
    auto wrong = std::make_unique<Party>(loaded.party());
    wrong->pCharacters.rosterAt(51).mm8ClassForm.reset();
    EXPECT_THROW(beginMM8ImportedSessionBacking(*wrong, loaded), Exception);
    wrong->pCharacters.rosterAt(51).mm8ClassForm = loaded.party().pCharacters.rosterAt(51).mm8ClassForm;
    wrong->pCharacters.rosterAt(51).classType = CLASS_MM8_KNIGHT;
    EXPECT_THROW(beginMM8ImportedSessionBacking(*wrong, loaded), Exception);
    EXPECT_NO_THROW(retainMM8NewSessionBacking(*fixture.party));
    MM8SessionBackingCommit commit(*fixture.party, loaded);
    fixture.party->pCharacters.rosterAt(51).mm8ClassForm.reset();
    EXPECT_FALSE(commit.commit());
    EXPECT_NO_THROW(retainMM8NewSessionBacking(*fixture.party));
    for (const auto &incompatible : std::array{sessionClasses(false), sessionClasses(true, 8), sessionClasses(true, 7, 6)}) {
        auto selected = resources;
        selected.classForms = &incompatible;
        EXPECT_THROW(MM8StagedSession(Blob::fromString(packetBytes(packet)), selected), mm8::SessionCompatibilityError);
    }
    MM8SaveEnvelope malformed;
    deserialize(Blob::fromString(packetBytes(packet)), &malformed);
    MM8ClassFormState state;
    decodeMM8ClassFormState(malformed.read(MM8_CLASS_FORM_STATE_ENTRY), GameTitle::MM8, &state);
    state.characters.back().nativeShadow ^= 1;
    Blob bytes;
    encodeMM8ClassFormState(state, GameTitle::MM8, &bytes);
    malformed.upsert(MM8_CLASS_FORM_STATE_ENTRY, std::move(bytes));
    auto missing = resources;
    missing.classForms = nullptr;
    try {
        const MM8StagedSession rejected(Blob::fromString(packetBytes(malformed)), missing);
        FAIL() << "Malformed body agreement must refuse";
    } catch (const mm8::SessionCompatibilityError &) {
        FAIL() << "Actual saved row-to-body mismatch is corruption before provider compatibility";
    } catch (const Exception &) {}
}

UNIT_TEST(MM8ExtendedSession, CompatibleClassFormVersionLoadsSavedBodiesAsTheLoadedVersion) {
    // A save made with an earlier class form version loads when the loaded form lists that version as compatible.
    ExtendedSessionFixture fixture;
    const auto classes = sessionClasses();
    auto resources = fixture.resources();
    resources.classForms = &classes;
    assignSessionForms(&fixture);
    const auto saved = packetBytes(captureMM8FreshSession(fixture.source(), resources));
    const auto upgraded = sessionClasses(true, 8, 4, {7});
    auto selected = resources;
    selected.classForms = &upgraded;
    const MM8StagedSession loaded(Blob::fromString(saved), selected);
    const MM8StagedSession original(Blob::fromString(saved), resources);
    EXPECT_EQ(loaded.party().pCharacters.rosterAt(0).mm8ClassForm, (mm8::ClassFormRef{"test:dragoon", 8}));
    EXPECT_EQ(loaded.party().pCharacters.rosterAt(51).mm8ClassForm, (mm8::ClassFormRef{"test:elder-dragoon", 8}));
    for (int index : {0, 1, 50, 51}) {
        const auto &migrated = loaded.party().pCharacters.rosterAt(index);
        const auto &kept = original.party().pCharacters.rosterAt(index);
        EXPECT_EQ(migrated.classType, kept.classType);
        EXPECT_EQ(migrated.name, kept.name);
        EXPECT_EQ(migrated.health, kept.health);
        EXPECT_EQ(migrated.pActiveSkills, kept.pActiveSkills);
    }
    EXPECT_FALSE(loaded.party().pCharacters.rosterAt(1).mm8ClassForm);
    MM8ClassFormState state;
    decodeMM8ClassFormState(loaded.originalPacket().read(MM8_CLASS_FORM_STATE_ENTRY), GameTitle::MM8, &state);
    for (std::string_view id : {"mm8:roster-0", "test:alpha"}) {
        const auto row = std::ranges::find(state.characters, id, &MM8ClassFormBinding::instanceId);
        ASSERT_NE(row, state.characters.end());
        ASSERT_TRUE(row->form);
        EXPECT_EQ(row->form->version, 8u);
    }
    const auto migrated = packetBytes(loaded.originalPacket());
    EXPECT_NE(migrated, saved);
    EXPECT_EQ(packetBytes(MM8StagedSession(Blob::fromString(saved), selected).originalPacket()), migrated);
    EXPECT_EQ(packetBytes(MM8StagedSession(Blob::fromString(migrated), selected).originalPacket()), migrated);
    const auto skipped = sessionClasses(true, 9, 4, {8});
    selected.classForms = &skipped;
    EXPECT_EQ(stagingRefusal(saved, selected), "MM8 save needs class form 'test:dragoon' version 7 for 'mm8:roster-0'. "
        "The loaded class pack has version 9, which does not accept saves made with version 7");
    EXPECT_EQ(stagingRefusal(migrated, selected), "");
    const auto moved = sessionClasses(true, 8, 6, {7});
    selected.classForms = &moved;
    EXPECT_EQ(stagingRefusal(saved, selected), "MM8 save needs class form 'test:dragoon' version 7 for 'mm8:roster-0' on native class 4, "
        "and the loaded class pack defines it on native class 6");
    const auto nativeOnly = sessionClasses(false);
    selected.classForms = &nativeOnly;
    EXPECT_EQ(stagingRefusal(saved, selected),
        "MM8 save needs class form 'test:dragoon' version 7 for 'mm8:roster-0', and no loaded class pack defines it");
    selected.classForms = nullptr;
    EXPECT_EQ(stagingRefusal(saved, selected),
        "MM8 save needs class form 'test:dragoon' version 7 for 'mm8:roster-0', and no class definition provider is loaded");
}

#ifndef _WIN32
class ClassSessionTestProfile {
 public:
    ClassSessionTestProfile() {
        std::string pattern = (std::filesystem::temp_directory_path() / "mm8-class-session-XXXXXX").string();
        if (!::mkdtemp(pattern.data()))
            throw std::runtime_error("Cannot create class session test profile");
        root = pattern;
    }
    ~ClassSessionTestProfile() {
        std::error_code error;
        std::filesystem::remove_all(root, error);
    }
    std::filesystem::path root;
};

static std::string classSessionFileBytes(const std::filesystem::path &file) {
    std::ifstream input(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

UNIT_TEST(MM8ExtendedSession, AdditionalAdmissionRunsAfterStagingAndItsRefusalCannotSelectAnOlderBackup) {
    ExtendedSessionFixture fixture;
    auto resources = fixture.resources();
    const auto native = packetBytes(captureMM8FreshSession(fixture.source(), resources));
    ClassSessionTestProfile profile;
    for (int i = 0; i < 2; ++i)
        mm8::writeSessionFile(GameTitle::MM8, profile.root, "save000.mm8",
            std::span(reinterpret_cast<const uint8_t *>(native.data()), native.size()), resources);
    int calls = 0;
    const auto accept = [&](const MM8StagedSession &staged) {
        ++calls;
        EXPECT_EQ(staged.party().pCharacters.rosterSize(), 52);
    };
    const auto selected = mm8::readSessionFile(GameTitle::MM8, profile.root, "save000.mm8", resources, accept);
    ASSERT_TRUE(selected);
    EXPECT_FALSE(selected->fromBackup);
    EXPECT_EQ(calls, 1);
    const auto refuse = [&](const MM8StagedSession &) {
        ++calls;
        throw mm8::SessionCompatibilityError("Selected provider cannot render this retained body");
    };
    EXPECT_THROW(mm8::readSessionFile(GameTitle::MM8, profile.root, "save000.mm8", resources, refuse), mm8::SessionCompatibilityError);
    EXPECT_EQ(calls, 2); // Refused primary only. The equally valid backup is not consulted.
    EXPECT_EQ(classSessionFileBytes(profile.root / "saves/save000.mm8"), native);
    EXPECT_EQ(classSessionFileBytes(profile.root / "saves/save000.mm8.bak"), native);
    {
        std::ofstream output(profile.root / "saves/save000.mm8", std::ios::binary | std::ios::trunc);
        output << "broken";
    }
    const auto recovered = mm8::readSessionFile(GameTitle::MM8, profile.root, "save000.mm8", resources, accept);
    ASSERT_TRUE(recovered);
    EXPECT_TRUE(recovered->fromBackup);
    EXPECT_EQ(calls, 3); // A malformed primary never reaches the additional admission callback.
    EXPECT_EQ(classSessionFileBytes(profile.root / "saves/save000.mm8"), "broken");
    EXPECT_EQ(classSessionFileBytes(profile.root / "saves/save000.mm8.bak"), native);
}

UNIT_TEST(MM8ExtendedSession, CompatibleVersionRewritesTheSlotOnlyOnSaveAndARefusedPrimaryKeepsItsOlderBackup) {
    // A save made with an earlier recruit version keeps its bytes until the next save, which keeps them as the backup.
    ExtendedSessionFixture fixture;
    const auto saved = packetBytes(captureMM8FreshSession(fixture.source(), fixture.resources()));
    ClassSessionTestProfile profile;
    const auto write = [&](const std::string &bytes, const MM8SessionResources &selected) {
        mm8::writeSessionFile(GameTitle::MM8, profile.root, "save000.mm8",
            std::span(reinterpret_cast<const uint8_t *>(bytes.data()), bytes.size()), selected);
    };
    write(saved, fixture.resources());
    const auto primary = profile.root / "saves/save000.mm8";
    const auto backup = profile.root / "saves/save000.mm8.bak";
    const auto upgraded = catalog(fixture.context, false, 4, {3});
    const auto loaded = mm8::readSessionFile(GameTitle::MM8, profile.root, "save000.mm8", fixture.resources(&upgraded));
    ASSERT_TRUE(loaded);
    EXPECT_FALSE(loaded->fromBackup);
    EXPECT_EQ(loaded->session->party().pCharacters.mm8BindingForRoster(50).definitionVersion, 4u);
    EXPECT_EQ(classSessionFileBytes(primary), saved);
    EXPECT_FALSE(std::filesystem::exists(backup));
    const auto resaved = packetBytes(loaded->session->originalPacket());
    write(resaved, fixture.resources(&upgraded));
    EXPECT_EQ(classSessionFileBytes(primary), resaved);
    EXPECT_EQ(classSessionFileBytes(backup), saved);
    const auto onlyFirst = catalog(fixture.context, false, 5, {3}); // Accepts the backup's version but not the primary's.
    EXPECT_THROW(mm8::readSessionFile(GameTitle::MM8, profile.root, "save000.mm8", fixture.resources(&onlyFirst)), mm8::SessionCompatibilityError);
    EXPECT_THROW(write(saved, fixture.resources(&onlyFirst)), mm8::SessionCompatibilityError);
    EXPECT_EQ(classSessionFileBytes(primary), resaved);
    EXPECT_EQ(classSessionFileBytes(backup), saved);
}

UNIT_TEST(MM8ExtendedSession, MissingClassOrFutureRequiredCapabilitiesNeverSubstituteTheOlderNativeBackup) {
    ExtendedSessionFixture fixture;
    const auto classes = sessionClasses();
    auto resources = fixture.resources();
    resources.classForms = &classes;
    const auto nativePacket = captureMM8FreshSession(fixture.source(), resources);
    const auto nativeBytes = packetBytes(nativePacket);
    ClassSessionTestProfile profile;
    const auto write = [&](const std::string &bytes, const MM8SessionResources &selected) {
        mm8::writeSessionFile(GameTitle::MM8, profile.root, "save000.mm8",
            std::span(reinterpret_cast<const uint8_t *>(bytes.data()), bytes.size()), selected);
    };
    write(nativeBytes, resources);
    assignSessionForms(&fixture);
    const auto packet = captureMM8FreshSession(fixture.source(), resources);
    const auto savedBytes = packetBytes(packet);
    write(savedBytes, resources);
    const auto primary = profile.root / "saves/save000.mm8";
    const auto backup = profile.root / "saves/save000.mm8.bak";
    EXPECT_EQ(classSessionFileBytes(backup), nativeBytes);
    const auto nativeClasses = sessionClasses(false);
    const auto wrongVersion = sessionClasses(true, 8);
    const auto wrongShadow = sessionClasses(true, 7, 6);
    for (const auto *provider : std::array<const mm8::ClassFormCatalog *, 4>{nullptr, &nativeClasses, &wrongVersion, &wrongShadow}) {
        auto incompatible = resources;
        incompatible.classForms = provider;
        EXPECT_THROW(mm8::readSessionFile(GameTitle::MM8, profile.root, "save000.mm8", incompatible), mm8::SessionCompatibilityError);
        EXPECT_THROW(write(savedBytes, incompatible), mm8::SessionCompatibilityError);
        EXPECT_EQ(classSessionFileBytes(primary), savedBytes);
        EXPECT_EQ(classSessionFileBytes(backup), nativeBytes);
    }
    const auto replacePrimary = [&](const MM8SaveEnvelope &changed) {
        const auto bytes = packetBytes(changed);
        std::ofstream output(primary, std::ios::binary | std::ios::trunc);
        output.write(bytes.data(), bytes.size());
        output.close();
        return bytes;
    };
    for (int futureLayout = 0; futureLayout < 6; ++futureLayout) {
        MM8SaveEnvelope future;
        deserialize(Blob::fromString(savedBytes), &future);
        if (futureLayout == 1 || futureLayout >= 4) {
            std::string owner(future.read(MM8_CLASS_FORM_STATE_ENTRY).str());
            owner[4] = 2;
            if (futureLayout == 4)
                owner.resize(12);
            if (futureLayout == 5)
                owner.resize(1024 * 1024 + 1, 'x');
            future.upsert(MM8_CLASS_FORM_STATE_ENTRY, Blob::fromString(std::move(owner)));
        } else {
            std::string schema(future.read(MM8_SESSION_SCHEMA_ENTRY).str());
            if (futureLayout == 0) {
                schema[13] |= 1; // Collection/storage now own bits6/7. Bit8 still requires a future reader.
            } else {
                schema[4] = 2;
                schema.resize(futureLayout == 2 ? 12 : 4096, 'x');
            }
            future.upsert(MM8_SESSION_SCHEMA_ENTRY, Blob::fromString(std::move(schema)));
        }
        future.upsert(MM8_SESSION_RNG_ENTRY, Blob::fromString("unknown future RNG encoding"));
        const auto futureBytes = replacePrimary(future);
        EXPECT_THROW(mm8::readSessionFile(GameTitle::MM8, profile.root, "save000.mm8", resources), mm8::SessionCompatibilityError);
        EXPECT_EQ(classSessionFileBytes(primary), futureBytes);
        EXPECT_EQ(classSessionFileBytes(backup), nativeBytes);
    }
    MM8SaveEnvelope corrupt;
    deserialize(Blob::fromString(savedBytes), &corrupt);
    std::string malformed(corrupt.read(MM8_CLASS_FORM_STATE_ENTRY).str());
    malformed.push_back('x');
    corrupt.upsert(MM8_CLASS_FORM_STATE_ENTRY, Blob::fromString(std::move(malformed)));
    const auto corruptBytes = replacePrimary(corrupt);
    const auto recovered = mm8::readSessionFile(GameTitle::MM8, profile.root, "save000.mm8", resources);
    ASSERT_TRUE(recovered);
    EXPECT_TRUE(recovered->fromBackup);
    EXPECT_FALSE(readMM8SessionOwnerFeatures(recovered->session->originalPacket()).requiresClassForms);
    EXPECT_EQ(classSessionFileBytes(primary), corruptBytes);
    EXPECT_EQ(classSessionFileBytes(backup), nativeBytes);
}
#endif

UNIT_TEST(MM8ExtendedSession, AdmissionAppendsSelectedClassDefaultsAndPreservesEveryExistingSavedForm) {
    for (bool oldClassOwner : {false, true}) {
        ExtendedSessionFixture fixture(oldClassOwner);
        const auto classes = sessionClasses();
        auto resources = fixture.resources();
        resources.classForms = &classes;
        if (oldClassOwner)
            assignSessionForms(&fixture);
        const auto packet = captureMM8FreshSession(fixture.source(), resources);
        const MM8StagedSession loaded(Blob::fromString(packetBytes(packet)), resources);
        fixture.party = std::make_unique<Party>(loaded.party());
        beginMM8ImportedSessionBacking(*fixture.party, loaded);
        auto definitions = fixture.definitions.definitions();
        definitions[0].classForm = mm8::ClassFormRef{"test:dragoon", 7};
        definitions[0].name = "Changed current recruit default";
        auto instances = fixture.definitions.instances();
        instances.push_back({"test:new", "test:knight", 3});
        auto selectedRules = rules();
        selectedRules.classForms = classes;
        const mm8::CustomRecruitCatalog selected(definitions, instances, fixture.context, selectedRules);
        resources.customRecruits = &selected;
        auto plan = prepareMM8RosterAdmission(fixture.source(), resources, std::array<std::string, 1>{"test:new"});
        const auto &expanded = plan.checkpoint().party().pCharacters;
        EXPECT_TRUE(readMM8SessionOwnerFeatures(plan.checkpoint().originalPacket()).requiresClassForms);
        ASSERT_EQ(expanded.rosterSize(), fixture.party->pCharacters.rosterSize() + 1);
        for (size_t index = 0; index < fixture.party->pCharacters.rosterSize(); ++index) {
            EXPECT_EQ(expanded.rosterAt(index).classType, fixture.party->pCharacters.rosterAt(index).classType);
            EXPECT_EQ(expanded.rosterAt(index).mm8ClassForm, fixture.party->pCharacters.rosterAt(index).mm8ClassForm);
            EXPECT_EQ(expanded.rosterAt(index).health, fixture.party->pCharacters.rosterAt(index).health);
        }
        EXPECT_EQ(expanded.rosterAt(expanded.rosterSize() - 1).mm8ClassForm, definitions[0].classForm);
        EXPECT_EQ(expanded.rosterAt(expanded.rosterSize() - 1).classType, CLASS_MM8_KNIGHT);
        EXPECT_NO_THROW(plan.validate(fixture.source(), resources));
        fixture.party->pCharacters.rosterAt(0).mm8ClassForm = mm8::ClassFormRef{"test:dragoon", 8};
        EXPECT_THROW(plan.validate(fixture.source(), resources), Exception);
        EXPECT_EQ(packetBytes(*retainMM8SessionPacket(*fixture.party)), packetBytes(packet));
    }
}

static void assignSessionAppearances(ExtendedSessionFixture *fixture) {
    auto &first = fixture->party->pCharacters.rosterAt(0);
    first.uCurrentFace = 8;
    first.uPrevFace = 4;
    first.mm8Appearance = mm8test::appearanceChoice(true);
    first.mm8PreviousAppearance = mm8test::appearanceChoice();
    auto &inactive = fixture->party->pCharacters.rosterAt(51);
    inactive.uCurrentFace = 4;
    inactive.uPrevFace = 8;
    inactive.mm8Appearance = mm8test::appearanceChoice();
    inactive.mm8PreviousAppearance = mm8test::appearanceChoice(true);
}

UNIT_TEST(MM8ExtendedSession, CompleteAppearanceOwnerRestoresActiveInactiveAndPreviousChoicesAlongsideClasses) {
    ExtendedSessionFixture fixture;
    const auto classes = sessionClasses();
    const auto appearances = mm8test::appearances();
    auto resources = fixture.resources();
    resources.classForms = &classes;
    resources.appearances = &appearances;
    const auto baseline = captureMM8FreshSession(fixture.source(), resources);
    EXPECT_FALSE(readMM8SessionOwnerFeatures(baseline).requiresAppearances);
    assignSessionForms(&fixture);
    assignSessionAppearances(&fixture);
    const auto packet = captureMM8FreshSession(fixture.source(), resources);
    EXPECT_TRUE(readMM8SessionOwnerFeatures(packet).requiresAppearances);
    EXPECT_TRUE(readMM8SessionOwnerFeatures(packet).requiresClassForms);
    MM8AppearanceState state;
    decodeMM8AppearanceState(packet.read(MM8_APPEARANCE_STATE_ENTRY), GameTitle::MM8, &state);
    EXPECT_EQ(state.characters.size(), 52u);
    const MM8StagedSession loaded(Blob::fromString(packetBytes(packet)), resources);
    for (int index : {0, 51}) {
        const auto &saved = loaded.party().pCharacters.rosterAt(index);
        const auto &original = fixture.party->pCharacters.rosterAt(index);
        EXPECT_EQ(saved.mm8Appearance, original.mm8Appearance);
        EXPECT_EQ(saved.mm8PreviousAppearance, original.mm8PreviousAppearance);
        EXPECT_EQ(saved.mm8ClassForm, original.mm8ClassForm);
        EXPECT_EQ(saved.uCurrentFace, original.uCurrentFace);
        EXPECT_EQ(saved.uPrevFace, original.uPrevFace);
    }
    EXPECT_NO_THROW(retainMM8NewSessionBacking(*fixture.party)); // Detached capture/load did not mint live provenance.
}

UNIT_TEST(MM8ExtendedSession, AppearanceOnlyOwnerRetainsOpaqueOwnersAndAnExplicitLaterNativeChoice) {
    ExtendedSessionFixture fixture;
    const auto appearances = mm8test::appearances();
    auto resources = fixture.resources();
    resources.appearances = &appearances;
    assignSessionAppearances(&fixture);
    auto packet = captureMM8FreshSession(fixture.source(), resources);
    EXPECT_FALSE(readMM8SessionOwnerFeatures(packet).requiresClassForms);
    packet.upsert("unknown.bin", Blob::fromString("independent opaque owner"));
    const MM8StagedSession loaded(Blob::fromString(packetBytes(packet)), resources);
    beginMM8ImportedSessionBacking(*fixture.party, loaded);
    fixture.party->pCharacters.rosterAt(0).health = 321;
    const auto resaved = captureMM8RetainedSession(fixture.source(), resources, packet);
    const MM8StagedSession next(Blob::fromString(packetBytes(resaved)), resources);
    EXPECT_EQ(next.party().pCharacters.rosterAt(0).health, 321);
    EXPECT_EQ(next.party().pCharacters.rosterAt(51).mm8PreviousAppearance, mm8test::appearanceChoice(true));
    EXPECT_EQ(resaved.read("unknown.bin").str(), "independent opaque owner");
    for (auto &character : fixture.party->pCharacters.roster()) {
        character.mm8Appearance.reset();
        character.mm8PreviousAppearance.reset();
    }
    const auto converted = captureMM8RetainedSession(fixture.source(), resources, packet);
    EXPECT_TRUE(readMM8SessionOwnerFeatures(converted).requiresAppearances);
    auto nativeResources = resources;
    nativeResources.appearances = nullptr;
    const MM8StagedSession nativeAgain(Blob::fromString(packetBytes(converted)), nativeResources);
    EXPECT_FALSE(nativeAgain.party().pCharacters.rosterAt(0).mm8Appearance);
    EXPECT_FALSE(nativeAgain.party().pCharacters.rosterAt(51).mm8PreviousAppearance);
}

UNIT_TEST(MM8ExtendedSession, MissingOrChangedAppearanceAndModelProvidersRefuseBeforeReceiptPublication) {
    ExtendedSessionFixture fixture;
    const auto appearances = mm8test::appearances();
    auto resources = fixture.resources();
    resources.appearances = &appearances;
    assignSessionAppearances(&fixture);
    const auto packet = captureMM8FreshSession(fixture.source(), resources);
    auto missing = resources;
    missing.appearances = nullptr;
    EXPECT_THROW(MM8StagedSession(Blob::fromString(packetBytes(packet)), missing), mm8::SessionCompatibilityError);
    EXPECT_THROW(captureMM8FreshSession(fixture.source(), missing), mm8::SessionCompatibilityError);
    for (const auto &provider : std::array{mm8test::appearances(3, 3), mm8test::appearances(2, 4),
        mm8::AppearanceCatalog(GameTitle::MM8, {}, {}, {}, {})}) {
        auto selected = resources;
        selected.appearances = &provider;
        EXPECT_THROW(MM8StagedSession(Blob::fromString(packetBytes(packet)), selected), mm8::SessionCompatibilityError);
    }
    const MM8StagedSession loaded(Blob::fromString(packetBytes(packet)), resources);
    auto wrong = std::make_unique<Party>(loaded.party());
    wrong->pCharacters.rosterAt(51).mm8PreviousAppearance.reset();
    EXPECT_THROW(beginMM8ImportedSessionBacking(*wrong, loaded), Exception);
    MM8SessionBackingCommit proposal(*fixture.party, loaded);
    fixture.party->pCharacters.rosterAt(51).mm8PreviousAppearance->model.version = 4;
    EXPECT_FALSE(proposal.commit());
    EXPECT_NO_THROW(retainMM8NewSessionBacking(*fixture.party));
}

UNIT_TEST(MM8ExtendedSession, CompatibleAppearanceAndModelVersionsLoadSavedChoicesAsTheLoadedVersions) {
    // A save made with earlier appearance and model versions loads when the loaded ones list those versions as compatible.
    ExtendedSessionFixture fixture;
    const auto appearances = mm8test::appearances();
    auto resources = fixture.resources();
    resources.appearances = &appearances;
    assignSessionAppearances(&fixture);
    const auto saved = packetBytes(captureMM8FreshSession(fixture.source(), resources));
    const auto upgraded = mm8test::appearances(3, 4, {2}, {3});
    auto selected = resources;
    selected.appearances = &upgraded;
    const MM8StagedSession loaded(Blob::fromString(saved), selected);
    for (auto [index, second] : {std::pair{0, true}, std::pair{51, false}}) {
        const auto &character = loaded.party().pCharacters.rosterAt(index);
        const auto &original = fixture.party->pCharacters.rosterAt(index);
        EXPECT_EQ(character.mm8Appearance, mm8test::appearanceChoice(second, 3, 4));
        EXPECT_EQ(character.mm8PreviousAppearance, mm8test::appearanceChoice(!second, 3, 4));
        EXPECT_EQ(character.uCurrentFace, original.uCurrentFace);
        EXPECT_EQ(character.uPrevFace, original.uPrevFace);
        EXPECT_EQ(character.name, original.name);
        EXPECT_EQ(character.health, original.health);
    }
    EXPECT_FALSE(loaded.party().pCharacters.rosterAt(1).mm8Appearance);
    MM8AppearanceState state;
    decodeMM8AppearanceState(loaded.originalPacket().read(MM8_APPEARANCE_STATE_ENTRY), GameTitle::MM8, &state);
    const auto row = std::ranges::find(state.characters, "test:alpha", &MM8AppearanceBinding::instanceId);
    ASSERT_NE(row, state.characters.end());
    EXPECT_EQ(row->current.selection, mm8test::appearanceChoice(false, 3, 4));
    EXPECT_EQ(row->previous.selection, mm8test::appearanceChoice(true, 3, 4));
    const auto migrated = packetBytes(loaded.originalPacket());
    EXPECT_NE(migrated, saved);
    EXPECT_EQ(packetBytes(MM8StagedSession(Blob::fromString(saved), selected).originalPacket()), migrated);
    EXPECT_EQ(packetBytes(MM8StagedSession(Blob::fromString(migrated), selected).originalPacket()), migrated);
    const auto skippedAppearance = mm8test::appearances(4, 4, {3}, {3});
    selected.appearances = &skippedAppearance;
    EXPECT_EQ(stagingRefusal(saved, selected), "MM8 save needs appearance 'test:face-b' version 2 for 'mm8:roster-0'. "
        "The loaded appearance pack has version 4, which does not accept saves made with version 2");
    const auto skippedModel = mm8test::appearances(3, 5, {2}, {4});
    selected.appearances = &skippedModel;
    EXPECT_EQ(stagingRefusal(saved, selected), "MM8 save needs appearance model 'test:rig' version 3 for 'mm8:roster-0'. "
        "The loaded appearance pack has version 5, which does not accept saves made with version 3");
    const auto migratedModelSkipped = mm8test::appearances(3, 5, {2}, {3});
    selected.appearances = &migratedModelSkipped;
    EXPECT_EQ(stagingRefusal(migrated, selected), "MM8 save needs appearance model 'test:rig' version 4 for 'mm8:roster-0'. "
        "The loaded appearance pack has version 5, which does not accept saves made with version 4");
    const mm8::AppearanceCatalog empty(GameTitle::MM8, {}, {}, {}, {});
    selected.appearances = &empty;
    EXPECT_EQ(stagingRefusal(saved, selected),
        "MM8 save needs appearance 'test:face-b' version 2 for 'mm8:roster-0', and no loaded appearance pack defines it");
    selected.appearances = nullptr;
    EXPECT_EQ(stagingRefusal(saved, selected),
        "MM8 save needs appearance 'test:face-b' version 2 for 'mm8:roster-0', and no appearance/model provider is loaded");
}

UNIT_TEST(MM8ExtendedSession, MalformedSavedAppearanceBodiesRefuseBeforeMissingProviderCompatibility) {
    ExtendedSessionFixture fixture;
    const auto appearances = mm8test::appearances();
    auto resources = fixture.resources();
    resources.appearances = &appearances;
    assignSessionAppearances(&fixture);
    const auto packet = captureMM8FreshSession(fixture.source(), resources);
    for (int defect = 0; defect < 3; ++defect) {
        MM8SaveEnvelope malformed;
        deserialize(Blob::fromString(packetBytes(packet)), &malformed);
        MM8AppearanceState state;
        decodeMM8AppearanceState(malformed.read(MM8_APPEARANCE_STATE_ENTRY), GameTitle::MM8, &state);
        if (defect == 0) state.characters.pop_back();
        if (defect == 1) state.characters[0].current.nativeShadow ^= 1;
        if (defect == 2) state.characters[0].previous.nativeShadow ^= 1;
        Blob bytes;
        encodeMM8AppearanceState(state, GameTitle::MM8, &bytes);
        malformed.upsert(std::string(MM8_APPEARANCE_STATE_ENTRY), std::move(bytes));
        auto missing = resources;
        missing.appearances = nullptr;
        try {
            MM8StagedSession rejected(Blob::fromString(packetBytes(malformed)), missing);
            FAIL() << "Malformed appearance/body agreement was admitted";
        } catch (const mm8::SessionCompatibilityError &) {
            FAIL() << "Malformed saved data was misclassified as a missing provider";
        } catch (const Exception &) {
            SUCCEED();
        }
        EXPECT_NO_THROW(retainMM8NewSessionBacking(*fixture.party));
    }
}

UNIT_TEST(MM8ExtendedSession, PreparedCharacterCaptureRefusesChangedPreviousOrCurrentModelIdentity) {
    ExtendedSessionFixture fixture;
    const auto appearances = mm8test::appearances();
    assignSessionAppearances(&fixture);
    for (bool previous : {false, true}) {
        auto view = prepareMM8CharacterCapture(*fixture.party, nullptr, &appearances);
        auto &character = fixture.party->pCharacters.rosterAt(51);
        auto &choice = previous ? character.mm8PreviousAppearance : character.mm8Appearance;
        ++choice->model.version;
        EXPECT_THROW(view->requireSource(*fixture.party), Exception);
        --choice->model.version;
        EXPECT_NO_THROW(view->requireSource(*fixture.party));
    }
}

#ifndef _WIN32
UNIT_TEST(MM8ExtendedSession, OrdinaryAppearanceFilesRetainBothChoicesAndNeverDowngradeToTheNativeBackup) {
    ExtendedSessionFixture fixture;
    const auto appearances = mm8test::appearances();
    auto resources = fixture.resources();
    resources.appearances = &appearances;
    const auto nativePacket = captureMM8FreshSession(fixture.source(), resources);
    const auto nativeBytes = packetBytes(nativePacket);
    ClassSessionTestProfile profile;
    const auto write = [&](const std::string &bytes, const MM8SessionResources &selected) {
        mm8::writeSessionFile(GameTitle::MM8, profile.root, "save000.mm8",
            std::span(reinterpret_cast<const uint8_t *>(bytes.data()), bytes.size()), selected);
    };
    write(nativeBytes, resources);
    assignSessionAppearances(&fixture);
    const auto packet = captureMM8FreshSession(fixture.source(), resources);
    const auto requiredBytes = packetBytes(packet);
    write(requiredBytes, resources);
    const auto primary = profile.root / "saves/save000.mm8";
    const auto backup = profile.root / "saves/save000.mm8.bak";
    EXPECT_EQ(classSessionFileBytes(backup), nativeBytes);
    const auto changedModel = mm8test::appearances(2, 4);
    for (const auto *provider : std::array<const mm8::AppearanceCatalog *, 2>{nullptr, &changedModel}) {
        auto incompatible = resources;
        incompatible.appearances = provider;
        EXPECT_THROW(mm8::readSessionFile(GameTitle::MM8, profile.root, "save000.mm8", incompatible), mm8::SessionCompatibilityError);
        EXPECT_THROW(write(requiredBytes, incompatible), mm8::SessionCompatibilityError);
        EXPECT_EQ(classSessionFileBytes(primary), requiredBytes);
        EXPECT_EQ(classSessionFileBytes(backup), nativeBytes);
    }
    auto loaded = mm8::readSessionFile(GameTitle::MM8, profile.root, "save000.mm8", resources);
    ASSERT_TRUE(loaded);
    EXPECT_FALSE(loaded->fromBackup);
    EXPECT_EQ(loaded->session->party().pCharacters.rosterAt(51).mm8PreviousAppearance, mm8test::appearanceChoice(true));
    beginMM8ImportedSessionBacking(*fixture.party, *loaded->session);
    fixture.party->pCharacters.rosterAt(0).health = 321;
    const auto resaved = captureMM8RetainedSession(fixture.source(), resources, loaded->session->originalPacket());
    write(packetBytes(resaved), resources);
    auto retained = mm8::readSessionFile(GameTitle::MM8, profile.root, "save000.mm8", resources);
    ASSERT_TRUE(retained);
    EXPECT_FALSE(retained->fromBackup);
    EXPECT_EQ(retained->session->party().pCharacters.rosterAt(0).health, 321);
    EXPECT_EQ(retained->session->party().pCharacters.rosterAt(0).mm8Appearance, mm8test::appearanceChoice(true));
    EXPECT_EQ(retained->session->party().pCharacters.rosterAt(51).mm8PreviousAppearance, mm8test::appearanceChoice(true));
    EXPECT_EQ(classSessionFileBytes(backup), requiredBytes);
}

UNIT_TEST(MM8ExtendedSession, CompatibleClassAndAppearanceVersionsRewriteTheSlotOnlyOnSaveAndNeverSubstituteTheBackup) {
    // A save made with earlier class and appearance versions keeps its bytes until the next save, which keeps them as the backup.
    ExtendedSessionFixture fixture;
    const auto classes = sessionClasses();
    const auto appearances = mm8test::appearances();
    auto resources = fixture.resources();
    resources.classForms = &classes;
    resources.appearances = &appearances;
    assignSessionForms(&fixture);
    assignSessionAppearances(&fixture);
    const auto saved = packetBytes(captureMM8FreshSession(fixture.source(), resources));
    ClassSessionTestProfile profile;
    const auto write = [&](const std::string &bytes, const MM8SessionResources &selected) {
        mm8::writeSessionFile(GameTitle::MM8, profile.root, "save000.mm8",
            std::span(reinterpret_cast<const uint8_t *>(bytes.data()), bytes.size()), selected);
    };
    write(saved, resources);
    const auto primary = profile.root / "saves/save000.mm8";
    const auto backup = profile.root / "saves/save000.mm8.bak";
    const auto upgradedClasses = sessionClasses(true, 8, 4, {7});
    const auto upgradedAppearances = mm8test::appearances(3, 4, {2}, {3});
    auto upgraded = resources;
    upgraded.classForms = &upgradedClasses;
    upgraded.appearances = &upgradedAppearances;
    const auto loaded = mm8::readSessionFile(GameTitle::MM8, profile.root, "save000.mm8", upgraded);
    ASSERT_TRUE(loaded);
    EXPECT_FALSE(loaded->fromBackup);
    EXPECT_EQ(loaded->session->party().pCharacters.rosterAt(51).mm8ClassForm, (mm8::ClassFormRef{"test:elder-dragoon", 8}));
    EXPECT_EQ(loaded->session->party().pCharacters.rosterAt(51).mm8Appearance, mm8test::appearanceChoice(false, 3, 4));
    EXPECT_EQ(classSessionFileBytes(primary), saved);
    EXPECT_FALSE(std::filesystem::exists(backup));
    const auto resaved = packetBytes(loaded->session->originalPacket());
    write(resaved, upgraded);
    EXPECT_EQ(classSessionFileBytes(primary), resaved);
    EXPECT_EQ(classSessionFileBytes(backup), saved);
    const auto onlyFirstClasses = sessionClasses(true, 9, 4, {7}); // Accepts the backup's version but not the primary's.
    const auto onlyFirstAppearances = mm8test::appearances(4, 5, {2}, {3});
    for (const auto &[classForms, looks] : {std::pair{&onlyFirstClasses, &upgradedAppearances}, std::pair{&upgradedClasses, &onlyFirstAppearances}}) {
        auto selected = resources;
        selected.classForms = classForms;
        selected.appearances = looks;
        EXPECT_THROW(mm8::readSessionFile(GameTitle::MM8, profile.root, "save000.mm8", selected), mm8::SessionCompatibilityError);
        EXPECT_THROW(write(saved, selected), mm8::SessionCompatibilityError);
        EXPECT_EQ(classSessionFileBytes(primary), resaved);
        EXPECT_EQ(classSessionFileBytes(backup), saved);
    }
}
#endif

class MM8ThresholdPreviewLoader : public ImageLoader {
 public:
    MM8ThresholdPreviewLoader() : ImageLoader(nullptr, "synthetic-capacity-preview") {}
    virtual RgbaImage loadRgba() override { return RgbaImage::solid(Color(19, 67, 211), Sizei(92, 68)); }
    virtual Sizei loadSize() override { return Sizei(92, 68); }
};

UNIT_TEST(MM8ExtendedSession, RemovingTheLastBeaconPreviewClearsTheLargeEnvelopeRequirementAtThreeHundred) {
    ExtendedSessionFixture fixture(false);
    const auto resources = fixture.resources();
    const auto expiry = Time::fromHours(12);
    LloydBeacon beacon;
    beacon.uBeaconTime = expiry;
    beacon._partyPos = Vec3f(1, -2, 3);
    beacon._partyViewYaw = -42;
    beacon._partyViewPitch = 17;
    beacon.mapId = static_cast<MapId>(1);
    beacon.unknown = 0xBEEF;
    beacon.image = GraphicsImage::Create(std::make_unique<MM8ThresholdPreviewLoader>());
    fixture.party->pCharacters.rosterAt(49).vBeacons[4] = std::move(beacon);
    auto packet = captureMM8FreshSession(fixture.source(), resources);
    ASSERT_FALSE(readMM8SessionOwnerFeatures(packet).requiresLargeEnvelope);
    ASSERT_GT(packet.read("lloyd494.pcx").size(), 0);

    // These unknown owners are a declared envelope fixture, not fabricated maps or acquired campaign state.
    std::vector<std::pair<std::string, std::string>> opaqueOwners;
    while (packet.entries().size() < 301) {
        const std::string name = "x" + std::to_string(packet.entries().size()) + ".bin";
        const std::string bytes = std::string("opaque\0tail", 11) + name;
        packet.upsert(name, Blob::fromString(bytes), MM8SaveOutputPolicy::PORT_SESSION);
        opaqueOwners.emplace_back(name, bytes);
    }
    packet.upsert(MM8_SESSION_SCHEMA_ENTRY,
        makeMM8SessionSchema(GameTitle::MM8, false, false, false, false, true), MM8SaveOutputPolicy::PORT_SESSION);
    ASSERT_EQ(packet.entries().size(), 301);
    ASSERT_TRUE(readMM8SessionOwnerFeatures(packet).requiresLargeEnvelope);
    const MM8StagedSession loaded(Blob::fromString(packetBytes(packet)), resources);
    fixture.party = std::make_unique<Party>(loaded.party());
    beginMM8ImportedSessionBacking(*fixture.party, loaded);
    auto &owner = fixture.party->pCharacters.rosterAt(49);
    ASSERT_TRUE(owner.vBeacons[4]);
    EXPECT_EQ(owner.vBeacons[4]->image->rgba().pixels().front(), Color(19, 67, 211));
    // Exercise the explicit production cleanup transaction without moving the fixture's Party clock.
    owner.cleanupMM8Beacons(Time::fromTicks(expiry.ticks() + 1));
    ASSERT_FALSE(owner.vBeacons[4]);
    EXPECT_TRUE(std::ranges::all_of(owner.mm8BeaconBacking[4], [](std::byte value) { return value == std::byte{}; }));

    const auto shrunk = captureMM8RetainedSession(fixture.source(), resources, loaded.originalPacket());
    ASSERT_EQ(shrunk.entries().size(), 300);
    EXPECT_FALSE(readMM8SessionOwnerFeatures(shrunk).requiresLargeEnvelope);
    EXPECT_THROW(shrunk.read("lloyd494.pcx"), Exception);
    for (const auto &[name, bytes] : opaqueOwners)
        EXPECT_EQ(shrunk.read(name).str(), bytes);
    for (const auto &entry : packet.entries()) {
        if (entry.name == "party.bin" || entry.name == MM8_SESSION_SCHEMA_ENTRY || entry.name == "lloyd494.pcx")
            continue;
        EXPECT_EQ(shrunk.read(entry.name).str(), packet.read(entry.name).str());
    }
    // Independently clear the serialized native slot and require all remaining Party bytes to survive exactly.
    MM8PartyRecord expectedParty(packet.read("party.bin"));
    auto expectedOwner = expectedParty.character(49);
    auto expectedBeacons = readMM8CharacterBeacons(expectedOwner);
    expectedBeacons.beacons[4] = {};
    replaceMM8CharacterBeacons(expectedBeacons, &expectedOwner);
    expectedParty.replaceCharacter(49, expectedOwner);
    Blob expectedPartyBytes;
    serialize(expectedParty, &expectedPartyBytes);
    EXPECT_EQ(shrunk.read("party.bin").str(), expectedPartyBytes.str());
    const MM8StagedSession reloaded(Blob::fromString(packetBytes(shrunk)), resources);
    EXPECT_FALSE(reloaded.party().pCharacters.rosterAt(49).vBeacons[4]);
    EXPECT_FALSE(readMM8SessionOwnerFeatures(reloaded.originalPacket()).requiresLargeEnvelope);
}

UNIT_TEST(MM8ExtendedSession, BoonAlternateMetadataRetainsIdentityAndRejectsTypedShadowMismatchesAtomically) {
    ExtendedSessionFixture fixture;
    const auto resources = fixture.resources();
    for (PartyBuff key : {PARTY_BUFF_FEATHER_FALL, PARTY_BUFF_WIZARD_EYE}) {
        auto &buff = fixture.party->pPartyBuffs[key];
        buff = SpellBuff();
        buff.expireTime = Time::fromHours(12);
        buff.skillMastery = MASTERY_EXPERT;
        buff.overlayId = 52;
        buff.isGM = true;
    }
    auto packet = captureMM8FreshSession(fixture.source(), resources);
    packet.upsert("future.bin", Blob::fromString("unowned-canary"));
    const MM8PartyRecord native(packet.read("party.bin"));
    const auto fields = readMM8PartyBuffs(native);
    EXPECT_EQ(fields.buffs[5].overlayId, 0);
    EXPECT_EQ(fields.buffs[19].overlayId, 0);
    EXPECT_EQ(fields.buffs[5].flags, 1);
    EXPECT_EQ(fields.buffs[19].flags, 1);
    MM8ExtendedRoster extra;
    decodeMM8ExtendedRoster(packet.read(MM8_EXTENDED_ROSTER_ENTRY), GameTitle::MM8, &extra);
    EXPECT_EQ(extra.partyBuffs[5].overlayInstanceId, "test:alpha");
    EXPECT_EQ(extra.partyBuffs[19].overlayInstanceId, "test:alpha");
    EXPECT_TRUE(extra.partyBuffs[5].powerInstanceId.empty());
    auto retained = std::make_unique<MM8StagedSession>(Blob::fromString(packetBytes(packet)), resources);
    const auto pointer = retained.get();
    for (PartyBuff key : {PARTY_BUFF_FEATHER_FALL, PARTY_BUFF_WIZARD_EYE})
        EXPECT_EQ(retained->party().pPartyBuffs[key].overlayId, 52);
    const std::vector<std::function<void(MM8PartyBuff *)>> changes = {
        [](auto *b) { b->expireTimeTicks = 0; }, [](auto *b) { b->power = 1; },
        [](auto *b) { b->mastery = 0; }, [](auto *b) { b->mastery = 1; },
        [](auto *b) { b->caster = 1; }, [](auto *b) { b->flags = 2; }, [](auto *b) { b->overlayId = 1; }
    };
    for (int slot : {5, 19}) {
        for (const auto &change : changes) {
            MM8SaveEnvelope invalid;
            deserialize(Blob::fromString(packetBytes(packet)), &invalid);
            MM8PartyRecord body(invalid.read("party.bin"));
            auto changed = readMM8PartyBuffs(body);
            change(&changed.buffs[slot]);
            replaceMM8PartyBuffs(changed, &body);
            Blob bytes;
            serialize(body, &bytes);
            invalid.upsert("party.bin", std::move(bytes));
            EXPECT_THROW(retained = std::make_unique<MM8StagedSession>(Blob::fromString(packetBytes(invalid)), resources), Exception);
            EXPECT_EQ(retained.get(), pointer);
            EXPECT_EQ(retained->originalPacket().read("future.bin").str(), "unowned-canary");
        }
    }
    fixture.party = std::make_unique<Party>(retained->party());
    beginMM8ImportedSessionBacking(*fixture.party, *retained);
    const auto again = captureMM8RetainedSession(fixture.source(), resources, retained->originalPacket());
    const MM8StagedSession loaded(Blob::fromString(packetBytes(again)), resources);
    EXPECT_EQ(loaded.party().pPartyBuffs[PARTY_BUFF_WIZARD_EYE].overlayId, 52);
    EXPECT_TRUE(loaded.party().pPartyBuffs[PARTY_BUFF_WIZARD_EYE].isGM);
    EXPECT_EQ(loaded.originalPacket().read("future.bin").str(), "unowned-canary");
}

UNIT_TEST(MM8ExtendedSession, DayProtectionAuxiliaryMasteriesRetainExclusiveSourceReceiptsAndOpaqueEntries) {
    for (Mastery mastery : {MASTERY_MASTER, MASTERY_GRANDMASTER}) {
        for (bool flag : {false, true}) {
            ExtendedSessionFixture fixture;
            const auto resources = fixture.resources();
            for (PartyBuff key : {PARTY_BUFF_FEATHER_FALL, PARTY_BUFF_WIZARD_EYE}) {
                auto &buff = fixture.party->pPartyBuffs[key];
                buff = SpellBuff();
                buff.expireTime = Time::fromHours(12);
                buff.skillMastery = mastery;
                buff.overlayId = 52;
                buff.isGM = flag;
            }
            auto packet = captureMM8FreshSession(fixture.source(), resources);
            packet.upsert("future.bin", Blob::fromString("day-protection-canary"));
            const MM8PartyRecord native(packet.read("party.bin"));
            const auto fields = readMM8PartyBuffs(native);
            MM8ExtendedRoster extra;
            decodeMM8ExtendedRoster(packet.read(MM8_EXTENDED_ROSTER_ENTRY), GameTitle::MM8, &extra);
            for (int slot : {5, 19}) {
                EXPECT_EQ(fields.buffs[slot].overlayId, 0);
                EXPECT_EQ(fields.buffs[slot].mastery, std::to_underlying(mastery));
                EXPECT_EQ(fields.buffs[slot].flags, flag);
                EXPECT_EQ(extra.partyBuffs[slot].overlayInstanceId, "test:alpha");
                EXPECT_TRUE(extra.partyBuffs[slot].powerInstanceId.empty());
            }
            const MM8StagedSession restored(Blob::fromString(packetBytes(packet)), resources);
            for (PartyBuff key : {PARTY_BUFF_FEATHER_FALL, PARTY_BUFF_WIZARD_EYE}) {
                const auto &buff = restored.party().pPartyBuffs[key];
                EXPECT_EQ(buff.overlayId, 52);
                EXPECT_EQ(buff.power, 0);
                EXPECT_EQ(buff.skillMastery, mastery);
                EXPECT_EQ(buff.caster, -1);
                EXPECT_EQ(buff.isGM, flag);
            }
            fixture.party = std::make_unique<Party>(restored.party());
            beginMM8ImportedSessionBacking(*fixture.party, restored);
            const auto again = captureMM8RetainedSession(fixture.source(), resources, restored.originalPacket());
            const MM8StagedSession loaded(Blob::fromString(packetBytes(again)), resources);
            EXPECT_EQ(loaded.party().pPartyBuffs[PARTY_BUFF_WIZARD_EYE].overlayId, 52);
            EXPECT_EQ(loaded.party().pPartyBuffs[PARTY_BUFF_WIZARD_EYE].skillMastery, mastery);
            EXPECT_EQ(loaded.party().pPartyBuffs[PARTY_BUFF_WIZARD_EYE].isGM, flag);
            EXPECT_EQ(loaded.originalPacket().read("future.bin").str(), "day-protection-canary");
        }
    }
}
