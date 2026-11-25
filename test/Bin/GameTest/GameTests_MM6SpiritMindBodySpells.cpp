#include <functional>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/MM6/MM6ElementalSpells.h"
#include "Engine/MM6/MM6PartyBuffs.h"
#include "Engine/MM6/MM6PlayerSpell.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Spells/SpellEnumFunctions.h"
#include "Engine/Tables/MapTable.h"

#include "Utility/Math/TrigLut.h"
#include "Utility/String/Format.h"

static void startNewGameThroughInput(EngineController &game) {
    // Each character takes its first three optional skills and up to three points in every attribute, then the party
    // enters the first map.
    constexpr PlatformKey characterKeys[] = {PlatformKey::KEY_DIGIT_1, PlatformKey::KEY_DIGIT_2, PlatformKey::KEY_DIGIT_3,
                                             PlatformKey::KEY_DIGIT_4};
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (PlatformKey key : characterKeys) {
        game.pressAndReleaseKey(key);
        game.tick();
        for (int skill = 0; skill < 3; skill++) {
            game.pressGuiButton(fmt::format("PartyCreation_Skill{}", skill));
            game.tick();
        }
        for (int attribute = 0; attribute < 7; attribute++) {
            for (int point = 0; point < 3; point++) {
                game.pressAndReleaseKey(PlatformKey::KEY_ADD);
                game.tick();
            }
            game.pressAndReleaseKey(PlatformKey::KEY_DOWN);
            game.tick();
        }
    }
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick();
}

static constexpr int KNIGHT = 0;
static constexpr int CLERIC = 1;
static constexpr int SORCERER = 2;
static constexpr int DRUID = 3;

static PlatformKey characterKey(int characterIndex) {
    return static_cast<PlatformKey>(std::to_underlying(PlatformKey::KEY_DIGIT_1) + characterIndex);
}

static void teachCleric(SpellId spell, CombinedSkillValue value) {
    Character &cleric = pParty->pCharacters[CLERIC];
    cleric.pActiveSkills[skillForSpell(spell)] = value;
    cleric.bHaveSpell[spell] = true;
    cleric.mana = 100;
}

static void castFromSpellbook(EngineController &game, SpellId spell) {
    game.pressAndReleaseKey(characterKey(CLERIC));
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_C);
    game.tick();
    game.pressGuiButton(fmt::format("SpellBook_School{}", std::to_underlying(magicSchoolForSpell(spell))));
    game.tick();
    game.pressGuiButton(fmt::format("SpellBook_Spell{}", spellIndexInMagicSchool(spell)));
    game.tick();
    game.pressGuiButton(fmt::format("SpellBook_Spell{}", spellIndexInMagicSchool(spell))); // A second click casts it.
    game.tick(2); // The book closes, the spell takes effect or opens the target picker on the next frame.
}

static void pickCharacter(EngineController &game, int characterIndex) {
    game.pressAndReleaseKey(characterKey(characterIndex));
    game.tick();
}

// A spell takes effect before its frame advances the game clock, so the tape counts a buff's time from the previous
// frame.
static TestTape<Duration> buffDurationTape(CommonTapeRecorder &tapes, std::function<const SpellBuff &()> buff) {
    return tapes.custom([buff = std::move(buff), frameStart = Time()]() mutable {
        const Duration result = buff().Active() ? buff().expireTime - frameStart : Duration();
        frameStart = pParty->GetPlayingTime();
        return result;
    });
}

static Vec3f aheadOfParty(float distance, float sideways) {
    const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    const Vec3f left(-ahead.y, ahead.x, 0);
    return pParty->pos + ahead * distance + left * sideways;
}

