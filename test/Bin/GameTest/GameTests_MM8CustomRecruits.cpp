#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <exception>
#include <initializer_list>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "MM8ChestTestHelpers.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Engine/AssetsManager.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/mm7_data.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/Overlays.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8CharacterClass.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8ClassForms.h"
#include "Engine/MM8/MM8CustomRecruits.h"
#include "Engine/MM8/MM8Dragoon.h"
#include "Engine/MM8/MM8EnhancedMinotaur.h"
#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8SessionRestore.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/Inventory.h"
#include "Engine/Objects/Item.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/MM8ExtendedRoster.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8ForkState.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/HostilityTable.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/Tables/OverlayTable.h"
#include "Engine/Tables/PortraitFrameTable.h"
#include "Engine/Timer.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIFont.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UICharacter.h"
#include "GUI/UI/UIDialogue.h"
#include "GUI/UI/UIGame.h"

#include "Library/FileSystem/Memory/MemoryFileSystem.h"
#include "Library/Platform/Application/PlatformApplication.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"
#include "Utility/Math/TrigLut.h"
#include "Utility/ScopeGuard.h"
#include "Utility/String/Join.h"

static constexpr HouseId customRecruitInn = static_cast<HouseId>(185); // MM8 opens this Inn from both Dagger Wound and Ravenshore.
static constexpr int ravenshoreInnDoor = 209;

static void createCustomRecruitHero(EngineController &game) {
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_A, PlatformKey::KEY_R, PlatformKey::KEY_I}) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    game.pressGuiButton("PartyCreation_Skill0");
    game.tick();
    game.pressGuiButton("PartyCreation_Skill1");
    game.tick();
    while (CharacterCreation_GetUnspentAttributePointCount() > 0) {
        const int before = CharacterCreation_GetUnspentAttributePointCount();
        for (Attribute stat : allStatAttributes()) {
            game.pressGuiButton(fmt::format("PartyCreation_Plus{}", std::to_underlying(stat)));
            game.tick();
            if (CharacterCreation_GetUnspentAttributePointCount() < before)
                break;
        }
        ASSERT_LT(CharacterCreation_GetUnspentAttributePointCount(), before);
    }
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick(2);
}

static int recruitFace(const mm8::PortraitRules &rules, Class cls) {
    const int native = *mm8::nativeClass(cls);
    for (int face = 0; face < static_cast<int>(rules.nativeClasses.size()); ++face)
        if (rules.nativeClasses[face] / 2 == native / 2)
            return face;
    throw Exception("Matching MM8 native portrait missing from test resource provider");
}

static std::unique_ptr<MM8SessionResourceBundle> customRecruitProvider(bool readManifest = true, bool invalidManifest = false) {
    // Both definitions still set the hiring fees that older recruit packs had.
    const auto &native = engine->_mm8SessionResources->view();
    const MM8ExtendedCharacterContext context{native.portraits, native.inventory, native.presentation, native.beacons};
    mm8::CustomRecruitRules rules;
    if (!native.classForms)
        throw Exception("Custom recruit fixture requires the selected class catalog");
    rules.classForms = *native.classForms;
    const int knight = recruitFace(native.portraits, CLASS_MM8_KNIGHT);
    const int cleric = recruitFace(native.portraits, CLASS_MM8_CLERIC);
    const std::string manifest = fmt::format(R"({{"version":1,"game":"mm8","definitions":[
        {{"id":"test.extra:knight","version":1,"name":"Extra Knight","nativeClass":{},"portrait":{},"voice":{},
          "equipment":"none","level":3,"hireCost":50}},
        {{"id":"test.extra:cleric","version":2,"name":"Extra Cleric","nativeClass":{},"portrait":{},"voice":{},
          "equipment":"none","level":2,"hireCost":25,"requiredQuestBit":500}}],
        "instances":[{{"id":"test.extra:alpha","definition":"test.extra:knight","version":1}},
                     {{"id":"test.extra:beta","definition":"test.extra:cleric","version":2}}]}})",
        *mm8::nativeClass(CLASS_MM8_KNIGHT), knight, knight, *mm8::nativeClass(CLASS_MM8_CLERIC), cleric, cleric);
    MemoryFileSystem files("custom-recruit-provider");
    files.write(mm8::customRecruitManifestPath, Blob::fromString(invalidManifest ? manifest + "invalid" : manifest));
    const Blob games = dfs->read("data/games.lod");
    MM8SessionResourceInputs inputs{games, native.portraits, *pItemTable, *pMapTable, *pPortraitFrameTable, *pNPCStats,
        *pOverlayTable, *pMonsterStats, *pMonsterList, *pObjectTable, *pSpriteFrameTable, *pSpellStats, *pHostilityTable};
    inputs.classForms = native.classForms;
    if (readManifest)
        return loadMM8SessionResourceBundle(GameTitle::MM8, inputs, files, rules, {});
    const auto catalog = mm8::loadCustomRecruitCatalog(files, context, rules);
    inputs.customRecruits = &catalog;
    return std::make_unique<MM8SessionResourceBundle>(GameTitle::MM8, inputs);
}

static void enterFirstMapHouse(EngineController &game, HouseId house) {
    for (size_t faceId = 0; faceId < pOutdoor->faces.size(); ++faceId) {
        const BLVFace &face = pOutdoor->faces[faceId];
        if (!face.Clickable() || (face.attributes & FACE_EVENT_IS_HINT) || !engine->_localEventMap.hasEvent(face.eventId))
            continue;
        if (!std::ranges::any_of(engine->_localEventMap.function(face.eventId), [house](const EvtInstruction &instruction) {
                return instruction.opcode == EVENT_SpeakInHouse && instruction.data.house_id == house;
            }))
            continue;
        const Vec3f center = face.boundingBox.center();
        Vec3f approach = center + face.facePlane.normal * 220;
        approach.z -= pParty->eyeLevel;
        const Vec2f delta = center.xy() - approach.xy();
        game.teleportTo(engine->_currentLoadedMapId, approach, TrigLUT.atan2(delta.x, delta.y) * 90 / 512);
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        game.tick();
        if (current_screen_type == SCREEN_GAME) {
            try {
                game.pointMouseAtFace(faceId);
                game.pressAndReleaseButton(BUTTON_LEFT);
                game.tick();
            } catch (const std::exception &) {
                continue;
            }
        }
        if (current_screen_type == SCREEN_HOUSE) {
            ASSERT_EQ(window_SpeakInHouse->houseId(), house);
            return;
        }
    }
    FAIL() << "No original first-map door of house " << std::to_underlying(house) << " accepted ordinary input";
}

static void enterCustomRecruitInn(EngineController &game) {
    enterFirstMapHouse(game, customRecruitInn);
}

static bool hasCustomOffer(std::string_view name) {
    return std::ranges::any_of(window_SpeakInHouse->vButtons, [name](const GUIButton *button) {
        return button->id.starts_with("MM8Inn_Offer") && button->label == name;
    });
}

static void selectCustomOffer(EngineController &game, std::string_view name) {
    const auto button = std::ranges::find_if(window_SpeakInHouse->vButtons, [name](const GUIButton *button) {
        return button->id.starts_with("MM8Inn_Offer") && button->label == name;
    });
    ASSERT_NE(button, window_SpeakInHouse->vButtons.end());
    const std::string id = (*button)->id;
    game.pressGuiButton(id);
    game.tick();
}

static void dismissCustomRecruit(EngineController &game) {
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
}

static void hireCustomOffer(EngineController &game, std::string_view name) {
    selectCustomOffer(game, name);
    game.pressGuiButton("MM8Inn_Hire");
    game.tick();
}

