#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <string_view>
#include <utility>

#include "Testing/Game/GameTest.h"

#include "Application/GameConfig.h"

#include "Engine/AttackList.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/MM8/MM8CannonRules.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionPersistence.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/EntitySnapshots.h"
#include "Engine/Snapshots/MM8MapDecode.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Snapshots/MM8SessionHeader.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/Timer.h"

#include "GUI/GUIProgressBar.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UISaveLoad.h"

#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"
#include "Utility/Unaligned.h"

#include "MM8CannonTestHelpers.h"

// Three exact disabled processes use an externally marked disposable native profile. Only the writer creates a
// hero and clicks a cannon; readers continue its actual ballistic packet. No pending attack/UI owner is serialized.
struct CannonProfileCheckpoint {
    bool valid = false;
    size_t index = 0;
    SpriteObject_MM7 native = {};
};

static void expectCannonProfileCodecDomains() {
    EXPECT_EQ(std::to_underlying(SPELL_MM8_CANNONBALL), 118);
    EXPECT_FALSE(mm8::engineSpell(136));
    EXPECT_FALSE(mm8::engineSpell(118)); // Native118 is an unused racial slot, not the new semantic118 identity.
    for (int nativeSpell : {136, 118}) {
        SpriteObject_MM7 raw = {};
        raw.uSpellID = nativeSpell;
        SpriteObject_MM8 wire;
        std::memcpy(wire.bytes.data(), &raw, sizeof(raw));
        SpriteObject_MM7 semantic;
        std::optional<int32_t> opaque;
        reconstruct(wire, &semantic, &opaque);
        if (nativeSpell == 136) {
            EXPECT_EQ(semantic.uSpellID, std::to_underlying(SPELL_MM8_CANNONBALL));
            EXPECT_FALSE(opaque);
        } else {
            EXPECT_EQ(semantic.uSpellID, MM8_OPAQUE_SPRITE_SPELL_ID);
            ASSERT_TRUE(opaque);
            EXPECT_EQ(*opaque, 118);
        }
        SpriteObject_MM8 rewritten;
        snapshot(semantic, opaque, &rewritten);
        EXPECT_EQ(rewritten.bytes, wire.bytes);
    }
}

