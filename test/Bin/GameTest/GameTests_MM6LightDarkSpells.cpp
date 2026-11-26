#include <algorithm>
#include <functional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/MM6ItemEventWrite.h"
#include "Engine/MM6/MM6ElementalSpells.h"
#include "Engine/MM6/MM6PartyBuffs.h"
#include "Engine/MM6/MM6PlayerSpell.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Spells/SpellEnumFunctions.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/UI/UIRest.h"

#include "Media/Audio/AudioPlayer.h"
#include "Media/Audio/SoundList.h"
#include "Media/AudioBufferDataSource.h"


#include "Utility/Math/TrigLut.h"
#include "Utility/Segment.h"
#include "Utility/String/Format.h"

static void startNewGameThroughInput(EngineController &game) {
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

static PlatformKey characterKey(int characterIndex) {
    return static_cast<PlatformKey>(std::to_underlying(PlatformKey::KEY_DIGIT_1) + characterIndex);
}

static void teachCleric(SpellId spell, CombinedSkillValue value) {
    Character &cleric = pParty->pCharacters[CLERIC];
    cleric.pActiveSkills[skillForSpell(spell)] = value;
    cleric.bHaveSpell[spell] = true;
    cleric.mana = 200;
}

static void castFromSpellbook(EngineController &game, SpellId spell, int caster = CLERIC) {
    for (int frame = 0; current_screen_type != SCREEN_GAME && frame < 5; frame++) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
    }
    for (int frame = 0; pParty->pCharacters[caster].timeToRecovery > 0_ticks && frame < 1000; frame++)
        game.tick();
    if (!pParty->hasActiveCharacter() || pParty->activeCharacterIndex() != caster) {
        game.pressAndReleaseKey(characterKey(caster));
        game.tick();
    }
    ASSERT_TRUE(pParty->hasActiveCharacter());
    ASSERT_EQ(pParty->activeCharacterIndex(), caster);
    ASSERT_TRUE(pParty->pCharacters[caster].pActiveSkills[skillForSpell(spell)]);
    game.pressAndReleaseKey(PlatformKey::KEY_C);
    game.tick();
    game.pressGuiButton(fmt::format("SpellBook_School{}", std::to_underlying(magicSchoolForSpell(spell))));
    game.tick();
    game.pressGuiButton(fmt::format("SpellBook_Spell{}", spellIndexInMagicSchool(spell)));
    game.tick();
    game.pressGuiButton(fmt::format("SpellBook_Spell{}", spellIndexInMagicSchool(spell))); // A second click casts it.
    game.tick(2); // The book closes, the spell takes effect or opens the target picker on the next frame.
}

