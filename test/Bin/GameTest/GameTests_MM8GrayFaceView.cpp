#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"

#include "Application/GameConfig.h"
#include "Engine/Engine.h"
#include "Engine/Graphics/Camera.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/MM8/MM8HouseMovies.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Tables/HouseTable.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/ObjectTable.h"
#include "GUI/UI/UIHouses.h"
#include "Media/MediaPlayer.h"
#include "Utility/ScopeGuard.h"
#include "Utility/String/Ascii.h"

static Pid placeBillboardSprite(SpriteId sprite, Vec3f point, const Item &item = {}) {
    SpriteObject object;
    object.spriteId = sprite;
    object.uObjectDescID = pObjectTable->ObjectIDByItemID(sprite);
    object.vPosition = point;
    object.uAttributes = SPRITE_TEMPORARY;
    object.tempLifetime = Duration::fromHours(1);
    object.containing_item = item;
    const int index = object.Create(0, 0, 0, 0);
    EXPECT_GE(index, 0);
    return index >= 0 ? Pid::sprite(index) : Pid();
}

GAME_TEST(MM8GrayFaceView, WideOutdoorViewShowsActorsItemsAndEffectsAtBothSides) {
    // Actors, items and effects vanished at the sides of the outdoor view.
    test.prepareForNextTest(16, RANDOM_ENGINE_MERSENNE_TWISTER);
    engine->config->debug.NoDamage.setValue(true);
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    game.teleportTo(pMapTable->GetMapInfo("pbp.odm"), {13858, -19595, 1}, 90);
    for (Actor &actor : pActors)
        actor.aiState = Removed;

    const auto oldDegrees = pCamera3D->odm_fov_deg;
    const auto oldRadians = pCamera3D->odm_fov_rad;
    ScopeGuard restore([&] {
        pCamera3D->odm_fov_deg = oldDegrees;
        pCamera3D->odm_fov_rad = oldRadians;
    });
    pCamera3D->odm_fov_deg = 120;
    pCamera3D->odm_fov_rad = 2 * std::numbers::pi_v<float> / 3;

    const Item item(static_cast<ItemId>(1));
    const SpriteId itemSprite = pItemTable->items[item.itemId].spriteId;
    std::vector<Pid> inside;
    std::vector<Pid> outside;
    // Place actual billboard sources 10 degrees inside and 15 degrees outside either edge.
    for (int angle : {-75, -50, 50, 75}) {
        const float yaw = angle * std::numbers::pi_v<float> / 180;
        Vec3f point = pParty->pos + Vec3f(4000 * std::sin(yaw), 4000 * std::cos(yaw), 0);
        point.z = pOutdoor->pTerrain.heightByPos(point) + 128;
        auto &expected = std::abs(angle) == 50 ? inside : outside;
        expected.push_back(Pid::actor(game.spawnMonster(point, static_cast<MonsterId>(4), SPAWN_DUMMY)->id));
        expected.push_back(placeBillboardSprite(itemSprite, point + Vec3f(0, 0, 40), item));
        expected.push_back(placeBillboardSprite(SPRITE_SPELL_WATER_ICE_BOLT, point + Vec3f(0, 0, 80)));
    }

    auto owners = tapes.custom([] {
        std::vector<Pid> result;
        for (int i = 0; i < uNumBillboardsToDraw; ++i)
            result.push_back(pBillboardRenderList[i].object_pid);
        return result;
    });
    auto position = tapes.custom([] { return pParty->pos.xy(); });
    auto yaw = tapes.custom([] { return pParty->_viewYaw; });
    test.startTaping();
    game.tick();
    game.pressKey(PlatformKey::KEY_UP);
    game.tick();
    game.releaseKey(PlatformKey::KEY_UP);
    game.pressKey(PlatformKey::KEY_LEFT);
    game.tick();
    game.releaseKey(PlatformKey::KEY_LEFT);
    test.stopTaping();

    EXPECT_NE(position.front(), position.back());
    EXPECT_NE(yaw.front(), yaw.back());
    ASSERT_GT(owners.size(), 0);
    for (const auto &frame : owners) {
        for (Pid id : inside)
            EXPECT_TRUE(std::ranges::contains(frame, id)) << static_cast<int>(id.type()) << "/" << id.id();
        for (Pid id : outside)
            EXPECT_FALSE(std::ranges::contains(frame, id)) << static_cast<int>(id.type()) << "/" << id.id();
    }
}

