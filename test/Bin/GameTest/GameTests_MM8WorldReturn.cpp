#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <memory>
#include <numbers>
#include <optional>
#include <ostream>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8BankTempleTestHelpers.h"
#include "MM8BountyTestHelpers.h"
#include "MM8ChestTestHelpers.h"
#include "MM8ProfileTestHelpers.h"

#include "Engine/Engine.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8TravelRules.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8MapDecode.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "Engine/Tables/MapTable.h"
#include "GUI/GUIProgressBar.h"
#include "GUI/GUIWindow.h"
#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static constexpr int east = 2; // MM8-Rel.exe's border table runs north, south, east, west.
static constexpr int west = 3;
static constexpr HouseId cathedralOfNight = static_cast<HouseId>(78); // Shadowspire's temple.
static constexpr HouseId blackCompany = static_cast<HouseId>(112); // Shadowspire's tavern.
static constexpr HouseId kesselsKantina = static_cast<HouseId>(108); // A Ravenshore tavern.
static constexpr int chestEvent = 82;
static constexpr int chest = 1; // The chest event 82 opens, with random items and a trap.
static constexpr int dungeonDoor = 501; // Shadowspire's door to d19.blv, and d19.blv's way out.
static constexpr MonsterId necromancer = static_cast<MonsterId>(56);

using Respawns = std::pair<int, int>; // How often a map refilled, and the day count of its last refill.

struct Loot {
    std::vector<int> items; // The IDs of the items in the chest, sorted.
    bool trapped = false;
    friend bool operator==(const Loot &, const Loot &) = default;
};

void PrintTo(const Loot &loot, std::ostream *stream) {
    *stream << loot.items.size() << " items, " << (loot.trapped ? "trapped" : "untrapped") << ":";
    for (int item : loot.items)
        *stream << " " << item;
}

static Loot looted(const Loot &stocked, ItemId taken) {
    // The chest's contents once its trap is gone and the item is taken.
    Loot result = {stocked.items, false};
    if (auto found = std::ranges::find(result.items, std::to_underlying(taken)); found != result.items.end())
        result.items.erase(found);
    return result;
}

static bool onMap(MapId map) {
    // Loading can publish the new map ID before the level is complete.
    return engine->_currentLoadedMapId == map && uCurrentlyLoadedLevelType == LEVEL_OUTDOOR && uGameState == GAME_STATE_PLAYING &&
        !pGameLoadingUI_ProgressBar->IsActive();
}

static TestTape<std::optional<Respawns>> respawnTape(CommonTapeRecorder &tapes, MapId map) {
    return tapes.custom([map]() -> std::optional<Respawns> {
        return onMap(map) ? std::optional(Respawns(pOutdoor->ddm.respawnCount, pOutdoor->ddm.lastRespawnDay)) : std::nullopt;
    });
}

static TestTape<std::optional<bool>> aliveTape(CommonTapeRecorder &tapes, MapId map, int actor) {
    return tapes.custom([map, actor]() -> std::optional<bool> {
        if (!onMap(map) || static_cast<size_t>(actor) >= pActors.size())
            return std::nullopt;
        return pActors[actor].hp > 0;
    });
}

static TestTape<std::optional<Loot>> chestTape(CommonTapeRecorder &tapes, MapId map) {
    return tapes.custom([map]() -> std::optional<Loot> {
        if (!onMap(map) || chest >= std::ssize(vChests))
            return std::nullopt;
        Loot result = {{}, vChests[chest].Trapped()};
        for (InventoryEntry entry : vChests[chest].inventory.entries())
            result.items.push_back(std::to_underlying(entry->itemId));
        std::ranges::sort(result.items);
        return result;
    });
}

static TestTape<int> reputationTape(CommonTapeRecorder &tapes) {
    return tapes.custom([reputation = 0]() mutable {
        if (uCurrentlyLoadedLevelType != LEVEL_NULL) // A loading frame has no map to read the reputation from.
            reputation = pParty->GetPartyReputation();
        return reputation;
    });
}