static TestTape<Duration> buffDurationTape(CommonTapeRecorder &tapes, std::function<const SpellBuff &()> buff) {
    // Queued casts apply before the frame advances the clock.
    return tapes.custom([buff = std::move(buff), frameStart = pParty->GetPlayingTime()]() mutable {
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


static TestTape<int> objectCountTape(CommonTapeRecorder &tapes, int objectId) {
    return tapes.custom([objectId] {
        int count = 0;
        for (const SpriteObject &sprite : pSpriteObjects)
            count += sprite.uObjectDescID && std::to_underlying(sprite.spriteId) == objectId;
        return count;
    });
}

static void enterDungeon(EngineController &game) {
    game.teleportTo(pMapTable->GetMapInfo("oute3.odm"), Vec3f(-21456, -286, 193), 90);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(516, 327));
    game.tick();
    game.skipLoadingScreen();
    game.tick();
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("d02.blv"));
}

static void waitUntilHour(EngineController &game, int hour) {
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    for (int waited = 0; pParty->uCurrentHour != hour && waited < 24; waited++) {
        game.pressGuiButton("Rest_Wait1Hour");
        game.tick();
        while (currentRestType != REST_NONE)
            game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(pParty->uCurrentHour, hour);
}

static void waitForCleric(EngineController &game) {
    for (int frame = 0; pParty->pCharacters[CLERIC].timeToRecovery > 0_ticks && frame < 1000; frame++)
        game.tick();
    ASSERT_EQ(pParty->pCharacters[CLERIC].timeToRecovery, 0_ticks);
}

GAME_TEST(MM6LightDarkSpells, CreateFood) {
    // Create Food was refused. It raises the food supply to the spell's limit, and never lowers a fuller supply.
    for (int food : {0, 10}) {
        test.prepareForNextTest();
        startNewGameThroughInput(game);
        teachCleric(mm6::SPELL_CREATE_FOOD, CombinedSkillValue(20, MASTERY_MASTER));
        pParty->SetFood(food);
        auto foodTape = tapes.food();
        auto mpTape = charTapes.mp(CLERIC);
        auto recoveringTape = charTapes.isRecovering(CLERIC);
        auto soundsTape = tapes.sounds();
        test.startTaping();

        castFromSpellbook(game, mm6::SPELL_CREATE_FOOD);

        EXPECT_EQ(foodTape, food == 0 ? tape(0, 7) : tape(10));
        EXPECT_EQ(mpTape.delta(), -20);
        EXPECT_CONTAINS(recoveringTape, true);
        if (food == 10)
            EXPECT_CONTAINS(soundsTape.flatten(), SOUND_spellfail0201);
    }
}

GAME_TEST(MM6LightDarkSpells, GoldenTouch) {
    // Golden Touch was refused. A successful cast consumes the picked item for gold, a failed roll breaks it.
    struct Case { Mastery mastery; int level; ItemId item; bool broken; int gold; bool consumed; bool endsBroken; bool plain = false; };
    const Case cases[] = {
        {MASTERY_NOVICE, 10, static_cast<ItemId>(1), false, 20, true, false},
        {MASTERY_EXPERT, 10, static_cast<ItemId>(1), false, 30, true, false},
        {MASTERY_MASTER, 10, static_cast<ItemId>(1), false, 40, true, false},
        {MASTERY_MASTER, 10, static_cast<ItemId>(400), false, 0, false, false},
        {MASTERY_MASTER, 10, static_cast<ItemId>(1), true, 0, false, true},
        {MASTERY_NOVICE, 1, static_cast<ItemId>(1), false, 0, false, true},
        {MASTERY_NOVICE, 10, static_cast<ItemId>(164), false, 4, true, false, true},
    };
    for (const Case &c : cases) {
        SCOPED_TRACE(fmt::format("mastery={} level={} item={} broken={}", std::to_underlying(c.mastery), c.level, std::to_underlying(c.item), c.broken));
        test.prepareForNextTest();
        startNewGameThroughInput(game);
        teachCleric(mm6::SPELL_GOLDEN_TOUCH, CombinedSkillValue(c.level, c.mastery));
        pParty->pCharacters[CLERIC].inventory.clear();
        Item item = mm6::makeEventItem(17, std::to_underlying(c.item));
        if (c.plain)
            item.mm6RawRecord.reset();
        if (c.broken) {
            item.SetBroken();
            item.mm6RawRecord->setWord(20, item.mm6RawRecord->conditionRaw() | 2);
        }
        const Pointi cell = pParty->pCharacters[CLERIC].inventory.add(item).geometry().topLeft();
        auto countTape = tapes.custom([=] {
            int count = 0;
            for (InventoryConstEntry entry : pParty->pCharacters[CLERIC].inventory.entries())
                count += entry->itemId == c.item;
            return count;
        });
        auto brokenTape = tapes.custom([=] {
            const InventoryConstEntry entry = pParty->pCharacters[CLERIC].inventory.find(c.item);
            return entry && entry->IsBroken();
        });
        auto goldTape = tapes.gold();
        auto mpTape = charTapes.mp(CLERIC);
        auto screenTape = tapes.screen();
        auto recoveringTape = charTapes.isRecovering(CLERIC);
        test.startTaping();

        castFromSpellbook(game, mm6::SPELL_GOLDEN_TOUCH);
        game.tick();
        game.pressAndReleaseButton(BUTTON_LEFT, Pointi(14, 17) + cell * 32 + Pointi(16, 16));
        for (int frame = 0; frame < 100 && (frame == 0 || screenTape.back() != SCREEN_GAME); frame++)
            game.tick();

        EXPECT_EQ(countTape.back(), c.consumed ? 0 : 1);
        EXPECT_EQ(brokenTape.back(), c.endsBroken);
        EXPECT_EQ(goldTape.delta(), c.gold);
        EXPECT_EQ(mpTape.delta(), -25);
        EXPECT_EQ(screenTape, tape(SCREEN_GAME, SCREEN_SPELL_BOOK, SCREEN_GAME, SCREEN_CASTING, SCREEN_GAME));
        EXPECT_CONTAINS(recoveringTape, true);
    }
}

GAME_TEST(MM6LightDarkSpells, DispelMagic) {
    // Dispel Magic was refused. It removes a visible monster's native buffs when it fails a Magic save.
    startNewGameThroughInput(game);
    teachCleric(mm6::SPELL_DISPEL_MAGIC, CombinedSkillValue(10, MASTERY_MASTER));
    const int target = game.spawnMonster(aheadOfParty(800, 0), static_cast<MonsterId>(76), SPAWN_DUMMY)->id;
    const int immune = game.spawnMonster(aheadOfParty(800, 300), static_cast<MonsterId>(76), SPAWN_DUMMY)->id;
    const int behind = game.spawnMonster(aheadOfParty(-1000, 0), static_cast<MonsterId>(76), SPAWN_DUMMY)->id;
    pActors[immune].monsterInfo.mm6Resistances->magic = 200;
    for (int id : {target, immune, behind})
        pActors[id].buffs[ACTOR_BUFF_SLOWED].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_MASTER, 0, 0, -1);
    auto buffTape = actorTapes.haveBuffs({target, immune, behind}, ACTOR_BUFF_SLOWED);
    auto hpTape = tapes.custom([=] { return std::vector<int>{pActors[target].hp, pActors[immune].hp, pActors[behind].hp}; });
    auto mpTape = charTapes.mp(CLERIC);
    game.tick();
    test.startTaping();

    castFromSpellbook(game, mm6::SPELL_DISPEL_MAGIC);

    EXPECT_EQ(buffTape, tape({true, true, true}, {false, true, true}));
    EXPECT_EQ(hpTape, tape(hpTape.front()));
    EXPECT_EQ(mpTape.delta(), -30);
}

GAME_TEST(MM6LightDarkSpells, Slow) {
    // Slow was refused. It slows a monster that fails its Magic save for three minutes per skill point.
    for (bool immune : {false, true}) {
        test.prepareForNextTest();
        startNewGameThroughInput(game);
        teachCleric(mm6::SPELL_SLOW, CombinedSkillValue(2, MASTERY_MASTER));
        const int target = game.spawnMonster(aheadOfParty(1000, 0), static_cast<MonsterId>(76), SPAWN_DUMMY)->id;
        if (immune)
            pActors[target].monsterInfo.mm6Resistances->magic = 200;
        auto buffTape = actorTapes.haveBuffs({target}, ACTOR_BUFF_SLOWED);
        auto flyingTape = objectCountTape(tapes, 8030);
        auto soundsTape = tapes.sounds();
        auto timeLeftTape = actorTapes.custom(target, [](const Actor &actor) {
            const SpellBuff &buff = actor.buffs[ACTOR_BUFF_SLOWED];
            return buff.Active() ? buff.expireTime - pParty->GetPlayingTime() : Duration();
        });
        auto hpTape = actorTapes.hp(target);
        auto mpTape = charTapes.mp(CLERIC);
        test.startTaping();

        castFromSpellbook(game, mm6::SPELL_SLOW);
        for (int frame = 0; frame < 30 && flyingTape.back() > 0; frame++)
            game.tick();

        EXPECT_EQ(buffTape.back(), std::vector<bool>({!immune}));
        EXPECT_EQ(timeLeftTape.max(), immune ? Duration() : Duration::fromMinutes(6));
        EXPECT_EQ(hpTape, tape(hpTape.front()));
        EXPECT_EQ(mpTape.delta(), -35);
        EXPECT_EQ(std::ranges::count(soundsTape.flatten(), static_cast<SoundId>(17030)), immune ? 1 : 2);
    }
}

GAME_TEST(MM6LightDarkSpells, DestroyUndead) {
    // Destroy Undead was refused. It damages MM6's Ghosts, Liches and Skeletons, and leaves living monsters alone.
    for (int id : {73, 94, 154, 70, 76}) {
        SCOPED_TRACE(fmt::format("monster={}", id));
        test.prepareForNextTest();
        startNewGameThroughInput(game);
        teachCleric(mm6::SPELL_DESTROY_UNDEAD, CombinedSkillValue(10, MASTERY_NOVICE));
        const int target = game.spawnMonster(aheadOfParty(1000, 0), static_cast<MonsterId>(id), SPAWN_DUMMY)->id;
        pActors[target].hp = pActors[target].monsterInfo.hp = 1000;
        auto hpTape = actorTapes.hp(target);
        auto mpTape = charTapes.mp(CLERIC);
        auto spritesTape = tapes.sprites();
        auto drawnTape = tapes.drawnSprites();
        auto flyingTape = objectCountTape(tapes, 8040);
        test.startTaping();

        castFromSpellbook(game, mm6::SPELL_DESTROY_UNDEAD);
        for (int frame = 0; frame < 30 && flyingTape.back() > 0; frame++)
            game.tick();

        if (id == 73 || id == 94 || id == 154) {
            EXPECT_GE(hpTape.front() - hpTape.back(), 26);
            EXPECT_LE(hpTape.front() - hpTape.back(), 176);
        } else {
            EXPECT_EQ(hpTape, tape(hpTape.front()));
        }
        EXPECT_EQ(mpTape.delta(), -40);
        EXPECT_CONTAINS(spritesTape.flatten(), static_cast<SpriteId>(8040));
        EXPECT_CONTAINS(drawnTape.flatten(), static_cast<SpriteId>(8040));
    }
}

GAME_TEST(MM6LightDarkSpells, DayOfGods) {
    // Day of the Gods was refused. It buffs all seven attributes of every party member by mastery.
    for (Mastery mastery : {MASTERY_NOVICE, MASTERY_EXPERT, MASTERY_MASTER}) {
        test.prepareForNextTest();
        startNewGameThroughInput(game);
        teachCleric(mm6::SPELL_DAY_OF_GODS, CombinedSkillValue(2, mastery));
        std::vector<TestMultiTape<int>> statTapes;
        for (Attribute attribute : {ATTRIBUTE_MIGHT, ATTRIBUTE_INTELLIGENCE, ATTRIBUTE_PERSONALITY, ATTRIBUTE_ENDURANCE,
                                    ATTRIBUTE_ACCURACY, ATTRIBUTE_SPEED, ATTRIBUTE_LUCK})
            statTapes.push_back(charTapes.stats(attribute));
        auto timeLeftTape = buffDurationTape(tapes, [] () -> const SpellBuff & { return pParty->pCharacters[KNIGHT].pCharacterBuffs[CHARACTER_BUFF_STRENGTH]; });
        auto mpTape = charTapes.mp(CLERIC);
        test.startTaping();

        castFromSpellbook(game, mm6::SPELL_DAY_OF_GODS);

        const int power = mastery == MASTERY_NOVICE ? 14 : mastery == MASTERY_EXPERT ? 16 : 18;
        for (const TestMultiTape<int> &stats : statTapes)
            for (int i = 0; i < 4; i++)
                EXPECT_EQ(stats.back()[i] - stats.front()[i], power);
        EXPECT_EQ(timeLeftTape.max(), Duration::fromHours(mastery == MASTERY_NOVICE ? 4 : mastery == MASTERY_EXPERT ? 6 : 8));
        EXPECT_EQ(mpTape.delta(), -45);
    }
}


GAME_TEST(MM6LightDarkSpells, PrismaticLight) {
    // Prismatic Light was refused. It damages visible monsters indoors and rejects outdoor casts without cost.
    for (bool indoors : {false, true}) {
        test.prepareForNextTest();
        startNewGameThroughInput(game);
        if (indoors)
            enterDungeon(game);
        teachCleric(mm6::SPELL_PRISMATIC_LIGHT, CombinedSkillValue(3, MASTERY_MASTER));
        const int target = game.spawnMonster(aheadOfParty(300, 0), static_cast<MonsterId>(76), SPAWN_DUMMY)->id;
        const int behind = game.spawnMonster(aheadOfParty(-600, 0), static_cast<MonsterId>(76), SPAWN_DUMMY)->id;
        pActors[target].hp = pActors[target].monsterInfo.hp = 1000;
        pActors[behind].hp = pActors[behind].monsterInfo.hp = 1000;
        auto hpTape = actorTapes.hp(target);
        auto behindTape = actorTapes.hp(behind);
        auto mpTape = charTapes.mp(CLERIC);
        auto recoveringTape = charTapes.isRecovering(CLERIC);
        test.startTaping();

        castFromSpellbook(game, mm6::SPELL_PRISMATIC_LIGHT);

        EXPECT_EQ(hpTape.delta(), indoors ? -28 : 0);
        EXPECT_EQ(behindTape.delta(), 0);
        EXPECT_EQ(mpTape.delta(), indoors ? -50 : 0);
        EXPECT_EQ(recoveringTape.back(), indoors);
    }
}

GAME_TEST(MM6LightDarkSpells, HourOfPower) {
    // Hour of Power was refused. Master duration is twelve skill levels, and Weak blocks only Haste.
    for (Mastery mastery : {MASTERY_NOVICE, MASTERY_EXPERT, MASTERY_MASTER}) {
        test.prepareForNextTest();
        startNewGameThroughInput(game);
        teachCleric(mm6::SPELL_HOUR_OF_POWER, CombinedSkillValue(2, mastery));
        pParty->pCharacters[KNIGHT].conditions.set(CONDITION_WEAK, pParty->GetPlayingTime());
        std::vector<TestMultiTape<int>> powerTapes;
        for (CharacterBuff buff : {CHARACTER_BUFF_BLESS, CHARACTER_BUFF_HEROISM, CHARACTER_BUFF_STONESKIN})
            powerTapes.push_back(charTapes.custom([buff](const Character &character) { return static_cast<int>(character.pCharacterBuffs[buff].power); }));
        auto shieldTape = charTapes.custom([](const Character &character) { return character.pCharacterBuffs[CHARACTER_BUFF_SHIELD].Active(); });
        auto hasteTape = charTapes.custom([](const Character &character) { return character.pCharacterBuffs[CHARACTER_BUFF_HASTE].Active(); });
        auto durationTape = buffDurationTape(tapes, [] () -> const SpellBuff & { return pParty->pCharacters[CLERIC].pCharacterBuffs[CHARACTER_BUFF_BLESS]; });
        auto hasteDurationTape = buffDurationTape(tapes, [] () -> const SpellBuff & { return pParty->pCharacters[CLERIC].pCharacterBuffs[CHARACTER_BUFF_HASTE]; });
        auto mpTape = charTapes.mp(CLERIC);
        test.startTaping();

        castFromSpellbook(game, mm6::SPELL_HOUR_OF_POWER);

        for (const TestMultiTape<int> &power : powerTapes)
            EXPECT_EQ(power.back(), std::vector<int>({7, 7, 7, 7}));
        EXPECT_EQ(shieldTape.back(), std::vector<bool>({true, true, true, true}));
        EXPECT_EQ(hasteTape.back(), std::vector<bool>({false, true, true, true}));
        const int durationLevel = mastery == MASTERY_MASTER ? 24 : mastery == MASTERY_EXPERT ? 6 : 4;
        EXPECT_EQ(durationTape.max(), Duration::fromMinutes(64 + 5 * durationLevel));
        EXPECT_EQ(hasteDurationTape.max(), Duration::fromMinutes(64 + durationLevel));
        EXPECT_EQ(mpTape.delta(), -55);
    }
}

GAME_TEST(MM6LightDarkSpells, Paralyze) {
    // Paralyze was refused. Its projectile uses a Magic save and three minutes per skill point at every mastery.
    for (bool immune : {false, true}) {
        test.prepareForNextTest();
        startNewGameThroughInput(game);
        teachCleric(mm6::SPELL_PARALYZE, CombinedSkillValue(2, MASTERY_NOVICE));
        const int target = game.spawnMonster(aheadOfParty(1000, 0), static_cast<MonsterId>(76), SPAWN_DUMMY)->id;
        if (immune)
            pActors[target].monsterInfo.mm6Resistances->magic = 200;
        auto buffTape = actorTapes.haveBuffs({target}, ACTOR_BUFF_PARALYZED);
        auto timeLeftTape = actorTapes.custom(target, [](const Actor &actor) {
            const SpellBuff &buff = actor.buffs[ACTOR_BUFF_PARALYZED];
            return buff.Active() ? buff.expireTime - pParty->GetPlayingTime() : Duration();
        });
        auto flyingTape = objectCountTape(tapes, 8080);
        auto hpTape = actorTapes.hp(target);
        auto mpTape = charTapes.mp(CLERIC);
        auto soundsTape = tapes.sounds();
        test.startTaping();

        castFromSpellbook(game, mm6::SPELL_PARALYZE);
        for (int frame = 0; frame < 30 && flyingTape.back() > 0; frame++)
            game.tick();

        EXPECT_EQ(buffTape.back(), std::vector<bool>({!immune}));
        EXPECT_EQ(timeLeftTape.max(), immune ? Duration() : Duration::fromMinutes(6));
        EXPECT_EQ(hpTape.delta(), 0);
        EXPECT_EQ(mpTape.delta(), -60);
        EXPECT_EQ(std::ranges::count(soundsTape.flatten(), static_cast<SoundId>(17080)), immune ? 1 : 2);
    }
}

GAME_TEST(MM6LightDarkSpells, SunRay) {
    // Sun Ray was refused. It deals Fire damage outdoors from five in the morning until nine at night.
    for (int context : {0, 1, 2}) {
        test.prepareForNextTest();
        startNewGameThroughInput(game);
        if (context == 1)
            waitUntilHour(game, 21);
        if (context == 2)
            enterDungeon(game);
        teachCleric(mm6::SPELL_SUN_RAY, CombinedSkillValue(3, MASTERY_MASTER));
        const int target = game.spawnMonster(aheadOfParty(800, 0), static_cast<MonsterId>(76), SPAWN_DUMMY)->id;
        pActors[target].hp = pActors[target].monsterInfo.hp = 1000;
        auto hpTape = actorTapes.hp(target);
        auto flyingTape = objectCountTape(tapes, 8090);
        auto mpTape = charTapes.mp(CLERIC);
        test.startTaping();

        castFromSpellbook(game, mm6::SPELL_SUN_RAY);
        for (int frame = 0; frame < 30 && flyingTape.back() > 0; frame++)
            game.tick();

        if (context == 0) {
            EXPECT_GE(-hpTape.delta(), 23);
            EXPECT_LE(-hpTape.delta(), 80);
        } else {
            EXPECT_EQ(hpTape.delta(), 0);
        }
        EXPECT_EQ(mpTape.delta(), context == 0 ? -65 : 0);
    }
}

GAME_TEST(MM6LightDarkSpells, DivineIntervention) {
    // Divine Intervention was refused. At five or twenty hours it restores everyone, pays before restoring SP, and ages the caster.
    struct Case { int hour; Mastery mastery; int used; bool succeeds; };
    const Case cases[] = {
        {9, MASTERY_MASTER, 0, false}, {20, MASTERY_MASTER, 0, true}, {5, MASTERY_MASTER, 0, true},
        {20, MASTERY_NOVICE, 1, false}, {20, MASTERY_EXPERT, 2, false}, {20, MASTERY_MASTER, 3, false},
    };
    for (const Case &c : cases) {
        SCOPED_TRACE(fmt::format("hour={} mastery={} used={}", c.hour, std::to_underlying(c.mastery), c.used));
        test.prepareForNextTest();
        startNewGameThroughInput(game);
        if (c.hour != 9)
            waitUntilHour(game, c.hour);
        teachCleric(mm6::SPELL_DIVINE_INTERVENTION, CombinedSkillValue(3, c.mastery));
        Character &caster = pParty->pCharacters[CLERIC];
        caster.sAgeModifier = 115;
        caster.uNumDivineInterventionCastsThisDay = c.used;
        for (int index : {0, 2, 3}) {
            Character &character = pParty->pCharacters[index];
            for (Condition condition : Segment(CONDITION_CURSED, CONDITION_ERADICATED))
                character.conditions.set(condition, pParty->GetPlayingTime());
            character.health = 1;
            character.mana = 0;
        }
        caster.conditions.set(CONDITION_WEAK, pParty->GetPlayingTime());
        auto conditionsTape = charTapes.conditions();
        auto hpTape = charTapes.custom([](const Character &character) { return character.health; });
        auto mpTape = charTapes.custom([](const Character &character) { return character.mana; });
        auto ageTape = charTapes.custom(CLERIC, [](const Character &character) { return character.sAgeModifier; });
        auto countTape = charTapes.custom(CLERIC, [](const Character &character) { return character.uNumDivineInterventionCastsThisDay; });
        test.startTaping();

        castFromSpellbook(game, mm6::SPELL_DIVINE_INTERVENTION);

        EXPECT_EQ(ageTape.back(), c.succeeds ? 120 : 115);
        EXPECT_EQ(countTape.delta(), c.succeeds ? 1 : 0);
        if (c.succeeds) {
            EXPECT_EQ(conditionsTape.back(), std::vector<Condition>({CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD}));
            for (int index = 0; index < 4; index++) {
                EXPECT_GT(hpTape.back()[index], 1);
                EXPECT_EQ(mpTape.back()[index], pParty->pCharacters[index].GetMaxMana());
            }
        } else {
            EXPECT_EQ(mpTape.back()[CLERIC], 200);
            EXPECT_EQ(conditionsTape.back()[KNIGHT], CONDITION_ERADICATED);
        }
    }
}


GAME_TEST(MM6LightDarkSpells, DarkProjectiles) {
    // Toxic Cloud, Shrapmetal, Dragon Breath and Dark Containment were refused.
    startNewGameThroughInput(game);
    struct Case { SpellId spell; int object; int mana; };
    const Case cases[] = {{mm6::SPELL_TOXIC_CLOUD, 9010, 30}, {mm6::SPELL_SHRAPMETAL, 9030, 50},
                          {mm6::SPELL_DRAGON_BREATH, 9080, 100}, {mm6::SPELL_DARK_CONTAINMENT, 9100, 200}};
    for (const Case &c : cases)
        teachCleric(c.spell, CombinedSkillValue(3, MASTERY_MASTER));
    pParty->pCharacters[CLERIC].mana = 1000;
    auto impactLoadedTape = tapes.custom([] {
        const SoundInfo *info = pSoundList->soundInfo(static_cast<SoundId>(18081));
        return info && static_cast<bool>(info->dataSource);
    });
    const int target = game.spawnMonster(aheadOfParty(1000, 0), static_cast<MonsterId>(76), SPAWN_DUMMY)->id;
    const int immune = game.spawnMonster(aheadOfParty(1000, 400), static_cast<MonsterId>(76), SPAWN_DUMMY)->id;
    for (int id : {target, immune})
        pActors[id].hp = pActors[id].monsterInfo.hp = 10000;
    pActors[immune].monsterInfo.mm6Resistances->poison = 200;
    for (const Case &c : cases) {
        SCOPED_TRACE(fmt::format("spell={}", std::to_underlying(c.spell)));
        waitForCleric(game);
        auto hpTape = actorTapes.hp(target);
        auto immuneHpTape = actorTapes.hp(immune);
        auto mpTape = charTapes.mp(CLERIC);
        auto flyingTape = objectCountTape(tapes, c.object);
        auto drawnTape = tapes.drawnSprites();
        test.startTaping();

        castFromSpellbook(game, c.spell);
        for (int frame = 0; frame < 100 && flyingTape.back() > 0; frame++)
            game.tick();

        EXPECT_LT(hpTape.delta(), 0);
        EXPECT_EQ(mpTape.delta(), -c.mana);
        EXPECT_CONTAINS(drawnTape.flatten(), static_cast<SpriteId>(c.object));
        if (c.spell == mm6::SPELL_SHRAPMETAL)
            EXPECT_EQ(flyingTape.max(), 7);
        if (c.spell == mm6::SPELL_DRAGON_BREATH) {
            EXPECT_EQ(immuneHpTape.delta(), 0);
            EXPECT_TRUE(impactLoadedTape.back());
            game.runGameRoutine([] {
                auto source = CreateAudioBufferDataSource(pAudioPlayer->LoadSound("09meteorshowwe03"));
                ASSERT_TRUE(source->Open());
                EXPECT_EQ(source->GetSampleRate(), 22050u);
                EXPECT_EQ(source->GetChannelCount(), 1u);
                const Blob samples = source->GetNextBuffer();
                EXPECT_GT(samples.size(), 0u);
                EXPECT_EQ(samples.size() % 2, 0u);
                source->Close();
            });
        }
        test.stopTaping();
    }
}

GAME_TEST(MM6LightDarkSpells, Reanimate) {
    // Reanimate was refused. Its cap tests maximum HP, restores native hostility, and clears ordinary loot without changing groups.
    startNewGameThroughInput(game);
    auto soundsTape = tapes.sounds();
    int castSounds = 0;
    for (Mastery mastery : {MASTERY_NOVICE, MASTERY_EXPERT, MASTERY_MASTER}) {
        for (bool tooStrong : {false, true}) {
            SCOPED_TRACE(fmt::format("mastery={} tooStrong={}", std::to_underlying(mastery), tooStrong));
            waitForCleric(game);
            teachCleric(mm6::SPELL_REANIMATE, CombinedSkillValue(1, mastery));
            const int corpse = game.spawnMonster(aheadOfParty(300, 0), static_cast<MonsterId>(76), SPAWN_DUMMY)->id;
            Actor &actor = pActors[corpse];
            actor.hp = 0;
            actor.monsterInfo.hp = 10 * std::to_underlying(mastery) + (tooStrong ? 1 : 0);
            actor.aiState = Dead;
            actor.UpdateAnimation();
            actor.group = 42;
            actor.monsterInfo.hostilityType = HOSTILITY_FRIENDLY;
            actor.monsterInfo.treasureDropChance = 100;
            actor.monsterInfo.goldDiceRolls = actor.monsterInfo.goldDiceSides = 1;
            auto hpTape = actorTapes.hp(corpse);
            auto stateTape = actorTapes.custom(corpse, [](const Actor &a) { return a.aiState; });
            auto groupTape = actorTapes.custom(corpse, [](const Actor &a) { return static_cast<int>(a.group); });
            auto hostileTape = actorTapes.custom(corpse, [](const Actor &a) { return a.monsterInfo.hostilityType; });
            auto lootTape = actorTapes.custom(corpse, [](const Actor &a) { return a.monsterInfo.treasureDropChance + a.monsterInfo.goldDiceRolls + a.monsterInfo.goldDiceSides; });
            auto mpTape = charTapes.mp(CLERIC);
            auto recoveringTape = charTapes.isRecovering(CLERIC);
            auto spritesTape = tapes.sprites();
            test.startTaping();

            castFromSpellbook(game, mm6::SPELL_REANIMATE);

            EXPECT_EQ(hpTape.back(), tooStrong ? 0 : 10 * std::to_underlying(mastery));
            EXPECT_EQ(stateTape.back(), tooStrong ? Dead : Resurrected);
            EXPECT_EQ(groupTape, tape(42));
            EXPECT_EQ(hostileTape.back(), tooStrong ? HOSTILITY_FRIENDLY : HOSTILITY_LONG);
            EXPECT_EQ(lootTape.back(), tooStrong ? 102 : 0);
            EXPECT_EQ(mpTape.delta(), -20);
            EXPECT_CONTAINS(recoveringTape, true);
            EXPECT_CONTAINS(spritesTape.flatten(), static_cast<SpriteId>(9001));
            castSounds += !tooStrong;
            EXPECT_EQ(std::ranges::count(soundsTape.flatten(), static_cast<SoundId>(18000)), castSounds);
            test.stopTaping();
            pActors[corpse].aiState = Removed;
        }
    }
}

GAME_TEST(MM6LightDarkSpells, ReanimateWithoutCorpse) {
    // An empty Reanimate cast still costs SP, but has no recovery or effect.
    startNewGameThroughInput(game);
    teachCleric(mm6::SPELL_REANIMATE, CombinedSkillValue(3, MASTERY_MASTER));
    auto mpTape = charTapes.mp(CLERIC);
    auto recoveringTape = charTapes.isRecovering(CLERIC);
    auto statusTape = tapes.statusBar();
    auto spritesTape = tapes.sprites();
    test.startTaping();

    castFromSpellbook(game, mm6::SPELL_REANIMATE);

    EXPECT_EQ(mpTape.delta(), -20);
    EXPECT_EQ(recoveringTape, tape(false));
    EXPECT_EQ(statusTape.back(), "No valid target exists! ");
    EXPECT_MISSES(spritesTape.flatten(), static_cast<SpriteId>(9001));
}

GAME_TEST(MM6LightDarkSpells, MassCurseAndExpiry) {
    // Mass Curse was refused. Its native Curse slot must expire without removing a monster as MM7's Summoned slot does.
    startNewGameThroughInput(game);
    teachCleric(mm6::SPELL_MASS_CURSE, CombinedSkillValue(2, MASTERY_MASTER));
    const int target = game.spawnMonster(aheadOfParty(800, 0), static_cast<MonsterId>(76), SPAWN_DUMMY | SPAWN_FRIENDLY)->id;
    const int immune = game.spawnMonster(aheadOfParty(800, 300), static_cast<MonsterId>(76), SPAWN_DUMMY | SPAWN_FRIENDLY)->id;
    const int behind = game.spawnMonster(aheadOfParty(-1000, 0), static_cast<MonsterId>(76), SPAWN_DUMMY | SPAWN_FRIENDLY)->id;
    pActors[immune].monsterInfo.mm6Resistances->magic = 200;
    auto curseTape = actorTapes.haveBuffs({target, immune, behind}, static_cast<ActorBuff>(2));
    auto durationTape = buffDurationTape(tapes, [=] () -> const SpellBuff & { return pActors[target].buffs[static_cast<ActorBuff>(2)]; });
    auto stateTape = actorTapes.custom(target, [](const Actor &actor) { return actor.aiState; });
    auto hpTape = actorTapes.hp(target);
    auto mpTape = charTapes.mp(CLERIC);
    test.startTaping();

    castFromSpellbook(game, mm6::SPELL_MASS_CURSE);
    EXPECT_EQ(curseTape.back(), std::vector<bool>({true, false, false}));
    EXPECT_EQ(durationTape.max(), Duration::fromMinutes(8));
    EXPECT_EQ(mpTape.delta(), -40);
    waitUntilHour(game, 10);

    EXPECT_EQ(curseTape.back(), std::vector<bool>({false, false, false}));
    EXPECT_MISSES(stateTape, Removed);
    EXPECT_EQ(hpTape.delta(), 0);
}

GAME_TEST(MM6LightDarkSpells, MassCurseMelee) {
    // A cursed monster's melee attacks missed no more often. Curse gets a separate fifty-percent miss roll before armor.
    std::vector<TestTape<int>> damageTapes;
    for (bool immune : {true, false}) {
        test.prepareForNextTest();
        startNewGameThroughInput(game);
        teachCleric(mm6::SPELL_MASS_CURSE, CombinedSkillValue(10, MASTERY_MASTER));
        for (Character &character : pParty->pCharacters)
            character.health = 10000;
        const int target = game.spawnMonster(aheadOfParty(100, 0), static_cast<MonsterId>(76), SPAWN_DUMMY)->id;
        pActors[target].monsterInfo.attack1DamageDiceRolls = 0;
        pActors[target].monsterInfo.attack1DamageBonus = 10;
        if (immune)
            pActors[target].monsterInfo.mm6Resistances->magic = 200;
        auto hpTape = tapes.custom([] { int sum = 0; for (const Character &character : pParty->pCharacters) sum += character.health; return sum; });
        auto curseTape = actorTapes.haveBuffs({target}, static_cast<ActorBuff>(2));
        test.startTaping();

        castFromSpellbook(game, mm6::SPELL_MASS_CURSE);
        game.tick(600); // The nearby monster makes repeated melee attacks.

        EXPECT_EQ(curseTape.back(), std::vector<bool>({!immune}));
        EXPECT_LT(hpTape.delta(), 0);
        damageTapes.push_back(hpTape);
    }
    EXPECT_GT(-damageTapes[0].delta(), 3 * -damageTapes[1].delta() / 2);
}

GAME_TEST(MM6LightDarkSpells, ShrinkingRay) {
    // Shrinking Ray was refused. It uses a Magic save, five minutes per point, and reduction factors two, three and four.
    startNewGameThroughInput(game);
    struct Case { Mastery mastery; bool immune; };
    for (const Case c : {Case{MASTERY_NOVICE, false}, Case{MASTERY_EXPERT, false}, Case{MASTERY_MASTER, false}, Case{MASTERY_MASTER, true}}) {
        waitForCleric(game);
        teachCleric(mm6::SPELL_SHRINKING_RAY, CombinedSkillValue(2, c.mastery));
        const int target = game.spawnMonster(aheadOfParty(1000, 0), static_cast<MonsterId>(76), SPAWN_DUMMY)->id;
        if (c.immune)
            pActors[target].monsterInfo.mm6Resistances->magic = 200;
        auto powerTape = actorTapes.custom(target, [](const Actor &actor) { return static_cast<int>(actor.buffs[ACTOR_BUFF_SHRINK].power); });
        auto durationTape = actorTapes.custom(target, [](const Actor &actor) {
            const SpellBuff &buff = actor.buffs[ACTOR_BUFF_SHRINK];
            return buff.Active() ? buff.expireTime - pParty->GetPlayingTime() : Duration();
        });
        auto hpTape = actorTapes.hp(target);
        auto flyingTape = objectCountTape(tapes, 9040);
        auto mpTape = charTapes.mp(CLERIC);
        test.startTaping();

        castFromSpellbook(game, mm6::SPELL_SHRINKING_RAY);
        for (int frame = 0; frame < 30 && flyingTape.back() > 0; frame++)
            game.tick();

        EXPECT_EQ(powerTape.back(), c.immune ? 0 : std::to_underlying(c.mastery) + 1);
        EXPECT_EQ(durationTape.max(), c.immune ? Duration() : Duration::fromMinutes(10));
        EXPECT_EQ(mpTape.delta(), -60);
        EXPECT_EQ(hpTape.delta(), 0);
        test.stopTaping();
        pActors[target].aiState = Removed;
    }
}

GAME_TEST(MM6LightDarkSpells, DayOfProtection) {
    // Day of Protection was refused. All five protections, Wizard Eye and Feather Fall share its native power and duration.
    startNewGameThroughInput(game);
    for (Mastery mastery : {MASTERY_NOVICE, MASTERY_EXPERT, MASTERY_MASTER}) {
        waitForCleric(game);
        teachCleric(mm6::SPELL_DAY_OF_PROTECTION, CombinedSkillValue(2, mastery));
        std::vector<TestTape<int>> powerTapes;
        for (PartyBuff buff : {PARTY_BUFF_RESIST_FIRE, PARTY_BUFF_RESIST_AIR, PARTY_BUFF_RESIST_WATER, PARTY_BUFF_RESIST_BODY,
                               PARTY_BUFF_PROTECTION_FROM_MAGIC, PARTY_BUFF_WIZARD_EYE, PARTY_BUFF_FEATHER_FALL})
            powerTapes.push_back(tapes.custom([buff] { return static_cast<int>(pParty->pPartyBuffs[buff].power); }));
        auto durationTape = buffDurationTape(tapes, [] () -> const SpellBuff & { return pParty->pPartyBuffs[PARTY_BUFF_RESIST_FIRE]; });
        auto mpTape = charTapes.mp(CLERIC);
        test.startTaping();

        castFromSpellbook(game, mm6::SPELL_DAY_OF_PROTECTION);

        for (const TestTape<int> &power : powerTapes)
            EXPECT_EQ(power.back(), mastery == MASTERY_NOVICE ? 4 : mastery == MASTERY_EXPERT ? 6 : 8);
        EXPECT_EQ(durationTape.max(), Duration::fromHours(6));
        EXPECT_EQ(mpTape.delta(), -70);
        test.stopTaping();
    }
    auto textTape = tapes.allGUIWindowsText();
    test.startTaping();
    game.pressAndReleaseKey(characterKey(KNIGHT));
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_I);
    game.tick(2); // The key queues the character window for the next frame.
    game.pressAndReleaseKey(PlatformKey::KEY_S);
    game.tick();
    auto magicBonusTape = textTape.map([](const AccessibleVector<std::string> &frame) {
        return std::ranges::any_of(frame, [](const std::string &text) { return text.starts_with("Magic") && text.contains("\t11018") && text.contains("/ 10"); });
    });
    EXPECT_CONTAINS(magicBonusTape, true);
}

