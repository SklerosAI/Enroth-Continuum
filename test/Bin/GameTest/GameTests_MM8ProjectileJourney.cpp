#include <algorithm>
#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ChestTestHelpers.h"
#include "MM8CannonTestHelpers.h"
#include "MM8OreTestHelpers.h"

#include "Engine/AttackList.h"
#include "Engine/EngineCallObserver.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/MM8/MM8WorldSource.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8MapDecode.h"
#include "Engine/Spells/MM8SpellData.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/Timer.h"
#include "Engine/TurnEngine/TurnEngine.h"

#include "GUI/UI/UIGame.h"

#include "Library/Lod/LodReader.h"

namespace projectile_journey_test {

struct Owners {
    std::array<int, 50> hp;
    std::array<int, 50> mp;
    std::array<Duration, 50> recovery;
    std::array<decltype(Character::classType), 50> classes;
    std::array<SpellId, 50> quick;
    std::array<decltype(Character::mm8KnownSpells), 50> racialKnown;
    std::array<decltype(Character::bHaveSpell), 50> ordinaryKnown;
    std::vector<std::vector<MM8ItemRecord>> items;
    MM8ItemRecord cursor;
    uint32_t gold = 0;
    std::vector<size_t> occupied;
    int active = -1;
    bool operator==(const Owners &) const = default;
};

struct Packet {
    int descriptor = 0;
    SpriteId sprite = SPRITE_NULL;
    Vec3f pos;
    Vec3f velocity;
    Vec3f initial;
    SpriteAttributes flags;
    Duration age;
    Duration overrideLifetime;
    Duration defaultLifetime;
    ObjectDescFlags descriptorFlags;
    Pid source;
    Pid target;
    SpellId spell = SPELL_NONE;
    Mastery mastery = MASTERY_NONE;
    int level = 0;
    ActorAbility ability = ABILITY_ATTACK1;
    int sector = 0;
    int yaw = 0;
    int distanceByte = 0;
    int field54 = 0;
    int glow = 0;
    std::optional<int32_t> opaque;
    MM8ItemRecord item;
    bool operator==(const Packet &) const = default;
};

struct ActorSample {
    int id = 0;
    MonsterId kind = MONSTER_INVALID;
    Vec3f pos;
    Vec3f velocity;
    float height = 0;
    int hp = 0;
    AIState state = Standing;
    Pid summoner;
    Pid lastSource;
    std::vector<MM8ItemRecord> items;
    bool operator==(const ActorSample &) const = default;
};

struct Queues {
    bool turnBased = false;
    TurnEngineStep stage = TE_NONE;
    TurnEngineFlags flags;
    int pending = 0;
    int turn = 0;
    int initiative = 0;
    int actionPoints = 0;
    Duration aiTimer;
    std::vector<std::tuple<Pid, int, Duration, TurnEngineAiAction>> turnEntries;
    std::vector<std::tuple<Pid, Vec3f, float, bool, ActorAbility>> attacks;
    bool operator==(const Queues &) const = default;
};

struct Frame {
    int serial = 0; // Keeps every rendered frame, including identical paused spellbook frames.
    MapId map = MAP_INVALID;
    ScreenType screen = SCREEN_GAME;
    bool timerPaused = false;
    Pid keyboardPick;
    int keyboardDepth = 0;
    int keyboardEvent = 0;
    Vec3f party;
    Time clock;
    Duration dt;
    Owners owners;
    std::vector<Packet> sprites;
    std::vector<ActorSample> actors;
    Queues queues;
    bool operator==(const Frame &) const = default;
};

static Frame sampleFrame(int serial, bool observeDoor = false) {
    Frame frame;
    frame.serial = serial;
    frame.map = engine->_currentLoadedMapId;
    frame.screen = current_screen_type;
    frame.timerPaused = gameTimer->isPaused();
    if (observeDoor && frame.screen == SCREEN_GAME) {
        const auto pick = engine->PickKeyboard(engine->config->gameplay.KeyboardInteractionDepth.value(),
            &vis_decoration_noevent_filter, &vis_door_filter);
        frame.keyboardPick = pick.pid;
        frame.keyboardDepth = pick.depth;
        if (pick.pid.type() == OBJECT_Face) {
            const auto &faces = uCurrentlyLoadedLevelType == LEVEL_OUTDOOR ? pOutdoor->faces : pIndoor->faces;
            if (pick.pid.id() < faces.size())
                frame.keyboardEvent = faces[pick.pid.id()].eventId;
        }
    }
    frame.party = pParty->pos;
    frame.clock = pParty->GetPlayingTime();
    frame.dt = gameTimer->dt();
    for (size_t id = 0; id < 50; ++id) {
        const Character &body = pParty->pCharacters.rosterAt(id);
        frame.owners.hp[id] = body.health;
        frame.owners.mp[id] = body.mana;
        frame.owners.recovery[id] = body.timeToRecovery;
        frame.owners.classes[id] = body.classType;
        frame.owners.quick[id] = body.uQuickSpell;
        frame.owners.racialKnown[id] = body.mm8KnownSpells;
        frame.owners.ordinaryKnown[id] = body.bHaveSpell;
    }
    frame.owners.items = ore_test::ownedItems(*pParty);
    frame.owners.cursor = ore_test::nativeItem(pParty->pPickedItem);
    frame.owners.gold = pParty->GetGold();
    for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
        frame.owners.occupied.push_back(pParty->pCharacters.rosterIdAt(slot));
    frame.owners.active = pParty->hasActiveCharacter() ? pParty->activeCharacterIndex() : -1;
    for (const SpriteObject &sprite : pSpriteObjects) {
        Packet packet;
        packet.descriptor = sprite.uObjectDescID;
        packet.sprite = sprite.spriteId;
        packet.pos = sprite.vPosition;
        packet.velocity = sprite.vVelocity;
        packet.initial = sprite.initialPosition;
        packet.flags = sprite.uAttributes;
        packet.age = sprite.timeSinceCreated;
        packet.overrideLifetime = sprite.tempLifetime;
        if (sprite.uObjectDescID && sprite.uObjectDescID < pObjectTable->pObjects.size()) {
            const auto &definition = pObjectTable->pObjects[sprite.uObjectDescID];
            packet.defaultLifetime = definition.uLifetime;
            packet.descriptorFlags = definition.uFlags;
        }
        packet.source = sprite.spell_caster_pid;
        packet.target = sprite.spell_target_pid;
        packet.spell = sprite.uSpellID;
        packet.mastery = sprite.spell_skill;
        packet.level = sprite.spell_level;
        packet.ability = sprite.spellCasterAbility;
        packet.sector = sprite.uSectorID;
        packet.yaw = sprite.uFacing;
        packet.distanceByte = sprite.field_60_distance_related_prolly_lod;
        packet.field54 = sprite.field_54;
        packet.glow = sprite.field_22_glow_radius_multiplier;
        packet.opaque = sprite.mm8OpaqueSpellId;
        packet.item = ore_test::nativeItem(sprite.containing_item);
        frame.sprites.push_back(packet);
    }
    for (const Actor &actor : pActors) {
        ActorSample sample;
        sample.id = actor.id;
        sample.kind = actor.monsterInfo.id;
        sample.pos = actor.pos;
        sample.velocity = actor.velocity;
        sample.height = actor.height;
        sample.hp = actor.hp;
        sample.state = actor.aiState;
        sample.summoner = actor.summonerId;
        sample.lastSource = actor.lastCharacterIdToHit;
        for (const Item &item : actor.items)
            sample.items.push_back(ore_test::nativeItem(item));
        frame.actors.push_back(sample);
    }
    frame.queues.turnBased = pParty->bTurnBasedModeOn;
    frame.queues.stage = pTurnEngine->turn_stage;
    frame.queues.flags = pTurnEngine->flags;
    frame.queues.pending = pTurnEngine->pending_actions;
    frame.queues.turn = pTurnEngine->turns_count;
    frame.queues.initiative = pTurnEngine->turn_initiative;
    frame.queues.actionPoints = pTurnEngine->uActionPointsLeft;
    frame.queues.aiTimer = pTurnEngine->ai_turn_timer;
    for (const auto &entry : pTurnEngine->pQueue)
        frame.queues.turnEntries.emplace_back(entry.uPackedID, entry.actor_initiative, entry.uActionLength, entry.AI_action_type);
    for (const auto &attack : attackList)
        frame.queues.attacks.emplace_back(attack.pid, attack.pos, attack.attackRange, attack.isMelee, attack.attackSpecial);
    return frame;
}

class SourceObserver : public EngineCallObserver {
 public:
    SourceObserver(SoundId sound, std::function<Frame()> sample) : _old(engine->callObserver), _sound(sound), _sample(std::move(sample)) {
        engine->callObserver = this;
    }
    ~SourceObserver() override { engine->callObserver = _old; }
    std::vector<Frame> observations;

