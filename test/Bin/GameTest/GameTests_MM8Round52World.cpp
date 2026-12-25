#include <algorithm>
#include <array>
#include <cstdlib>
#include <deque>
#include <map>
#include <memory>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8DungeonFaceTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/MM8OutdoorGeometry.h"
#include "Engine/Graphics/MM8OutdoorTiles.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/MM8/MM8DataFixes.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8TravelRules.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/PartyPlacement.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Resources/LOD.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8IndoorGeometry.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Snapshots/MM8MapDecode.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "Engine/Snapshots/TableSerialization.h"
#include "Engine/Tables/ChestTable.h"
#include "Engine/Tables/DecorationTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/Tables/TextureFrameTable.h"
#include "Engine/Tables/TileTable.h"

#include "Library/Image/Palette.h"
#include "Library/Lod/LodReader.h"

#include "Utility/Exception.h"
#include "Utility/MapAccess.h"
#include "Utility/String/Ascii.h"
#include "Utility/String/Format.h"

static std::vector<MapId> sweptMaps() {
    std::vector<MapId> result;
    for (MapId map : pMapTable->pInfos.indices()) {
        const std::string &file = pMapTable->pInfos[map].fileName;
        if (file.ends_with(".blv") || file.ends_with(".odm"))
            result.push_back(map);
    }
    return result;
}

static std::string fileStem(MapId map) {
    const std::string &file = pMapTable->pInfos[map].fileName;
    return file.substr(0, file.size() - 4);
}

static bool isIndoorFile(MapId map) {
    return pMapTable->pInfos[map].fileName.ends_with(".blv");
}

static std::string deltaName(MapId map) {
    return fileStem(map) + (isIndoorFile(map) ? ".dlv" : ".ddm");
}

static EvtProgram mapScript(MapId map) {
    return EvtProgram::load(engine->resources()->eventsData(fileStem(map) + ".evt"), GameTitle::MM8);
}

struct WorldEdge {
    MapId from = MAP_INVALID;
    MapId to = MAP_INVALID;
    std::string_view kind;
};

static std::vector<WorldEdge> worldEdges(std::vector<std::string> *dangling) {
    // Every connection MM8's scripts and executable travel tables declare. A `MoveToMap` naming no known map goes into
    // `dangling` instead.
    const mm8::TravelRules &rules = mm8::travelRules();
    std::vector<WorldEdge> result;
    for (MapId map : sweptMaps()) {
        EvtProgram program = mapScript(map);
        for (const EventTrigger &trigger : program.enumerateTriggers(EVENT_MoveToMap)) {
            const EvtInstruction &move = program.instruction(trigger.eventId, trigger.eventStep);
            if (move.str.empty() || move.str.starts_with('0'))
                continue; // Stays on the same map.
            const MapId target = pMapTable->GetMapInfo(move.str);
            if (target == MAP_INVALID)
                dangling->push_back(fmt::format("{} event {}", pMapTable->pInfos[map].fileName, trigger.eventId));
            else
                result.push_back({map, target, "door"});
        }
        for (const EventTrigger &trigger : program.enumerateTriggers(EVENT_SpeakInHouse)) {
            const int house = std::to_underlying(program.instruction(trigger.eventId, trigger.eventStep).data.house_id) - mm8::kFirstTransportHouse;
            if (house < 0 || house >= mm8::kTransportHouseCount)
                continue;
            for (int route : rules.houseRoutes[house])
                if (route != mm8::kNoTransportRoute)
                    result.push_back({map, static_cast<MapId>(rules.routes[route].map), "transport"});
        }
        const std::string &file = pMapTable->pInfos[map].fileName;
        if (file.starts_with("out") && file.size() == 9) {
            const int index = std::stoi(file.substr(3, 2)) - 1;
            if (index >= 0 && index < mm8::kBorderMapCount)
                for (const mm8::BorderRoute &border : rules.borders[index])
                    if (border.map)
                        result.push_back({map, pMapTable->GetMapInfo(fmt::format("out{:02}.odm", border.map)), "border"});
        }
        for (const mm8::TownPortalTown &town : rules.townPortal)
            result.push_back({map, static_cast<MapId>(town.map), "town portal"});
    }
    return result;
}

