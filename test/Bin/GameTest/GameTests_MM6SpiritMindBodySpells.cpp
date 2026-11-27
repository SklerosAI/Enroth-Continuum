#include <algorithm>
#include <functional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Localization.h"
#include "Engine/MM6/MM6ElementalSpells.h"
#include "Engine/MM6/MM6PartyBuffs.h"
#include "Engine/MM6/MM6PlayerSpell.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Spells/SpellEnumFunctions.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/ItemTable.h"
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

static void castFromActiveCharactersSpellbook(EngineController &game, SpellId spell) {
    game.pressAndReleaseKey(PlatformKey::KEY_C);
    game.tick();
    game.pressGuiButton(fmt::format("SpellBook_School{}", std::to_underlying(magicSchoolForSpell(spell))));
    game.tick();
    game.pressGuiButton(fmt::format("SpellBook_Spell{}", spellIndexInMagicSchool(spell)));
    game.tick();
    game.pressGuiButton(fmt::format("SpellBook_Spell{}", spellIndexInMagicSchool(spell))); // A second click casts it.
    game.tick(2); // The book closes, the spell takes effect or opens the target picker on the next frame.
}

static void castFromSpellbook(EngineController &game, SpellId spell) {
    game.pressAndReleaseKey(characterKey(CLERIC));
    game.tick();
    castFromActiveCharactersSpellbook(game, spell);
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

GAME_TEST(MM6SpiritMindBodySpells, RaiseDeadAtMinusMaxHitPoints) {
    // Raise Dead leaves hit points as they are, as MM6 does. A character raised at minus his maximum hit points dies
    // again at once, one hit point above that he stays unconscious. Fixture: the blow that killed him.
    for (int aboveMinusMax : {0, 1}) {
        SCOPED_TRACE(fmt::format("aboveMinusMax={}", aboveMinusMax));
        test.prepareForNextTest();
        startNewGameThroughInput(game);
        teachCleric(mm6::SPELL_RAISE_DEAD, CombinedSkillValue(1, MASTERY_NOVICE));
        Character &knight = pParty->pCharacters[KNIGHT];
        const int health = -knight.GetMaxHealth() + aboveMinusMax;
        knight.health = health;
        knight.conditions.set(CONDITION_DEAD, pParty->GetPlayingTime() - Duration::fromMinutes(1));
        auto conditionTape = charTapes.condition(KNIGHT);
        auto deathTape = charTapes.custom(KNIGHT, [](const Character &character) { return character.conditions.get(CONDITION_DEAD); });
        auto weakTape = charTapes.custom(KNIGHT, [](const Character &character) { return character.conditions.has(CONDITION_WEAK); });
        auto hpTape = charTapes.hp(KNIGHT);
        test.startTaping();

        castFromSpellbook(game, mm6::SPELL_RAISE_DEAD);
        pickCharacter(game, KNIGHT);

        EXPECT_EQ(conditionTape, aboveMinusMax ? tape(CONDITION_DEAD, CONDITION_UNCONSCIOUS) : tape(CONDITION_DEAD));
        ASSERT_EQ(deathTape.size(), 2);
        if (aboveMinusMax)
            EXPECT_EQ(deathTape.back(), Time());
        else
            EXPECT_GT(deathTape.back(), deathTape.front()); // He died again.
        EXPECT_EQ(weakTape, tape(false, true));
        EXPECT_EQ(hpTape, tape(health));
    }
}

GAME_TEST(MM6SpiritMindBodySpells, ResurrectionAtMinusMaxHitPoints) {
    // Resurrection leaves hit points as they are, as MM6 does. A character eradicated at minus his maximum hit points
    // is dead too, which Resurrection doesn't cure, one hit point above that he comes back unconscious.
    for (int aboveMinusMax : {0, 1}) {
        SCOPED_TRACE(fmt::format("aboveMinusMax={}", aboveMinusMax));
        test.prepareForNextTest();
        startNewGameThroughInput(game);
        teachCleric(mm6::SPELL_RESURRECTION, CombinedSkillValue(1, MASTERY_EXPERT));
        Character &knight = pParty->pCharacters[KNIGHT];
        const int health = -knight.GetMaxHealth() + aboveMinusMax;
        knight.health = health;
        knight.conditions.set(CONDITION_ERADICATED, pParty->GetPlayingTime() - Duration::fromMinutes(1));
        game.tick(); // MM6 sets a character at minus his maximum hit points dead.
        auto conditionTape = charTapes.condition(KNIGHT);
        auto deadTape = charTapes.custom(KNIGHT, [](const Character &character) { return character.conditions.has(CONDITION_DEAD); });
        auto weakTape = charTapes.custom(KNIGHT, [](const Character &character) { return character.conditions.has(CONDITION_WEAK); });
        auto hpTape = charTapes.hp(KNIGHT);
        test.startTaping();

        castFromSpellbook(game, mm6::SPELL_RESURRECTION);
        pickCharacter(game, KNIGHT);

        EXPECT_EQ(conditionTape, tape(CONDITION_ERADICATED, aboveMinusMax ? CONDITION_UNCONSCIOUS : CONDITION_DEAD));
        EXPECT_EQ(deadTape, tape(aboveMinusMax == 0));
        EXPECT_EQ(weakTape, tape(false, true));
        EXPECT_EQ(hpTape, tape(health));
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

GAME_TEST(MM6SpiritMindBodySpells, MeditationAndPrecision) {
    // Meditation and Precision were turned down as not available. Below Master they raise the picked character's
    // Intellect and Personality, or Accuracy, at Master the party's, by 10 plus 2 per skill point at Normal and 3 from
    // Expert on.
    struct StatSpell {
        SpellId spell;
        std::vector<Attribute> stats;
        int cost;
    };
    const std::vector<StatSpell> spells = {
        {mm6::SPELL_MEDITATION, {ATTRIBUTE_INTELLIGENCE, ATTRIBUTE_PERSONALITY}, 1},
        {mm6::SPELL_PRECISION, {ATTRIBUTE_ACCURACY}, 4},
    };
    for (const StatSpell &statSpell : spells) {
        for (Mastery mastery : {MASTERY_NOVICE, MASTERY_EXPERT, MASTERY_MASTER}) {
            SCOPED_TRACE(fmt::format("spell={} mastery={}", std::to_underlying(statSpell.spell), std::to_underlying(mastery)));
            test.prepareForNextTest();
            startNewGameThroughInput(game);
            teachCleric(statSpell.spell, CombinedSkillValue(4, mastery));
            std::vector<TestMultiTape<int>> statTapes;
            for (Attribute stat : statSpell.stats)
                statTapes.push_back(charTapes.stats(stat));
            auto mpTape = charTapes.mp(CLERIC);
            test.startTaping();

            castFromSpellbook(game, statSpell.spell);
            if (mastery != MASTERY_MASTER)
                pickCharacter(game, KNIGHT);

            const int bonus = mastery == MASTERY_NOVICE ? 18 : 22;
            const int others = mastery == MASTERY_MASTER ? bonus : 0;
            for (const TestMultiTape<int> &statTape : statTapes)
                for (int i = 0; i < 4; i++)
                    EXPECT_EQ(statTape.back()[i] - statTape.front()[i], i == KNIGHT ? bonus : others);
            EXPECT_EQ(mpTape.delta(), -statSpell.cost);
        }
    }
}

GAME_TEST(MM6SpiritMindBodySpells, RemoveFearAndCureParalysisWindows) {
    // Remove Fear and Cure Paralysis were turned down as not available. At Expert they cure a condition less than an
    // hour per skill point old, as the GrayFace patch has it. MM6.exe allows 3 hours, which fix_condition_spells turns
    // off.
    for (auto [spell, condition] : {std::pair(mm6::SPELL_REMOVE_FEAR, CONDITION_FEAR), std::pair(mm6::SPELL_CURE_PARALYSIS, CONDITION_PARALYZED)}) {
        for (bool fix : {true, false}) {
            SCOPED_TRACE(fmt::format("spell={} fix={}", std::to_underlying(spell), fix));
            test.prepareForNextTest();
            engine->config->gameplay.FixConditionSpells.setValue(fix);
            startNewGameThroughInput(game);
            teachCleric(spell, CombinedSkillValue(1, MASTERY_EXPERT));
            pParty->pCharacters[KNIGHT].conditions.set(condition, pParty->GetPlayingTime() - Duration::fromHours(2));
            auto conditionTape = charTapes.condition(KNIGHT);
            auto mpTape = charTapes.mp(CLERIC);
            test.startTaping();

            castFromSpellbook(game, spell);
            pickCharacter(game, KNIGHT);

            EXPECT_EQ(mpTape.size(), 2);
            EXPECT_EQ(conditionTape, fix ? tape(condition) : tape(condition, CONDITION_GOOD));
        }
    }
}

GAME_TEST(MM6SpiritMindBodySpells, CureInsanity) {
    // Cure Insanity was turned down as not available. At Normal it cures an insanity less than 3 minutes per skill
    // point old, and leaves the character weak even when it comes too late.
    for (int minutesAgo : {2, 4}) {
        SCOPED_TRACE(fmt::format("minutesAgo={}", minutesAgo));
        test.prepareForNextTest();
        startNewGameThroughInput(game);
        teachCleric(mm6::SPELL_CURE_INSANITY, CombinedSkillValue(1, MASTERY_NOVICE));
        pParty->pCharacters[KNIGHT].conditions.set(CONDITION_INSANE, pParty->GetPlayingTime() - Duration::fromMinutes(minutesAgo));
        auto insaneTape = charTapes.custom(KNIGHT, [](const Character &character) { return character.conditions.has(CONDITION_INSANE); });
        auto weakTape = charTapes.custom(KNIGHT, [](const Character &character) { return character.conditions.has(CONDITION_WEAK); });
        auto conditionTape = charTapes.condition(KNIGHT);
        auto mpTape = charTapes.mp(CLERIC);
        test.startTaping();

        castFromSpellbook(game, mm6::SPELL_CURE_INSANITY);
        pickCharacter(game, KNIGHT);

        EXPECT_EQ(mpTape.delta(), -20);
        EXPECT_EQ(insaneTape, minutesAgo == 2 ? tape(true, false) : tape(true));
        EXPECT_EQ(weakTape, tape(false, true));
        EXPECT_EQ(conditionTape, tape(CONDITION_INSANE, CONDITION_WEAK)); // The portrait shows weakness over insanity.
    }
}

GAME_TEST(MM6SpiritMindBodySpells, MindBlastAndPsychicShock) {
    // Mind Blast and Psychic Shock were turned down as not available. Each flies at the monster and hits for 5 plus
    // 1d2 per skill point, or 12 plus 1d12.
    struct Bolt {
        SpellId spell;
        int objectId;
        int minDamage;
        int maxDamage;
    };
    const std::vector<Bolt> bolts = {
        {mm6::SPELL_MIND_BLAST, 6020, 15, 25},
        {mm6::SPELL_PSYCHIC_SHOCK, 6090, 22, 132},
    };
    for (const Bolt &bolt : bolts) {
        SCOPED_TRACE(fmt::format("spell={}", std::to_underlying(bolt.spell)));
        test.prepareForNextTest();
        startNewGameThroughInput(game);
        teachCleric(bolt.spell, CombinedSkillValue(10, MASTERY_NOVICE));
        const int monster = game.spawnMonster(aheadOfParty(1000, 0), static_cast<MonsterId>(28), SPAWN_DUMMY)->id;
        auto hpTape = actorTapes.hp(monster);
        auto spritesTape = tapes.sprites();
        auto mpTape = charTapes.mp(CLERIC);
        test.startTaping();

        castFromSpellbook(game, bolt.spell);
        for (int frame = 0; frame < 20 && hpTape.size() == 1; frame++)
            game.tick(); // The spell flies to the monster.

        EXPECT_LT(mpTape.back(), mpTape.front());
        EXPECT_CONTAINS(spritesTape.flatten(), static_cast<SpriteId>(bolt.objectId));
        ASSERT_EQ(hpTape.size(), 2);
        EXPECT_GE(hpTape.front() - hpTape.back(), bolt.minDamage);
        EXPECT_LE(hpTape.front() - hpTape.back(), bolt.maxDamage);
    }
}

GAME_TEST(MM6SpiritMindBodySpells, Charm) {
    // Charm was turned down as not available. A monster that fails its magic save turns friendly for 3, 6 or 12
    // minutes per skill point by mastery.
    startNewGameThroughInput(game);
    teachCleric(mm6::SPELL_CHARM, CombinedSkillValue(2, MASTERY_MASTER));
    const int monster = game.spawnMonster(aheadOfParty(1000, 0), static_cast<MonsterId>(76), SPAWN_DUMMY)->id;
    auto hostilityTape = actorTapes.custom(monster, [](const Actor &actor) { return actor.monsterInfo.hostilityType; });
    auto charmLeftTape = buffDurationTape(tapes, [monster] () -> const SpellBuff & { return pActors[monster].buffs[ACTOR_BUFF_CHARM]; });
    auto hpTape = actorTapes.hp(monster);
    auto mpTape = charTapes.mp(CLERIC);
    test.startTaping();

    castFromSpellbook(game, mm6::SPELL_CHARM);
    for (int frame = 0; frame < 20 && charmLeftTape.max() == Duration(); frame++)
        game.tick(); // The spell flies to the monster.
    game.tick(); // The monster's AI sees the charm.

    EXPECT_NE(hostilityTape.front(), HOSTILITY_FRIENDLY);
    EXPECT_EQ(hostilityTape.back(), HOSTILITY_FRIENDLY);
    EXPECT_GE(charmLeftTape.max(), Duration::fromMinutes(24)); // The object lands partway through its frame.
    EXPECT_LT(charmLeftTape.max(), Duration::fromMinutes(25));
    EXPECT_EQ(hpTape.size(), 1);
    EXPECT_EQ(mpTape.delta(), -8);
}

GAME_TEST(MM6SpiritMindBodySpells, MassFear) {
    // Mass Fear was turned down as not available. Every monster in sight that fails its magic save is afraid for 3
    // minutes per skill point, but the undead never are.
    startNewGameThroughInput(game);
    teachCleric(mm6::SPELL_MASS_FEAR, CombinedSkillValue(2, MASTERY_NOVICE));
    const int goblin = game.spawnMonster(aheadOfParty(1000, 200), static_cast<MonsterId>(76), SPAWN_DUMMY)->id;
    const int skeleton = game.spawnMonster(aheadOfParty(1000, -200), static_cast<MonsterId>(154), SPAWN_DUMMY)->id;
    auto afraidTape = actorTapes.haveBuffs({goblin, skeleton}, ACTOR_BUFF_AFRAID);
    auto timeLeftTape = buffDurationTape(tapes, [goblin] () -> const SpellBuff & { return pActors[goblin].buffs[ACTOR_BUFF_AFRAID]; });
    auto mpTape = charTapes.mp(CLERIC);
    game.tick(); // The monsters show up on screen.
    test.startTaping();

    castFromSpellbook(game, mm6::SPELL_MASS_FEAR);

    EXPECT_EQ(afraidTape, tape({false, false}, {true, false}));
    EXPECT_EQ(timeLeftTape.max(), Duration::fromMinutes(6));
    EXPECT_EQ(mpTape.delta(), -10);
}

GAME_TEST(MM6SpiritMindBodySpells, Feeblemind) {
    // Feeblemind was turned down as not available. A Goblin Shaman that fails its magic save casts no Fire Bolt for 5
    // minutes per skill point. Without it the Shaman casts.
    for (bool feeblemind : {true, false}) {
        SCOPED_TRACE(fmt::format("feeblemind={}", feeblemind));
        test.prepareForNextTest();
        startNewGameThroughInput(game);
        teachCleric(mm6::SPELL_FEEBLEMIND, CombinedSkillValue(2, MASTERY_NOVICE));
        Actor *shaman = game.spawnMonster(aheadOfParty(1500, 0), static_cast<MonsterId>(77), SPAWN_DUMMY);
        shaman->monsterInfo.spell1UseChance = 100;
        shaman->monsterInfo.attack1MissileType = MONSTER_PROJECTILE_NONE;
        const int monster = shaman->id;
        auto feeblemindTape = actorTapes.hasBuff(monster, mm6::kFeeblemindBuff);
        auto spritesTape = tapes.sprites();
        auto mpTape = charTapes.mp(CLERIC);
        test.startTaping();

        if (feeblemind) {
            castFromSpellbook(game, mm6::SPELL_FEEBLEMIND);
            for (int frame = 0; frame < 20 && !feeblemindTape.back(); frame++)
                game.tick(); // The spell flies to the monster.
        }
        game.tick(100); // The Shaman sees the party and tries its spell.

        EXPECT_EQ(feeblemindTape, feeblemind ? tape(false, true) : tape(false));
        if (feeblemind) {
            EXPECT_EQ(mpTape.delta(), -15);
            EXPECT_MISSES(spritesTape.flatten(), static_cast<SpriteId>(1030));
        } else {
            EXPECT_CONTAINS(spritesTape.flatten(), static_cast<SpriteId>(1030));
        }
    }
}

static int feeblemindMonster(EngineController &game, Vec3f position, SpawnFlags flags) {
    // Spawns a monster at armor class 100, and the cleric quick-casts Feeblemind at it.
    Actor *monster = game.spawnMonster(position, static_cast<MonsterId>(76), flags);
    monster->monsterInfo.ac = 100;
    monster->hp = 10000;
    const int id = monster->id;
    teachCleric(mm6::SPELL_FEEBLEMIND, CombinedSkillValue(30, MASTERY_NOVICE)); // Two and a half hours.
    pickCharacter(game, CLERIC);
    game.pressAndReleaseKey(PlatformKey::KEY_C);
    game.tick();
    game.pressGuiButton(fmt::format("SpellBook_School{}", std::to_underlying(magicSchoolForSpell(mm6::SPELL_FEEBLEMIND))));
    game.tick();
    game.pressGuiButton(fmt::format("SpellBook_Spell{}", spellIndexInMagicSchool(mm6::SPELL_FEEBLEMIND)));
    game.tick();
    game.pressGuiButton("SpellBook_SetQuickSpell");
    game.tick();
    game.pointMouseAtActor(id);
    game.pressAndReleaseKey(PlatformKey::KEY_S);
    for (int frame = 0; frame < 20 && !pActors[id].buffs[mm6::kFeeblemindBuff].Active(); frame++)
        game.tick(); // The spell flies to the monster.
    return id;
}

GAME_TEST(MM6SpiritMindBodySpells, FeeblemindKeepsArmorAgainstTheParty) {
    // MM6 has no armor halving, and Feeblemind sits in the buff slot where MM7 keeps it. A feebleminded monster at armor
    // class 100 dodges a skill 14 Spirit Arrow now and then, at half that armor no arrow would miss. Fixture: spell
    // points for the arrows.
    startNewGameThroughInput(game);
    const int monster = feeblemindMonster(game, aheadOfParty(500, 0), SPAWN_DUMMY);
    ASSERT_TRUE(pActors[monster].buffs[mm6::kFeeblemindBuff].Active());
    teachCleric(mm6::SPELL_SPIRIT_ARROW, CombinedSkillValue(14, MASTERY_NOVICE));
    pParty->pCharacters[CLERIC].mana = 1000;
    auto hpTape = actorTapes.hp(monster);
    auto arrowsTape = tapes.custom([] {
        return std::ranges::count_if(pSpriteObjects, [](const SpriteObject &sprite) {
            return sprite.uObjectDescID != 0 && sprite.spriteId == SpellSpriteMapping[mm6::SPELL_SPIRIT_ARROW];
        });
    });
    test.startTaping();

    constexpr int arrows = 20;
    for (int arrow = 0; arrow < arrows; arrow++) {
        for (int frame = 0; frame < 100 && pParty->pCharacters[CLERIC].timeToRecovery; frame++)
            game.tick(); // The cleric recovers.
        castFromSpellbook(game, mm6::SPELL_SPIRIT_ARROW);
        for (int frame = 0; frame < 20 && arrowsTape.back() > 0; frame++)
            game.tick(); // The arrow flies to the monster.
    }

    EXPECT_EQ(arrowsTape.count(0), arrows + 1);
    const int hits = hpTape.size() - 1;
    EXPECT_GT(hits, 0);
    EXPECT_LT(hits, arrows);
}

GAME_TEST(MM6SpiritMindBodySpells, FeeblemindKeepsArmorAgainstMonsters) {
    // MM6 has no armor halving, and Feeblemind sits in the buff slot where MM7 keeps it. A blessed Fire Archer misses a
    // feebleminded monster at armor class 100 now and then, at half that armor it would never miss. MM6 monsters hit
    // each other only with stray explosions, so the test rolls the monster-on-monster to-hit check directly. Fixture:
    // the archer's blessing.
    startNewGameThroughInput(game);
    const int monster = feeblemindMonster(game, aheadOfParty(600, 0), SPAWN_DUMMY);
    ASSERT_TRUE(pActors[monster].buffs[mm6::kFeeblemindBuff].Active());
    Actor *archer = game.spawnMonster(aheadOfParty(1500, 0), static_cast<MonsterId>(3), SPAWN_DUMMY); // A Fire Archer.
    archer->buffs[ACTOR_BUFF_BLESS].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_NOVICE, 60, 0, -1);

    int hits = 0;
    constexpr int rolls = 50;
    for (int roll = 0; roll < rolls; roll++)
        hits += archer->_4273BB_DoesHitOtherActor(&pActors[monster], 0, 0);

    EXPECT_GT(hits, 0);
    EXPECT_LT(hits, rolls);
}

GAME_TEST(MM6SpiritMindBodySpells, SpeedAndPower) {
    // Speed and Power were turned down as not available. Below Master they raise the picked character's Speed, or Might
    // and Endurance, at Master the party's, by 10 plus 2 per skill point at Normal and 3 from Expert on.
    struct StatSpell {
        SpellId spell;
        std::vector<Attribute> stats;
        int cost;
    };
    const std::vector<StatSpell> spells = {
        {mm6::SPELL_SPEED, {ATTRIBUTE_SPEED}, 10},
        {mm6::SPELL_POWER, {ATTRIBUTE_MIGHT, ATTRIBUTE_ENDURANCE}, 20},
    };
    for (const StatSpell &statSpell : spells) {
        for (Mastery mastery : {MASTERY_NOVICE, MASTERY_EXPERT, MASTERY_MASTER}) {
            SCOPED_TRACE(fmt::format("spell={} mastery={}", std::to_underlying(statSpell.spell), std::to_underlying(mastery)));
            test.prepareForNextTest();
            startNewGameThroughInput(game);
            teachCleric(statSpell.spell, CombinedSkillValue(4, mastery));
            std::vector<TestMultiTape<int>> statTapes;
            for (Attribute stat : statSpell.stats)
                statTapes.push_back(charTapes.stats(stat));
            auto mpTape = charTapes.mp(CLERIC);
            test.startTaping();

            castFromSpellbook(game, statSpell.spell);
            if (mastery != MASTERY_MASTER)
                pickCharacter(game, KNIGHT);

            const int bonus = mastery == MASTERY_NOVICE ? 18 : 22;
            const int others = mastery == MASTERY_MASTER ? bonus : 0;
            for (const TestMultiTape<int> &statTape : statTapes)
                for (int i = 0; i < 4; i++)
                    EXPECT_EQ(statTape.back()[i] - statTape.front()[i], i == KNIGHT ? bonus : others);
            EXPECT_EQ(mpTape.delta(), -statSpell.cost);
        }
    }
}

GAME_TEST(MM6SpiritMindBodySpells, CurePoisonAndDisease) {
    // Cure Poison and Cure Disease were turned down as not available. At Normal each tries all three stages of its
    // condition, and cures those less than 3 minutes per skill point old.
    for (auto [spell, mild, severe, cost] : {std::tuple(mm6::SPELL_CURE_POISON, CONDITION_POISON_WEAK, CONDITION_POISON_SEVERE, 8),
                                             std::tuple(mm6::SPELL_CURE_DISEASE, CONDITION_DISEASE_WEAK, CONDITION_DISEASE_SEVERE, 15)}) {
        SCOPED_TRACE(fmt::format("spell={}", std::to_underlying(spell)));
        test.prepareForNextTest();
        startNewGameThroughInput(game);
        teachCleric(spell, CombinedSkillValue(1, MASTERY_NOVICE));
        pParty->pCharacters[KNIGHT].conditions.set(mild, pParty->GetPlayingTime() - Duration::fromMinutes(4));
        pParty->pCharacters[KNIGHT].conditions.set(severe, pParty->GetPlayingTime() - Duration::fromMinutes(2));
        auto mildTape = charTapes.custom(KNIGHT, [mild](const Character &character) { return character.conditions.has(mild); });
        auto severeTape = charTapes.custom(KNIGHT, [severe](const Character &character) { return character.conditions.has(severe); });
        auto conditionTape = charTapes.condition(KNIGHT);
        auto mpTape = charTapes.mp(CLERIC);
        test.startTaping();

        castFromSpellbook(game, spell);
        pickCharacter(game, KNIGHT);

        EXPECT_EQ(mildTape, tape(true));
        EXPECT_EQ(severeTape, tape(true, false));
        EXPECT_EQ(conditionTape, tape(severe, mild));
        EXPECT_EQ(mpTape.delta(), -cost);
    }
}

GAME_TEST(MM6SpiritMindBodySpells, CurePoisonWindow) {
    // Cure Poison was turned down as not available. At Expert it cures a poisoning less than an hour per skill point
    // old, as the GrayFace patch has it. MM6.exe allows 3 hours, which fix_condition_spells turns off.
    for (bool fix : {true, false}) {
        SCOPED_TRACE(fmt::format("fix={}", fix));
        test.prepareForNextTest();
        engine->config->gameplay.FixConditionSpells.setValue(fix);
        startNewGameThroughInput(game);
        teachCleric(mm6::SPELL_CURE_POISON, CombinedSkillValue(1, MASTERY_EXPERT));
        pParty->pCharacters[KNIGHT].conditions.set(CONDITION_POISON_MEDIUM, pParty->GetPlayingTime() - Duration::fromHours(2));
        auto conditionTape = charTapes.condition(KNIGHT);
        test.startTaping();

        castFromSpellbook(game, mm6::SPELL_CURE_POISON);
        pickCharacter(game, KNIGHT);

        EXPECT_EQ(conditionTape, fix ? tape(CONDITION_POISON_MEDIUM) : tape(CONDITION_POISON_MEDIUM, CONDITION_GOOD));
    }
}

GAME_TEST(MM6SpiritMindBodySpells, HarmAndFlyingFist) {
    // Harm and Flying Fist were turned down as not available. Each flies at the monster and hits for 8 plus 1d2 per
    // skill point, or 30 plus 1d5.
    struct Bolt {
        SpellId spell;
        int objectId;
        int minDamage;
        int maxDamage;
    };
    const std::vector<Bolt> bolts = {
        {mm6::SPELL_HARM, 7030, 18, 28},
        {mm6::SPELL_FLYING_FIST, 7090, 40, 80},
    };
    for (const Bolt &bolt : bolts) {
        SCOPED_TRACE(fmt::format("spell={}", std::to_underlying(bolt.spell)));
        test.prepareForNextTest();
        startNewGameThroughInput(game);
        teachCleric(bolt.spell, CombinedSkillValue(10, MASTERY_NOVICE));
        const int monster = game.spawnMonster(aheadOfParty(1000, 0), static_cast<MonsterId>(28), SPAWN_DUMMY)->id;
        auto hpTape = actorTapes.hp(monster);
        auto spritesTape = tapes.sprites();
        auto mpTape = charTapes.mp(CLERIC);
        test.startTaping();

        castFromSpellbook(game, bolt.spell);
        for (int frame = 0; frame < 20 && hpTape.size() == 1; frame++)
            game.tick(); // The spell flies to the monster.

        EXPECT_LT(mpTape.back(), mpTape.front());
        EXPECT_CONTAINS(spritesTape.flatten(), static_cast<SpriteId>(bolt.objectId));
        ASSERT_EQ(hpTape.size(), 2);
        EXPECT_GE(hpTape.front() - hpTape.back(), bolt.minDamage);
        EXPECT_LE(hpTape.front() - hpTape.back(), bolt.maxDamage);
    }
}

GAME_TEST(MM6SpiritMindBodySpells, PowerCure) {
    // Power Cure was turned down as not available. It heals every character by 10 plus 2 per skill point.
    startNewGameThroughInput(game);
    teachCleric(mm6::SPELL_POWER_CURE, CombinedSkillValue(2, MASTERY_NOVICE));
    for (Character &character : pParty->pCharacters)
        character.health = 1;
    auto hpTape = charTapes.hps();
    auto mpTape = charTapes.mp(CLERIC);
    test.startTaping();

    castFromSpellbook(game, mm6::SPELL_POWER_CURE);

    EXPECT_EQ(hpTape, tape({1, 1, 1, 1}, {15, 15, 15, 15}));
    EXPECT_EQ(mpTape.delta(), -30);
}

GAME_TEST(MM6SpiritMindBodySpells, Telekinesis) {
    // Telekinesis was turned down as not available. It picks up a gold pile out of reach.
    startNewGameThroughInput(game);
    teachCleric(mm6::SPELL_TELEKINESIS, CombinedSkillValue(2, MASTERY_NOVICE));
    Item gold;
    gold.itemId = static_cast<ItemId>(197);
    gold.goldAmount = 50;
    SpriteObject::dropItemAt(pItemTable->items[gold.itemId].spriteId, aheadOfParty(1000, 0), 0, 1, false, 0, &gold);
    int pile = -1;
    for (int i = 0; i < pSpriteObjects.size(); i++)
        if (pSpriteObjects[i].uObjectDescID != 0 && pSpriteObjects[i].containing_item.isGold())
            pile = i;
    ASSERT_NE(pile, -1);
    auto goldTape = tapes.gold();
    auto pileTape = tapes.custom([pile] { return pSpriteObjects[pile].uObjectDescID != 0; });
    auto mpTape = charTapes.mp(CLERIC);
    game.tick(); // The pile lands and shows up on screen.
    test.startTaping();

    castFromSpellbook(game, mm6::SPELL_TELEKINESIS);
    game.pointMouseAtSprite(pile);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();

    EXPECT_EQ(goldTape, tape(200, 250));
    EXPECT_EQ(pileTape, tape(true, false));
    EXPECT_EQ(mpTape.delta(), -30);
}

GAME_TEST(MM6SpiritMindBodySpells, TelekinesisWhileHoldingAnItem) {
    // Telekinesis puts an item the party holds on the cursor into a backpack when its target picker opens, as MM6 does,
    // and then picks up the floor item into a backpack the same way as with an empty cursor.
    constexpr ItemId kTorchLightScroll = static_cast<ItemId>(200);
    for (bool holding : {false, true}) {
        SCOPED_TRACE(fmt::format("holding={}", holding));
        test.prepareForNextTest();
        startNewGameThroughInput(game);
        teachCleric(mm6::SPELL_TELEKINESIS, CombinedSkillValue(2, MASTERY_NOVICE));
        const SpriteId swordSprite = pItemTable->items[static_cast<ItemId>(1)].spriteId; // A longsword.
        SpriteObject::dropItemAt(swordSprite, aheadOfParty(1000, 0), 0, 1, false);
        int floorSword = -1;
        for (int i = 0; i < pSpriteObjects.size(); i++)
            if (pSpriteObjects[i].uObjectDescID != 0 && pSpriteObjects[i].spriteId == swordSprite)
                floorSword = i;
        ASSERT_NE(floorSword, -1);
        const ItemId floorItem = pSpriteObjects[floorSword].containing_item.itemId;
        pickCharacter(game, CLERIC);
        if (holding)
            game.runGameRoutine([&] { pParty->setHoldingItem(Item(kTorchLightScroll)); });
        auto floorTape = tapes.custom([floorSword] { return pSpriteObjects[floorSword].uObjectDescID != 0; });
        auto backpackTape = tapes.custom([floorItem] {
            return std::ranges::count_if(pParty->pCharacters, [&](const Character &character) { return std::ranges::distance(character.inventory.entries(floorItem)) > 0; });
        });
        auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
        auto statusTape = tapes.statusBar();
        auto scrollTape = tapes.totalItemCount(kTorchLightScroll);
        game.tick(); // The sword lands and shows up on screen.
        test.startTaping();

        castFromActiveCharactersSpellbook(game, mm6::SPELL_TELEKINESIS);
        game.pointMouseAtSprite(floorSword);
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick();

        EXPECT_EQ(floorTape, tape(true, false));
        EXPECT_EQ(backpackTape, tape(0, 1));
        EXPECT_EQ(heldTape, holding ? tape(kTorchLightScroll, ITEM_NULL) : tape(ITEM_NULL));
        EXPECT_EQ(scrollTape, tape(holding ? 1 : 0));
        EXPECT_CONTAINS(statusTape, localization->format(LSTR_YOU_FOUND_AN_ITEM_S, pItemTable->items[floorItem].unidentifiedName));
    }
}