 private:
    void notify(EngineCall call, const std::type_info &type, const void *data) override {
        if (call == CALL_PLAY_SOUND && type == typeid(SoundId) && *static_cast<const SoundId *>(data) == _sound)
            observations.push_back(_sample()); // Passive pre-physics source evidence, asserted after input returns.
        if (_old)
            _old->dispatch(call, type, data);
    }
    EngineCallObserver *_old;
    SoundId _sound;
    std::function<Frame()> _sample;
};

struct Emission {
    size_t baseline = 0;
    Frame sourceObservation;
    int native = 0;
    SpellId spell = SPELL_NONE;
    Pid source;
    Mastery mastery = MASTERY_NONE;
    int level = 0;
    int fee = 0;
    std::vector<size_t> indices;
};

static void isolateNativeActors() {
    for (Actor &actor : pActors)
        actor.aiState = Removed; // Declared encounter isolation retains all map indices and serialized owners.
}

static void prepareCaster(int native, Mastery mastery, int level) {
    const SpellId spell = *mm8::engineSpell(native);
    Character &caster = pParty->pCharacters[0];
    caster.classType = native == 56 ? CLASS_MM8_PRIEST_OF_LIGHT : CLASS_MM8_LICH;
    caster.mm8ClassForm.reset();
    caster.setSkillValue(skillForSpell(spell), CombinedSkillValue(level, mastery));
    caster.setSpellKnown(spell);
    caster.conditions.resetAll();
    caster.health = caster.mana = 10000;
    caster.timeToRecovery = 0_ticks;
}

static void expectOwners(const Owners &actual, const Owners &baseline, int fee) {
    for (size_t id = 0; id < 50; ++id) {
        EXPECT_EQ(actual.hp[id], baseline.hp[id]) << id;
        EXPECT_EQ(actual.mp[id], baseline.mp[id] - (id == 0 ? fee : 0)) << id;
    }
    EXPECT_EQ(actual.classes, baseline.classes);
    EXPECT_EQ(actual.racialKnown, baseline.racialKnown);
    EXPECT_EQ(actual.ordinaryKnown, baseline.ordinaryKnown);
    EXPECT_EQ(actual.items, baseline.items);
    EXPECT_EQ(actual.cursor, baseline.cursor);
    EXPECT_EQ(actual.gold, baseline.gold);
    EXPECT_EQ(actual.occupied, baseline.occupied);
}

static void emit(EngineController &game, const TestTape<Frame> &timeline, int native, Mastery mastery, int level, int target, bool quick, Emission *out) {
    prepareCaster(native, mastery, level);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1); // Ordinary selection after the previous source advanced focus.
    game.tick(2); // Taped prepared baseline precedes this actual source input.
    out->baseline = timeline.size() - 1;
    ASSERT_EQ(timeline[out->baseline].owners.active, 0); // Admission focus, before native recovery advances it.
    out->native = native;
    out->spell = *mm8::engineSpell(native);
    out->source = mm8::worldCharacterSource(pParty->pCharacters, 0);
    out->mastery = mastery;
    out->level = level;
    out->fee = mm8::executable().i16(0x4F6860 + 20 * native + 2 * (std::to_underlying(mastery) - 1));
    SourceObserver observer(mm8::soundForSpell(mm8::spellPresentation(), out->spell), [&] { return sampleFrame(timeline.back().serial); });
    if (quick) {
        game.castQuickSpell(0, out->spell); // Actual S input, retained until dispatch by the standard helper.
    } else {
        game.castSpell(0, out->spell); // Actual category, selection and confirmation buttons.
        if (target >= 0) {
            game.pointMouseAtActor(target);
            game.pressAndReleaseButton(BUTTON_LEFT);
            game.tick();
        }
    }
    ASSERT_EQ(observer.observations.size(), 1u);
    out->sourceObservation = observer.observations.front();
    const auto &before = timeline[out->baseline];
    const auto &observed = out->sourceObservation;
    expectOwners(observed.owners, before.owners, out->fee);
    EXPECT_GT(observed.owners.recovery[0], 0_ticks);
    if (quick)
        EXPECT_EQ(observed.owners.quick[0], out->spell);
    else
        EXPECT_EQ(observed.owners.quick[0], before.owners.quick[0]);
    for (size_t id = 1; id < 50; ++id)
        EXPECT_EQ(observed.owners.quick[id], before.owners.quick[id]) << id;
    for (size_t i = 0; i < observed.sprites.size(); ++i) {
        const Packet &packet = observed.sprites[i];
        if ((i >= before.sprites.size() || !before.sprites[i].descriptor) && packet.descriptor && packet.spell == out->spell && packet.source == out->source) {
            EXPECT_EQ(packet.mastery, mastery);
            EXPECT_EQ(packet.level, level);
            EXPECT_EQ(packet.age, 0_ticks);
            out->indices.push_back(i);
        }
    }
    ASSERT_FALSE(out->indices.empty());
}

