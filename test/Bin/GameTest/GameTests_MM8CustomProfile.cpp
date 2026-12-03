#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ClassPackTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/MM8/MM8CustomRecruits.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/MM8ExtendedRoster.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Snapshots/MM8SessionBacking.h"

#include "GUI/GUIProgressBar.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UICharacter.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UISaveLoad.h"

#include "Utility/Exception.h"

// These exact disabled tests use an externally created disposable native profile. The manifest must exist before
// engine initialization. No resource-bundle replacement, RAM loader override or late definition publication occurs.
static constexpr std::string_view alphaId = "test.extra:alpha";
static constexpr std::string_view betaId = "test.extra:beta";

static void createCustomProfileHero(EngineController &game) {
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
    game.tick(12);
    if (current_screen_type == SCREEN_NPC_DIALOGUE) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick(2);
    }
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

static void finishCustomProfileLoad(EngineController &game) {
    bool observed = false;
    for (int frame = 0; frame < 600; ++frame) {
        observed |= pGameLoadingUI_ProgressBar->IsActive();
        if (current_screen_type == SCREEN_NPC_DIALOGUE) {
            observed = true;
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        }
        if (observed && !pGameLoadingUI_ProgressBar->IsActive() && !(engineFlags & ENGINE_SKIP_NEXT_USER_INPUT)) {
            game.tick(2);
            ASSERT_EQ(current_screen_type, SCREEN_GAME);
            return;
        }
        game.tick();
    }
    throw Exception("Custom MM8 profile did not reach settled loaded input");
}

static void loadCustomProfile(EngineController &game, std::string_view name) {
    game.goToMainMenu();
    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_LOADGAME);
    const auto &slots = saveLoadMenu()->slots();
    const auto found = std::ranges::find(slots, name, &SavegameSlot::fileName);
    ASSERT_NE(found, slots.end());
    game.pressGuiButton(fmt::format("LoadMenu_Slot{}", found - slots.begin()));
    game.tick(2);
    game.pressGuiButton("LoadMenu_Load");
    finishCustomProfileLoad(game);
    EXPECT_EQ(engine->_lastLoadedSaveFileName, name);
}

static void saveCustomProfile(EngineController &game, bool firstSave) {
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_SAVEGAME);
    if (!firstSave)
        ASSERT_EQ(saveLoadMenu()->selectedSlot().fileName, "save000.mm8");
    game.pressGuiButton("SaveMenu_Save");
    if (firstSave) {
        game.tick(3);
        for (PlatformKey key : {PlatformKey::KEY_C, PlatformKey::KEY_U, PlatformKey::KEY_S, PlatformKey::KEY_T}) {
            game.pressAndReleaseKey(key);
            game.tick();
        }
        game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    }
    game.tick(8);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_TRUE(ufs->exists("saves/save000.mm8"));
    EXPECT_EQ(engine->_lastLoadedSaveFileName, "save000.mm8");
}

static void assertCustomProfileProvider(bool changedManifest) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(mm8::testing::hasLoadGameOverride());
    ASSERT_TRUE(ufs->exists(mm8::customRecruitManifestPath));
    const auto *catalog = engine->_mm8SessionResources->view().customRecruits;
    ASSERT_NE(catalog, nullptr);
    const auto alpha = catalog->findDefinition("test.extra:knight");
    const auto beta = catalog->findDefinition("test.extra:cleric");
    ASSERT_TRUE(alpha);
    ASSERT_TRUE(beta);
    EXPECT_EQ(alpha->identity.definitionVersion, 1u);
    EXPECT_EQ(beta->identity.definitionVersion, 2u);
    if (changedManifest) {
        EXPECT_EQ(alpha->name, "Changed Alpha");
        EXPECT_EQ(beta->name, "Changed Beta");
        EXPECT_EQ(alpha->level, 9);
        EXPECT_EQ(beta->level, 10);
        EXPECT_EQ(catalog->instances().size(), 3u);
        EXPECT_EQ(catalog->instances().front().instanceId, "test.extra:aardvark");
    } else {
        EXPECT_EQ(alpha->name, "Profile Alpha");
        EXPECT_EQ(beta->name, "Profile Beta");
        EXPECT_EQ(catalog->instances().size(), 2u);
    }
}