GAME_TEST(MM6SpiritMindBodySpells, LuckyDay) {
    // Lucky Day was turned down as not available. Below Master it raises the picked character's Luck, at Master the
    // party's, by 10 plus 2 per skill point at Normal and 3 from Expert on, for an hour per point.
    for (Mastery mastery : {MASTERY_NOVICE, MASTERY_EXPERT, MASTERY_MASTER}) {
        SCOPED_TRACE(fmt::format("mastery={}", std::to_underlying(mastery)));
        test.prepareForNextTest();
        startNewGameThroughInput(game);
        teachCleric(mm6::SPELL_LUCKY_DAY, CombinedSkillValue(4, mastery));
        auto luckTape = charTapes.stats(ATTRIBUTE_LUCK);
        auto timeLeftTape = buffDurationTape(tapes, [] () -> const SpellBuff & { return pParty->pCharacters[KNIGHT].pCharacterBuffs[CHARACTER_BUFF_LUCK]; });
        auto mpTape = charTapes.mp(CLERIC);
        test.startTaping();

        castFromSpellbook(game, mm6::SPELL_LUCKY_DAY);
        if (mastery != MASTERY_MASTER)
            pickCharacter(game, KNIGHT);

        const int bonus = mastery == MASTERY_NOVICE ? 18 : 22;
        const int others = mastery == MASTERY_MASTER ? bonus : 0;
        for (int i = 0; i < 4; i++)
            EXPECT_EQ(luckTape.back()[i] - luckTape.front()[i], i == KNIGHT ? bonus : others);
        EXPECT_EQ(timeLeftTape.max(), Duration::fromHours(4));
        EXPECT_EQ(mpTape.delta(), -4);
    }
}

GAME_TEST(MM6SpiritMindBodySpells, RemoveCurse) {
    // Remove Curse was turned down as not available. At Normal it lifts a curse less than 3 minutes per skill point
    // old.
    for (int minutesAgo : {2, 4}) {
        SCOPED_TRACE(fmt::format("minutesAgo={}", minutesAgo));
        test.prepareForNextTest();
        startNewGameThroughInput(game);
        teachCleric(mm6::SPELL_REMOVE_CURSE, CombinedSkillValue(1, MASTERY_NOVICE));
        pParty->pCharacters[KNIGHT].conditions.set(CONDITION_CURSED, pParty->GetPlayingTime() - Duration::fromMinutes(minutesAgo));
        auto conditionTape = charTapes.condition(KNIGHT);
        auto mpTape = charTapes.mp(CLERIC);
        test.startTaping();

        castFromSpellbook(game, mm6::SPELL_REMOVE_CURSE);
        pickCharacter(game, KNIGHT);

        EXPECT_EQ(mpTape.delta(), -5);
        EXPECT_EQ(conditionTape, minutesAgo == 2 ? tape(CONDITION_CURSED, CONDITION_GOOD) : tape(CONDITION_CURSED));
    }
}

GAME_TEST(MM6SpiritMindBodySpells, GuardianAngel) {
    // Guardian Angel was turned down as not available. At Expert a party killed under it keeps half its gold and
    // wakes with half its hit points.
    startNewGameThroughInput(game);
    game.teleportTo(pMapTable->GetMapInfo("oute3.odm"), Vec3f(-21456, -286, 193), 90); // Far from where the party wakes.
    teachCleric(mm6::SPELL_GUARDIAN_ANGEL, CombinedSkillValue(2, MASTERY_EXPERT));
    auto goldTape = tapes.gold();
    auto deathsTape = tapes.deaths();
    auto timeLeftTape = buffDurationTape(tapes, [] () -> const SpellBuff & { return pParty->pPartyBuffs[mm6::guardianAngelBuff]; });
    auto hpTape = charTapes.hps();
    auto maxHpTape = charTapes.custom([](const Character &character) { return character.GetMaxHealth(); });
    auto mpTape = charTapes.mp(CLERIC);
    test.startTaping();

    castFromSpellbook(game, mm6::SPELL_GUARDIAN_ANGEL);
    EXPECT_EQ(timeLeftTape.max(), Duration::fromHours(2));
    EXPECT_EQ(mpTape.delta(), -8);

    for (Vec3f offset : {Vec3f(0, 200, 0), Vec3f(0, -200, 0), Vec3f(200, 0, 0), Vec3f(-200, 0, 0)}) {
        Actor *killer = game.spawnMonster(pParty->pos + offset, static_cast<MonsterId>(108), SPAWN_STATIONARY);
        killer->monsterInfo.spell1UseChance = 0; // Blows only, its Finger of Death would kill from afar.
    }
    for (int frame = 0; frame < 500 && deathsTape.back() == 0; frame++)
        game.tick(); // The killers walk up and strike everyone down, and the losing movie plays.

    EXPECT_EQ(deathsTape, tape(0, 1));
    EXPECT_EQ(goldTape, tape(200, 100));
    for (int i = 0; i < 4; i++)
        EXPECT_EQ(hpTape.back()[i], maxHpTape.back()[i] / 2);
}