static std::map<MapId, PartyPlacement> sweepArrivals() {
    // The first place a shipped script or route puts the party on each map.
    std::map<MapId, PartyPlacement> result;
    for (MapId map : sweptMaps()) {
        EvtProgram program = mapScript(map);
        for (const EventTrigger &trigger : program.enumerateTriggers(EVENT_MoveToMap)) {
            const EvtInstruction &move = program.instruction(trigger.eventId, trigger.eventStep);
            const auto &d = move.data.move_map_descr;
            if (move.str.starts_with('0') || !(d.x || d.y || d.z))
                continue;
            const MapId target = pMapTable->GetMapInfo(move.str);
            if (target != MAP_INVALID)
                result.try_emplace(target, Vec3f(d.x, d.y, d.z), d.yaw, d.pitch, d.zspeed);
        }
    }
    for (const mm8::TransportRoute &route : mm8::travelRules().routes)
        result.try_emplace(static_cast<MapId>(route.map), Vec3f(route.pos.x, route.pos.y, route.pos.z), route.yaw, 0, 0);
    return result;
}

static void travelTo(EngineController &game, MapId map, const std::map<MapId, PartyPlacement> &arrivals) {
    // Leaves through the departure every travel mechanism shares, so the map left behind is parked.
    if (engine->_currentLoadedMapId == map)
        return;
    const auto found = arrivals.find(map);
    const PartyPlacement placement = found != arrivals.end() ? found->second : PartyPlacement(Vec3f(0, 0, 1000), 0, 0, 0); // Only out15.odm has no arrival.
    game.runGameRoutine([=] {
        onMapLeave();
        startMapTransition(MapDestination(map, placement));
    });
    game.skipLoadingScreen();
    game.goToGame();
    ASSERT_EQ(engine->_currentLoadedMapId, map) << pMapTable->pInfos[map].fileName;
}

static void keepSweepPartyAlive() {
    engine->config->debug.NoDamage.setValue(true); // Hostile maps would otherwise end the sweep.
}

static bool hasPalette(int paletteId) {
    // A palette id missing from both `bitmaps.lod` and the MM8 monster recolours comes back as a grey ramp.
    const Palette palette = engine->resources()->palette(paletteId);
    for (int i = 0; i < 256; ++i)
        if (palette.colors[i] != Color(i, i, i, 255))
            return true;
    return false;
}

static bool archiveHasBitmap(GraphicsImage *image) {
    return image && !image->name().empty() && engine->resources()->bitmapSize(image->name()) != Sizei();
}

static void checkSpriteSequence(int spriteId, std::string_view owner, std::vector<std::string> *missing) {
    pSpriteFrameTable->InitializeSprite(spriteId);
    for (size_t id = spriteId; id < pSpriteFrameTable->pSpriteSFrames.size(); ++id) {
        const SpriteFrame &frame = pSpriteFrameTable->pSpriteSFrames[id];
        if (frame.textureName != "null") // MM8's blank frame, it has no image.
            for (GraphicsImage *image : frame.sprites)
                if (!image || !engine->resources()->hasSprite(image->name()))
                    missing->push_back(fmt::format("{} sprite frame {}", owner, id));
        if (frame.paletteId && !hasPalette(frame.paletteId))
            missing->push_back(fmt::format("{} palette {}", owner, frame.paletteId));
        if (!(frame.flags & SPRITE_FRAME_HAS_MORE))
            break;
    }
}

static void checkScriptVisualResources(std::string_view script, std::vector<std::string> *missing) {
    EvtProgram program = EvtProgram::load(engine->resources()->eventsData(script), GameTitle::MM8);
    EXPECT_TRUE(program.enumerateTriggers(EVENT_SetSnow).empty()) << script;
    for (const EventTrigger &trigger : program.enumerateTriggers(EVENT_SetTexture)) {
        const EvtInstruction &instruction = program.instruction(trigger.eventId, trigger.eventStep);
        if (engine->resources()->bitmapSize(instruction.str) == Sizei())
            missing->push_back(fmt::format("{}:{}:{} texture", script, trigger.eventId, trigger.eventStep));
    }
    for (const EventTrigger &trigger : program.enumerateTriggers(EVENT_SetSprite)) {
        const EvtInstruction &instruction = program.instruction(trigger.eventId, trigger.eventStep);
        if (instruction.str.empty() || instruction.str == "0")
            continue;
        const auto &sprite = instruction.data.sprite_texture_descr;
        const DecorationId decoration = pDecorationTable->decorationId(instruction.str);
        const std::string owner = fmt::format("{}:{}:{} decoration", script, trigger.eventId, trigger.eventStep);
        if (decoration != DECORATION_NULL) {
            checkSpriteSequence(pDecorationTable->decoration(decoration)->uSpriteID, owner, missing);
        } else if (script != "out07.evt" || sprite.hide || sprite.cog < 20 || sprite.cog > 24) {
            missing->push_back(owner);
        }
    }
}

