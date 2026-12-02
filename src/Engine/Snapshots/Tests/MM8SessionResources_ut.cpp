#include <algorithm>
#include <array>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Graphics/Sprites.h"
#include "Engine/MM8/MM8Portraits.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Snapshots/MM8CharacterResources.h"
#include "Engine/Snapshots/MM8ForkState.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8MapEntityReferences.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/HostilityTable.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/Tables/OverlayTable.h"
#include "Engine/Tables/PortraitFrameTable.h"

#include "Library/Lod/LodReader.h"
#include "Library/Lod/LodWriter.h"

#include "Utility/Exception.h"
#include "Utility/Streams/BlobOutputStream.h"

#include "Engine/MM8/Tests/MM8PromotionQuestTestData.h"

static Blob sessionResourceArchive(bool promotionMap = false) {
    Blob bytes;
    BlobOutputStream output(&bytes);
    LodWriter writer(&output, {LOD_VERSION_MM6_GAME, "synthetic resources", "maps"});
    writer.write("fixture.odm", Blob::fromString("payload is not decoded during resource construction"));
    if (promotionMap)
        writer.write("d16.blv", Blob::fromString("synthetic undecoded bound-map payload"));
    writer.close();
    output.close();
    return bytes;
}

struct SessionResourceFixture {
    Blob original;
    std::string archiveBytes = std::string(original.str());
    Blob borrowedArchive = Blob::view(archiveBytes);
    mm8::PortraitRules portraits{};
    ItemTable items{};
    MapTable maps;
    PortraitFrameTable portraitFrames;
    NPCStats npcs;
    OverlayTable overlays;
    MonsterStats stats;
    MonsterList monsters;
    ObjectTable objects;
    SpriteFrameTable spriteFrames;
    SpellStats spells;
    HostilityTable hostility{};

    explicit SessionResourceFixture(bool promotionMap = false) : original(sessionResourceArchive(promotionMap)) {
        for (ItemId id : items.items.indices()) {
            items.items[id].type = ITEM_TYPE_RING;
            items.itemSizes[id] = Sizei(1, 1);
        }
        portraits.stems[0] = "fixture-portrait";
        maps.pInfos[static_cast<MapId>(1)].fileName = "fixture.odm";
        if (promotionMap)
            maps.pInfos[static_cast<MapId>(27)].fileName = "D16.BLV"; // Selected canonicalization is case-insensitive.
        portraitFrames.pFrames.resize(25);
        for (auto &frame : portraitFrames.pFrames)
            frame.textureIndex = 1;
        const std::array talk = {PORTRAIT_TALK, PORTRAIT_MOUTH_OPEN_WIDE, PORTRAIT_MOUTH_OPEN_A, PORTRAIT_MOUTH_OPEN_O};
        for (size_t index = 0; index < talk.size(); ++index) {
            auto &frame = portraitFrames.pFrames[21 + index];
            frame.portrait = talk[index];
            frame.frameLength = 64_ticks;
            frame.animationLength = 64_ticks;
        }
        npcs.uNumNewNPCs = MM8NpcBacking::npcCount;
        npcs.pOriginalNPCData.resize(MM8NpcBacking::npcCount);
        npcs.pOriginalNPCData[550].name = "canonical fixture";
        npcs.pNPCData = npcs.pOriginalNPCData;
        overlays.overlays.resize(1);
        objects.pObjects.resize(1);
        spriteFrames.pSpriteSFrames.resize(1);
        stats.infos[static_cast<MonsterId>(1)].name = "populated fixture";
        monsters.monsters[static_cast<MonsterId>(1)].internalMonsterName = "fixture";
    }

    MM8SessionResourceInputs inputs(MM8NpcDomains extra = {}) const {
        return {borrowedArchive, portraits, items, maps, portraitFrames, npcs, overlays, stats, monsters, objects,
                spriteFrames, spells, hostility, std::move(extra)};
    }
};

