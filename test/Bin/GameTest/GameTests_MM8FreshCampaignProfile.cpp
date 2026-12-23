#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <memory>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8BountyTestHelpers.h"
#include "MM8CampaignCheckpointTestHelpers.h"
#include "MM8ChestTestHelpers.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8DungeonFaceTestHelpers.h"
#include "MM8DungeonJourneyTestHelpers.h"
#include "MM8JourneyTestHelpers.h"
#include "MM8LatchTestHelpers.h"
#include "MM8OreTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "MM8QuestRepairsTestHelpers.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8TravelRules.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/PartyPlacement.h"
#include "Engine/SaveLoad.h"
#include "Engine/Tables/ChestTable.h"
#include "Engine/Tables/HouseTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIDialogues.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIBranchlessDialogue.h"
#include "GUI/UI/UIHouses.h"
#include "Io/KeyboardActionMapping.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"
#include "Utility/ScopeGuard.h"

namespace fresh_campaign {

namespace cp = campaign_checkpoint_test;

constexpr ItemId brazier = static_cast<ItemId>(604);
constexpr ItemId egg = static_cast<ItemId>(605);
constexpr std::array<ItemId, 4> hearts = {static_cast<ItemId>(606), static_cast<ItemId>(607), static_cast<ItemId>(608), static_cast<ItemId>(609)};
constexpr ItemId confluxKey = static_cast<ItemId>(610);
constexpr ItemId pirateKey = static_cast<ItemId>(619);
constexpr ItemId letter = static_cast<ItemId>(741);
constexpr ItemId ringOfKeys = static_cast<ItemId>(629);
constexpr ItemId cannonball = static_cast<ItemId>(662);
constexpr size_t dyson = 34; // Roster index of Dyson Leland.
constexpr size_t witness = 4;

bool has(int quest) {
    return pParty->_questBits[static_cast<QuestBit>(quest)];
}

std::vector<size_t> councilRoster(bool templeAlliance) {
    return {0, 2, 1, 7, templeAlliance ? dyson : witness};
}

std::array<bool, 4> lordsFreed() {
    return {has(49), has(51), has(53), has(55)};
}

void expectCoalition(const TestTape<cp::Alliances> &alliances, const TestTape<std::vector<size_t>> &roster) {
    ASSERT_GT(alliances.size(), 0u);
    const auto &choice = alliances.front();
    EXPECT_TRUE(choice.minotaurs);
    EXPECT_NE(choice.temple, choice.necromancers);
    EXPECT_NE(choice.dragons, choice.dragonHunters);
    EXPECT_EQ(alliances, tape(choice));
    EXPECT_EQ(roster, tape(councilRoster(choice.temple)));
}

int count(ItemId item) {
    return ore_test::countItem(*pParty, item);
}

std::vector<uint64_t> experience() {
    std::vector<uint64_t> result;
    for (const Character &member : pParty->pCharacters)
        result.push_back(member.experience);
    return result;
}

void load(EngineController &game) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    engine->config->debug.NoDamage.setValue(true); // Declared fixture, the actors stay and fight.
    const auto saved = journey_test::saved("save000.mm8");
    loadClassProfile(game, "save000.mm8");
    ASSERT_NO_FATAL_FAILURE(dungeon_journey_test::expectLoaded(*saved));
    ASSERT_FALSE(engine->config->debug.NoActors.value());
    ASSERT_FALSE(engine->config->debug.InfiniteGold.value());
    ASSERT_FALSE(engine->config->debug.AllMagic.value());
    ASSERT_NO_FATAL_FAILURE(journey_test::alive());
}

void ready(EngineController &game) {
    // Makes a member who is ready to act the active one, waiting out recovery while nobody is.
    game.goToGame();
    for (int frame = 0; frame < 1200; ++frame) {
        if (pParty->hasActiveCharacter() && pParty->activeCharacter().CanAct() && pParty->activeCharacter().timeToRecovery == 0_ticks)
            return;
        const auto member = std::ranges::find_if(pParty->pCharacters, [](const Character &character) {
            return character.CanAct() && character.timeToRecovery == 0_ticks;
        });
        if (member != pParty->pCharacters.end()) {
            const int slot = static_cast<int>(member - pParty->pCharacters.begin());
            game.pressAndReleaseKey(static_cast<PlatformKey>(std::to_underlying(PlatformKey::KEY_DIGIT_1) + slot));
        }
        game.tick();
    }
    FAIL() << "No member got ready to act";
}

void checkpoint(EngineController &game, std::string_view label) {
    journey_test::closeToGame(game);
    journey_test::phase(label);
    const auto previous = Blob::copy(ufs->read("saves/save000.mm8"));
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, false));
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), previous.str());
    const auto saved = journey_test::saved("save000.mm8");
    EXPECT_EQ(pMapTable->GetMapInfo(saved->header().mapName()), engine->_currentLoadedMapId);
    EXPECT_EQ(saved->party()._questBits, pParty->_questBits);
    EXPECT_EQ(cp::activeRoster(saved->party()), cp::activeRoster(*pParty));
    EXPECT_EQ(saved->party().GetGold(), pParty->GetGold());
    EXPECT_EQ(saved->party().uNumDeaths, 0);
    ASSERT_NO_FATAL_FAILURE(cp::quitWithSaves(game));
}

void warp(EngineController &game, std::string_view map) {
    // Declared warp to a map the campaign already reached by its own route.
    journey_test::closeToGame(game);
    autoSave();
    game.teleportTo(pMapTable->GetMapInfo(map), Vec3f(0, 0, 1000), 0);
    game.goToGame();
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo(map));
    ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_OUTDOOR);
}

void settle(EngineController &game, MapId destination, ScreenType arrivalScreen = SCREEN_GAME) {
    for (int frame = 0; frame < 200; ++frame) {
        if (pGameLoadingUI_ProgressBar->IsActive())
            game.skipLoadingScreen();
        if (engine->_currentLoadedMapId == destination && current_screen_type == SCREEN_NPC_DIALOGUE)
            game.goToGame();
        if (engine->_currentLoadedMapId == destination && current_screen_type == arrivalScreen &&
            (arrivalScreen != SCREEN_GAME || !(engineFlags & ENGINE_SKIP_NEXT_USER_INPUT)))
            return;
        game.tick();
    }
    FAIL() << "The trip to " << pMapTable->pInfos[destination].fileName << " did not settle";
}

void use(EngineController &game, int event) {
    // Clicks or steps on the map's own door or exit that runs the event.
    const MapId source = engine->_currentLoadedMapId;
    ASSERT_NO_FATAL_FAILURE(ready(game));
    const bool wall = uCurrentlyLoadedLevelType == LEVEL_OUTDOOR || std::ranges::any_of(pIndoor->faces, [event](const BLVFace &face) {
        return face.eventId == event && face.Clickable() && face.facePlane.normal.xy().length() >= 0.5f;
    });
    if (wall) {
        clickEvent(game, event);
    } else {
        useEventFace(game, event, [=] { return current_screen_type == SCREEN_INPUT_BLV || leavesMap(source); }); // An entrance lying in the floor.
    }
}

void clickFloorEvent(EngineController &game, int event) {
    // Stands beside an indoor face lying in the floor that runs the event, looks down at it and clicks it once.
    for (int faceId = 0; faceId < std::ssize(pIndoor->faces); ++faceId) {
        const BLVFace &face = pIndoor->faces[faceId];
        if (face.eventId != event || !face.Visible() || !face.Clickable())
            continue;
        const Vec3f center = face.boundingBox.center();
        for (int distance : {120, 200, 280}) {
            for (Vec2f side : {Vec2f(-1, 0), Vec2f(1, 0), Vec2f(0, -1), Vec2f(0, 1)}) {
                const Vec3f stand(center.x + side.x * distance, center.y + side.y * distance, face.boundingBox.z1 + 1);
                if (!pIndoor->GetSector(stand) || !hasIndoorFloor(stand))
                    continue;
                const int yaw = std::lround(std::atan2(-side.y, -side.x) * 180 / std::numbers::pi);
                const int pitch = std::clamp<int>(std::lround(std::atan2(center.z - stand.z - pParty->eyeLevel, static_cast<float>(distance)) *
                    180 / std::numbers::pi), -40, 40);
                pParty->velocity = Vec3f();
                game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch);
                pParty->velocity = Vec3f();
                try {
                    game.pointMouseAtFace(faceId);
                } catch (const Exception &) {
                    continue; // The face is hidden from this spot.
                }
                if (engine->PickMouseForInteraction().pid != Pid::face(faceId))
                    continue; // The face is in view but out of reach.
                game.pressAndReleaseButton(BUTTON_LEFT);
                game.tick();
                return;
            }
        }
    }
    throw Exception("No floor face of event {} can be clicked", event);
}