static int untexturedSolidFaces(std::vector<std::string> *missing) {
    const std::vector<BLVFace> &faces = uCurrentlyLoadedLevelType == LEVEL_INDOOR ? pIndoor->faces : pOutdoor->faces;
    int untextured = 0;
    for (size_t i = 0; i < faces.size(); ++i) {
        const BLVFace &face = faces[i];
        if (face.isPortal() || face.Invisible())
            continue;
        if (face.IsAnimated()) {
            const Duration length = pTextureFrameTable->animationLength(face.animationId);
            for (int64_t t = 0; t <= length.ticks(); ++t)
                if (!archiveHasBitmap(pTextureFrameTable->animationFrame(face.animationId, Duration::fromTicks(t))))
                    missing->push_back(fmt::format("animated face {}", i));
        } else if (!face.texture || face.texture->name().empty()) {
            ++untextured; // Drawn with the "pending" bitmap.
        } else if (!archiveHasBitmap(face.texture)) {
            missing->push_back(fmt::format("face {} texture {}", i, face.texture->name()));
        }
    }
    return untextured;
}

static constexpr std::array dormitoryFurnitureFaces = {1244, 1247, 1249, 1387, 1390, 1392, 1594, 1597, 1599, 1704, 1707, 1709};

static std::vector<std::string> indoorFaceBitmaps(std::span<const int> faceIds) {
    std::vector<std::string> result;
    for (int face : faceIds) {
        GraphicsImage *texture = pIndoor->faces[face].GetTexture();
        result.push_back(texture ? fmt::format("{} {}x{}", texture->name().empty() ? "(none)" : texture->name(), texture->width(), texture->height())
                                 : "(missing)");
    }
    return result;
}

static std::vector<std::string> baseDecorationNames(MapId map) {
    const Blob entry = pGames_LOD->read(pMapTable->pInfos[map].fileName);
    std::vector<std::string> result;
    const auto collect = [&](const auto &location) {
        for (const auto &name : location->decorationNames)
            result.emplace_back(name.data(), std::find(name.begin(), name.end(), '\0'));
    };
    if (isIndoorFile(map)) {
        auto base = std::make_unique<IndoorLocation_MM8>();
        decodeMM8IndoorBase(entry, base.get());
        collect(base);
    } else {
        auto base = std::make_unique<OutdoorLocation_MM8>();
        decodeMM8OutdoorBase(entry, base.get());
        collect(base);
    }
    return result;
}

GAME_TEST(MM8WorldSweep, EveryMapButTheShoalsIsReachableFromDaggerWoundIsland) {
    // Every MM8 map is reached from the starting island through doors, transport, borders or Town Portal, except
    // out15.odm, which no script, route or border leads to.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    std::set<std::string> archiveMaps;
    for (const std::string &entry : pGames_LOD->ls())
        if (entry.ends_with(".blv") || entry.ends_with(".odm") || entry.ends_with(".dlv") || entry.ends_with(".ddm"))
            archiveMaps.insert(entry);
    std::set<std::string> indexedMaps;
    for (MapId map : sweptMaps()) {
        indexedMaps.insert(pMapTable->pInfos[map].fileName);
        indexedMaps.insert(deltaName(map));
    }
    EXPECT_EQ(archiveMaps, indexedMaps);

    std::vector<std::string> dangling;
    const std::vector<WorldEdge> edges = worldEdges(&dangling);
    EXPECT_EQ(dangling, std::vector<std::string>());

    std::set<MapId> reached = {pMapTable->GetMapInfo("out01.odm")};
    std::deque<MapId> queue(reached.begin(), reached.end());
    while (!queue.empty()) {
        const MapId from = queue.front();
        queue.pop_front();
        for (const WorldEdge &edge : edges)
            if (edge.from == from && reached.insert(edge.to).second)
                queue.push_back(edge.to);
    }
    std::vector<std::string> unreached;
    for (MapId map : sweptMaps())
        if (!reached.contains(map))
            unreached.push_back(pMapTable->pInfos[map].fileName);
    EXPECT_EQ(unreached, std::vector<std::string>{"out15.odm"});
    EXPECT_EQ(std::ssize(sweptMaps()), 61);
}

