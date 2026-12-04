#include <string>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Spells/SpellEnums.h"

#include "GUI/GUIEnums.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/GUIWindow.h"

#include "Utility/Math/TrigLut.h"

static constexpr SoundId MM8_SOUND_SPELL_FAIL = static_cast<SoundId>(142);
static constexpr MonsterId MM8_MONSTER_VAMPIRE_MINION = static_cast<MonsterId>(52); // Undead to MM8.
static constexpr MonsterId MM8_MONSTER_CYCLOPS = static_cast<MonsterId>(91); // In MM7's lich ids, not undead to MM8.

static void createHero(EngineController &game) {
    // Creates the MM8 hero as a Vampire, who has spell points, and enters the first map.
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (int face = 0; face < 12; face++) { // Up to the first Vampire face.
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_V, PlatformKey::KEY_L, PlatformKey::KEY_A, PlatformKey::KEY_D}) {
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
    game.tick(2);
    ASSERT_EQ(pParty->pCharacters.size(), 1);
    ASSERT_EQ(pParty->pCharacters[0].classType, CLASS_MM8_VAMPIRE);
}

static void giveSkill(int member, Skill skill, int level, Mastery mastery) {
    Character &character = pParty->pCharacters[member];
    character.setSkillValue(skill, CombinedSkillValue(level, mastery));
    character.mana = 200;
}

static Vec3f ahead(float distance) {
    return pParty->pos + Vec3f(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0) * distance;
}

static Vec3f aside(float forward, float side) {
    const int yaw = pParty->_viewYaw + TrigLUT.uIntegerHalfPi;
    return ahead(forward) + Vec3f(TrigLUT.cos(yaw), TrigLUT.sin(yaw), 0) * side;
}

static void castFromSpellbook(EngineController &game, SpellId spell) {
    // Declared learned-spell fixture for this message-level effect control.
    pParty->pCharacters[0].setSpellKnown(spell);
    game.tick(); // The tapes' first frame, before the cast.
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_CastSpellFromBook, std::to_underlying(spell), 0);
    game.tick();
}

static void castAtActor(EngineController &game, SpellId spell, int actor) {
    castFromSpellbook(game, spell);
    game.pointMouseAtActor(actor);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
}

static auto remaining(const SpellBuff &buff) {
    return buff.Active() ? buff.expireTime - pParty->GetPlayingTime() : Duration();
}

GAME_TEST(MM8SpellsC2, TurnUndeadFearsMM8Undead) {
    // Turn Undead feared monsters by MM7's undead list, so MM8's vampires stood and its cyclopes fled. MM8 has no
    // spellbook page yet, so the cast is the message the spellbook's second click sends.
    createHero(game);
    giveSkill(0, SKILL_SPIRIT, 4, MASTERY_EXPERT);
    const int vampire = game.spawnMonster(aside(800, -150), MM8_MONSTER_VAMPIRE_MINION, SPAWN_DUMMY | SPAWN_FRIENDLY)->id;
    const int cyclops = game.spawnMonster(aside(800, 150), MM8_MONSTER_CYCLOPS, SPAWN_DUMMY | SPAWN_FRIENDLY)->id;
    auto vampireFearTape = actorTapes.custom(vampire, [](const Actor &actor) { return actor.buffs[ACTOR_BUFF_AFRAID].expireTime; });
    auto timeTape = tapes.time();
    auto vampireAggressorTape = actorTapes.custom(vampire, [](const Actor &actor) { return static_cast<bool>(actor.attributes & ACTOR_AGGRESSOR); });
    auto cyclopsFearTape = actorTapes.hasBuff(cyclops, ACTOR_BUFF_AFRAID);
    auto mpTape = charTapes.mp(0);
    test.startTaping();

    castFromSpellbook(game, SPELL_SPIRIT_TURN_UNDEAD);

    EXPECT_EQ(vampireFearTape.back() - timeTape.front(), Duration::fromMinutes(3 + 4)); // Expert, 3 + 1 minute per skill level.
    EXPECT_EQ(vampireAggressorTape, tape(false, true));
    EXPECT_EQ(cyclopsFearTape, tape(false));
    EXPECT_LT(mpTape.delta(), 0);
}

