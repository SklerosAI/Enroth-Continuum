#include <algorithm>
#include <utility>

#include "Testing/Game/GameTest.h"

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"

#include "Utility/Math/TrigLut.h"

static void startNewGameThroughInput(EngineController &game) {
    // Each character takes its first three optional skills and up to three points in every attribute, then the party
    // enters the first map. The party is a Knight, a Cleric, a Sorcerer and a Druid with nothing equipped.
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

static int spawnCaster(EngineController &game, int monster) {
    // The monster stands out of melee reach in front of the party and casts its spell whenever it can.
    const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    Actor *caster = game.spawnMonster(pParty->pos + ahead * 1000, static_cast<MonsterId>(monster), SPAWN_STATIONARY);
    caster->monsterInfo.spell1UseChance = 100;
    return caster->id;
}

GAME_TEST(MM6MonsterSpells, ParalyzeHoldsOneCharacter) {
    // The game ended when a Medusa Enchantress cast Paralyze. The spell flies at the party and paralyzes one character
    // without hurting anyone. With fix_monster_paralyze off it does nothing at all, as in MM6.exe.
    for (bool fix : {true, false}) {
        SCOPED_TRACE(fmt::format("fix={}", fix));
        test.prepareForNextTest();
        engine->config->gameplay.FixMonsterParalyze.setValue(fix);
        startNewGameThroughInput(game);
        spawnCaster(game, 101);
        auto spritesTape = tapes.sprites();
        auto paralyzedTape = tapes.custom([] {
            return static_cast<int>(std::ranges::count_if(pParty->pCharacters, [](const Character &character) {
                return character.conditions.has(CONDITION_PARALYZED);
            }));
        });
        auto hpTape = tapes.totalHp();
        test.startTaping();

        game.tick();
        for (int frame = 0; frame < 150 && paralyzedTape.back() == 0; frame++)
            game.tick(); // The enchantress turns to the party and casts, and the spell flies over.

        EXPECT_CONTAINS(spritesTape.flatten(), static_cast<SpriteId>(8080));
        EXPECT_EQ(paralyzedTape, fix ? tape(0, 1) : tape(0));
        EXPECT_EQ(hpTape.delta(), 0);
    }
}

GAME_TEST(MM6MonsterSpells, ToxicCloudHurtsParty) {
    // The game ended when a Corrosive Ooze cast Toxic Cloud. The cloud drifts to the party, hurts a character and
    // bursts.
    startNewGameThroughInput(game);
    spawnCaster(game, 117);
    auto spritesTape = tapes.sprites();
    auto hpTape = tapes.totalHp();
    test.startTaping();

    game.tick();
    for (int frame = 0; frame < 300 && hpTape.delta() == 0; frame++)
        game.tick(); // The ooze turns to the party and casts, and the cloud drifts over.

    auto sprites = spritesTape.flatten();
    EXPECT_CONTAINS(sprites, static_cast<SpriteId>(9010));
    EXPECT_CONTAINS(sprites, static_cast<SpriteId>(9011));
    EXPECT_LT(hpTape.delta(), 0);
}

GAME_TEST(MM6MonsterSpells, LichCastsDispelMagicOnAnUnbuffedParty) {
    // A Lich held its Dispel Magic until the party had a buff and shot lightning instead, by MM7's rule for that spell.
    // MM6 casts a monster's spell whenever its use roll says so, so a Lich that always rolls its spell never shoots.
    startNewGameThroughInput(game);
    const int lich = spawnCaster(game, 94);
    auto stateTape = actorTapes.aiState(lich);
    auto hpTape = tapes.totalHp();
    test.startTaping();

    game.tick(150); // The lich turns to the party and casts a few times.

    EXPECT_CONTAINS(stateTape, AttackingRanged3);
    EXPECT_EQ(hpTape.size(), 1);
}
