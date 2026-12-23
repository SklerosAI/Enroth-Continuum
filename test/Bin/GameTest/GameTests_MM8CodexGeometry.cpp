#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <span>
#include <string>

#include "Testing/Game/GameTest.h"
#include "MM8ChestTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"

#include "Application/GameConfig.h"
#include "Engine/Graphics/BspRenderer.h"
#include "Engine/Graphics/RenderEntities.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/Objects/Actor.h"
#include "Io/Mouse.h"

#include "Utility/ScopeGuard.h"
#include "Utility/ScopedRollback.h"

struct ActorQuadSample {
    bool finite;
    float width;
    float height;
    Pointi center;

    friend bool operator==(const ActorQuadSample &, const ActorQuadSample &) = default;
};

static std::optional<ActorQuadSample> actorQuad(int actorId) {
    for (unsigned i = 0; i < render->uNumBillboardsToDraw; ++i) {
        const auto &quad = render->pBillboardRenderListD3D[i];
        const int parent = quad.sParentBillboardID;
        if (parent < 0 || parent >= uNumBillboardsToDraw || pBillboardRenderList[parent].object_pid != Pid::actor(actorId))
            continue;
        const bool finite = std::ranges::all_of(quad.pQuads, [](const auto &vertex) {
            return std::isfinite(vertex.pos.x) && std::isfinite(vertex.pos.y) && std::isfinite(vertex.pos.z);
        });
        if (!finite)
            return ActorQuadSample{false, 0, 0, {}};
        return ActorQuadSample{
            true,
            std::abs(quad.pQuads[3].pos.x - quad.pQuads[0].pos.x),
            std::abs(quad.pQuads[1].pos.y - quad.pQuads[0].pos.y),
            {static_cast<int>(std::lround((quad.pQuads[0].pos.x + quad.pQuads[3].pos.x) / 2)),
             static_cast<int>(std::lround((quad.pQuads[0].pos.y + quad.pQuads[1].pos.y) / 2))}
        };
    }
    return std::nullopt;
}

GAME_TEST(MM8CodexGeometry, TurnAndLookPastShippedVertexlessFacets) {
    // Entering a room that contains empty facets must still show the surrounding geometry.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    const bool noActors = engine->config->debug.NoActors.value();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoActors.setValue(noActors));
    engine->config->debug.NoActors.setValue(true);
    game.teleportTo(pMapTable->GetMapInfo("out06.odm"), Vec3f(), 0);
    game.goToGame();
    const MapId guild = pMapTable->GetMapInfo("d19.blv");
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, guild));
    game.teleportTo(guild, {-192, 7250, -864}, 270, 50); // The north stair alcove floor from the Guild capture.
    for (BLVFace &face : pIndoor->faces)
        if (face.vertexIds.empty())
            face.attributes &= ~FACE_SeenByParty;

    auto map = tapes.map();
    auto screen = tapes.screen();
    auto yaw = tapes.custom([] { return pParty->_viewYaw; });
    auto vertexless = [](const BLVFace &face, bool wall) {
        return face.vertexIds.empty() && (face.polygonType == POLYGON_VerticalWall) == wall;
    };
    auto seen = [&](bool wall) {
        return tapes.custom([=] {
            return std::ranges::count_if(pIndoor->faces, [&](const BLVFace &face) {
                return vertexless(face, wall) && (face.attributes & FACE_SeenByParty);
            });
        });
    };
    auto submitted = [&](bool wall) {
        return tapes.custom([=] {
            return std::ranges::count_if(std::span(pBspRenderer->faces).first(pBspRenderer->num_faces), [&](const BspFace &face) {
                return vertexless(pIndoor->faces[face.uFaceID], wall);
            });
        });
    };
    auto emptyWallsSeen = seen(true);
    auto emptySurfacesSeen = seen(false);
    auto emptyWallsSubmitted = submitted(true);
    auto emptySurfacesSubmitted = submitted(false);
    auto visibleFaces = tapes.custom([] {
        return std::ranges::count_if(std::span(pBspRenderer->faces).first(pBspRenderer->num_faces), [](const BspFace &face) {
            return pIndoor->faces[face.uFaceID].vertexIds.size() >= 3;
        });
    });
    test.startTaping();
    game.tick();
    game.pressKey(PlatformKey::KEY_LEFT);
    game.tick();
    game.releaseKey(PlatformKey::KEY_LEFT);
    test.stopTaping();

    EXPECT_EQ(map, tape(guild));
    EXPECT_EQ(screen, tape(SCREEN_GAME));
    EXPECT_NE(yaw.front(), yaw.back());
    EXPECT_GT(emptyWallsSeen.front(), 0);
    EXPECT_EQ(emptyWallsSubmitted, tape(std::ptrdiff_t{0}));
    EXPECT_GT(emptySurfacesSeen.front(), 0);
    EXPECT_EQ(emptySurfacesSubmitted, tape(std::ptrdiff_t{0}));
    EXPECT_GT(visibleFaces.min(), 0);
}