GAME_TEST(MM8SpellsC2, MassFearMakesMonstersHostile) {
    // Mass Fear left the monsters it scared peaceful, MM8 makes them attack. MM8 has no spellbook page yet, so the cast
    // is the message the spellbook's second click sends.
    createHero(game);
    giveSkill(0, SKILL_MIND, 4, MASTERY_MASTER);
    const int cyclops = game.spawnMonster(ahead(800), MM8_MONSTER_CYCLOPS, SPAWN_DUMMY | SPAWN_FRIENDLY)->id;
    auto fearTape = actorTapes.hasBuff(cyclops, ACTOR_BUFF_AFRAID);
    auto aggressorTape = actorTapes.custom(cyclops, [](const Actor &actor) { return static_cast<bool>(actor.attributes & ACTOR_AGGRESSOR); });
    test.startTaping();

    castFromSpellbook(game, SPELL_MIND_MASS_FEAR);

    EXPECT_EQ(fearTape, tape(false, true));
    EXPECT_EQ(aggressorTape, tape(false, true));
}

GAME_TEST(MM8SpellsC2, SpiritLashHitsEveryoneNearby) {
    // Spirit Lash hit only the monster it was cast at, MM8 hits every monster near the caster. MM8 has no spellbook page
    // yet, so the cast is the message the spellbook's second click sends.
    createHero(game);
    giveSkill(0, SKILL_SPIRIT, 5, MASTERY_EXPERT);
    const int left = game.spawnMonster(aside(200, -80), MM8_MONSTER_CYCLOPS, SPAWN_DUMMY | SPAWN_FRIENDLY)->id;
    const int right = game.spawnMonster(aside(200, 80), MM8_MONSTER_CYCLOPS, SPAWN_DUMMY | SPAWN_FRIENDLY)->id;
    const int far = game.spawnMonster(ahead(600), MM8_MONSTER_CYCLOPS, SPAWN_DUMMY | SPAWN_FRIENDLY)->id;
    auto leftTape = actorTapes.hp(left);
    auto rightTape = actorTapes.hp(right);
    auto farTape = actorTapes.hp(far);
    auto mpTape = charTapes.mp(0);
    test.startTaping();

    castAtActor(game, SPELL_SPIRIT_SPIRIT_LASH, left);

    EXPECT_LT(leftTape.delta(), 0);
    EXPECT_LT(rightTape.delta(), 0);
    EXPECT_EQ(farTape.delta(), 0);
    EXPECT_EQ(mpTape.delta(), -15);
}

GAME_TEST(MM8SpellsC2, DestroyUndeadSparesLiving) {
    // Destroy Undead hit MM8's cyclopes, which are in MM7's lich ids. MM8 says "Spell failed" and takes the spell
    // points. MM8 has no spellbook page yet, so the cast is the message the spellbook's second click sends.
    createHero(game);
    giveSkill(0, SKILL_LIGHT, 4, MASTERY_EXPERT);
    const int cyclops = game.spawnMonster(ahead(600), MM8_MONSTER_CYCLOPS, SPAWN_DUMMY | SPAWN_FRIENDLY)->id;
    auto hpTape = actorTapes.hp(cyclops);
    auto mpTape = charTapes.mp(0);
    auto soundsTape = tapes.sounds();
    auto statusTape = tapes.statusBar();
    test.startTaping();

    castAtActor(game, SPELL_LIGHT_DESTROY_UNDEAD, cyclops);

    EXPECT_EQ(hpTape.delta(), 0);
    EXPECT_EQ(mpTape.delta(), -10);
    EXPECT_CONTAINS(soundsTape.flatten(), MM8_SOUND_SPELL_FAIL);
    EXPECT_CONTAINS(statusTape, std::string("Spell failed"));
}

GAME_TEST(MM8SpellsC2, EnslaveUndeadFailsSilently) {
    // Enslave on an MM8 vampire enslaved it, MM8 counts vampires as undead and fails with no text or sound and the full
    // recovery. MM8 has no spellbook page yet, so the cast is the message the spellbook's second click sends.
    createHero(game);
    giveSkill(0, SKILL_MIND, 4, MASTERY_MASTER);
    const int vampire = game.spawnMonster(ahead(600), MM8_MONSTER_VAMPIRE_MINION, SPAWN_DUMMY | SPAWN_FRIENDLY)->id;
    auto enslavedTape = actorTapes.hasBuff(vampire, ACTOR_BUFF_ENSLAVED);
    auto mpTape = charTapes.mp(0);
    auto recoveringTape = charTapes.isRecovering(0);
    auto portraitTape = charTapes.portrait(0);
    auto soundsTape = tapes.sounds();
    auto statusTape = tapes.statusBar();
    test.startTaping();

    castAtActor(game, SPELL_MIND_ENSLAVE, vampire);

    EXPECT_EQ(enslavedTape, tape(false));
    EXPECT_LT(mpTape.delta(), 0);
    EXPECT_EQ(recoveringTape, tape(false, true));
    EXPECT_MISSES(portraitTape, PORTRAIT_CAST_SPELL);
    EXPECT_MISSES(soundsTape.flatten(), MM8_SOUND_SPELL_FAIL);
    EXPECT_MISSES(statusTape, std::string("Spell failed"));
}

