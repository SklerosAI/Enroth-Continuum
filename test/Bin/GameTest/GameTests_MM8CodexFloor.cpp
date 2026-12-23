#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <string>
#include <string_view>
#include <tuple>

#include "Testing/Game/GameTest.h"
#include "MM8ArrivalTestHelpers.h"
#include "MM8DungeonFaceTestHelpers.h"
#include "MM8FortuneTestHelpers.h"
#include "MM8RecoveryTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Application/GameConfig.h"
#include "Engine/Data/TileData.h"
#include "Engine/Engine.h"
#include "Engine/Graphics/BSPModel.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Lighting.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/OutdoorTerrain.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Party.h"
#include "Engine/Spells/MM8RacialSpells.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/mm7_data.h"
#include "Utility/Exception.h"

static void arriveAtMapCenter(EngineController &game, std::string_view map) {
    game.teleportTo(pMapTable->GetMapInfo(map), Vec3f(0, 0, 0), 0);
    landOnArrivalFloor(game);
}

static Vec3f flatLiquidFloor(bool burning) {
    // A model-free, level three-by-three liquid patch isolates the party's terrain floor.
    for (int y = 12; y < 115; ++y) {
        for (int x = 12; x < 115; ++x) {
            const float height = pOutdoor->pTerrain.heightByGrid({x, y});
            bool flat = true;
            for (int dy = -1; dy <= 2; ++dy) {
                for (int dx = -1; dx <= 2; ++dx) {
                    const auto flags = pOutdoor->pTerrain.tileDataByGrid({x + dx, y + dy}).flags;
                    flat = flat && pOutdoor->pTerrain.heightByGrid({x + dx, y + dy}) == height &&
                        static_cast<bool>(flags & TILE_WATER) && static_cast<bool>(flags & TILE_BURN) == burning;
                }
            }
            if (!flat)
                continue;
            const Vec2i corner = gridToWorld({x, y});
            const Vec3f pos(corner.x + 256, corner.y - 256, height + 1);
            if (std::abs(pos.x) > maxPartyAxisDistance - 512 || std::abs(pos.y) > maxPartyAxisDistance - 512)
                continue;
            const bool model = std::ranges::any_of(pOutdoor->pBModels, [&](const BSPModel &entry) {
                return entry.boundingBox.x1 - 512 <= pos.x && pos.x <= entry.boundingBox.x2 + 512 &&
                    entry.boundingBox.y1 - 512 <= pos.y && pos.y <= entry.boundingBox.y2 + 512;
            });
            const bool decoration = std::ranges::any_of(pLevelDecorations, [&](const LevelDecoration &entry) {
                return std::abs(entry.vPosition.x - pos.x) < 512 && std::abs(entry.vPosition.y - pos.y) < 512;
            });
            if (!model && !decoration)
                return pos;
        }
    }
    throw Exception("No unobstructed flat liquid patch for the floor fixture");
}

static void waitForLiquidFloor(EngineController &game, float expected) {
    for (int frame = 0; frame < 40 && std::abs(pParty->pos.z - expected) > 0.01f; ++frame)
        game.tick(); // The party falls to the liquid floor or rises under Levitate.
}

GAME_TEST(MM8CodexFloor, NativeOutdoorGlimpseKeepsWestNorthTenCellEdge) {
    // The native outdoor glimpse reaches ten cells west and north, and only nine east and south.
    engine->config->debug.NoActors.setValue(true);
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    static constexpr std::array<Pointi, 4> directions = {{{1, 0}, {-1, 0}, {0, 1}, {0, -1}}};
    static constexpr std::array<int, 3> distances = {7, 10, 11};
    auto ring = tapes.custom([] {
        const Pointi party = worldToGrid(pParty->pos) - Pointi(20, 20);
        std::array<int, directions.size() * distances.size()> result = {};
        for (size_t i = 0; i < result.size(); ++i) {
            const Pointi cell = party + directions[i / distances.size()] * distances[i % distances.size()];
            result[i] = pOutdoor->IsMapCellFullyRevealed(cell.x, cell.y) ? 2 :
                pOutdoor->IsMapCellPartiallyRevealed(cell.x, cell.y) ? 1 : 0;
        }
        return result;
    });
    test.startTaping();
    game.tick();
    EXPECT_EQ(ring, tape(std::array{2, 0, 0, 2, 1, 0, 2, 0, 0, 2, 1, 0}));
}

