#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <limits>
#include <stdexcept>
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
#include "Engine/MM8/MM8RosterAdmission.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/Objects/Character.h"
#include "Engine/Party.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8ExtendedSession.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8ItemSnapshot.h"
#include "Engine/Snapshots/MM8MapEntityReferences.h"
#include "Engine/Snapshots/MM8MapDecode.h"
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

struct RosterAdmissionFixture {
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

    explicit RosterAdmissionFixture(bool extended = true) {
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

    ~RosterAdmissionFixture() { clearMM8SessionBacking(); }
    MM8SessionResources resources(const mm8::CustomRecruitCatalog *provider = nullptr) const {
        return {context.portraits, context.inventory, context.presentation, context.beacons, *npcContext, overlayContext,
                games, {}, {}, &entityContext, nullptr, provider ? provider : &definitions};
    }
    MM8FreshSessionSource source() const {
        return {*party, clock, overlays, *npcs, rng, deltas, globalEvents, localEvents, "fixture.blv", "Synthetic", dates};
    }
};

static MM8SaveEnvelope retainAdmissionFixture(RosterAdmissionFixture &fixture, const MM8SessionResources &resources) {
    auto packet = captureMM8FreshSession(fixture.source(), resources);
    const MM8StagedSession staged(Blob::fromString(packetBytes(packet)), resources);
    beginMM8ImportedSessionBacking(*fixture.party, staged);
    return packet;
}

static std::string characterBytes(const MM8CharacterRecord &body) {
    Blob bytes;
    serialize(body, &bytes);
    return std::string(bytes.str());
}

#ifndef _WIN32
class AdmissionTestProfile {
 public:
    AdmissionTestProfile() {
        std::string pattern = (std::filesystem::temp_directory_path() / "mm8-admission-XXXXXX").string();
        if (!::mkdtemp(pattern.data()))
            throw std::runtime_error("Cannot create admission test profile");
        root = pattern;
    }
    ~AdmissionTestProfile() {
        std::error_code error;
        std::filesystem::remove_all(root, error);
    }
    std::filesystem::path root;
};

static std::string readAdmissionBytes(const std::filesystem::path &file) {
    std::ifstream input(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

static void writeAdmissionPacket(const AdmissionTestProfile &profile, const MM8SaveEnvelope &packet, const MM8SessionResources &resources) {
    const auto bytes = packetBytes(packet);
    mm8::writeSessionFile(GameTitle::MM8, profile.root, "save000.mm8",
        std::span(reinterpret_cast<const uint8_t *>(bytes.data()), bytes.size()), resources);
}
#endif

UNIT_TEST(MM8RosterAdmission, NativeBankAppendsOnlySelectedStableIdsAndLeavesNativeCoreExact) {
    RosterAdmissionFixture fixture(false);
    const auto resources = fixture.resources();
    const auto original = retainAdmissionFixture(fixture, resources);
    const std::array<std::string, 1> requested = {"test:zulu"};
    auto plan = prepareMM8RosterAdmission(fixture.source(), resources, requested);
    EXPECT_EQ(fixture.party->pCharacters.rosterSize(), 50u);
    EXPECT_EQ(plan.checkpoint().party().pCharacters.rosterSize(), 51u);
    EXPECT_EQ(plan.checkpoint().party().pCharacters.mm8BindingForRoster(50).instanceId, "test:zulu");
    EXPECT_FALSE(plan.checkpoint().party().pCharacters.mm8RosterForInstance("test:alpha"));
    EXPECT_FALSE(plan.checkpoint().party().pCharacters.mm8FirstHirePaid(50));
    EXPECT_EQ(plan.checkpoint().originalPacket().read("party.bin").str(), original.read("party.bin").str());
    EXPECT_EQ(plan.checkpoint().party().pCharacters.rosterIdAt(0), 0u);
    plan.validate(fixture.source(), resources);
}

UNIT_TEST(MM8RosterAdmission, ExtendedBankRetainsOldBodiesRefsPaidAndOrderDespiteManifestInsertion) {
    RosterAdmissionFixture fixture;
    const auto provider = catalog(fixture.context, true);
    const auto resources = fixture.resources(&provider);
    const auto original = retainAdmissionFixture(fixture, resources);
    MM8ExtendedRoster oldRows;
    decodeMM8ExtendedRoster(original.read(MM8_EXTENDED_ROSTER_ENTRY), GameTitle::MM8, &oldRows);
    auto plan = prepareMM8RosterAdmission(fixture.source(), resources, std::array<std::string, 1>{"test:aaa-new"});
    const auto &proposed = plan.checkpoint().originalPacket();
    MM8ExtendedRoster rows;
    decodeMM8ExtendedRoster(proposed.read(MM8_EXTENDED_ROSTER_ENTRY), GameTitle::MM8, &rows);
    ASSERT_EQ(rows.characters.size(), 3u);
    for (size_t i = 0; i < 2; ++i) {
        EXPECT_EQ(rows.characters[i].binding.instanceId, oldRows.characters[i].binding.instanceId);
        EXPECT_EQ(characterBytes(rows.characters[i].body), characterBytes(oldRows.characters[i].body));
        EXPECT_EQ(rows.characters[i].beaconRgb, oldRows.characters[i].beaconRgb);
        EXPECT_EQ(rows.characters[i].firstHirePaid, oldRows.characters[i].firstHirePaid);
    }
    EXPECT_EQ(rows.characters[2].binding.instanceId, "test:aaa-new");
    EXPECT_EQ(rows.occupiedInstanceIds, oldRows.occupiedInstanceIds);
    EXPECT_EQ(rows.partyBuffs[std::to_underlying(PARTY_BUFF_FLY)].casterInstanceId, "test:alpha");
    EXPECT_EQ(rows.partyBuffs[std::to_underlying(PARTY_BUFF_WIZARD_EYE)].powerInstanceId, "test:zulu");
    EXPECT_EQ(rows.partyBuffs[std::to_underlying(PARTY_BUFF_TORCHLIGHT)].overlayInstanceId, "test:alpha");
    EXPECT_EQ(proposed.read("party.bin").str(), original.read("party.bin").str());
    EXPECT_EQ(fixture.party->pCharacters.rosterAt(51).vBeacons[4]->_partyPos.x, 1.5f);
#ifndef _WIN32
    AdmissionTestProfile profile;
    writeAdmissionPacket(profile, original, resources);
    fixture.party->pCharacters.rosterAt(51).vBeacons[4]->_partyPos.x = 1.75f; // Same encoded coordinate, newer live state.
    ASSERT_TRUE(plan.writeAndPublish(*fixture.party, fixture.source(), resources, profile.root, "save000.mm8"));
    EXPECT_EQ(fixture.party->pCharacters.rosterSize(), 53u);
    EXPECT_EQ(fixture.party->pCharacters.rosterIdAt(0), 50u);
    EXPECT_EQ(fixture.party->pCharacters.rosterAt(51).vBeacons[4]->_partyPos.x, 1.75f); // Do not publish the quantized staged body.
    EXPECT_TRUE(fixture.party->pCharacters.mm8FirstHirePaid(50));
    EXPECT_FALSE(fixture.party->pCharacters.mm8FirstHirePaid(52));
    const auto saved = mm8::readSessionFile(GameTitle::MM8, profile.root, "save000.mm8", resources);
    ASSERT_TRUE(saved);
    EXPECT_EQ(saved->session->party().pCharacters.rosterSize(), 53u);
    EXPECT_EQ(packetBytes(captureMM8RetainedSession(fixture.source(), resources, *retainMM8SessionPacket(*fixture.party))),
              packetBytes(saved->session->originalPacket()));
    EXPECT_THROW(plan.validate(fixture.source(), resources), Exception);
#endif
}

UNIT_TEST(MM8RosterAdmission, CalendarCheckedBeforeNarrowingAndActualCurrentYearFactoryOwnsBirthAndVitals) {
    EXPECT_EQ(mm8RecruitAdmissionYear(Time()), 1172);
    EXPECT_EQ(mm8RecruitAdmissionYear(Time::fromYears(94)), 1266);
    EXPECT_EQ(mm8RecruitAdmissionYear(Time::fromYears(100000 - 1172)), 100000);
    EXPECT_THROW(mm8RecruitAdmissionYear(Time::fromYears(100000 - 1172 + 1)), Exception);
    EXPECT_THROW(mm8RecruitAdmissionYear(Time::fromTicks(-1)), Exception);
    EXPECT_THROW(mm8RecruitAdmissionYear(Time::fromTicks(std::numeric_limits<int64_t>::max())), Exception);
    RosterAdmissionFixture fixture(false);
    mm8::CustomRecruitDefinition definition;
    definition.identity = {"test:future", 1, std::nullopt, std::nullopt};
    definition.name = "Later campaign recruit";
    definition.birthYear = 1200;
    definition.level = 3;
    const std::array<mm8::CustomRecruitInstance, 1> instances = {{{"test:later", "test:future", 1}}};
    const mm8::CustomRecruitCatalog provider(std::span(&definition, 1), instances, fixture.context, rules());
    EXPECT_THROW(mm8::validateCustomRecruitNewGame(provider, fixture.context), Exception);
    const auto resources = fixture.resources(&provider);
    retainAdmissionFixture(fixture, resources);
    const std::array<std::string, 1> selected = {"test:later"};
    EXPECT_THROW(prepareMM8RosterAdmission(fixture.source(), resources, selected), Exception);
    fixture.party->playing_time = Time::fromYears(94);
    EXPECT_THROW_MESSAGE(prepareMM8RosterAdmission(fixture.source(), resources, selected), "current map delta is stale");
    auto base = std::make_unique<IndoorLocation_MM8>();
    auto delta = std::make_unique<IndoorDelta_MM8>();
    decodeMM8IndoorBase(fixture.games.read("fixture.blv"), base.get());
    decodeMM8IndoorDelta(fixture.deltas.at("fixture.dlv"), *base, delta.get());
    delta->lastVisitTime = fixture.party->playing_time.ticks();
    serialize(*delta, &fixture.deltas.at("fixture.dlv")); // Refresh this owned map after the controlled calendar advance.
    auto plan = prepareMM8RosterAdmission(fixture.source(), resources, selected);
    EXPECT_EQ(plan.checkpoint().party().pCharacters.rosterAt(50).uBirthYear, 1200);
    EXPECT_GT(plan.checkpoint().party().pCharacters.rosterAt(50).health, 1);
    EXPECT_EQ(fixture.party->pCharacters.rosterSize(), 50u);
}

UNIT_TEST(MM8RosterAdmission, DuplicateUnknownExistingResourceAndOrdinaryBodyChangesRefuseWithoutMutation) {
    RosterAdmissionFixture fixture;
    const auto provider = catalog(fixture.context, true);
    const auto resources = fixture.resources(&provider);
    retainAdmissionFixture(fixture, resources);
    for (const auto &ids : std::vector<std::vector<std::string>>{{}, {"test:zulu"}, {"test:missing"}, {"test:aaa-new", "test:aaa-new"}})
        EXPECT_THROW(prepareMM8RosterAdmission(fixture.source(), resources, ids), Exception);
    const auto before = packetBytes(*retainMM8SessionPacket(*fixture.party));
    auto plan = prepareMM8RosterAdmission(fixture.source(), resources, std::array<std::string, 1>{"test:aaa-new"});
    auto replacementView = resources;
    EXPECT_THROW(plan.validate(fixture.source(), replacementView), Exception);
    ++fixture.party->pCharacters.rosterAt(49).health;
    EXPECT_THROW(plan.validate(fixture.source(), resources), Exception);
    --fixture.party->pCharacters.rosterAt(49).health;
    plan.validate(fixture.source(), resources);
    fixture.party->playing_time += 1_ticks;
    EXPECT_THROW(plan.validate(fixture.source(), resources), Exception);
    fixture.party->playing_time -= 1_ticks;
    EXPECT_EQ(packetBytes(*retainMM8SessionPacket(*fixture.party)), before);
    clearMM8SessionBacking();
    EXPECT_THROW(plan.validate(fixture.source(), resources), Exception);
    EXPECT_EQ(fixture.party->pCharacters.rosterSize(), 52u);
}

UNIT_TEST(MM8RosterAdmission, LateSelectedDefinitionRefusalDoesNotAppendAnEarlierValidCandidate) {
    RosterAdmissionFixture fixture(false);
    std::array<mm8::CustomRecruitDefinition, 2> definitions;
    definitions[0].identity = {"test:ordinary", 1, std::nullopt, std::nullopt};
    definitions[0].name = "Ordinary";
    definitions[1] = definitions[0];
    definitions[1].identity.id = "test:future";
    definitions[1].birthYear = 1300;
    const std::array<mm8::CustomRecruitInstance, 2> instances = {{{"test:a-valid", "test:ordinary", 1}, {"test:z-future", "test:future", 1}}};
    const mm8::CustomRecruitCatalog provider(definitions, instances, fixture.context, rules());
    const auto resources = fixture.resources(&provider);
    const auto before = retainAdmissionFixture(fixture, resources);
    const std::array<std::string, 2> requested = {"test:a-valid", "test:z-future"};
    EXPECT_THROW(prepareMM8RosterAdmission(fixture.source(), resources, requested), Exception);
    EXPECT_EQ(fixture.party->pCharacters.rosterSize(), 50u);
    EXPECT_EQ(packetBytes(*retainMM8SessionPacket(*fixture.party)), packetBytes(before));
}

UNIT_TEST(MM8RosterAdmission, ExistingBeaconPayloadAndNewBodiesShareTheAuthoritativeExtensionCapacity) {
    RosterAdmissionFixture fixture(false);
    mm8::CustomRecruitDefinition definition;
    definition.identity = {"test:large", 1, std::nullopt, std::nullopt};
    definition.name = "Synthetic capacity fixture";
    std::vector<mm8::CustomRecruitInstance> instances;
    for (int i = 0; i < 1500; ++i)
        instances.push_back({fmt::format("test:capacity-{:04}", i), "test:large", 1});
    const mm8::CustomRecruitCatalog provider(std::span(&definition, 1), instances, fixture.context, rules());
    std::vector<Character> retained;
    std::vector<MM8ForkCharacterBinding> bindings;
    std::vector<uint8_t> paid;
    for (int i = 0; i < 120; ++i) {
        const MM8ForkCharacterBinding binding{instances[i].instanceId, "test:large", 1, 50 + retained.size()};
        auto body = mm8::makeCustomRecruit(provider, binding, fixture.context);
        MM8CharacterBeacons beacons;
        for (size_t slot = 0; slot < 5; ++slot) {
            beacons.beacons[slot] = {Time::fromHours(12).ticks(), {1, -2, 3}, 0, 0, 0, 0};
            body.backing->beaconRgb[slot].assign(92 * 68 * 3, 0x6C);
        }
        replaceMM8CharacterBeacons(beacons, &body.backing->body);
        applyMM8ExtendedCharacter(*body.backing, fixture.context, body.character.get());
        retained.push_back(std::move(*body.character));
        bindings.push_back(binding);
        paid.push_back(false);
    }
    fixture.party->pCharacters = fixture.party->pCharacters.withMM8AdditionalCharacters(retained, bindings, paid);
    const auto resources = fixture.resources(&provider);
    const auto before = retainAdmissionFixture(fixture, resources); // Old payload is individually valid and below16MiB.
    std::vector<std::string> requested;
    for (size_t i = 120; i < instances.size(); ++i)
        requested.push_back(instances[i].instanceId);
    EXPECT_THROW(prepareMM8RosterAdmission(fixture.source(), resources, requested), Exception);
    EXPECT_EQ(fixture.party->pCharacters.rosterSize(), 170u);
    EXPECT_EQ(packetBytes(*retainMM8SessionPacket(*fixture.party)), packetBytes(before));
}

#ifndef _WIN32
UNIT_TEST(MM8RosterAdmission, PrePrimaryFaultKeepsOldBankAndPrimaryWhileConfirmedWritePublishesExactlyOnce) {
    RosterAdmissionFixture fixture(false);
    const auto resources = fixture.resources();
    const auto original = retainAdmissionFixture(fixture, resources);
    AdmissionTestProfile profile;
    writeAdmissionPacket(profile, original, resources);
    const auto originalBytes = readAdmissionBytes(profile.root / "saves/save000.mm8");
    auto plan = prepareMM8RosterAdmission(fixture.source(), resources, std::array<std::string, 1>{"test:alpha"});
    EXPECT_THROW(plan.writeAndPublish(*fixture.party, fixture.source(), resources, profile.root, "save000.mm8", [](auto step) {
        if (step == atomic_save::AtomicSaveStep::BeforePrimaryReplace)
            throw std::logic_error("pre-primary admission test fault");
    }), std::logic_error);
    EXPECT_EQ(readAdmissionBytes(profile.root / "saves/save000.mm8"), originalBytes);
    EXPECT_EQ(fixture.party->pCharacters.rosterSize(), 50u);
    EXPECT_EQ(packetBytes(*retainMM8SessionPacket(*fixture.party)), packetBytes(original));
    ASSERT_TRUE(plan.writeAndPublish(*fixture.party, fixture.source(), resources, profile.root, "save000.mm8"));
    EXPECT_EQ(fixture.party->pCharacters.rosterSize(), 51u);
    EXPECT_TRUE(fixture.party->pCharacters.mm8RosterForInstance("test:alpha"));
    EXPECT_EQ(readAdmissionBytes(profile.root / "saves/save000.mm8.bak"), originalBytes);
    EXPECT_THROW(plan.writeAndPublish(*fixture.party, fixture.source(), resources, profile.root, "save000.mm8"), Exception);
}

UNIT_TEST(MM8RosterAdmission, PostRenameUncertaintyKeepsNewDiskBytesButRetiresOldLiveAuthority) {
    RosterAdmissionFixture fixture(false);
    const auto resources = fixture.resources();
    const auto original = retainAdmissionFixture(fixture, resources);
    AdmissionTestProfile profile;
    writeAdmissionPacket(profile, original, resources);
    const auto oldBytes = readAdmissionBytes(profile.root / "saves/save000.mm8");
    auto plan = prepareMM8RosterAdmission(fixture.source(), resources, std::array<std::string, 1>{"test:alpha"});
    EXPECT_THROW(plan.writeAndPublish(*fixture.party, fixture.source(), resources, profile.root, "save000.mm8", [](auto step) {
        if (step == atomic_save::AtomicSaveStep::AfterPrimaryReplaceBeforeDirectorySync)
            throw std::logic_error("unconfirmed admission test fault");
    }), atomic_save::CommitUncertain);
    EXPECT_EQ(fixture.party->pCharacters.rosterSize(), 50u);
    EXPECT_THROW(retainMM8SessionPacket(*fixture.party), Exception);
    EXPECT_EQ(readAdmissionBytes(profile.root / "saves/save000.mm8.bak"), oldBytes);
    EXPECT_NE(readAdmissionBytes(profile.root / "saves/save000.mm8"), oldBytes);
    const auto saved = mm8::readSessionFile(GameTitle::MM8, profile.root, "save000.mm8", resources);
    ASSERT_TRUE(saved);
    EXPECT_EQ(saved->session->party().pCharacters.rosterSize(), 51u);
    EXPECT_THROW(plan.validate(fixture.source(), resources), Exception);
}

UNIT_TEST(MM8RosterAdmission, ConfirmedDiskWriteWithLostReceiptRequiresReloadWithoutPublishingOldBank) {
    RosterAdmissionFixture fixture(false);
    const auto resources = fixture.resources();
    const auto original = retainAdmissionFixture(fixture, resources);
    AdmissionTestProfile profile;
    writeAdmissionPacket(profile, original, resources);
    auto plan = prepareMM8RosterAdmission(fixture.source(), resources, std::array<std::string, 1>{"test:alpha"});
    EXPECT_FALSE(plan.writeAndPublish(*fixture.party, fixture.source(), resources, profile.root, "save000.mm8", [](auto step) {
        if (step == atomic_save::AtomicSaveStep::BeforePrimaryReplace)
            clearMM8SessionBacking(); // Explicit post-preflight epoch-loss fixture, not a production observer.
    }));
    EXPECT_EQ(fixture.party->pCharacters.rosterSize(), 50u);
    EXPECT_THROW(retainMM8SessionPacket(*fixture.party), Exception);
    const auto saved = mm8::readSessionFile(GameTitle::MM8, profile.root, "save000.mm8", resources);
    ASSERT_TRUE(saved);
    EXPECT_EQ(saved->session->party().pCharacters.rosterSize(), 51u);
}
#endif

UNIT_TEST(MM8RosterAdmission, ExplicitPortAdmissionCrossesTheNativeBudgetAndDeclaresItsRequiredCapacity) {
    RosterAdmissionFixture fixture(false);
    const auto resources = fixture.resources();
    auto original = captureMM8FreshSession(fixture.source(), resources);
    const size_t paddingBegin = original.entries().size();
    ASSERT_LT(paddingBegin, 300u);
    // A native-bank admission adds exactly one new directory owner (ec8chars.bin), not two.
    // Start at the real native reader boundary so the prepared proposal must explicitly cross it.
    while (original.entries().size() < 300) {
        const size_t index = original.entries().size();
        original.upsert("pad" + std::to_string(index) + ".bin", Blob::fromString("retained-" + std::to_string(index)));
    }
    ASSERT_EQ(original.entries().size(), 300u);
    EXPECT_FALSE(readMM8SessionOwnerFeatures(original).requiresLargeEnvelope);
    const std::string originalBytes = packetBytes(original);
    EXPECT_THROW(original.upsert("native301.bin", Blob::fromString("must refuse")), Exception);
    EXPECT_EQ(packetBytes(original), originalBytes); // Default native compatibility must never auto-opt-in.
    const MM8StagedSession initial(Blob::fromString(originalBytes), resources);
    beginMM8ImportedSessionBacking(*fixture.party, initial);

    const std::array<std::string, 1> requested = {"test:zulu"};
    auto plan = prepareMM8RosterAdmission(fixture.source(), resources, requested);
    const auto &proposed = plan.checkpoint().originalPacket();
    ASSERT_EQ(proposed.entries().size(), 301u);
    const auto features = readMM8SessionOwnerFeatures(proposed);
    EXPECT_TRUE(features.requiresExtendedRoster);
    EXPECT_TRUE(features.requiresLargeEnvelope);
    EXPECT_EQ(features.requiresAppearances, readMM8SessionOwnerFeatures(original).requiresAppearances);
    EXPECT_EQ(plan.checkpoint().party().pCharacters.rosterSize(), 51u);
    EXPECT_EQ(plan.checkpoint().party().pCharacters.mm8BindingForRoster(50).instanceId, "test:zulu");
    EXPECT_EQ(fixture.party->pCharacters.rosterSize(), 50u); // Detached preparation does not publish.
    EXPECT_EQ(proposed.read("party.bin").str(), original.read("party.bin").str());
    for (size_t index = paddingBegin; index < 300; ++index)
        EXPECT_EQ(proposed.read("pad" + std::to_string(index) + ".bin").str(), "retained-" + std::to_string(index));
    plan.validate(fixture.source(), resources);

    MM8SaveEnvelope nativeAttempt;
    deserialize(Blob::fromString(packetBytes(proposed)), &nativeAttempt);
    const std::string proposedBytes = packetBytes(nativeAttempt);
    EXPECT_THROW(nativeAttempt.upsert("stillnative.bin", Blob::fromString("must refuse")), Exception);
    EXPECT_EQ(packetBytes(nativeAttempt), proposedBytes);
    MM8SaveEnvelope missingDeclaration;
    deserialize(Blob::fromString(packetBytes(proposed)), &missingDeclaration);
    missingDeclaration.replace(MM8_SESSION_SCHEMA_ENTRY,
        makeMM8SessionSchema(GameTitle::MM8, true, features.requiresSpriteCarrier, features.requiresClassForms,
            features.requiresAppearances, false), MM8SaveOutputPolicy::PORT_SESSION);
    EXPECT_THROW(MM8StagedSession(Blob::fromString(packetBytes(missingDeclaration)), resources), Exception);
#ifndef _WIN32
    AdmissionTestProfile profile;
    writeAdmissionPacket(profile, original, resources);
    ASSERT_TRUE(plan.writeAndPublish(*fixture.party, fixture.source(), resources, profile.root, "save000.mm8"));
    EXPECT_EQ(fixture.party->pCharacters.rosterSize(), 51u);
    EXPECT_EQ(readAdmissionBytes(profile.root / "saves/save000.mm8.bak"), originalBytes);
    const auto loaded = mm8::readSessionFile(GameTitle::MM8, profile.root, "save000.mm8", resources);
    ASSERT_TRUE(loaded);
    EXPECT_FALSE(loaded->fromBackup);
    EXPECT_EQ(loaded->session->originalPacket().entries().size(), 301u);
    EXPECT_TRUE(readMM8SessionOwnerFeatures(loaded->session->originalPacket()).requiresLargeEnvelope);
    EXPECT_EQ(loaded->session->party().pCharacters.rosterSize(), 51u);
    EXPECT_EQ(loaded->session->party().pCharacters.mm8BindingForRoster(50).instanceId, "test:zulu");
    EXPECT_EQ(packetBytes(loaded->session->originalPacket()), proposedBytes);
#endif
}