GAME_TEST(MM8WorldSweep, EveryMapDrawsOnlyResourcesItsArchivesHold) {
    // Every face, terrain tile, sky, decoration, monster, item on the ground and chest of every MM8 map draws an
    // image its archive holds, every sprite palette exists, and each outdoor map uses its own tile table.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    keepSweepPartyAlive();
    const auto arrivals = sweepArrivals();
    for (std::string_view liquid : {"hdwtr", "hdlav", "hwoil"})
        for (int frame = 0; frame < 7; ++frame)
            EXPECT_NE(engine->resources()->bitmapSize(fmt::format("{}{:03}", liquid, frame)), Sizei()) << liquid << frame;

    std::vector<std::string> missingGlobal;
    checkScriptVisualResources("global.evt", &missingGlobal);
    EXPECT_EQ(missingGlobal, std::vector<std::string>());

    std::map<std::string, int> untextured;
    std::map<std::string, int> unknownDecorations;
    for (MapId map : sweptMaps()) {
        const std::string &file = pMapTable->pInfos[map].fileName;
        SCOPED_TRACE(file);
        ASSERT_NO_FATAL_FAILURE(travelTo(game, map, arrivals));
        std::vector<std::string> missing;
        checkScriptVisualResources(fileStem(map) + ".evt", &missing);

        if (int count = untexturedSolidFaces(&missing))
            untextured[file] = count;

        for (const std::string &name : baseDecorationNames(map))
            if (!name.empty() && pDecorationTable->decorationId(name) == DECORATION_NULL)
                ++unknownDecorations[file];
        for (size_t i = 0; i < pLevelDecorations.size(); ++i)
            if (pLevelDecorations[i].uDecorationDescID != DECORATION_NULL)
                checkSpriteSequence(pDecorationTable->decoration(pLevelDecorations[i].uDecorationDescID)->uSpriteID,
                                    fmt::format("decoration {}", i), &missing);

        for (const Actor &actor : pActors) {
            EXPECT_NE(actor.spriteIds[ANIM_Standing], 0) << "actor " << actor.id;
            for (uint16_t spriteId : actor.spriteIds)
                if (spriteId)
                    checkSpriteSequence(spriteId, fmt::format("actor {}", actor.id), &missing);
        }

        for (size_t i = 0; i < pSpriteObjects.size(); ++i) {
            const SpriteObject &object = pSpriteObjects[i];
            if (object.uObjectDescID && !pObjectTable->pObjects[object.uObjectDescID].NoSprite())
                checkSpriteSequence(pObjectTable->pObjects[object.uObjectDescID].uSpriteID, fmt::format("sprite object {}", i), &missing);
        }

        for (size_t i = 0; i < vChests.size(); ++i) {
            const int type = vChests[i].chestTypeId;
            if (type >= std::ssize(chestTable) || engine->resources()->iconSize(chestTable[type].textureName) == Sizei())
                missing.push_back(fmt::format("chest {} type {}", i, type));
        }

        if (uCurrentlyLoadedLevelType == LEVEL_OUTDOOR) {
            ASSERT_TRUE(archiveHasBitmap(pOutdoor->sky_texture));
            const std::map<std::string, std::string> ownSkies = {
                {"out01.odm", "sunsetclouds"}, {"out06.odm", "stormclds"}, {"elemf.odm", "sunsetclouds"}};
            EXPECT_EQ(pOutdoor->weather.skyTextureName, valueOr(ownSkies, ascii::toLower(file), "plansky3")); // First visit.
            EXPECT_EQ(pOutdoor->sky_texture->name(), pOutdoor->weather.skyTextureName);
            auto base = std::make_unique<OutdoorLocation_MM8>();
            decodeMM8OutdoorBase(pGames_LOD->read(file), base.get());
            EXPECT_EQ(base->skyTexture.front(), '\0');
            const int selector = static_cast<unsigned char>(base->description.back());
            EXPECT_EQ(pOutdoor->mm8TileTable, selector);
            TileTable bank;
            deserialize(engine->resources()->eventsData(mm8::outdoorTileTable(selector)), &bank, GameTitle::MM8);
            std::array<int, 4> bases;
            for (size_t i = 0; i < bases.size(); ++i)
                bases[i] = base->tileTypes[i].tileId;
            int foreignHeights = 0;
            for (int y = 0; y < 128; ++y)
                for (int x = 0; x < 128; ++x)
                    if (pOutdoor->pTerrain.heightByGrid({x, y}) != 32 * base->heightMap[y * 128 + x])
                        ++foreignHeights;
            EXPECT_EQ(foreignHeights, 0);
            int foreignTiles = 0;
            for (int y = 0; y < 127; ++y) { // The terrain is 127 squares a side, the map file stores 128.
                for (int x = 0; x < 127; ++x) {
                    if (pOutdoor->pTerrain.tileIdByGrid({x, y}) != mm8::outdoorTileId(bases, base->tileMap[y * 128 + x], bank.tileCount()))
                        ++foreignTiles;
                    const TileData &tile = pOutdoor->pTerrain.tileDataByGrid({x, y});
                    if (!(tile.flags & TILE_GENERATED_TRANSITION) && engine->resources()->bitmapSize(tile.textureName) == Sizei())
                        missing.push_back(fmt::format("tile ({}, {}) {}", x, y, tile.textureName));
                }
            }
            EXPECT_EQ(foreignTiles, 0);
        }
        EXPECT_EQ(missing, std::vector<std::string>());
    }
    EXPECT_EQ(untextured, (std::map<std::string, int>{}));
    // The Arena places 31 torch01 decorations that MM8's decoration list has no entry for. MM7's torch fills that
    // entry when an MM7 installation is named.
    if (engine->resources()->hasMM8ArenaTorch())
        EXPECT_EQ(unknownDecorations, (std::map<std::string, int>{}));
    else
        EXPECT_EQ(unknownDecorations, (std::map<std::string, int>{{"d42.blv", 31}}));
}

