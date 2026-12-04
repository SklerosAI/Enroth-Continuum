#include <algorithm>
#include <array>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtInterpreter.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Spells/MM8RacialSpells.h"
#include "Engine/Spells/SpellEnums.h"

#include "GUI/GUIEnums.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIGame.h"

#include "Utility/Math/TrigLut.h"

static constexpr MonsterId MM8_MONSTER_LIZARDMAN_SOLDIER = static_cast<MonsterId>(4);
static constexpr MonsterId MM8_MONSTER_MASTER_NECROMANCER = static_cast<MonsterId>(57);
static constexpr MonsterId MM8_MONSTER_OGRE_WARRIOR = static_cast<MonsterId>(32);
static constexpr MonsterId MM8_MONSTER_LESSER_FIRE_ELEMENTAL = static_cast<MonsterId>(73);
static constexpr MonsterId MM8_MONSTER_FEAR = static_cast<MonsterId>(151);
static constexpr MonsterId MM8_MONSTER_PIRATE_MAGI = static_cast<MonsterId>(188);

static void createHero(EngineController &game, Class clazz) {
    // Creates the MM8 hero of the given race through the creation screen, and enters the first map.
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (int face = 0; face < 28 && pParty->pCharacters[0].classType != clazz; face++) {
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    ASSERT_EQ(pParty->pCharacters[0].classType, clazz);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_H, PlatformKey::KEY_E, PlatformKey::KEY_R, PlatformKey::KEY_O}) {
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
    for (int i = 0; i < 30 && current_screen_type != SCREEN_NPC_DIALOGUE; i++) // The first map greets the party.
        game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(pParty->pCharacters[0].classType, clazz);
}

static void teachAbility(SpellId spell, Skill skill, int level, Mastery mastery) {
    // A racial ability past the first comes from a mastery teacher, which MM8 can't reach yet.
    Character &hero = pParty->pCharacters[0];
    hero.setSkillValue(skill, CombinedSkillValue(level, mastery));
    hero.setSpellKnown(spell, true);
    hero.mana = 100;
}

static void castFromSpellbook(EngineController &game, SpellId spell) {
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_CastSpellFromBook, std::to_underlying(spell), 0);
    game.tick();
}

static int spawnAhead(EngineController &game, MonsterId id, int distance, int sideways, SpawnFlags flags) {
    const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    const Vec3f left(-ahead.y, ahead.x, 0);
    return game.spawnMonster(pParty->pos + ahead * distance + left * sideways, id, flags)->id;
}

static void waitForRecovery(EngineController &game) {
    for (int i = 0; i < 100 && pParty->pCharacters[0].timeToRecovery > 0_ticks; i++)
        game.tick();
    ASSERT_EQ(pParty->pCharacters[0].timeToRecovery, 0_ticks);
}

static auto mm8ActorBuffTape(ActorTapeRecorder &actorTapes, int actor, ActorBuff buff) {
    return actorTapes.custom(actor, [buff](const Actor &a) { return a.mm8Buffs[buff].Active(); });
}

static auto mm8CharacterBuffTape(CharacterTapeRecorder &charTapes, CharacterBuff buff) {
    return charTapes.custom(0, [buff](const Character &c) { return c.mm8CharacterBuffs[buff].Active(); });
}