static int shadowspireNecromancer() {
    // One of Shadowspire's Necromancers.
    for (size_t i = 0; i < pActors.size(); ++i)
        if (pActors[i].monsterInfo.id == necromancer && pActors[i].CanAct())
            return static_cast<int>(i);
    throw Exception("No Necromancer stands in Shadowspire");
}

static Pointi firstChestItemCell() {
    for (InventoryEntry entry : vChests[chest].inventory.entries())
        if (entry.zone() == INVENTORY_ZONE_GRID && !entry->isGold())
            return entry.geometry().topLeft();
    throw Exception("Shadowspire's chest shows no item on its grid");
}

static void useEventFace(EngineController &game, int event, const std::function<bool()> &done) {
    // Stands the party at each face that runs the event, from either side and at several distances and pitches, and
    // presses Space, then clicks the face, until the game does what the caller waits for. The placement is a fixture.
    const MapId map = engine->_currentLoadedMapId;
    const bool indoor = uCurrentlyLoadedLevelType == LEVEL_INDOOR;
    const auto &faces = indoor ? pIndoor->faces : pOutdoor->faces;
    const auto &vertices = indoor ? pIndoor->vertices : pOutdoor->vertices;
    game.goToGame();
    for (size_t i = 0; i < faces.size(); ++i) {
        const BLVFace face = faces[i];
        if (face.eventId != event || !face.Visible() || !face.Clickable() || (face.attributes & FACE_EVENT_IS_HINT) ||
            face.facePlane.normal.xy().length() < 0.5f)
            continue;
        const Vec3f center = face.boundingBox.center();
        float floor = center.z;
        for (int vertex : face.vertexIds)
            floor = std::min(floor, vertices[vertex].z); // Face bounds include a below-floor margin.
        const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        for (const Vec2f approach : {normal, -normal}) {
            for (int distance : {180, 80, 320}) {
                const Vec3f stand(center.x + approach.x * distance, center.y + approach.y * distance, floor + 1);
                if (indoor && !pIndoor->GetSector(stand))
                    continue;
                const Vec2f delta = center.xy() - stand.xy();
                const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
                const int aim = std::clamp<int>(std::lround(std::atan2(center.z - stand.z - pParty->eyeLevel, delta.length()) *
                    180 / std::numbers::pi), -40, 40);
                for (int pitch : {aim, 0, -20}) {
                    pParty->velocity = Vec3f();
                    game.teleportTo(map, stand, yaw, pitch);
                    pParty->velocity = Vec3f();
                    if ((pParty->pos.xy() - stand.xy()).length() > 96)
                        continue; // The map moved the party off this placement.
                    pressSpace(game);
                    if (done())
                        return;
                    game.goToGame();
                    try {
                        game.pointMouseAtFace(i);
                        game.pressAndReleaseButton(BUTTON_LEFT);
                        game.tick();
                    } catch (const Exception &) {
                        // The face isn't under any point of the view from here. The next placement may see it.
                    }
                    if (done())
                        return;
                    game.goToGame();
                }
            }
        }
    }
    throw Exception("No face running event {} on {} accepted input", event, pMapTable->pInfos[map].fileName);
}

static void takeDungeonDoor(EngineController &game, MapId destination) {
    // Uses the current map's door to or from d19.blv, confirms the trip and waits for the party to stand in the other map.
    const MapId map = engine->_currentLoadedMapId;
    useEventFace(game, dungeonDoor, [map] {
        return current_screen_type == SCREEN_INPUT_BLV || engine->_currentLoadedMapId != map || uGameState == GAME_STATE_CHANGE_LOCATION ||
            pGameLoadingUI_ProgressBar->IsActive();
    });
    if (current_screen_type == SCREEN_INPUT_BLV) {
        game.pressGuiButton("Transition_Yes");
        game.tick();
    }
    for (int frame = 0; frame < 120; ++frame) {
        if (pGameLoadingUI_ProgressBar->IsActive())
            game.skipLoadingScreen();
        if (engine->_currentLoadedMapId == destination && current_screen_type == SCREEN_NPC_DIALOGUE)
            game.goToGame();
        if (engine->_currentLoadedMapId == destination && current_screen_type == SCREEN_GAME && !(engineFlags & ENGINE_SKIP_NEXT_USER_INPUT))
            return;
        game.tick();
    }
    throw Exception("The d19.blv door didn't settle the party in {}", pMapTable->pInfos[destination].fileName);
}