UNIT_TEST(MM8SessionResources, OwnsBorrowedArchiveAndEveryContextAfterInputMutationAndDestruction) {
    std::unique_ptr<MM8SessionResourceBundle> bundle;
    {
        auto fixture = std::make_unique<SessionResourceFixture>();
        bundle = std::make_unique<MM8SessionResourceBundle>(GameTitle::MM8, fixture->inputs());
        std::ranges::fill(fixture->archiveBytes, 'X');
        fixture->portraits.stems[0] = "changed";
        fixture->items.items[static_cast<ItemId>(802)].type = ITEM_TYPE_POTION;
        fixture->items.itemSizes[static_cast<ItemId>(802)] = Sizei(2, 3);
        fixture->maps.pInfos[static_cast<MapId>(1)].fileName = "absent.blv";
        fixture->portraitFrames.pFrames.clear();
        fixture->spriteFrames.pSpriteSFrames.clear();
        fixture->stats.infos[static_cast<MonsterId>(1)].name.clear();
        fixture->overlays.overlays.clear();
        fixture->npcs.pOriginalNPCData[550].name = "changed authored source";
        EXPECT_NO_THROW(captureMM8NewSessionNpcs(bundle->view().npcs, fixture->npcs));
    }
    const auto &view = bundle->view();
    EXPECT_EQ(&view, &bundle->view());
    EXPECT_EQ(view.originalGames.read("fixture.odm").str(), "payload is not decoded during resource construction");
    EXPECT_EQ(view.portraits.stems[0], "fixture-portrait");
    EXPECT_EQ(view.inventory.definition(static_cast<ItemId>(802)).fields.type, ITEM_TYPE_RING);
    EXPECT_EQ(view.inventory.definition(static_cast<ItemId>(802)).footprint, Sizei(1, 1));
    EXPECT_EQ(view.beacons.nativeMap(0).filename, "fixture.odm");
    EXPECT_EQ(view.overlays.definitions(), 1);
    ASSERT_NE(view.entities, nullptr);
    EXPECT_EQ(view.entities->bindings().monsters.size(), 1);
    EXPECT_EQ(view.entities->bindings().frames.size(), 1);
    ASSERT_NE(view.forkContext, nullptr);
    EXPECT_EQ(view.forkContext->bindings().size(), 50);
    EXPECT_EQ(view.chestSizes, std::vector<Sizei>(8, Sizei(9, 9)));
}

UNIT_TEST(MM8SessionResources, FrozenNpcCaptureCannotWhitelistLiveOrLaterAuthoredEdits) {
    auto fixture = std::make_unique<SessionResourceFixture>();
    const MM8SessionResourceBundle bundle(GameTitle::MM8, fixture->inputs());
    const auto initial = captureMM8NewSessionNpcs(bundle.view().npcs, fixture->npcs);
    fixture->npcs.pNPCData[550].dialogue_1_evt_id = 999999;
    fixture->npcs.pOriginalNPCData[550].dialogue_1_evt_id = 999999;
    EXPECT_THROW(captureMM8NewSessionNpcs(bundle.view().npcs, fixture->npcs), Exception);
    fixture->npcs.pNPCData[550].dialogue_1_evt_id = 0;
    auto captured = captureMM8NewSessionNpcs(bundle.view().npcs, fixture->npcs);
    EXPECT_TRUE(std::ranges::equal(captured.npcBytes(), initial.npcBytes()));
    fixture->npcs.pNPCData[550].name = "changed authored source";
    fixture->npcs.pOriginalNPCData[550].name = "changed authored source";
    EXPECT_THROW(captureMM8NewSessionNpcs(bundle.view().npcs, fixture->npcs), Exception);
    fixture->npcs.pNPCData[550].name = "canonical fixture";
    fixture->npcs.pNPCData[550].fame = 1;
    fixture->npcs.pOriginalNPCData[550].fame = 1;
    EXPECT_THROW(captureMM8NewSessionNpcs(bundle.view().npcs, fixture->npcs), Exception);
    EXPECT_EQ(fixture->npcs.pNPCData[550].fame, 1);
}

UNIT_TEST(MM8SessionResources, CallerValidatedAdditionalDomainsAreCopiedBeforeAnySessionEdits) {
    auto fixture = std::make_unique<SessionResourceFixture>();
    MM8NpcDomains extra;
    extra.topics = {999999};
    auto input = fixture->inputs(extra);
    const MM8SessionResourceBundle bundle(GameTitle::MM8, input);
    input.additionalNpcDomains.topics.clear();
    fixture->npcs.pNPCData[550].dialogue_1_evt_id = 999999;
    EXPECT_NO_THROW(captureMM8NewSessionNpcs(bundle.view().npcs, fixture->npcs));
    fixture->npcs.pNPCData[550].dialogue_2_evt_id = 999998;
    EXPECT_THROW(captureMM8NewSessionNpcs(bundle.view().npcs, fixture->npcs), Exception);
    fixture->npcs.pNPCData.resize(550);
    EXPECT_THROW(captureMM8NewSessionNpcs(bundle.view().npcs, fixture->npcs), Exception);
    fixture->npcs.pNPCData.resize(551);
    fixture->npcs.uNumNewNPCs = 550;
    EXPECT_THROW(captureMM8NewSessionNpcs(bundle.view().npcs, fixture->npcs), Exception);
}