GAME_TEST(MM6LightDarkSpells, FingerOfDeath) {
    // Finger of Death was refused. C9 awards table experience on a kill, with ordinary corpse loot and an independent Magic save.
    startNewGameThroughInput(game);
    for (int context : {0, 1, 2, 3}) {
        waitForCleric(game);
        engine->config->gameplay.FixFingerDeathBug.setValue(context != 0);
        teachCleric(mm6::SPELL_FINGER_OF_DEATH, CombinedSkillValue(context == 3 ? 1 : 40, MASTERY_MASTER));
        const int target = game.spawnMonster(aheadOfParty(300, 0), static_cast<MonsterId>(76), SPAWN_DUMMY)->id;
        pActors[target].hp = pActors[target].monsterInfo.hp = 1000;
        pActors[target].monsterInfo.exp = 0;
        pActors[target].monsterInfo.goldDiceRolls = pActors[target].monsterInfo.goldDiceSides = 1;
        pActors[target].monsterInfo.treasureDropChance = 0;
        if (context == 2)
            pActors[target].monsterInfo.mm6Resistances->magic = 200;
        if (context == 3)
            grng->seed(50);
        auto stateTape = actorTapes.custom(target, [](const Actor &actor) { return actor.aiState; });
        auto xpTape = charTapes.experience(KNIGHT);
        auto goldTape = tapes.gold();
        auto mpTape = charTapes.mp(CLERIC);
        auto flyingTape = objectCountTape(tapes, 9060);
        test.startTaping();

        castFromSpellbook(game, mm6::SPELL_FINGER_OF_DEATH);
        for (int frame = 0; frame < 30 && flyingTape.back() > 0; frame++)
            game.tick();

        if (context < 2) {
            EXPECT_CONTAINS(stateTape, Dying);
            if (context == 1)
                EXPECT_GT(xpTape.delta(), 0);
            else
                EXPECT_EQ(xpTape.delta(), 0);
            EXPECT_EQ(goldTape.delta(), 0);
            for (int frame = 0; frame < 100 && stateTape.back() != Dead; frame++)
                game.tick();
            game.pointMouseAtActor(target);
            game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
            game.tick();
            if (current_screen_type == SCREEN_MONSTER_LOOT) {
                game.pressGuiButton("MonsterLoot_Take");
                game.tick();
            }
            EXPECT_EQ(goldTape.delta(), 1);
        } else {
            EXPECT_MISSES(stateTape, Dying);
            EXPECT_EQ(xpTape.delta(), 0);
            EXPECT_EQ(goldTape.delta(), 0);
        }
        EXPECT_EQ(mpTape.delta(), -80);
        test.stopTaping();
        pActors[target].aiState = Removed;
    }
}