GAME_TEST(MM6SpiritMindBodySpells, GuardianAngelRunsOut) {
    // Guardian Angel shortens no recovery while it lasts and leaves nobody weak when it runs out, though it lives in
    // the party buff slot of MM7's Haste.
    startNewGameThroughInput(game);
    teachCleric(mm6::SPELL_GUARDIAN_ANGEL, CombinedSkillValue(1, MASTERY_NOVICE));
    auto angelTape = tapes.custom([] { return pParty->pPartyBuffs[mm6::guardianAngelBuff].Active(); });
    auto conditionTape = charTapes.conditions();
    auto recoveryTape = charTapes.custom(KNIGHT, [](const Character &character) { return character.GetAttackRecoveryTime(false); });
    test.startTaping();

    castFromSpellbook(game, mm6::SPELL_GUARDIAN_ANGEL);
    for (int frame = 0; frame < 2000 && angelTape.back(); frame++)
        game.tick(); // The hour runs out.

    EXPECT_EQ(angelTape, tape(false, true, false));
    EXPECT_EQ(conditionTape, tape({CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD}));
    EXPECT_EQ(recoveryTape.size(), 1);
}

GAME_TEST(MM6SpiritMindBodySpells, TurnUndead) {
    // Turn Undead was turned down as not available. It frightens the Ghosts, Liches and Skeletons in sight for 3
    // minutes per skill point, and no other monster, not the Genies that MM7 counts as undead either.
    startNewGameThroughInput(game);
    teachCleric(mm6::SPELL_TURN_UNDEAD, CombinedSkillValue(2, MASTERY_NOVICE));
    const int skeleton = game.spawnMonster(aheadOfParty(1000, 0), static_cast<MonsterId>(154), SPAWN_STATIONARY)->id;
    const int goblin = game.spawnMonster(aheadOfParty(1000, 200), static_cast<MonsterId>(76), SPAWN_STATIONARY)->id;
    const int genie = game.spawnMonster(aheadOfParty(1000, -200), static_cast<MonsterId>(70), SPAWN_STATIONARY)->id;
    auto afraidTape = actorTapes.haveBuffs({skeleton, goblin, genie}, ACTOR_BUFF_AFRAID);
    auto timeLeftTape = buffDurationTape(tapes, [skeleton] () -> const SpellBuff & { return pActors[skeleton].buffs[ACTOR_BUFF_AFRAID]; });
    auto mpTape = charTapes.mp(CLERIC);
    game.tick(); // The monsters show up on screen.
    test.startTaping();

    castFromSpellbook(game, mm6::SPELL_TURN_UNDEAD);

    EXPECT_EQ(afraidTape, tape({false, false, false}, {true, false, false}));
    EXPECT_EQ(timeLeftTape.max(), Duration::fromSeconds(363));
    EXPECT_EQ(mpTape.delta(), -15);
}