static void inspectCannonProfilePacket(const MM8StagedSession &session, bool hasCannon, CannonProfileCheckpoint *checkpoint = nullptr) {
    EXPECT_FALSE(session.indoors());
    EXPECT_EQ(session.header().mapName(), "out01.odm");
    EXPECT_EQ(session.party().pCharacters.size(), 1u);
    EXPECT_EQ(session.party().pCharacters.rosterSize(), 50u);
    const auto *base = session.outdoorBase();
    const auto *delta = session.outdoorDelta();
    ASSERT_NE(base, nullptr);
    ASSERT_NE(delta, nullptr);
    size_t found = delta->spriteObjects.size();
    size_t count = 0;
    for (size_t index = 0; index < delta->spriteObjects.size(); ++index) {
        const auto &sprite = delta->spriteObjects[index];
        if (sprite.objectDescId && sprite.uSpellID == std::to_underlying(SPELL_MM8_CANNONBALL)) {
            found = index;
            ++count;
        }
    }
    ASSERT_EQ(count, hasCannon ? 1u : 0u);
    if (!hasCannon)
        return;
    ASSERT_NE(checkpoint, nullptr);
    const auto &semantic = delta->spriteObjects[found];
    ASSERT_TRUE(delta->opaqueSpriteSpellIds.empty() || delta->opaqueSpriteSpellIds.size() == delta->spriteObjects.size());
    const auto opaque = delta->opaqueSpriteSpellIds.empty() ? std::optional<int32_t>() : delta->opaqueSpriteSpellIds[found];
    EXPECT_FALSE(opaque);

    // Read the actual file's native sprite record independently of inverse spell translation. The detached session
    // has already checked complete framing; the counted actor stride is MM8's, not the semantic MM7 carrier's.
    const Blob bytes = decodeMM8MapEntry(session.mapDeltas().at("out01.ddm"));
    size_t offset = sizeof(LocationHeader_MM7) + 2 * 88 * 11;
    for (const auto &model : base->models)
        offset += model.numFaces * sizeof(uint32_t);
    offset += base->decorations.size() * sizeof(uint16_t);
    ASSERT_LE(offset, bytes.size());
    ASSERT_LE(sizeof(uint32_t), bytes.size() - offset);
    const auto *data = static_cast<const char *>(bytes.data());
    const uint32_t actors = readUnaligned<uint32_t>(data + offset);
    ASSERT_EQ(actors, delta->actors.size());
    offset += sizeof(uint32_t) + actors * sizeof(Actor_MM8);
    ASSERT_LE(offset, bytes.size());
    ASSERT_LE(sizeof(uint32_t), bytes.size() - offset);
    const uint32_t sprites = readUnaligned<uint32_t>(data + offset);
    ASSERT_EQ(sprites, delta->spriteObjects.size());
    offset += sizeof(uint32_t) + found * sizeof(SpriteObject_MM8);
    ASSERT_LE(offset, bytes.size());
    ASSERT_LE(sizeof(SpriteObject_MM8), bytes.size() - offset);
    SpriteObject_MM7 raw;
    std::memcpy(&raw, data + offset, sizeof(raw));
    EXPECT_EQ(raw.uSpellID, 136);
    EXPECT_EQ(raw.spriteId, 560);
    EXPECT_EQ(raw.spell_level, 1);
    EXPECT_EQ(raw.spell_skill, std::to_underlying(MASTERY_EXPERT));
    EXPECT_EQ(raw.spell_caster_pid, Pid::sprite(1000).packed()); // Script sentinel, never a live index.
    EXPECT_EQ(raw.spell_target_pid, 0);
    EXPECT_EQ(raw.containing_item.itemId, 0);
    EXPECT_EQ(raw.initialPosition, nativeCannons[0].source.toInt());
    EXPECT_NE(raw.velocity, Vec3s());
    EXPECT_TRUE(raw.uAttributes & std::to_underlying(SPRITE_IGNORE_RANGE));
    const auto first = std::ranges::find(pObjectTable->pObjects, SPRITE_560, &ObjectData::uObjectID);
    ASSERT_NE(first, pObjectTable->pObjects.end());
    EXPECT_EQ(raw.objectDescId, first - pObjectTable->pObjects.begin());
    SpriteObject_MM8 reencoded;
    snapshot(semantic, opaque, &reencoded);
    EXPECT_EQ(std::memcmp(reencoded.bytes.data(), &raw, sizeof(raw)), 0);
    checkpoint->index = found;
    checkpoint->native = raw;
    checkpoint->valid = true;
}

static void inspectCannonProfileSlot(std::string_view slot, bool hasCannon, CannonProfileCheckpoint *checkpoint = nullptr) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto candidate = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), slot,
        engine->_mm8SessionResources->view());
    ASSERT_TRUE(candidate);
    ASSERT_FALSE(candidate->fromBackup); // An unfired backup must never substitute for the writer's selected shot.
    inspectCannonProfilePacket(*candidate->session, hasCannon, checkpoint);
}

static void expectCannonProfileLivePacket(const CannonProfileCheckpoint &checkpoint) {
    ASSERT_TRUE(checkpoint.valid);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
    ASSERT_TRUE(attackList.empty()); // A deferred attack is deliberately outside this save/load gate.
    const auto active = liveCannonObjects();
    ASSERT_EQ(active.size(), 1u);
    ASSERT_EQ(active[0], checkpoint.index);
    const auto &ball = pSpriteObjects[active[0]];
    EXPECT_EQ(ball.spriteId, SPRITE_560);
    EXPECT_EQ(ball.uSpellID, SPELL_MM8_CANNONBALL);
    EXPECT_FALSE(ball.mm8OpaqueSpellId);
    EXPECT_EQ(ball.uObjectDescID, checkpoint.native.objectDescId);
    EXPECT_EQ(ball.spell_level, checkpoint.native.spell_level);
    EXPECT_EQ(std::to_underlying(ball.spell_skill), checkpoint.native.spell_skill);
    EXPECT_EQ(ball.spell_caster_pid, Pid::sprite(1000));
    EXPECT_EQ(ball.spell_target_pid, Pid());
    EXPECT_EQ(ball.initialPosition, checkpoint.native.initialPosition.toFloat());
    EXPECT_EQ(ball.containing_item.itemId, ITEM_NULL);
    EXPECT_GE(ball.timeSinceCreated.ticks(), checkpoint.native.uTimeSinceCreated);
}

