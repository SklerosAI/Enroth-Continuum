#include <fmt/format.h>

#include <array>
#include <string>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "Engine/Graphics/Indoor.h"
#include "GUI/GUIWindow.h"

#include "Engine/MapEnums.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Party.h"

#include "Utility/Exception.h"

#include "MM7CombatHarness.h"
#include "MM7GameplayHarness.h"

namespace {

void toughenPartyForMelee() {
    for (Character &character : pParty->pCharacters) {
        character._stats[ATTRIBUTE_SPEED] = 200;
        character._stats[ATTRIBUTE_ENDURANCE] = 200;
        character.uLevel = 200;
        character.sResBodyBase = 1000;
        character._melee_dmg_bonus = 100;
        character.health = character.GetMaxHealth();
    }
}

bool approachActorForMelee(EngineController &game, MapId map, int actorId) {
    for (const auto &[offset, yaw] : std::array{
             std::pair{Vec3f(0, -250, 0), 90}, std::pair{Vec3f(-250, 0, 0), 0},
             std::pair{Vec3f(0, 250, 0), 270}, std::pair{Vec3f(250, 0, 0), 180}}) {
        for (int pitch : {-20, 0, 20}) {
            game.teleportTo(map, pActors[actorId].pos + offset, yaw, pitch);
            try {
                game.pointMouseAtActor(actorId);
                return true;
            } catch (const Exception &) {
            }
        }
    }
    return false;
}

float horizontalDistance(const Vec3f &left, const Vec3f &right) {
    return (left - right).xy().length();
}

} // namespace

GAME_TEST(MM7CombatHarness, WineCellarAttackInputDamagesAndKillsTarget) {
    game.startNewGame();
    toughenPartyForMelee();
    pParty->_questBits.set(QBIT_WINE_CELLAR_ACTIVE);
    game.teleportTo(MAP_WINE_CELLAR, Vec3f(601, -512, 1), 0);

    ASSERT_FALSE(pActors.empty());
    ASSERT_EQ(pActors[0].monsterInfo.id, MONSTER_VAMPIRE_C);
    ASSERT_EQ(pActors[0].uniqueNameIndex, 5);
    ASSERT_EQ(pActors[0].aiState, Standing);
    ASSERT_GT(pActors[0].hp, 0);
    ASSERT_GE(pActors.size(), 3u);
    EXPECT_EQ(pActors[1].aiState, Disabled); // Only the authored actor-zero quest target is activated.
    EXPECT_EQ(pActors[2].aiState, Disabled);

    mm7::testing::CombatResult result = mm7::testing::fightActorWithAttackInput(
        game, 0, [&] { return approachActorForMelee(game, MAP_WINE_CELLAR, 0); },
        400, 5, 5);
    const std::string diagnostics = mm7::testing::describeCombatResult(result);

    EXPECT_TRUE(result.targetAcquired) << diagnostics;
    EXPECT_FALSE(result.targetingFailed) << diagnostics;
    EXPECT_TRUE(result.observedHpDecrease) << diagnostics;
    EXPECT_TRUE(result.reachedTerminalDeath) << diagnostics;
    EXPECT_TRUE(result.reachedDeadState) << diagnostics;
    EXPECT_EQ(result.gameTitle, GameTitle::MM7) << diagnostics;
    EXPECT_EQ(result.initialMap, MAP_WINE_CELLAR) << diagnostics;
    EXPECT_EQ(result.finalMap, MAP_WINE_CELLAR) << diagnostics;
    EXPECT_EQ(result.initialScreen, SCREEN_GAME) << diagnostics;
    EXPECT_EQ(result.finalScreen, SCREEN_GAME) << diagnostics;
}

GAME_TEST(MM7CombatHarness, CompletedWineCellarTargetStaysDisabled) {
    for (QuestBit blocker : {QBIT_WINE_CELLAR_VAMPIRE_KILLED, QBIT_WINE_CELLAR_FINISHED}) {
        SCOPED_TRACE(fmt::format("blocker={}", std::to_underlying(blocker)));
        test.prepareForNextTest();
        game.startNewGame();
        pParty->_questBits.set(QBIT_WINE_CELLAR_ACTIVE);
        pParty->_questBits.set(blocker);
        game.teleportTo(MAP_WINE_CELLAR, Vec3f(601, -512, 1), 0);

        ASSERT_FALSE(pActors.empty());
        ASSERT_EQ(pActors[0].uniqueNameIndex, 5);
        EXPECT_EQ(pActors[0].aiState, Disabled);
        EXPECT_TRUE(pActors[0].attributes & ACTOR_UNKNOW11);
    }
}

