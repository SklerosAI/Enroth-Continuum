#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8DungeonFaceTestHelpers.h"
#include "MM8EventSkillDoorTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8GrayFaceOwnerTestHelpers.h"
#include "MM8ProfileTestHelpers.h"

#include "Engine/Graphics/Image.h"
#include "Engine/Tables/TextureFrameTable.h"

#include "Utility/ScopeGuard.h"

static std::string evtDword(uint32_t value) {
    std::string result;
    for (int shift : {0, 8, 16, 24})
        result.push_back(static_cast<char>(value >> shift));
    return result;
}

GAME_TEST(MM8CodexTextureReload, ScriptedStaticToAnimationKeepsTheOriginalFacetKindAfterReload) {
    // A script that animates a static surface could leave the dungeon unloadable on the next visit.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    engine->config->debug.NoDamage.setValue(true);
    const MapId island = pMapTable->GetMapInfo("out01.odm");
    const MapId temple = pMapTable->GetMapInfo("d05.blv");
    ASSERT_NO_FATAL_FAILURE(walkThroughTempleDoor(game, temple));
    game.runGameRoutine([] {
        for (Actor &actor : pActors)
            actor.aiState = Removed;
    });
    const auto host = event_fix_test::findHost(game);

    static constexpr char darkBrazier[] = "t65b11b";
    static constexpr char litBrazier[] = "t65b11c";
    std::vector<int> authoredTextureCogs;
    for (const auto &trigger : engine->_localEventMap.enumerateTriggers(EVENT_SetTexture))
        authoredTextureCogs.push_back(engine->_localEventMap.instruction(trigger.eventId, trigger.eventStep).data.sprite_texture_descr.cog);
    const auto selected = std::ranges::find_if(pIndoor->faces, [&](const BLVFace &face) {
        return face.cogNumber > 0 && face.Visible() && !face.IsAnimated() && !(face.attributes & FACE_FlipNormalU) &&
            face.texture && !face.texture->name().empty() && face.texture->name() != darkBrazier && face.texture->name() != litBrazier &&
            !std::ranges::contains(authoredTextureCogs, face.cogNumber);
    });
    ASSERT_NE(selected, pIndoor->faces.end());
    const int faceId = selected - pIndoor->faces.begin();
    const int cog = selected->cogNumber;
    const std::string originalBitmap = selected->texture->name();

    GameTest::RecordProperty("fixture", "MM8 temple faces and doors, isolated actors, and a mod EVT and TFT sequence using the two native brazier bitmaps.");
    TextureFrameTable frames({
        {darkBrazier, 16_ticks, 32_ticks, FRAME_FIRST | FRAME_HAS_MORE},
        {litBrazier, 16_ticks, 0_ticks, {}}
    });
    TextureFrameTable *originalFrames = std::exchange(pTextureFrameTable, &frames);
    ScopeGuard restoreFrames([&] { pTextureFrameTable = originalFrames; });

    auto map = tapes.map();
    auto gold = tapes.gold();
    auto hp = charTapes.hp(0);
    auto mana = charTapes.mp(0);
    auto animated = tapes.custom([&] { return engine->_currentLoadedMapId == temple && pIndoor->faces.at(faceId).IsAnimated(); });
    auto flipped = tapes.custom([&] { return engine->_currentLoadedMapId == temple && (pIndoor->faces.at(faceId).attributes & FACE_FlipNormalU); });
    auto texture = tapes.custom([&] {
        GraphicsImage *image = engine->_currentLoadedMapId == temple ? pIndoor->faces.at(faceId).GetTexture() : nullptr;
        return image ? image->name() : std::string();
    });

    test.startTaping();
    game.tick();
    {
        const std::string flags = evtDword(cog) + evtDword(std::to_underlying(FACE_ANIMATED | FACE_FlipNormalU)) + char(1);
        const std::string bitmap = evtDword(cog) + darkBrazier + char(0);
        mm8_owner_test::LocalProgram program(game,
            event_fix_test::record(host.event, 0, EVENT_SetFacesBit, flags) +
            event_fix_test::record(host.event, 1, EVENT_SetTexture, bitmap) +
            event_fix_test::record(host.event, 2, EVENT_Exit));
        ASSERT_NO_FATAL_FAILURE(event_fix_test::click(game, host));
    }
    for (int frame = 0; frame < 3 && !(texture.contains(darkBrazier) && texture.contains(litBrazier)); ++frame)
        game.tick();
    test.stopTaping();

    ASSERT_NO_FATAL_FAILURE(walkThroughTempleDoor(game, island));
    test.startTaping();
    game.tick();
    test.stopTaping();

    ASSERT_NO_FATAL_FAILURE(walkThroughTempleDoor(game, temple));
    test.startTaping();
    game.tick();
    test.stopTaping();

    EXPECT_EQ(map, tape(temple, island, temple));
    EXPECT_EQ(animated, tape(false, true, false));
    EXPECT_EQ(flipped, tape(false, true, false, true));
    EXPECT_EQ(texture.filter([](const std::string &name) { return name != darkBrazier && name != litBrazier; }),
              tape(originalBitmap, std::string(), originalBitmap));
    EXPECT_CONTAINS(texture, darkBrazier);
    EXPECT_CONTAINS(texture, litBrazier);
    EXPECT_EQ(gold, tape(gold.front()));
    EXPECT_EQ(hp, tape(hp.front()));
    EXPECT_EQ(mana, tape(mana.front()));
}