static void changeShadowspire(EngineController &game, int victim) {
    // Donates twice at the temple, takes an item from the chest and slays the Necromancer.
    ASSERT_NO_FATAL_FAILURE(enterVenue(game, "out06.odm", cathedralOfNight));
    pParty->SetGold(1000); // Purse fixture for the donations.
    donate(game);
    donate(game);
    game.goToGame();
    ASSERT_TRUE(pParty->hasActiveCharacter()); // A chest opens only for a selected member.
    useEventFace(game, chestEvent, [] { return chestWindow() == chest || !vChests[chest].Trapped(); });
    if (chestWindow() != chest) { // The trap went off instead.
        ASSERT_NO_FATAL_FAILURE(waitForTrapEffect(game));
        useEventFace(game, chestEvent, [] { return chestWindow() == chest; });
    }
    ASSERT_EQ(chestWindow(), chest);
    clickChestCell(game, chest, firstChestItemCell());
    ASSERT_NE(pParty->pPickedItem.itemId, ITEM_NULL);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1); // Puts the held item in the hero's pack.
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    game.goToGame();
    ASSERT_NO_FATAL_FAILURE(bounty_test::defeatActor(game, victim));
}

static void walkAcrossBorder(EngineController &game, int direction, MapId destination) {
    // Stands the party on a dry, nearly level stretch of the current map's edge, walks it over and confirms the trip.
    // The placement is a fixture, the crossing is forward input.
    const MapId map = engine->_currentLoadedMapId;
    constexpr std::array<int, 4> yaw = {90, 270, 0, 180};
    game.goToGame();
    for (int tangent = -22016; tangent <= 22016; tangent += 512) {
        Vec3f point;
        if (direction < 2)
            point = Vec3f(tangent, direction == 0 ? 22450 : -22450, 0);
        else
            point = Vec3f(direction == 2 ? 22450 : -22450, tangent, 0);
        bool water = false;
        int face = -1;
        point.z = ODM_GetFloorLevel(point, &water, &face);
        if (water || face != -1)
            continue;
        Vec3f outside = point;
        if (direction < 2)
            outside.y = direction == 0 ? 22560 : -22560;
        else
            outside.x = direction == 2 ? 22560 : -22560;
        const float height = ODM_GetFloorLevel(outside, &water, &face);
        if (water || face != -1 || std::abs(height - point.z) > 32)
            continue;
        game.teleportTo(map, point, yaw[direction]);
        game.pressKey(PlatformKey::KEY_UP);
        for (int frame = 0; frame < 16 && current_screen_type == SCREEN_GAME; ++frame)
            game.tick();
        game.releaseKey(PlatformKey::KEY_UP);
        game.tick();
        if (current_screen_type != SCREEN_CHANGE_LOCATION) {
            game.goToGame();
            continue;
        }
        game.pressAndReleaseButton(BUTTON_LEFT, {550, 405}); // Native confirmation art.
        for (int frame = 0; frame < 100; ++frame) {
            if (current_screen_type == SCREEN_GAME && engine->_currentLoadedMapId == destination && !pParty->isAirborne())
                return;
            game.tick();
            if (pGameLoadingUI_ProgressBar->IsActive())
                game.skipLoadingScreen();
        }
        throw Exception("Border travel did not settle at {}", pMapTable->pInfos[destination].fileName);
    }
    throw Exception("No dry edge of {} accepted walking input in direction {}", pMapTable->pInfos[map].fileName, direction);
}