static std::vector<size_t> customRecruitOrder() {
    std::vector<size_t> result;
    for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
        result.push_back(pParty->pCharacters.rosterIdAt(slot));
    return result;
}

static std::vector<std::string> customRecruitItems(size_t roster) {
    std::vector<std::string> result;
    for (const auto entry : pParty->pCharacters.rosterAt(roster).inventory.entries()) {
        std::string signature = fmt::format("{}:{}:{}:", entry.index(), std::to_underlying(entry->itemId), entry->maxCharges);
        if (entry->mm8RawRecord) {
            const auto bytes = entry->mm8RawRecord->bytes();
            signature.append(reinterpret_cast<const char *>(bytes.data()), bytes.size());
        }
        result.push_back(std::move(signature));
    }
    return result;
}

static std::vector<int> customRecruitReceipts(size_t knight, size_t cleric) {
    return {pParty->pCharacters.mm8FirstHirePaid(knight), pParty->pCharacters.mm8FirstHirePaid(cleric)};
}

static void hireNativesAndKnight(EngineController &game, std::initializer_list<int> natives, size_t knight) {
    for (int roster : natives)
        pParty->_questBits.set(static_cast<QuestBit>(400 + roster)); // Declared native registrations, the Inn's own prerequisite.
    pParty->_questBits.set(static_cast<QuestBit>(500)); // The cleric definition's declared prerequisite.
    pParty->SetGold(200);
    enterCustomRecruitInn(game);
    for (int roster : natives)
        hireCustomOffer(game, pParty->pCharacters.rosterAt(roster).name);
    hireCustomOffer(game, "Extra Knight");
    std::vector<size_t> expected = {0};
    expected.insert(expected.end(), natives.begin(), natives.end());
    expected.push_back(knight);
    ASSERT_EQ(customRecruitOrder(), expected);
    ASSERT_EQ(pParty->GetGold(), 200);
}

static constexpr QuestBit firstDeliveryDone = static_cast<QuestBit>(8); // Set only by global event 12, the first Dagger Wound delivery hand-in.

struct TestRecruit {
    std::string_view instance;
    std::string_view definition;
    std::string_view name;
    Class cls;
    std::string fields; // Further definition properties, each one led by a comma.
    std::string equipment = R"("none")";
};

static std::string recruitManifest(const mm8::PortraitRules &portraits, std::initializer_list<TestRecruit> recruits) {
    // A recruits.json with one instance of each definition, every recruit on a native face of its class.
    std::vector<std::string> definitions;
    std::vector<std::string> instances;
    for (const TestRecruit &recruit : recruits) {
        const int face = recruitFace(portraits, recruit.cls);
        definitions.push_back(fmt::format(R"({{"id":"{}","version":1,"name":"{}","nativeClass":{},"portrait":{},"voice":{},"equipment":{}{}}})",
            recruit.definition, recruit.name, *mm8::nativeClass(recruit.cls), face, face, recruit.equipment, recruit.fields));
        instances.push_back(fmt::format(R"({{"id":"{}","definition":"{}","version":1}})", recruit.instance, recruit.definition));
    }
    return fmt::format(R"({{"version":1,"game":"mm8","definitions":[{}],"instances":[{}]}})", join(definitions, ','), join(instances, ','));
}

static std::string classFormField(const mm8::ClassFormRef &form) {
    return fmt::format(R"(,"classForm":{{"id":"{}","version":{}}})", form.id, form.version);
}

static std::unique_ptr<MM8SessionResourceBundle> manifestRecruitProvider(const MM8SessionResources &native, const std::string &manifest,
                                                                         const mm8::ClassFormCatalog &classes) {
    // Startup resources reading `manifest` as recruits.json against the class catalog `classes`.
    mm8::CustomRecruitRules rules;
    rules.classForms = classes;
    MemoryFileSystem files("custom-recruit-manifest");
    files.write(mm8::customRecruitManifestPath, Blob::fromString(manifest));
    const Blob games = dfs->read("data/games.lod");
    MM8SessionResourceInputs inputs{games, native.portraits, *pItemTable, *pMapTable, *pPortraitFrameTable, *pNPCStats,
        *pOverlayTable, *pMonsterStats, *pMonsterList, *pObjectTable, *pSpriteFrameTable, *pSpellStats, *pHostilityTable};
    inputs.additionalNpcDomains = native.additionalNpcDomains;
    inputs.classForms = &classes;
    inputs.appearances = native.appearances;
    return loadMM8SessionResourceBundle(GameTitle::MM8, inputs, files, rules, {});
}

static std::vector<std::string> innOfferNames() {
    // Names on the offer rows of the open Adventurer's Inn page, none outside the Inn.
    std::vector<std::string> result;
    if (current_screen_type != SCREEN_HOUSE || !window_SpeakInHouse)
        return result;
    for (const GUIButton *button : window_SpeakInHouse->vButtons)
        if (button->id.starts_with("MM8Inn_Offer"))
            result.push_back(button->label);
    return result;
}

static std::vector<std::string> innRows(const std::vector<std::string_view> &custom) {
    // Offer rows of the Inn, natives first. The first Dagger Wound load registers roster 1 and 7 there.
    std::vector<std::string> result = {pParty->pCharacters.rosterAt(1).name, pParty->pCharacters.rosterAt(7).name};
    result.insert(result.end(), custom.begin(), custom.end());
    return result;
}

static bool innOffersConfiguredRecruits() {
    return current_screen_type == SCREEN_HOUSE && window_SpeakInHouse &&
        std::ranges::any_of(window_SpeakInHouse->vButtons, [](const GUIButton *button) { return button->id == "MM8Inn_ConfiguredRecruits"; });
}

static std::vector<mm8::ClassFormIdentity> recruitedClasses() {
    // Class identities of the party members after the hero.
    std::vector<mm8::ClassFormIdentity> result;
    for (size_t slot = 1; slot < pParty->pCharacters.size(); ++slot)
        result.push_back(mm8::characterClassIdentity(pParty->pCharacters[slot]));
    return result;
}

static void selectHouseResident(EngineController &game, int npc) {
    const auto resident = std::ranges::find(houseNpcs, &pNPCStats->pNPCData[npc], &HouseNpcDesc::npc);
    ASSERT_NE(resident, houseNpcs.end());
    if (currentHouseNpc == -1) {
        game.pressGuiButton(fmt::format("House_Npc{}", resident - houseNpcs.begin()));
        game.tick();
    }
    ASSERT_EQ(houseNpcs[currentHouseNpc].npc, &pNPCStats->pNPCData[npc]);
}

static void pressNpcTopic(EngineController &game, DialogueId topic) {
    ASSERT_NE(pDialogueWindow, nullptr);
    std::string buttonId;
    for (GUIButton *button : pDialogueWindow->vButtons)
        if ((button->msg == UIMSG_SelectNPCDialogueOption || button->msg == UIMSG_SelectHouseNPCDialogueOption) &&
            button->msg_param == std::to_underlying(topic))
            buttonId = button->id;
    ASSERT_FALSE(buttonId.empty()) << std::to_underlying(topic);
    game.pressGuiButton(buttonId);
    game.tick();
}

static void leaveHouse(EngineController &game) {
    for (int i = 0; i < 4 && current_screen_type == SCREEN_HOUSE; ++i) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
    }
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