GAME_TEST(MM8CodexGeometry, TinyActorBillboardSurvivesHoverAndWalking) {
    // A tiny sprite must still project safely as the player looks at it and moves.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    const bool noActors = engine->config->debug.NoActors.value();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoActors.setValue(noActors));
    engine->config->debug.NoActors.setValue(true);
    const MapId plane = pMapTable->GetMapInfo("pbp.odm");
    game.teleportTo(plane, {13858, -19595, 1}, 90); // The exit from the Prison of the Lord of Earth.
    game.goToGame();

    constexpr MonsterId lizardman = static_cast<MonsterId>(4);
    Actor &actor = *game.spawnMonster(pParty->pos + Vec3f(0, 512, 0), lizardman, SPAWN_DUMMY | SPAWN_FRIENDLY);
    actor.buffs[ACTOR_BUFF_PARALYZED].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_MASTER, 1, 0, -1);
    const int actorId = actor.id;
    auto &frame = *pSpriteFrameTable->GetFrame(actor.spriteIds[actor.currentActionAnimation], 0_ticks);
    const float scale = frame.scale;
    const std::string name = actor.GetDisplayName();
    const Vec3f position = pParty->pos;
    const Vec3f toFeet = actor.pos - position;
    const int pitch = std::lround(std::atan2(toFeet.z - pParty->eyeLevel, toFeet.xy().length() + pParty->_yawGranularity) * 180 / std::numbers::pi);

    for (float multiplier : {1.0f, 1.0f / 64, 1.0f / 65536}) {
        SCOPED_TRACE(multiplier);
        game.teleportTo(plane, position, 90, pitch);
        ScopedRollback<float> frameScale(&frame.scale, scale * multiplier);
        auto sprite = tapes.custom([actorId] { return actorQuad(actorId); });
        auto screen = tapes.screen();
        auto partyPosition = tapes.custom([] { return pParty->pos; });
        auto cursor = tapes.custom([] { return mouse->position(); });
        auto status = tapes.statusBar();
        MM_AT_SCOPE_EXIT(if (test.isTaping()) test.stopTaping());
        game.moveMouse({0, 0});
        test.startTaping();
        game.tick();
        ASSERT_TRUE(sprite.back().has_value());
        ASSERT_TRUE(sprite.back()->finite);
        if (multiplier == 1.0f) {
            game.pointMouseAtActor(actorId);
        } else {
            const Pointi target = sprite.back()->center;
            game.moveMouse(target);
            game.tick();
            EXPECT_EQ(cursor, tape(Pointi(0, 0), target));
        }
        const size_t beforeWalking = partyPosition.size();
        game.pressKey(PlatformKey::KEY_DOWN);
        game.tick();
        if (partyPosition.size() == beforeWalking)
            game.tick();
        game.releaseKey(PlatformKey::KEY_DOWN);
        test.stopTaping();

        EXPECT_EQ(screen, tape(SCREEN_GAME));
        EXPECT_LT(partyPosition.back().y, partyPosition[beforeWalking - 1].y);
        for (const auto &sample : sprite) {
            ASSERT_TRUE(sample.has_value());
            EXPECT_TRUE(sample->finite);
            if (multiplier == 1.0f) {
                EXPECT_GT(sample->width, 5.0f);
                EXPECT_GT(sample->height, 5.0f);
            } else {
                const float extentLimit = multiplier == 1.0f / 65536 ? 1.0f : 5.0f;
                EXPECT_GT(sample->width, 0.0f);
                EXPECT_GT(sample->height, 0.0f);
                EXPECT_LT(sample->width, extentLimit);
                EXPECT_LT(sample->height, extentLimit);
            }
        }
        if (multiplier == 1.0f)
            EXPECT_CONTAINS(status, name);
    }
}