static void expectMetadata(const Packet &actual, const Packet &birth) {
    EXPECT_EQ(actual.flags & ~(SPRITE_VISIBLE | SPRITE_HALT_TURN_BASED | SPRITE_REMOVED), birth.flags & ~(SPRITE_VISIBLE | SPRITE_HALT_TURN_BASED | SPRITE_REMOVED));
    EXPECT_EQ(actual.sector, birth.sector);
    EXPECT_EQ(actual.source, birth.source);
    EXPECT_EQ(actual.target, birth.target);
    EXPECT_EQ(actual.spell, birth.spell);
    EXPECT_EQ(actual.level, birth.level);
    EXPECT_EQ(actual.mastery, birth.mastery);
    EXPECT_EQ(actual.ability, birth.ability);
    EXPECT_EQ(actual.item, birth.item);
    EXPECT_EQ(actual.opaque, birth.opaque);
    EXPECT_EQ(actual.yaw, birth.yaw);
    EXPECT_EQ(actual.distanceByte, birth.distanceByte);
    EXPECT_EQ(actual.field54, birth.field54);
    EXPECT_EQ(actual.glow, birth.glow);
    EXPECT_EQ(actual.overrideLifetime, birth.overrideLifetime);
}

static void expectPhaseOwners(const TestTape<Frame> &timeline, const Emission &emission, size_t end) {
    const Owners &baseline = timeline[emission.baseline].owners;
    for (size_t i = emission.baseline; i <= end; ++i) {
        SCOPED_TRACE(i);
        const Frame &frame = timeline[i];
        expectOwners(frame.owners, baseline, frame.serial > emission.sourceObservation.serial ? emission.fee : 0);
    }
}

static bool casterTurnReady(const Frame &frame) {
    return frame.queues.turnBased && frame.queues.stage == TE_ATTACK && (frame.queues.flags & TE_PLAYER_TURN) &&
        frame.queues.pending == 0 && frame.owners.active == 0 && frame.owners.recovery[0] == 0_ticks &&
        !frame.queues.turnEntries.empty() && std::get<0>(frame.queues.turnEntries.front()) == Pid::character(0);
}

static void awaitCasterTurn(EngineController &game, const TestTape<Frame> &timeline) {
    for (int step = 0; step < 1000 && !casterTurnReady(timeline.back()); ++step) {
        const Frame &frame = timeline.back();
        ASSERT_TRUE(frame.queues.turnBased);
        const bool anotherReadyBody = frame.queues.stage == TE_ATTACK && frame.owners.active > 0 &&
            frame.owners.recovery[frame.owners.occupied[frame.owners.active]] == 0_ticks && frame.queues.pending == 0;
        if (frame.queues.stage == TE_MOVEMENT || anotherReadyBody)
            game.pressAndReleaseKey(PlatformKey::KEY_B); // Ordinary pass advances movement or the other body's action.
        game.tick();
    }
    const Frame &ready = timeline.back();
    ASSERT_TRUE(ready.queues.turnBased);
    ASSERT_EQ(ready.queues.stage, TE_ATTACK);
    ASSERT_TRUE(ready.queues.flags & TE_PLAYER_TURN);
    ASSERT_EQ(ready.queues.pending, 0);
    ASSERT_EQ(ready.owners.active, 0);
    ASSERT_EQ(ready.owners.recovery[0], 0_ticks);
    ASSERT_FALSE(ready.queues.turnEntries.empty());
    ASSERT_EQ(std::get<0>(ready.queues.turnEntries.front()), Pid::character(0));
}

static int nativeDistance(Vec3f delta) {
    std::array<int, 3> axis = {std::abs(static_cast<int>(delta.x)), std::abs(static_cast<int>(delta.y)), std::abs(static_cast<int>(delta.z))};
    std::ranges::sort(axis, std::greater());
    return axis[0] + (11 * axis[1] >> 5) + (axis[2] >> 2); // Original 0x472CDE..0x472D1D.
}

static void completeTransition(EngineController &game, MapId destination, const TestTape<Frame> &timeline) {
    if (current_screen_type == SCREEN_INPUT_BLV || current_screen_type == SCREEN_CHANGE_LOCATION) {
        game.pressGuiButton("Transition_Yes");
        game.tick();
    }
    for (int frame = 0; frame < 120; ++frame) {
        if (pGameLoadingUI_ProgressBar->IsActive())
            game.skipLoadingScreen();
        if (engine->_currentLoadedMapId == destination && current_screen_type == SCREEN_NPC_DIALOGUE)
            game.goToGame();
        if (engine->_currentLoadedMapId == destination && current_screen_type == SCREEN_GAME && !(engineFlags & ENGINE_SKIP_NEXT_USER_INPUT))
            return;
        game.tick();
    }
    const Frame &last = timeline.back();
    FAIL() << "Outbound native door did not complete, map " << std::to_underlying(last.map)
        << " screen " << std::to_underlying(last.screen) << " active " << last.owners.active
        << " paused " << last.timerPaused << " pick " << last.keyboardPick.packed()
        << " depth " << last.keyboardDepth << " event " << last.keyboardEvent;
}

} // namespace projectile_journey_test

