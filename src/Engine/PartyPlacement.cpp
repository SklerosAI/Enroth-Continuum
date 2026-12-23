#include "PartyPlacement.h"

#include <cassert>
#include <cmath>

#include "Engine/Engine.h"
#include "Engine/Party.h"
#include "Engine/mm7_data.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Tables/DecorationTable.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/OutdoorTerrain.h"
#include "Engine/Data/TileData.h"
#include "Engine/MM8/MM8TravelRules.h"

#include "Application/GameConfig.h"

#include "Library/Logger/Logger.h"
#include "Library/Serialization/Serialization.h"

#include "Utility/AcceptanceRed.h"

static std::optional<PartyPlacement> placementForStartPoint(MapStartPoint point) {
    DecorationId decorationId = pDecorationTable->decorationId(toString(point));
    if (decorationId == DECORATION_NULL)
        return std::nullopt;

    std::optional<PartyPlacement> result;
    for (const LevelDecoration &decoration : pLevelDecorations) {
        if (decoration.uDecorationDescID != decorationId)
            continue;

        result.emplace();
        result->pos = decoration.vPosition;
        if (uCurrentlyLoadedLevelType == LEVEL_OUTDOOR && engine->gameTitle() != GameTitle::MM8) {
            // Spawn point in Harmondale from Barrow Downs is up in the sky, vanilla worked it around by
            // always placing the party on the ground.
            // TODO(pskelton): fix this with a data mod moving the spawn point onto the ground instead.
            bool onWater = false;
            int bmodelPid = 0;
            result->pos.z = ODM_GetFloorLevel(result->pos, &onWater, &bmodelPid);
        } else if (uCurrentlyLoadedLevelType == LEVEL_INDOOR) {
            int face = -1;
            result->pos.z = BLV_GetFloorLevel(result->pos, pIndoor->GetSector(result->pos), &face);
        }
        result->yaw = decoration._yawAngle;
        result->pitch = 0;
        if (engine->gameTitle() == GameTitle::MM8)
            break; // MM8-Rel.exe 0x448101..0x448164 uses the first matching marker and its authored height.
    }

    return result;
}

static bool isOpenGround(Vec2f point) {
    Vec3f pos(point.x, point.y, 0);
    if (pOutdoor->pTerrain.tileDataByGrid(worldToGrid(pos)).flags & (TILE_WATER | TILE_SHORE | TILE_BURN))
        return false;
    pos.z = pOutdoor->pTerrain.heightByPos(pos);
    bool onWater = false;
    int bmodelPid = -1;
    ODM_GetFloorLevel(pos, &onWater, &bmodelPid);
    return bmodelPid == -1 && !pOutdoor->pTerrain.isSlopeTooHighByPos(pos);
}

/**
 * @param point                         Side of the loaded outdoor map to arrive at, not `MAP_START_POINT_PARTY`.
 * @return                              A spot 512 units inside that edge, nearest the edge's middle in steps of 512
 *                                      units, with no water, shore, lava, model or steep slope within 256 units.
 *                                      The party faces into the map. Empty if the whole edge is blocked.
 */
static std::optional<PartyPlacement> placementInsideEdge(MapStartPoint point) {
    assert(point != MAP_START_POINT_PARTY);
    constexpr float edge = mm8::kBorderAxisLimit - 512;
    constexpr float clearance = 256;
    const bool northOrSouth = point == MAP_START_POINT_NORTH || point == MAP_START_POINT_SOUTH;
    const float side = point == MAP_START_POINT_NORTH || point == MAP_START_POINT_EAST ? edge : -edge;
    const int yaw = northOrSouth ? (side > 0 ? 1536 : 512) : (side > 0 ? 1024 : 0);
    for (int step = 0;; ++step) {
        const float along = (step + 1) / 2 * 512 * (step % 2 ? 1 : -1);
        if (std::abs(along) > edge)
            return std::nullopt;
        const Vec2f spot = northOrSouth ? Vec2f(along, side) : Vec2f(side, along);
        bool open = true;
        for (float dx : {-clearance, 0.0f, clearance})
            for (float dy : {-clearance, 0.0f, clearance})
                open = open && isOpenGround(spot + Vec2f(dx, dy));
        if (open)
            return PartyPlacement(Vec3f(spot.x, spot.y, pOutdoor->pTerrain.heightByPos(Vec3f(spot.x, spot.y, 0))), acceptanceRed("arrival-yaw") ? 0 : yaw, 0, 0);
    }
}

std::optional<PartyPlacement> MapDestination::resolvePlacement() const {
    if (const PartyPlacement *placement = std::get_if<PartyPlacement>(&_arrival))
        return *placement;
    if (const MapStartPoint *startPoint = std::get_if<MapStartPoint>(&_arrival)) {
        assert(_map == engine->_currentLoadedMapId); // The decoration we're looking for lives in the target map.
        auto placement = placementForStartPoint(*startPoint);
        if (placement || engine->gameTitle() != GameTitle::MM8 || uCurrentlyLoadedLevelType != LEVEL_OUTDOOR)
            return placement;
        if (*startPoint != MAP_START_POINT_PARTY && engine->config->gameplay.FixMM8MarkerlessBorderArrival.value())
            if (auto edge = placementInsideEdge(*startPoint))
                return edge; // Four shipped long-way border routes name a side their destination has no marker for.
        return PartyPlacement(Vec3f(0, 0, 0), 0, 0, 0); // Native 0x45FE18..0x45FE42 clears outdoor arrival before marker lookup.
    }
    return std::nullopt;
}

void placeParty(const PartyPlacement &placement) {
    Vec3f pos = placement.pos;

    if (uCurrentlyLoadedLevelType == LEVEL_INDOOR) {
        if (!pIndoor->GetSector(pos)) {
            MM_ERROR("placeParty - Cannot GetSector for target position ({}, {}, {}), skipping teleport", pos.x, pos.y, pos.z);
            return;
        }
        int sectorId = 0;
        int floorFaceId = -1;
        const float floorZ = GetIndoorFloorZ(pos + Vec3f(0, 0, pParty->radius), &sectorId, &floorFaceId); // Sampled as BLV_ProcessPartyActions samples it.
        if (floorFaceId != -1 && floorZ > pos.z)
            pos.z = floorZ; // Some shipped doors point under the floor, MM7's into Wromthrax's Cave and MM8's into the Dragon Cave.
    } else {
        bool partyIsOnWater = false;
        int floorFaceId = -1;
        float newFloorLevel = ODM_GetPartyFloorLevel(pos, &partyIsOnWater, &floorFaceId);
        if (pos.x < -maxPartyAxisDistance || pos.x > maxPartyAxisDistance ||
            pos.y < -maxPartyAxisDistance || pos.y > maxPartyAxisDistance) {
            MM_ERROR("placeParty - Target position ({}, {}, {}) is out of bounds, skipping teleport", pos.x, pos.y, pos.z);
            return;
        }
        // Warn about teleport height - party will be correctly z positioned on next update
        if (pos.z < newFloorLevel)
            MM_WARNING("placeParty - Target position ({}, {}, {}) is below the floor level of {}", pos.x, pos.y, pos.z, newFloorLevel);
    }

    pParty->pos = pos;
    pParty->velocity = Vec3f(0, 0, placement.zSpeed);
    pParty->uFallStartZ = pos.z;
    if (placement.yaw != -1)
        pParty->_viewYaw = placement.yaw;
    pParty->_viewPitch = placement.pitch;
}