void go(EngineController &game, int event, std::string_view destination, ScreenType arrivalScreen = SCREEN_GAME) {
    // Uses the map's own door or exit that runs the event and confirms the trip.
    const MapId target = pMapTable->GetMapInfo(destination);
    ASSERT_NO_FATAL_FAILURE(use(game, event));
    if (current_screen_type == SCREEN_INPUT_BLV || current_screen_type == SCREEN_CHANGE_LOCATION) {
        game.pressGuiButton("Transition_Yes");
        game.tick();
    }
    ASSERT_NO_FATAL_FAILURE(settle(game, target, arrivalScreen));
}

void indoorHouse(EngineController &game, int event, int house, int npc) {
    ASSERT_NO_FATAL_FAILURE(ready(game));
    clickEvent(game, event);
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    ASSERT_EQ(window_SpeakInHouse->houseId(), static_cast<HouseId>(house));
    ASSERT_NO_FATAL_FAILURE(journey_test::resident(game, npc));
}

void outdoorHouse(EngineController &game, std::string_view map, int house, int event, int npc) {
    journey_test::closeToGame(game);
    autoSave();
    ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, map, static_cast<HouseId>(house), event));
    ASSERT_NO_FATAL_FAILURE(journey_test::resident(game, npc));
}

void say(EngineController &game, int npc, int topic) {
    // Presses whichever of the NPC's six topic lines holds the topic.
    const NPCData &data = pNPCStats->pNPCData[npc];
    const std::array<unsigned int, 6> topics = {data.dialogue_1_evt_id, data.dialogue_2_evt_id, data.dialogue_3_evt_id,
                                                data.dialogue_4_evt_id, data.dialogue_5_evt_id, data.dialogue_6_evt_id};
    const auto found = std::ranges::find(topics, static_cast<unsigned int>(topic));
    ASSERT_NE(found, topics.end()) << "NPC " << npc << " has no topic " << topic;
    const int line = std::to_underlying(DIALOGUE_SCRIPTED_LINE_1) + static_cast<int>(found - topics.begin());
    ASSERT_NO_FATAL_FAILURE(journey_test::topic(game, static_cast<DialogueId>(line)));
}

void stash(EngineController &game) {
    if (pParty->pPickedItem.itemId != ITEM_NULL)
        ASSERT_NO_FATAL_FAILURE(ore_test::stashHeld(game));
}

void defeatStoryActor(EngineController &game, int actorId) {
    const auto sword = pParty->pCharacters[0].getSkillValue(SKILL_SWORD);
    MM_AT_SCOPE_EXIT(pParty->pCharacters[0].setSkillValue(SKILL_SWORD, sword));
    ASSERT_NO_FATAL_FAILURE(bounty_test::defeatActor(game, actorId));
}

void lootPirateKey(EngineController &game) {
    const auto carrier = std::ranges::find(pActors, pirateKey, &Actor::carriedItemId);
    ASSERT_NE(carrier, pActors.end());
    const int leader = static_cast<int>(carrier - pActors.begin());
    ASSERT_NO_FATAL_FAILURE(defeatStoryActor(game, leader));
    journey_test::aimAtActor(game, leader);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    ASSERT_NO_FATAL_FAILURE(stash(game));
    ASSERT_EQ(count(pirateKey), 1);
}

void pickUp(EngineController &game, ItemId item) {
    // Clicks the world item lying in the loaded map. Placement and camera are fixtures, the pickup is input.
    ASSERT_NO_FATAL_FAILURE(ready(game));
    const auto found = std::ranges::find_if(pSpriteObjects, [item](const SpriteObject &object) {
        return object.uObjectDescID && object.containing_item.itemId == item;
    });
    ASSERT_NE(found, pSpriteObjects.end());
    const int sprite = static_cast<int>(found - pSpriteObjects.begin());
    const Vec3f at = found->vPosition;
    const int before = count(item);
    const bool indoor = uCurrentlyLoadedLevelType == LEVEL_INDOOR;
    for (int distance : {160, 240, 320}) {
        for (Vec2f side : {Vec2f(-1, 0), Vec2f(1, 0), Vec2f(0, -1), Vec2f(0, 1)}) {
            Vec3f stand(at.x + side.x * distance, at.y + side.y * distance, at.z + 1);
            if (indoor) {
                int sector = 0;
                const float floor = GetIndoorFloorZ(stand + Vec3f(0, 0, 40), &sector);
                if (sector == 0 || floor <= -29000 || std::abs(floor - at.z) > 128)
                    continue;
                stand.z = floor + 1;
            }
            const Vec3f aim = at - stand - Vec3f(0, 0, pParty->eyeLevel);
            const int yaw = std::lround(std::atan2(aim.y, aim.x) * 180 / std::numbers::pi);
            const int pitch = std::clamp<int>(std::lround(std::atan2(aim.z, aim.xy().length()) * 180 / std::numbers::pi), -40, 40);
            pParty->velocity = Vec3f();
            game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch);
            pParty->velocity = Vec3f();
            try {
                game.pointMouseAtSprite(sprite);
            } catch (const Exception &) {
                continue; // Hidden from this side.
            }
            if (engine->PickMouseForInteraction().pid != Pid::sprite(sprite))
                continue; // In view but out of reach.
            game.pressAndReleaseButton(BUTTON_LEFT);
            game.tick();
            ASSERT_NO_FATAL_FAILURE(stash(game));
            ASSERT_EQ(count(item), before + 1);
            return;
        }
    }
    FAIL() << "No side of item " << std::to_underlying(item) << " lets the party pick it up";
}

void takeFromChest(EngineController &game, int event, int chest, ItemId item) {
    // Opens the chest through its own face and takes the item off its grid.
    const bool trapped = vChests[chest].Trapped();
    ASSERT_NO_FATAL_FAILURE(ready(game));
    clickEvent(game, event);
    if (trapped && current_screen_type != SCREEN_CHEST) { // A trap that goes off leaves the chest shut until the next click.
        ASSERT_FALSE(vChests[chest].Trapped());
        ASSERT_NO_FATAL_FAILURE(ready(game));
        clickEvent(game, event);
    }
    ASSERT_EQ(current_screen_type, SCREEN_CHEST);
    ASSERT_EQ(chestWindow(), chest);
    std::optional<Pointi> cell;
    for (InventoryEntry entry : vChests[chest].inventory.entries())
        if (entry.zone() == INVENTORY_ZONE_GRID && entry->itemId == item)
            cell = entry.geometry().topLeft();
    ASSERT_TRUE(cell);
    const int before = count(item);
    clickChestCell(game, chest, *cell);
    ASSERT_EQ(pParty->pPickedItem.itemId, item);
    ASSERT_NO_FATAL_FAILURE(stash(game));
    journey_test::closeToGame(game);
    ASSERT_EQ(count(item), before + 1);
}

void enterCouncil(EngineController &game) {
    // Elgar Fellmoon's council chamber in the Merchant Guild of Ravenshore.
    ASSERT_NO_FATAL_FAILURE(go(game, 503, "d09.blv"));
    ASSERT_NO_FATAL_FAILURE(indoorHouse(game, 171, 175, 53));
}