static void sleepAtTavernUntil(EngineController &game, std::string_view map, HouseId tavern, int day) {
    // Rents a room at the tavern night after night until the morning of the given day.
    while (pParty->GetPlayingTime().toDays() < day) {
        SCOPED_TRACE(pParty->GetPlayingTime().toDays());
        const auto night = pParty->GetPlayingTime().toDays();
        pParty->SetGold(1000); // Enough for a room.
        ASSERT_NO_FATAL_FAILURE(enterVenue(game, map, tavern));
        game.pressGuiButton("HouseDialogue_Option0"); // Rent a room.
        game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE); // Leaving the rest screen completes the night.
        game.tick();
        game.goToGame();
        ASSERT_EQ(pParty->GetPlayingTime().toDays(), night + 1);
    }
}

struct SavedShadowspire {
    Respawns respawns;
    int reputation = 0;
    std::vector<int> dead; // Actors the save holds as dead.
    int chestItems = 0; // Items in the chest event 82 opens.
    int day = 0; // The party's day count.
};

static SavedShadowspire savedShadowspire() {
    // Shadowspire's parked map in save000.mm8, which this profile saves in Ravenshore.
    const auto &resources = engine->_mm8SessionResources->view();
    auto candidate = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), "save000.mm8", resources);
    if (!candidate || candidate->fromBackup)
        throw Exception("World return proof requires its valid primary slot, not backup fallback");
    auto base = std::make_unique<OutdoorLocation_MM8>();
    auto delta = std::make_unique<OutdoorDelta_MM8>();
    decodeMM8OutdoorBase(resources.originalGames.read("out06.odm"), base.get());
    decodeMM8OutdoorDelta(candidate->session->mapDeltas().at("out06.ddm"), *base, delta.get());
    SavedShadowspire result;
    result.respawns = Respawns(delta->header.info.respawnCount, delta->header.info.lastRespawnDay);
    result.reputation = delta->header.info.reputation;
    for (size_t i = 0; i < delta->actors.size(); ++i)
        if (delta->actors[i].aiState == std::to_underlying(Dead))
            result.dead.push_back(static_cast<int>(i));
    result.chestItems = static_cast<int>(std::ranges::count_if(delta->chests[chest].items, [](const Item_MM7 &item) { return item.itemId != 0; }));
    result.day = candidate->session->party().playing_time.toDays();
    return result;
}