UNIT_TEST(MM8SessionResources, InvalidTitleAndLateProvidersCannotReplaceAnExistingBundle) {
    auto fixture = std::make_unique<SessionResourceFixture>();
    auto bundle = std::make_unique<MM8SessionResourceBundle>(GameTitle::MM8, fixture->inputs());
    EXPECT_THROW(MM8SessionResourceBundle(GameTitle::MM7, fixture->inputs()), Exception);
    fixture->spriteFrames.pSpriteEFrames = {3};
    EXPECT_THROW(bundle = std::make_unique<MM8SessionResourceBundle>(GameTitle::MM8, fixture->inputs()), Exception);
    EXPECT_EQ(bundle->view().entities->bindings().frames.size(), 1);
    fixture->spriteFrames.pSpriteEFrames.clear();
    fixture->npcs.pOriginalNPCData.resize(550);
    EXPECT_THROW(MM8SessionResourceBundle(GameTitle::MM8, fixture->inputs()), Exception);
    EXPECT_EQ(bundle->view().originalGames.directoryEntryCount(), 1);
}

UNIT_TEST(MM8SessionResources, ExplicitInstanceBindingsRemainOwnedAfterCallerReplacementAndDestruction) {
    auto fixture = std::make_unique<SessionResourceFixture>();
    auto bindings = makeMM8NativeForkContext().bindings();
    bindings.push_back({"example:alice-instance", "example:cleric", 3, 50});
    std::unique_ptr<MM8SessionResourceBundle> bundle;
    {
        auto caller = std::make_unique<MM8ForkContext>(GameTitle::MM8, bindings);
        auto input = fixture->inputs();
        input.forkContext = caller.get();
        bundle = std::make_unique<MM8SessionResourceBundle>(GameTitle::MM8, input);
        // Replacing the provider and its input pointer must neither rebind nor invalidate the owned context.
        bindings.back() = {"other:bob-instance", "other:knight", 4, 50};
        caller = std::make_unique<MM8ForkContext>(GameTitle::MM8, bindings);
        input.forkContext = caller.get();
    }
    const auto &owned = bundle->view().forkContext->bindings();
    ASSERT_EQ(owned.size(), 51);
    const auto instance = std::ranges::find(owned, "example:alice-instance", &MM8ForkCharacterBinding::instanceId);
    ASSERT_NE(instance, owned.end());
    EXPECT_EQ(instance->definitionId, "example:cleric");
    EXPECT_EQ(instance->definitionVersion, 3);
    EXPECT_EQ(instance->rosterIndex, 50);
    EXPECT_EQ(std::ranges::find(owned, "other:bob-instance", &MM8ForkCharacterBinding::instanceId), owned.end());
    bindings.back().rosterIndex = 49;
    EXPECT_THROW(MM8ForkContext(GameTitle::MM8, bindings), Exception);
    EXPECT_EQ(bundle->view().forkContext->bindings().size(), 51);
    // This resource hook retains future instance metadata. Native body capture still requires its original50.
    EXPECT_THROW(validateMM8ForkBindings(makeMM8NeutralForkState(*bundle->view().forkContext), *bundle->view().forkContext, 50), Exception);
}

template<class T>
concept HasTemporaryPromotionBindings = requires(T &&value) { std::move(value).promotionQuestBindings(); };
static_assert(!HasTemporaryPromotionBindings<MM8SessionResourceBundle>);