GAME_TEST(MM8GrayFaceView, MinimapArrowStaysCenteredThroughMovementAndTurning) {
    // The arrow was six pixels to the right of the center of MM8's minimap frame.
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    auto &fix = engine->config->gameplay.FixMM8MinimapCentering;
    ASSERT_TRUE(fix.value());
    ScopeGuard restore([&] { fix.setValue(true); });

    auto quads = tapes.hudQuads();
    auto messages = tapes.uiMessages();
    auto position = tapes.custom([] { return pParty->pos.xy(); });
    auto yaw = tapes.custom([] { return pParty->_viewYaw; });
    for (bool centered : {true, false}) {
        fix.setValue(centered);
        test.startTaping();
        game.tick();
        const size_t firstQuad = quads.size() - 1;
        const size_t firstMessage = messages.size() - 1;
        const Vec2f before = position.back();
        const int facing = yaw.back();
        game.pressKey(PlatformKey::KEY_UP);
        game.tick();
        game.releaseKey(PlatformKey::KEY_UP);
        game.pressKey(PlatformKey::KEY_LEFT);
        game.tick();
        game.releaseKey(PlatformKey::KEY_LEFT);
        game.moveMouse({620, 425});
        game.tick();
        game.pressAndReleaseButton(BUTTON_LEFT, {620, 425});
        game.tick();
        test.stopTaping();

        EXPECT_NE(position.back(), before);
        EXPECT_NE(yaw.back(), facing);
        bool clicked = false;
        for (size_t i = firstMessage; i < messages.size(); ++i)
            clicked |= std::ranges::contains(messages[i], UIMSG_MinimapHint);
        EXPECT_TRUE(clicked);
        for (size_t i = firstQuad; i < quads.size(); ++i) {
            int arrows = 0;
            for (const DrawnQuad &quad : quads[i]) {
                if (!ascii::noCaseStartsWith(quad.texture, "mapdir"))
                    continue;
                EXPECT_EQ(quad.position, centered ? Pointi(557, 422) : Pointi(563, 422));
                ++arrows;
            }
            EXPECT_EQ(arrows, 1);
        }
    }
}

GAME_TEST(MM8GrayFaceView, SingleFrameSmackerRoomDrawsAndCanBeReentered) {
    // Smacker house movies could glitch or crash when drawing the room.
    constexpr HouseId house = static_cast<HouseId>(339);
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    auto &noVideo = engine->config->debug.NoVideo;
    const bool oldNoVideo = noVideo.value();
    noVideo.setValue(false);
    ScopeGuard restore([&] { noVideo.setValue(oldNoVideo); });

    const auto &movie = mm8::houseMovie(houseTable[house].uAnimationID);
    auto requests = tapes.videoRequests();
    auto quads = tapes.hudQuads();
    auto screens = tapes.screen();
    auto clip = tapes.custom([] {
        return pMovie_Track && pMovie_Track->GetFormat() == "smk" && pMovie_Track->IsPlaying() ?
            Sizei(pMovie_Track->GetWidth(), pMovie_Track->GetHeight()) : Sizei();
    });
    test.startTaping();
    game.tick();
    for (int visit = 0; visit < 2; ++visit) {
        ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, "out04.odm", house));
        ASSERT_EQ(screens.back(), SCREEN_HOUSE);
        EXPECT_EQ(clip.back(), Sizei(460, 344));
        const auto drewRoom = [](const DrawnQuad &quad) { return quad.texture.empty() && quad.position == Pointi(8, 23); };
        EXPECT_TRUE(std::ranges::any_of(quads.back(), drewRoom));
        game.tick();
        EXPECT_EQ(clip.back(), Sizei(460, 344));
        EXPECT_TRUE(std::ranges::any_of(quads.back(), drewRoom));
        game.goToGame();
        EXPECT_EQ(screens.back(), SCREEN_GAME);
        EXPECT_EQ(clip.back(), Sizei());
    }
    test.stopTaping();
    EXPECT_EQ(requests.flatten(), tape(std::string(movie.name), std::string(movie.name)));
}