GAME_TEST(MM8WorldReturn, ShadowspireKeepsAKillALootedChestAndDonationsUntilItsRefillDay) {
    // Shadowspire keeps a slain Necromancer, a looted chest and two temple donations while the party is away across its
    // west border, and still keeps them on the last day before its refill. A visit one night later brings the
    // Necromancer back and restocks and rearms the chest, and the donations still count.
    createClassProfileHero(game);
    engine->config->debug.NoDamage.setValue(true); // Declared fixture. Neither the town nor the chest's trap can wound the party.
    const MapId shadowspire = pMapTable->GetMapInfo("out06.odm");
    const MapId ravenshore = pMapTable->GetMapInfo("out02.odm");
    const MapId dungeon = pMapTable->GetMapInfo("d19.blv");
    const auto &away = mm8::travelRules().borders[5][west];
    const auto &back = mm8::travelRules().borders[1][east];
    ASSERT_EQ(away.map, 2);
    ASSERT_EQ(back.map, 6);
    const int interval = pMapTable->pInfos[shadowspire].respawnIntervalDays;
    game.teleportTo(shadowspire, Vec3f(0, 0, 1000), 0); // The party's first visit.
    game.goToGame();
    const int refillDay = pOutdoor->ddm.lastRespawnDay + interval - 1; // A load counts the day number plus one.
    const int lastAwayDay = refillDay - 1 - back.travelDays; // The walk home from here arrives the day before the refill.
    ASSERT_GT(lastAwayDay, pParty->GetPlayingTime().toDays() + away.travelDays);
    const int victim = shadowspireNecromancer();

    auto map = tapes.map();
    auto days = tapes.custom([] { return pParty->GetPlayingTime().toDays(); });
    auto respawns = respawnTape(tapes, shadowspire);
    auto alive = aliveTape(tapes, shadowspire, victim);
    auto loot = chestTape(tapes, shadowspire);
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto reputation = reputationTape(tapes);
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(changeShadowspire(game, victim));
    ASSERT_NO_FATAL_FAILURE(walkAcrossBorder(game, west, ravenshore));
    ASSERT_NO_FATAL_FAILURE(sleepAtTavernUntil(game, "out02.odm", kesselsKantina, lastAwayDay));
    ASSERT_NO_FATAL_FAILURE(walkAcrossBorder(game, east, shadowspire));
    ASSERT_NO_FATAL_FAILURE(sleepAtTavernUntil(game, "out06.odm", blackCompany, refillDay));
    ASSERT_NO_FATAL_FAILURE(takeDungeonDoor(game, dungeon));
    ASSERT_NO_FATAL_FAILURE(takeDungeonDoor(game, shadowspire));
    test.stopTaping();

    const int firstDay = days.front();
    AccessibleVector<int> expectedDays = {firstDay};
    for (int day = firstDay + away.travelDays; day <= lastAwayDay; ++day)
        expectedDays.push_back(day);
    expectedDays.push_back(refillDay - 1);
    expectedDays.push_back(refillDay);
    const int firstRefill = refillDay + 1 - interval;
    EXPECT_EQ(map, tape(shadowspire, ravenshore, shadowspire, dungeon, shadowspire));
    EXPECT_EQ(days, expectedDays);
    EXPECT_EQ(respawns, tape<std::optional<Respawns>>(Respawns(0, firstRefill), std::nullopt, Respawns(0, firstRefill), std::nullopt,
        Respawns(1, refillDay + 1)));
    EXPECT_EQ(alive, tape<std::optional<bool>>(true, false, std::nullopt, false, std::nullopt, true));
    ASSERT_EQ(held.size(), 3);
    ASSERT_EQ(loot.size(), 7);
    ASSERT_TRUE(loot.front() && loot.back());
    const Loot stocked = *loot.front();
    const Loot left = looted(stocked, held[1]);
    EXPECT_EQ(held, tape(ITEM_NULL, held[1], ITEM_NULL));
    EXPECT_TRUE(stocked.trapped);
    EXPECT_EQ(left.items.size() + 1, stocked.items.size());
    EXPECT_EQ(loot, tape<std::optional<Loot>>(stocked, Loot{stocked.items, false}, left, std::nullopt, left, std::nullopt, *loot.back()));
    EXPECT_TRUE(loot.back()->trapped);
    EXPECT_NE(loot.back()->items, left.items);
    EXPECT_NE(loot.back()->items, stocked.items); // The refill rolls the chest's items again.
    EXPECT_EQ(reputation, tape(0, -1, -2, 0, -2, 0, -2));
}