void dismiss(EngineController &game, size_t roster) {
    // Dismisses a member at the Dagger Wound inn to make room for a recruit.
    journey_test::closeToGame(game);
    autoSave();
    ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(185)));
    const auto slot = pParty->pCharacters.activeIndexForRoster(roster);
    ASSERT_TRUE(slot);
    if (!pParty->hasActiveCharacter() || pParty->activeCharacterIndex() != *slot) {
        game.pressGuiButton(fmt::format("Game_Character{}", *slot + 1));
        game.tick();
    }
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(pParty->activeCharacterIndex()), roster);
    const auto size = pParty->pCharacters.size();
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
    game.pressGuiButton("MM8Inn_Dismiss"); // The second press confirms.
    game.tick();
    ASSERT_EQ(pParty->pCharacters.size(), size - 1);
    ASSERT_FALSE(pParty->pCharacters.activeIndexForRoster(roster));
    journey_test::closeToGame(game);
}

void typeAnswer(EngineController &game, std::string_view text) {
    for (unsigned char character : text) {
        PlatformKey key = PlatformKey::KEY_SPACE;
        PlatformModifiers modifiers = 0;
        if (character != ' ') {
            const bool upper = character >= 'A' && character <= 'Z';
            const unsigned char lower = upper ? character - 'A' + 'a' : character;
            ASSERT_GE(lower, 'a');
            ASSERT_LE(lower, 'z');
            key = static_cast<PlatformKey>(std::to_underlying(PlatformKey::KEY_A) + lower - 'a');
            if (upper)
                modifiers = MOD_SHIFT;
        }
        auto press = std::make_unique<PlatformKeyEvent>();
        press->type = EVENT_KEY_PRESS;
        press->window = application->window();
        press->key = key;
        press->mods = modifiers;
        press->isAutoRepeat = false;
        game.postEvent(std::move(press));
        game.releaseKey(key);
        game.tick();
    }
}

void strafeOntoPlate(EngineController &game, int event, const std::function<bool()> &fired) {
    // Strafes across the narrow side of a pressure plate that runs the event, and returns once fired holds. A plate
    // fires only for the floor face under the party at the start of a frame, and a strafe frame is shorter than the
    // plate is wide.
    const PlatformKey strafe = keyboardActionMapping->keyFor(INPUT_ACTION_STRAFE_RIGHT);
    for (size_t i = 0; i < pIndoor->faces.size(); ++i) {
        const BLVFace &face = pIndoor->faces[i];
        if (face.eventId != event || !face.Pressure_Plate() || face.facePlane.normal.z < 0.9f)
            continue;
        Vec3f low = pIndoor->vertices[face.vertexIds[0]]; // Face bounds carry a margin, the vertices don't.
        Vec3f high = low;
        for (int vertex : face.vertexIds) {
            const Vec3f &point = pIndoor->vertices[vertex];
            low = Vec3f(std::min(low.x, point.x), std::min(low.y, point.y), std::min(low.z, point.z));
            high = Vec3f(std::max(high.x, point.x), std::max(high.y, point.y), std::max(high.z, point.z));
        }
        const Vec2f center = (low.xy() + high.xy()) / 2;
        const bool acrossY = high.y - low.y < high.x - low.x;
        const float width = acrossY ? high.y - low.y : high.x - low.x;
        for (float sign : {1.0f, -1.0f}) {
            const Vec2f direction = acrossY ? Vec2f(0, sign) : Vec2f(sign, 0);
            const Vec3f stand(center.x - direction.x * (width / 2 + 64), center.y - direction.y * (width / 2 + 64), low.z + 1);
            int sector = 0;
            int floorFace = -1;
            const float floor = GetIndoorFloorZ(stand + Vec3f(0, 0, 40), &sector, &floorFace);
            if (sector == 0 || floorFace < 0 || floorFace == static_cast<int>(i) || std::abs(floor - low.z) > 1)
                continue;
            // Strafing right moves the party a quarter turn clockwise from where it faces.
            const int yaw = std::lround(std::atan2(direction.x, -direction.y) * 180 / std::numbers::pi);
            pParty->velocity = Vec3f();
            game.teleportTo(engine->_currentLoadedMapId, stand, yaw);
            pParty->velocity = Vec3f();
            game.pressKey(strafe);
            for (int frame = 0; frame < 16 && current_screen_type == SCREEN_GAME && !fired(); ++frame)
                game.tick();
            game.releaseKey(strafe);
            game.tick();
            if (fired())
                return;
        }
    }
    FAIL() << "No strafe reached a plate that runs event " << event;
}

void travelOutOfPlate(EngineController &game, std::string_view destination) {
    ASSERT_TRUE(current_screen_type == SCREEN_INPUT_BLV || current_screen_type == SCREEN_CHANGE_LOCATION);
    game.pressGuiButton("Transition_Yes");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(settle(game, pMapTable->GetMapInfo(destination)));
}

void lord(EngineController &game, int door, std::string_view prison, int house, int npc, int topic) {
    // Opens a lord's prison with the Ring of Keys, frees the lord and walks back out to the Plane Between Planes.
    ASSERT_NO_FATAL_FAILURE(go(game, door, prison));
    ASSERT_NO_FATAL_FAILURE(indoorHouse(game, 201, house, npc));
    ASSERT_NO_FATAL_FAILURE(say(game, npc, topic));
    EXPECT_EQ(pNPCStats->pNPCData[npc].house, static_cast<HouseId>(0));
    journey_test::closeToGame(game);
    ASSERT_NO_FATAL_FAILURE(go(game, 501, "pbp.odm"));
}

std::array<HouseId, 9> councilHouses() {
    static constexpr std::array<int, 9> council = {24, 25, 64, 65, 66, 67, 68, 69, 76};
    std::array<HouseId, 9> result;
    for (size_t i = 0; i < council.size(); ++i)
        result[i] = pNPCStats->pNPCData[council[i]].house;
    return result;
}

std::array<HouseId, 9> epilogueHouses(std::array<HouseId, 9> before) {
    // Where Ravenshore's arrival script sends the council for the alliances the party chose.
    static constexpr std::array<int, 9> council = {24, 25, 64, 65, 66, 67, 68, 69, 76};
    auto move = [&](int npc, int house) {
        before[std::ranges::find(council, npc) - council.begin()] = static_cast<HouseId>(house);
    };
    move(68, 183);
    move(24, 0);
    move(25, 0);
    if (has(22)) {
        move(66, 178);
    } else {
        move(65, 179);
        move(64, 0);
    }
    if (has(19)) {
        move(69, 180);
        move(76, 0);
    } else {
        move(67, 182);
    }
    return before;
}

void requireAlliances() {
    ASSERT_TRUE(has(23));
    ASSERT_NE(has(19), has(20));
    ASSERT_NE(has(21), has(22));
}

} // namespace fresh_campaign

GAME_TEST(MM8FreshCampaignProfile, DISABLED_00_FirstBoatToRavenshore) {
    // The island's ship carries the party and the letter to Ravenshore on the first crossing.
    namespace fc = fresh_campaign;
    ASSERT_NO_FATAL_FAILURE(fc::load(game));
    const MapId island = pMapTable->GetMapInfo("out01.odm");
    const MapId ravenshore = pMapTable->GetMapInfo("out02.odm");
    constexpr auto ship = static_cast<HouseId>(63);
    ASSERT_EQ(engine->_currentLoadedMapId, island);
    ASSERT_TRUE(fc::has(3));
    ASSERT_FALSE(fc::has(93));
    const auto &rules = mm8::travelRules();
    const auto &routes = rules.houseRoutes[std::to_underlying(ship) - mm8::kFirstTransportHouse];
    const auto choice = std::ranges::find_if(routes, [&](int route) {
        return route != mm8::kNoTransportRoute && static_cast<MapId>(rules.routes[route].map) == ravenshore;
    });
    ASSERT_NE(choice, routes.end());
    const auto &sails = rules.routes[*choice].days;

    auto reached = tapes.questBit(static_cast<QuestBit>(93));
    auto letter = tapes.totalItemCount(fc::letter);
    auto maps = tapes.map();
    auto gold = tapes.gold();
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(standAtEventFace(game, 183));
    const auto &hours = houseTable[ship];
    for (int wait = 0; !sails[pParty->uCurrentDayOfMonth % 7] || pParty->uCurrentHour < hours.uOpenTime ||
                       pParty->uCurrentHour >= hours.uCloseTime; ++wait) {
        ASSERT_LT(wait, 16);
        const bool today = sails[pParty->uCurrentDayOfMonth % 7] && pParty->uCurrentHour < hours.uOpenTime;
        game.pressAndReleaseKey(PlatformKey::KEY_R);
        game.tick();
        ASSERT_EQ(current_screen_type, SCREEN_REST);
        game.pressGuiButton(today ? "Rest_Wait1Hour" : "Rest_WaitTillDawn");
        game.tick();
        game.goToGame();
    }
    ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, "out01.odm", ship, 183));
    if (currentHouseNpc == -1) {
        const auto proprietor = std::ranges::find(houseNpcs, HOUSE_PROPRIETOR, &HouseNpcDesc::type);
        ASSERT_NE(proprietor, houseNpcs.end());
        game.pressGuiButton(fmt::format("House_Npc{}", proprietor - houseNpcs.begin()));
        game.tick();
    }
    game.pressGuiButton(fmt::format("HouseDialogue_Option{}", choice - routes.begin()));
    ASSERT_NO_FATAL_FAILURE(fc::settle(game, ravenshore));
    test.stopTaping();
    EXPECT_EQ(reached, tape(false, true));
    EXPECT_EQ(letter, tape(1));
    EXPECT_EQ(maps, tape(island, ravenshore));
    EXPECT_TRUE(std::ranges::any_of(gold.adjacentDeltas(), [](int64_t delta) { return delta < 0; }));
    ASSERT_TRUE(fc::has(3));
    ASSERT_NO_FATAL_FAILURE(fc::checkpoint(game, "fresh-first-boat"));
}