GAME_TEST(MM6LightDarkSpells, MoonRay) {
    // Moon Ray was refused. At night outdoors one roll damages every visible monster without resistance and heals living party members.
    for (int context : {0, 1, 2}) {
        test.prepareForNextTest();
        startNewGameThroughInput(game);
        if (context == 1)
            waitUntilHour(game, 21);
        if (context == 2)
            enterDungeon(game);
        teachCleric(mm6::SPELL_MOON_RAY, CombinedSkillValue(3, MASTERY_MASTER));
        const int target = game.spawnMonster(aheadOfParty(300, 0), static_cast<MonsterId>(76), SPAWN_DUMMY)->id;
        const int immune = game.spawnMonster(aheadOfParty(300, 100), static_cast<MonsterId>(76), SPAWN_DUMMY)->id;
        const int behind = game.spawnMonster(aheadOfParty(-600, 0), static_cast<MonsterId>(76), SPAWN_DUMMY)->id;
        for (int id : {target, immune, behind})
            pActors[id].hp = pActors[id].monsterInfo.hp = 1000;
        pActors[immune].monsterInfo.mm6Resistances->magic = 200;
        pActors[immune].buffs[ACTOR_BUFF_STONED].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_MASTER, 0, 0, -1);
        const int weak = game.spawnMonster(aheadOfParty(300, -100), static_cast<MonsterId>(76), SPAWN_DUMMY)->id;
        pActors[weak].hp = 1;
        for (Character &character : pParty->pCharacters)
            character.uLevel = 20;
        pParty->pCharacters[KNIGHT].health = 1;
        pParty->pCharacters[2].health = 1;
        pParty->pCharacters[2].conditions.set(CONDITION_PETRIFIED, pParty->GetPlayingTime());
        pParty->pCharacters[3].health = 0;
        pParty->pCharacters[3].conditions.set(CONDITION_DEAD, pParty->GetPlayingTime());
        auto hpTape = actorTapes.hp(target);
        auto immuneTape = actorTapes.hp(immune);
        auto behindTape = actorTapes.hp(behind);
        auto knightHpTape = charTapes.hp(KNIGHT);
        auto stoneHpTape = charTapes.hp(2);
        auto deadHpTape = charTapes.hp(3);
        auto weakStateTape = actorTapes.aiState(weak);
        auto mpTape = charTapes.mp(CLERIC);
        auto xpTape = charTapes.experience(KNIGHT);
        test.startTaping();

        castFromSpellbook(game, mm6::SPELL_MOON_RAY);

        if (context == 1) {
            EXPECT_GE(-hpTape.delta(), 3);
            EXPECT_LE(-hpTape.delta(), 12);
            EXPECT_EQ(immuneTape.delta(), hpTape.delta());
            EXPECT_EQ(knightHpTape.delta(), -hpTape.delta());
            EXPECT_EQ(stoneHpTape.delta(), -hpTape.delta());
            EXPECT_CONTAINS(weakStateTape, Dying);
        } else {
            EXPECT_EQ(hpTape.delta(), 0);
            EXPECT_EQ(knightHpTape.delta(), 0);
        }
        EXPECT_EQ(deadHpTape.delta(), 0);
        EXPECT_EQ(behindTape.delta(), 0);
        EXPECT_EQ(xpTape.delta(), 0);
        EXPECT_EQ(mpTape.delta(), context == 1 ? -90 : 0);
    }
}

