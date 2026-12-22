#include <cstdio>
#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/MM8/MM8CustomRecruits.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionCompatibility.h"
#include "Engine/MM8/MM8SessionPersistence.h"
#include "Engine/Graphics/Overlays.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Timer.h"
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
#include "GUI/GUIMessageQueue.h"
#include "GUI/UI/UIMainMenu.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UIStatusBar.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UISaveLoad.h"

#include "Utility/Exception.h"
#include "Utility/Math/TrigLut.h"
#include "Library/Binary/BlobSerialization.h"

// These exact disabled tests use an externally created disposable native profile. The manifest must exist before
// engine initialization. No resource-bundle replacement, RAM loader override or late definition publication occurs.
static constexpr std::string_view alphaId = "test.admit:alpha";
static constexpr std::string_view betaId = "test.admit:beta";

static void createAdmissionProfileHero(EngineController &game) {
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

static void finishAdmissionProfileLoad(EngineController &game) {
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

static void loadAdmissionProfile(EngineController &game, std::string_view name) {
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
    finishAdmissionProfileLoad(game);
    EXPECT_EQ(engine->_lastLoadedSaveFileName, name);
}

static void saveAdmissionProfile(EngineController &game, bool firstSave) {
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

static void enterAdmissionInn(EngineController &game) {
    constexpr HouseId inn = static_cast<HouseId>(185);
    for (size_t faceId = 0; faceId < pOutdoor->faces.size(); ++faceId) {
        const BLVFace &face = pOutdoor->faces[faceId];
        if (!face.Clickable() || (face.attributes & FACE_EVENT_IS_HINT) || !engine->_localEventMap.hasEvent(face.eventId))
            continue;
        if (!std::ranges::any_of(engine->_localEventMap.function(face.eventId), [](const EvtInstruction &instruction) {
                return instruction.opcode == EVENT_SpeakInHouse && instruction.data.house_id == inn;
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
            ASSERT_EQ(window_SpeakInHouse->houseId(), inn);
            return;
        }
    }
    FAIL() << "No original first-map Inn door accepted ordinary input";
}

static int admissionAction(std::string_view id) {
    const auto found = std::ranges::find(window_SpeakInHouse->vButtons, id, &GUIButton::id);
    if (found == window_SpeakInHouse->vButtons.end())
        throw Exception("Missing admission action '{}'", id);
    return (*found)->msg_param;
}

static void selectConfiguredAdmission(EngineController &game, std::string_view instance) {
    const auto found = std::ranges::find_if(window_SpeakInHouse->vButtons, [instance](const GUIButton *button) {
        return button->id.starts_with("MM8Inn_ConfiguredOffer") && button->label.find(instance) != std::string::npos;
    });
    ASSERT_NE(found, window_SpeakInHouse->vButtons.end());
    const std::string id = (*found)->id;
    game.pressGuiButton(id);
    game.tick();
}

static void selectRetainedAdmission(EngineController &game, std::string_view name) {
    const auto found = std::ranges::find_if(window_SpeakInHouse->vButtons, [name](const GUIButton *button) {
        return button->id.starts_with("MM8Inn_Offer") && button->label == name;
    });
    ASSERT_NE(found, window_SpeakInHouse->vButtons.end());
    const std::string id = (*found)->id;
    game.pressGuiButton(id);
    game.tick();
}

static void expectAdmittedBank() {
    ASSERT_EQ(pParty->pCharacters.rosterSize(), 52u);
    ASSERT_EQ(pParty->pCharacters.size(), 2u);
    EXPECT_EQ(pParty->pCharacters.rosterIdAt(0), 0u);
    EXPECT_EQ(pParty->pCharacters.rosterIdAt(1), 50u);
    ASSERT_EQ(pParty->pCharacters.mm8RosterForInstance(alphaId), 50u);
    ASSERT_EQ(pParty->pCharacters.mm8RosterForInstance(betaId), 51u);
    EXPECT_FALSE(pParty->pCharacters.mm8RosterForInstance("test.admit:unused"));
    EXPECT_FALSE(pParty->pCharacters.mm8RosterForInstance("test.admit:aardvark"));
    EXPECT_EQ(pParty->pCharacters.rosterAt(49).name, "Native admission sentinel");
    const auto &alpha = pParty->pCharacters.rosterAt(50);
    const auto &beta = pParty->pCharacters.rosterAt(51);
    EXPECT_EQ(alpha.uBirthYear, 1200);
    EXPECT_EQ(beta.uBirthYear, 1200);
    EXPECT_EQ(alpha.uLevel, 3);
    EXPECT_EQ(beta.uLevel, 3);
    EXPECT_TRUE(pParty->pCharacters.mm8FirstHirePaid(50));
    EXPECT_FALSE(pParty->pCharacters.mm8FirstHirePaid(51));
    EXPECT_EQ(pParty->GetGold(), 0x80000000LL);
    EXPECT_EQ(alpha.name, "Retained admitted Alpha");
    EXPECT_EQ(alpha.uSkillPoints, 47u);
    const auto item = alpha.inventory.entry(0);
    ASSERT_TRUE(item);
    EXPECT_EQ(item->itemId, static_cast<ItemId>(1));
    EXPECT_EQ(item->maxCharges, 19);
    ASSERT_TRUE(item->mm8RawRecord);
    EXPECT_EQ(item->mm8RawRecord->rawByte(MM8ItemByte::PADDING), 0xA6);
}

// Harness process1: an EMPTY external manifest, present before Engine initialization, creates a native-only save.
GAME_TEST(MM8RosterAdmissionProfile, DISABLED_WriteProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_TRUE(ufs->exists(mm8::customRecruitManifestPath));
    const auto *configured = engine->_mm8SessionResources->view().customRecruits;
    ASSERT_TRUE(!configured || (configured->definitions().empty() && configured->instances().empty()));
    createAdmissionProfileHero(game);
    ASSERT_EQ(pParty->pCharacters.rosterSize(), 50u);
    ASSERT_EQ(pParty->pCharacters.size(), 1u);
    EXPECT_EQ(pParty->pCharacters.rosterIdAt(0), 0u);
    // Labeled inactive-state fixture; all creation/save/load/admission actions use ordinary input.
    pParty->pCharacters.rosterAt(49).name = "Native admission sentinel";
    pParty->SetGold(5000);
    saveAdmissionProfile(game, true);
    EXPECT_EQ(pParty->pCharacters.rosterSize(), 50u);
    ASSERT_TRUE(ufs->exists("saves/autosave.mm8"));
}

// Harness process2: three configured instances, birth1200/level3, definition test.admit:knight/version1.
// The provider is structurally valid at startup; an actual1172 NewGame must refuse while this old campaign can load.
GAME_TEST(MM8RosterAdmissionProfile, DISABLED_AdmitProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto *catalog = engine->_mm8SessionResources->view().customRecruits;
    ASSERT_NE(catalog, nullptr);
    ASSERT_EQ(catalog->instances().size(), 3u);
    const auto epoch = mm8SessionBackingGeneration();
    const auto oldTime = pParty->playing_time;
    const auto oldClock = gameTimer->time();
    const auto oldPaused = gameTimer->isPaused();
    pActiveOverlayList->mm8OpaqueTail = 0x12345678; // Explicit effect-bank preservation sentinel.
    const auto oldCount = pParty->pCharacters.rosterSize();
    auto drawn = tapes.drawnTexts();
    auto music = tapes.music();
    auto musicPauses = tapes.musicPauses();
    test.startTaping();
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(3);
    const auto menu = std::ranges::find_if(lWindowList, [](GUIWindow *window) {
        return dynamic_cast<GUIWindow_MainMenu *>(window) != nullptr;
    });
    ASSERT_NE(menu, lWindowList.end());
    EXPECT_FALSE(static_cast<GUIWindow_MainMenu *>(*menu)->refusal().empty());
    EXPECT_TRUE(std::ranges::any_of(drawn.back(), [](const DrawnText &text) {
        return text.text.starts_with("New Game unavailable:") && text.color == colorTable.White;
    }));
    EXPECT_EQ(music.flatten().size(), 0u);
    EXPECT_EQ(musicPauses.flatten().size(), 0u);
    EXPECT_EQ(pParty->playing_time, oldTime);
    EXPECT_EQ(gameTimer->time(), oldClock);
    EXPECT_EQ(gameTimer->isPaused(), oldPaused);
    EXPECT_EQ(pParty->pCharacters.rosterSize(), oldCount);
    EXPECT_EQ(mm8SessionBackingGeneration(), epoch);
    EXPECT_EQ(pActiveOverlayList->mm8OpaqueTail, 0x12345678u);
    loadAdmissionProfile(game, "save000.mm8");
    ASSERT_EQ(pParty->pCharacters.rosterSize(), 50u); // Merely loading never appends the manifest.
    const auto loadedEpoch = mm8SessionBackingGeneration();
    Blob loadedReceipt;
    serialize(*retainMM8SessionPacket(*pParty), &loadedReceipt);
    EXPECT_THROW(pParty->Reset(), Exception); // Direct callers also refuse before Zero/receipt/overlay changes.
    EXPECT_EQ(pParty->pCharacters.rosterSize(), 50u);
    EXPECT_EQ(pParty->pCharacters.rosterAt(49).name, "Native admission sentinel");
    EXPECT_EQ(mm8SessionBackingGeneration(), loadedEpoch);
    Blob afterRefusal;
    serialize(*retainMM8SessionPacket(*pParty), &afterRefusal);
    EXPECT_EQ(afterRefusal.str(), loadedReceipt.str());
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_MENU);
    const auto pausedClock = gameTimer->time();
    const auto playingTime = pParty->playing_time;
    const auto overlayTail = pActiveOverlayList->mm8OpaqueTail;
    // The shared MM8 pause menu has this existing hit region, but only MM6 gives it the GameMenu_NewGame ID.
    ASSERT_NE(pGUIWindow_CurrentMenu, nullptr);
    const auto startNewGame = std::ranges::find(pGUIWindow_CurrentMenu->vButtons, UIMSG_StartNewGame, &GUIButton::msg);
    ASSERT_NE(startNewGame, pGUIWindow_CurrentMenu->vButtons.end());
    game.pressAndReleaseButton(BUTTON_LEFT, (*startNewGame)->rect.center());
    game.tick(3);
    EXPECT_EQ(current_screen_type, SCREEN_MENU);
    EXPECT_NE(engine->_statusBar->get().find("New Game unavailable"), std::string::npos);
    EXPECT_EQ(gameTimer->time(), pausedClock);
    EXPECT_EQ(pParty->playing_time, playingTime);
    EXPECT_EQ(pActiveOverlayList->mm8OpaqueTail, overlayTail);
    EXPECT_EQ(mm8SessionBackingGeneration(), loadedEpoch);
    game.goToGame();
    // Explicit later-calendar fixture: admission must instantiate at1266, never the catalog's1172 sample epoch.
    pParty->playing_time = Time::fromYears(94) + Duration::fromHours(9);
    pParty->last_regenerated = pParty->playing_time;
    enterAdmissionInn(game);
    game.pressGuiButton("MM8Inn_ConfiguredRecruits");
    game.tick();
    selectConfiguredAdmission(game, alphaId);
    const auto diskBefore = Blob::copy(ufs->read("saves/save000.mm8"));
    // Real queued action race: Add queues OpenSave behind an already queued navigation/cancellation action.
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_SelectProprietorDialogueOption, admissionAction("MM8Inn_AddToCampaign"), 0);
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_SelectProprietorDialogueOption, admissionAction("MM8Inn_ExistingRoster"), 0);
    game.tick(3);
    EXPECT_EQ(current_screen_type, SCREEN_HOUSE);
    EXPECT_EQ(mm8::pendingRosterAdmissionCount(), 0u);
    EXPECT_EQ(pParty->pCharacters.rosterSize(), 50u);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), diskBefore.str());
    game.pressGuiButton("MM8Inn_ConfiguredRecruits");
    game.tick();
    selectConfiguredAdmission(game, alphaId);
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_SelectProprietorDialogueOption, admissionAction("MM8Inn_AddToCampaign"), 0);
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
    game.tick(3);
    EXPECT_NE(current_screen_type, SCREEN_SAVEGAME);
    EXPECT_EQ(mm8::pendingRosterAdmissionCount(), 0u);
    EXPECT_EQ(pParty->pCharacters.rosterSize(), 50u);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), diskBefore.str());
    game.goToGame();
    enterAdmissionInn(game);
    game.pressGuiButton("MM8Inn_ConfiguredRecruits");
    game.tick();
    selectConfiguredAdmission(game, alphaId);
    game.pressGuiButton("MM8Inn_AddToCampaign");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_SAVEGAME);
    EXPECT_EQ(mm8::pendingRosterAdmissionCount(), 1u);
    game.pressGuiButton("SaveMenu_Cancel");
    game.tick(4);
    EXPECT_EQ(mm8::pendingRosterAdmissionCount(), 0u);
    EXPECT_EQ(pParty->pCharacters.rosterSize(), 50u);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), diskBefore.str());
    game.goToGame();
    enterAdmissionInn(game);
    game.pressGuiButton("MM8Inn_ConfiguredRecruits");
    game.tick();
    selectConfiguredAdmission(game, betaId); // Selection order must not supply persistent storage identity.
    selectConfiguredAdmission(game, alphaId);
    game.pressGuiButton("MM8Inn_AddToCampaign");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_SAVEGAME);
    ASSERT_EQ(saveLoadMenu()->selectedSlot().fileName, "save000.mm8");
    const auto savedPrimary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto beforeSaveEpoch = mm8SessionBackingGeneration();
    ufs->write("saves/save000.mm8", Blob::fromString("explicit corrupt-primary refusal fixture"));
    game.pressGuiButton("SaveMenu_Save");
    game.tick(8);
    EXPECT_EQ(current_screen_type, SCREEN_SAVEGAME);
    EXPECT_EQ(pParty->pCharacters.rosterSize(), 50u);
    EXPECT_EQ(mm8SessionBackingGeneration(), beforeSaveEpoch);
    EXPECT_EQ(mm8::pendingRosterAdmissionCount(), 2u);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), "explicit corrupt-primary refusal fixture");
    ufs->write("saves/save000.mm8", savedPrimary); // Restore the exact original bytes, then retry through ordinary Save.
    game.pressGuiButton("SaveMenu_Save");
    game.tick(8);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(pParty->pCharacters.rosterSize(), 52u);
    ASSERT_EQ(pParty->pCharacters.size(), 1u); // New admitted bodies remain inactive until ordinary Hire.
    EXPECT_EQ(pParty->pCharacters.rosterIdAt(0), 0u);
    ASSERT_EQ(pParty->pCharacters.mm8RosterForInstance(alphaId), 50u);
    ASSERT_EQ(pParty->pCharacters.mm8RosterForInstance(betaId), 51u);
    EXPECT_FALSE(pParty->pCharacters.mm8FirstHirePaid(50));
    EXPECT_FALSE(pParty->pCharacters.mm8FirstHirePaid(51));
    EXPECT_FALSE(pParty->pCharacters.mm8RosterForInstance("test.admit:unused"));
    // The primary now needs custom definitions, but its older backup is still a valid native-only campaign.
    // Missing content must refuse the selected checkpoint rather than silently loading that older campaign.
    const auto &resources = engine->_mm8SessionResources->view();
    const Blob primaryWithRecruits = Blob::copy(ufs->read("saves/save000.mm8"));
    const Blob nativeBackup = Blob::copy(ufs->read("saves/save000.mm8.bak"));
    const auto admissionEpoch = mm8SessionBackingGeneration();
    Blob admissionReceipt;
    serialize(*retainMM8SessionPacket(*pParty), &admissionReceipt);
    mm8::CustomRecruitCatalog absentDefinitions;
    for (const mm8::CustomRecruitCatalog *provider : std::array<const mm8::CustomRecruitCatalog *, 2>{nullptr, &absentDefinitions}) {
        auto unavailable = resources; // Detached resource fixture only. The live owning bundle remains unchanged.
        unavailable.customRecruits = provider;
        auto older = std::make_unique<MM8StagedSession>(nativeBackup, unavailable);
        ASSERT_EQ(older->party().pCharacters.rosterSize(), 50u); // Prove there is a genuinely loadable older backup.
        EXPECT_THROW((void)mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), "save000.mm8", unavailable),
                     mm8::SessionCompatibilityError);
        EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primaryWithRecruits.str());
        EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), nativeBackup.str());
        EXPECT_EQ(mm8SessionBackingGeneration(), admissionEpoch);
        Blob afterCompatibilityRefusal;
        serialize(*retainMM8SessionPacket(*pParty), &afterCompatibilityRefusal);
        EXPECT_EQ(afterCompatibilityRefusal.str(), admissionReceipt.str());
        EXPECT_EQ(pParty->pCharacters.rosterSize(), 52u);
    }
    loadAdmissionProfile(game, "save000.mm8"); // Immediate ordinary load validates the committed checkpoint.
    enterAdmissionInn(game);
    selectRetainedAdmission(game, "Admission Knight");
    pParty->SetGold(0x80000000LL); // Explicit unsigned-balance fixture; the hire itself is ordinary Inn input.
    const auto gold = pParty->GetGold();
    ASSERT_EQ(gold, 0x80000000LL);
    game.pressGuiButton("MM8Inn_Hire");
    game.tick();
    EXPECT_EQ(pParty->GetGold(), gold);
    EXPECT_TRUE(pParty->pCharacters.mm8FirstHirePaid(50));
    ASSERT_EQ(pParty->pCharacters.size(), 2u);
    EXPECT_EQ(pParty->pCharacters.rosterIdAt(1), 50u);
    game.pressGuiButton("Game_Character2");
    game.tick();
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
    ASSERT_EQ(pParty->pCharacters.size(), 1u);
    EXPECT_TRUE(pParty->pCharacters.mm8FirstHirePaid(50));
    selectRetainedAdmission(game, "Admission Knight");
    game.pressGuiButton("MM8Inn_Hire");
    game.tick();
    ASSERT_EQ(pParty->pCharacters.size(), 2u);
    EXPECT_EQ(pParty->pCharacters.rosterIdAt(1), 50u);
    EXPECT_EQ(pParty->GetGold(), gold);
    // Explicit progressed-body fixture after ordinary admission/hire. Defaults must never replace this on fresh load.
    auto &alpha = pParty->pCharacters.rosterAt(50);
    alpha.name = "Retained admitted Alpha";
    alpha.uSkillPoints = 47;
    const auto item = mm8::addItemById(&alpha.inventory, static_cast<ItemId>(1));
    ASSERT_TRUE(item);
    item->maxCharges = 19;
    item->mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 0xA6);
    game.goToGame();
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick(8);
    ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
    expectAdmittedBank();
}