GAME_TEST(MM8SpellsC2, ControlUndeadOnLivingFailsSilently) {
    // Control Undead on a living monster said "Spell failed", MM8 fails with no text or sound and the full recovery. Its
    // cyclopes were undead by MM7's list and got enslaved. MM8 has no spellbook page yet, so the cast is the message the
    // spellbook's second click sends.
    createHero(game);
    giveSkill(0, SKILL_DARK, 4, MASTERY_EXPERT);
    const int cyclops = game.spawnMonster(ahead(600), MM8_MONSTER_CYCLOPS, SPAWN_DUMMY | SPAWN_FRIENDLY)->id;
    auto enslavedTape = actorTapes.hasBuff(cyclops, ACTOR_BUFF_ENSLAVED);
    auto mpTape = charTapes.mp(0);
    auto recoveringTape = charTapes.isRecovering(0);
    auto soundsTape = tapes.sounds();
    auto statusTape = tapes.statusBar();
    test.startTaping();

    castAtActor(game, SPELL_DARK_CONTROL_UNDEAD, cyclops);

    EXPECT_EQ(enslavedTape, tape(false));
    EXPECT_LT(mpTape.delta(), 0);
    EXPECT_EQ(recoveringTape, tape(false, true));
    EXPECT_MISSES(soundsTape.flatten(), MM8_SOUND_SPELL_FAIL);
    EXPECT_MISSES(statusTape, std::string("Spell failed"));
}

GAME_TEST(MM8SpellsC2, PrismaticLightOutdoorsSetsNoRecovery) {
    // Prismatic Light cast outdoors set half the recovery, MM8 refuses it with no recovery. MM8 has no spellbook page
    // yet, so the cast is the message the spellbook's second click sends.
    createHero(game);
    giveSkill(0, SKILL_LIGHT, 4, MASTERY_GRANDMASTER);
    auto mpTape = charTapes.mp(0);
    auto recoveringTape = charTapes.isRecovering(0);
    auto soundsTape = tapes.sounds();
    auto statusTape = tapes.statusBar();
    test.startTaping();

    castFromSpellbook(game, SPELL_LIGHT_PRISMATIC_LIGHT);

    EXPECT_EQ(mpTape.delta(), 0);
    EXPECT_EQ(recoveringTape, tape(false));
    EXPECT_CONTAINS(soundsTape.flatten(), MM8_SOUND_SPELL_FAIL);
    EXPECT_CONTAINS(statusTape, std::string("Can't cast Prismatic Light outdoors!"));
}

GAME_TEST(MM8SpellsC2, DivineInterventionLeavesCasterFull) {
    // Divine Intervention took its spell points after restoring them, MM8 takes them first and leaves the caster full.
    // MM8 has no spellbook page yet, so the cast is the message the spellbook's second click sends.
    createHero(game);
    giveSkill(0, SKILL_LIGHT, 10, MASTERY_GRANDMASTER);
    pParty->pCharacters[0].conditions.set(CONDITION_WEAK, pParty->GetPlayingTime());
    auto mpTape = charTapes.mp(0);
    auto weakTape = charTapes.custom(0, [](const Character &character) { return character.conditions.has(CONDITION_WEAK); });
    test.startTaping();

    castFromSpellbook(game, SPELL_LIGHT_DIVINE_INTERVENTION);

    EXPECT_EQ(mpTape.back(), pParty->pCharacters[0].GetMaxMana());
    EXPECT_EQ(weakTape, tape(true, false));
}

GAME_TEST(MM8SpellsC2, CureDiseaseExpertCuresDays) {
    // Expert Cure Disease cured a disease up to an hour per skill level old, MM8 cures one up to a day per level. MM8
    // has no spellbook page yet, so the cast is the message the spellbook's second click sends.
    createHero(game);
    giveSkill(0, SKILL_BODY, 3, MASTERY_EXPERT);
    pParty->pCharacters[0].conditions.set(CONDITION_DISEASE_WEAK, pParty->GetPlayingTime() - Duration::fromHours(4));
    auto diseaseTape = charTapes.custom(0, [](const Character &character) { return character.conditions.has(CONDITION_DISEASE_WEAK); });
    test.startTaping();

    castFromSpellbook(game, SPELL_BODY_CURE_DISEASE);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
    game.tick();

    EXPECT_EQ(diseaseTape, tape(true, false));
}