GAME_TEST(MM6LightDarkSpells, Armageddon) {
    // Armageddon was refused. It applies Magic after its timer, skips Stone and Paralysis, and obeys mastery daily limits.
    startNewGameThroughInput(game);
    for (Actor &actor : pActors)
        actor.buffs[ACTOR_BUFF_STONED].Apply(pParty->GetPlayingTime() + Duration::fromDays(1), MASTERY_MASTER, 0, 0, -1);
    for (Character &character : pParty->pCharacters) {
        character.uLevel = 200;
        character._stats[ATTRIBUTE_ENDURANCE] = 100;
        character.health = character.GetMaxHealth();
    }
    for (Mastery mastery : {MASTERY_NOVICE, MASTERY_EXPERT, MASTERY_MASTER}) {
        for (int use = 0; use <= std::to_underlying(mastery); use++) {
            SCOPED_TRACE(fmt::format("mastery={} used={}", std::to_underlying(mastery), use));
            waitForCleric(game);
            teachCleric(mm6::SPELL_ARMAGEDDON, CombinedSkillValue(2, mastery));
            pParty->pCharacters[CLERIC].uNumArmageddonCasts = use;
            std::vector<int> actors;
            for (int offset : {0, 200, 400, 600}) {
                const int id = game.spawnMonster(aheadOfParty(1000, offset), static_cast<MonsterId>(76), SPAWN_DUMMY)->id;
                pActors[id].hp = pActors[id].monsterInfo.hp = 1000;
                actors.push_back(id);
            }
            pActors[actors[1]].buffs[ACTOR_BUFF_STONED].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_MASTER, 0, 0, -1);
            pActors[actors[2]].buffs[ACTOR_BUFF_PARALYZED].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_MASTER, 0, 0, -1);
            pActors[actors[3]].monsterInfo.mm6Resistances->magic = 200;
            auto hpTape = actorTapes.hps({actors[0], actors[1], actors[2], actors[3]});
            auto partyHpTape = charTapes.hp(KNIGHT);
            auto mpTape = charTapes.mp(CLERIC);
            auto timerTape = tapes.custom([] { return pParty->armageddon_timer; });
            auto countTape = charTapes.custom(CLERIC, [](const Character &character) { return character.uNumArmageddonCasts; });
            auto rockTape = objectCountTape(tapes, 4070);
            test.startTaping();

            castFromSpellbook(game, mm6::SPELL_ARMAGEDDON);
            for (int frame = 0; frame < 30 && timerTape.back() > 0_ticks; frame++)
                game.tick();

            const bool allowed = use < std::to_underlying(mastery);
            EXPECT_EQ(mpTape.delta(), allowed ? -150 : 0);
            EXPECT_EQ(countTape.delta(), allowed ? 1 : 0);
            EXPECT_EQ(hpTape.back(), allowed ? std::vector<int>({948, 1000, 1000, 1000}) : std::vector<int>({1000, 1000, 1000, 1000}));
            if (allowed) {
                EXPECT_GT(timerTape.max(), 0_ticks);
                EXPECT_EQ(timerTape.back(), 0_ticks);
                EXPECT_LT(partyHpTape.delta(), 0);
                EXPECT_LE(rockTape.max(), 50);
                EXPECT_GT(rockTape.max(), 0);
            } else {
                EXPECT_EQ(timerTape.max(), 0_ticks);
            }
            test.stopTaping();
            for (int id : actors) {
                pActors[id].aiState = Removed;
                pActors[id].buffs[ACTOR_BUFF_STONED].Apply(pParty->GetPlayingTime() + Duration::fromDays(1), MASTERY_MASTER, 0, 0, -1);
            }
        }
    }
}