UNIT_TEST(MM8SessionResources, OwnsPromotionBindingsAgainstItsCopiedFormsAfterEveryCallerDies) {
    std::unique_ptr<MM8SessionResourceBundle> bundle;
    {
        auto fixture = std::make_unique<SessionResourceFixture>(true);
        auto callerForms = std::make_unique<mm8::ClassFormCatalog>(forms());
        auto program = std::make_unique<EvtProgram>(QuestScripts().program());
        auto definitions = bindings();
        auto input = fixture->inputs();
        input.classForms = callerForms.get();
        input.promotionQuestBindings = definitions;
        input.promotionQuestProgram = program.get();
        bundle = std::make_unique<MM8SessionResourceBundle>(GameTitle::MM8, input);
        ASSERT_NE(bundle->promotionQuestBindings(), nullptr);
        EXPECT_NE(bundle->view().classForms, callerForms.get());
        callerForms = std::make_unique<mm8::ClassFormCatalog>(forms(false));
        program->clear();
        definitions[0].participants[0].target = honorary;
        definitions.clear();
        fixture->maps.pInfos[static_cast<MapId>(27)].fileName.clear();
        fixture->npcs.pNPCData[19].dialogue_3_evt_id = 999999; // Never a live-NPC whitelist or binding source.
    }
    const auto selected = QuestScripts().program();
    const auto &policy = bundle->promotionQuestBindings()->resolve(scope(), selected, source);
    ASSERT_TRUE(policy.promotion);
    EXPECT_EQ(policy.promotion->target, target);
    ASSERT_NE(bundle->view().classForms, nullptr);
    EXPECT_EQ(mm8::prepareClassFormPromotion(*bundle->view().classForms, source, target).target, target);
    EXPECT_FALSE(bundle->promotionQuestBindings()->resolve(scope(735), selected, target).promotion);
}

UNIT_TEST(MM8SessionResources, PromotionBindingPartialInputsLateDefinitionAndWrongSelectedMapCannotReplaceBundle) {
    auto fixture = std::make_unique<SessionResourceFixture>(true);
    auto callerForms = forms();
    auto program = QuestScripts().program();
    auto definitions = bindings();
    auto input = fixture->inputs();
    input.classForms = &callerForms;
    input.promotionQuestBindings = definitions;
    input.promotionQuestProgram = &program;
    auto bundle = std::make_unique<MM8SessionResourceBundle>(GameTitle::MM8, input);
    const auto originalGeneration = bundle->generation();
    const auto *originalCatalog = bundle->promotionQuestBindings();
    for (int failure = 0; failure < 6; ++failure) {
        auto bad = input;
        auto changedDefinitions = definitions;
        switch (failure) {
        case 0: bad.classForms = nullptr; break;
        case 1: bad.promotionQuestProgram = nullptr; break;
        case 2: bad.promotionQuestBindings = {}; break; // Stray program cannot silently imply activation.
        case 3:
            changedDefinitions.pop_back();
            bad.promotionQuestBindings = changedDefinitions;
            break;
        case 4:
            changedDefinitions.back().participants.back().source.form->version++;
            bad.promotionQuestBindings = changedDefinitions;
            break;
        case 5:
            fixture->maps.pInfos[static_cast<MapId>(27)].fileName.clear();
            fixture->maps.pInfos[static_cast<MapId>(26)].fileName = "d16.blv";
            break;
        }
        SCOPED_TRACE(failure);
        EXPECT_THROW(bundle = std::make_unique<MM8SessionResourceBundle>(GameTitle::MM8, bad), Exception);
        EXPECT_EQ(bundle->generation(), originalGeneration);
        EXPECT_EQ(bundle->promotionQuestBindings(), originalCatalog);
        EXPECT_TRUE(bundle->promotionQuestBindings()->resolve(scope(), program, source).promotion);
    }
}

UNIT_TEST(MM8SessionResources, ExistingNativeAndClassOnlyInputsKeepQuestBindingsExplicitlyInactive) {
    auto fixture = std::make_unique<SessionResourceFixture>(); // No audited quest map or quest input is required.
    const MM8SessionResourceBundle native(GameTitle::MM8, fixture->inputs());
    EXPECT_EQ(native.promotionQuestBindings(), nullptr);
    EXPECT_EQ(native.view().classForms, nullptr);
    auto callerForms = forms();
    auto input = fixture->inputs();
    input.classForms = &callerForms;
    const MM8SessionResourceBundle classOnly(GameTitle::MM8, input);
    EXPECT_EQ(classOnly.promotionQuestBindings(), nullptr);
    ASSERT_NE(classOnly.view().classForms, nullptr);
    EXPECT_EQ(classOnly.view().forkContext->bindings().size(), native.view().forkContext->bindings().size());
    EXPECT_EQ(classOnly.view().originalGames.directoryEntryCount(), native.view().originalGames.directoryEntryCount());
}
