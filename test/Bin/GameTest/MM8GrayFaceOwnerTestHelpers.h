#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cmath>
#include <numbers>
#include <initializer_list>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Application/GameConfig.h"
#include "MM8EnvironmentTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8PartyDeathTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "Engine/Evt/Processor.h"
#include "Engine/MM8/MM8Resistance.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Resources/LOD.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Snapshots/MM8CharacterResistances.h"
#include "Engine/Snapshots/MM8PartyRecord.h"
#include "Engine/Snapshots/MM8SaveEnvelope.h"
#include "Engine/Snapshots/MM8SessionHeader.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "GUI/UI/UIRest.h"
#include "Library/LodFormats/LodFormats.h"
#include "Library/Snapshots/SnapshotSerialization.h"
#include "Utility/Memory/Blob.h"
#include "Utility/ScopeGuard.h"

namespace mm8_owner_test {

inline std::string record(int id, int step, EvtOpcode opcode, std::initializer_list<int> payload) {
    std::string bytes;
    for (int value : {static_cast<int>(payload.size()) + 4, id & 255, id >> 8, step, static_cast<int>(std::to_underlying(opcode))})
        bytes.push_back(static_cast<char>(value));
    for (int value : payload)
        bytes.push_back(static_cast<char>(value));
    return bytes;
}

inline std::string variable(int id, int step, EvtOpcode opcode, int raw, int value, int jump = -1) {
    const auto byte = [&](int shift) { return static_cast<int>((static_cast<uint32_t>(value) >> shift) & 255); };
    if (jump >= 0)
        return record(id, step, opcode, {raw & 255, raw >> 8, byte(0), byte(8), byte(16), byte(24), jump});
    return record(id, step, opcode, {raw & 255, raw >> 8, byte(0), byte(8), byte(16), byte(24)});
}

inline std::string exit(int id, int step) { return record(id, step, EVENT_Exit, {0}); }

// Declared mod-EVT fixture on an existing interactive face. No shipped reward/quest is represented by this script.
// Registering a LeaveMap trigger uses the real map-load registration path. A map/session replacement owns its new
// program and trigger banks: never restore the old source program over a successfully loaded destination.
class LocalProgram {
 public:
    LocalProgram(EngineController &game, std::string source, bool triggers = false) :
        _original(engine->_localEventMap), _map(engine->_currentLoadedMapId), _generation(mm8SessionBackingGeneration()), _triggers(triggers) {
        game.runGameRoutine([&] {
            engine->_localEventMap = EvtProgram::load(Blob::fromString(source), GameTitle::MM8);
            if (_triggers)
                onMapLoad();
        });
    }
    ~LocalProgram() {
        if (engine->_currentLoadedMapId == _map && mm8SessionBackingGeneration() == _generation) {
            engine->_localEventMap = _original;
            if (_triggers)
                onMapLoad();
        }
    }