static void reloadCapturedSession(EngineController &game) {
    // Encodes the running session as a save does, then restores those bytes as loading that save does.
    Blob bytes;
    game.runGameRoutine([&] {
        gameTimer->setPaused(true);
        const auto rng = application->component<EngineRandomComponent>()->captureGameplayState();
        const auto maps = captureMM8MapDeltas(pParty->GetPlayingTime());
        const auto dates = snapshotMM8DateSchedule();
        const MM8FreshSessionSource source{*pParty, *gameTimer, *pActiveOverlayList, *pNPCStats, rng, maps,
            engine->_globalEventMap, engine->_localEventMap, pMapTable->pInfos[engine->_currentLoadedMapId].fileName, "Reload", dates};
        serialize(captureMM8FreshSession(source, engine->_mm8SessionResources->view()), &bytes);
    });
    ASSERT_FALSE(bytes.empty());
    bool completed = false;
    game.runGameRoutine([&] {
        gameTimer->setPaused(true);
        mm8::beginSessionRestore(bytes, engine->_mm8SessionResources->view());
        GameUI_LoadPlayerPortraitsAndVoices();
        DoPrepareWorld(true, 1);
        mm8::completeSessionRestore();
        completed = true;
    });
    for (int tick = 0; tick < 256 && !completed; ++tick)
        game.tick(); // The loading screen hands control back on every frame it draws.
    ASSERT_TRUE(completed);
}

GAME_TEST(MM8CustomRecruits, ExternalDefinitionsHireDismissAndRehireOneRetainedBody) {
    game.goToMainMenu();
    auto replacement = customRecruitProvider();
    auto previous = std::move(engine->_mm8SessionResources);
    engine->_mm8SessionResources = std::move(replacement);
    ScopeGuard restore([&] { game.goToMainMenu(); engine->_mm8SessionResources = std::move(previous); });
    createCustomRecruitHero(game);
    ASSERT_EQ(pParty->pCharacters.rosterSize(), 52u);
    const auto knight = pParty->pCharacters.mm8RosterForInstance("test.extra:alpha");
    const auto cleric = pParty->pCharacters.mm8RosterForInstance("test.extra:beta");
    ASSERT_TRUE(knight);
    ASSERT_TRUE(cleric);
    EXPECT_GE(*knight, 50u);
    EXPECT_GE(*cleric, 50u);
    EXPECT_EQ(pParty->pCharacters.rosterAt(0).mm8RosterReceiptBit, 400);
    Character *record = &pParty->pCharacters.rosterAt(*knight);
    EXPECT_EQ(record->health, record->GetMaxHealth());
    EXPECT_EQ(record->mana, record->GetMaxMana());
    EXPECT_EQ(record->inventory.size(), 0);
    EXPECT_EQ(record->mm8RosterReceiptBit, 0);
    pParty->_questBits.reset(static_cast<QuestBit>(500));
    pParty->SetGold(0);
    enterCustomRecruitInn(game);
    ASSERT_TRUE(hasCustomOffer("Extra Knight"));
    EXPECT_FALSE(hasCustomOffer("Extra Cleric"));
    EXPECT_FALSE(pParty->pCharacters.mm8FirstHirePaid(*knight));
    selectCustomOffer(game, "Extra Knight");
    game.pressGuiButton("MM8Inn_Hire");
    game.tick();
    ASSERT_EQ(pParty->pCharacters.size(), 2u);
    EXPECT_EQ(pParty->pCharacters.rosterIdAt(1), *knight);
    EXPECT_EQ(pParty->GetGold(), 0);
    EXPECT_TRUE(pParty->pCharacters.mm8FirstHirePaid(*knight));
    auto marked = mm8::addItemById(&record->inventory, static_cast<ItemId>(1));
    ASSERT_TRUE(marked);
    marked->maxCharges = 17;
    marked->mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 0xA5);
    record->health = 17;
    record->uSkillPoints = 5;
    game.pressGuiButton("Game_Character2");
    game.tick();
    dismissCustomRecruit(game);
    ASSERT_EQ(pParty->pCharacters.size(), 1u);
    EXPECT_EQ(&pParty->pCharacters.rosterAt(*knight), record);
    selectCustomOffer(game, "Extra Knight");
    game.pressGuiButton("MM8Inn_Inspect");
    game.tick();
    auto *inspection = dynamic_cast<GUIWindow_CharacterRecord *>(pGUIWindow_CurrentMenu.get());
    ASSERT_NE(inspection, nullptr);
    ASSERT_NE(inspection->displayedCharacter(), nullptr);
    EXPECT_EQ(inspection->displayedCharacterId(), *knight);
    EXPECT_EQ(inspection->displayedCharacter()->health, 17);
    EXPECT_EQ(inspection->displayedCharacter()->uSkillPoints, 5u);
    game.pressGuiButton("CharacterWindow_Inventory");
    game.tick();
    ASSERT_TRUE(inspection->displayedCharacter()->inventory.find(static_cast<ItemId>(1)));
    EXPECT_EQ(pParty->pCharacters.size(), 1u);
    EXPECT_EQ(pParty->GetGold(), 0);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    game.pressGuiButton("MM8Inn_Hire");
    game.tick();
    EXPECT_EQ(pParty->GetGold(), 0);
    EXPECT_EQ(&pParty->pCharacters[1], record);
    EXPECT_EQ(record->health, 17);
    EXPECT_EQ(record->uSkillPoints, 5);
    ASSERT_EQ(record->inventory.size(), 1);
    const auto retained = record->inventory.find(static_cast<ItemId>(1));
    ASSERT_TRUE(retained);
    EXPECT_EQ(retained->maxCharges, 17);
    ASSERT_TRUE(retained->mm8RawRecord);
    EXPECT_EQ(retained->mm8RawRecord->rawByte(MM8ItemByte::PADDING), 0xA5);
    EXPECT_EQ(pParty->pCharacters.rosterAt(*cleric).inventory.size(), 0);
}

GAME_TEST(MM8CustomRecruits, AvailabilityAndFullPartyRefuseThenRehireKeepsReceipt) {
    game.goToMainMenu();
    auto replacement = customRecruitProvider(false); // Constructor must deep-copy definitions whose local owner now dies.
    auto previous = std::move(engine->_mm8SessionResources);
    engine->_mm8SessionResources = std::move(replacement);
    ScopeGuard restore([&] { game.goToMainMenu(); engine->_mm8SessionResources = std::move(previous); });
    createCustomRecruitHero(game);
    const auto cleric = pParty->pCharacters.mm8RosterForInstance("test.extra:beta");
    ASSERT_TRUE(cleric);
    pParty->_questBits.set(static_cast<QuestBit>(500));
    pParty->SetGold(200);
    // Membership-only capacity fixture; the tested hire/dismiss/rehire actions remain ordinary Inn input.
    game.runGameRoutine([] {
        pParty->pCharacters.setActiveRosterIds(std::array<size_t, 5>{0, 1, 2, 3, 4});
        // The explicit capacity fixture must initialize the portrait caches normal membership transactions fill.
        for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
            GameUI_ReloadPlayerPortraits(slot, pParty->pCharacters[slot].uCurrentFace);
    });
    enterCustomRecruitInn(game);
    selectCustomOffer(game, "Extra Cleric");
    game.pressGuiButton("MM8Inn_Hire");
    game.tick();
    EXPECT_EQ(pParty->pCharacters.size(), 5u);
    EXPECT_EQ(pParty->GetGold(), 200);
    EXPECT_FALSE(pParty->pCharacters.mm8FirstHirePaid(*cleric));
    pParty->pCharacters.setActiveRosterIds(std::array<size_t, 1>{0});
    game.pressGuiButton("MM8Inn_Hire");
    game.tick();
    ASSERT_EQ(pParty->pCharacters.size(), 2u);
    EXPECT_EQ(pParty->GetGold(), 200);
    EXPECT_TRUE(pParty->pCharacters.mm8FirstHirePaid(*cleric));
    pParty->_questBits.reset(static_cast<QuestBit>(500));
    game.pressGuiButton("Game_Character2");
    game.tick();
    dismissCustomRecruit(game);
    selectCustomOffer(game, "Extra Cleric");
    game.pressGuiButton("MM8Inn_Hire");
    game.tick();
    EXPECT_EQ(pParty->GetGold(), 200);
    EXPECT_EQ(pParty->pCharacters.rosterIdAt(1), *cleric);
}