GAME_TEST(MM8FreshCampaignProfile, DISABLED_01_MinotaurAlliance) {
    // Thanys asks the party into the flooded lair, the lever drains it and Masul pledges the minotaurs.
    namespace fc = fresh_campaign;
    ASSERT_NO_FATAL_FAILURE(fc::load(game));
    ASSERT_TRUE(fc::has(59));
    ASSERT_TRUE(fc::has(18));
    ASSERT_FALSE(fc::has(23));
    ASSERT_NO_FATAL_FAILURE(fc::warp(game, "out08.odm"));
    ASSERT_NO_FATAL_FAILURE(fc::go(game, 501, "d24.blv"));
    const MapId lair = engine->_currentLoadedMapId;
    ASSERT_NO_FATAL_FAILURE(fc::indoorHouse(game, 203, 402, 70));
    ASSERT_NO_FATAL_FAILURE(fc::say(game, 70, 66));
    ASSERT_NO_FATAL_FAILURE(fc::say(game, 70, 67));
    EXPECT_TRUE(fc::has(30));
    journey_test::closeToGame(game);
    auto rescue = tapes.questBit(static_cast<QuestBit>(30));
    auto pulled = tapes.custom([=] { return mapVariable(lair, 9); });
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(fc::ready(game));
    clickEvent(game, 22);
    test.stopTaping();
    EXPECT_EQ(rescue, tape(true, false));
    EXPECT_EQ(pulled, tape<std::optional<int>>(0, 1));
    auto expected = fc::experience();
    for (auto &value : expected)
        value += 20000;
    ASSERT_NO_FATAL_FAILURE(fc::indoorHouse(game, 201, 183, 13));
    ASSERT_NO_FATAL_FAILURE(fc::say(game, 13, 65));
    EXPECT_TRUE(fc::has(23));
    EXPECT_FALSE(fc::has(18));
    EXPECT_EQ(fc::experience(), expected);
    journey_test::closeToGame(game);
    ASSERT_NO_FATAL_FAILURE(fc::go(game, 501, "out08.odm"));
    EXPECT_EQ(pNPCStats->pNPCData[13].house, static_cast<HouseId>(0)); // The lair's leave script sends Masul to the council.
    EXPECT_EQ(pNPCStats->pNPCData[68].house, static_cast<HouseId>(175));
    ASSERT_NO_FATAL_FAILURE(fc::checkpoint(game, "fresh-minotaur-alliance"));
}

GAME_TEST(MM8FreshCampaignProfile, DISABLED_02_DragonEgg) {
    // The minotaur alliance survives a relaunch, and the Dragon Leader's Egg comes out of its chest in the fortress.
    namespace fc = fresh_campaign;
    ASSERT_NO_FATAL_FAILURE(fc::load(game));
    ASSERT_TRUE(fc::has(23));
    EXPECT_EQ(pNPCStats->pNPCData[68].house, static_cast<HouseId>(175));
    ASSERT_EQ(fc::count(fc::egg), 0);
    ASSERT_NO_FATAL_FAILURE(fc::warp(game, "out08.odm"));
    ASSERT_NO_FATAL_FAILURE(fc::go(game, 502, "d25.blv"));
    ASSERT_NO_FATAL_FAILURE(fc::takeFromChest(game, 82, 1, fc::egg));
    ASSERT_NO_FATAL_FAILURE(fc::go(game, 501, "out08.odm"));
    EXPECT_EQ(fc::count(fc::egg), 1);
    ASSERT_NO_FATAL_FAILURE(fc::checkpoint(game, "fresh-dragon-egg"));
}

GAME_TEST(MM8FreshCampaignProfile, DISABLED_03N_NecromancerAlliance) {
    // Sandro asks for the Nightshade Brazier, the party takes it from the Temple of the Sun and brings it to his door.
    namespace fc = fresh_campaign;
    ASSERT_NO_FATAL_FAILURE(fc::load(game));
    ASSERT_TRUE(fc::has(14));
    ASSERT_FALSE(fc::has(19));
    ASSERT_FALSE(fc::has(20));
    ASSERT_NO_FATAL_FAILURE(fc::warp(game, "out06.odm"));
    ASSERT_NO_FATAL_FAILURE(fc::go(game, 501, "d19.blv"));
    ASSERT_NO_FATAL_FAILURE(fc::indoorHouse(game, 201, 180, 9));
    ASSERT_NO_FATAL_FAILURE(fc::say(game, 9, 94));
    ASSERT_NO_FATAL_FAILURE(fc::say(game, 9, 95));
    EXPECT_TRUE(fc::has(28));
    journey_test::closeToGame(game);
    ASSERT_NO_FATAL_FAILURE(fc::go(game, 501, "out06.odm"));
    ASSERT_NO_FATAL_FAILURE(fc::warp(game, "out07.odm"));
    ASSERT_NO_FATAL_FAILURE(fc::go(game, 501, "d22.blv"));
    ASSERT_NO_FATAL_FAILURE(fc::pickUp(game, fc::brazier));
    ASSERT_NO_FATAL_FAILURE(fc::go(game, 501, "out07.odm"));
    ASSERT_NO_FATAL_FAILURE(fc::warp(game, "out06.odm"));
    ASSERT_NO_FATAL_FAILURE(fc::go(game, 501, "d19.blv"));
    auto alliance = tapes.questBit(static_cast<QuestBit>(19));
    auto carried = tapes.totalItemCount(fc::brazier);
    auto gold = tapes.goldWord();
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(fc::indoorHouse(game, 201, 180, 9)); // The door takes the brazier before Sandro speaks.
    test.stopTaping();
    EXPECT_EQ(alliance, tape(false, true));
    EXPECT_EQ(carried, tape(1, 0));
    EXPECT_EQ(gold.delta(), 8000);
    EXPECT_FALSE(fc::has(14));
    EXPECT_FALSE(fc::has(15));
    EXPECT_FALSE(fc::has(28));
    EXPECT_EQ(pNPCStats->pNPCData[10].house, static_cast<HouseId>(0));
    journey_test::closeToGame(game);
    ASSERT_NO_FATAL_FAILURE(fc::go(game, 501, "out06.odm"));
    ASSERT_NO_FATAL_FAILURE(fc::checkpoint(game, "fresh-necromancer-alliance"));
}

