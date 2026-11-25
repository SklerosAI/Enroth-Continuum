#include <algorithm>
#include <functional>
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

#include "Utility/Math/TrigLut.h"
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

static TestTape<Duration> buffDurationTape(CommonTapeRecorder &tapes, std::function<const SpellBuff &()> buff) {
    // Queued casts apply before the frame advances the clock.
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


static TestTape<int> objectCountTape(CommonTapeRecorder &tapes, int objectId) {
    return tapes.custom([objectId] {
        int count = 0;
        for (const SpriteObject &sprite : pSpriteObjects)
            count += sprite.uObjectDescID && std::to_underlying(sprite.spriteId) == objectId;
        return count;
    });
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
