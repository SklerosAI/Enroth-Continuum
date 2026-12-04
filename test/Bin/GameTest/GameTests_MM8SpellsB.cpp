#include <algorithm>
#include <functional>
#include <string>
#include <tuple>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8FirstMapGreetingTestHelpers.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Timer.h"
#include "Engine/Spells/SpellEnums.h"

#include "GUI/GUIEnums.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/GUIWindow.h"

#include "Utility/Math/TrigLut.h"

static constexpr MonsterId MM8_MONSTER_REGNAN_BRIGADIER = static_cast<MonsterId>(12);
static constexpr MonsterId MM8_MONSTER_VAMPIRE_MINION = static_cast<MonsterId>(52);
static constexpr MonsterId MM8_MONSTER_DANCING_LIGHT = static_cast<MonsterId>(97);
static constexpr MonsterId MM8_MONSTER_FIRE_LIZARD = static_cast<MonsterId>(128);

static void createHero(EngineController &game, Skill skill, CombinedSkillValue value, SpellId spell) {
    // Creates the MM8 hero, enters the first map and teaches the hero the spell at the given skill.
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_D, PlatformKey::KEY_R, PlatformKey::KEY_A, PlatformKey::KEY_K}) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    game.pressGuiButton("PartyCreation_Skill4");
    game.tick();
    game.pressGuiButton("PartyCreation_Skill0");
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
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));

    Character &hero = pParty->pCharacters[0];
    hero.setSkillValue(skill, value);
    hero.setSpellKnown(spell);
    hero.mana = 100;
}

static void createDragon(EngineController &game, Mastery mastery, int level, SpellId spell) {
    // MM8's creation screen doesn't offer the Dragon faces, so the created hero becomes a Dragon.
    createHero(game, SKILL_DRAGON_ABILITY, CombinedSkillValue(level, mastery), spell);
    pParty->pCharacters[0].classType = CLASS_MM8_DRAGON;
}

static void castFromSpellbook(EngineController &game, SpellId spell) {
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_CastSpellFromBook, std::to_underlying(spell), 0);
    game.tick();
}

// A spell takes effect before its frame advances the game clock, so the tape counts a buff's time from the previous
// frame.
static TestTape<Duration> buffDurationTape(CommonTapeRecorder &tapes, std::function<const SpellBuff &()> buff) {
    return tapes.custom([buff = std::move(buff), frameStart = pParty->GetPlayingTime()]() mutable {
        const Duration result = buff().Active() ? buff().expireTime - frameStart : Duration();
        frameStart = pParty->GetPlayingTime();
        return result;
    });
}

static void checkFlight(EngineController &game, TestController &test, CommonTapeRecorder &tapes,
                        CharacterTapeRecorder &charTapes, Mastery mastery, const AccessibleVector<int> &mana) {
    // Casts Flight at skill 2, flies up and stays aloft for five game minutes.
    createDragon(game, mastery, 2, SPELL_DRAGON_FLIGHT);
    auto mpTape = charTapes.mp(0);
    auto recoveryTape = charTapes.custom(0, [](const Character &character) { return character.timeToRecovery; });
    auto soundsTape = tapes.sounds();
    auto flyTape = buffDurationTape(tapes, []() -> const SpellBuff & { return pParty->pPartyBuffs[PARTY_BUFF_FLY]; });
    auto flyingTape = tapes.custom([] { return pParty->bFlying; });
    auto heightTape = tapes.custom([] { return pParty->pos.z; });
    test.startTaping();

    const Duration priorRecoveryRounding = pParty->_roundingDt;
    castFromSpellbook(game, SPELL_DRAGON_FLIGHT);
    Duration castingRecovery = gameTimer->dt() + priorRecoveryRounding;
    if (pParty->uFlags2 & PARTY_FLAGS_2_RUNNING)
        castingRecovery /= 2;
    EXPECT_FALSE(pParty->pPartyBuffs[PARTY_BUFF_FLY].isGM);
    game.pressKey(PlatformKey::KEY_PAGEUP);
    game.tick(10); // The party rises clear of the ground.
    game.releaseKey(PlatformKey::KEY_PAGEUP);
    game.tick(100);

    EXPECT_EQ(flyTape.max(), Duration::fromHours(2));
    EXPECT_EQ(mpTape, mana);
    // Native row124 recovery250 scales to533 ticks. Account for elapsed recovery, including running and rounding.
    EXPECT_EQ(recoveryTape.max() + castingRecovery, 533_ticks);
    EXPECT_CONTAINS(soundsTape.flatten(), static_cast<SoundId>(21020));
    EXPECT_EQ(flyingTape, tape(false, true));
    EXPECT_GT(heightTape.back(), heightTape.front());
}