GAME_TEST(MM8RacialSpells, DarkfireBoltTakesLowerResistance) {
    // Darkfire Bolt has an unknown school in spells.txt, so it hit as a physical spell. MM8 makes it fire or dark,
    // whichever the monster resists less. MM8 has no spellbook page yet, so the cast is the message the spellbook's
    // second click sends.
    createHero(game, CLASS_MM8_DARK_ELF);
    teachAbility(SPELL_DARK_ELF_DARKFIRE_BOLT, SKILL_DARK_ELF_ABILITY, 20, MASTERY_GRANDMASTER);
    pParty->pCharacters[0].health = 10000; // Outlasts the monsters' spells.
    const int necromancer = spawnAhead(game, MM8_MONSTER_MASTER_NECROMANCER, 700, -300, SPAWN_STATIONARY); // Immune to dark.
    const int elemental = spawnAhead(game, MM8_MONSTER_LESSER_FIRE_ELEMENTAL, 700, 0, SPAWN_STATIONARY); // Immune to fire.
    const int fear = spawnAhead(game, MM8_MONSTER_FEAR, 700, 300, SPAWN_STATIONARY); // Immune to physical.
    auto necromancerHpTape = actorTapes.hp(necromancer);
    auto elementalHpTape = actorTapes.hp(elemental);
    auto fearHpTape = actorTapes.hp(fear);
    auto mpTape = charTapes.mp(0);
    auto soundsTape = tapes.sounds();
    test.startTaping();

    for (int target : {fear, elemental, necromancer}) {
        waitForRecovery(game);
        castFromSpellbook(game, SPELL_DARK_ELF_DARKFIRE_BOLT);
        game.pointMouseAtActor(target);
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick(3); // The bolt flies to the monster.
    }

    EXPECT_LT(necromancerHpTape.delta(), 0);
    EXPECT_LT(elementalHpTape.delta(), 0);
    EXPECT_LT(fearHpTape.delta(), 0);
    EXPECT_EQ(mpTape.delta(), -90);
    EXPECT_CONTAINS(soundsTape.flatten(), static_cast<SoundId>(19030));
}

GAME_TEST(MM8RacialSpells, LifedrainHealsCaster) {
    // Lifedrain rolled no damage and healed nobody. MM8 heals the Vampire by a third of the damage, at most a third of
    // the monster's hit points. MM8 has no spellbook page yet, so the cast is the message the spellbook's second click
    // sends.
    createHero(game, CLASS_MM8_VAMPIRE);
    ASSERT_TRUE(pParty->pCharacters[0].knowsSpell(SPELL_VAMPIRE_LIFEDRAIN));
    pParty->pCharacters[0].health = 1;
    const int monster = spawnAhead(game, MM8_MONSTER_LIZARDMAN_SOLDIER, 600, 0, SPAWN_DUMMY);
    auto monsterHpTape = actorTapes.hp(monster);
    auto hpTape = charTapes.hp(0);
    auto mpTape = charTapes.mp(0);
    auto soundsTape = tapes.sounds();
    test.startTaping();

    castFromSpellbook(game, SPELL_VAMPIRE_LIFEDRAIN);
    game.pointMouseAtActor(monster);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(5); // The bolt flies to the monster.

    const int damage = -monsterHpTape.delta();
    EXPECT_GE(damage, 4); // Novice skill 1 is 3 plus one 3-sided die.
    EXPECT_LE(damage, 6);
    EXPECT_EQ(hpTape.delta(), damage / 3);
    EXPECT_EQ(mpTape.delta(), -5);
    EXPECT_CONTAINS(soundsTape.flatten(), static_cast<SoundId>(20000));
}

GAME_TEST(MM8RacialSpells, CharmHitsMonstersAroundTarget) {
    // Vampire Charm charms every monster within 256 of the one it hits. MM8 has no spellbook page yet, so the cast is
    // the message the spellbook's second click sends.
    createHero(game, CLASS_MM8_VAMPIRE);
    teachAbility(SPELL_VAMPIRE_CHARM, SKILL_VAMPIRE_ABILITY, 5, MASTERY_MASTER);
    const int target = spawnAhead(game, MM8_MONSTER_LIZARDMAN_SOLDIER, 800, 0, SPAWN_DUMMY);
    const int neighbour = spawnAhead(game, MM8_MONSTER_LIZARDMAN_SOLDIER, 800, 200, SPAWN_DUMMY);
    const int farAway = spawnAhead(game, MM8_MONSTER_LIZARDMAN_SOLDIER, 800, -600, SPAWN_DUMMY);
    auto charmTape = actorTapes.custom(target, [](const Actor &a) { return a.buffs[ACTOR_BUFF_CHARM].expireTime; });
    auto neighbourCharmTape = actorTapes.hasBuff(neighbour, ACTOR_BUFF_CHARM);
    auto farCharmTape = actorTapes.hasBuff(farAway, ACTOR_BUFF_CHARM);
    auto timeTape = tapes.time();
    auto mpTape = charTapes.mp(0);
    auto soundsTape = tapes.sounds();
    test.startTaping();

    castFromSpellbook(game, SPELL_VAMPIRE_CHARM);
    game.pointMouseAtActor(target);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(5); // The bolt flies to the monster.

    ASSERT_EQ(charmTape.size(), 2);
    EXPECT_EQ(neighbourCharmTape, tape(false, true));
    EXPECT_EQ(farCharmTape, tape(false));
    EXPECT_EQ(mpTape.delta(), -15);
    EXPECT_CONTAINS(soundsTape.flatten(), static_cast<SoundId>(20020));
    EXPECT_CONTAINS(timeTape, charmTape.back() - mm8::spellDuration(3600 * 5)); // Master charms for an hour per skill point.
}

