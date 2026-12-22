#include <cmath>
#include <numbers>
#include <optional>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Localization.h"
#include "Engine/Party.h"

#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UIRest.h"

GAME_TEST(MM7HouseHours, ClosedTempleNamesMidnightAsTwelveAm) {
    // WelNin Cathedral knocked on after midnight said it was open from 1am to 0am.
    engine->config->debug.NoActors.setValue(true);
    game.startNewGame();
    game.teleportTo(MAP_HARMONDALE, Vec3f(), 0);
    std::vector<std::pair<Vec3f, int>> approaches;
    for (const BLVFace &face : pOutdoor->faces) {
        if (!face.Clickable() || !engine->_localEventMap.hasEvent(face.eventId) ||
            !std::ranges::any_of(engine->_localEventMap.function(face.eventId), [](const EvtInstruction &instruction) {
                return instruction.opcode == EVENT_SpeakInHouse && instruction.data.house_id == HOUSE_TEMPLE_HARMONDALE;
            }))
            continue;
        Vec3f position = face.boundingBox.center() + 150 * face.facePlane.normal;
        position.z = face.boundingBox.z1;
        const int yaw = std::lround(std::atan2(-face.facePlane.normal.y, -face.facePlane.normal.x) * 180 / std::numbers::pi);
        approaches.emplace_back(position, yaw);
    }
    std::optional<std::pair<Vec3f, int>> door;
    for (const auto &approach : approaches) {
        game.teleportTo(MAP_HARMONDALE, approach.first, approach.second);
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        game.tick();
        if (current_screen_type == SCREEN_HOUSE) {
            door = approach;
            break;
        }
    }
    ASSERT_TRUE(door);
    ASSERT_EQ(window_SpeakInHouse->houseId(), HOUSE_TEMPLE_HARMONDALE);
    game.goToGame();
    game.teleportTo(MAP_HARMONDALE, door->first, door->second);
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_REST);
    for (int hour = 0; hour < 24 && pParty->GetPlayingTime().toCivilTime().hour != 0; hour++) {
        game.pressGuiButton("Rest_Wait1Hour");
        game.tick();
        for (int frame = 0; frame < 200 && currentRestType != REST_NONE; frame++)
            game.tick();
    }
    ASSERT_EQ(pParty->GetPlayingTime().toCivilTime().hour, 0);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    auto screen = tapes.screen();
    auto status = tapes.statusBar();
    auto speeches = tapes.speeches();
    test.startTaping();
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    EXPECT_EQ(screen, tape(SCREEN_GAME));
    EXPECT_CONTAINS(status, localization->format(LSTR_THIS_PLACE_IS_OPEN_FROM_DS_TO_DS, 1, localization->amPm(false), 12,
                                                 localization->amPm(false)));
    EXPECT_CONTAINS(speeches.flatten(), SPEECH_STORE_CLOSED);
}