GAME_TEST(MM8FreshCampaignProfile, DISABLED_03S_SunOfferAndDyson) {
    // Oskar asks for the Skeleton Transformer, and Dyson Leland joins in a slot the inn frees.
    namespace fc = fresh_campaign;
    ASSERT_NO_FATAL_FAILURE(fc::load(game));
    ASSERT_TRUE(fc::has(15));
    ASSERT_FALSE(fc::has(19));
    ASSERT_FALSE(fc::has(20));
    ASSERT_NO_FATAL_FAILURE(fc::warp(game, "out07.odm"));
    ASSERT_NO_FATAL_FAILURE(fc::go(game, 501, "d22.blv"));
    ASSERT_NO_FATAL_FAILURE(fc::indoorHouse(game, 201, 182, 37));
    ASSERT_NO_FATAL_FAILURE(fc::say(game, 37, 102));
    ASSERT_NO_FATAL_FAILURE(fc::say(game, 37, 103));
    EXPECT_TRUE(fc::has(26));
    EXPECT_FALSE(fc::has(20));
    journey_test::closeToGame(game);
    ASSERT_NO_FATAL_FAILURE(fc::go(game, 501, "out07.odm"));
    auto roster = tapes.custom([] { return fc::cp::activeRoster(*pParty); });
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(fc::dismiss(game, fc::witness));
    ASSERT_NO_FATAL_FAILURE(fc::warp(game, "out06.odm"));
    ASSERT_NO_FATAL_FAILURE(fc::go(game, 501, "d19.blv"));
    ASSERT_NO_FATAL_FAILURE(fc::indoorHouse(game, 203, 181, 11));
    ASSERT_NO_FATAL_FAILURE(fc::say(game, 11, 97));
    ASSERT_NO_FATAL_FAILURE(fc::say(game, 11, 98));
    EXPECT_TRUE(fc::has(89));
    EXPECT_TRUE(fc::has(90));
    ASSERT_EQ(pNPCStats->pNPCData[11].dialogue_4_evt_id, 634u);
    ASSERT_NO_FATAL_FAILURE(fc::say(game, 11, 634));
    ASSERT_NO_FATAL_FAILURE(journey_test::topic(game, DIALOGUE_MM8_RECRUIT_JOIN));
    test.stopTaping();
    EXPECT_EQ(roster, tape(fc::councilRoster(false), std::vector<size_t>{0, 2, 1, 7}, fc::councilRoster(true)));
    EXPECT_TRUE(pNPCStats->pNPCData[11].Hired());
    EXPECT_TRUE(fc::has(434));
    journey_test::closeToGame(game);
    ASSERT_NO_FATAL_FAILURE(fc::checkpoint(game, "fresh-dyson-recruited"));
}

GAME_TEST(MM8FreshCampaignProfile, DISABLED_04S_SunAlliance) {
    // Dyson is still in the party after a relaunch, the guild's levers open the Skeleton Transformer, he destroys it
    // and Oskar pledges the Temple of the Sun.
    namespace fc = fresh_campaign;
    ASSERT_NO_FATAL_FAILURE(fc::load(game));
    ASSERT_TRUE(fc::has(26));
    ASSERT_TRUE(pParty->pCharacters.activeIndexForRoster(fc::dyson));
    EXPECT_TRUE(pNPCStats->pNPCData[11].Hired());
    EXPECT_TRUE(fc::has(434));
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("d19.blv"));
    for (int lever : {20, 22, 21, 24, 23, 19, 25}) { // Each lever steps the guild's counter up by one, 25 sets it to 15.
        ASSERT_NO_FATAL_FAILURE(fc::ready(game));
        clickEvent(game, lever);
    }
    auto destroyed = tapes.questBit(static_cast<QuestBit>(27));
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(fc::strafeOntoPlate(game, 131, [] { return fc::has(27); }));
    test.stopTaping();
    EXPECT_EQ(destroyed, tape(false, true));
    journey_test::closeToGame(game);
    ASSERT_NO_FATAL_FAILURE(fc::go(game, 501, "out06.odm"));
    ASSERT_NO_FATAL_FAILURE(fc::warp(game, "out07.odm"));
    ASSERT_NO_FATAL_FAILURE(fc::go(game, 501, "d22.blv"));
    auto expected = fc::experience();
    for (auto &value : expected)
        value += 50000;
    const int gold = pParty->GetGold();
    ASSERT_NO_FATAL_FAILURE(fc::indoorHouse(game, 201, 182, 37));
    ASSERT_NO_FATAL_FAILURE(fc::say(game, 37, 103));
    EXPECT_TRUE(fc::has(20));
    EXPECT_FALSE(fc::has(26));
    EXPECT_EQ(fc::experience(), expected);
    EXPECT_EQ(pParty->GetGold(), gold + 10000);
    journey_test::closeToGame(game);
    ASSERT_NO_FATAL_FAILURE(fc::go(game, 501, "out07.odm"));
    ASSERT_NO_FATAL_FAILURE(fc::checkpoint(game, "fresh-sun-alliance"));
}

GAME_TEST(MM8FreshCampaignProfile, DISABLED_05D_DragonAlliance) {
    // Deftclaw asks for his egg back and pledges the dragons when the party hands it over.
    namespace fc = fresh_campaign;
    ASSERT_NO_FATAL_FAILURE(fc::load(game));
    ASSERT_NE(fc::has(19), fc::has(20));
    ASSERT_EQ(fc::count(fc::egg), 1);
    ASSERT_NO_FATAL_FAILURE(fc::warp(game, "out05.odm"));
    ASSERT_NO_FATAL_FAILURE(fc::go(game, 502, "d17.blv"));
    ASSERT_NO_FATAL_FAILURE(fc::indoorHouse(game, 201, 178, 21));
    ASSERT_NO_FATAL_FAILURE(fc::say(game, 21, 48));
    ASSERT_NO_FATAL_FAILURE(fc::say(game, 21, 49));
    EXPECT_TRUE(fc::has(33));
    auto alliances = tapes.custom(fc::cp::alliances);
    auto roster = tapes.custom([] { return fc::cp::activeRoster(*pParty); });
    auto parley = tapes.questBit(static_cast<QuestBit>(33));
    auto carried = tapes.totalItemCount(fc::egg);
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(fc::say(game, 21, 49));
    test.stopTaping();
    ASSERT_GT(alliances.size(), 0u);
    const bool temple = alliances.front().temple;
    EXPECT_EQ(alliances, tape(fc::cp::Alliances{!temple, temple, false, false, true}, fc::cp::Alliances{!temple, temple, false, true, true}));
    EXPECT_EQ(roster, tape(fc::councilRoster(temple)));
    EXPECT_EQ(parley, tape(true, false));
    EXPECT_EQ(carried, tape(1, 0));
    journey_test::closeToGame(game);
    ASSERT_NO_FATAL_FAILURE(fc::go(game, 501, "out05.odm"));
    ASSERT_NO_FATAL_FAILURE(fc::checkpoint(game, "fresh-dragon-alliance"));
}

GAME_TEST(MM8FreshCampaignProfile, DISABLED_05H_HunterAlliance) {
    // Sir Charles Quixote takes the egg instead and pledges the dragon hunters.
    namespace fc = fresh_campaign;
    ASSERT_NO_FATAL_FAILURE(fc::load(game));
    ASSERT_NE(fc::has(19), fc::has(20));
    ASSERT_EQ(fc::count(fc::egg), 1);
    ASSERT_NO_FATAL_FAILURE(fc::warp(game, "out05.odm"));
    ASSERT_NO_FATAL_FAILURE(fc::go(game, 501, "d16.blv"));
    ASSERT_NO_FATAL_FAILURE(fc::indoorHouse(game, 201, 179, 19));
    ASSERT_NO_FATAL_FAILURE(fc::say(game, 19, 63));
    ASSERT_NO_FATAL_FAILURE(fc::say(game, 19, 64));
    EXPECT_TRUE(fc::has(31));
    auto alliance = tapes.questBit(static_cast<QuestBit>(21));
    auto carried = tapes.totalItemCount(fc::egg);
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(fc::say(game, 19, 64));
    test.stopTaping();
    EXPECT_EQ(alliance, tape(false, true));
    EXPECT_EQ(carried, tape(1, 0));
    EXPECT_FALSE(fc::has(22));
    journey_test::closeToGame(game);
    ASSERT_NO_FATAL_FAILURE(fc::go(game, 501, "out05.odm"));
    ASSERT_NO_FATAL_FAILURE(fc::checkpoint(game, "fresh-hunter-alliance"));
}