GAME_TEST(MM8RacialSpells, BlindLandsOnTarget) {
    // Blind makes the monster it hits fight only with its first attack and wander off from far targets. MM8 has no
    // spellbook page yet, so the cast is the message the spellbook's second click sends.
    createHero(game, CLASS_MM8_DARK_ELF);
    teachAbility(SPELL_DARK_ELF_BLIND, SKILL_DARK_ELF_ABILITY, 4, MASTERY_MASTER);
    const int target = spawnAhead(game, MM8_MONSTER_LIZARDMAN_SOLDIER, 800, 0, SPAWN_DUMMY);
    const int other = spawnAhead(game, MM8_MONSTER_LIZARDMAN_SOLDIER, 800, -600, SPAWN_DUMMY);
    auto meleeOnlyTape = mm8ActorBuffTape(actorTapes, target, ACTOR_BUFF_MM8_MELEE_ONLY);
    auto wanderTape = actorTapes.custom(target, [](const Actor &a) { return a.mm8Buffs[ACTOR_BUFF_MM8_WANDER].expireTime; });
    auto otherMeleeOnlyTape = mm8ActorBuffTape(actorTapes, other, ACTOR_BUFF_MM8_MELEE_ONLY);
    auto timeTape = tapes.time();
    auto mpTape = charTapes.mp(0);
    auto soundsTape = tapes.sounds();
    test.startTaping();

    castFromSpellbook(game, SPELL_DARK_ELF_BLIND);
    game.pointMouseAtActor(target);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(5); // The bolt flies to the monster.

    EXPECT_EQ(meleeOnlyTape, tape(false, true));
    EXPECT_EQ(otherMeleeOnlyTape, tape(false));
    EXPECT_EQ(mpTape.delta(), -15);
    EXPECT_CONTAINS(soundsTape.flatten(), static_cast<SoundId>(19020));
    EXPECT_CONTAINS(timeTape, wanderTape.back() - mm8::spellDuration(300 * 4)); // Master blinds for 5 minutes per skill point.
}

GAME_TEST(MM8RacialSpells, BlindedMonsterNeverCasts) {
    // A blinded monster only uses its first attack, so a spellcaster stops casting. MM8 has no spellbook page yet, so
    // the cast is the message the spellbook's second click sends.
    createHero(game, CLASS_MM8_DARK_ELF);
    teachAbility(SPELL_DARK_ELF_BLIND, SKILL_DARK_ELF_ABILITY, 10, MASTERY_MASTER);
    pParty->pCharacters[0].health = 10000; // Outlasts the monsters' spells.
    const int blinded = spawnAhead(game, MM8_MONSTER_PIRATE_MAGI, 600, 200, SPAWN_DUMMY);
    const int seeing = spawnAhead(game, MM8_MONSTER_PIRATE_MAGI, 600, -200, SPAWN_DUMMY);
    auto blindTape = mm8ActorBuffTape(actorTapes, blinded, ACTOR_BUFF_MM8_MELEE_ONLY);
    auto blindedCastsTape = actorTapes.custom(blinded, [](const Actor &a) {
        return a.mm8Buffs[ACTOR_BUFF_MM8_MELEE_ONLY].Active() && (a.aiState == AttackingRanged3 || a.aiState == AttackingRanged4);
    });
    auto seeingStateTape = actorTapes.aiState(seeing);
    test.startTaping();

    castFromSpellbook(game, SPELL_DARK_ELF_BLIND);
    game.pointMouseAtActor(blinded);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(100); // Both monsters pick their attacks.

    EXPECT_EQ(blindTape, tape(false, true));
    EXPECT_EQ(blindedCastsTape, tape(false));
    EXPECT_CONTAINS(seeingStateTape, AttackingRanged3);
}

