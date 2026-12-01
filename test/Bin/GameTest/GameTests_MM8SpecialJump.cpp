#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <string>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Overlays.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8SpecialJump.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/PartyPlacement.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8PartyContinuation.h"
#include "Engine/Snapshots/MM8SessionSchema.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/Timer.h"

#include "GUI/GUIWindow.h"
#include "GUI/GUIProgressBar.h"
#include "GUI/UI/UISaveLoad.h"

#include "Library/FileSystem/Interface/FileSystem.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Library/Snapshots/SnapshotSerialization.h"

#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"
#include "Io/KeyboardActionMapping.h"

static constexpr PartyFlag carriedFlag = static_cast<PartyFlag>(0x800);

static void jumpHero(EngineController &game) {
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick();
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
    engine->config->debug.NoDamage.setValue(true);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

static void nativeTimedJump(EngineController &game) {
    // Map/quest fixture reaches the original out13 OnTimer path. The native scheduler executes EVT66;
    // there is no replacement event program, direct runEvent, or injected party-carried flag.
    const MapId map = pMapTable->GetMapInfo("out13.odm");
    game.teleportTo(map, Vec3f(-13312, 12864, 2432), 0);
    // Stand at the original map entrance, away from the spell-origin model used by this event.
    // OnTimer452 has no spatial predicate. Its quest/map-variable branch remains unchanged.
    const auto start = MapDestination(map, MAP_START_POINT_PARTY).resolvePlacement();
    ASSERT_TRUE(start);
    game.teleportTo(map, start->pos, start->yaw * 90 / 512, start->pitch * 90 / 512);
    pParty->_questBits.reset(static_cast<QuestBit>(37));
    engine->_persistentVariables.mapVars[39] = 1;
    for (int frame = 0; frame < 2400; ++frame) {
        if (pParty->uFlags & carriedFlag) {
            EXPECT_EQ(engine->_persistentVariables.mapVars[39], 2); // Original branch's one-time progression write.
            return;
        }
        game.tick();
    }
    FAIL() << "Original map timer did not leave an active SpecialJump carrier; native progression="
           << static_cast<int>(engine->_persistentVariables.mapVars[39])
           << ", carrier=" << pParty->mm8CarriedSpriteIndex;
}

static void spaceJumpSurface(EngineController &game) {
    // SYNTHETIC FACE BINDING: six simple authored functions have no base face/decor links in inspected maps.
    // Bind one existing side face to original out02 function491 to isolate real Space input dispatch.
    // This does not claim there is an authored clickable pad at this face.
    game.teleportTo(pMapTable->GetMapInfo("out02.odm"), Vec3f(8315, -15562, 277), 0);
    for (BLVFace &face : pOutdoor->faces) {
        if (face.facePlane.normal.xy().length() < 0.9f || face.boundingBox.z2 - face.boundingBox.z1 < 100)
            continue;
        const Vec3f center = face.boundingBox.center();
        const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        const Vec3f stand(center.x + normal.x * 150, center.y + normal.y * 150, face.boundingBox.z1 + 1);
        const int yaw = std::lround(std::atan2(-normal.y, -normal.x) * 180 / std::numbers::pi);
        game.teleportTo(engine->_currentLoadedMapId, stand, yaw);
        face.eventId = 491;
        face.attributes |= FACE_CLICKABLE;
        face.attributes &= ~FACE_EVENT_IS_HINT;
        // Distinct dimensions make native Party+8(defaultHeight), rather than current height+4, observable.
        pParty->height = 256;
        pParty->mm8DefaultHeight = 192;
        const Vec3f nativeOrigin = pParty->pos + Vec3f(0, 0, 96);
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        game.tick();
        if (pParty->uFlags & carriedFlag) {
            EXPECT_EQ(pSpriteObjects[pParty->mm8CarriedSpriteIndex].initialPosition, nativeOrigin);
            return;
        }
    }
    FAIL() << "Space did not dispatch the original SpecialJump function through the fixture face";
}

static void expectActiveCarrier() {
    ASSERT_TRUE(pParty->uFlags & carriedFlag);
    ASSERT_GE(pParty->mm8CarriedSpriteIndex, 0);
    ASSERT_LT(static_cast<size_t>(pParty->mm8CarriedSpriteIndex), pSpriteObjects.size());
    mm8::validateSpriteCarrier(*pParty, pSpriteObjects, *pObjectTable);
    EXPECT_EQ(pSpriteObjects[pParty->mm8CarriedSpriteIndex].spriteId, SPRITE_570);
}

static void expectFlightResumesAndReleases(EngineController &game) {
    expectActiveCarrier();
    ASSERT_TRUE(pParty->uFlags & carriedFlag);
    const Vec3f start = pParty->pos;
    bool moved = false;
    for (int frame = 0; frame < 900; ++frame) {
        game.tick();
        moved |= (pParty->pos - start).length() > 10;
        if (!(pParty->uFlags & carriedFlag)) {
            EXPECT_TRUE(moved);
            EXPECT_EQ(pParty->mm8CarriedSpriteIndex, -1);
            EXPECT_EQ(current_screen_type, SCREEN_GAME);
            return;
        }
    }
    FAIL() << "Carrier failed to release after ordinary collision/lifetime";
}

GAME_TEST(MM8SpecialJump, OriginalTimerLaunchesAndOrdinaryPhysicsReleasesParty) {
    jumpHero(game);
    nativeTimedJump(game);
    expectActiveCarrier();
    const auto roster = pParty->pCharacters.rosterIdAt(0);
    expectFlightResumesAndReleases(game);
    EXPECT_EQ(pParty->pCharacters.rosterIdAt(0), roster);
}

GAME_TEST(MM8SpecialJump, SpaceDispatchAndCompleteMidflightPacketRejectInvalidCurrentMapOwnerAtomically) {
    jumpHero(game);
    spaceJumpSurface(game);
    expectActiveCarrier();
    ASSERT_TRUE(pParty->uFlags & carriedFlag);
    const auto &resources = engine->_mm8SessionResources->view();
    const auto random = application->component<EngineRandomComponent>()->captureGameplayState();
    const auto dates = snapshotMM8DateSchedule();
    const auto maps = captureMM8MapDeltas(pParty->playing_time);
    const MM8FreshSessionSource source{*pParty, *gameTimer, *pActiveOverlayList, *pNPCStats, random, maps,
        engine->_globalEventMap, engine->_localEventMap, "out02.odm", "Midflight", dates};
    const auto packet = captureMM8FreshSession(source, resources);
    EXPECT_TRUE(readMM8SessionOwnerFeatures(packet).requiresSpriteCarrier);
    Blob bytes;
    serialize(packet, &bytes);
    const MM8StagedSession staged(bytes, resources);
    EXPECT_EQ(staged.party().mm8CarriedSpriteIndex, pParty->mm8CarriedSpriteIndex);
    const Vec3f before = pParty->pos;
    const int index = pParty->mm8CarriedSpriteIndex;
    MM8SaveEnvelope malformed;
    deserialize(bytes, &malformed);
    auto party = MM8PartyRecord(packet.read("party.bin"));
    auto fields = readMM8PartyContinuation(party);
    fields.carriedSpriteIndex = INT32_MAX;
    replaceMM8PartyContinuation(fields, &party);
    malformed.upsert("party.bin", Blob::fromString(std::string(reinterpret_cast<const char *>(party.bytes().data()), party.bytes().size())));
    serialize(malformed, &bytes);
    EXPECT_THROW(MM8StagedSession(bytes, resources), Exception);
    EXPECT_EQ(pParty->pos, before);
    EXPECT_EQ(pParty->mm8CarriedSpriteIndex, index);
    expectFlightResumesAndReleases(game);
}

GAME_TEST(MM8SpecialJump, DISABLED_WriteProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    jumpHero(game);
    nativeTimedJump(game);
    expectActiveCarrier();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_SAVEGAME);
    game.pressGuiButton("SaveMenu_Save");
    game.tick(3);
    game.pressAndReleaseKey(PlatformKey::KEY_J);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick(2);
    ASSERT_TRUE(ufs->exists("saves/save000.mm8"));
    const auto saved = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), "save000.mm8", engine->_mm8SessionResources->view());
    ASSERT_TRUE(saved);
    EXPECT_TRUE(saved->session->party().uFlags & carriedFlag);
    EXPECT_TRUE(readMM8SessionOwnerFeatures(saved->session->originalPacket()).requiresSpriteCarrier);
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick();
    EXPECT_TRUE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8SpecialJump, DISABLED_ReloadProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(3);
    const auto &slots = saveLoadMenu()->slots();
    const auto row = std::ranges::find(slots, std::string("save000.mm8"), &SavegameSlot::fileName);
    ASSERT_NE(row, slots.end());
    game.pressGuiButton(fmt::format("LoadMenu_Slot{}", row - slots.begin()));
    game.tick(2);
    game.pressGuiButton("LoadMenu_Load");
    for (int frame = 0; frame < 600; ++frame) {
        game.tick();
        if (current_screen_type == SCREEN_GAME && !pGameLoadingUI_ProgressBar->IsActive() && !(engineFlags & ENGINE_SKIP_NEXT_USER_INPUT))
            break;
    }
    expectActiveCarrier();
    EXPECT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out13.odm"));
    expectFlightResumesAndReleases(game);
    // Ordinary re-save removes the now-inactive required capability while retaining the imported source packet.
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick(2);
    ASSERT_TRUE(ufs->exists("saves/quicksave1.mm8"));
    const auto saved = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), "quicksave1.mm8", engine->_mm8SessionResources->view());
    ASSERT_TRUE(saved);
    EXPECT_FALSE(readMM8SessionOwnerFeatures(saved->session->originalPacket()).requiresSpriteCarrier);
    EXPECT_EQ(saved->session->party().mm8CarriedSpriteIndex, -1);
}