GAME_TEST(MM8FreshCampaignProfile, DISABLED_06_CouncilFormed) {
    // The three alliances form the council, and Elgar sends the party against the Regnan fleet.
    namespace fc = fresh_campaign;
    ASSERT_NO_FATAL_FAILURE(fc::load(game));
    ASSERT_NO_FATAL_FAILURE(fc::requireAlliances());
    ASSERT_FALSE(fc::has(34));
    auto alliances = tapes.custom(fc::cp::alliances);
    auto roster = tapes.custom([] { return fc::cp::activeRoster(*pParty); });
    auto formed = tapes.questBit(static_cast<QuestBit>(34));
    auto fleet = tapes.questBit(static_cast<QuestBit>(36));
    auto maps = tapes.map();
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(fc::warp(game, "out01.odm"));
    EXPECT_THROW(fc::use(game, 502), Exception); // The pirate outpost's door stays hidden until the council sends the party.
    ASSERT_NO_FATAL_FAILURE(fc::warp(game, "out02.odm"));
    ASSERT_NO_FATAL_FAILURE(fc::enterCouncil(game));
    EXPECT_FALSE(fc::has(13));
    ASSERT_NO_FATAL_FAILURE(fc::say(game, 53, 106));
    ASSERT_NO_FATAL_FAILURE(fc::say(game, 53, 107));
    journey_test::closeToGame(game);
    test.stopTaping();
    EXPECT_EQ(formed, tape(false, true));
    EXPECT_EQ(fleet, tape(false, true));
    EXPECT_MISSES(maps, pMapTable->GetMapInfo("d06.blv"));
    EXPECT_CONTAINS(maps, pMapTable->GetMapInfo("out01.odm"));
    ASSERT_NO_FATAL_FAILURE(fc::expectCoalition(alliances, roster));
    ASSERT_NO_FATAL_FAILURE(fc::checkpoint(game, "fresh-council-formed"));
}

GAME_TEST(MM8FreshCampaignProfile, DISABLED_07_PirateKeyToRegna) {
    // The council's errand opens the pirate outpost on the island. Its leader's key opens the sub pen, which comes out on Regna.
    namespace fc = fresh_campaign;
    ASSERT_NO_FATAL_FAILURE(fc::load(game));
    ASSERT_TRUE(fc::has(36));
    ASSERT_EQ(fc::count(fc::pirateKey), 0);
    ASSERT_NO_FATAL_FAILURE(fc::warp(game, "out01.odm"));
    auto key = tapes.totalItemCount(fc::pirateKey);
    auto maps = tapes.map();
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(fc::go(game, 502, "d06.blv"));
    ASSERT_NO_FATAL_FAILURE(fc::ready(game));
    ASSERT_NO_FATAL_FAILURE(fc::clickFloorEvent(game, 451)); // Without the leader's key the sub pen hatch stays shut.
    ASSERT_NO_FATAL_FAILURE(fc::lootPirateKey(game));
    ASSERT_NO_FATAL_FAILURE(fc::go(game, 451, "d34.blv"));
    ASSERT_NO_FATAL_FAILURE(fc::go(game, 501, "out13.odm"));
    test.stopTaping();
    EXPECT_EQ(key, tape(0, 1));
    EXPECT_EQ(maps, tape(pMapTable->GetMapInfo("out01.odm"), pMapTable->GetMapInfo("d06.blv"), pMapTable->GetMapInfo("d34.blv"),
                         pMapTable->GetMapInfo("out13.odm")));
    ASSERT_NO_FATAL_FAILURE(fc::checkpoint(game, "fresh-regna-reached"));
}

GAME_TEST(MM8FreshCampaignProfile, DISABLED_08_RegnanFleetSunk) {
    // The Cannonball of Dominion from the Regnan pirate fortress goes into the cannon, and the cannon sinks the fleet.
    namespace fc = fresh_campaign;
    ASSERT_NO_FATAL_FAILURE(fc::load(game));
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out13.odm"));
    ASSERT_FALSE(fc::has(37));
    ASSERT_NO_FATAL_FAILURE(fc::go(game, 502, "d32.blv"));
    ASSERT_NO_FATAL_FAILURE(fc::takeFromChest(game, 100, 19, fc::cannonball));
    ASSERT_NO_FATAL_FAILURE(fc::go(game, 501, "out13.odm"));
    auto sunk = tapes.questBit(static_cast<QuestBit>(37));
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(fc::ready(game));
    clickEvent(game, 451);
    EXPECT_EQ(fc::count(fc::cannonball), 0);
    for (int frame = 0; frame < 6000 && !fc::has(37); ++frame)
        game.tick(); // The cannon's timer fires its three volleys.
    test.stopTaping();
    EXPECT_EQ(sunk, tape(false, true));
    EXPECT_EQ(pNPCStats->pNPCData[24].house, static_cast<HouseId>(277));
    EXPECT_EQ(pNPCStats->pNPCData[25].house, static_cast<HouseId>(277));
    ASSERT_NO_FATAL_FAILURE(fc::checkpoint(game, "fresh-fleet-sunk"));
}

GAME_TEST(MM8FreshCampaignProfile, DISABLED_09_CouncilRewardAndHeartsQuest) {
    // Elgar pays for the fleet and sends the party to Xanthor, who asks for the four elemental hearts.
    namespace fc = fresh_campaign;
    ASSERT_NO_FATAL_FAILURE(fc::load(game));
    ASSERT_TRUE(fc::has(37));
    auto expected = fc::experience();
    for (auto &value : expected)
        value += 100000;
    const int gold = pParty->GetGold();
    ASSERT_NO_FATAL_FAILURE(fc::warp(game, "out02.odm"));
    ASSERT_NO_FATAL_FAILURE(fc::enterCouncil(game));
    ASSERT_NO_FATAL_FAILURE(fc::say(game, 53, 107));
    EXPECT_TRUE(fc::has(38));
    EXPECT_FALSE(fc::has(36));
    EXPECT_EQ(fc::experience(), expected);
    EXPECT_EQ(pParty->GetGold(), gold + 10000);
    ASSERT_NO_FATAL_FAILURE(fc::say(game, 53, 109));
    ASSERT_NO_FATAL_FAILURE(fc::say(game, 53, 110));
    EXPECT_TRUE(fc::has(91));
    EXPECT_EQ(pNPCStats->pNPCData[23].house, static_cast<HouseId>(276));
    ASSERT_NO_FATAL_FAILURE(fc::outdoorHouse(game, "out02.odm", 276, 75, 23));
    ASSERT_NO_FATAL_FAILURE(fc::say(game, 23, 152));
    EXPECT_TRUE(fc::has(92));
    ASSERT_NO_FATAL_FAILURE(fc::say(game, 23, 153));
    for (int quest : {41, 42, 43, 44})
        EXPECT_TRUE(fc::has(quest));
    journey_test::closeToGame(game);
    ASSERT_NO_FATAL_FAILURE(fc::checkpoint(game, "fresh-hearts-quest"));
}

GAME_TEST(MM8FreshCampaignProfile, DISABLED_10_FireAndAirHearts) {
    // The Hearts of Fire and Air lie in the inner sanctums of their planes.
    namespace fc = fresh_campaign;
    ASSERT_NO_FATAL_FAILURE(fc::load(game));
    ASSERT_TRUE(fc::has(41));
    ASSERT_NO_FATAL_FAILURE(fc::warp(game, "out04.odm"));
    ASSERT_NO_FATAL_FAILURE(fc::go(game, 504, "elemf.odm"));
    ASSERT_NO_FATAL_FAILURE(fc::go(game, 501, "d29.blv"));
    ASSERT_NO_FATAL_FAILURE(fc::pickUp(game, fc::hearts[0]));
    ASSERT_NO_FATAL_FAILURE(fc::go(game, 501, "elemf.odm"));
    ASSERT_NO_FATAL_FAILURE(fc::warp(game, "out07.odm"));
    ASSERT_NO_FATAL_FAILURE(fc::go(game, 503, "elema.odm"));
    ASSERT_NO_FATAL_FAILURE(fc::go(game, 501, "d27.blv"));
    ASSERT_NO_FATAL_FAILURE(fc::pickUp(game, fc::hearts[2]));
    ASSERT_NO_FATAL_FAILURE(fc::go(game, 501, "elema.odm"));
    EXPECT_EQ(fc::count(fc::hearts[0]), 1);
    EXPECT_EQ(fc::count(fc::hearts[2]), 1);
    ASSERT_NO_FATAL_FAILURE(fc::checkpoint(game, "fresh-fire-and-air-hearts"));
}