GAME_TEST(MM8RacialSpells, BlindedMonsterWandersFromFarTarget) {
    // A blinded monster farther than 1024 from its target wanders instead of closing in.
    createHero(game, CLASS_MM8_DARK_ELF);
    teachAbility(SPELL_DARK_ELF_BLIND, SKILL_DARK_ELF_ABILITY, 10, MASTERY_MASTER);
    const int blinded = spawnAhead(game, MM8_MONSTER_LIZARDMAN_SOLDIER, 1600, 400, SPAWN_NO_RESISTANCES | SPAWN_LEVEL_1);
    const int seeing = spawnAhead(game, MM8_MONSTER_LIZARDMAN_SOLDIER, 1600, -400, SPAWN_NO_RESISTANCES | SPAWN_LEVEL_1);
    auto blindedTape = actorTapes.custom(blinded, [](const Actor &a) {
        return std::pair(a.mm8Buffs[ACTOR_BUFF_MM8_WANDER].Active(), a.aiState);
    });
    auto seeingStateTape = actorTapes.aiState(seeing);
    test.startTaping();

    castFromSpellbook(game, SPELL_DARK_ELF_BLIND);
    game.pointMouseAtActor(blinded);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(30); // The bolt flies, and both monsters pick what to do.

    std::vector<AIState> blindedStates;
    for (auto [wanders, state] : blindedTape)
        if (wanders)
            blindedStates.push_back(state);
    auto firstDecision = std::ranges::find_if(blindedStates, [](AIState state) { return state != Pursuing; }); // A pursuit in progress runs out.
    ASSERT_NE(firstDecision, blindedStates.end());
    // Native wandering can rest or turn in Standing before choosing a walking action.
    EXPECT_TRUE(std::all_of(firstDecision, blindedStates.end(), [](AIState state) {
        return state == Standing || state == Tethered;
    }));
    EXPECT_EQ(std::find(firstDecision, blindedStates.end(), Pursuing), blindedStates.end());
    EXPECT_CONTAINS(seeingStateTape, Pursuing);
}

GAME_TEST(MM8RacialSpells, GlamourRaisesMerchant) {
    // Glamour adds half of the Dark Elf's skill plus 5 to Merchant. MM8 has no spellbook page yet, so the cast is the
    // message the spellbook's second click sends.
    createHero(game, CLASS_MM8_DARK_ELF);
    ASSERT_TRUE(pParty->pCharacters[0].knowsSpell(SPELL_DARK_ELF_GLAMOUR));
    teachAbility(SPELL_DARK_ELF_GLAMOUR, SKILL_DARK_ELF_ABILITY, 7, MASTERY_EXPERT);
    auto glamourTape = mm8CharacterBuffTape(charTapes, CHARACTER_BUFF_MM8_GLAMOUR);
    auto expiryTape = charTapes.custom(0, [](const Character &c) { return c.mm8CharacterBuffs[CHARACTER_BUFF_MM8_GLAMOUR].expireTime; });
    auto timeTape = tapes.time();
    auto merchantTape = charTapes.skillLevel(0, SKILL_MERCHANT);
    auto mpTape = charTapes.mp(0);
    auto soundsTape = tapes.sounds();
    test.startTaping();

    game.tick();
    castFromSpellbook(game, SPELL_DARK_ELF_GLAMOUR);

    EXPECT_EQ(glamourTape, tape(false, true));
    EXPECT_EQ(merchantTape.delta(), 6); // (7 + 5) / 2.
    EXPECT_EQ(mpTape.delta(), -5);
    EXPECT_CONTAINS(soundsTape.flatten(), static_cast<SoundId>(19000));
    EXPECT_CONTAINS(timeTape, expiryTape.back() - mm8::spellDuration(300 * 7)); // Expert lasts 5 minutes per skill point.
}