GAME_TEST(MM8CustomRecruits, LoaderOwnsDefinitionsAndRejectsMalformedBatchBeforePublication) {
    game.goToMainMenu();
    auto *original = engine->_mm8SessionResources.get();
    EXPECT_THROW(customRecruitProvider(true, true), Exception);
    EXPECT_EQ(engine->_mm8SessionResources.get(), original);
    auto loaded = customRecruitProvider();
    const auto &view = loaded->view();
    ASSERT_NE(view.customRecruits, nullptr);
    ASSERT_NE(view.forkContext, nullptr);
    EXPECT_EQ(view.forkContext->bindings().size(), 52u);
    EXPECT_EQ(view.customRecruits->findDefinition("test.extra:knight")->name, "Extra Knight");
    // A native-only saved owner stays native-only even when a provider also offers new instances.
    const Blob games = dfs->read("data/games.lod");
    const MM8ForkContext natives = makeMM8NativeForkContext();
    MM8SessionResourceInputs inputs{games, view.portraits, *pItemTable, *pMapTable, *pPortraitFrameTable, *pNPCStats,
        *pOverlayTable, *pMonsterStats, *pMonsterList, *pObjectTable, *pSpriteFrameTable, *pSpellStats, *pHostilityTable};
    inputs.forkContext = &natives;
    inputs.customRecruits = view.customRecruits;
    ASSERT_NE(view.classForms, nullptr);
    inputs.classForms = view.classForms;
    const auto *originalClassCatalog = view.classForms;
    const auto nativeName = originalClassCatalog->resolve(4).rules.name;
    const int nativeGrowth = originalClassCatalog->resolve(4).rules.hpPerLevel;
    auto preserved = std::make_unique<MM8SessionResourceBundle>(GameTitle::MM8, inputs);
    ASSERT_NE(preserved->view().classForms, nullptr);
    EXPECT_NE(preserved->view().classForms, originalClassCatalog);
    loaded.reset();
    EXPECT_EQ(preserved->view().classForms->resolve(4).rules.name, nativeName);
    EXPECT_EQ(preserved->view().classForms->resolve(4).rules.hpPerLevel, nativeGrowth);
    EXPECT_FALSE(preserved->view().classForms->resolve(4).identity.form);
    EXPECT_EQ(preserved->view().forkContext->bindings().size(), 50u);
    ASSERT_NE(preserved->view().customRecruits, nullptr);
    EXPECT_EQ(preserved->view().customRecruits->instances().size(), 2u);
    EXPECT_EQ(engine->_mm8SessionResources.get(), original);
}

static size_t freshRosterSize() {
    return mm8::mods::dragoonClassEnabled(GameTitle::MM8) ? 51u : 50u; // The Dragoon option adds Valkyrie to every fresh game.
}

static void checkConfiguredPreview(EngineController &game, TestController &test, CommonTapeRecorder &tapes,
                                   const char *capturePath) {
    game.goToMainMenu();
    createClassProfileHero(game); // Ordinary native creation; the authored arrival finishes before Inn input.
    ASSERT_EQ(pParty->pCharacters.rosterSize(), freshRosterSize());
    const auto &native = engine->_mm8SessionResources->view();
    ASSERT_NE(native.classForms, nullptr);
    const auto nativeName = native.classForms->resolve(4).rules.name;
    mm8::ClassFormDefinition form{{4, mm8::ClassFormRef{"test.preview:wayfarer", 1}}, native.classForms->resolve(4).rules};
    form.rules.name = "Registered Wayfarer " + std::string(100, 'W'); // Long while remaining within the catalog's128-byte limit.
    form.rules.description = "Configured description marker. ";
    for (int line = 0; line < 30; ++line)
        form.rules.description += "Long prose stays inside this preview.\t999\r";
    const std::array forms = {form};
    const mm8::ClassFormCatalog classes(GameTitle::MM8, copyProfileNativeClasses(*native.classForms), forms);
    mm8::CustomRecruitDefinition registered;
    registered.identity = {"test.preview:registered", 1};
    registered.name = "Wayfarer";
    registered.classType = CLASS_MM8_KNIGHT;
    registered.classForm = form.identity.form;
    registered.portrait = registered.voice = recruitFace(native.portraits, registered.classType);
    registered.level = 3;
    auto legacy = registered;
    legacy.identity.id = "test.preview:native";
    legacy.name = "Native recruit";
    legacy.classForm.reset();
    const std::array definitions = {registered, legacy};
    const std::array instances = {
        mm8::CustomRecruitInstance{"test.preview:alpha", registered.identity.id, 1},
        mm8::CustomRecruitInstance{"test.preview:beta", legacy.identity.id, 1},
    };
    mm8::CustomRecruitRules rules;
    rules.classForms = classes;
    const MM8ExtendedCharacterContext context{native.portraits, native.inventory, native.presentation, native.beacons};
    const mm8::CustomRecruitCatalog recruits(definitions, instances, context, rules);
    const Blob games = dfs->read("data/games.lod");
    MM8SessionResourceInputs inputs{games, native.portraits, *pItemTable, *pMapTable, *pPortraitFrameTable, *pNPCStats,
        *pOverlayTable, *pMonsterStats, *pMonsterList, *pObjectTable, *pSpriteFrameTable, *pSpellStats, *pHostilityTable};
    inputs.additionalNpcDomains = native.additionalNpcDomains;
    inputs.classForms = &classes;
    inputs.customRecruits = &recruits;
    auto replacement = std::make_unique<MM8SessionResourceBundle>(GameTitle::MM8, inputs);
    auto previous = std::move(engine->_mm8SessionResources);
    engine->_mm8SessionResources = std::move(replacement);
    ScopeGuard restore([&] { game.goToMainMenu(); engine->_mm8SessionResources = std::move(previous); });

    enterCustomRecruitInn(game);
    game.pressGuiButton("MM8Inn_ConfiguredRecruits");
    game.tick();
    const auto gold = pParty->GetGold();
    auto drawn = tapes.drawnTexts();
    auto selectConfigured = [&](std::string_view instance) {
        const auto button = std::ranges::find_if(window_SpeakInHouse->vButtons, [&](const GUIButton *candidate) {
            return candidate->id.starts_with("MM8Inn_ConfiguredOffer") && candidate->label.find(instance) != std::string::npos;
        });
        ASSERT_NE(button, window_SpeakInHouse->vButtons.end());
        const std::string id = (*button)->id;
        game.pressGuiButton(id);
        game.tick(2);
    };
    test.startTaping();
    selectConfigured("test.preview:alpha");
    test.stopTaping();
    const auto registeredText = drawn.flatten();
    EXPECT_TRUE(std::ranges::any_of(registeredText, [](const DrawnText &line) {
        return line.position == Pointi(200, 168) && line.text.starts_with("Registered Wayfarer");
    }));
    std::string descriptionText;
    for (const auto &line : registeredText)
        if (line.position.x == 200 && line.position.y >= 208 && line.position.y < 280)
            descriptionText += line.text + ' ';
    EXPECT_TRUE(descriptionText.starts_with("Configured description marker."));
    EXPECT_TRUE(std::ranges::any_of(registeredText, [](const DrawnText &line) {
        return line.position.x == 200 && line.position.y >= 168 && line.position.y < 280 && line.text.ends_with("...");
    }));
    for (const auto &line : registeredText) {
        if (line.position.x != 200 || line.position.y < 144 || line.position.y >= 340)
            continue;
        EXPECT_LE(line.position.x + assets->pFontArrus->GetLineWidth(line.text), 428);
        EXPECT_LE(line.position.y + assets->pFontArrus->GetHeight(), 332);
        EXPECT_EQ(line.text.find_first_of("\t\r\f"), std::string::npos);
        EXPECT_EQ(line.text.find("test.preview:"), std::string::npos);
        if (line.position.y >= 168 && line.position.y < 204)
            EXPECT_NE(line.text, nativeName);
    }
    if (capturePath) {
        ASSERT_TRUE(isOffscreenCapturePath(capturePath));
        writeOffscreenCapture(capturePath, drawOffscreenGameFrame(game, true));
    }
    test.startTaping();
    selectConfigured("test.preview:beta");
    test.stopTaping();
    const auto allText = drawn.flatten();
    EXPECT_TRUE(std::ranges::any_of(std::span(allText).subspan(registeredText.size()), [&](const DrawnText &line) {
        return line.position == Pointi(200, 168) && line.text == nativeName;
    }));
    EXPECT_EQ(pParty->pCharacters.rosterSize(), freshRosterSize());
    EXPECT_FALSE(pParty->pCharacters.mm8RosterForInstance("test.preview:alpha"));
    EXPECT_FALSE(pParty->pCharacters.mm8RosterForInstance("test.preview:beta"));
    EXPECT_EQ(pParty->GetGold(), gold);
}