GAME_TEST(MM7GameplayHarness, MovementAndCombatComposeWithoutTeleport) {
    game.startNewGame();
    toughenPartyForMelee();
    for (Character &character : pParty->pCharacters) {
        character.sResFireBase = 1000;
        character.sResAirBase = 1000;
        character.sResWaterBase = 1000;
        character.sResEarthBase = 1000;
        character.sResPhysicalBase = 1000;
        character.sResMagicBase = 1000;
        character.sResSpiritBase = 1000;
        character.sResMindBase = 1000;
        character.sResLightBase = 1000;
        character.sResDarkBase = 1000;
        character.health = 100000;
    }
    pParty->_questBits.set(QBIT_WINE_CELLAR_ACTIVE);
    game.teleportTo(MAP_WINE_CELLAR, Vec3f(601, -512, 1), 0);

    ASSERT_FALSE(pActors.empty());
    ASSERT_EQ(pActors[0].uniqueNameIndex, 5);
    ASSERT_EQ(pActors[0].aiState, Standing);
    ASSERT_TRUE(approachActorForMelee(game, MAP_WINE_CELLAR, 0));

    // Setup teleporting ends here. The measured approach and fight below use input only.
    const float initialDistance = horizontalDistance(pParty->pos, pActors[0].pos);
    mm7::testing::MM7MovementResult movement = mm7::testing::driveMovementInput(game, {
        .key = PlatformKey::KEY_UP,
        .heldTicks = 8,
        .minimumHorizontalDistance = 15,
    });
    const float postMovementDistance = horizontalDistance(pParty->pos, pActors[0].pos);

    mm7::testing::CombatResult combat = mm7::testing::fightActorWithAttackInput(
        game, 0, [&] {
            try {
                game.pointMouseAtActor(0);
                return true;
            } catch (const Exception &) {
                return false;
            }
        }, 400, 1, 5);
    const float finalDistance = horizontalDistance(pParty->pos, pActors[0].pos);
    const std::string diagnostics = fmt::format(
        "distance={:.1f}->{:.1f}->{:.1f}; movement=[{}]; combat=[{}]",
        initialDistance, postMovementDistance, finalDistance, movement.diagnostic(),
        mm7::testing::describeCombatResult(combat));

    EXPECT_TRUE(movement.pressPosted) << diagnostics;
    EXPECT_TRUE(movement.releasePosted) << diagnostics;
    EXPECT_TRUE(movement.releaseProcessed) << diagnostics;
    EXPECT_LT(postMovementDistance, initialDistance) << diagnostics;
    EXPECT_EQ(movement.startMap, MAP_WINE_CELLAR) << diagnostics;
    EXPECT_EQ(movement.endMap, MAP_WINE_CELLAR) << diagnostics;
    EXPECT_TRUE(combat.targetAcquired) << diagnostics;
    EXPECT_FALSE(combat.targetingFailed) << diagnostics;
    EXPECT_TRUE(combat.observedHpDecrease) << diagnostics;
    EXPECT_TRUE(combat.reachedTerminalDeath) << diagnostics;
    EXPECT_TRUE(combat.reachedDeadState) << diagnostics;
    EXPECT_EQ(combat.gameTitle, GameTitle::MM7) << diagnostics;
    EXPECT_EQ(combat.initialMap, MAP_WINE_CELLAR) << diagnostics;
    EXPECT_EQ(combat.finalMap, MAP_WINE_CELLAR) << diagnostics;
    EXPECT_EQ(combat.initialScreen, SCREEN_GAME) << diagnostics;
    EXPECT_EQ(combat.finalScreen, SCREEN_GAME) << diagnostics;
}

GAME_TEST(MM7CombatHarness, WineCellarProbe) {
    // Throwaway probe.
    game.startNewGame();
    pParty->_questBits.set(QBIT_WINE_CELLAR_ACTIVE);
    game.teleportTo(MAP_WINE_CELLAR, Vec3f(601, -512, 1), 0);
    fmt::println("PROBE map={} file={} level={} party=({}, {}, {}) actors={}", std::to_underlying(engine->_currentLoadedMapId), engine->_indoor ? engine->_indoor->filename : std::string("-"),
                 std::to_underlying(uCurrentlyLoadedLevelType), pParty->pos.x, pParty->pos.y, pParty->pos.z, pActors.size());
    for (size_t i = 0; i < std::min<size_t>(pActors.size(), 6); i++)
        fmt::println("PROBE actor{} m{} u{} st{} pos=({}, {}, {}) sector={}", i, std::to_underlying(pActors[i].monsterInfo.id), pActors[i].uniqueNameIndex,
                     std::to_underlying(pActors[i].aiState), pActors[i].pos.x, pActors[i].pos.y, pActors[i].pos.z, pActors[i].sectorId);
    toughenPartyForMelee();
    auto dump = [](const char *what, int n) {
        fmt::println("PROBE {} {} map={} level={} screen={} party=({:.0f}, {:.0f}, {:.0f}) a0=({:.0f}, {:.0f}, {:.0f}) hp={} st={}", what, n,
                     std::to_underlying(engine->_currentLoadedMapId), std::to_underlying(uCurrentlyLoadedLevelType), std::to_underlying(current_screen_type),
                     pParty->pos.x, pParty->pos.y, pParty->pos.z, pActors[0].pos.x, pActors[0].pos.y, pActors[0].pos.z, pActors[0].hp, std::to_underlying(pActors[0].aiState));
    };
    for (int attack = 0; attack < 400 && !pActors[0].IsNotAlive(); attack++) {
        if (attack % 5 == 0) {
            if (attack % 50 == 0)
                dump("before-approach", attack);
            bool ok = approachActorForMelee(game, MAP_WINE_CELLAR, 0);
            dump(ok ? "approached" : "approach-failed", attack);
        }
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick(5);
        if (attack >= 40 && attack <= 70) {
            dump("attacked", attack);
            for (int c = 0; c < 4; c++)
                fmt::println("PROBE   c{} sex{} hp={}/{} cond={} ac={}", c, std::to_underlying(pParty->pCharacters[c].uSex), pParty->pCharacters[c].health,
                             pParty->pCharacters[c].GetMaxHealth(), std::to_underlying(pParty->pCharacters[c].GetMajorConditionIdx()), pParty->pCharacters[c].GetActualAC());
            for (size_t i = 0; i < pActors.size(); i++)
                if (pActors[i].aiState == AttackingMelee || pActors[i].aiState == AttackingRanged1 || pActors[i].aiState == AttackingRanged2)
                    fmt::println("PROBE   attacker{} m{}", i, std::to_underlying(pActors[i].monsterInfo.id));
        }
    }
}