GAME_TEST(MM8RacialSpells, TravelersBoonGivesThreePartyBuffs) {
    // Travelers' Boon is Feather Fall, Torch Light and Wizard Eye at Expert. MM8 has no spellbook page yet, so the cast
    // is the message the spellbook's second click sends.
    createHero(game, CLASS_MM8_DARK_ELF);
    teachAbility(SPELL_DARK_ELF_TRAVELERS_BOON, SKILL_DARK_ELF_ABILITY, 3, MASTERY_EXPERT);
    auto featherFallTape = tapes.custom([] { return pParty->pPartyBuffs[PARTY_BUFF_FEATHER_FALL].skillMastery; });
    auto torchLightTape = tapes.custom([] { return pParty->pPartyBuffs[PARTY_BUFF_TORCHLIGHT].power; });
    auto wizardEyeTape = tapes.custom([] { return pParty->pPartyBuffs[PARTY_BUFF_WIZARD_EYE].expireTime; });
    auto timeTape = tapes.time();
    auto mpTape = charTapes.mp(0);
    auto soundsTape = tapes.sounds();
    test.startTaping();

    game.tick();
    castFromSpellbook(game, SPELL_DARK_ELF_TRAVELERS_BOON);

    EXPECT_EQ(featherFallTape, tape(MASTERY_NONE, MASTERY_EXPERT));
    EXPECT_EQ(torchLightTape, tape(0, 3));
    EXPECT_EQ(mpTape.delta(), -10);
    EXPECT_CONTAINS(soundsTape.flatten(), static_cast<SoundId>(19010));
    EXPECT_CONTAINS(timeTape, wizardEyeTape.back() - mm8::spellDuration(1800 * 3)); // Expert lasts 30 minutes per skill point.
}

GAME_TEST(MM8RacialSpells, LevitateLiftsParty) {
    // Levitate is a buff on the Vampire, and the party levitates while anyone has it. MM8 has no spellbook page yet,
    // so the cast is the message the spellbook's second click sends.
    createHero(game, CLASS_MM8_VAMPIRE);
    teachAbility(SPELL_VAMPIRE_LEVITATE, SKILL_VAMPIRE_ABILITY, 2, MASTERY_EXPERT);
    auto levitatesTape = tapes.custom([] { return mm8::partyLevitates(); });
    auto expiryTape = charTapes.custom(0, [](const Character &c) { return c.mm8CharacterBuffs[CHARACTER_BUFF_MM8_LEVITATE].expireTime; });
    auto timeTape = tapes.time();
    auto mpTape = charTapes.mp(0);
    auto soundsTape = tapes.sounds();
    test.startTaping();

    game.tick();
    castFromSpellbook(game, SPELL_VAMPIRE_LEVITATE);

    EXPECT_EQ(levitatesTape, tape(false, true));
    EXPECT_EQ(mpTape.delta(), -10);
    EXPECT_CONTAINS(soundsTape.flatten(), static_cast<SoundId>(20010));
    EXPECT_CONTAINS(timeTape, expiryTape.back() - mm8::spellDuration(600 * 2)); // Expert lasts 10 minutes per skill point.
}

GAME_TEST(MM8RacialSpells, MistformStopsPhysicalDamageBothWays) {
    // A Vampire in Mistform takes no physical damage and deals none, while spells of other schools still land. MM8
    // has no spellbook page yet, so the cast is the message the spellbook's second click sends.
    createHero(game, CLASS_MM8_VAMPIRE);
    teachAbility(SPELL_VAMPIRE_MISTFORM, SKILL_VAMPIRE_ABILITY, 2, MASTERY_GRANDMASTER);
    castFromSpellbook(game, SPELL_VAMPIRE_MISTFORM);
    waitForRecovery(game);
    const int monster = spawnAhead(game, MM8_MONSTER_OGRE_WARRIOR, 150, 0, SPAWN_STATIONARY);
    auto mistformTape = mm8CharacterBuffTape(charTapes, CHARACTER_BUFF_MM8_MISTFORM);
    auto hpTape = charTapes.hp(0);
    auto monsterHpTape = actorTapes.hp(monster);
    auto monsterStateTape = actorTapes.aiState(monster);
    test.startTaping();

    game.tick(50); // The ogre swings at the Vampire.
    game.pointMouseAtActor(monster);
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick();
    waitForRecovery(game);
    castFromSpellbook(game, SPELL_VAMPIRE_LIFEDRAIN);
    game.pointMouseAtActor(monster);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(5); // The bolt flies to the monster.

    EXPECT_EQ(mistformTape, tape(true));
    EXPECT_CONTAINS(monsterStateTape, AttackingMelee);
    EXPECT_EQ(hpTape.size(), 1);
    EXPECT_EQ(monsterHpTape.size(), 2); // Only Lifedrain hurts it.
}