GAME_TEST(MM8WorldReturnProfile, DISABLED_WriteProfile) {
    // A slain Necromancer, a looted chest and two temple donations in Shadowspire must reach an ordinary Save menu
    // save made in Ravenshore, after the party walked there across Shadowspire's west border.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    createClassProfileHero(game);
    engine->config->debug.NoDamage.setValue(true); // Declared fixture. Neither the town nor the chest's trap can wound the party.
    const MapId shadowspire = pMapTable->GetMapInfo("out06.odm");
    const MapId ravenshore = pMapTable->GetMapInfo("out02.odm");
    game.teleportTo(shadowspire, Vec3f(0, 0, 1000), 0); // The party's first visit.
    game.goToGame();
    const int victim = shadowspireNecromancer();

    auto map = tapes.map();
    auto respawns = respawnTape(tapes, shadowspire);
    auto alive = aliveTape(tapes, shadowspire, victim);
    auto loot = chestTape(tapes, shadowspire);
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto reputation = reputationTape(tapes);
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(changeShadowspire(game, victim));
    ASSERT_NO_FATAL_FAILURE(walkAcrossBorder(game, west, ravenshore));
    test.stopTaping();
    EXPECT_EQ(map, tape(shadowspire, ravenshore));
    ASSERT_EQ(respawns.size(), 2);
    ASSERT_TRUE(respawns.front());
    EXPECT_EQ(alive, tape<std::optional<bool>>(true, false, std::nullopt));
    ASSERT_EQ(held.size(), 3);
    ASSERT_EQ(loot.size(), 4);
    ASSERT_TRUE(loot.front());
    const Loot stocked = *loot.front();
    const Loot left = looted(stocked, held[1]);
    EXPECT_EQ(held, tape(ITEM_NULL, held[1], ITEM_NULL));
    EXPECT_TRUE(stocked.trapped);
    EXPECT_EQ(left.items.size() + 1, stocked.items.size());
    EXPECT_EQ(loot, tape<std::optional<Loot>>(stocked, Loot{stocked.items, false}, left, std::nullopt));
    EXPECT_EQ(reputation, tape(0, -1, -2, 0));

    saveClassProfile(game, true);
    const SavedShadowspire saved = savedShadowspire();
    EXPECT_EQ(saved.respawns, *respawns.front());
    EXPECT_EQ(saved.reputation, -2);
    EXPECT_EQ(saved.dead, std::vector<int>{victim});
    EXPECT_EQ(saved.chestItems, std::ssize(left.items));
    EXPECT_EQ(saved.day, pParty->GetPlayingTime().toDays());
}

GAME_TEST(MM8WorldReturnProfile, DISABLED_VerifyProfile) {
    // A fresh process loads the Ravenshore save and walks back across the border into Shadowspire, well inside its
    // refill interval. The Necromancer is still dead, the chest is still one item short and the donations still count.
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const SavedShadowspire saved = savedShadowspire();
    ASSERT_EQ(saved.dead.size(), 1);
    const MapId shadowspire = pMapTable->GetMapInfo("out06.odm");
    const MapId ravenshore = pMapTable->GetMapInfo("out02.odm");
    const auto &back = mm8::travelRules().borders[1][east];
    ASSERT_EQ(back.map, 6);
    ASSERT_LT(saved.day + back.travelDays + 1 - saved.respawns.second, pMapTable->pInfos[shadowspire].respawnIntervalDays);
    engine->config->debug.NoDamage.setValue(true); // Declared fixture. Neither the town nor the chest's trap can wound the party.
    loadClassProfile(game, "save000.mm8");
    ASSERT_EQ(engine->_currentLoadedMapId, ravenshore);

    auto map = tapes.map();
    auto days = tapes.custom([] { return pParty->GetPlayingTime().toDays(); });
    auto respawns = respawnTape(tapes, shadowspire);
    auto alive = aliveTape(tapes, shadowspire, saved.dead.front());
    auto loot = chestTape(tapes, shadowspire);
    auto reputation = reputationTape(tapes);
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(walkAcrossBorder(game, east, shadowspire));
    test.stopTaping();
    EXPECT_EQ(map, tape(ravenshore, shadowspire));
    EXPECT_EQ(days, tape(saved.day, saved.day + back.travelDays));
    EXPECT_EQ(respawns, tape<std::optional<Respawns>>(std::nullopt, saved.respawns));
    EXPECT_EQ(alive, tape<std::optional<bool>>(std::nullopt, false));
    ASSERT_EQ(loot.size(), 2);
    ASSERT_TRUE(loot.back());
    EXPECT_FALSE(loot.back()->trapped); // A refill would have rearmed it.
    EXPECT_EQ(std::ssize(loot.back()->items), saved.chestItems);
    EXPECT_EQ(reputation, tape(0, saved.reputation));
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
}