GAME_TEST(MM8CustomRecruits, ConfiguredPreviewResolvesFormAndBoundsLongProseBeforeAdmission) {
    checkConfiguredPreview(game, test, tapes, nullptr);
}

GAME_TEST(MM8CustomRecruits, DISABLED_ConfiguredClassPreviewCapture) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM8);
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *path = std::getenv("MM8_OFFSCREEN_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    checkConfiguredPreview(game, test, tapes, path);
}

GAME_TEST(MM8CustomRecruits, CharacterRecordDismissRetainsConfiguredBodyAndInnRehireReceipt) {
    game.goToMainMenu();
    auto replacement = customRecruitProvider();
    auto previous = std::move(engine->_mm8SessionResources);
    engine->_mm8SessionResources = std::move(replacement);
    ScopeGuard restore([&] { game.goToMainMenu(); engine->_mm8SessionResources = std::move(previous); });
    createCustomRecruitHero(game);
    pParty->SetGold(200);
    enterCustomRecruitInn(game);
    selectCustomOffer(game, "Extra Knight");
    game.pressGuiButton("MM8Inn_Hire");
    game.tick();
    ASSERT_EQ(pParty->pCharacters.size(), 2u);
    const size_t roster = pParty->pCharacters.rosterIdAt(1);
    auto &member = pParty->pCharacters[1];
    member.health = 17;
    member.uSkillPoints = 5;
    auto item = mm8::addItemById(&member.inventory, static_cast<ItemId>(1));
    ASSERT_TRUE(item);
    item->mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 0xA5);
    game.pressGuiButton("MM8Inn_Exit");
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_2);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_I);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_CHARACTERS);
    ASSERT_EQ(current_character_screen_window, WINDOW_CHARACTER_INVENTORY);
    game.pressGuiButton("CharacterWindow_Dismiss");
    game.tick();
    EXPECT_EQ(pParty->pCharacters.size(), 2u);
    game.pressGuiButton("CharacterWindow_Dismiss");
    game.tick();
    ASSERT_EQ(pParty->pCharacters.size(), 1u);
    EXPECT_FALSE(pParty->pCharacters.activeIndexForRoster(roster));
    EXPECT_TRUE(pParty->pCharacters.mm8FirstHirePaid(roster));
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    enterCustomRecruitInn(game);
    selectCustomOffer(game, "Extra Knight");
    game.pressGuiButton("MM8Inn_Hire");
    game.tick();
    ASSERT_EQ(pParty->pCharacters.size(), 2u);
    EXPECT_EQ(pParty->GetGold(), 200);
    EXPECT_EQ(&pParty->pCharacters[1], &member);
    EXPECT_EQ(member.health, 17);
    EXPECT_EQ(member.uSkillPoints, 5);
    const auto retained = member.inventory.find(static_cast<ItemId>(1));
    ASSERT_TRUE(retained);
    ASSERT_TRUE(retained->mm8RawRecord);
    EXPECT_EQ(retained->mm8RawRecord->rawByte(MM8ItemByte::PADDING), 0xA5);
}

GAME_TEST(MM8CustomRecruits, FullPartyRefusesEveryHireUntilAMemberLeavesThenTheRecruitTakesTheFifthSlot) {
    // A full party refuses a configured recruit on every try, also after leaving the Inn and coming back, without
    // recording her first hire. Dismissing a member frees the fifth slot for her, and she joins for free.
    game.goToMainMenu();
    auto replacement = customRecruitProvider();
    auto previous = std::move(engine->_mm8SessionResources);
    engine->_mm8SessionResources = std::move(replacement);
    ScopeGuard restore([&] { game.goToMainMenu(); engine->_mm8SessionResources = std::move(previous); });
    createCustomRecruitHero(game);
    const auto knight = pParty->pCharacters.mm8RosterForInstance("test.extra:alpha");
    const auto cleric = pParty->pCharacters.mm8RosterForInstance("test.extra:beta");
    ASSERT_TRUE(knight);
    ASSERT_TRUE(cleric);
    hireNativesAndKnight(game, {2, 3, 4}, *knight);
    ASSERT_FALSE(::testing::Test::HasFatalFailure());
    auto order = tapes.custom(customRecruitOrder);
    auto gold = tapes.gold();
    auto receipts = tapes.custom([knight = *knight, cleric = *cleric] { return customRecruitReceipts(knight, cleric); });
    auto status = tapes.statusBar();
    test.startTaping();
    game.tick();
    hireCustomOffer(game, "Extra Cleric");
    game.pressGuiButton("MM8Inn_Hire");
    game.tick();
    game.pressGuiButton("MM8Inn_Exit");
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    enterCustomRecruitInn(game);
    hireCustomOffer(game, "Extra Cleric");
    game.pressGuiButton("Game_Character4");
    game.tick();
    dismissCustomRecruit(game);
    hireCustomOffer(game, "Extra Cleric");
    test.stopTaping();
    EXPECT_EQ(order, tape(std::vector<size_t>{0, 2, 3, 4, *knight}, std::vector<size_t>{0, 2, 3, *knight},
        std::vector<size_t>{0, 2, 3, *knight, *cleric}));
    EXPECT_EQ(gold, tape(200));
    EXPECT_EQ(receipts, tape(std::vector<int>{1, 0}, std::vector<int>{1, 1}));
    EXPECT_CONTAINS(status, std::string("Your party is full."));
}