GAME_TEST(MM8ProjectileJourney, ActualDefaultLifetimesTurnHaltAndAirborneDoorReturnShareOneInitializedGame) {
    using projectile_journey_test::Emission;
    using projectile_journey_test::Frame;
    using projectile_journey_test::Packet;
    using projectile_journey_test::emit;
    using projectile_journey_test::expectMetadata;
    using projectile_journey_test::expectPhaseOwners;
    using projectile_journey_test::isolateNativeActors;
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
    ASSERT_FALSE(engine->config->debug.NoActors.value());
    ASSERT_FALSE(engine->config->debug.NoDamage.value());
    // Declared ready membership, not a new hire/class-acquisition journey. It enables door input during recovery.
    pParty->pCharacters.rosterAt(49) = pParty->pCharacters[0];
    constexpr std::array<size_t, 2> active = {0, 49};
    pParty->pCharacters.setActiveRosterIds(active);
    GameUI_ReloadPlayerPortraits(1, pParty->pCharacters[1].uCurrentFace);
    for (Character &body : pParty->pCharacters)
        body.health = 10000;
    isolateNativeActors();
    pParty->_viewYaw = pParty->_viewPitch = 0;
    const MapId island = engine->_currentLoadedMapId;
    ASSERT_EQ(mm8::engineSpell(56), SPELL_MIND_TELEPATHY);
    ASSERT_EQ(mm8::engineSpell(20), SPELL_AIR_IMPLOSION);
    ASSERT_EQ(mm8::engineSpell(15), SPELL_AIR_SPARKS);
    ASSERT_EQ(mm8::engineSpell(2), SPELL_FIRE_FIRE_BOLT);
    bool observeDoor = false;
    auto timeline = tapes.custom([serial = 0, &observeDoor]() mutable { return projectile_journey_test::sampleFrame(++serial, observeDoor); });
    test.startTaping();
    game.tick();
    int paidSources = 0;

    // Taped actor motion and its preceding-frame head offset distinguish attachment from a stationary birth point.
    const int target = game.spawnMonster(pParty->pos + Vec3f(1400, 0, 0), static_cast<MonsterId>(4), SPAWN_NO_RESISTANCES | SPAWN_FRIENDLY)->id;
    pActors[target].hp = pActors[target].monsterInfo.hp = 10000;
    game.tick(); // Retain the spawned actor before waiting for ordinary AI motion.
    const size_t movementBaseline = timeline.size() - 1;
    for (int frame = 0; frame < 1000 &&
         (timeline.back().actors[target].state != Tethered ||
          timeline.back().actors[target].pos == timeline[movementBaseline].actors[target].pos); ++frame)
        game.tick();
    ASSERT_EQ(timeline.back().actors[target].state, Tethered);
    ASSERT_NE(timeline.back().actors[target].pos, timeline[movementBaseline].actors[target].pos);
    Emission attached;
    ASSERT_NO_FATAL_FAILURE(emit(game, timeline, 56, MASTERY_NOVICE, 10, target, false, &attached));
    ++paidSources;
    const size_t visual = attached.indices.front();
    const Packet &attachedBirth = attached.sourceObservation.sprites[visual];
    ASSERT_TRUE(attachedBirth.flags & SPRITE_ATTACHED_TO_HEAD);
    ASSERT_EQ(attachedBirth.sprite, static_cast<SpriteId>(6000));
    ASSERT_EQ(attachedBirth.defaultLifetime, 64_ticks);
    for (int frame = 0; frame < 1000 && timeline.back().sprites[visual].descriptor; ++frame)
        game.tick();
    const size_t attachedEnd = timeline.size() - 1;
    bool moved = false;
    bool aged = false;
    for (size_t i = attached.baseline + 1; i <= attachedEnd; ++i) {
        const Frame &now = timeline[i];
        if (now.sprites.size() <= visual || !now.sprites[visual].descriptor)
            continue;
        const Packet &packet = now.sprites[visual];
        expectMetadata(packet, attachedBirth);
        EXPECT_EQ(packet.sprite, attachedBirth.sprite);
        EXPECT_TRUE(packet.flags & SPRITE_ATTACHED_TO_HEAD);
        EXPECT_LT(packet.age, 64_ticks);
        if (now.serial > attached.sourceObservation.serial) {
            const auto &actorBefore = timeline[i - 1].actors[target];
            EXPECT_EQ(packet.pos, actorBefore.pos + Vec3f(0, 0, actorBefore.height));
            moved |= now.actors[target].pos != timeline[attached.baseline].actors[target].pos;
            aged |= packet.age > 0_ticks;
        }
    }
    EXPECT_TRUE(moved);
    EXPECT_TRUE(aged);
    EXPECT_EQ(timeline.back().sprites[visual].descriptor, 0);
    EXPECT_GE(timeline.back().sprites[visual].age, 64_ticks);
    EXPECT_EQ(timeline.back().sprites[visual].sprite, attachedBirth.sprite);
    expectPhaseOwners(timeline, attached, attachedEnd);
    isolateNativeActors();

    const int victim = game.spawnMonster(pParty->pos + Vec3f(1000, 0, 0), static_cast<MonsterId>(4), SPAWN_DUMMY)->id;
    pActors[victim].hp = pActors[victim].monsterInfo.hp = 10000;
    Emission stationary;
    ASSERT_NO_FATAL_FAILURE(emit(game, timeline, 20, MASTERY_MASTER, 10, victim, false, &stationary));
    ++paidSources;
    const size_t effect = stationary.indices.front();
    const Packet &stationaryBirth = stationary.sourceObservation.sprites[effect];
    ASSERT_EQ(stationaryBirth.sprite, static_cast<SpriteId>(2080));
    ASSERT_EQ(stationaryBirth.defaultLifetime, 64_ticks);
    ASSERT_FALSE(stationaryBirth.flags & SPRITE_ATTACHED_TO_HEAD);
    ASSERT_FALSE(stationaryBirth.descriptorFlags & OBJECT_DESC_INTERACTABLE);
    EXPECT_LT(stationary.sourceObservation.actors[victim].hp, timeline[stationary.baseline].actors[victim].hp);
    for (int frame = 0; frame < 200 && timeline.back().sprites[effect].descriptor; ++frame)
        game.tick();
    bool stationaryAged = false;
    for (size_t i = stationary.baseline + 1; i < timeline.size(); ++i) {
        const auto &frame = timeline[i];
        if (frame.serial <= stationary.sourceObservation.serial || frame.sprites.size() <= effect)
            continue;
        const Packet &packet = frame.sprites[effect];
        expectMetadata(packet, stationaryBirth);
        EXPECT_EQ(packet.sprite, stationaryBirth.sprite);
        EXPECT_EQ(packet.velocity, Vec3f());
        EXPECT_EQ(packet.pos, stationaryBirth.pos);
        if (packet.descriptor) {
            EXPECT_LT(packet.age, 64_ticks);
            stationaryAged |= packet.age > 0_ticks;
        }
    }
    EXPECT_TRUE(stationaryAged);
    EXPECT_EQ(timeline.back().sprites[effect].descriptor, 0);
    EXPECT_GE(timeline.back().sprites[effect].age, 64_ticks);
    expectPhaseOwners(timeline, stationary, timeline.size() - 1);
    isolateNativeActors();

    // Every observed age and conversion belongs to an actual paid packet, not an injected lifetime/result.
    pParty->_viewYaw = 0;
    pParty->_viewPitch = 128;
    Emission sparks;
    ASSERT_NO_FATAL_FAILURE(emit(game, timeline, 15, MASTERY_EXPERT, 10, -1, true, &sparks));
    ++paidSources;
    const size_t spark = sparks.indices.front();
    const Packet &sparkBirth = sparks.sourceObservation.sprites[spark];
    ASSERT_EQ(sparkBirth.sprite, static_cast<SpriteId>(2030));
    ASSERT_EQ(sparkBirth.defaultLifetime, 768_ticks);
    ASSERT_TRUE(sparkBirth.descriptorFlags & OBJECT_DESC_INTERACTABLE);
    for (int frame = 0; frame < 1000 && timeline.back().sprites[spark].descriptor; ++frame)
        game.tick();
    bool expiredIntoImpact = false;
    bool sparkMoved = false;
    for (size_t i = sparks.baseline + 1; i < timeline.size(); ++i) {
        const auto &frame = timeline[i];
        if (frame.serial <= sparks.sourceObservation.serial || frame.sprites.size() <= spark)
            continue;
        const Packet &packet = frame.sprites[spark];
        expectMetadata(packet, sparkBirth);
        if (packet.sprite == static_cast<SpriteId>(2031) && packet.descriptor) {
            EXPECT_EQ(packet.defaultLifetime, 64_ticks);
            EXPECT_FALSE(packet.descriptorFlags & OBJECT_DESC_INTERACTABLE);
            EXPECT_LT(packet.age, 64_ticks);
        }
        sparkMoved |= packet.pos != sparkBirth.pos;
        const Frame &before = timeline[i - 1];
        if (before.sprites.size() > spark && before.sprites[spark].sprite == sparkBirth.sprite && packet.sprite == static_cast<SpriteId>(2031)) {
            EXPECT_GE(before.sprites[spark].age + frame.dt, 768_ticks);
            EXPECT_EQ(packet.velocity, Vec3f());
            expiredIntoImpact = true;
        }
    }
    EXPECT_TRUE(sparkMoved);
    EXPECT_TRUE(expiredIntoImpact);
    EXPECT_EQ(timeline.back().sprites[spark].descriptor, 0);
    expectPhaseOwners(timeline, sparks, timeline.size() - 1);

    for (Character &body : pParty->pCharacters)
        body.timeToRecovery = 0_ticks;
    game.tick(); // Taped pre-action queue baseline.
    const size_t beforeTurn = timeline.size() - 1;
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    ASSERT_FALSE(timeline[beforeTurn].queues.turnBased);
    ASSERT_TRUE(timeline.back().queues.turnBased);
    // Start enters the AI wait stage. Preserve that actual queue and wait/pass until the caster owns a ready action.
    ASSERT_NO_FATAL_FAILURE(projectile_journey_test::awaitCasterTurn(game, timeline));
    Emission turnBolt;
    ASSERT_NO_FATAL_FAILURE(emit(game, timeline, 2, MASTERY_NOVICE, 10, -1, true, &turnBolt));
    ++paidSources;
    const size_t turnShot = turnBolt.indices.front();
    const Packet &turnBirth = turnBolt.sourceObservation.sprites[turnShot];
    ASSERT_TRUE(turnBirth.flags & SPRITE_HALT_TURN_BASED);
    ASSERT_EQ(turnBolt.sourceObservation.queues.pending, timeline[turnBolt.baseline].queues.pending + 1);
    for (int frame = 0; frame < 500 && timeline.back().sprites[turnShot].descriptor; ++frame)
        game.tick();
    bool nearAlive = false;
    bool boltMoved = false;
    for (size_t i = turnBolt.baseline + 1; i < timeline.size(); ++i) {
        const Frame &frame = timeline[i];
        if (frame.serial <= turnBolt.sourceObservation.serial || frame.sprites.size() <= turnShot)
            continue;
        const Packet &packet = frame.sprites[turnShot];
        expectMetadata(packet, turnBirth);
        boltMoved |= packet.pos != turnBirth.pos;
        if (packet.descriptor) {
            nearAlive |= projectile_journey_test::nativeDistance(packet.pos - frame.party) <= 5000;
            EXPECT_TRUE(packet.flags & SPRITE_HALT_TURN_BASED);
            EXPECT_EQ(frame.queues.pending, turnBolt.sourceObservation.queues.pending);
        }
    }
    const Frame &retired = timeline.back();
    EXPECT_TRUE(nearAlive);
    EXPECT_TRUE(boltMoved);
    EXPECT_EQ(retired.sprites[turnShot].descriptor, 0);
    EXPECT_EQ(retired.sprites[turnShot].sprite, turnBirth.sprite);
    EXPECT_GT(projectile_journey_test::nativeDistance(retired.sprites[turnShot].pos - retired.party), 5120);
    EXPECT_LT(retired.sprites[turnShot].age, turnBirth.defaultLifetime);
    EXPECT_GT(retired.sprites[turnShot].velocity.length(), 0);
    EXPECT_FALSE(retired.sprites[turnShot].flags & SPRITE_HALT_TURN_BASED);
    EXPECT_EQ(retired.queues.pending, turnBolt.sourceObservation.queues.pending - 1);
    expectPhaseOwners(timeline, turnBolt, timeline.size() - 1);
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick(2);
    ASSERT_FALSE(timeline.back().queues.turnBased);

    for (int frame = 0; frame < 1000 && timeline.back().owners.recovery[0] > 0_ticks; ++frame)
        game.tick();
    ASSERT_NO_FATAL_FAILURE(standAtEventFace(game, 501));
    const int doorYaw = pParty->_viewYaw;
    pParty->_viewYaw = (doorYaw + 1024) % 2048; // Declared away/upward aim before emission, restored for actual face input.
    pParty->_viewPitch = 256;
    Emission doorBolt;
    ASSERT_NO_FATAL_FAILURE(emit(game, timeline, 2, MASTERY_NOVICE, 10, -1, true, &doorBolt));
    ++paidSources;
    const size_t departing = doorBolt.indices.front();
    const Packet &launch = doorBolt.sourceObservation.sprites[departing];
    ASSERT_NE(timeline.back().sprites[departing].descriptor, 0);
    // Recovery may already select this body. Clicking its portrait again would open the character screen.
    if (timeline.back().owners.active != 1) {
        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_2);
        game.tick();
    }
    ASSERT_EQ(timeline.back().owners.active, 1);
    ASSERT_EQ(timeline.back().owners.recovery[49], 0_ticks);
    ASSERT_EQ(timeline.back().screen, SCREEN_GAME);
    pParty->_viewYaw = doorYaw;
    pParty->_viewPitch = 0;
    observeDoor = true;
    game.tick();
    const size_t beforeDoor = timeline.size() - 1;
    ASSERT_NE(timeline[beforeDoor].sprites[departing].descriptor, 0);
    ASSERT_EQ(timeline[beforeDoor].screen, SCREEN_GAME);
    ASSERT_FALSE(timeline[beforeDoor].timerPaused);
    ASSERT_EQ(timeline[beforeDoor].keyboardPick.type(), OBJECT_Face);
    ASSERT_EQ(timeline[beforeDoor].keyboardEvent, 501);
    observeDoor = false; // The picker is a settled pre-input observation, not a loading-screen observer.
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    const MapId temple = pMapTable->GetMapInfo("d05.blv");
    ASSERT_NO_FATAL_FAILURE(projectile_journey_test::completeTransition(game, temple, timeline));
    const size_t arrived = timeline.size() - 1;
    ASSERT_EQ(timeline[arrived].map, temple);
    EXPECT_TRUE(timeline[arrived].queues.attacks.empty());
    EXPECT_TRUE(timeline[arrived].queues.turnEntries.empty());
    ASSERT_TRUE(pMapDeltas.contains("out01.ddm"));
    // Detached parked-map reader evidence is compared with actual taped source observations, not called a tape.
    const auto &resources = engine->_mm8SessionResources->view();
    auto base = std::make_unique<OutdoorLocation_MM8>();
    auto parked = std::make_unique<OutdoorDelta_MM8>();
    decodeMM8OutdoorBase(resources.originalGames.read("out01.odm"), base.get());
    decodeMM8OutdoorDelta(pMapDeltas.at("out01.ddm"), *base, parked.get());
    ASSERT_LT(departing, parked->spriteObjects.size());
    const auto &packet = parked->spriteObjects[departing];
    EXPECT_NE(packet.objectDescId, 0);
    EXPECT_EQ(packet.spriteId, std::to_underlying(launch.sprite));
    EXPECT_EQ(packet.uSpellID, std::to_underlying(launch.spell));
    EXPECT_EQ(packet.spell_caster_pid, launch.source.packed());
    EXPECT_EQ(packet.spell_target_pid, launch.target.packed());
    EXPECT_EQ(packet.spell_skill, std::to_underlying(launch.mastery));
    EXPECT_EQ(packet.spell_level, launch.level);
    EXPECT_EQ(packet.uAttributes, std::to_underlying(timeline[beforeDoor].sprites[departing].flags));
    EXPECT_EQ(packet.containing_item.itemId, 0);
    EXPECT_GE(packet.uTimeSinceCreated, timeline[beforeDoor].sprites[departing].age.ticks());
    EXPECT_NE(packet.velocity, Vec3s());
    isolateNativeActors();
    {
        SCOPED_TRACE("Return native door after parked airborne source");
        ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, island));
    }
    const size_t returned = timeline.size() - 1;
    ASSERT_EQ(timeline[returned].map, island);
    ASSERT_LT(departing, timeline[returned].sprites.size());
    EXPECT_EQ(timeline[returned].sprites[departing].descriptor, 0);
    expectMetadata(timeline[returned].sprites[departing], launch);
    for (size_t i = beforeDoor; i <= returned; ++i) {
        const Frame &frame = timeline[i];
        projectile_journey_test::expectOwners(frame.owners, timeline[beforeDoor].owners, 0);
        EXPECT_TRUE(frame.queues.attacks.empty());
        EXPECT_FALSE(frame.queues.turnBased);
        if (frame.map == temple) {
            EXPECT_TRUE(std::ranges::none_of(frame.sprites, [&](const Packet &sprite) {
                return sprite.descriptor && sprite.spell == launch.spell && sprite.source == launch.source;
            }));
        }
    }
    expectPhaseOwners(timeline, doorBolt, returned);
    EXPECT_EQ(timeline[returned].owners.occupied, (std::vector<size_t>{0, 49}));
    EXPECT_TRUE(timeline[returned].queues.turnEntries.empty());
    test.stopTaping();
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_paid_source_roles", paidSources);
    testing::Test::RecordProperty("actual_door_transitions", 2);
    testing::Test::RecordProperty("retained_per_frame_samples", timeline.size());
    testing::Test::RecordProperty("new_file_phases", 0);
}