 private:
    EvtProgram _original;
    MapId _map;
    uint64_t _generation;
    bool _triggers;
};

inline void quiesceOriginalActors(EngineController &game) {
    ASSERT_FALSE(engine->config->debug.NoActors.value());
    game.runGameRoutine([] {
        for (Actor &actor : pActors)
            actor.aiState = Removed; // Declared isolation after complete original map load; retain all records.
    });
}

inline void create(EngineController &game) {
    ASSERT_FALSE(engine->config->debug.NoActors.value());
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
}

inline std::string bonusProgram() {
    std::string source = record(501, 0, EVENT_ForPartyMember, {0});
    for (int i = 0; i < 7; ++i)
        source += variable(501, i + 1, EVENT_Set, 0x39 + i, 240 + i);
    // Subtract from zero, rather than Set65535: native MM8 Set deliberately stores only the operand's low byte.
    int step = 8;
    for (int raw : {0x40, 0x41, 0x43}) {
        source += variable(501, step++, EVENT_Set, raw, 0);
        source += variable(501, step++, EVENT_Subtract, raw, 1);
    }
    return source + exit(501, step);
}

inline constexpr std::array<Attribute, 7> schools = {
    ATTRIBUTE_RESIST_FIRE, ATTRIBUTE_RESIST_AIR, ATTRIBUTE_RESIST_WATER, ATTRIBUTE_RESIST_EARTH,
    ATTRIBUTE_RESIST_SPIRIT, ATTRIBUTE_RESIST_MIND, ATTRIBUTE_RESIST_BODY
};
inline constexpr std::array<int16_t Character::*, 7> bonuses = {
    &Character::sResFireBonus, &Character::sResAirBonus, &Character::sResWaterBonus, &Character::sResEarthBonus,
    &Character::sResSpiritBonus, &Character::sResMindBonus, &Character::sResBodyBonus
};

inline void clearBaseResistanceFixture(Character &character) {
    // No equipment, innate Knight resistance or Luck reduction can hide the event-written contribution.
    character.inventory.clear();
    character._stats[ATTRIBUTE_LUCK] = 13;
    character._statBonuses.fill(0);
    for (const auto &pair : mm8::resistanceStorageBindings())
        character.*pair.base = character.*pair.bonus = 0;
    character.pCharacterBuffs.fill(SpellBuff());
    character.mm8CharacterBuffs.fill(SpellBuff());
    pParty->pPartyBuffs.fill(SpellBuff());
}

inline void applyBonusInput(EngineController &game) {
    LocalProgram program(game, bonusProgram());
    ASSERT_NO_FATAL_FAILURE(clickEventFace(game, 501));
}

inline void expectBonusWords(const Character &character, bool cleared = false) {
    for (int i = 0; i < 7; ++i)
        EXPECT_EQ(mm8::resistanceWord(character.*bonuses[i]), cleared ? 0 : 240 + i);
    for (int16_t Character::*field : {&Character::sResLightBonus, &Character::sResDarkBonus, &Character::sResMagicBonus})
        EXPECT_EQ(mm8::resistanceWord(character.*field), cleared ? 0 : 65535);
}

inline std::string recipientProgram() {
    // Compare, permanent reward and second permanent reward must share the same implicit recipient. Re-clicking
    // exits on that body's raised Might. This is a mod-script fixture, not a new global campaign receipt ID.
    return variable(501, 0, EVENT_Compare, 0x20, 21, 4) + variable(501, 1, EVENT_Add, 0x20, 1) +
        variable(501, 2, EVENT_Add, 0x21, 2) + exit(501, 3) + exit(501, 4);
}

inline void prepareRecipientFixture(EngineController &game, bool onlyFifthCanAct) {
    game.runGameRoutine([&] {
        // Real native retained bodies in noncontiguous occupied positions. Acquisition is not claimed.
        pParty->pCharacters.setActiveRosterIds(std::array<size_t, 5>{0, 7, 12, 28, 49});
        for (int slot = 0; slot < 5; ++slot) {
            Character &member = pParty->pCharacters[slot];
            member.conditions.resetAll();
            member.health = member.GetMaxHealth();
            member.timeToRecovery = 60000_ticks;
            member._stats[ATTRIBUTE_MIGHT] = 20;
            member._stats[ATTRIBUTE_INTELLIGENCE] = 20;
            if (onlyFifthCanAct && slot != 4)
                member.conditions.set(CONDITION_SLEEP, pParty->playing_time);
            GameUI_ReloadPlayerPortraits(slot, member.uCurrentFace);
        }
        Character &inactive = pParty->pCharacters.rosterAt(2);
        inactive._stats[ATTRIBUTE_MIGHT] = 77;
        inactive._stats[ATTRIBUTE_INTELLIGENCE] = 88;
        pParty->setActiveCharacterIndex(-1);
    });
}

inline void expectRecipient(const Party &party, int slot) {
    for (int i = 0; i < 5; ++i) {
        EXPECT_EQ(party.pCharacters[i]._stats[ATTRIBUTE_MIGHT], i == slot ? 21 : 20);
        EXPECT_EQ(party.pCharacters[i]._stats[ATTRIBUTE_INTELLIGENCE], i == slot ? 22 : 20);
    }
    EXPECT_EQ(party.pCharacters.rosterAt(2)._stats[ATTRIBUTE_MIGHT], 77);
    EXPECT_EQ(party.pCharacters.rosterAt(2)._stats[ATTRIBUTE_INTELLIGENCE], 88);
}

inline void pressureInput(EngineController &game) {
    // MM8's no-selected click guard is deliberately unchanged. This DECLARED collision fixture makes the existing
    // original temple door faces solid and pressure-sensitive for this one transaction. Ordinary forward movement into the
    // actual wall then dispatches the real contact event; neither its recipient nor its result is injected.
    std::vector<std::pair<int, FaceAttributes>> original;
    for (int id = 0; id < std::ssize(pOutdoor->faces); ++id) {
        BLVFace &face = pOutdoor->faces[id];
        if (face.eventId == 501) {
            original.emplace_back(id, face.attributes);
        }
    }
    MM_AT_SCOPE_EXIT(for (const auto &[id, attributes] : original) pOutdoor->faces[id].attributes = attributes);
    for (const auto &[id, attributes] : original) {
        const BLVFace &face = pOutdoor->faces[id];
        if (face.facePlane.normal.xy().length() < 0.5f)
            continue;
        const Vec3f center = face.boundingBox.center();
        const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        const Vec3f stand(center.x + normal.x * 150, center.y + normal.y * 150, face.boundingBox.z1 + 1);
        const int yaw = std::lround(std::atan2(-normal.y, -normal.x) * 180 / std::numbers::pi);
        pParty->velocity = Vec3f();
        game.teleportTo(engine->_currentLoadedMapId, stand, yaw);
        pParty->velocity = Vec3f();
        const Vec3f before = pParty->pos;
        const auto revision = mm8EventExecutionRevision();
        for (const auto &[otherId, prior] : original)
            pOutdoor->faces[otherId].attributes = (prior | FACE_PRESSURE_PLATE) & ~FACE_ETHEREAL;
        game.pressKey(PlatformKey::KEY_UP);
        for (int frame = 0; frame < 120 && mm8EventExecutionRevision() == revision; ++frame)
            game.tick();
        game.releaseKey(PlatformKey::KEY_UP);
        if (mm8EventExecutionRevision() != revision) {
            EXPECT_EQ(mm8EventExecutionRevision(), revision + 1);
            EXPECT_NE(pParty->pos.xy(), before.xy());
            EXPECT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
            return;
        }
        for (const auto &[otherId, prior] : original)
            pOutdoor->faces[otherId].attributes = prior;
    }
    FAIL() << "Ordinary movement did not contact the declared original-door pressure face";
}

inline void recipientInput(EngineController &game) {
    ASSERT_FALSE(pParty->hasActiveCharacter());
    LocalProgram program(game, recipientProgram());
    ASSERT_NO_FATAL_FAILURE(pressureInput(game));
}

inline void rest(EngineController &game) {
    game.goToGame();
    pParty->SetFood(100); // Declared supply fixture; no natural food acquisition or encounter claim.
    ASSERT_NO_FATAL_FAILURE(quiesceOriginalActors(game));
    auto &map = pMapTable->pInfos[engine->_currentLoadedMapId];
    const int encounterChance = map.encounterChance;
    MM_AT_SCOPE_EXIT(map.encounterChance = encounterChance);
    map.encounterChance = 0; // Declared encounter-free rest fixture; native world loading and save admission remain intact.
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_REST);
    game.pressGuiButton("Rest_RestAndHeal");
    game.tick();
    ASSERT_EQ(currentRestType, REST_HEAL);
    for (int i = 0; i < 200 && remainingRestTime; ++i)
        game.tick();
    ASSERT_EQ(remainingRestTime, 0_ticks);
    game.goToGame();
}