struct ReturnState {
    std::vector<uint32_t> faceAttributes;
    std::vector<std::pair<int, int>> decorations;
    std::vector<DoorState> doors;
    std::vector<std::vector<std::pair<int, int>>> chests;
    std::vector<int> monsters;
    std::multiset<int> groundItems;
};

static ReturnState returnState() {
    // Everything a parked map must give back on a same-month return. Bits the party's own view sets are left out.
    constexpr uint32_t viewBits = std::to_underlying(FACE_SeenByParty) | std::to_underlying(FACE_OUTLINED) | std::to_underlying(FACE_IsPicked);
    ReturnState result;
    for (const BLVFace &face : uCurrentlyLoadedLevelType == LEVEL_INDOOR ? pIndoor->faces : pOutdoor->faces)
        result.faceAttributes.push_back(std::to_underlying(face.attributes) & ~viewBits);
    for (const LevelDecoration &decoration : pLevelDecorations)
        result.decorations.emplace_back(std::to_underlying(decoration.uDecorationDescID),
                                        std::to_underlying(decoration.uFlags & ~LEVEL_DECORATION_VISIBLE_ON_MAP));
    if (uCurrentlyLoadedLevelType == LEVEL_INDOOR)
        for (const BLVDoor &door : pIndoor->doors)
            result.doors.push_back(door.state);
    for (const Chest &chest : vChests) {
        auto &items = result.chests.emplace_back();
        for (InventoryConstEntry entry : chest.inventory.entries())
            items.emplace_back(entry.index(), std::to_underlying(entry->itemId));
    }
    for (const Actor &actor : pActors)
        result.monsters.push_back(std::to_underlying(actor.monsterInfo.id));
    for (const SpriteObject &object : pSpriteObjects)
        if (object.uObjectDescID && object.containing_item.itemId != ITEM_NULL)
            result.groundItems.insert(std::to_underlying(object.containing_item.itemId));
    return result;
}

