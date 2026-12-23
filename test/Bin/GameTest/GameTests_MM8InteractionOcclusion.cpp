#include <algorithm>
#include <array>

#include "Testing/Game/GameTest.h"
#include "MM8ChestTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"

#include "Application/GameConfig.h"
#include "Engine/Engine.h"
#include "Engine/Graphics/Camera.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Resources/LOD.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8MapDecode.h"
#include "Engine/Tables/DecorationTable.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/ObjectTable.h"

#include "Utility/ScopeGuard.h"
#include "Utility/ScopedRollback.h"
#include "Utility/ScopeGuard.h"

static constexpr int kBracadaChestFace = 3152;
static constexpr int kDaggerWoundChestFace = 3391;
static constexpr int kGold = 37;

struct ChestApproach {
    int faceId;
    int chestId;
    Vec3f forward;
    Vec3f sideways;
    float treeDistanceFraction;
    Vec3f treeOffset;
};

static constexpr ChestApproach kBracadaApproach = {kBracadaChestFace, 4, Vec3f(0, 1, 0), Vec3f(1, 0, 0), 0.5f, Vec3f(0, 0, -72)};
static constexpr ChestApproach kDaggerWoundApproach = {kDaggerWoundChestFace, 0, Vec3f(-1, 0, 0), Vec3f(0, 1, 0), 0.25f, Vec3f(0, -60, -656)};

static void startAtBracadaChest(EngineController &game) {
    engine->config->debug.NoActors.setValue(true);
    engine->config->debug.NoMargaret.setValue(true);
    game.startNewGame();
    game.teleportTo(MAP_BRACADA_DESERT, Vec3f(22250, 15028, 1), 90, -32);
}

static void startAtDaggerWoundChest(EngineController &game) {
    engine->config->debug.NoActors.setValue(true);
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    game.teleportTo(engine->_currentLoadedMapId, Vec3f(-19212, 4872, 564), 180, -15);
}

static Vec3f cameraPosition() {
    return Vec3f(pCamera3D->vCameraPos.x, pCamera3D->vCameraPos.y, pCamera3D->vCameraPos.z);
}

static Vec3f onGround(Vec3f position) {
    position.z = pOutdoor->pTerrain.heightByPos(position) + 1;
    return position;
}

static int placeGold(Vec3f position) {
    const ItemId id = engine->gameTitle() == GameTitle::MM8 ? static_cast<ItemId>(188) : ITEM_GOLD_SMALL;
    SpriteObject pile;
    pile.spriteId = pItemTable->items[id].spriteId;
    pile.uObjectDescID = pObjectTable->ObjectIDByItemID(pile.spriteId);
    pile.vPosition = onGround(position);
    pile.containing_item = Item(id);
    pile.containing_item.goldAmount = kGold;
    return pile.Create(0, 0, 0, 0);
}

static void placeWallInFrontOfChest(const ChestApproach &approach) {
    // The panel shares the chest's model and masks it without extending across the path to the gold.
    BLVFace wall = pOutdoor->faces[approach.faceId];
    const Vec3f center = (cameraPosition() + wall.boundingBox.center()) * 0.5f;
    const Vec3f side = approach.sideways * 50;
    const Vec3f up(0, 0, 64);
    const std::array corners = {center - side - up, center - side + up, center + side + up, center + side - up};
    wall.vertexIds.clear();
    for (const Vec3f &corner : corners) {
        wall.vertexIds.push_back(pOutdoor->vertices.size());
        pOutdoor->vertices.push_back(corner);
    }
    wall.facePlane = {-approach.forward, dot(approach.forward, center)};
    wall.zCalc.init(wall.facePlane);
    wall.boundingBox = BBoxf::cubic(center, 65);
    wall.attributes = FACE_ETHEREAL | (approach.forward.x ? FACE_YZ_PLANE : FACE_XZ_PLANE);
    wall.polygonType = POLYGON_VerticalWall;
    wall.eventId = 0;
    wall.faceId = pOutdoor->faces.size();
    auto model = std::ranges::find_if(pOutdoor->pBModels, [&](const BSPModel &candidate) {
        return std::ranges::contains(candidate.faces, approach.faceId);
    });
    ASSERT_NE(model, pOutdoor->pBModels.end());
    model->faces.push_back(wall.faceId);
    pOutdoor->faces.push_back(wall);
}