GAME_TEST(MM8FreshCampaignProfile, DISABLED_11_WaterAndEarthHearts) {
    // The Hearts of Water and Earth lie on the ground of their planes.
    namespace fc = fresh_campaign;
    ASSERT_NO_FATAL_FAILURE(fc::load(game));
    ASSERT_EQ(fc::count(fc::hearts[0]), 1);
    ASSERT_EQ(fc::count(fc::hearts[2]), 1);
    ASSERT_NO_FATAL_FAILURE(fc::warp(game, "out08.odm"));
    ASSERT_NO_FATAL_FAILURE(fc::go(game, 508, "elemw.odm"));
    ASSERT_NO_FATAL_FAILURE(fc::pickUp(game, fc::hearts[1]));
    ASSERT_NO_FATAL_FAILURE(fc::warp(game, "out01.odm"));
    ASSERT_NO_FATAL_FAILURE(fc::go(game, 505, "eleme.blv"));
    ASSERT_NO_FATAL_FAILURE(fc::pickUp(game, fc::hearts[3]));
    for (ItemId heart : fc::hearts)
        EXPECT_EQ(fc::count(heart), 1);
    ASSERT_NO_FATAL_FAILURE(fc::checkpoint(game, "fresh-four-hearts"));
}

GAME_TEST(MM8FreshCampaignProfile, DISABLED_12_ConfluxKeyAndCrystal) {
    // Xanthor's door trades the hearts for the Conflux Key, the key opens Escaton's Crystal, the crystals lit in the
    // shown order open its exit plate, and the plate leads to the Plane Between Planes.
    namespace fc = fresh_campaign;
    ASSERT_NO_FATAL_FAILURE(fc::load(game));
    for (ItemId heart : fc::hearts)
        ASSERT_EQ(fc::count(heart), 1);
    auto key = tapes.totalItemCount(fc::confluxKey);
    auto opened = tapes.questBit(static_cast<QuestBit>(46));
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(fc::outdoorHouse(game, "out02.odm", 276, 75, 23));
    test.stopTaping();
    EXPECT_EQ(key, tape(0, 1));
    EXPECT_EQ(opened, tape(false, true));
    for (ItemId heart : fc::hearts)
        EXPECT_EQ(fc::count(heart), 0);
    journey_test::closeToGame(game);
    ASSERT_NO_FATAL_FAILURE(fc::go(game, 504, "d10.blv"));
    ASSERT_NO_FATAL_FAILURE(fc::ready(game));
    for (int event : {152, 153, 154, 155, 153, 155, 154, 153, 154, 153})
        clickEvent(game, event);
    EXPECT_EQ(engine->_persistentVariables.mapVars[10], 10); // The exit plate compares this variable.
    ASSERT_NO_FATAL_FAILURE(fc::strafeOntoPlate(game, 502, [] {
        return current_screen_type == SCREEN_INPUT_BLV || current_screen_type == SCREEN_CHANGE_LOCATION;
    }));
    ASSERT_NO_FATAL_FAILURE(fc::travelOutOfPlate(game, "pbp.odm"));
    ASSERT_NO_FATAL_FAILURE(fc::checkpoint(game, "fresh-plane-between-planes"));
}

GAME_TEST(MM8FreshCampaignProfile, DISABLED_13_EscatonsRiddles) {
    // Escaton's three riddles, answered as typed text, earn the Ring of Keys and the four lords' rescue quests.
    namespace fc = fresh_campaign;
    ASSERT_NO_FATAL_FAILURE(fc::load(game));
    ASSERT_TRUE(fc::has(46));
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("pbp.odm"));
    ASSERT_NO_FATAL_FAILURE(fc::go(game, 501, "d35.blv"));
    ASSERT_NO_FATAL_FAILURE(fc::indoorHouse(game, 201, 184, 26));
    ASSERT_NO_FATAL_FAILURE(fc::say(game, 26, 159));
    ASSERT_NO_FATAL_FAILURE(fc::say(game, 26, 163));
    for (int riddle : {164, 165, 166}) {
        SCOPED_TRACE(riddle);
        if (pNPCStats->pNPCData[26].dialogue_4_evt_id == 171) // Each answer puts the riddles behind this topic again.
            ASSERT_NO_FATAL_FAILURE(fc::say(game, 26, 171));
        ASSERT_NO_FATAL_FAILURE(fc::say(game, 26, riddle));
        ASSERT_EQ(current_screen_type, SCREEN_BRANCHLESS_NPC_DIALOG);
        ASSERT_NE(pGUIWindow_BranchlessDialogue, nullptr);
        const auto *question = pGUIWindow_BranchlessDialogue->mm8Question();
        ASSERT_NE(question, nullptr);
        ASSERT_NO_FATAL_FAILURE(fc::typeAnswer(game, question->answer1));
        game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
        game.tick(2);
        ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    }
    for (int quest : {48, 50, 52, 54})
        EXPECT_TRUE(fc::has(quest));
    EXPECT_EQ(fc::count(fc::ringOfKeys), 1);
    journey_test::closeToGame(game);
    ASSERT_NO_FATAL_FAILURE(fc::go(game, 501, "pbp.odm"));
    ASSERT_NO_FATAL_FAILURE(fc::checkpoint(game, "fresh-ring-of-keys"));
}

GAME_TEST(MM8FreshCampaignProfile, DISABLED_14_FourLords) {
    // The Ring of Keys opens the four prisons, and the fourth lord freed ends the war.
    namespace fc = fresh_campaign;
    ASSERT_NO_FATAL_FAILURE(fc::load(game));
    ASSERT_EQ(fc::count(fc::ringOfKeys), 1);
    ASSERT_NO_FATAL_FAILURE(fc::ready(game));
    ASSERT_TRUE(pParty->pCharacters[0].inventory.find(fc::ringOfKeys));
    auto ended = tapes.questBit(static_cast<QuestBit>(56));
    auto lords = tapes.custom(fc::lordsFreed);
    auto alliances = tapes.custom(fc::cp::alliances);
    auto roster = tapes.custom([] { return fc::cp::activeRoster(*pParty); });
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(fc::lord(game, 502, "d36.blv", 439, 30, 167));
    ASSERT_NO_FATAL_FAILURE(fc::lord(game, 503, "d37.blv", 442, 27, 170));
    ASSERT_NO_FATAL_FAILURE(fc::lord(game, 504, "d38.blv", 440, 28, 168));
    ASSERT_FALSE(fc::has(56));
    ASSERT_NO_FATAL_FAILURE(fc::lord(game, 505, "d39.blv", 441, 29, 169));
    test.stopTaping();
    EXPECT_EQ(ended, tape(false, true));
    using Lords = std::array<bool, 4>;
    EXPECT_EQ(lords, tape(Lords{false, false, false, false}, Lords{false, false, false, true}, Lords{true, false, false, true},
        Lords{true, false, true, true}, Lords{true, true, true, true}));
    ASSERT_NO_FATAL_FAILURE(fc::expectCoalition(alliances, roster));
    ASSERT_NO_FATAL_FAILURE(fc::checkpoint(game, "fresh-four-lords"));
}