static void checkDeltaAgainstBase(MapId map, const Blob &deltaEntry, bool parked) {
    // The delta passes the checks a restored save runs before it rebuilds the map, and a parked delta records every
    // face, decoration and door of its raw base map.
    const std::string &file = pMapTable->pInfos[map].fileName;
    const Blob baseEntry = pGames_LOD->read(file);
    if (parked)
        EXPECT_TRUE(deltaEntry.str() != pGames_LOD->read(deltaName(map)).str()) << file;
    const MM8InventoryContext inventory = mm8::liveInventoryContext();
    const auto chestSizes = mm8::nativeChestSizes();
    if (isIndoorFile(map)) {
        auto base = std::make_unique<IndoorLocation_MM8>();
        auto delta = std::make_unique<IndoorDelta_MM8>();
        decodeMM8IndoorBase(baseEntry, base.get());
        ASSERT_NO_THROW(decodeMM8IndoorDelta(deltaEntry, *base, delta.get())) << file;
        EXPECT_NO_THROW(validateMM8IndoorGeometry(*base, *delta)) << file;
        EXPECT_NO_THROW(validateMM8MapDelta(*base, *delta, inventory, chestSizes)) << file;
        if (parked) {
            EXPECT_GT(delta->lastVisitTime, 0) << file;
            EXPECT_EQ(delta->faceAttributes.size(), base->faces.size()) << file;
            EXPECT_EQ(delta->decorationFlags.size(), base->decorations.size()) << file;
            EXPECT_EQ(delta->doors.size(), base->doorCount) << file;
        }
    } else {
        auto base = std::make_unique<OutdoorLocation_MM8>();
        OutdoorDelta_MM8 delta;
        decodeMM8OutdoorBase(baseEntry, base.get());
        ASSERT_NO_THROW(decodeMM8OutdoorDelta(deltaEntry, *base, &delta)) << file;
        TileTable bank;
        deserialize(engine->resources()->eventsData(mm8::outdoorTileTable(static_cast<unsigned char>(base->description.back()))), &bank, GameTitle::MM8);
        EXPECT_NO_THROW(validateMM8OutdoorGeometry(*base, delta, bank)) << file;
        EXPECT_NO_THROW(validateMM8MapDelta(*base, delta, inventory, chestSizes)) << file;
        if (parked) {
            EXPECT_GT(delta.lastVisitTime, 0) << file;
            EXPECT_EQ(delta.decorationFlags.size(), base->decorations.size()) << file;
        }
    }
}

GAME_TEST(MM8WorldSweep, EveryMapRebuildsItsFacesDecorationsDoorsChestsAndMonstersOnReturn) {
    // A map the party leaves is parked and comes back from its raw base and parked delta exactly as it was left,
    // except the three maps that refill on every visit.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    keepSweepPartyAlive();
    const auto arrivals = sweepArrivals();
    const std::vector<MapId> maps = sweptMaps();
    std::map<MapId, ReturnState> left;
    MapId previous = MAP_INVALID;
    for (int pass = 0; pass < 2; ++pass) {
        for (MapId map : maps) {
            const std::string &file = pMapTable->pInfos[map].fileName;
            SCOPED_TRACE(fmt::format("pass {} {}", pass, file));
            ASSERT_NO_FATAL_FAILURE(travelTo(game, map, arrivals));
            if (previous != MAP_INVALID && previous != map)
                checkDeltaAgainstBase(previous, pMapDeltas.at(deltaName(previous)), true);
            if (pass == 0) {
                checkDeltaAgainstBase(map, pGames_LOD->read(deltaName(map)), false);
                left[map] = returnState();
            } else if (pMapTable->pInfos[map].respawnIntervalDays != 0) {
                const ReturnState before = left.at(map);
                const ReturnState after = returnState();
                EXPECT_EQ(after.faceAttributes, before.faceAttributes);
                EXPECT_EQ(after.decorations, before.decorations);
                ASSERT_EQ(after.doors.size(), before.doors.size());
                for (size_t i = 0; i < before.doors.size(); ++i) {
                    const bool settled = (before.doors[i] == DOOR_OPEN || before.doors[i] == DOOR_CLOSED) &&
                                         (after.doors[i] == DOOR_OPEN || after.doors[i] == DOOR_CLOSED);
                    if (settled)
                        EXPECT_EQ(after.doors[i], before.doors[i]) << "door " << i;
                }
                EXPECT_EQ(after.chests, before.chests);
                EXPECT_EQ(after.monsters, before.monsters);
                EXPECT_EQ(after.groundItems, before.groundItems);
            }
            previous = map;
        }
    }
}

GAME_TEST(MM8WorldSweep, NecromancersGuildSlitDrawsPlaster) {
    // The floor and the ceiling of the slit over the north stair alcove of the Necromancers' Guild drew the
    // missing-texture pattern, because the shipped map gives them no texture.
    const MapId guild = pMapTable->GetMapInfo("d19.blv");
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        engine->config->gameplay.FixMM8NecromancersGuildSlit.setValue(fixed);
        ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
        engine->config->debug.NoActors.setValue(true);
        game.teleportTo(guild, {-192, 7250, -864}, 270, 50); // On the alcove floor, looking up at the slit.
        ASSERT_EQ(engine->_currentLoadedMapId, guild);
        auto slitTape = tapes.custom([] { return indoorFaceBitmaps(std::array{3069, 3072}); });
        auto ceilingTape = tapes.custom([] { return pIndoor->faces[3228].GetTexture()->name(); }); // The ceiling the slit opens in.
        auto untexturedTape = tapes.custom([] {
            std::vector<std::string> missing;
            return untexturedSolidFaces(&missing);
        });
        test.startTaping();
        game.tick();

        const Sizei pending = engine->resources()->bitmapSize("pending");
        const std::string slit = fixed ? fmt::format("{} 128x256", mm8::necromancersGuildSlitBitmap) : fmt::format("(none) {}x{}", pending.w, pending.h);
        EXPECT_EQ(slitTape, tape(std::vector{slit, slit}));
        EXPECT_EQ(ceilingTape, tape("gnecclg2"));
        EXPECT_EQ(untexturedTape, tape(fixed ? 0 : 2));
    }
}