GAME_TEST(MM8CustomRecruits, FifthSlotRecruitKeepsHerBodyThroughATempleTripAndAFifthSlotRehire) {
    // A configured recruit in the fifth slot keeps her place, inventory and paid receipt through a trip into the
    // Abandoned Temple and back. Dismissing her from the fifth slot and hiring her again is free and keeps the same body.
    game.goToMainMenu();
    auto replacement = customRecruitProvider();
    auto previous = std::move(engine->_mm8SessionResources);
    engine->_mm8SessionResources = std::move(replacement);
    ScopeGuard restore([&] { game.goToMainMenu(); engine->_mm8SessionResources = std::move(previous); });
    createCustomRecruitHero(game);
    const auto knight = pParty->pCharacters.mm8RosterForInstance("test.extra:alpha");
    const auto cleric = pParty->pCharacters.mm8RosterForInstance("test.extra:beta");
    ASSERT_TRUE(knight);
    ASSERT_TRUE(cleric);
    hireNativesAndKnight(game, {2, 3}, *knight);
    ASSERT_FALSE(::testing::Test::HasFatalFailure());
    hireCustomOffer(game, "Extra Cleric");
    ASSERT_EQ(customRecruitOrder(), (std::vector<size_t>{0, 2, 3, *knight, *cleric}));
    ASSERT_EQ(pParty->GetGold(), 200);
    Character &fifth = pParty->pCharacters.rosterAt(*cleric);
    auto marked = mm8::addItemById(&fifth.inventory, static_cast<ItemId>(1)); // Declared retained-inventory marker.
    ASSERT_TRUE(marked);
    ASSERT_TRUE(marked->mm8RawRecord);
    marked->mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 0xA5);
    game.pressGuiButton("MM8Inn_Exit");
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    const bool noDamage = engine->config->debug.NoDamage.value();
    ScopeGuard restoreDamage([&] { engine->config->debug.NoDamage.setValue(noDamage); });
    engine->config->debug.NoDamage.setValue(true); // Protection during actual-door placement, not combat acceptance.
    const MapId island = pMapTable->GetMapInfo("out01.odm");
    const MapId temple = pMapTable->GetMapInfo("d05.blv");
    ASSERT_EQ(engine->_currentLoadedMapId, island);
    auto order = tapes.custom(customRecruitOrder);
    auto gold = tapes.gold();
    auto items = tapes.custom([cleric = *cleric] { return customRecruitItems(cleric); });
    auto receipts = tapes.custom([knight = *knight, cleric = *cleric] { return customRecruitReceipts(knight, cleric); });
    auto maps = tapes.map();
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, temple));
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, island));
    enterCustomRecruitInn(game);
    game.pressGuiButton("Game_Character5");
    game.tick();
    dismissCustomRecruit(game);
    hireCustomOffer(game, "Extra Cleric");
    test.stopTaping();
    EXPECT_EQ(order, tape(std::vector<size_t>{0, 2, 3, *knight, *cleric}, std::vector<size_t>{0, 2, 3, *knight},
        std::vector<size_t>{0, 2, 3, *knight, *cleric}));
    EXPECT_EQ(gold, tape(200));
    EXPECT_EQ(items.front().size(), 1u);
    EXPECT_EQ(items, tape(items.front()));
    EXPECT_EQ(receipts, tape(std::vector<int>{1, 1}));
    EXPECT_EQ(maps, tape(island, temple, island));
    EXPECT_EQ(&pParty->pCharacters[4], &fifth);
}

GAME_TEST(MM8CustomRecruits, QuestRecruitIsOfferedOnlyOnceTheFirstDeliveryIsHandedIn) {
    // A configured recruit who needs a quest bit isn't offered at the Inn until the party earns it. Handing in the first
    // Dagger Wound delivery earns her bit, and she then joins.
    game.goToMainMenu();
    const auto &native = engine->_mm8SessionResources->view();
    auto replacement = manifestRecruitProvider(native, recruitManifest(native.portraits, {
        {"test.extra:alpha", "test.extra:knight", "Extra Knight", CLASS_MM8_KNIGHT, ""},
        {"test.extra:courier", "test.extra:courier", "Extra Courier", CLASS_MM8_CLERIC,
         fmt::format(R"(,"requiredQuestBit":{})", std::to_underlying(firstDeliveryDone))}}), *native.classForms);
    auto previous = std::move(engine->_mm8SessionResources);
    engine->_mm8SessionResources = std::move(replacement);
    ScopeGuard restore([&] { game.goToMainMenu(); engine->_mm8SessionResources = std::move(previous); });
    createCustomRecruitHero(game);
    const auto courier = pParty->pCharacters.mm8RosterForInstance("test.extra:courier");
    ASSERT_TRUE(courier);
    auto offers = tapes.custom(innOfferNames);
    auto order = tapes.custom(customRecruitOrder);
    auto delivered = tapes.questBit(firstDeliveryDone);
    auto paid = tapes.custom([courier = *courier] { return pParty->pCharacters.mm8FirstHirePaid(courier); });
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(enterCustomRecruitInn(game));
    game.pressGuiButton("MM8Inn_Exit");
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_NO_FATAL_FAILURE(enterFirstMapHouse(game, static_cast<HouseId>(173)));
    ASSERT_NO_FATAL_FAILURE(selectHouseResident(game, 1));
    ASSERT_NO_FATAL_FAILURE(pressNpcTopic(game, DIALOGUE_SCRIPTED_LINE_2)); // The resident tells of the delivery.
    ASSERT_NO_FATAL_FAILURE(pressNpcTopic(game, DIALOGUE_SCRIPTED_LINE_2)); // The resident hands over the item to deliver.
    ASSERT_NO_FATAL_FAILURE(leaveHouse(game)); // Leaving puts the held item into the hero's pack.
    ASSERT_NO_FATAL_FAILURE(enterFirstMapHouse(game, static_cast<HouseId>(237)));
    ASSERT_NO_FATAL_FAILURE(selectHouseResident(game, 32));
    ASSERT_NO_FATAL_FAILURE(pressNpcTopic(game, DIALOGUE_SCRIPTED_LINE_3)); // The hand-in runs global event 12.
    ASSERT_NO_FATAL_FAILURE(pressNpcTopic(game, DIALOGUE_SCRIPTED_LINE_3));
    ASSERT_NO_FATAL_FAILURE(pressNpcTopic(game, DIALOGUE_MM8_RECRUIT_JOIN));
    if (current_screen_type == SCREEN_HOUSE)
        ASSERT_NO_FATAL_FAILURE(leaveHouse(game));
    ASSERT_NO_FATAL_FAILURE(enterCustomRecruitInn(game));
    hireCustomOffer(game, "Extra Courier");
    test.stopTaping();
    const std::vector<std::string> none;
    EXPECT_EQ(offers, tape(none, innRows({"Extra Knight"}), none, innRows({"Extra Knight", "Extra Courier"}), innRows({"Extra Knight"})));
    EXPECT_EQ(delivered, tape(false, true));
    EXPECT_EQ(order, tape(std::vector<size_t>{0}, std::vector<size_t>{0, 2}, std::vector<size_t>{0, 2, *courier}));
    EXPECT_EQ(paid, tape(false, true));
}

GAME_TEST(MM8CustomRecruits, RecruitWhoseFileStillSetsAFeeJoinsAPartyWithNoGold) {
    // A configured recruit joins a party with no gold, also when her recruits.json still sets a hiring fee, and the Inn
    // shows no fee while she is selected.
    game.goToMainMenu();
    auto replacement = customRecruitProvider();
    auto previous = std::move(engine->_mm8SessionResources);
    engine->_mm8SessionResources = std::move(replacement);
    ScopeGuard restore([&] { game.goToMainMenu(); engine->_mm8SessionResources = std::move(previous); });
    createCustomRecruitHero(game);
    const auto knight = pParty->pCharacters.mm8RosterForInstance("test.extra:alpha");
    ASSERT_TRUE(knight);
    pParty->SetGold(0);
    ASSERT_NO_FATAL_FAILURE(enterCustomRecruitInn(game));
    auto order = tapes.custom(customRecruitOrder);
    auto gold = tapes.gold();
    auto paid = tapes.custom([knight = *knight] { return pParty->pCharacters.mm8FirstHirePaid(knight); });
    auto status = tapes.statusBar();
    auto drawn = tapes.drawnTexts();
    test.startTaping();
    game.tick();
    hireCustomOffer(game, "Extra Knight");
    test.stopTaping();
    EXPECT_EQ(order, tape(std::vector<size_t>{0}, std::vector<size_t>{0, *knight}));
    EXPECT_EQ(gold, tape(0));
    EXPECT_EQ(paid, tape(false, true));
    EXPECT_MISSES(status, localization->str(LSTR_YOU_DONT_HAVE_ENOUGH_GOLD));
    const auto text = drawn.flatten();
    const std::string summaryName = fmt::format("{}: {}", localization->str(LSTR_NAME), "Extra Knight");
    EXPECT_TRUE(std::ranges::any_of(text, [&](const DrawnText &line) { return line.text == summaryName; }));
    EXPECT_FALSE(std::ranges::any_of(text, [](const DrawnText &line) { return line.text.find("Hiring fee") != std::string::npos; }));
}