GAME_TEST(MM8FreshCampaignProfile, DISABLED_15_Ending) {
    // The ending returns the party to Ravenshore and leaves the main menu and the pre-finale save usable.
    namespace fc = fresh_campaign;
    ASSERT_NO_FATAL_FAILURE(fc::load(game));
    ASSERT_TRUE(fc::has(56));
    ASSERT_FALSE(fc::has(228));
    ASSERT_NO_FATAL_FAILURE(fc::requireAlliances());
    const MapId planes = pMapTable->GetMapInfo("pbp.odm");
    const MapId ravenshore = pMapTable->GetMapInfo("out02.odm");
    ASSERT_EQ(engine->_currentLoadedMapId, planes);
    engine->config->gameplay.QuickSavesCount.setValue(4); // The next quicksave wraps to the first slot.
    game.pressAndReleaseKey(keyboardActionMapping->keyFor(INPUT_ACTION_QUICK_SAVE));
    game.tick();
    constexpr std::string_view preFinaleSlot = "quicksave0.mm8";
    constexpr std::string_view preFinalePath = "saves/quicksave0.mm8";
    ASSERT_TRUE(ufs->exists(preFinalePath));
    const auto preFinaleBytes = Blob::copy(ufs->read(preFinalePath));
    const auto preFinale = journey_test::saved(preFinaleSlot);
    ASSERT_EQ(preFinale->header().mapName(), "pbp.odm");
    ASSERT_TRUE(preFinale->party()._questBits[static_cast<QuestBit>(56)]);
    ASSERT_FALSE(preFinale->party()._questBits[static_cast<QuestBit>(228)]);

    const auto expectedHouses = fc::epilogueHouses(fc::councilHouses());
    auto houses = tapes.custom(fc::councilHouses);
    auto ending = tapes.questBit(static_cast<QuestBit>(228));
    auto ended = tapes.questBit(static_cast<QuestBit>(56));
    auto lords = tapes.custom(fc::lordsFreed);
    auto alliances = tapes.custom(fc::cp::alliances);
    auto roster = tapes.custom([] { return fc::cp::activeRoster(*pParty); });
    auto total = tapes.totalExperience();
    auto screens = tapes.screen();
    auto maps = tapes.map();
    auto position = tapes.custom([] { return pParty->pos.xy(); });
    auto movies = tapes.videoRequests();
    auto farewell = tapes.messageBoxes();
    const std::string farewellText = fmt::format("{}\n \n{}\n \n{}", localization->str(static_cast<LstrId>(151)),
        localization->str(static_cast<LstrId>(118)), localization->str(static_cast<LstrId>(167)));
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(fc::go(game, 506, "d10.blv"));
    ASSERT_NO_FATAL_FAILURE(fc::go(game, 501, "out02.odm", SCREEN_GAMEOVER_WINDOW));
    ASSERT_EQ(current_screen_type, SCREEN_GAMEOVER_WINDOW);
    for (int frame = 0; frame < 10 && !ufs->exists("MM8_Win.Pcx"); ++frame)
        game.tick(); // The ending movie plays first, then the certificate is drawn and saved.
    ASSERT_TRUE(ufs->exists("MM8_Win.Pcx"));
    EXPECT_CONTAINS(movies.flatten(), "wingame");
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick();
    EXPECT_EQ(total.delta(), 0);
    EXPECT_MISSES(farewell.flatten(), farewellText);
    game.tick(51); // The certificate ignores input for its first five seconds.
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAMEOVER_WINDOW);
    EXPECT_CONTAINS(farewell.flatten(), farewellText);
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick();
    game.skipLoadingScreen();
    game.tick();
    test.stopTaping();
    EXPECT_EQ(ending, tape(false, true));
    EXPECT_EQ(maps, tape(planes, pMapTable->GetMapInfo("d10.blv"), ravenshore));
    EXPECT_EQ(ended, tape(true));
    EXPECT_EQ(lords, tape(std::array{true, true, true, true}));
    ASSERT_NO_FATAL_FAILURE(fc::expectCoalition(alliances, roster));
    EXPECT_EQ(movies.flatten(), tape<std::string>("wingame"));
    EXPECT_EQ(houses.back(), expectedHouses);
    EXPECT_EQ(total.delta(), 100000 * static_cast<int64_t>(pParty->pCharacters.size()));
    EXPECT_CONTAINS(screens, SCREEN_GAMEOVER_WINDOW);
    EXPECT_EQ(screens.frontBack(), tape(SCREEN_GAME, SCREEN_GAME));
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(engine->_currentLoadedMapId, ravenshore);
    const auto start = MapDestination(ravenshore, MAP_START_POINT_PARTY).resolvePlacement();
    ASSERT_TRUE(start);
    EXPECT_EQ(position.back(), start->pos.xy());

    auto menus = tapes.custom([] { return GetCurrentMenuID(); });
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(fc::checkpoint(game, "fresh-ending"));
    EXPECT_CONTAINS(screens, SCREEN_MENU);
    ASSERT_EQ(menus.back(), MENU_MAIN);
    const auto finishedBytes = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto filesBeforeCredits = profileSaveFiles();
    auto music = tapes.music();
    auto quads = tapes.hudQuads();
    game.pressGuiButton("MainMenu_Credits");
    for (int frame = 0; frame < 10 && current_screen_type != SCREEN_CREATORS; ++frame)
        game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_CREATORS);
    game.tick();
    const auto scroll = quads.flatten().filter([](const DrawnQuad &quad) { return quad.texture.empty() && quad.position.x == 389; });
    ASSERT_GE(scroll.size(), 2u);
    EXPECT_LT(scroll.back().position.y, scroll.front().position.y);
    EXPECT_CONTAINS(menus, MENU_CREDITSPROC);
    EXPECT_CONTAINS(music.flatten(), MUSIC_CREDITS);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    for (int frame = 0; frame < 10 && GetCurrentMenuID() != MENU_MAIN; ++frame)
        game.tick();
    ASSERT_EQ(menus.back(), MENU_MAIN);
    EXPECT_TRUE(profileSaveFiles() == filesBeforeCredits);

    ASSERT_TRUE(ufs->read(preFinalePath).str() == preFinaleBytes.str());
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, preFinaleSlot));
    EXPECT_CONTAINS(screens, SCREEN_LOADGAME);
    EXPECT_EQ(screens.back(), SCREEN_GAME);
    EXPECT_EQ(maps.back(), planes);
    EXPECT_TRUE(ended.back());
    EXPECT_FALSE(ending.back());
    EXPECT_EQ(total.back(), total.front());

    game.goToMainMenu();
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    test.stopTaping();
    EXPECT_CONTAINS(screens, SCREEN_PARTY_CREATION);
    EXPECT_EQ(maps.back(), pMapTable->GetMapInfo("out01.odm"));
    EXPECT_FALSE(ending.back());
    EXPECT_FALSE(ended.back());
    EXPECT_TRUE(ufs->read(preFinalePath).str() == preFinaleBytes.str());
    EXPECT_TRUE(ufs->read("saves/save000.mm8").str() == finishedBytes.str());
}

GAME_TEST(MM8FreshCampaignProfile, DISABLED_16_VerifyEnding) {
    // The epilogue survives relaunch and a return to Ravenshore without replaying the movie or granting XP again.
    namespace fc = fresh_campaign;
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    ASSERT_NO_FATAL_FAILURE(fc::load(game));
    ASSERT_TRUE(fc::has(228));
    ASSERT_NO_FATAL_FAILURE(fc::requireAlliances());
    const auto houses = fc::councilHouses();
    EXPECT_EQ(houses, fc::epilogueHouses(houses));
    ASSERT_NO_FATAL_FAILURE(fc::go(game, 503, "d09.blv"));
    const auto xp = fc::experience();
    auto screens = tapes.screen();
    auto movies = tapes.videoRequests();
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(fc::go(game, 501, "out02.odm"));
    test.stopTaping();
    EXPECT_MISSES(screens, SCREEN_GAMEOVER_WINDOW);
    EXPECT_MISSES(movies.flatten(), "wingame");
    EXPECT_EQ(fc::experience(), xp);
    EXPECT_EQ(fc::councilHouses(), houses);
    EXPECT_TRUE(ufs->read("saves/save000.mm8").str() == primary.str());

    const auto files = profileSaveFiles();
    auto menu = tapes.custom([] { return GetCurrentMenuID(); });
    test.startTaping();
    game.tick();
    game.goToMainMenu();
    game.pressGuiButton("MainMenu_Credits");
    for (int frame = 0; frame < 10 && current_screen_type != SCREEN_CREATORS; ++frame)
        game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_CREATORS);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    for (int frame = 0; frame < 10 && GetCurrentMenuID() != MENU_MAIN; ++frame)
        game.tick();
    test.stopTaping();
    EXPECT_EQ(menu.front(), MENU_NONE);
    EXPECT_CONTAINS(menu, MENU_CREDITSPROC);
    EXPECT_EQ(menu.back(), MENU_MAIN);
    EXPECT_TRUE(profileSaveFiles() == files);
}