GAME_TEST(MM6SpiritMindBodySpells, RaiseDead) {
    // Raise Dead was turned down as not available. At Normal it raises a character dead less than 3 minutes per skill
    // point. The character is left weak even when the spell comes too late.
    for (int minutesAgo : {2, 4}) {
        SCOPED_TRACE(fmt::format("minutesAgo={}", minutesAgo));
        test.prepareForNextTest();
        startNewGameThroughInput(game);
        teachCleric(mm6::SPELL_RAISE_DEAD, CombinedSkillValue(1, MASTERY_NOVICE));
        pParty->pCharacters[KNIGHT].health = -5;
        pParty->pCharacters[KNIGHT].conditions.set(CONDITION_DEAD, pParty->GetPlayingTime() - Duration::fromMinutes(minutesAgo));
        auto conditionTape = charTapes.condition(KNIGHT);
        auto weakTape = charTapes.custom(KNIGHT, [](const Character &character) { return character.conditions.has(CONDITION_WEAK); });
        auto speechTape = tapes.speeches();
        auto mpTape = charTapes.mp(CLERIC);
        test.startTaping();

        castFromSpellbook(game, mm6::SPELL_RAISE_DEAD);
        pickCharacter(game, KNIGHT);

        EXPECT_EQ(mpTape.delta(), -20);
        EXPECT_EQ(conditionTape, minutesAgo == 2 ? tape(CONDITION_DEAD, CONDITION_UNCONSCIOUS) : tape(CONDITION_DEAD));
        EXPECT_EQ(weakTape, tape(false, true));
        EXPECT_CONTAINS(speechTape.flatten(), SPEECH_WEAK);
    }
}

GAME_TEST(MM6SpiritMindBodySpells, ResurrectionWindow) {
    // Resurrection was turned down as not available. At Expert it brings back a character eradicated less than an
    // hour per skill point ago, as the GrayFace patch has it. MM6.exe allows 3 hours, which fix_condition_spells turns
    // off.
    for (bool fix : {true, false}) {
        SCOPED_TRACE(fmt::format("fix={}", fix));
        test.prepareForNextTest();
        engine->config->gameplay.FixConditionSpells.setValue(fix);
        startNewGameThroughInput(game);
        teachCleric(mm6::SPELL_RESURRECTION, CombinedSkillValue(1, MASTERY_EXPERT));
        pParty->pCharacters[KNIGHT].health = -5;
        pParty->pCharacters[KNIGHT].conditions.set(CONDITION_ERADICATED, pParty->GetPlayingTime() - Duration::fromHours(2));
        auto conditionTape = charTapes.condition(KNIGHT);
        auto weakTape = charTapes.custom(KNIGHT, [](const Character &character) { return character.conditions.has(CONDITION_WEAK); });
        auto mpTape = charTapes.mp(CLERIC);
        test.startTaping();

        castFromSpellbook(game, mm6::SPELL_RESURRECTION);
        pickCharacter(game, KNIGHT);

        EXPECT_EQ(mpTape.delta(), -30);
        EXPECT_EQ(conditionTape, fix ? tape(CONDITION_ERADICATED) : tape(CONDITION_ERADICATED, CONDITION_UNCONSCIOUS));
        EXPECT_EQ(weakTape, tape(false, true));
    }
}

GAME_TEST(MM6SpiritMindBodySpells, SharedLife) {
    // Shared Life was turned down as not available. It pools the hit points of the characters who are awake, adds 1
    // per skill point at Normal, and deals the pool out evenly. A sleeping character keeps its own.
    startNewGameThroughInput(game);
    teachCleric(mm6::SPELL_SHARED_LIFE, CombinedSkillValue(2, MASTERY_NOVICE));
    pParty->pCharacters[KNIGHT].health = 1;
    pParty->pCharacters[CLERIC].health = 5;
    pParty->pCharacters[SORCERER].health = 3;
    pParty->pCharacters[DRUID].health = 7;
    pParty->pCharacters[DRUID].conditions.set(CONDITION_SLEEP, pParty->GetPlayingTime());
    auto hpTape = charTapes.hps();
    auto mpTape = charTapes.mp(CLERIC);
    test.startTaping();

    castFromSpellbook(game, mm6::SPELL_SHARED_LIFE);

    EXPECT_EQ(hpTape, tape({1, 5, 3, 7}, {3, 3, 3, 7})); // (1 + 5 + 3 + 2) / 3.
    EXPECT_EQ(mpTape.delta(), -25);
}