static void finishCannonProfileLoad(EngineController &game) {
    bool observed = false;
    for (int frame = 0; frame < 600; ++frame) {
        observed |= pGameLoadingUI_ProgressBar->IsActive();
        if (observed && !pGameLoadingUI_ProgressBar->IsActive() && !(engineFlags & ENGINE_SKIP_NEXT_USER_INPUT)) {
            ASSERT_EQ(current_screen_type, SCREEN_GAME);
            return; // Do not spend extra flight frames waiting after the actual loaded input boundary.
        }
        game.tick();
    }
    throw Exception("Native cannon profile did not reach loaded input");
}

static void loadCannonProfile(EngineController &game, std::string_view slot) {
    game.goToMainMenu();
    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_LOADGAME);
    const auto &slots = saveLoadMenu()->slots();
    const auto found = std::ranges::find(slots, slot, &SavegameSlot::fileName);
    ASSERT_NE(found, slots.end());
    game.pressGuiButton(fmt::format("LoadMenu_Slot{}", found - slots.begin()));
    game.tick(2);
    game.pressGuiButton("LoadMenu_Load");
    finishCannonProfileLoad(game);
    EXPECT_EQ(engine->_lastLoadedSaveFileName, slot);
    EXPECT_TRUE(attackList.empty());
}

static void saveCannonProfile(EngineController &game, bool firstSave) {
    ASSERT_TRUE(attackList.empty());
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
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
        game.pressAndReleaseKey(PlatformKey::KEY_C);
        game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    }
    for (int frame = 0; frame < 16; ++frame) {
        game.tick();
        if (current_screen_type == SCREEN_GAME && ufs->exists("saves/save000.mm8")) {
            EXPECT_EQ(engine->_lastLoadedSaveFileName, "save000.mm8");
            EXPECT_TRUE(attackList.empty());
            return;
        }
    }
    throw Exception("Native cannon manual checkpoint did not finish");
}

static void advanceCannonProfileFlight(EngineController &game, const CannonProfileCheckpoint &checkpoint) {
    expectCannonProfileLivePacket(checkpoint);
    ASSERT_TRUE(checkpoint.valid);
    ASSERT_LT(checkpoint.index, pSpriteObjects.size());
    ASSERT_NE(pSpriteObjects[checkpoint.index].uObjectDescID, 0);
    const Vec3f position = pSpriteObjects[checkpoint.index].vPosition;
    const Vec3f velocity = pSpriteObjects[checkpoint.index].vVelocity;
    const Duration age = pSpriteObjects[checkpoint.index].timeSinceCreated;
    ASSERT_FALSE(gameTimer->isPaused());
    game.tick(2); // Ordinary outdoor physics only: no processSpellImpact, velocity or object-position fixture.
    expectCannonProfileLivePacket(checkpoint);
    const auto &after = pSpriteObjects[checkpoint.index];
    EXPECT_NE(after.vPosition, position);
    EXPECT_GT(after.timeSinceCreated, age);
    EXPECT_LT(after.vVelocity.z, velocity.z); // The retained native descriptor still supplies gravity.
}

static void expectPendingCannonProfileCaptureRefusal(const CannonProfileCheckpoint &checkpoint) {
    ASSERT_TRUE(checkpoint.valid);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_FALSE(gameTimer->isPaused());
    ASSERT_EQ(pGUIWindow_CurrentMenu, nullptr);
    ASSERT_EQ(pDialogueWindow, nullptr);
    ASSERT_FALSE(engine->_messageQueue->hasPendingForSave());
    ASSERT_TRUE(attackList.empty());
    ASSERT_FALSE(ufs->exists("saves/quicksave0.mm8"));
    const Blob primary = ufs->read("saves/save000.mm8");
    const Blob backup = ufs->read("saves/save000.mm8.bak");
    const uint64_t generation = mm8SessionBackingGeneration();
    const auto retained = retainMM8SessionPacket(*pParty);
    ASSERT_TRUE(retained);
    Blob beforePacket;
    serialize(*retained, &beforePacket);
    const auto selected = engine->_lastLoadedSaveFileName;
    const SpriteObject ball = pSpriteObjects.at(checkpoint.index);
    // Separate queue-boundary fixture only: no collision is forced and no attack is evaluated or saved. The ordinary
    // flight assertions above/below use the actual clicked projectile. Other tests own removed-slot pinning/damage.
    ScopeGuard restoreEmptyQueue([] { attackList.clear(); });
    attackList.push_back({Pid::sprite(checkpoint.index), ball.vPosition, 512, false, ball.spellCasterAbility});
    EXPECT_FALSE(mm8::saveSession("quicksave0.mm8", "Pending cannon refuses", mm8::SessionSaveBoundary::QuickInput));
    ASSERT_EQ(attackList.size(), 1u);
    EXPECT_EQ(attackList[0].pid, Pid::sprite(checkpoint.index));
    EXPECT_EQ(attackList[0].pos, ball.vPosition);
    EXPECT_EQ(attackList[0].attackRange, 512);
    EXPECT_FALSE(attackList[0].isMelee);
    EXPECT_EQ(attackList[0].attackSpecial, ball.spellCasterAbility);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), backup.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8"));
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8.bak"));
    EXPECT_EQ(engine->_lastLoadedSaveFileName, selected);
    EXPECT_EQ(mm8SessionBackingGeneration(), generation);
    const auto after = retainMM8SessionPacket(*pParty);
    ASSERT_TRUE(after);
    Blob afterPacket;
    serialize(*after, &afterPacket);
    EXPECT_EQ(afterPacket.str(), beforePacket.str());
    EXPECT_EQ(pSpriteObjects.at(checkpoint.index).vPosition, ball.vPosition);
    EXPECT_EQ(pSpriteObjects.at(checkpoint.index).vVelocity, ball.vVelocity);
    EXPECT_EQ(pSpriteObjects.at(checkpoint.index).timeSinceCreated, ball.timeSinceCreated);
}