// A projectile lands after its frame advanced the game clock, so the tape counts a buff's time from the frame's end.
static TestTape<Duration> landedBuffDurationTape(CommonTapeRecorder &tapes, std::function<const SpellBuff &()> buff) {
    return tapes.custom([buff = std::move(buff)] {
        return buff().Active() ? buff().expireTime - pParty->GetPlayingTime() : Duration();
    });
}

static Vec3f ahead(float distance, float sideways = 0) {
    const Vec3f facing(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    const Vec3f left(-facing.y, facing.x, 0);
    return pParty->pos + facing * distance + left * sideways;
}

GAME_TEST(MM8SpellsB, FlameBlast) {
    // Flame Blast was refused as an unimplemented spell. It flies like a Fireball and its explosion hurts every
    // monster near the one it hits. MM8 has no spellbook page yet, so the cast is the message the spellbook's second
    // click sends.
    createDragon(game, MASTERY_GRANDMASTER, 1, SPELL_DRAGON_FLAME_BLAST);
    const int target = game.spawnMonster(ahead(1500), MM8_MONSTER_REGNAN_BRIGADIER, SPAWN_DUMMY)->id;
    const int neighbour = game.spawnMonster(ahead(1500, 200), MM8_MONSTER_REGNAN_BRIGADIER, SPAWN_DUMMY)->id;
    const int farAway = game.spawnMonster(ahead(1500, 1500), MM8_MONSTER_REGNAN_BRIGADIER, SPAWN_DUMMY)->id;
    auto hpTape = actorTapes.hps({target, neighbour, farAway});
    auto mpTape = charTapes.mp(0);
    auto partyHpTape = charTapes.hp(0);
    auto recoveringTape = charTapes.isRecovering(0);
    auto portraitTape = charTapes.portrait(0);
    auto soundsTape = tapes.sounds();
    auto spritesTape = tapes.sprites();
    test.startTaping();

    castFromSpellbook(game, SPELL_DRAGON_FLAME_BLAST);
    game.pointMouseAtActor(target);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(5); // The fireball flies to the monster and explodes.

    EXPECT_EQ(mpTape.delta(), -10);
    EXPECT_EQ(recoveringTape.frontBack(), tape(false, true));
    EXPECT_CONTAINS(portraitTape, PORTRAIT_CAST_SPELL);
    EXPECT_CONTAINS(soundsTape.flatten(), static_cast<SoundId>(21010));
    EXPECT_CONTAINS(spritesTape.flatten(), static_cast<SpriteId>(12010));
    EXPECT_CONTAINS(spritesTape.flatten(), static_cast<SpriteId>(12011));
    for (int i : {0, 1}) {
        EXPECT_LE(hpTape.slice(i).delta(), -13); // Grandmaster, 12 plus 1-12 per point of skill.
        EXPECT_GE(hpTape.slice(i).delta(), -24);
    }
    EXPECT_EQ(hpTape.slice(2).delta(), 0);
    EXPECT_EQ(partyHpTape.size(), 1);
}

GAME_TEST(MM8SpellsB, FlightDrains) {
    // Flight was refused as an unimplemented spell. Below Grandmaster it is MM8's Fly, an hour per point of skill that
    // drains a spell point every five minutes aloft. MM8 has no spellbook page yet, so the cast is the message the
    // spellbook's second click sends.
    checkFlight(game, test, tapes, charTapes, MASTERY_MASTER, tape(85, 84));
}

GAME_TEST(MM8SpellsB, FlightAtGrandmaster) {
    // Flight was refused as an unimplemented spell. At Grandmaster it drains no spell points. MM8 has no spellbook page
    // yet, so the cast is the message the spellbook's second click sends.
    checkFlight(game, test, tapes, charTapes, MASTERY_GRANDMASTER, tape(85));
}

GAME_TEST(MM8SpellsB, FearAtNovice) {
    // Fear was refused as an unimplemented spell. Below Master it flies at the monster the Dragon points at and
    // frightens it for 3 minutes per point of skill. MM8 has no spellbook page yet, so the cast is the message the
    // spellbook's second click sends.
    createDragon(game, MASTERY_NOVICE, 2, SPELL_DRAGON_FEAR);
    const int target = game.spawnMonster(ahead(1000), MM8_MONSTER_REGNAN_BRIGADIER, SPAWN_DUMMY)->id;
    const int bystander = game.spawnMonster(ahead(1000, 300), MM8_MONSTER_REGNAN_BRIGADIER, SPAWN_DUMMY)->id;
    game.tick(); // The monsters show up on screen.
    auto afraidTape = actorTapes.haveBuffs({target, bystander}, ACTOR_BUFF_AFRAID);
    auto timeLeftTape = landedBuffDurationTape(tapes, [target]() -> const SpellBuff & { return pActors[target].buffs[ACTOR_BUFF_AFRAID]; });
    auto mpTape = charTapes.mp(0);
    auto soundsTape = tapes.sounds();
    auto spritesTape = tapes.sprites();
    test.startTaping();

    game.pointMouseAtActor(target);
    castFromSpellbook(game, SPELL_DRAGON_FEAR);
    game.tick(10); // The projectile flies to the monster.

    EXPECT_EQ(afraidTape, tape({false, false}, {true, false}));
    EXPECT_EQ(timeLeftTape.max(), Duration::fromMinutes(6));
    EXPECT_EQ(mpTape, tape(100, 95));
    EXPECT_CONTAINS(soundsTape.flatten(), static_cast<SoundId>(21000));
    EXPECT_CONTAINS(spritesTape.flatten(), static_cast<SpriteId>(12000));
}

GAME_TEST(MM8SpellsB, FearAtMaster) {
    // Fear was refused as an unimplemented spell. At Master it frightens every monster within 512 of the party for 5
    // minutes per point of skill, and MM8 stops at the first undead monster it comes to. MM8 has no spellbook page yet,
    // so the cast is the message the spellbook's second click sends.
    createDragon(game, MASTERY_MASTER, 2, SPELL_DRAGON_FEAR);
    const int first = game.spawnMonster(ahead(300, -200), MM8_MONSTER_REGNAN_BRIGADIER, SPAWN_DUMMY)->id;
    const int farAway = game.spawnMonster(ahead(900), MM8_MONSTER_REGNAN_BRIGADIER, SPAWN_DUMMY)->id;
    const int undead = game.spawnMonster(ahead(300), MM8_MONSTER_VAMPIRE_MINION, SPAWN_DUMMY)->id;
    const int last = game.spawnMonster(ahead(300, 200), MM8_MONSTER_REGNAN_BRIGADIER, SPAWN_DUMMY)->id;
    auto afraidTape = actorTapes.haveBuffs({first, farAway, undead, last}, ACTOR_BUFF_AFRAID);
    auto timeLeftTape = buffDurationTape(tapes, [first]() -> const SpellBuff & { return pActors[first].buffs[ACTOR_BUFF_AFRAID]; });
    auto mpTape = charTapes.mp(0);
    auto soundsTape = tapes.sounds();
    test.startTaping();

    castFromSpellbook(game, SPELL_DRAGON_FEAR);

    EXPECT_EQ(afraidTape, tape({true, false, false, false}));
    EXPECT_EQ(timeLeftTape.max(), Duration::fromMinutes(10));
    EXPECT_EQ(mpTape, tape(95));
    EXPECT_CONTAINS(soundsTape.flatten(), static_cast<SoundId>(21000));
}

GAME_TEST(MM8SpellsB, SummonWisp) {
    // Summon Wisp was refused as an unimplemented spell. Below Master it summons a friendly Dancing Light for 5 minutes
    // per point of skill, one per caster, and the Dancing Light vanishes when the spell runs out. MM8 has no spellbook
    // page yet, so the cast is the message the spellbook's second click sends.
    createHero(game, SKILL_LIGHT, CombinedSkillValue(1, MASTERY_EXPERT), SPELL_LIGHT_SUMMON_WISP);
    auto lightsTape = tapes.custom([] {
        return static_cast<int>(std::ranges::count_if(pActors, [](const Actor &actor) {
            return actor.monsterInfo.id == MM8_MONSTER_DANCING_LIGHT && actor.aiState != Removed;
        }));
    });
    auto friendlyTape = tapes.custom([] {
        return std::ranges::all_of(pActors, [](Actor &actor) {
            // Native allies raise their hostility byte when attacking enemies; their party relation stays friendly.
            return actor.monsterInfo.id != MM8_MONSTER_DANCING_LIGHT ||
                   (actor.GetActorsRelation(nullptr) == HOSTILITY_FRIENDLY && actor.summonerId == Pid::character(0));
        });
    });
    auto mpTape = charTapes.mp(0);
    auto soundsTape = tapes.sounds();
    auto statusTape = tapes.statusBar();
    test.startTaping();

    castFromSpellbook(game, SPELL_LIGHT_SUMMON_WISP);
    castFromSpellbook(game, SPELL_LIGHT_SUMMON_WISP);
    game.tick(100); // Five game minutes.

    EXPECT_EQ(lightsTape, tape(1, 0));
    EXPECT_EQ(friendlyTape, tape(true));
    EXPECT_EQ(mpTape, tape(75));
    EXPECT_CONTAINS(soundsTape.flatten(), static_cast<SoundId>(17040));
    EXPECT_CONTAINS(statusTape, std::string("This character can't summon any more monsters!"));
}

GAME_TEST(MM8SpellsB, DarkGrasp) {
    // Dark Grasp was refused as an unimplemented spell. It quarters the speed of the monster it hits, halves its armor
    // and its melee damage and keeps it to melee, for 5 minutes per point of skill at Master. MM8 has no spellbook
    // page yet, so the cast is the message the spellbook's second click sends.
    createHero(game, SKILL_DARK, CombinedSkillValue(2, MASTERY_MASTER), SPELL_DARK_DARK_GRASP);
    const int target = game.spawnMonster(ahead(1000), MM8_MONSTER_REGNAN_BRIGADIER, SPAWN_DUMMY)->id;
    const int bystander = game.spawnMonster(ahead(1000, 300), MM8_MONSTER_REGNAN_BRIGADIER, SPAWN_DUMMY)->id;
    game.tick(); // The monsters show up on screen.
    auto buffsTape = actorTapes.custom({target, bystander}, [](const Actor &actor) {
        return std::tuple(actor.buffs[ACTOR_BUFF_SLOWED].Active() ? actor.buffs[ACTOR_BUFF_SLOWED].power : 0,
                          actor.buffs[ACTOR_BUFF_HALVED_ARMOR].Active(), actor.mm8Buffs[ACTOR_BUFF_MM8_MELEE_ONLY].Active(),
                          actor.mm8Buffs[ACTOR_BUFF_MM8_DAMAGE_HALVED].Active());
    });
    auto timeLeftTape = landedBuffDurationTape(tapes, [target]() -> const SpellBuff & { return pActors[target].mm8Buffs[ACTOR_BUFF_MM8_MELEE_ONLY]; });
    auto mpTape = charTapes.mp(0);
    auto soundsTape = tapes.sounds();
    auto spritesTape = tapes.sprites();
    test.startTaping();

    castFromSpellbook(game, SPELL_DARK_DARK_GRASP);
    game.pointMouseAtActor(target);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(10); // The projectile flies to the monster.

    EXPECT_EQ(buffsTape, tape({std::tuple(0, false, false, false), std::tuple(0, false, false, false)},
                              {std::tuple(4, true, true, true), std::tuple(0, false, false, false)}));
    EXPECT_EQ(timeLeftTape.max(), Duration::fromMinutes(10));
    EXPECT_EQ(mpTape.delta(), -45);
    EXPECT_CONTAINS(soundsTape.flatten(), static_cast<SoundId>(18070));
    EXPECT_CONTAINS(spritesTape.flatten(), static_cast<SpriteId>(9070));
}

GAME_TEST(MM8SpellsB, WingBuffet) {
    // Wing Buffet was refused as an unimplemented spell. It stuns the monsters in front of the Dragon and blows them
    // away from the party. MM8 has no spellbook page yet, so the cast is the message the spellbook's second click
    // sends.
    createDragon(game, MASTERY_GRANDMASTER, 1, SPELL_DRAGON_WING_BUFFET);
    const int front = game.spawnMonster(ahead(800), MM8_MONSTER_REGNAN_BRIGADIER, SPAWN_DUMMY)->id;
    const int behind = game.spawnMonster(ahead(-800), MM8_MONSTER_REGNAN_BRIGADIER, SPAWN_DUMMY)->id;
    game.tick(); // The monsters show up on screen.
    auto stateTape = actorTapes.aiStates({front, behind});
    auto distanceTape = actorTapes.custom(front, [](const Actor &actor) { return static_cast<int>((actor.pos - pParty->pos).xy().length()); });
    auto mpTape = charTapes.mp(0);
    auto soundsTape = tapes.sounds();
    test.startTaping();

    castFromSpellbook(game, SPELL_DRAGON_WING_BUFFET);
    game.tick(5); // The wind carries the monster off.

    EXPECT_CONTAINS(stateTape.slice(0), InPain);
    EXPECT_MISSES(stateTape.slice(1), InPain);
    EXPECT_GT(distanceTape.back(), distanceTape.front());
    EXPECT_EQ(mpTape, tape(70));
    EXPECT_CONTAINS(soundsTape.flatten(), static_cast<SoundId>(21030));
}

GAME_TEST(MM8SpellsB, DragonRangedAttack) {
    // A Dragon hit a monster in reach like any hero. MM8's Dragons always fire their bolt, which rolls no to-hit and
    // which no resistance halves, not even a fire lizard's: 10 plus 1-10 per point of the Dragon ability.
    createDragon(game, MASTERY_NOVICE, 1, SPELL_DRAGON_FEAR);
    const int lizard = game.spawnMonster(ahead(300), MM8_MONSTER_FIRE_LIZARD, SPAWN_STATIONARY)->id;
    game.tick(); // The monster shows up on screen.
    auto hpTape = actorTapes.hp(lizard);
    auto mpTape = charTapes.mp(0);
    auto recoveringTape = charTapes.isRecovering(0);
    auto portraitTape = charTapes.portrait(0);
    auto soundsTape = tapes.sounds();
    test.startTaping();

    game.pointMouseAtActor(lizard);
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick(5); // The bolt flies to the monster.

    EXPECT_LE(hpTape.delta(), -11);
    EXPECT_GE(hpTape.delta(), -20);
    EXPECT_EQ(mpTape, tape(100));
    EXPECT_EQ(recoveringTape.frontBack(), tape(false, true));
    EXPECT_CONTAINS(portraitTape, PORTRAIT_CAST_SPELL);
    EXPECT_CONTAINS(soundsTape.flatten(), static_cast<SoundId>(18080));
}
