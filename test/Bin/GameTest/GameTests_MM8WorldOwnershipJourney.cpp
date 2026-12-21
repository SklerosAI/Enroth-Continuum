#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ProfileTestHelpers.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/EntitySnapshots.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8ChestSnapshot.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Snapshots/MM8MapDecode.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/ObjectTable.h"

#include "GUI/GUIProgressBar.h"
#include "GUI/UI/UITransition.h"

#include "Library/Lod/LodReader.h"

#include "Utility/Exception.h"

// WORLD-12/13/14 owner journey. One initialized game crosses the original Dagger Wound temple door (event 501)
// out01 -> d05 -> out01 -> d05 through actual Space/Transition_Yes input. Each owner is observed on the live map,
// in the detached parked delta and after the ordinary return, at its physical pool index.
//
// Declared fixtures, never credited as natural acquisition or travel:
//  - NoDamage keeps the party alive between boundaries (TravelBoundaryJourney precedent).
//  - Door-face and alcove-face placement/camera are teleports. the interaction itself is Space or a click.
//  - Two gold piles are placed on out01 (Recruitment precedent). Pile A is picked up by an actual click, leaving
//    a physical hole below pile B. B's index after return discriminates sprite-pool compaction.
//  - State canaries: one living actor per map becomes Removed (ProjectileJourney isolation precedent). one
//    decoration per map gets the presentation-only VISIBLE_ON_MAP flag. one out01 bmodel face gets SeenByParty
//    (only the indoor BSP renderer sets it). mapVars[74] gets a declared byte (DefeatLeave/TransportLifecycle use
//    it as an otherwise unrelated map byte).
//  - d05 door 3 changes through an actual click on face 1756 / event 13 (DungeonJourneyProfile source facts).
//
// Native ordinary-entry resets that are deliberately not compared: living actor position/HP/AI and hostility
// (Actor::InitializeActors), unpickable sprites (SpriteObject::InitializeSpriteObjects), debug FACE_OUTLINED
// (Vis picking) and newly rendered indoor SeenByParty bits, which may only grow. Native EVENT_OnMapReload programs
// run on every ordinary entry (Evt/Processor.cpp onMapLoadTriggers), so whole door/face/decoration/variable vectors
// are taped but not asserted equal. All nine original out01/d05 reload programs leave door 3, mapVars[74],
// decoration flags, SeenByParty, chests and sprite slots alone. They change other doors, map bytes, face masks,
// quest/news owners and Q6-positive out01 actor groups. Neither complete local script accesses mapVars[74].
namespace world_ownership_test {

constexpr int templeDoorEvent = 501;
constexpr size_t alcoveFace = 1756;
constexpr int alcoveEvent = 13;
constexpr uint32_t alcoveDoor = 3;
constexpr size_t variableCanary = 74;
constexpr ItemId goldPile = static_cast<ItemId>(187);
constexpr int goldA = 113;
constexpr int goldB = 229;

struct ActorOwner {
    MonsterId kind = MONSTER_INVALID;
    Vec3f initial;
    unsigned int group = 0;
    int16_t npc = 0;
    bool frozen = false; // Dead or Removed: InitializeActors leaves these records untouched.
    AIState state = Standing;
    Vec3f pos;
    int16_t hp = 0;
    bool operator==(const ActorOwner &) const = default;
};

struct SpriteItem {
    ItemId item = ITEM_NULL;
    int gold = 0;
    bool operator==(const SpriteItem &) const = default;
};

struct WorldFrame {
    MapId map = MAP_INVALID;
    bool ready = false;
    std::vector<ActorOwner> actors;
    std::vector<Vec3f> liveActorPositions; // Diagnostic floats. Native durable actor coordinates are signed words.
    std::vector<std::optional<SpriteItem>> items; // Per physical sprite index. nullopt for empty/non-item slots.
    std::vector<bool> occupied;                   // Descriptor present. Precondition evidence only.
    std::vector<uint16_t> decorations;
    std::vector<uint32_t> faces; // Delta-retained bits, without debug outline.
    std::vector<std::pair<uint32_t, DoorState>> doors;
    std::array<unsigned char, 75> mapVars = {};
    std::array<unsigned char, 125> decorVars = {};
    int respawnCount = 0;
    int lastRespawnDay = 0;
    bool operator==(const WorldFrame &) const = default;
};

static WorldFrame sampleWorld() {
    // Delta codec omits hint/animation bits (CompositeSnapshots.cpp). mouse picking clears the debug outline.
    const FaceAttributes notRetained = FACE_EVENT_IS_HINT | FACE_ANIMATED | FACE_OUTLINED;
    WorldFrame frame;
    frame.map = engine->_currentLoadedMapId;
    const bool indoor = uCurrentlyLoadedLevelType == LEVEL_INDOOR;
    const std::string &mapName = pMapTable->pInfos[frame.map].fileName;
    // Loading can clear old geometry before publishing the new map ID. Keep those tape frames, but never select
    // them as a departed or returned world. Only a matching, complete gameplay scene is an ownership endpoint.
    frame.ready = uGameState == GAME_STATE_PLAYING && current_screen_type == SCREEN_GAME &&
        !pGameLoadingUI_ProgressBar->IsActive() &&
        (indoor ? pIndoor->filename == mapName && !pIndoor->faces.empty() : mapName.ends_with(".odm") && !pOutdoor->faces.empty());
    for (const Actor &actor : pActors) {
        ActorOwner owner;
        owner.kind = actor.monsterInfo.id;
        owner.initial = actor.initialPosition;
        owner.group = actor.group;
        owner.npc = actor.npcId;
        owner.frozen = actor.aiState == Dead || actor.aiState == Removed;
        if (owner.frozen) {
            owner.state = actor.aiState;
            Vec3s storedPosition;
            snapshot(actor.pos, &storedPosition); // The actual native actor wire truncates sub-unit movement.
            owner.pos = storedPosition.toFloat();
            owner.hp = actor.hp;
        }
        frame.actors.push_back(owner);
        frame.liveActorPositions.push_back(actor.pos);
    }
    for (const SpriteObject &sprite : pSpriteObjects) {
        frame.occupied.push_back(sprite.uObjectDescID != 0);
        if (sprite.uObjectDescID && sprite.containing_item.itemId != ITEM_NULL && !(sprite.uAttributes & SPRITE_MISSILE))
            frame.items.push_back(SpriteItem{sprite.containing_item.itemId, sprite.containing_item.goldAmount});
        else
            frame.items.push_back(std::nullopt);
    }
    for (const LevelDecoration &decoration : pLevelDecorations)
        frame.decorations.push_back(std::to_underlying(decoration.uFlags));
    for (const BLVFace &face : indoor ? pIndoor->faces : pOutdoor->faces)
        frame.faces.push_back(std::to_underlying(face.attributes & ~notRetained));
    if (indoor)
        for (const BLVDoor &door : pIndoor->doors)
            frame.doors.emplace_back(door.doorId, door.state);
    frame.mapVars = engine->_persistentVariables.mapVars;
    frame.decorVars = engine->_persistentVariables.decorVars;
    frame.respawnCount = indoor ? pIndoor->dlv.respawnCount : pOutdoor->ddm.respawnCount;
    frame.lastRespawnDay = indoor ? pIndoor->dlv.lastRespawnDay : pOutdoor->ddm.lastRespawnDay;
    return frame;
}

static std::vector<std::string> chestWires() {
    std::vector<std::string> result;
    for (const Chest &chest : vChests) {
        Chest_MM7 wire{};
        captureMM8Chest(chest, mm8::liveInventoryContext(), &wire);
        result.emplace_back(reinterpret_cast<const char *>(&wire), sizeof(wire));
    }
    return result;
}

static size_t lastFrameOn(const TestTape<WorldFrame> &world, MapId map, size_t before) {
    for (size_t i = before; i-- > 0;)
        if (world[i].map == map && world[i].ready)
            return i;
    throw Exception("No taped frame on map {} before frame {}", std::to_underlying(map), before);
}

static size_t firstFrameOn(const TestTape<WorldFrame> &world, MapId map, size_t from) {
    for (size_t i = from; i < world.size(); ++i)
        if (world[i].map == map && world[i].ready)
            return i;
    throw Exception("No taped frame on map {} from frame {}", std::to_underlying(map), from);
}

static void useEventFace(EngineController &game, int eventId) {
    // Declared placement 150 units along the face normal, facing it, then actual Space (MM8Saves precedent).
    const bool indoor = uCurrentlyLoadedLevelType == LEVEL_INDOOR;
    const std::vector<BLVFace> &faces = indoor ? pIndoor->faces : pOutdoor->faces;
    for (const BLVFace &face : faces) {
        if (face.eventId != eventId || face.facePlane.normal.xy().length() < 0.5f)
            continue;
        const Vec3f center = face.boundingBox.center();
        const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        const auto &vertices = indoor ? pIndoor->vertices : pOutdoor->vertices;
        float bottom = center.z;
        for (int vertex : face.vertexIds)
            bottom = std::min(bottom, vertices[vertex].z); // Native vertices exclude the padded bounds margin.
        Vec3f stand(center.x + normal.x * 150, center.y + normal.y * 150, bottom + 1);
        if (indoor) {
            int sector = pIndoor->GetSector(stand);
            int floorFace = -1;
            const float floor = GetIndoorFloorZ(stand + Vec3f(0, 0, pParty->radius), &sector, &floorFace);
            if (!sector || floorFace < 0 || !std::isfinite(floor) || floor <= -30000)
                continue;
            stand.z = floor + 1;
        }
        const int yaw = std::lround(std::atan2(-normal.y, -normal.x) * 180 / std::numbers::pi);
        pParty->velocity = Vec3f();
        game.teleportTo(engine->_currentLoadedMapId, stand, yaw);
        pParty->velocity = Vec3f();
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        game.tick();
        return;
    }
    throw Exception("No face to stand in front of runs event {}", eventId);
}

static void travelThroughDoor(EngineController &game, MapId destination) {
    useEventFace(game, templeDoorEvent);
    if (current_screen_type == SCREEN_INPUT_BLV || current_screen_type == SCREEN_CHANGE_LOCATION) {
        game.pressGuiButton("Transition_Yes");
        game.tick();
    }
    for (int frame = 0; frame < 120; ++frame) {
        if (pGameLoadingUI_ProgressBar->IsActive())
            game.skipLoadingScreen();
        if (engine->_currentLoadedMapId == destination && current_screen_type == SCREEN_NPC_DIALOGUE)
            game.goToGame(); // Dismiss only the destination greeting.
        if (engine->_currentLoadedMapId == destination && current_screen_type == SCREEN_GAME &&
            !(engineFlags & ENGINE_SKIP_NEXT_USER_INPUT))
            return;
        game.tick();
    }
    throw Exception("Temple door travel did not settle at {}", pMapTable->pInfos[destination].fileName);
}

static int placeGold(Vec3f position, int amount) {
    Item gold;
    mm8::setItemIdIntoNull(&gold, goldPile);
    gold.goldAmount = amount;
    SpriteObject object;
    object.spriteId = pItemTable->items[gold.itemId].spriteId;
    object.uObjectDescID = pObjectTable->ObjectIDByItemID(object.spriteId);
    object.vPosition = position;
    object.containing_item = gold;
    return object.Create(0, 0, 0, 0);
}

static int removableActor() {
    // Declared isolation canary: a living non-NPC actor whose load state would not become Disabled.
    for (size_t i = pActors.size(); i-- > 0;) {
        const Actor &actor = pActors[i];
        if (actor.CanAct() && actor.npcId == 0 && !(actor.attributes & (ACTOR_UNKNOW7 | ACTOR_UNKNOW11)))
            return static_cast<int>(i);
    }
    throw Exception("No living non-NPC actor is available for the removed-slot canary");
}

static int presentationDecoration() {
    for (size_t i = 0; i < pLevelDecorations.size(); ++i) {
        LevelDecoration &decoration = pLevelDecorations[i];
        if (!decoration.uEventID && !decoration.IsInteractive() &&
            !(decoration.uFlags & (LEVEL_DECORATION_VISIBLE_ON_MAP | LEVEL_DECORATION_INVISIBLE |
                                   LEVEL_DECORATION_CHEST | LEVEL_DECORATION_OBELISK_CHEST)))
            return static_cast<int>(i);
    }
    throw Exception("No eventless decoration is available for the presentation canary");
}

static void clickAlcoveFace(EngineController &game, MapId temple) {
    // Placement/camera are fixtures. the native face event runs from an actual click.
    ASSERT_LT(alcoveFace, pIndoor->faces.size());
    const BLVFace face = pIndoor->faces[alcoveFace];
    ASSERT_EQ(face.eventId, alcoveEvent);
    ASSERT_TRUE(face.Clickable());
    const auto door = std::ranges::find(pIndoor->doors, alcoveDoor, &BLVDoor::doorId);
    ASSERT_NE(door, pIndoor->doors.end());
    const DoorState initial = door->state;
    ASSERT_TRUE(initial == DOOR_OPEN || initial == DOOR_CLOSED);
    const Vec3f center = face.boundingBox.center();
    float floor = center.z;
    for (int vertex : face.vertexIds)
        floor = std::min(floor, pIndoor->vertices[vertex].z);
    ASSERT_GE(face.facePlane.normal.xy().length(), 0.5f);
    const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
    for (const Vec2f approach : {normal, -normal}) {
        for (int distance : {150, 100, 220, 300}) {
            Vec3f stand(center.x + approach.x * distance, center.y + approach.y * distance, floor + 1);
            int sector = pIndoor->GetSector(stand);
            int floorFace = -1;
            const float standingFloor = GetIndoorFloorZ(stand + Vec3f(0, 0, pParty->radius), &sector, &floorFace);
            if (!sector || floorFace < 0 || !std::isfinite(standingFloor) || standingFloor <= -30000)
                continue;
            stand.z = standingFloor + 1;
            const Vec2f delta = center.xy() - stand.xy();
            const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
            const int pitch = std::clamp<int>(std::lround(std::atan2(center.z - stand.z - pParty->eyeLevel, delta.length()) *
                180 / std::numbers::pi), -40, 40);
            pParty->velocity = Vec3f();
            game.teleportTo(temple, stand, yaw, pitch);
            pParty->velocity = Vec3f();
            game.tick();
            try {
                game.pointMouseAtFace(alcoveFace);
            } catch (const Exception &) {
                continue; // Another bounded approach can reach the same visible face.
            }
            game.pressAndReleaseButton(BUTTON_LEFT);
            game.tick();
            if (door->state != initial) {
                for (int frame = 0; frame < 240 && (door->state == DOOR_OPENING || door->state == DOOR_CLOSING); ++frame)
                    game.tick();
                ASSERT_TRUE(door->state == DOOR_OPEN || door->state == DOOR_CLOSED);
                ASSERT_NE(door->state, initial);
                return;
            }
        }
    }
    FAIL() << "No bounded approach let an actual click on face " << alcoveFace << " move door " << alcoveDoor;
}

template<class Location, class Delta>
static std::unique_ptr<Delta> parked(std::string_view baseName, std::string_view deltaName) {
    const auto &resources = engine->_mm8SessionResources->view();
    auto base = std::make_unique<Location>();
    auto delta = std::make_unique<Delta>();
    if constexpr (std::is_same_v<Delta, IndoorDelta_MM8>) {
        decodeMM8IndoorBase(resources.originalGames.read(std::string(baseName)), base.get());
        decodeMM8IndoorDelta(pMapDeltas.at(std::string(deltaName)), *base, delta.get());
    } else {
        decodeMM8OutdoorBase(resources.originalGames.read(std::string(baseName)), base.get());
        decodeMM8OutdoorDelta(pMapDeltas.at(std::string(deltaName)), *base, delta.get());
    }
    return delta;
}

static void expectRetained(const WorldFrame &departed, const WorldFrame &returned) {
    // Native OnMapReload programs (Processor.cpp onMapLoadTriggers) may legitimately edit doors, faces, decorations,
    // variables and summon entities on every entry. Whole-owner equality would assert an unverified native data
    // fact, so return checks use source-provable invariants only. The full vectors stay on the passive tape.
    ASSERT_TRUE(departed.ready);
    ASSERT_TRUE(returned.ready);
    ASSERT_EQ(returned.map, departed.map);
    // WORLD-14: neither initial nor timed respawn ran (Indoor/Outdoor::Load only change these on respawn).
    EXPECT_EQ(returned.respawnCount, departed.respawnCount);
    EXPECT_EQ(returned.lastRespawnDay, departed.lastRespawnDay);
    // WORLD-13/14: every departed actor slot keeps its identity. Dead/Removed records keep state, position and HP.
    // Later slots may only be appended by native entry scripts.
    ASSERT_GE(returned.actors.size(), departed.actors.size());
    for (size_t i = 0; i < departed.actors.size(); ++i)
        EXPECT_EQ(returned.actors[i], departed.actors[i]) << "actor slot " << i;
    // Every departure-occupied item slot keeps its index and item. Empty slots may be filled by later creation.
    ASSERT_GE(returned.items.size(), departed.items.size());
    for (size_t i = 0; i < departed.items.size(); ++i)
        if (departed.items[i])
            EXPECT_EQ(returned.items[i], departed.items[i]) << "sprite slot " << i;
    // WORLD-12: bits with no runtime clearer in current source survive. VISIBLE_ON_MAP is only set
    // (Interaction.cpp, CastSpellInfo.cpp). SeenByParty is only set (BspRenderer.cpp).
    ASSERT_EQ(returned.decorations.size(), departed.decorations.size());
    const uint16_t onMap = std::to_underlying(LEVEL_DECORATION_VISIBLE_ON_MAP);
    for (size_t i = 0; i < departed.decorations.size(); ++i)
        EXPECT_EQ(returned.decorations[i] & departed.decorations[i] & onMap, departed.decorations[i] & onMap) << "decoration " << i;
    ASSERT_EQ(returned.faces.size(), departed.faces.size());
    const uint32_t seen = std::to_underlying(FACE_SeenByParty);
    for (size_t i = 0; i < departed.faces.size(); ++i)
        EXPECT_EQ(returned.faces[i] & departed.faces[i] & seen, departed.faces[i] & seen) << "face " << i;
}

} // namespace world_ownership_test