GAME_TEST(MM8CannonProfile, DISABLED_WriteCannonProfile) {
    engine->config->debug.NoDamage.setValue(true); // Isolate the level-one profile fixture from first-map combat.
    ASSERT_TRUE(mm8::startupSessionProfile());
    expectCannonProfileCodecDomains();
    createNativeCannonHero(game);
    ASSERT_TRUE(liveCannonObjects().empty());
    saveCannonProfile(game, true);
    inspectCannonProfileSlot("save000.mm8", false);
    (void)clickNativeCannonFace(game, 0); // The actual authored face fires muzzle6 and one136 ball.
    ASSERT_EQ(liveCannonObjects().size(), 1u);
    ASSERT_TRUE(attackList.empty());
    saveCannonProfile(game, false);
    CannonProfileCheckpoint fired;
    inspectCannonProfileSlot("save000.mm8", true, &fired);
    ASSERT_TRUE(fired.valid);
    expectCannonProfileLivePacket(fired);
    ASSERT_TRUE(ufs->exists("saves/save000.mm8.bak"));
    const Blob backup = ufs->read("saves/save000.mm8.bak");
    const MM8StagedSession earlier(backup, engine->_mm8SessionResources->view());
    inspectCannonProfilePacket(earlier, false);
    EXPECT_NE(ufs->read("saves/save000.mm8").str(), backup.str());
    expectPendingCannonProfileCaptureRefusal(fired);
    EXPECT_TRUE(attackList.empty());
    expectCannonProfileLivePacket(fired);
}

GAME_TEST(MM8CannonProfile, DISABLED_ContinueCannonProfile) {
    engine->config->debug.NoDamage.setValue(true);
    expectCannonProfileCodecDomains();
    CannonProfileCheckpoint original;
    inspectCannonProfileSlot("save000.mm8", true, &original);
    ASSERT_TRUE(original.valid);
    loadCannonProfile(game, "save000.mm8");
    advanceCannonProfileFlight(game, original);
    ASSERT_TRUE(attackList.empty());
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    for (int frame = 0; frame < 16 && !ufs->exists("saves/quicksave0.mm8"); ++frame)
        game.tick();
    ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
    CannonProfileCheckpoint retained;
    inspectCannonProfileSlot("quicksave0.mm8", true, &retained);
    ASSERT_TRUE(retained.valid);
    EXPECT_EQ(retained.index, original.index);
    EXPECT_NE(retained.native.position, original.native.position);
    EXPECT_GT(retained.native.uTimeSinceCreated, original.native.uTimeSinceCreated);
    EXPECT_LT(retained.native.velocity.z, original.native.velocity.z);
    expectCannonProfileLivePacket(retained);
}

GAME_TEST(MM8CannonProfile, DISABLED_VerifyCannonProfile) {
    engine->config->debug.NoDamage.setValue(true);
    expectCannonProfileCodecDomains();
    CannonProfileCheckpoint retained;
    inspectCannonProfileSlot("quicksave0.mm8", true, &retained);
    ASSERT_TRUE(retained.valid);
    loadCannonProfile(game, "quicksave0.mm8");
    advanceCannonProfileFlight(game, retained);
    // This third process never writes; the driver checks original primary, unfired backup and resave bytes unchanged.
}