static void spacePicksUpGoldBesideTheWall(EngineController &game, TestController &test, CommonTapeRecorder &tapes, const ChestApproach &approach, bool fixed) {
    game.pointMouseAtFace(approach.faceId);
    const int pile = placeGold(cameraPosition() + approach.forward * 225 + approach.sideways * 125);
    ASSERT_GE(pile, 0);
    ASSERT_NO_FATAL_FAILURE(placeWallInFrontOfChest(approach));
    auto gold = tapes.gold();
    auto screen = tapes.screen();
    auto chest = tapes.custom(chestWindow);
    auto remaining = tapes.custom([pile] { return pSpriteObjects[pile].uObjectDescID != 0; });
    test.startTaping();
    game.tick();
    pressSpace(game);
    test.stopTaping();
    EXPECT_EQ(gold.delta(), fixed ? kGold : 0);
    EXPECT_EQ(screen, tape(SCREEN_GAME));
    EXPECT_EQ(chest, tape(-1));
    EXPECT_EQ(remaining, fixed ? tape(true, false) : tape(true));
}

static void useChestThroughScenery(EngineController &game, TestController &test, CommonTapeRecorder &tapes, const ChestApproach &approach, bool fixed) {
    game.pointMouseAtFace(approach.faceId);
    const Vec3f center = pOutdoor->faces[approach.faceId].boundingBox.center();
    LevelDecoration tree;
    tree.uDecorationDescID = pDecorationTable->decorationId("tree01");
    ASSERT_NE(tree.uDecorationDescID, DECORATION_NULL);
    ASSERT_FALSE(tree.IsInteractive());
    // The canopy covers the other usable facets of the same chest as well as the one under the cursor.
    const Vec3f camera = cameraPosition();
    tree.vPosition = camera + (center - camera) * approach.treeDistanceFraction + approach.treeOffset;
    tree.uCog = 1;
    const Pid treePid = Pid::decoration(pLevelDecorations.size());
    pLevelDecorations.push_back(tree);

    auto chest = tapes.custom(chestWindow);
    auto screen = tapes.screen();
    auto pointed = tapes.custom([] { return current_screen_type == SCREEN_GAME ? engine->PickMouseForTargeting().pid : Pid(); });
    test.startTaping();
    game.tick();
    ASSERT_EQ(pointed.front(), treePid);
    pressSpace(game);
    ASSERT_EQ(chest.back(), fixed ? approach.chestId : -1);
    game.goToGame();
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(2); // The viewport message is processed on the next frame.
    test.stopTaping();
    EXPECT_EQ(chest, fixed ? tape(-1, approach.chestId, -1, approach.chestId) : tape(-1));
    EXPECT_EQ(screen, fixed ? tape(SCREEN_GAME, SCREEN_CHEST, SCREEN_GAME, SCREEN_CHEST) : tape(SCREEN_GAME));
}

static OutdoorTerrain daggerWoundWithRidge() {
    OutdoorLocation_MM8 map;
    decodeMM8OutdoorBase(pGames_LOD->read("out01.odm"), &map);
    const Pointi crest(60, 63);
    map.heightMap[crest.y * 128 + crest.x] += 40;
    OutdoorTerrain terrain;
    reconstruct(map, &terrain, GameTitle::MM8);
    return terrain;
}

static void useGoldPileBehindRidge(EngineController &game, TestController &test, CommonTapeRecorder &tapes, Vec3f position) {
    for (bool useSpace : {true, false}) {
        SCOPED_TRACE(useSpace);
        ASSERT_EQ(current_screen_type, SCREEN_GAME);
        const int pile = placeGold(position);
        ASSERT_GE(pile, 0);
        if (!useSpace)
            game.pointMouseAtSprite(pile);
        auto gold = tapes.gold();
        auto screen = tapes.screen();
        auto remaining = tapes.custom([pile] { return pSpriteObjects[pile].uObjectDescID != 0; });
        test.startTaping();
        game.tick();
        if (useSpace) {
            pressSpace(game);
        } else {
            game.pressAndReleaseButton(BUTTON_LEFT);
            game.tick(2); // The viewport message is processed on the next frame.
        }
        test.stopTaping();
        ASSERT_EQ(screen, tape(SCREEN_GAME));
        EXPECT_EQ(gold.delta(), kGold);
        EXPECT_EQ(remaining, tape(true, false));
    }
}