namespace projectile_journey_test {
struct FlightClearance {
    size_t index;
    Vec3f pos;
    float floor;
    bool water;
    bool operator==(const FlightClearance &) const = default;
};

struct ClearanceFrame {
    int serial;
    std::vector<FlightClearance> flights;
    bool operator==(const ClearanceFrame &) const = default;
};

static ClearanceFrame sampleClearance(int serial) {
    ClearanceFrame result{serial, {}};
    for (size_t index = 0; index < pSpriteObjects.size(); ++index) {
        const auto &packet = pSpriteObjects[index];
        if ((packet.uSpellID != SPELL_MM8_CANNONBALL || packet.spriteId != static_cast<SpriteId>(560)) &&
            (packet.uSpellID != SPELL_FIRE_FIRE_BOLT || packet.spriteId != static_cast<SpriteId>(1010)))
            continue;
        bool water = false;
        int face = 0;
        const float floor = ODM_GetFloorLevel(packet.vPosition, &water, &face);
        result.flights.push_back({index, packet.vPosition, floor, water});
    }
    return result;
}

static void expectFlightClearance(const ClearanceFrame &clearance, size_t index, const Packet &packet) {
    const auto found = std::ranges::find(clearance.flights, index, &FlightClearance::index);
    ASSERT_NE(found, clearance.flights.end());
    ASSERT_EQ(found->pos, packet.pos);
    ASSERT_GT(found->floor, -29000);
    ASSERT_GT(packet.pos.z - found->floor, 64); // Above native16-unit ball size and the water/floor contact band.
}
} // namespace projectile_journey_test