GAME_TEST(MM6LightDarkSpells, ArmageddonContext) {
    // Armageddon rejects an indoor cast or a second cast while its timer runs, and spares stoned and dead party members.
    for (bool indoors : {false, true}) {
        test.prepareForNextTest();
        startNewGameThroughInput(game);
        if (indoors)
            enterDungeon(game);
        teachCleric(mm6::SPELL_ARMAGEDDON, CombinedSkillValue(2, MASTERY_MASTER));
        Character &otherCaster = pParty->pCharacters[3];
        otherCaster.bHaveSpell[mm6::SPELL_ARMAGEDDON] = true;
        otherCaster.pActiveSkills[SKILL_DARK] = CombinedSkillValue(2, MASTERY_MASTER);
        otherCaster.mana = 200;
        for (Character &character : pParty->pCharacters)
            character.health = 10000;
        pParty->pCharacters[2].conditions.set(CONDITION_PETRIFIED, pParty->GetPlayingTime());
        pParty->pCharacters[KNIGHT].conditions.set(CONDITION_DEAD, pParty->GetPlayingTime());
        auto mpTape = charTapes.mp(CLERIC);
        auto otherMpTape = charTapes.mp(3);
        auto stoneHpTape = charTapes.hp(2);
        auto deadHpTape = charTapes.hp(KNIGHT);
        auto timerTape = tapes.custom([] { return pParty->armageddon_timer; });
        auto otherCountTape = charTapes.custom(3, [](const Character &character) { return character.uNumArmageddonCasts; });
        auto recoveringTape = charTapes.isRecovering(CLERIC);
        test.startTaping();

        castFromSpellbook(game, mm6::SPELL_ARMAGEDDON);
        if (!indoors) {
            ASSERT_GT(timerTape.back(), 0_ticks);
            castFromSpellbook(game, mm6::SPELL_ARMAGEDDON, 3);
            for (int frame = 0; frame < 30 && timerTape.back() > 0_ticks; frame++)
                game.tick();
        }

        EXPECT_EQ(mpTape.delta(), indoors ? 0 : -150);
        EXPECT_EQ(otherMpTape.delta(), 0);
        EXPECT_EQ(otherCountTape.delta(), 0);
        EXPECT_EQ(stoneHpTape.delta(), 0);
        EXPECT_EQ(deadHpTape.delta(), 0);
        EXPECT_EQ(recoveringTape.back(), !indoors);
    }
}