GAME_TEST(MM8CodexFloor, DISABLED_CaptureNativeLightingAndMap) {
    // Review the island map, the temple party light and its eight switched braziers.
    ASSERT_FALSE(window->isVisible());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *path = std::getenv("MM8_SYSTEMS_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));
    const std::string base = std::string(path).substr(0, std::string_view(path).size() - 4);
    const auto capture = [&](std::string_view suffix) {
        writeOffscreenCapture(fmt::format("{}-{}.png", base, suffix).c_str(), drawOffscreenGameFrame(game, true));
    };
    engine->config->debug.NoActors.setValue(true);
    ASSERT_NO_FATAL_FAILURE(mm8_recovery_test::create(game));
    engine->config->debug.NoDamage.setValue(true);
    ASSERT_NO_FATAL_FAILURE(mm8_recovery_test::spellFixture());
    game.pressAndReleaseKey(PlatformKey::KEY_M);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_BOOKS);
    capture("map-glimpse");
    EXPECT_EQ(current_screen_type, SCREEN_BOOKS);
    game.goToGame();
    walkThroughTempleDoor(game, pMapTable->GetMapInfo("d05.blv"));
    capture("party-light");
    ASSERT_NO_FATAL_FAILURE(mm8_recovery_test::torch(game));
    capture("torch-light");
    useEventFace(game, 63, [] { return engine->_persistentVariables.mapVars[10] == 1; });
    ASSERT_EQ(litSectorLights(std::array{11}).size(), 8u);
    capture("braziers-lit");
}

GAME_TEST(MM8CodexFloor, FlatSeaAndBurningTerrainUseTheNativePartyFloorWithAnOffControl) {
    // The party stood at the unadjusted terrain height instead of wading below flat water and lava.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    engine->config->debug.NoActors.setValue(true);
    engine->config->debug.NoDamage.setValue(true); // Explicit damage protection while the position fixture settles.
    int row = -1;
    float terrain = 0;
    auto positions = tapes.custom([&] { return std::pair(row, static_cast<int>(pParty->pos.z - terrain)); });
    auto hp = charTapes.hp(0);
    auto mana = charTapes.mp(0);
    test.startTaping();
    game.tick();
    for (bool burning : {false, true}) {
        row = -1;
        arriveAtMapCenter(game, burning ? "out04.odm" : "out01.odm");
        const Vec3f placement = flatLiquidFloor(burning);
        terrain = placement.z - 1;
        for (bool fixed : {false, true}) {
            engine->config->gameplay.FixMM8OutdoorLiquidFloor.setValue(fixed);
            game.teleportTo(engine->_currentLoadedMapId, placement, 0);
            row = static_cast<int>(burning) * 2 + static_cast<int>(fixed);
            game.tick();
            game.pressAndReleaseKey(PlatformKey::KEY_UP);
            game.tick();
            waitForLiquidFloor(game, terrain + (fixed ? -59 : 1));
            row = -1;
        }
    }
    test.stopTaping();
    const std::array expected = {1, -59, 1, -59};
    for (int index = 0; index < std::ssize(expected); ++index) {
        const auto values = positions.filter([index](const auto &entry) { return entry.first == index; });
        ASSERT_FALSE(values.empty());
        EXPECT_EQ(values.back().second, expected[index]);
    }
    EXPECT_EQ(hp, tape(hp.front()));
    EXPECT_EQ(mana, tape(mana.front()));
}

GAME_TEST(MM8CodexFloor, WaterWalkHonorsOnlyTheInitialNonBurningWaterProbe) {
    // Water Walk's initial floor stays at the surface, while collision probes retain the native liquid floor.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, CLASS_MM8_NECROMANCER));
    engine->config->debug.NoActors.setValue(true);
    auto &hero = pParty->pCharacters[0];
    hero.setSkillValue(SKILL_WATER, CombinedSkillValue(1, MASTERY_NOVICE));
    hero.setSpellKnown(SPELL_WATER_WATER_WALK);
    hero.mana = 100;
    int row = -1;
    float terrain = 0;
    auto waterWalk = tapes.custom([] { return pParty->WaterWalkActive(); });
    auto mana = charTapes.mp(0);
    auto hp = charTapes.hp(0);
    auto probes = tapes.custom([&] {
        if (row < 0)
            return std::tuple(-1, 0, 0, 0);
        bool water = false;
        int face = -1;
        const int initial = ODM_GetPartyFloorLevel(pParty->pos, &water, &face, pParty->WaterWalkActive()) - terrain;
        const int collision = ODM_GetPartyFloorLevel(pParty->pos, &water, &face) - terrain;
        return std::tuple(row, initial, collision, static_cast<int>(pParty->pos.z - terrain));
    });
    test.startTaping();
    game.tick();
    game.castSpell(0, SPELL_WATER_WATER_WALK);
    game.tick();
    ASSERT_TRUE(pParty->WaterWalkActive());
    for (bool burning : {false, true}) {
        row = -1;
        arriveAtMapCenter(game, burning ? "out04.odm" : "out01.odm");
        const Vec3f placement = flatLiquidFloor(burning);
        terrain = placement.z - 1;
        for (bool fixed : {false, true}) {
            engine->config->gameplay.FixMM8OutdoorLiquidFloor.setValue(fixed);
            game.teleportTo(engine->_currentLoadedMapId, placement, 0);
            row = static_cast<int>(burning) * 2 + static_cast<int>(fixed);
            game.tick();
            game.pressAndReleaseKey(PlatformKey::KEY_UP);
            game.tick();
            waitForLiquidFloor(game, terrain + (fixed && burning ? -59 : 1));
            row = -1;
        }
    }
    test.stopTaping();
    const std::array expected = {std::tuple(0, 0, 1), std::tuple(0, -60, 1), std::tuple(0, 0, 1), std::tuple(-60, -60, -59)};
    for (int index = 0; index < std::ssize(expected); ++index) {
        const auto values = probes.filter([index](const auto &entry) { return std::get<0>(entry) == index; });
        ASSERT_FALSE(values.empty());
        const auto last = values.back();
        EXPECT_EQ(std::tuple(std::get<1>(last), std::get<2>(last), std::get<3>(last)), expected[index]);
    }
    EXPECT_EQ(waterWalk, tape(false, true));
    EXPECT_EQ(mana.front(), 100);
    EXPECT_LT(mana.delta(), 0);
    EXPECT_EQ(mana.size(), 2);
    EXPECT_EQ(hp, tape(hp.front()));
}