GAME_TEST(MM8ProjectileJourney, ActualRemoteTimerAndPaidDiagonalFlightsCompareNativeTurnRetirementFromOneGame) {
    namespace pj = projectile_journey_test;
    test.prepareForNextTest(25, RANDOM_ENGINE_MERSENNE_TWISTER); // Resolve the two distance thresholds by ordinary small frames.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    const MapId island = pMapTable->GetMapInfo("out01.odm");
    ASSERT_EQ(engine->_currentLoadedMapId, island);
    ASSERT_FALSE(engine->config->debug.NoActors.value());
    ASSERT_FALSE(engine->config->debug.NoDamage.value());
    ASSERT_EQ(pParty->pCharacters.size(), 1u);
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(0), 0u);
    ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(6)]);
    const auto crew8 = std::ranges::find(pActors, 8, &Actor::uniqueNameIndex);
    const auto crew9 = std::ranges::find(pActors, 9, &Actor::uniqueNameIndex);
    ASSERT_NE(crew8, pActors.end());
    ASSERT_NE(crew9, pActors.end());
    ASSERT_TRUE(crew8->CanAct());
    ASSERT_TRUE(crew9->CanAct());
    const std::array<int, 2> crew = {crew8->id, crew9->id};
    for (Actor &actor : pActors)
        if (std::ranges::find(crew, actor.id) == crew.end())
            actor.aiState = Removed; // Encounter isolation leaves the two original timer source owners untouched.
    pParty->pCharacters[0].health = 10000;
    game.teleportTo(island, Vec3f(13858, -19595, 1), 0); // Declared remote-party geometry before either source exists.
    ASSERT_EQ(engine->_localEventMap.instruction(460, 0).opcode, EVENT_OnTimer);
    ASSERT_EQ(engine->_localEventMap.instruction(460, 0).data.timer_descr.alt_halfmin_interval, 30);

    auto timeline = tapes.custom([serial = 0]() mutable { return pj::sampleFrame(++serial); });
    auto clearance = tapes.custom([serial = 0]() mutable { return pj::sampleClearance(++serial); });
    test.startTaping();
    game.tick();
    const size_t timerBaseline = timeline.size() - 1;
    const Time deadline = timeline.back().clock + Duration::fromSeconds(960);
    const auto liveCannon = [](const pj::Frame &frame) {
        return std::ranges::any_of(frame.sprites, [](const pj::Packet &packet) {
            return packet.descriptor && packet.spell == SPELL_MM8_CANNONBALL && packet.sprite == static_cast<SpriteId>(560);
        });
    };
    ASSERT_FALSE(liveCannon(timeline.back()));
    for (int frame = 0; frame < 1600 && !liveCannon(timeline.back()) && timeline.back().clock < deadline; ++frame)
        game.tick(); // Ordinary registered timer polling, no explicit timer or event invocation.
    // Native sound3 is absent from this selected sound table, so playback notification cannot witness the source.
    // The first live post-physics frame precedes TB entry and is not called a zero-age/pre-physics observation.
    const auto timerFirstFlight = timeline.back();
    ASSERT_EQ(timerFirstFlight.map, island);
    ASSERT_EQ(timerFirstFlight.screen, SCREEN_GAME);
    ASSERT_FALSE(timerFirstFlight.queues.turnBased);
    ASSERT_EQ(timerFirstFlight.queues.pending, 0);
    ASSERT_GT(timerFirstFlight.clock, timeline[timerBaseline].clock);
    pj::expectOwners(timerFirstFlight.owners, timeline[timerBaseline].owners, 0);
    std::vector<size_t> balls;
    for (size_t index = 0; index < timerFirstFlight.sprites.size(); ++index) {
        const auto &packet = timerFirstFlight.sprites[index];
        if (packet.descriptor && packet.spell == SPELL_MM8_CANNONBALL && packet.sprite == static_cast<SpriteId>(560))
            balls.push_back(index);
    }
    ASSERT_EQ(balls.size(), 2u) << "Registered crew timer, clock " << timerFirstFlight.clock.ticks()
        << " elapsed " << (timerFirstFlight.clock - timeline[timerBaseline].clock).ticks()
        << " screen " << std::to_underlying(timerFirstFlight.screen)
        << " crew " << std::to_underlying(timerFirstFlight.actors[crew[0]].state)
        << "," << std::to_underlying(timerFirstFlight.actors[crew[1]].state);
    std::vector<Vec3f> authoredMuzzles;
    for (size_t index : balls) {
        const auto &packet = timerFirstFlight.sprites[index];
        ASSERT_TRUE(packet.initial == nativeCannons[0].source || packet.initial == nativeCannons[3].source);
        authoredMuzzles.push_back(packet.initial);
        ASSERT_NE(packet.pos, packet.initial);
        ASSERT_GT(packet.age, 0_ticks);
        ASSERT_LE(packet.age, timerFirstFlight.dt); // Original zero-age constructor, then exactly this ordinary physics step.
        ASSERT_EQ(packet.defaultLifetime, 768_ticks);
        ASSERT_TRUE(packet.descriptorFlags & OBJECT_DESC_TEMPORARY);
        ASSERT_TRUE(packet.descriptorFlags & OBJECT_DESC_INTERACTABLE);
        ASSERT_FALSE(packet.descriptorFlags & OBJECT_DESC_NO_GRAVITY);
        ASSERT_TRUE(packet.flags & SPRITE_IGNORE_RANGE);
        ASSERT_FALSE(packet.flags & SPRITE_HALT_TURN_BASED);
        ASSERT_EQ(packet.source, Pid::sprite(1000));
        ASSERT_EQ(packet.target, Pid());
        ASSERT_EQ(packet.level, 1);
        ASSERT_EQ(packet.mastery, MASTERY_EXPERT);
        ASSERT_EQ(packet.item, MM8ItemRecord{});
        ASSERT_GT(packet.velocity.length(), 0);
        ASSERT_GT((packet.pos - timerFirstFlight.party).length(), 5120);
        ASSERT_GT(pj::nativeDistance(packet.pos - timerFirstFlight.party), 5120);
    }
    ASSERT_NE(authoredMuzzles[0], authoredMuzzles[1]);
    const size_t realTimeStep = timeline.size() - 1;
    ASSERT_EQ(clearance.back().serial, timeline.back().serial);
    for (size_t index : balls) {
        const auto &packet = timeline[realTimeStep].sprites[index];
        ASSERT_NE(packet.descriptor, 0); // Actual same-world collision-free control before the turn-mode comparison.
        ASSERT_EQ(packet.sprite, static_cast<SpriteId>(560));
        ASSERT_GT(packet.age, 0_ticks);
        ASSERT_LT(packet.age, packet.defaultLifetime);
        ASSERT_NE(packet.pos, packet.initial);
        ASSERT_GT(packet.velocity.length(), 0);
        ASSERT_NO_FATAL_FAILURE(pj::expectFlightClearance(clearance.back(), index, packet));
    }

    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    const size_t turnStep = timeline.size() - 1;
    const auto &turned = timeline[turnStep];
    ASSERT_TRUE(turned.queues.turnBased);
    ASSERT_EQ(turned.queues.pending, 0);
    ASSERT_FALSE(turned.queues.turnEntries.empty());
    ASSERT_EQ(std::get<0>(turned.queues.turnEntries.front()), Pid::character(0));
    ASSERT_EQ(clearance.back().serial, turned.serial);
    for (size_t index : balls) {
        SCOPED_TRACE(fmt::format("Original HALT-clear native timer source{}", index));
        const auto &packet = turned.sprites[index];
        const auto &before = timeline[realTimeStep].sprites[index];
        ASSERT_EQ(packet.sprite, static_cast<SpriteId>(560)); // No impact561 conversion, age expiry or zero-speed stop.
        ASSERT_GT(packet.age, before.age);
        ASSERT_LT(packet.age, before.defaultLifetime);
        ASSERT_NE(packet.pos, before.pos);
        ASSERT_GT(packet.velocity.length(), 0);
        ASSERT_FALSE(packet.flags & SPRITE_HALT_TURN_BASED);
        ASSERT_GT((packet.pos - turned.party).length(), 5120);
        ASSERT_GT(pj::nativeDistance(packet.pos - turned.party), 5120);
        ASSERT_NO_FATAL_FAILURE(pj::expectFlightClearance(clearance.back(), index, packet));
        pj::expectMetadata(packet, timerFirstFlight.sprites[index]);
        // Native472C9F skips the far-distance consumer when the actual packet has no HALT bit.
        EXPECT_NE(packet.descriptor, 0);
    }
    for (size_t i = timerBaseline; i <= turnStep; ++i) {
        ASSERT_EQ(timeline[i].map, island);
        ASSERT_EQ(timeline[i].screen, SCREEN_GAME);
        pj::expectOwners(timeline[i].owners, timeline[timerBaseline].owners, 0);
        EXPECT_TRUE(timeline[i].queues.attacks.empty());
        EXPECT_EQ(timeline[i].queues.pending, 0);
    }
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick(2);
    ASSERT_FALSE(timeline.back().queues.turnBased);
    for (int frame = 0; frame < 1000; ++frame) {
        bool airborne = false;
        for (size_t index : balls)
            airborne |= timeline.back().sprites[index].descriptor != 0;
        if (!airborne)
            break;
        game.tick();
    }
    for (size_t index : balls)
        ASSERT_EQ(timeline.back().sprites[index].descriptor, 0);

    pj::isolateNativeActors();
    // Declared fall protection and elevated source geometry, not Feather Fall acquisition or a flight outcome.
    ASSERT_TRUE(pParty->pPartyBuffs[PARTY_BUFF_FEATHER_FALL].Apply(
        pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_MASTER, 1, 0, -1));
    game.teleportTo(island, Vec3f(13858, -19595, 5000), 0);
    pj::prepareCaster(2, MASTERY_NOVICE, 10); // Declared legal source, no class/learning-acquisition credit.
    pParty->_viewYaw = 108;
    pParty->_viewPitch = 75;
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    ASSERT_NO_FATAL_FAILURE(pj::awaitCasterTurn(game, timeline));
    pj::Emission diagonal;
    ASSERT_NO_FATAL_FAILURE(pj::emit(game, timeline, 2, MASTERY_NOVICE, 10, -1, true, &diagonal));
    ASSERT_EQ(diagonal.indices.size(), 1u);
    const size_t shot = diagonal.indices.front();
    const auto &birth = diagonal.sourceObservation.sprites[shot];
    ASSERT_EQ(birth.sprite, static_cast<SpriteId>(1010));
    ASSERT_EQ(birth.defaultLifetime, 768_ticks);
    ASSERT_TRUE(birth.flags & SPRITE_HALT_TURN_BASED);
    ASSERT_TRUE(birth.descriptorFlags & OBJECT_DESC_NO_GRAVITY);
    ASSERT_GT(birth.velocity.x, 0);
    ASSERT_GT(birth.velocity.y, 0);
    ASSERT_GT(birth.velocity.z, 0);
    ASSERT_EQ(diagonal.sourceObservation.queues.pending, timeline[diagonal.baseline].queues.pending + 1);
    size_t crossing = 0;
    for (int frame = 0; frame < 1000; ++frame) {
        const auto &now = timeline.back();
        const auto &packet = now.sprites[shot];
        ASSERT_EQ(packet.sprite, birth.sprite) << "Diagonal source collided before reaching the comparison window";
        ASSERT_LT(packet.age, birth.defaultLifetime);
        ASSERT_GT(packet.velocity.length(), 0);
        if (now.serial > diagonal.sourceObservation.serial && pj::nativeDistance(packet.pos - now.party) > 5120) {
            crossing = timeline.size() - 1;
            break;
        }
        ASSERT_NE(packet.descriptor, 0);
        ASSERT_TRUE(packet.flags & SPRITE_HALT_TURN_BASED);
        ASSERT_EQ(now.queues.pending, diagonal.sourceObservation.queues.pending);
        game.tick();
    }
    ASSERT_GT(crossing, diagonal.baseline);
    const auto atCrossing = timeline[crossing];
    const auto &packet = atCrossing.sprites[shot];
    const auto &prior = timeline[crossing - 1];
    ASSERT_NE(prior.sprites[shot].descriptor, 0);
    ASSERT_LE(pj::nativeDistance(prior.sprites[shot].pos - prior.party), 5120);
    ASSERT_GT(pj::nativeDistance(packet.pos - atCrossing.party), 5120);
    ASSERT_LT((packet.pos - atCrossing.party).length(), 5120); // Actual unequal consumer predicates, not a placed result.
    ASSERT_NE(packet.pos, birth.pos);
    ASSERT_GT(packet.age, 0_ticks);
    ASSERT_LT(packet.age, birth.defaultLifetime);
    ASSERT_EQ(clearance.back().serial, atCrossing.serial);
    ASSERT_NO_FATAL_FAILURE(pj::expectFlightClearance(clearance.back(), shot, packet));
    pj::expectMetadata(packet, birth);
    EXPECT_EQ(packet.descriptor, 0); // Native472CDE..472D2C uses the independently pinned integer approximation.
    EXPECT_FALSE(packet.flags & SPRITE_HALT_TURN_BASED);
    EXPECT_EQ(atCrossing.queues.pending, diagonal.sourceObservation.queues.pending - 1);
    for (int frame = 0; frame < 1000 && timeline.back().sprites[shot].descriptor; ++frame)
        game.tick();
    EXPECT_EQ(timeline.back().sprites[shot].descriptor, 0);
    EXPECT_EQ(timeline.back().sprites[shot].sprite, birth.sprite);
    EXPECT_LT(timeline.back().sprites[shot].age, birth.defaultLifetime);
    EXPECT_FALSE(timeline.back().sprites[shot].flags & SPRITE_HALT_TURN_BASED);
    EXPECT_EQ(timeline.back().queues.pending, diagonal.sourceObservation.queues.pending - 1);
    pj::expectPhaseOwners(timeline, diagonal, timeline.size() - 1);
    test.stopTaping();
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("frame_time_ms", 25);
    testing::Test::RecordProperty("actual_registered_timer_cannonballs", balls.size());
    testing::Test::RecordProperty("ordinary_timer_elapsed_ticks", (timerFirstFlight.clock - timeline[timerBaseline].clock).ticks());
    testing::Test::RecordProperty("actual_paid_diagonal_halt_sources", 1);
    testing::Test::RecordProperty("native_distance_at_comparison", pj::nativeDistance(packet.pos - atCrossing.party));
    testing::Test::RecordProperty("euclidean_distance_at_comparison", (packet.pos - atCrossing.party).length());
    testing::Test::RecordProperty("retained_per_frame_samples", timeline.size());
    testing::Test::RecordProperty("new_file_phases", 0);
}
