#include <algorithm>
#include <cmath>
#include <iterator>
#include <optional>
#include <set>
#include <string>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8GFPresentationTestHelpers.h"
#include "MM8ProfileTestHelpers.h"

#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Lighting.h"
#include "Engine/Graphics/LightsStack.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/RenderEntities.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Tables/DecorationTable.h"

#include "Utility/ScopeGuard.h"

static void faceOutdoorDecoration(EngineController &game, int decoration) {
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    for (Actor &actor : pActors)
        actor.aiState = Removed;

    ASSERT_LT(decoration, std::ssize(pLevelDecorations));
    const Vec3f target = pLevelDecorations[decoration].vPosition;
    for (const auto &[offset, yaw] : {std::pair{Vec3f(-600, 0, 0), 0}, std::pair{Vec3f(600, 0, 0), 180},
                                     std::pair{Vec3f(0, -600, 0), 90}, std::pair{Vec3f(0, 600, 0), 270}}) {
        Vec3f stand = target + offset;
        bool water = false;
        int face = 0;
        stand.z = ODM_GetFloorLevel(stand, &water, &face) + 1;
        if (!water && std::abs(stand.z - target.z) <= 128) {
            game.teleportTo(engine->_currentLoadedMapId, stand, yaw, -10);
            return;
        }
    }
    FAIL() << "No dry ground in view of the decoration";
}

GAME_TEST(MM8Data12, WinterRendersTheNativeOutdoorRock) {
    // In winter an outdoor rock used another rock's sprite because its frame number meant a tree in MM7.
    auto &fix = engine->config->gameplay.FixMM8DecorationSeason;
    const bool initial = fix.value();
    ScopeGuard restoreFix([&] { fix.setValue(initial); });
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        fix.setValue(fixed);
        constexpr int decoration = 421;
        auto &seasons = engine->config->graphics.SeasonsChange;
        const bool previous = seasons.value();
        ScopeGuard restore([&] { seasons.setValue(previous); });
        seasons.setValue(true);
        ASSERT_NO_FATAL_FAILURE(faceOutdoorDecoration(game, decoration));
        ASSERT_EQ(pParty->uCurrentMonth, 0);
        const int sprite = pDecorationTable->decoration(pLevelDecorations[decoration].uDecorationDescID)->uSpriteID;
        ASSERT_EQ(sprite, 486);
        pSpriteFrameTable->InitializeSprite(sprite);
        const auto &nativeImages = pSpriteFrameTable->pSpriteSFrames[sprite].sprites;
        auto drawsNativeRock = tapes.custom([&]() -> std::optional<bool> {
            for (int i = 0; i < uNumBillboardsToDraw; ++i)
                if (pBillboardRenderList[i].object_pid == Pid::decoration(decoration))
                    return std::ranges::find(nativeImages, pBillboardRenderList[i].sprite) != nativeImages.end();
            return std::nullopt;
        });
        test.startTaping();
        game.tick();
        EXPECT_EQ(drawsNativeRock, tape(std::optional(fixed)));
        test.stopTaping();
    }
}

GAME_TEST(MM8Data12, NativeOutdoorLightKeepsItsOwnRadius) {
    // A placed light's glow radius was overwritten because its decoration number named a pedestal in MM7.
    auto &fix = engine->config->gameplay.FixMM8DecorationLights;
    const bool initial = fix.value();
    ScopeGuard restoreFix([&] { fix.setValue(initial); });
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        fix.setValue(fixed);
        constexpr int decoration = 799;
        auto &graphics = engine->config->graphics;
        const bool previous = graphics.AddMoreLights.value();
        ScopeGuard restore([&] { graphics.AddMoreLights.setValue(previous); });
        graphics.AddMoreLights.setValue(true);
        ASSERT_NE(graphics.DefaultLightRadius.value(), 64);
        ASSERT_NO_FATAL_FAILURE(faceOutdoorDecoration(game, decoration));
        const LevelDecoration &placed = pLevelDecorations[decoration];
        const DecorationData *definition = pDecorationTable->decoration(placed.uDecorationDescID);
        ASSERT_EQ(definition->uSpriteID, 337);
        const Vec3f lightPosition = placed.vPosition + Vec3f(0, 0, definition->uDecorationHeight / 2);
        auto radius = tapes.custom([&] {
            for (unsigned int i = 0; i < pStationaryLightsStack->uNumLightsActive; ++i) {
                const StationaryLight &light = pStationaryLightsStack->pLights[i];
                if (light.vPosition == lightPosition)
                    return static_cast<int>(light.uRadius);
            }
            return 0;
        });
        test.startTaping();
        game.tick();
        EXPECT_EQ(radius, fixed ? tape(64) : tape(graphics.DefaultLightRadius.value()));
        test.stopTaping();
    }
}

GAME_TEST(MM8Data12, MonsterInspectionUsesTheNativePortraitOffset) {
    // A monster's picture was cropped at the vertical placement for a different monster in MM7.
    auto &fix = engine->config->gameplay.FixMM8MonsterPortraitOffset;
    const bool initial = fix.value();
    ScopeGuard restoreFix([&] { fix.setValue(initial); });
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        fix.setValue(fixed);
        ASSERT_NO_FATAL_FAILURE(gf_mm8_test::create(game));
        ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
        const int actor = gf_mm8_test::dummy(game, 300);
        ASSERT_EQ(pActors[actor].monsterInfo.id, static_cast<MonsterId>(4));
        std::set<std::string> portraitImages;
        for (const int start : pActors[actor].spriteIds) {
            pSpriteFrameTable->InitializeSprite(start);
            for (int frame = start;; ++frame) {
                const SpriteFrame &sprite = pSpriteFrameTable->pSpriteSFrames[frame];
                if (sprite.sprites[0])
                    portraitImages.insert(sprite.sprites[0]->name());
                if (!(sprite.flags & SPRITE_FRAME_HAS_MORE))
                    break;
            }
        }
        ASSERT_FALSE(portraitImages.empty());
        auto quads = tapes.hudQuads();
        auto lines = tapes.lineSegments();
        auto hp = actorTapes.hp(actor);
        test.startTaping();
        game.tick();
        game.pointMouseAtActor(actor);
        game.pressButton(BUTTON_RIGHT);
        game.tick();
        const auto &bounds = lines.back();
        const auto top = std::ranges::find_if(bounds, [](const DrawnSegment &line) {
            return line.color == colorTable.Jonquil && line.end - line.start == Pointi(130, 0);
        });
        ASSERT_NE(top, bounds.end());
        const auto &images = quads.back();
        const auto picture = std::ranges::find_if(images, [&](const DrawnQuad &quad) { return portraitImages.contains(quad.texture); });
        ASSERT_NE(picture, images.end());
        EXPECT_EQ(picture->position.y - top->start.y, fixed ? -89 : -19);
        EXPECT_EQ(hp, tape(10000));
        game.releaseButton(BUTTON_RIGHT);
        test.stopTaping();
    }
}