// Harness process3 reorders/changes defaults and inserts test.admit:aardvark. Saved bank/order remain authoritative.
GAME_TEST(MM8RosterAdmissionProfile, DISABLED_ReloadProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_EQ(engine->_mm8SessionResources->view().customRecruits->instances().size(), 4u);
    loadAdmissionProfile(game, "quicksave0.mm8");
    expectAdmittedBank();
    EXPECT_EQ(pParty->pCharacters.rosterSize(), 52u);
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick(8);
    ASSERT_TRUE(ufs->exists("saves/quicksave1.mm8"));
    game.pressAndReleaseKey(PlatformKey::KEY_F9);
    finishAdmissionProfileLoad(game);
    expectAdmittedBank();
}

GAME_TEST(MM8RosterAdmissionProbe, InnDoor) {
    game.startNewGame();
    constexpr HouseId inn = static_cast<HouseId>(185);
    for (size_t faceId = 0; faceId < pOutdoor->faces.size(); ++faceId) {
        const BLVFace &face = pOutdoor->faces[faceId];
        if (!face.Clickable() || (face.attributes & FACE_EVENT_IS_HINT) || !engine->_localEventMap.hasEvent(face.eventId))
            continue;
        if (!std::ranges::any_of(engine->_localEventMap.function(face.eventId), [](const EvtInstruction &instruction) {
                return instruction.opcode == EVENT_SpeakInHouse && instruction.data.house_id == inn;
            }))
            continue;
        const Vec3f center = face.boundingBox.center();
        Vec3f approach = center + face.facePlane.normal * 220;
        approach.z -= pParty->eyeLevel;
        const Vec2f delta = center.xy() - approach.xy();
        game.teleportTo(engine->_currentLoadedMapId, approach, TrigLUT.atan2(delta.x, delta.y) * 90 / 512);
        printf("PROBE inn face %zu center %.0f %.0f %.0f normal %.2f %.2f %.2f party %.0f %.0f %.0f ground %.0f eye %d\n", faceId,
               center.x, center.y, center.z, face.facePlane.normal.x, face.facePlane.normal.y, face.facePlane.normal.z,
               pParty->pos.x, pParty->pos.y, pParty->pos.z, pOutdoor->pTerrain.heightByPos(pParty->pos), pParty->eyeLevel);
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        game.tick();
        printf("PROBE inn face %zu after-space screen %d party z %.0f\n", faceId, static_cast<int>(current_screen_type), pParty->pos.z);
        if (current_screen_type == SCREEN_GAME) {
            try {
                game.pointMouseAtFace(faceId);
                game.pressAndReleaseButton(BUTTON_LEFT);
                game.tick();
                printf("PROBE inn face %zu after-click screen %d\n", faceId, static_cast<int>(current_screen_type));
                game.tick();
                printf("PROBE inn face %zu after-click2 screen %d\n", faceId, static_cast<int>(current_screen_type));
            } catch (const std::exception &e) {
                printf("PROBE inn face %zu point-threw %s\n", faceId, e.what());
            }
        }
        fflush(stdout);
        if (current_screen_type != SCREEN_GAME)
            game.goToGame();
    }
}