GAME_TEST(MM8WorldOwnershipJourney, ActualTempleDoorRoundTripRetainsCurrentAndParkedOwnersAtStablePhysicalIndices) {
    namespace wo = world_ownership_test;
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    const MapId island = engine->_currentLoadedMapId;
    ASSERT_EQ(pMapTable->pInfos[island].fileName, "out01.odm");
    const MapId temple = pMapTable->GetMapInfo("d05.blv");
    // Same-day return must stay outside native timed respawn. Both rows are read from the original map table.
    ASSERT_GT(pMapTable->pInfos[island].respawnIntervalDays, 0);
    ASSERT_GT(pMapTable->pInfos[temple].respawnIntervalDays, 0);
    engine->config->debug.NoDamage.setValue(true);

    // Out01 canaries.
    const int islandActor = wo::removableActor();
    pActors[islandActor].aiState = Removed;
    const int islandDecoration = wo::presentationDecoration();
    pLevelDecorations[islandDecoration].uFlags |= LEVEL_DECORATION_VISIBLE_ON_MAP;
    const auto islandFace = std::ranges::find_if(pOutdoor->faces, [](const BLVFace &face) {
        return !face.eventId && !(face.attributes & (FACE_SeenByParty | FACE_IsPortal));
    });
    ASSERT_NE(islandFace, pOutdoor->faces.end());
    const size_t islandFaceIndex = islandFace - pOutdoor->faces.begin();
    islandFace->attributes |= FACE_SeenByParty;
    engine->_persistentVariables.mapVars[wo::variableCanary] = 0x5A;

    // Gold placement fixture, then an actual pickup click opens a physical hole below pile B.
    ASSERT_EQ(pItemTable->items[wo::goldPile].type, ITEM_TYPE_GOLD);
    game.teleportTo(island, pParty->pos, 0, -30); // Look down so the near pile is inside the world viewport.
    const int pileA = wo::placeGold(pParty->pos + Vec3f(120, 0, 24), wo::goldA);
    const int pileB = wo::placeGold(pParty->pos + Vec3f(120, -120, 24), wo::goldB);
    ASSERT_GE(pileA, 0);
    ASSERT_GT(pileB, pileA); // First-free allocation (SpriteObject::Create) places B above A.
    game.tick();
    ASSERT_NE(pSpriteObjects[pileA].uObjectDescID, 0);
    const int goldBefore = pParty->GetGold();
    game.pointMouseAtSprite(pileA);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    ASSERT_EQ(pParty->GetGold(), goldBefore + wo::goldA);
    ASSERT_EQ(pSpriteObjects[pileA].uObjectDescID, 0);
    ASSERT_NE(pSpriteObjects[pileB].uObjectDescID, 0);

    auto world = tapes.custom(wo::sampleWorld);
    auto mapTape = tapes.map();
    auto goldTape = tapes.gold();
    auto itemsTape = tapes.totalItemCount();
    test.startTaping();
    game.tick();
    const auto islandChests = wo::chestWires();

    // Door 1: out01 -> d05 parks out01.
    ASSERT_NO_FATAL_FAILURE(wo::travelThroughDoor(game, temple));
    const size_t templeFirst = wo::firstFrameOn(world, temple, 0);
    const wo::WorldFrame islandDeparted = world[wo::lastFrameOn(world, island, templeFirst)];
    {
        SCOPED_TRACE("parked out01");
        // Precondition: at least one physical hole below pile B, so compaction would move it.
        ASSERT_LT(static_cast<size_t>(pileB), islandDeparted.occupied.size());
        EXPECT_TRUE(std::ranges::any_of(islandDeparted.occupied.begin(), islandDeparted.occupied.begin() + pileB,
                                        [](bool occupied) { return !occupied; }));
        EXPECT_EQ(islandDeparted.items[pileB], (wo::SpriteItem{wo::goldPile, wo::goldB}));
        const auto delta = wo::parked<OutdoorLocation_MM8, OutdoorDelta_MM8>("out01.odm", "out01.ddm");
        ASSERT_EQ(delta->actors.size(), islandDeparted.actors.size());
        EXPECT_EQ(delta->actors[islandActor].aiState, std::to_underlying(Removed));
        ASSERT_GE(delta->spriteObjects.size(), islandDeparted.items.size());
        EXPECT_NE(delta->spriteObjects[pileB].objectDescId, 0);
        EXPECT_EQ(delta->spriteObjects[pileB].containing_item.itemId, std::to_underlying(wo::goldPile));
        EXPECT_EQ(delta->spriteObjects[pileB].containing_item.specialEnchantmentOrGoldAmount, wo::goldB);
        ASSERT_LT(static_cast<size_t>(islandDecoration), delta->decorationFlags.size());
        EXPECT_TRUE(delta->decorationFlags[islandDecoration] & std::to_underlying(LEVEL_DECORATION_VISIBLE_ON_MAP));
        ASSERT_LT(islandFaceIndex, delta->faceAttributes.size());
        EXPECT_TRUE(delta->faceAttributes[islandFaceIndex] & std::to_underlying(FACE_SeenByParty));
        EXPECT_EQ(delta->eventVariables.mapVars[wo::variableCanary], 0x5A);
    }

    // D05 canaries, including an actual click on the native alcove door control.
    const int templeActor = wo::removableActor();
    pActors[templeActor].aiState = Removed;
    const int templeDecoration = wo::presentationDecoration();
    pLevelDecorations[templeDecoration].uFlags |= LEVEL_DECORATION_VISIBLE_ON_MAP;
    engine->_persistentVariables.mapVars[wo::variableCanary] = 0xA5;
    ASSERT_NO_FATAL_FAILURE(wo::clickAlcoveFace(game, temple));
    const size_t doorIndex = std::ranges::find(pIndoor->doors, wo::alcoveDoor, &BLVDoor::doorId) - pIndoor->doors.begin();
    const DoorState doorState = pIndoor->doors[doorIndex].state;
    const auto templeChests = wo::chestWires();

    // Door 2: d05 -> out01 parks d05 and restores out01.
    const size_t beforeReturn = world.size();
    ASSERT_NO_FATAL_FAILURE(wo::travelThroughDoor(game, island));
    const size_t islandReturnIndex = world.size() - 1;
    const wo::WorldFrame templeDeparted = world[wo::lastFrameOn(world, temple, wo::firstFrameOn(world, island, beforeReturn - 1))];
    {
        SCOPED_TRACE("returned out01");
        const wo::WorldFrame &islandReturned = world[islandReturnIndex];
        ASSERT_NO_FATAL_FAILURE(wo::expectRetained(islandDeparted, islandReturned));
        EXPECT_EQ(islandReturned.actors[islandActor].state, Removed);
        EXPECT_EQ(islandReturned.items[pileB], (wo::SpriteItem{wo::goldPile, wo::goldB}));
        EXPECT_TRUE(islandReturned.decorations[islandDecoration] & std::to_underlying(LEVEL_DECORATION_VISIBLE_ON_MAP));
        EXPECT_TRUE(islandReturned.faces[islandFaceIndex] & std::to_underlying(FACE_SeenByParty));
        EXPECT_EQ(islandReturned.mapVars[wo::variableCanary], 0x5A);
        EXPECT_EQ(wo::chestWires(), islandChests);
    }
    {
        SCOPED_TRACE("parked d05");
        const auto delta = wo::parked<IndoorLocation_MM8, IndoorDelta_MM8>("d05.blv", "d05.dlv");
        ASSERT_EQ(delta->actors.size(), templeDeparted.actors.size());
        EXPECT_EQ(delta->actors[templeActor].aiState, std::to_underlying(Removed));
        ASSERT_LT(doorIndex, delta->doors.size());
        EXPECT_EQ(delta->doors[doorIndex].doorId, wo::alcoveDoor);
        EXPECT_EQ(delta->doors[doorIndex].state, std::to_underlying(doorState));
        ASSERT_LT(static_cast<size_t>(templeDecoration), delta->decorationFlags.size());
        EXPECT_TRUE(delta->decorationFlags[templeDecoration] & std::to_underlying(LEVEL_DECORATION_VISIBLE_ON_MAP));
        EXPECT_EQ(delta->eventVariables.mapVars[wo::variableCanary], 0xA5);
        ASSERT_GE(delta->spriteObjects.size(), templeDeparted.items.size());
    }

    // Door 3: out01 -> d05 restores d05.
    ASSERT_NO_FATAL_FAILURE(wo::travelThroughDoor(game, temple));
    test.stopTaping();
    {
        SCOPED_TRACE("returned d05");
        const wo::WorldFrame &templeReturned = world.back();
        ASSERT_NO_FATAL_FAILURE(wo::expectRetained(templeDeparted, templeReturned));
        EXPECT_EQ(templeReturned.actors[templeActor].state, Removed);
        ASSERT_LT(doorIndex, templeReturned.doors.size());
        EXPECT_EQ(templeReturned.doors[doorIndex], std::pair(wo::alcoveDoor, doorState));
        EXPECT_TRUE(templeReturned.decorations[templeDecoration] & std::to_underlying(LEVEL_DECORATION_VISIBLE_ON_MAP));
        EXPECT_EQ(templeReturned.mapVars[wo::variableCanary], 0xA5);
        EXPECT_EQ(wo::chestWires(), templeChests);
    }

    EXPECT_EQ(mapTape, tape(island, temple, island, temple));
    EXPECT_EQ(goldTape.size(), 1); // No travel-time gold publication after the pickup receipt.
    EXPECT_EQ(itemsTape.size(), 1);

    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_door_transitions", 3);
    testing::Test::RecordProperty("actual_pickup_and_door_control_clicks", 2);
    testing::Test::RecordProperty("new_file_phases", 0);
}