GAME_TEST(MM7FaceReach, SpacePicksUpGoldBesideAWall) {
    // A wall in front of a chest took Space away from a reachable gold pile beside it.
    startAtBracadaChest(game);
    spacePicksUpGoldBesideTheWall(game, test, tapes, kBracadaApproach, true);
}

GAME_TEST(MM8InteractionOcclusion, SpacePicksUpGoldBesideAWall) {
    // A wall in front of a chest took Space away from a reachable gold pile beside it.
    auto &fix = engine->config->gameplay.FixSpaceWallCandidates;
    const bool initial = fix.value();
    ScopeGuard restore([&] { fix.setValue(initial); });
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        fix.setValue(fixed);
        ASSERT_NO_FATAL_FAILURE(startAtDaggerWoundChest(game));
        spacePicksUpGoldBesideTheWall(game, test, tapes, kDaggerWoundApproach, fixed);
    }
}

GAME_TEST(MM7FaceReach, SceneryLetsSpaceAndClicksUseAChest) {
    // A tree in front of a chest could swallow the input meant for the chest.
    startAtBracadaChest(game);
    useChestThroughScenery(game, test, tapes, kBracadaApproach, true);
}

GAME_TEST(MM8InteractionOcclusion, SceneryLetsSpaceAndClicksUseAChest) {
    // A tree in front of a chest could swallow the input meant for the chest.
    auto &obstruction = engine->config->gameplay.FixDecorationInteractionObstruction;
    const bool initial = obstruction.value();
    MM_AT_SCOPE_EXIT(obstruction.setValue(initial));
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        obstruction.setValue(fixed);
        ASSERT_NO_FATAL_FAILURE(startAtDaggerWoundChest(game));
        ASSERT_NO_FATAL_FAILURE(useChestThroughScenery(game, test, tapes, kDaggerWoundApproach, fixed));
    }
}

GAME_TEST(MM7FaceReach, GoldPileBehindDuneKeepsItsReach) {
    // Space and a click can pick up a gold pile within reach on the far side of the dune.
    startAtBracadaChest(game);
    const Vec3f stand = onGround(Vec3f(22096, 15108, 0));
    const Vec3f pile = onGround(Vec3f(21824, 14836, 0));
    game.teleportTo(MAP_BRACADA_DESERT, stand, 225, -19);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(pParty->pos, stand);
    const Vec3f pileCenter = pile + Vec3f(0, 0, 16);
    const Vec3f sightline = (cameraPosition() * 3 + pileCenter * 5) / 8;
    ASSERT_GT(pOutdoor->pTerrain.heightByPos(sightline), sightline.z);
    const float depth = pCamera3D->ViewTransform(&pileCenter).x;
    ASSERT_LT(depth, engine->config->gameplay.KeyboardInteractionDepth.value());
    ASSERT_LT(depth, engine->config->gameplay.MouseInteractionDepth.value());
    useGoldPileBehindRidge(game, test, tapes, pile);
}

GAME_TEST(MM8InteractionOcclusion, GoldPileBehindRidgeKeepsItsReach) {
    // Space and a click can pick up a gold pile within reach on the far side of the ridge.
    ASSERT_NO_FATAL_FAILURE(startAtDaggerWoundChest(game));
    const ScopedRollback ridge(&pOutdoor->pTerrain, daggerWoundWithRidge());
    game.teleportTo(engine->_currentLoadedMapId, onGround(Vec3f(-2593, 912, 0)), 23, -21);
    const Vec3f pile = onGround(Vec3f(-2243, 1062, 0));
    const Vec3f sightline = (cameraPosition() * 5 + (pile + Vec3f(0, 0, 16)) * 3) / 8;
    ASSERT_GT(pOutdoor->pTerrain.heightByPos(sightline), sightline.z);
    useGoldPileBehindRidge(game, test, tapes, pile);
}