GAME_TEST(MM8SpecialJump, ExplicitFlightInputReleasesLiveCarrierBeforeItsLifetime) {
    jumpHero(game);
    nativeTimedJump(game);
    expectActiveCarrier();
    ASSERT_TRUE(pParty->uFlags & carriedFlag);
    const int index = pParty->mm8CarriedSpriteIndex;
    const Duration age = pSpriteObjects[index].timeSinceCreated;
    game.pressAndReleaseKey(engine->keyboardActionMapping->keyFor(INPUT_ACTION_FLY_DOWN));
    game.tick(2);
    EXPECT_FALSE(pParty->uFlags & carriedFlag);
    EXPECT_EQ(pParty->mm8CarriedSpriteIndex, -1);
    EXPECT_NE(pSpriteObjects[index].uObjectDescID, 0);
    EXPECT_LT(pSpriteObjects[index].timeSinceCreated - age, 100_ticks);
}

GAME_TEST(MM8SpecialJump, OutdoorPartyWallContactReleasesWhileStationaryCarrierRemainsAlive) {
    jumpHero(game);
    game.teleportTo(pMapTable->GetMapInfo("out02.odm"), Vec3f(8315, -15562, 277), 0);
    const auto face = std::ranges::find_if(pOutdoor->faces, [](const BLVFace &candidate) {
        return candidate.facePlane.normal.xy().length() > 0.99f && candidate.boundingBox.z2 - candidate.boundingBox.z1 > 256;
    });
    ASSERT_NE(face, pOutdoor->faces.end());
    const Vec3f center = face->boundingBox.center();
    const Vec2f normal = face->facePlane.normal.xy() / face->facePlane.normal.xy().length();
    game.teleportTo(engine->_currentLoadedMapId,
        Vec3f(center.x + normal.x * (pParty->radius + 1), center.y + normal.y * (pParty->radius + 1), face->boundingBox.z1 + 1),
        std::lround(std::atan2(-normal.y, -normal.x) * 180 / std::numbers::pi));
    // Producer fixture with zero launch speed isolates PARTY-body collision from carrier collision/ground/lifetime.
    // A copied no-gravity descriptor keeps that independent sprite stationary during eight ordinary input frames.
    pParty->velocity = Vec3f();
    mm8::specialJump(0, 0, 0);
    expectActiveCarrier();
    ASSERT_TRUE(pParty->uFlags & carriedFlag);
    const int index = pParty->mm8CarriedSpriteIndex;
    ObjectData stationary = pObjectTable->pObjects[pSpriteObjects[index].uObjectDescID];
    stationary.uFlags |= OBJECT_DESC_NO_GRAVITY;
    pSpriteObjects[index].uObjectDescID = pObjectTable->pObjects.size();
    pObjectTable->pObjects.push_back(stationary);
    ScopeGuard restore([&] {
        SpriteObject::Remove(index);
        pObjectTable->pObjects.pop_back();
    });
    game.pressKey(PlatformKey::KEY_UP);
    for (int frame = 0; frame < 8 && (pParty->uFlags & carriedFlag); ++frame)
        game.tick();
    game.releaseKey(PlatformKey::KEY_UP);
    EXPECT_FALSE(pParty->uFlags & carriedFlag);
    EXPECT_EQ(pParty->mm8CarriedSpriteIndex, -1);
    EXPECT_NE(pSpriteObjects[index].uObjectDescID, 0);
    EXPECT_LT(pSpriteObjects[index].timeSinceCreated, 100_ticks);
}