GAME_TEST(MM8CustomRecruits, StartingKitArrivesIdentifiedInThePackEvenWhenTheClassCannotUseIt) {
    // A configured recruit joins with the items her recruits.json lists, identified in her pack in the listed order.
    // A Cleric's kit can hold a sword, which a Cleric can't learn to use.
    constexpr ItemId mace = static_cast<ItemId>(66); // MM8's plain Mace.
    constexpr ItemId longsword = static_cast<ItemId>(1); // MM8's plain Longsword.
    game.goToMainMenu();
    const auto &native = engine->_mm8SessionResources->view();
    auto replacement = manifestRecruitProvider(native, recruitManifest(native.portraits, {
        {"test.extra:beta", "test.extra:cleric", "Extra Cleric", CLASS_MM8_CLERIC, "",
         fmt::format("[{},{}]", std::to_underlying(mace), std::to_underlying(longsword))}}), *native.classForms);
    auto previous = std::move(engine->_mm8SessionResources);
    engine->_mm8SessionResources = std::move(replacement);
    ScopeGuard restore([&] { game.goToMainMenu(); engine->_mm8SessionResources = std::move(previous); });
    createCustomRecruitHero(game);
    const auto cleric = pParty->pCharacters.mm8RosterForInstance("test.extra:beta");
    ASSERT_TRUE(cleric);
    ASSERT_EQ(pParty->pCharacters.rosterAt(*cleric).maxSkillMastery(SKILL_SWORD), MASTERY_NONE);
    ASSERT_NE(pParty->pCharacters.rosterAt(*cleric).maxSkillMastery(SKILL_MACE), MASTERY_NONE);
    ASSERT_NO_FATAL_FAILURE(enterCustomRecruitInn(game));
    auto order = tapes.custom(customRecruitOrder);
    auto pack = tapes.custom([] {
        // Items of the member in party slot 2, with whether each one is identified and in the backpack.
        std::vector<std::tuple<ItemId, bool, bool>> result;
        if (pParty->pCharacters.size() > 1)
            for (const auto entry : pParty->pCharacters[1].inventory.entries())
                result.emplace_back(entry->itemId, entry->IsIdentified(), entry.zone() == INVENTORY_ZONE_GRID);
        return result;
    });
    test.startTaping();
    game.tick();
    hireCustomOffer(game, "Extra Cleric");
    test.stopTaping();
    EXPECT_EQ(order, tape(std::vector<size_t>{0}, std::vector<size_t>{0, *cleric}));
    EXPECT_EQ(pack, tape(std::vector<std::tuple<ItemId, bool, bool>>{},
        std::vector<std::tuple<ItemId, bool, bool>>{{mace, true, true}, {longsword, true, true}}));
}

GAME_TEST(MM8CustomRecruits, PlacedRecruitJoinsAtHerInnAndRejoinsAnotherInnAfterAReload) {
    // A configured recruit placed at the Ravenshore Inn isn't offered at Dagger Wound before her first hire. She joins at
    // Ravenshore and leaves the offers. A reload keeps her in the party with her first hire settled, and once she is
    // dismissed at Dagger Wound she is offered there and rejoins.
    game.goToMainMenu();
    const auto &native = engine->_mm8SessionResources->view();
    auto replacement = manifestRecruitProvider(native, recruitManifest(native.portraits, {
        {"test.extra:alpha", "test.extra:knight", "Extra Knight", CLASS_MM8_KNIGHT,
         fmt::format(R"(,"placement":{{"house":{},"map":"out02.odm"}})", std::to_underlying(customRecruitInn))},
        {"test.extra:beta", "test.extra:cleric", "Extra Cleric", CLASS_MM8_CLERIC, ""}}), *native.classForms);
    auto previous = std::move(engine->_mm8SessionResources);
    engine->_mm8SessionResources = std::move(replacement);
    ScopeGuard restore([&] { game.goToMainMenu(); engine->_mm8SessionResources = std::move(previous); });
    createCustomRecruitHero(game);
    const auto knight = pParty->pCharacters.mm8RosterForInstance("test.extra:alpha");
    ASSERT_TRUE(knight);
    const MapId daggerWound = pMapTable->GetMapInfo("out01.odm");
    const MapId ravenshore = pMapTable->GetMapInfo("out02.odm");
    auto offers = tapes.custom(innOfferNames);
    auto order = tapes.custom(customRecruitOrder);
    auto paid = tapes.custom([knight = *knight] { return pParty->pCharacters.mm8FirstHirePaid(knight); });
    auto maps = tapes.map();
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(enterCustomRecruitInn(game));
    pack_test::enterOutdoorHouse(game, "out02.odm", customRecruitInn, ravenshoreInnDoor);
    hireCustomOffer(game, "Extra Knight");
    game.goToGame();
    ASSERT_NO_FATAL_FAILURE(reloadCapturedSession(game));
    pack_test::enterOutdoorHouse(game, "out01.odm", customRecruitInn);
    game.pressGuiButton("Game_Character2");
    game.tick();
    dismissCustomRecruit(game);
    hireCustomOffer(game, "Extra Knight");
    test.stopTaping();
    const std::vector<std::string> none;
    const std::vector<std::string> cleric = innRows({"Extra Cleric"});
    const std::vector<std::string> both = innRows({"Extra Knight", "Extra Cleric"});
    EXPECT_EQ(offers, tape(none, cleric, none, both, cleric, none, cleric, both, cleric));
    EXPECT_EQ(order, tape(std::vector<size_t>{0}, std::vector<size_t>{0, *knight}, std::vector<size_t>{0}, std::vector<size_t>{0, *knight}));
    EXPECT_EQ(paid, tape(false, true));
    EXPECT_EQ(maps, tape(daggerWound, ravenshore, daggerWound));
}