GAME_TEST(MM8SpellsC2, FatePowerHasNoBase) {
    // Fate added 20 to its power, MM8's is the skill level alone at Novice. MM8 has no spellbook page yet, so the cast
    // is the message the spellbook's second click sends.
    createHero(game);
    giveSkill(0, SKILL_SPIRIT, 5, MASTERY_NOVICE);
    auto fateTape = charTapes.custom(0, [](const Character &character) { return character.pCharacterBuffs[CHARACTER_BUFF_FATE].power; });
    test.startTaping();

    castFromSpellbook(game, SPELL_SPIRIT_FATE);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
    game.tick();

    EXPECT_EQ(fateTape, tape(0, 5));
}

GAME_TEST(MM8SpellsC2, RegenerationPowerByMastery) {
    // Grandmaster Regeneration had power 10, MM8's is 4. MM8 has no spellbook page yet, so the cast is the message the
    // spellbook's second click sends.
    createHero(game);
    giveSkill(0, SKILL_BODY, 5, MASTERY_GRANDMASTER);
    auto regenerationTape = charTapes.custom(0, [](const Character &character) { return character.pCharacterBuffs[CHARACTER_BUFF_REGENERATION].power; });
    test.startTaping();

    castFromSpellbook(game, SPELL_BODY_REGENERATION);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
    game.tick();

    EXPECT_EQ(regenerationTape, tape(0, 4));
}

GAME_TEST(MM8SpellsC2, HourOfPowerBuffsStartFromAMinute) {
    // Hour of Power's Bless, Heroism, Shield and Stoneskin lasted an hour more than in MM8, which starts them from a
    // minute. MM8 has no spellbook page yet, so the cast is the message the spellbook's second click sends.
    createHero(game);
    giveSkill(0, SKILL_LIGHT, 5, MASTERY_MASTER);
    auto blessTape = charTapes.custom(0, [](const Character &character) { return character.pCharacterBuffs[CHARACTER_BUFF_BLESS].expireTime; });
    auto heroismTape = tapes.custom([] { return pParty->pPartyBuffs[PARTY_BUFF_HEROISM].expireTime; });
    auto hasteTape = tapes.custom([] { return pParty->pPartyBuffs[PARTY_BUFF_HASTE].expireTime; });
    auto timeTape = tapes.time();
    test.startTaping();

    castFromSpellbook(game, SPELL_LIGHT_HOUR_OF_POWER);

    EXPECT_EQ(blessTape.back() - timeTape.front(), Duration::fromMinutes(1 + 60 * 5)); // Master, 1 minute + 1 hour per skill level.
    EXPECT_EQ(heroismTape.back() - timeTape.front(), Duration::fromMinutes(1 + 60 * 5));
    EXPECT_EQ(hasteTape.back() - timeTape.front(), Duration::fromHours(1) + Duration::fromMinutes(12 * 5));
}

GAME_TEST(MM8SpellsC2, BerserkGrandmasterLastsHoursPerLevel) {
    // Grandmaster Berserk lasted one hour, MM8's lasts an hour per skill level. MM8 has no spellbook page yet, so the
    // cast is the message the spellbook's second click sends.
    createHero(game);
    giveSkill(0, SKILL_MIND, 3, MASTERY_GRANDMASTER);
    const int cyclops = game.spawnMonster(ahead(600), MM8_MONSTER_CYCLOPS, SPAWN_DUMMY | SPAWN_FRIENDLY)->id;
    auto berserkTape = actorTapes.custom(cyclops, [](const Actor &actor) { return remaining(actor.buffs[ACTOR_BUFF_BERSERK]); });
    test.startTaping();

    castAtActor(game, SPELL_MIND_BERSERK, cyclops);

    EXPECT_EQ(berserkTape.max(), Duration::fromHours(3));
}

GAME_TEST(MM8SpellsC2, TelepathyNamesFirstItem) {
    // Telepathy named the last of a monster's items, MM8 names the first. MM8 has no spellbook page yet, so the cast is
    // the message the spellbook's second click sends.
    createHero(game);
    giveSkill(0, SKILL_MIND, 1, MASTERY_NOVICE);
    Actor *cyclops = game.spawnMonster(ahead(600), MM8_MONSTER_CYCLOPS, SPAWN_DUMMY | SPAWN_FRIENDLY);
    cyclops->attributes |= ACTOR_HAS_ITEM;
    cyclops->items[0].itemId = static_cast<ItemId>(1);
    cyclops->items[2].itemId = static_cast<ItemId>(85);
    cyclops->items[0].SetIdentified();
    cyclops->items[2].SetIdentified();
    auto statusTape = tapes.statusBar();
    test.startTaping();

    castAtActor(game, SPELL_MIND_TELEPATHY, cyclops->id);

    ASSERT_NE(cyclops->items[0].GetDisplayName(), cyclops->items[2].GetDisplayName());
    EXPECT_CONTAINS(statusTape, fmt::format("({})", cyclops->items[0].GetDisplayName()));
}