GAME_TEST(MM8WorldSweep, NecromancersGuildDormitoryFurnitureDrawsWood) {
    // The ends and undersides of the Necromancers' Guild dormitory furniture drew the missing-texture pattern.
    const MapId guild = pMapTable->GetMapInfo("d19.blv");
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        engine->config->gameplay.FixMM8NecromancersGuildFurniture.setValue(fixed);
        ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
        engine->config->debug.NoActors.setValue(true);
        game.teleportTo(guild, {900, 1248, 992}, 0, -30);
        ASSERT_EQ(engine->_currentLoadedMapId, guild);
        auto furnitureTape = tapes.custom([] { return indoorFaceBitmaps(dormitoryFurnitureFaces); });
        auto bookcaseTape = tapes.custom([] { return indoorFaceBitmaps(std::array{1238}); });
        auto slitTape = tapes.custom([] { return indoorFaceBitmaps(std::array{3069, 3072}); });
        test.startTaping();
        game.tick();

        const Sizei pending = engine->resources()->bitmapSize("pending");
        const std::string wood = fixed ? fmt::format("{} 128x128", mm8::necromancersGuildFurnitureBitmap)
                                       : fmt::format("(none) {}x{}", pending.w, pending.h);
        EXPECT_EQ(furnitureTape, tape(std::vector<std::string>(dormitoryFurnitureFaces.size(), wood)));
        EXPECT_EQ(bookcaseTape, tape(std::vector<std::string>{"t1books1 128x128"}));
        const std::string plaster = fmt::format("{} 128x256", mm8::necromancersGuildSlitBitmap);
        EXPECT_EQ(slitTape, tape(std::vector{plaster, plaster}));
    }
}