GAME_TEST(MM8CustomRecruits, RecruitWhoseClassOptionIsOffIsNeverOffered) {
    // A configured recruit whose class comes from the Dragoon or the Enhanced Minotaur option is left out while that
    // option is off, at the Inn and among the recruits a campaign can add. With the option on she is offered and joins
    // with that class.
    game.goToMainMenu();
    auto previous = std::move(engine->_mm8SessionResources);
    ScopeGuard restore([&] { game.goToMainMenu(); engine->_mm8SessionResources = std::move(previous); });
    const auto &native = previous->view();
    const auto nativeClasses = copyProfileNativeClasses(*native.classForms);
    const auto bull = mm8::enhancedMinotaurClass(mm8::EnhancedMinotaurPath::MINOTAUR_PATH_LIGHT, false);
    const std::string manifest = recruitManifest(native.portraits, {
        {"test.extra:alpha", "test.extra:knight", "Extra Knight", CLASS_MM8_KNIGHT, ""},
        {"test.extra:bull", "test.extra:bull", "Extra Bull", CLASS_MM8_MINOTAUR, classFormField(*bull.form)},
        {"test.extra:lancer", "test.extra:lancer", "Extra Lancer", CLASS_MM8_KNIGHT, classFormField(*mm8::dragoonClass(false).form)}});
    const auto dragoonForms = mm8::dragoonForms(nativeClasses);
    const auto minotaurForms = mm8::enhancedMinotaurForms(nativeClasses);
    struct OptionCase {
        std::vector<mm8::ClassFormDefinition> forms; // Registered forms of the options that are on.
        std::vector<std::string_view> offers; // Configured recruits on the Inn's offer rows.
        std::string recruit;
        mm8::ClassFormIdentity identity;
    };
    const std::array<OptionCase, 3> cases = {{
        {{}, {"Extra Knight"}, "Extra Knight", {*mm8::nativeClass(CLASS_MM8_KNIGHT), std::nullopt}},
        {std::vector<mm8::ClassFormDefinition>(dragoonForms.begin(), dragoonForms.end()), {"Extra Knight", "Extra Lancer"}, "Extra Lancer",
         mm8::dragoonClass(false)},
        {std::vector<mm8::ClassFormDefinition>(minotaurForms.begin(), minotaurForms.end()), {"Extra Knight", "Extra Bull"}, "Extra Bull", bull},
    }};
    for (const OptionCase &option : cases) {
        SCOPED_TRACE(option.recruit);
        const mm8::ClassFormCatalog classes(GameTitle::MM8, nativeClasses, option.forms);
        engine->_mm8SessionResources = manifestRecruitProvider(native, manifest, classes);
        createCustomRecruitHero(game);
        ASSERT_NO_FATAL_FAILURE(enterCustomRecruitInn(game));
        auto offers = tapes.custom(innOfferNames);
        auto configured = tapes.custom(innOffersConfiguredRecruits);
        auto roster = tapes.custom([] { return pParty->pCharacters.rosterSize(); });
        auto classesTape = tapes.custom(recruitedClasses);
        test.startTaping();
        game.tick();
        hireCustomOffer(game, option.recruit);
        test.stopTaping();
        auto remaining = option.offers;
        std::erase(remaining, option.recruit);
        EXPECT_EQ(offers, tape(innRows(option.offers), innRows(remaining)));
        EXPECT_EQ(configured, tape(false));
        EXPECT_EQ(roster, tape(option.forms.empty() ? size_t{51} : size_t{52}));
        EXPECT_EQ(classesTape, tape(std::vector<mm8::ClassFormIdentity>{}, std::vector<mm8::ClassFormIdentity>{option.identity}));
        game.goToMainMenu();
    }
}

GAME_TEST(MM8CustomRecruits, SessionModsExplainsMissingRecruitDependencies) {
    // Session mods could show no recruits with no indication that class options kept them out of the Inn.
    game.goToMainMenu();
    auto previous = std::move(engine->_mm8SessionResources);
    ScopeGuard restore([&] { game.goToMainMenu(); engine->_mm8SessionResources = std::move(previous); });
    const auto &native = previous->view();
    const auto nativeClasses = copyProfileNativeClasses(*native.classForms);
    const auto bull = mm8::enhancedMinotaurClass(mm8::EnhancedMinotaurPath::MINOTAUR_PATH_LIGHT, false);
    const std::string manifest = recruitManifest(native.portraits, {
        {"test.extra:bull", "test.extra:bull", "Extra Bull", CLASS_MM8_MINOTAUR, classFormField(*bull.form)},
        {"test.extra:lancer", "test.extra:lancer", "Extra Lancer", CLASS_MM8_KNIGHT, classFormField(*mm8::dragoonClass(false).form)
            + R"(,"appearance":{"id":"test.extra:missing-look","version":1})"}});
    const auto dragoonForms = mm8::dragoonForms(nativeClasses);
    const auto minotaurForms = mm8::enhancedMinotaurForms(nativeClasses);
    std::vector<mm8::ClassFormDefinition> bothForms(dragoonForms.begin(), dragoonForms.end());
    bothForms.insert(bothForms.end(), minotaurForms.begin(), minotaurForms.end());
    const std::string missingBoth = "Custom recruits need: Dragoon class, Enhanced Minotaur";
    const std::string missingArt = "Recruit art missing: Native fallback";
    for (bool enabled : {false, true}) {
        SCOPED_TRACE(enabled);
        const auto forms = enabled ? std::span<const mm8::ClassFormDefinition>(bothForms) : std::span<const mm8::ClassFormDefinition>();
        const mm8::ClassFormCatalog classes(GameTitle::MM8, nativeClasses, forms);
        engine->_mm8SessionResources = manifestRecruitProvider(native, manifest, classes);
        createCustomRecruitHero(game);
        ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
        auto texts = tapes.allGUIWindowsText();
        test.startTaping();
        game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
        ASSERT_EQ(current_screen_type, SCREEN_MENU);
        game.pressGuiButton("GameMenu_SessionMods");
        game.tick(2); // The pause menu handles its message after the first draw.
        ASSERT_NE(pGUIWindow_CurrentMenu, nullptr);
        ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_MM7_SESSION_MODS);
        if (enabled) {
            EXPECT_CONTAINS(texts.back(), std::string("Custom recruits: 2 loaded"));
            EXPECT_MISSES(texts.back(), missingBoth);
            EXPECT_CONTAINS(texts.back(), missingArt);
        } else {
            EXPECT_CONTAINS(texts.back(), std::string("Custom recruits: None"));
            EXPECT_CONTAINS(texts.back(), missingBoth);
            EXPECT_MISSES(texts.back(), missingArt);
        }
        test.stopTaping();
        game.goToMainMenu();
    }
}

GAME_TEST(MM8CustomRecruits, InnsOfferOnlyTheirNativeResidentsWithoutARecruitsFile) {
    // Without a recruits.json, both Adventurer's Inns should offer a new party only their native residents, and the
    // Dragoon option's Valkyrie at Ravenshore. With one, the file's recruit should join them at Dagger Wound.
    ASSERT_FALSE(ufs->exists(mm8::customRecruitManifestPath));
    const bool dragoon = mm8::mods::dragoonClassEnabled(GameTitle::MM8);
    const std::vector<std::string> none;
    for (bool manifest : {false, true}) {
        SCOPED_TRACE(manifest);
        test.prepareForNextTest();
        std::unique_ptr<MM8SessionResourceBundle> previous;
        if (manifest) {
            auto replacement = customRecruitProvider();
            previous = std::move(engine->_mm8SessionResources);
            engine->_mm8SessionResources = std::move(replacement);
        }
        ScopeGuard restore([&] {
            if (previous) {
                game.goToMainMenu();
                engine->_mm8SessionResources = std::move(previous);
            }
        });
        createCustomRecruitHero(game);
        auto offers = tapes.custom(innOfferNames);
        test.startTaping();
        game.tick();
        ASSERT_NO_FATAL_FAILURE(enterCustomRecruitInn(game));
        if (!manifest)
            pack_test::enterOutdoorHouse(game, "out02.odm", customRecruitInn, ravenshoreInnDoor);
        test.stopTaping();
        if (manifest) {
            EXPECT_EQ(offers, tape(none, innRows({"Extra Knight"})));
        } else {
            const std::vector<std::string_view> ravenshore = dragoon ? std::vector<std::string_view>{"Valkyrie"} : std::vector<std::string_view>{};
            EXPECT_EQ(offers, tape(none, innRows({}), none, innRows(ravenshore)));
        }
    }
}