static void assertCustomProfileState(const Party &party, bool customOnly) {
    ASSERT_EQ(party.pCharacters.rosterSize(), 52u);
    const auto alpha = party.pCharacters.mm8RosterForInstance(alphaId);
    const auto beta = party.pCharacters.mm8RosterForInstance(betaId);
    ASSERT_TRUE(alpha);
    ASSERT_TRUE(beta);
    EXPECT_EQ(*alpha, 50u);
    EXPECT_EQ(*beta, 51u);
    EXPECT_FALSE(party.pCharacters.mm8RosterForInstance("test.extra:aardvark"));
    EXPECT_TRUE(party.pCharacters.mm8FirstHirePaid(*alpha));
    EXPECT_TRUE(party.pCharacters.mm8FirstHirePaid(*beta));
    const Character &first = party.pCharacters.rosterAt(*alpha);
    const Character &second = party.pCharacters.rosterAt(*beta);
    EXPECT_EQ(first.name, "Retained Alpha");
    EXPECT_EQ(second.name, "Retained Beta");
    EXPECT_EQ(first.uLevel, 6);
    EXPECT_EQ(second.uLevel, 7);
    EXPECT_EQ(first.health, 17);
    EXPECT_EQ(first.mana, 0);
    EXPECT_EQ(first.experience, 24000);
    EXPECT_EQ(first.uSkillPoints, 37u);
    EXPECT_EQ(first.mm8Biography, "Retained Alpha history survives changed defaults.");
    EXPECT_EQ(static_cast<uint16_t>(first.sResFireBase), 0xC123u);
    EXPECT_EQ(static_cast<uint16_t>(first.sResFireBonus), 0xA123u);
    EXPECT_EQ(first.mm8RosterReceiptBit, 0);
    EXPECT_EQ(second.mm8RosterReceiptBit, 0);
    EXPECT_EQ(party.GetGold(), 4321);
    ASSERT_EQ(first.inventory.size(), 1);
    EXPECT_FALSE(first.inventory.entry(0));
    const Item empty = first.inventory.vacantItem(0);
    ASSERT_TRUE(empty.mm8RawRecord);
    EXPECT_EQ(empty.maxCharges, 17);
    EXPECT_EQ(empty.mm8RawRecord->rawByte(MM8ItemByte::MAX_CHARGES), 17);
    EXPECT_EQ(empty.mm8RawRecord->rawByte(MM8ItemByte::PADDING), 0xA5);
    const auto item = first.inventory.entry(2);
    ASSERT_TRUE(item);
    EXPECT_EQ(item->itemId, static_cast<ItemId>(1));
    EXPECT_EQ(item->maxCharges, 17);
    ASSERT_TRUE(item->mm8RawRecord);
    EXPECT_EQ(item->mm8RawRecord->rawByte(MM8ItemByte::PADDING), 0xA5);
    if (customOnly) {
        ASSERT_EQ(party.pCharacters.size(), 2u);
        EXPECT_EQ(party.pCharacters.rosterIdAt(0), *beta);
        EXPECT_EQ(party.pCharacters.rosterIdAt(1), *alpha);
    } else {
        ASSERT_EQ(party.pCharacters.size(), 5u);
        const std::array<size_t, 5> expected = {0, 49, 7, 28, *beta};
        for (size_t slot = 0; slot < expected.size(); ++slot)
            EXPECT_EQ(party.pCharacters.rosterIdAt(slot), expected[slot]);
        EXPECT_FALSE(party.pCharacters.activeIndexForRoster(*alpha));
    }
}

static void assertCustomProfilePacket(std::string_view slot, bool customOnly) {
    const auto candidate = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), slot,
                                               engine->_mm8SessionResources->view());
    ASSERT_TRUE(candidate);
    assertCustomProfileState(candidate->session->party(), customOnly);
    MM8ExtendedRoster extension;
    decodeMM8ExtendedRoster(candidate->session->originalPacket().read(MM8_EXTENDED_ROSTER_ENTRY), GameTitle::MM8, &extension);
    ASSERT_EQ(extension.characters.size(), 2u);
    const auto alpha = std::ranges::find(extension.characters, alphaId, [](const auto &row) { return row.binding.instanceId; });
    ASSERT_NE(alpha, extension.characters.end());
    EXPECT_TRUE(alpha->firstHirePaid);
    EXPECT_EQ(alpha->body.rawItem(0).rawByte(MM8ItemByte::MAX_CHARGES), 17);
    EXPECT_EQ(alpha->body.rawItem(0).rawByte(MM8ItemByte::PADDING), 0xA5);
    EXPECT_EQ(alpha->body.rawItem(2).rawDword(MM8ItemDword::NUMBER), 1);
}