GAME_TEST(MM6LightDarkSpells, GoldenTouchThenPotionPickup) {
    // Consuming an item with Golden Touch left its enchantment target locked, preventing ordinary inventory pickups.
    startNewGameThroughInput(game);
    teachCleric(mm6::SPELL_GOLDEN_TOUCH, CombinedSkillValue(10, MASTERY_MASTER));
    pParty->pCharacters[CLERIC].inventory.clear();
    const Pointi swordCell = pParty->pCharacters[CLERIC].inventory.add(mm6::makeEventItem(17, 1)).geometry().topLeft();
    const Pointi potionCell = pParty->pCharacters[CLERIC].inventory.add(mm6::makeEventItem(17, 164)).geometry().topLeft();
    auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto potionTape = tapes.custom([] {
        int count = 0;
        for (InventoryConstEntry entry : pParty->pCharacters[CLERIC].inventory.entries())
            count += entry->itemId == static_cast<ItemId>(164);
        return count;
    });
    auto goldTape = tapes.gold();
    auto mpTape = charTapes.mp(CLERIC);
    auto screenTape = tapes.screen();
    test.startTaping();

    castFromSpellbook(game, mm6::SPELL_GOLDEN_TOUCH);
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(30, 33) + swordCell * 32);
    for (int frame = 0; frame < 100 && (frame == 0 || screenTape.back() != SCREEN_GAME); frame++)
        game.tick();
    for (int frame = 0; frame < 1000 && pParty->pCharacters[CLERIC].timeToRecovery > 0_ticks; frame++)
        game.tick();
    game.pressAndReleaseKey(characterKey(CLERIC));
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_I);
    game.tick(2); // The key queues the character window for the next frame.
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(30, 33) + potionCell * 32);
    game.tick();

    EXPECT_EQ(goldTape.delta(), 40);
    EXPECT_EQ(mpTape.delta(), -25);
    EXPECT_EQ(heldTape, tape(ITEM_NULL, static_cast<ItemId>(164)));
    EXPECT_EQ(potionTape, tape(1, 0));
    EXPECT_EQ(screenTape.back(), SCREEN_CHARACTERS);
}