GAME_TEST(MM8WorldSweep, DISABLED_CaptureNecromancersGuildUntexturedFaces) {
    // The original bare dormitory furniture and slit surfaces draw wood and plaster respectively.
    ASSERT_FALSE(window->isVisible());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *path = std::getenv("MM8_WORLD_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));
    const std::string base = std::string(path).substr(0, std::string_view(path).size() - 4);
    const auto capture = [&](std::string_view suffix) {
        writeOffscreenCapture(fmt::format("{}-{}.png", base, suffix).c_str(), drawOffscreenGameFrame(game));
    };
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    engine->config->debug.NoActors.setValue(true);
    const MapId guild = pMapTable->GetMapInfo("d19.blv");
    game.teleportTo(guild, {900, 1248, 992}, 0);
    ASSERT_EQ(engine->_currentLoadedMapId, guild);
    for (int face : {1244, 1247, 1249})
        ASSERT_EQ(pIndoor->faces[face].texture->name(), mm8::necromancersGuildFurnitureBitmap) << face;
    for (int face : {3069, 3072})
        ASSERT_EQ(pIndoor->faces[face].texture->name(), mm8::necromancersGuildSlitBitmap) << face;
    capture("dormitory-bed-ends");
    game.teleportTo(guild, {900, 1248, 992}, 0, -30);
    capture("dormitory-bed-ends-low");
    game.teleportTo(guild, {1100, 1700, 992}, 270, -20);
    capture("dormitory-bed-side");
    game.teleportTo(guild, {-192, 7250, -864}, 270, 50);
    capture("stair-alcove-ceiling-slit");
}

GAME_TEST(MM8WorldSweep, DISABLED_CaptureNecromancersGuildDormitoryFurniture) {
    // The bed needs to fit in the frame with the repaired wood visible below its mattress.
    ASSERT_FALSE(window->isVisible());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *path = std::getenv("MM8_WORLD_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    engine->config->debug.NoActors.setValue(true);
    const MapId guild = pMapTable->GetMapInfo("d19.blv");
    game.runGameRoutine([guild] {
        onMapLeave();
        startMapTransition(MapDestination(guild, MAP_START_POINT_PARTY));
    });
    game.skipLoadingScreen();
    game.goToGame();
    ASSERT_EQ(engine->_currentLoadedMapId, guild);
    const Vec3f stand(800, 1460, 992);
    ASSERT_TRUE(hasIndoorFloor(stand));
    pParty->eyeLevel = 10; // Both repaired strips under the bed rails face the floor.
    game.teleportTo(guild, stand, 325, 3);
    auto wood = tapes.custom([] { return indoorFaceBitmaps(std::array{1247, 1249}); });
    test.startTaping();
    game.tick();
    test.stopTaping();
    const std::string bitmap = fmt::format("{} 128x128", mm8::necromancersGuildFurnitureBitmap);
    EXPECT_EQ(wood, tape(std::vector{bitmap, bitmap}));
    writeOffscreenCapture(path, drawOffscreenGameFrame(game));
}

GAME_TEST(MM8WorldSweepProfile, DISABLED_WriteProfile) {
    // Parks every map in one session, returns to the island and saves it.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    keepSweepPartyAlive();
    const auto arrivals = sweepArrivals();
    for (MapId map : sweptMaps())
        ASSERT_NO_FATAL_FAILURE(travelTo(game, map, arrivals));
    ASSERT_NO_FATAL_FAILURE(travelTo(game, pMapTable->GetMapInfo("out01.odm"), arrivals));
    saveClassProfile(game, true);
    ASSERT_TRUE(ufs->exists("saves/save000.mm8"));
}

GAME_TEST(MM8WorldSweepProfile, DISABLED_VerifyProfile) {
    // A fresh process reads every parked map back from the saved file and rebuilds each one from it.
    ASSERT_TRUE(mm8::startupSessionProfile());
    keepSweepPartyAlive();
    const Blob saved = ufs->read("saves/save000.mm8");
    auto candidate = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), "save000.mm8", engine->_mm8SessionResources->view());
    ASSERT_TRUE(candidate);
    ASSERT_FALSE(candidate->fromBackup);
    for (MapId map : sweptMaps()) {
        const std::string name = deltaName(map);
        SCOPED_TRACE(name);
        ASSERT_TRUE(candidate->session->mapDeltas().contains(name));
        checkDeltaAgainstBase(map, candidate->session->mapDeltas().at(name), true);
    }

    loadClassProfile(game, "save000.mm8");
    const auto arrivals = sweepArrivals();
    for (MapId map : sweptMaps()) {
        if (pMapTable->pInfos[map].respawnIntervalDays == 0)
            continue; // Refills on every visit.
        const std::string name = deltaName(map);
        SCOPED_TRACE(name);
        ASSERT_NO_FATAL_FAILURE(travelTo(game, map, arrivals));
        const Blob baseEntry = pGames_LOD->read(pMapTable->pInfos[map].fileName);
        std::vector<Chest_MM7> chests;
        if (isIndoorFile(map)) {
            auto base = std::make_unique<IndoorLocation_MM8>();
            auto delta = std::make_unique<IndoorDelta_MM8>();
            decodeMM8IndoorBase(baseEntry, base.get());
            decodeMM8IndoorDelta(candidate->session->mapDeltas().at(name), *base, delta.get());
            chests = delta->chests;
            EXPECT_EQ(pLevelDecorations.size(), delta->decorationFlags.size());
            EXPECT_EQ(pIndoor->doors.size(), delta->doors.size());
        } else {
            auto base = std::make_unique<OutdoorLocation_MM8>();
            OutdoorDelta_MM8 delta;
            decodeMM8OutdoorBase(baseEntry, base.get());
            decodeMM8OutdoorDelta(candidate->session->mapDeltas().at(name), *base, &delta);
            chests = delta.chests;
            EXPECT_EQ(pLevelDecorations.size(), delta.decorationFlags.size());
        }
        ASSERT_EQ(vChests.size(), chests.size());
        for (size_t i = 0; i < chests.size(); ++i) {
            const auto stored = std::ranges::count_if(chests[i].items, [](const Item_MM7 &item) { return item.itemId != 0; });
            EXPECT_EQ(std::ranges::distance(vChests[i].inventory.entries()), stored) << "chest " << i;
        }
    }
    EXPECT_TRUE(ufs->read("saves/save000.mm8").str() == saved.str());
}