inline std::string leaveProgram(bool replaceDestination = false) {
    // Callback writes are gated by real native death count and restored HP. They cannot be published by an early
    // pre-penalty LeaveMap. Mapvar74 is a declared per-map fixture word, not a campaign quest bit.
    std::string source = record(700, 0, EVENT_OnMapLeave, {0}) + record(700, 1, EVENT_ForPartyMember, {0}) +
        variable(700, 2, EVENT_Compare, 0x135, 1, 4) + exit(700, 3) +
        variable(700, 4, EVENT_Compare, 0x04, 0, 6) + exit(700, 5) +
        variable(700, 6, EVENT_Compare, 0xC7, 1, 11) + variable(700, 7, EVENT_Add, 0xC7, 1) +
        variable(700, 8, EVENT_Set, 0x39, 77);
    if (replaceDestination) {
        // Native MoveToMap with no dialog. The guard above prevents a nested LeaveMap from recursively moving.
        std::string move = record(700, 9, EVENT_MoveToMap,
            {0x7B, 0x20, 0, 0, 0x36, 0xC3, 0xFF, 0xFF, 0x15, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0});
        // Record includes a null-terminated filename in addition to the fixed27-byte MM8 payload.
        const std::string filename = "out02.odm";
        move.append(filename);
        move.push_back('\0');
        move[0] = static_cast<char>(static_cast<unsigned char>(move[0]) + filename.size() + 1);
        source += move;
    } else {
        source += exit(700, 9);
    }
    return source + exit(700, 10) + exit(700, 11);
}

inline IndoorDelta_MM8 dungeonDelta(const Blob &blob) {
    IndoorLocation_MM8 base;
    deserialize(lod::decodeMaybeCompressed(pGames_LOD->read("d05.blv")), &base);
    IndoorDelta_MM8 delta;
    deserialize(lod::decodeMaybeCompressed(blob), &delta, tags::context(static_cast<const IndoorLocation_MM7 &>(base)));
    return delta;
}

inline void expectParkedCallback(const Blob &blob, bool fixed, Time earliest, Time now) {
    const IndoorDelta_MM8 delta = dungeonDelta(blob);
    EXPECT_EQ(delta.eventVariables.mapVars[74], fixed ? 1 : 0);
    EXPECT_GE(delta.lastVisitTime, earliest.ticks());
    EXPECT_LT(delta.lastVisitTime, (now - Duration::fromDays(6)).ticks());
}

inline MM8StagedSession staged(std::string_view name) {
    return MM8StagedSession(ufs->read(fmt::format("saves/{}", name)), engine->_mm8SessionResources->view());
}

inline void quicksave(EngineController &game) {
    ASSERT_FALSE(engine->config->debug.NoActors.value());
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    for (int i = 0; i < 32 && !ufs->exists("saves/quicksave0.mm8"); ++i)
        game.tick();
    ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
}

} // namespace mm8_owner_test