GAME_TEST(MM8CustomProfile, DISABLED_WriteProfile) {
    assertCustomProfileProvider(false);
    createCustomProfileHero(game);
    ASSERT_EQ(pParty->pCharacters.rosterSize(), 52u);
    ASSERT_TRUE(ufs->exists("saves/autosave.mm8"));
    {
        const auto initial = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), "autosave.mm8",
                                                 engine->_mm8SessionResources->view());
        ASSERT_TRUE(initial);
        ASSERT_EQ(initial->session->party().pCharacters.rosterSize(), 52u);
        EXPECT_FALSE(initial->session->party().pCharacters.mm8FirstHirePaid(50));
        EXPECT_FALSE(initial->session->party().pCharacters.mm8FirstHirePaid(51));
    }
    // Explicit synthetic retained-state fixture. Ordinary Inn hire/dismiss/fee controls live in MM8CustomRecruits.
    // Here only fixture construction sets membership/receipts, isolating actual durable save/load routing.
    auto &alpha = pParty->pCharacters.rosterAt(50);
    auto &beta = pParty->pCharacters.rosterAt(51);
    alpha.name = "Retained Alpha";
    beta.name = "Retained Beta";
    alpha.uLevel = 6;
    beta.uLevel = 7;
    alpha.health = 17;
    alpha.mana = 0;
    alpha.experience = 24000;
    alpha.uSkillPoints = 37;
    alpha.mm8Biography = "Retained Alpha history survives changed defaults.";
    alpha.sResFireBase = static_cast<int16_t>(0xC123);
    alpha.sResFireBonus = static_cast<int16_t>(0xA123);
    auto item = mm8::addItemById(&alpha.inventory, static_cast<ItemId>(1));
    ASSERT_TRUE(item);
    ASSERT_EQ(item.index(), 0);
    ASSERT_TRUE(item->mm8RawRecord);
    item->maxCharges = 17;
    item->mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 0xA5);
    const Item moved = alpha.inventory.take(item);
    const auto &definition = engine->_mm8SessionResources->view().inventory.definition(moved.itemId);
    ASSERT_TRUE(alpha.inventory.tryRestoreAt(2, Pointi(0, 0), moved, {moved.itemId, definition.footprint}));
    pParty->pCharacters.setMM8FirstHirePaid(50, true);
    pParty->pCharacters.setMM8FirstHirePaid(51, true);
    game.runGameRoutine([&] {
        pParty->pCharacters.setActiveRosterIds(std::array<size_t, 5>{0, 49, 7, 28, 51});
        pParty->setActiveCharacterIndex(4);
        for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
            GameUI_ReloadPlayerPortraits(slot, pParty->pCharacters[slot].uCurrentFace);
    });
    pParty->SetGold(4321);
    assertCustomProfileState(*pParty, false);
    saveCustomProfile(game, true);
    assertCustomProfilePacket("save000.mm8", false);
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick(5);
    ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
    assertCustomProfilePacket("quicksave0.mm8", false);
    game.pressAndReleaseKey(PlatformKey::KEY_F9);
    finishCustomProfileLoad(game);
    assertCustomProfileState(*pParty, false);
    EXPECT_THROW(retainMM8NewSessionBacking(*pParty), Exception);
}