GAME_TEST(MM8CodexFloor, LearnedLevitateRaisesTheActualFloorOverFlatSeaAndLava) {
    // Levitate crossed liquid but left the party on the raw floor instead of its native raised floor.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, CLASS_MM8_VAMPIRE));
    engine->config->debug.NoActors.setValue(true);
    auto &hero = pParty->pCharacters[0];
    hero.setSkillValue(SKILL_VAMPIRE_ABILITY, CombinedSkillValue(2, MASTERY_EXPERT));
    hero.setSpellKnown(SPELL_VAMPIRE_LEVITATE);
    hero.mana = 100;
    int row = -1;
    float terrain = 0;
    auto levitates = tapes.custom([] { return mm8::partyLevitates(); });
    auto mana = charTapes.mp(0);
    auto levels = tapes.custom([&] { return std::pair(row, static_cast<int>(pParty->pos.z - terrain)); });
    auto hp = charTapes.hp(0);
    test.startTaping();
    game.tick();
    game.castSpell(0, SPELL_VAMPIRE_LEVITATE);
    game.tick();
    ASSERT_TRUE(mm8::partyLevitates());
    for (bool burning : {false, true}) {
        row = -1;
        arriveAtMapCenter(game, burning ? "out04.odm" : "out01.odm");
        const Vec3f placement = flatLiquidFloor(burning);
        terrain = placement.z - 1;
        for (bool fixed : {false, true}) {
            engine->config->gameplay.FixMM8OutdoorLiquidFloor.setValue(fixed);
            game.teleportTo(engine->_currentLoadedMapId, placement, 0);
            row = static_cast<int>(burning) * 2 + static_cast<int>(fixed);
            game.tick();
            game.pressAndReleaseKey(PlatformKey::KEY_UP);
            game.tick();
            waitForLiquidFloor(game, terrain + (fixed ? 21 : 1));
            row = -1;
        }
    }
    test.stopTaping();
    const std::array expected = {1, 21, 1, 21};
    for (int index = 0; index < std::ssize(expected); ++index) {
        const auto values = levels.filter([index](const auto &entry) { return entry.first == index; });
        ASSERT_FALSE(values.empty());
        EXPECT_EQ(values.back().second, expected[index]);
    }
    EXPECT_EQ(levitates, tape(false, true));
    EXPECT_EQ(mana.front(), 100);
    EXPECT_LT(mana.delta(), 0);
    EXPECT_EQ(mana.size(), 2);
    EXPECT_EQ(hp, tape(hp.front()));
}

GAME_TEST(MM8CodexFloor, DISABLED_CaptureLiquidPartyFloor) {
    // Review the native wading height and the actual lift supplied by learned Levitate.
    ASSERT_FALSE(window->isVisible());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *path = std::getenv("MM8_SYSTEMS_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));
    const std::string base = std::string(path).substr(0, std::string_view(path).size() - 4);
    const auto capture = [&](std::string_view suffix) {
        writeOffscreenCapture(fmt::format("{}-{}.png", base, suffix).c_str(), drawOffscreenGameFrame(game));
    };
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, CLASS_MM8_VAMPIRE));
    engine->config->debug.NoActors.setValue(true);
    auto &hero = pParty->pCharacters[0];
    hero.setSkillValue(SKILL_VAMPIRE_ABILITY, CombinedSkillValue(2, MASTERY_EXPERT));
    hero.setSpellKnown(SPELL_VAMPIRE_LEVITATE);
    hero.mana = 100;
    Vec3f placement = flatLiquidFloor(false);
    game.teleportTo(engine->_currentLoadedMapId, placement, 0);
    game.tick();
    waitForLiquidFloor(game, placement.z - 60);
    capture("sea-wading");
    game.castSpell(0, SPELL_VAMPIRE_LEVITATE);
    game.tick();
    waitForLiquidFloor(game, placement.z + 20);
    capture("sea-levitate");
    arriveAtMapCenter(game, "out04.odm");
    placement = flatLiquidFloor(true);
    game.teleportTo(engine->_currentLoadedMapId, placement, 0);
    game.tick();
    waitForLiquidFloor(game, placement.z + 20);
    capture("lava-levitate");
}