GAME_TEST(MM8WorldSource, LifedrainRetainsItsCasterAfterMiddleDismissal) {
    createHero(game, CLASS_MM8_VAMPIRE);
    // A bounded ownership fixture places the input-created Vampire's starting state in a nonadjacent roster
    // record. The spell launch and its delayed impact are ordinary gameplay, not an injected damage result.
    pParty->pCharacters.rosterAt(49) = pParty->pCharacters[0];
    constexpr std::array<size_t, 3> active = {0, 49, 7};
    pParty->pCharacters.setActiveRosterIds(active);
    for (size_t slot = 1; slot < active.size(); ++slot)
        GameUI_ReloadPlayerPortraits(slot, pParty->pCharacters[slot].uCurrentFace);
    game.pressGuiButton("Game_Character2");
    game.tick();
    ASSERT_EQ(pParty->activeCharacterIndex(), 1);
    ASSERT_TRUE(pParty->activeCharacter().knowsSpell(SPELL_VAMPIRE_LIFEDRAIN));
    pParty->pCharacters.rosterAt(49).health = 1;
    pParty->pCharacters.rosterAt(49).mana = 100;
    const int successorHealth = pParty->pCharacters.rosterAt(7).health;
    const int successorMana = pParty->pCharacters.rosterAt(7).mana;
    const int monster = spawnAhead(game, MM8_MONSTER_LIZARDMAN_SOLDIER, 2200, 0, SPAWN_DUMMY);
    const int monsterHealth = pActors[monster].hp;
    auto monsterHp = actorTapes.hp(monster);
    auto casterHp = tapes.custom([] { return pParty->pCharacters.rosterAt(49).health; });
    auto casterMp = tapes.custom([] { return pParty->pCharacters.rosterAt(49).mana; });
    auto successorHp = tapes.custom([] { return pParty->pCharacters.rosterAt(7).health; });
    auto successorMp = tapes.custom([] { return pParty->pCharacters.rosterAt(7).mana; });
    test.startTaping();
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_CastSpellFromBook, std::to_underlying(SPELL_VAMPIRE_LIFEDRAIN), 1);
    game.tick();
    game.pointMouseAtActor(monster);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    const auto projectile = std::ranges::find_if(pSpriteObjects, [](const SpriteObject &object) {
        return object.uObjectDescID && object.uSpellID == SPELL_VAMPIRE_LIFEDRAIN;
    });
    ASSERT_NE(projectile, pSpriteObjects.end());
    EXPECT_EQ(projectile->spell_caster_pid, Pid(OBJECT_Character, 49));
    ASSERT_EQ(pActors[monster].hp, monsterHealth); // Dismiss while the bolt is still travelling.

    EvtInstruction dismiss(EVENT_Subtract);
    dismiss.data.variable_descr.type = VAR_MM8_Players;
    dismiss.data.variable_descr.value = 1;
    EvtInterpreter interpreter;
    EXPECT_EQ(interpreter.executeInstruction(dismiss).type, EVT_FLOW_NEXT);
    ASSERT_FALSE(pParty->pCharacters.activeIndexForRoster(49));
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(1), 7);
    for (int frame = 0; frame < 60 && pActors[monster].hp == monsterHealth; ++frame)
        game.tick();
    test.stopTaping();

    const int damage = -monsterHp.delta();
    EXPECT_GE(damage, 4);
    EXPECT_LE(damage, 6);
    EXPECT_EQ(casterHp.back(), 1 + damage / 3);
    EXPECT_EQ(casterMp.back(), 95);
    EXPECT_EQ(successorHp.back(), successorHealth);
    EXPECT_EQ(successorMp.back(), successorMana);
    EXPECT_NO_THROW(pParty->pCharacters.rosterAt(49).playReaction(SPEECH_ATTACK_HIT));
}