static void inspectRetainedCustomProfile(EngineController &game, TestController &test, CommonTapeRecorder &tapes,
                                        const char *captureStem = nullptr) {
    pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(185));
    assertCustomProfileState(*pParty, false);
    const auto *inn = window_SpeakInHouse.get();
    const int selected = pParty->activeCharacterIndex();
    const auto offer = std::ranges::find_if(window_SpeakInHouse->vButtons, [](const GUIButton *button) {
        return button->id.starts_with("MM8Inn_Offer") && button->label == "Retained Alpha";
    });
    ASSERT_NE(offer, window_SpeakInHouse->vButtons.end());
    const auto id = (*offer)->id;
    game.pressGuiButton(id);
    game.tick();
    game.pressGuiButton("MM8Inn_Inspect");
    game.tick();
    auto *record = dynamic_cast<GUIWindow_CharacterRecord *>(pGUIWindow_CurrentMenu.get());
    ASSERT_NE(record, nullptr);
    ASSERT_NE(record->displayedCharacter(), nullptr);
    EXPECT_NE(record->displayedCharacter(), &pParty->pCharacters.rosterAt(50));
    EXPECT_EQ(record->displayedCharacter()->name, "Retained Alpha");
    EXPECT_EQ(record->displayedCharacter()->uLevel, 6);
    EXPECT_EQ(record->displayedCharacter()->health, 17);
    EXPECT_EQ(record->displayedCharacter()->uSkillPoints, 37u);
    EXPECT_EQ(record->displayedCharacter()->mm8Biography, "Retained Alpha history survives changed defaults.");
    EXPECT_EQ(record->displayedCharacterId(), 50);
    const auto capture = [&](const char *name) {
        if (!captureStem)
            return;
        const auto path = fmt::format("{}-{}.png", captureStem, name);
        ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
        writeOffscreenCapture(path.c_str(), drawOffscreenGameFrame(game, true));
    };
    capture("stats");
    game.pressGuiButton("CharacterWindow_Skills");
    game.tick();
    game.pressGuiButton("CharacterWindow_Inventory");
    game.tick();
    const auto item = record->displayedCharacter()->inventory.entry(2);
    ASSERT_TRUE(item);
    ASSERT_TRUE(item->mm8RawRecord);
    EXPECT_EQ(item->maxCharges, 17);
    EXPECT_EQ(item->mm8RawRecord->rawByte(MM8ItemByte::PADDING), 0xA5);
    game.pressAndReleaseButton(BUTTON_LEFT, {16, 40});
    game.tick();
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    capture("inventory");
    game.pressGuiButton("CharacterWindow_Awards");
    game.tick();
    auto texts = tapes.drawnTexts();
    test.startTaping();
    game.pressGuiButton("MM8Inspect_Biography");
    game.tick();
    std::string biography;
    for (const auto &line : texts.back())
        if (line.position.x == 16 && line.position.y >= 64 && line.position.y < 326) {
            if (!biography.empty())
                biography += ' ';
            biography += line.text;
        }
    EXPECT_EQ(biography, "Retained Alpha history survives changed defaults.");
    capture("biography");
    game.pressGuiButton("MM8Inspect_Spells");
    game.tick();
    capture("spells");
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    EXPECT_EQ(current_screen_type, SCREEN_CHARACTERS);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    EXPECT_EQ(current_screen_type, SCREEN_HOUSE);
    EXPECT_EQ(window_SpeakInHouse.get(), inn);
    EXPECT_EQ(pParty->activeCharacterIndex(), selected);
    assertCustomProfileState(*pParty, false);
    game.goToGame();
}

GAME_TEST(MM8CustomProfile, DISABLED_CaptureRetainedInspection) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *stem = std::getenv("MM8_RELOADED_INSPECTION_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    assertCustomProfileProvider(true);
    loadCustomProfile(game, "save000.mm8");
    inspectRetainedCustomProfile(game, test, tapes, stem);
    assertCustomProfilePacket("save000.mm8", false);
}

GAME_TEST(MM8CustomProfile, DISABLED_ReloadProfile) {
    assertCustomProfileProvider(true);
    loadCustomProfile(game, "save000.mm8");
    assertCustomProfileState(*pParty, false);
    EXPECT_THROW(retainMM8NewSessionBacking(*pParty), Exception);
    inspectRetainedCustomProfile(game, test, tapes);
    // Explicit custom-only occupied-order fixture, preserving the same two retained bodies and all native records.
    game.runGameRoutine([&] {
        pParty->pCharacters.setActiveRosterIds(std::array<size_t, 2>{51, 50});
        pParty->setActiveCharacterIndex(1);
        for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
            GameUI_ReloadPlayerPortraits(slot, pParty->pCharacters[slot].uCurrentFace);
    });
    saveCustomProfile(game, false);
    assertCustomProfilePacket("save000.mm8", true);
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick(5);
    ASSERT_TRUE(ufs->exists("saves/quicksave1.mm8"));
    assertCustomProfilePacket("quicksave1.mm8", true);
    game.pressAndReleaseKey(PlatformKey::KEY_F9);
    finishCustomProfileLoad(game);
    assertCustomProfileState(*pParty, true);
}

GAME_TEST(MM8CustomProfile, DISABLED_VerifyRetainedProfile) {
    assertCustomProfileProvider(true);
    loadCustomProfile(game, "save000.mm8");
    assertCustomProfileState(*pParty, true);
    EXPECT_THROW(retainMM8NewSessionBacking(*pParty), Exception);
    const auto retained = retainMM8SessionPacket(*pParty);
    ASSERT_TRUE(retained);
    MM8ExtendedRoster extension;
    decodeMM8ExtendedRoster(retained->read(MM8_EXTENDED_ROSTER_ENTRY), GameTitle::MM8, &extension);
    EXPECT_EQ(extension.occupiedInstanceIds, (std::vector<std::string>{std::string(betaId), std::string(alphaId)}));
    assertCustomProfilePacket("save000.mm8", true);
    assertCustomProfilePacket("quicksave1.mm8", true);
}
