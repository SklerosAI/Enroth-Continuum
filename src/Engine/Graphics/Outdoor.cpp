#include "Engine/Graphics/Outdoor.h"


#include <cmath>
#include <algorithm>
#include <cstdint>
#include <exception>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "Engine/Graphics/Overlays.h"
#include "Engine/Engine.h"
#include "Engine/MM8/MM8ArcomageRules.h"
#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8Fog.h"
#include "Engine/MM8/MM8OutdoorSky.h"
#include "Engine/Mods/ArcomageArtifacts.h"
#include "Engine/MM8/MM8HazardRules.h"
#include "Engine/MM8/MM8SpecialJump.h"
#include "Engine/MM8/MM8WorldSource.h"
#include "Engine/MM8/MM8TravelRules.h"
#include "Engine/MM6/MM6CombatRules.h"
#include "Engine/EngineGlobals.h"
#include "Engine/MM6/MM6ChestRecordTransaction.h"
#include "Engine/MM6/MM6ChestRuntimeProjection.h"
#include "Engine/MM6/MM6ChestTitleState.h"
#include "Engine/MM6/MM6EventRuntimeRestoreForTest.h"
#include "Engine/MM6/MM6MapTransition.h"
#include "Engine/MM6/MM6MapVisit.h"
#include "Engine/MM6/MM6MonsterRules.h"
#include "Engine/MM6/MM6OutdoorBorderEligibility.h"
#include "Engine/MM6/MM6OutdoorFog.h"
#include "Engine/MM6/MM6OutdoorSky.h"
#include "Engine/MM6/MM6PartyFall.h"
#include "Engine/MM6/MM6V5FirstMapLoadAttempt.h"
#include "Engine/AssetsManager.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/Camera.h"
#include "Engine/Graphics/Collisions.h"
#include "Engine/Graphics/DecalBuilder.h"
#include "Engine/Tables/DecorationTable.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Graphics/Lighting.h"
#include "Engine/Graphics/MM8OutdoorTiles.h"
#include "Engine/Graphics/MM8OutdoorGeometry.h"
#include "Engine/Graphics/LightsStack.h"
#include "Engine/Graphics/ParticleEngine.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/Graphics/Weather.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Random/Random.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Chest.h"
#include "Engine/MM8/MM8UnicornKing.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Objects/MonsterEnumFunctions.h"
#include "Engine/Objects/RefillArtifacts.h"
#include "Engine/Party.h"
#include "Engine/PartyPlacement.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/EntitySnapshots.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Snapshots/TableSerialization.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Snapshots/MM6OutdoorSnapshot.h"
#include "Engine/Snapshots/MM6OutdoorDeltaSnapshot.h"
#include "Engine/SpellFxRenderer.h"
#include "Engine/Spells/MM8RacialSpells.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/TileTable.h"
#include "Engine/Timer.h"
#include "Engine/TurnEngine/TurnEngine.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/Graphics/BspRenderer.h"
#include "Engine/MapEnumFunctions.h"
#include "Engine/MM6/MM6Archive.h"
#include "Engine/MM6/MM6NativeActorResistanceBytes.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Resources/LOD.h"
#include "Engine/SaveLoad.h"
#include "Engine/Seasons.h"
#include "Engine/Data/TileEnumFunctions.h"

#include "GUI/GUIProgressBar.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIRest.h"
#include "GUI/UI/UITransition.h"

#include "Media/Audio/AudioPlayer.h"

#include "Library/Logger/Logger.h"
#include "Library/Snapshots/CommonSnapshots.h"
#include "Library/LodFormats/LodFormats.h"

#include "Utility/String/Ascii.h"
#include "Utility/Memory/FreeDeleter.h"
#include "Utility/Math/TrigLut.h"
#include "Utility/Exception.h"

OutdoorLocation *pOutdoor = nullptr;
ODMRenderParams *pODMRenderParams = nullptr;

SkyBillboardStruct SkyBillboard;  // skybox planes

static constexpr IndexedArray<std::array<MapId, 4>, MAP_EMERALD_ISLAND, MAP_SHOALS> footTravelDestinations = {
    // from                      north                south                east                 west
    {MAP_EMERALD_ISLAND,        {MAP_INVALID,         MAP_INVALID,         MAP_INVALID,         MAP_INVALID}},
    {MAP_HARMONDALE,            {MAP_TULAREAN_FOREST, MAP_BARROW_DOWNS,    MAP_TULAREAN_FOREST, MAP_ERATHIA}},
    {MAP_ERATHIA,               {MAP_DEYJA,           MAP_BRACADA_DESERT,  MAP_HARMONDALE,      MAP_TATALIA}},
    {MAP_TULAREAN_FOREST,       {MAP_AVLEE,           MAP_HARMONDALE,      MAP_INVALID,         MAP_DEYJA}},
    {MAP_DEYJA,                 {MAP_TULAREAN_FOREST, MAP_ERATHIA,         MAP_TULAREAN_FOREST, MAP_ERATHIA}},
    {MAP_BRACADA_DESERT,        {MAP_ERATHIA,         MAP_INVALID,         MAP_BARROW_DOWNS,    MAP_INVALID}},
    {MAP_CELESTE,               {MAP_INVALID,         MAP_INVALID,         MAP_INVALID,         MAP_INVALID}},
    {MAP_PIT,                   {MAP_INVALID,         MAP_INVALID,         MAP_INVALID,         MAP_INVALID}},
    {MAP_EVENMORN_ISLAND,       {MAP_INVALID,         MAP_INVALID,         MAP_INVALID,         MAP_INVALID}},
    {MAP_MOUNT_NIGHON,          {MAP_INVALID,         MAP_INVALID,         MAP_INVALID,         MAP_INVALID}},
    {MAP_BARROW_DOWNS,          {MAP_HARMONDALE,      MAP_BRACADA_DESERT,  MAP_HARMONDALE,      MAP_BRACADA_DESERT}},
    {MAP_LAND_OF_THE_GIANTS,    {MAP_INVALID,         MAP_INVALID,         MAP_INVALID,         MAP_INVALID}},
    {MAP_TATALIA,               {MAP_INVALID,         MAP_INVALID,         MAP_ERATHIA,         MAP_INVALID}},
    {MAP_AVLEE,                 {MAP_INVALID,         MAP_TULAREAN_FOREST, MAP_TULAREAN_FOREST, MAP_INVALID}},
    {MAP_SHOALS,                {MAP_INVALID,         MAP_INVALID,         MAP_INVALID,         MAP_INVALID}}
};

static constexpr IndexedArray<std::array<int, 4>, MAP_EMERALD_ISLAND, MAP_SHOALS> footTravelTimes = {
    // from                  north south east west
    {MAP_EMERALD_ISLAND,        {0, 0, 0, 0}},
    {MAP_HARMONDALE,            {5, 5, 7, 5}},
    {MAP_ERATHIA,               {5, 5, 5, 5}},
    {MAP_TULAREAN_FOREST,       {5, 5, 0, 5}},
    {MAP_DEYJA,                 {7, 5, 5, 4}},
    {MAP_BRACADA_DESERT,        {5, 0, 5, 0}},
    {MAP_CELESTE,               {0, 0, 0, 0}},
    {MAP_PIT,                   {0, 0, 0, 0}},
    {MAP_EVENMORN_ISLAND,       {0, 0, 0, 0}},
    {MAP_MOUNT_NIGHON,          {0, 0, 0, 0}},
    {MAP_BARROW_DOWNS,          {5, 7, 7, 5}},
    {MAP_LAND_OF_THE_GIANTS,    {0, 0, 0, 0}},
    {MAP_TATALIA,               {0, 0, 5, 0}},
    {MAP_AVLEE,                 {0, 7, 5, 0}},
    {MAP_SHOALS,                {0, 0, 0, 0}},
};

static constexpr IndexedArray<std::array<MapStartPoint, 4>, MAP_EMERALD_ISLAND, MAP_SHOALS> footTravelArrivalPoints = {
    // from                      north                south                east                 west
    {MAP_EMERALD_ISLAND,        {MAP_START_POINT_PARTY, MAP_START_POINT_PARTY, MAP_START_POINT_PARTY, MAP_START_POINT_PARTY}},
    {MAP_HARMONDALE,            {MAP_START_POINT_SOUTH, MAP_START_POINT_NORTH, MAP_START_POINT_SOUTH, MAP_START_POINT_EAST}},
    {MAP_ERATHIA,               {MAP_START_POINT_SOUTH, MAP_START_POINT_NORTH, MAP_START_POINT_WEST,  MAP_START_POINT_EAST}},
    {MAP_TULAREAN_FOREST,       {MAP_START_POINT_EAST,  MAP_START_POINT_NORTH, MAP_START_POINT_PARTY, MAP_START_POINT_EAST}},
    {MAP_DEYJA,                 {MAP_START_POINT_WEST,  MAP_START_POINT_NORTH, MAP_START_POINT_WEST,  MAP_START_POINT_NORTH}},
    {MAP_BRACADA_DESERT,        {MAP_START_POINT_SOUTH, MAP_START_POINT_PARTY, MAP_START_POINT_WEST,  MAP_START_POINT_PARTY}},
    {MAP_CELESTE,               {MAP_START_POINT_PARTY, MAP_START_POINT_PARTY, MAP_START_POINT_PARTY, MAP_START_POINT_PARTY}},
    {MAP_PIT,                   {MAP_START_POINT_PARTY, MAP_START_POINT_PARTY, MAP_START_POINT_PARTY, MAP_START_POINT_PARTY}},
    {MAP_EVENMORN_ISLAND,       {MAP_START_POINT_PARTY, MAP_START_POINT_PARTY, MAP_START_POINT_PARTY, MAP_START_POINT_PARTY}},
    {MAP_MOUNT_NIGHON,          {MAP_START_POINT_PARTY, MAP_START_POINT_PARTY, MAP_START_POINT_PARTY, MAP_START_POINT_PARTY}},
    {MAP_BARROW_DOWNS,          {MAP_START_POINT_SOUTH, MAP_START_POINT_EAST,  MAP_START_POINT_SOUTH, MAP_START_POINT_EAST}},
    {MAP_LAND_OF_THE_GIANTS,    {MAP_START_POINT_PARTY, MAP_START_POINT_PARTY, MAP_START_POINT_PARTY, MAP_START_POINT_PARTY}},
    {MAP_TATALIA,               {MAP_START_POINT_PARTY, MAP_START_POINT_PARTY, MAP_START_POINT_WEST,  MAP_START_POINT_PARTY}},
    {MAP_AVLEE,                 {MAP_START_POINT_PARTY, MAP_START_POINT_NORTH, MAP_START_POINT_NORTH, MAP_START_POINT_PARTY}},
    {MAP_SHOALS,                {MAP_START_POINT_PARTY, MAP_START_POINT_PARTY, MAP_START_POINT_PARTY, MAP_START_POINT_PARTY}},
};

struct FogProbabilityTableEntry {
    unsigned char small_fog_chance;
    unsigned char average_fog_chance;
    unsigned char dense_fog_chance;
    unsigned char unused;
};

static constexpr IndexedArray<FogProbabilityTableEntry, MAP_EMERALD_ISLAND, MAP_SHOALS> fog_probability_table = {
    {MAP_EMERALD_ISLAND,        {20, 10, 5, 0}},
    {MAP_HARMONDALE,            {20, 10, 5, 0}},
    {MAP_ERATHIA,               {20, 10, 5, 0}},
    {MAP_TULAREAN_FOREST,       {20, 10, 5, 0}},
    {MAP_DEYJA,                 {20, 10, 5, 0}},
    {MAP_BRACADA_DESERT,        {10, 5, 0, 0}},
    {MAP_CELESTE,               {0, 0, 0, 0}},
    {MAP_PIT,                   {0, 0, 0, 0}},
    {MAP_EVENMORN_ISLAND,       {20, 30, 50, 0}},
    {MAP_MOUNT_NIGHON,          {30, 20, 10, 0}},
    {MAP_BARROW_DOWNS,          {10, 5, 0, 0}},
    {MAP_LAND_OF_THE_GIANTS,    {20, 10, 5, 0}},
    {MAP_TATALIA,               {20, 10, 5, 0}},
    {MAP_AVLEE,                 {20, 10, 5, 0}},
    {MAP_SHOALS,                {0, 100, 0, 0}}
};

// for future sky textures?
static constexpr std::array<int, 9> skyTexturesIds1 = {{3, 3, 3, 3, 3, 3, 3, 3, 3}};
static constexpr std::array<int, 7> skyTexturesIds2 = {{3, 3, 3, 3, 3, 3, 3}};

/**
 * @param pos                           Position of the party on MM8 terrain.
 * @param isRunning                     Whether the party runs.
 * @return                              Footstep sound for the tile under `pos`.
 */
static SoundId mm8TerrainWalkSound(const Vec3f &pos, bool isRunning) {
    const int tileId = pOutdoor->pTerrain.tileIdByGrid(worldToGrid(pos));
    return mm8::walkSound(pOutdoor->mm8TileTable, tileId, pTileTable->tile(tileId).sourceTileset, isRunning);
}

//----- (0047A59E) --------------------------------------------------------
void OutdoorLocation::ExecDraw(unsigned int bRedraw) {
    /*pCamera3D->debug_flags = 0;
    if (viewparams->draw_d3d_outlines)
        pCamera3D->debug_flags |= ODM_RENDER_DRAW_D3D_OUTLINES;*/

    // if (bRedraw || true /*render->pRenderD3D*/) {
        // pODMRenderParams->RotationToInts();
        // sub_481ED9_MessWithODMRenderParams();

        // inlined

        //----- (00481ED9) --------------------------------------------------------
        // void sub_481ED9_MessWithODMRenderParams() {
            pODMRenderParams->uNumPolygons = 0;
            // pODMRenderParams->uNumEdges = 0;
            // pODMRenderParams->uNumSpans = 0;
            // pODMRenderParams->uNumSurfs = 0;
            pODMRenderParams->uNumBillboards = 0;
            // pODMRenderParams->field_44 = 0;
        //}

    //}

    if (pParty->uCurrentMinute != pOutdoor->uLastSunlightUpdateMinute)
        pOutdoor->UpdateSunlightVectors();

    pOutdoor->UpdateFog();
    // pCamera3D->sr_Reset_list_0037C();

    SkyBillboard.CalcSkyFrustumVec(1, 0, 0, 0, 1, 0);  // sky box frustum
    render->DrawOutdoorSky();
    render->DrawOutdoorTerrain();
    render->DrawOutdoorBuildings();

    // TODO(pskelton): consider order of drawing / lighting
    pMobileLightsStack->uNumLightsActive = 0;
    pStationaryLightsStack->uNumLightsActive = 0;
    engine->StackPartyTorchLight();

    // engine->PrepareBloodsplats(); // not used?
    UpdateDiscoveredArea(worldToGrid(pParty->pos));

    uNumDecorationsDrawnThisFrame = 0;
    uNumSpritesDrawnThisFrame = 0;
    uNumBillboardsToDraw = 0;

    PrepareActorsDrawList();

    if (!pODMRenderParams->bDoNotRenderDecorations)
        render->PrepareDecorationsRenderList_ODM();

    render->DrawSpriteObjects();
    render->TransformBillboards();

    // temp hack to show snow every third day in winter
    switch (pParty->uCurrentMonth) {
        case 11:
        case 0:
        case 1:
            pWeather->bRenderSnow = (pParty->uCurrentDayOfMonth % 3) == 0;
            break;
        default:
            pWeather->bRenderSnow = false;
            break;
    }
}

//----- (00441CFF) --------------------------------------------------------
void OutdoorLocation::Draw() {
    pOutdoor->ExecDraw(true);

    engine->DrawParticles();
    // pWeather->Draw(); // Engine::DrawGUI already calls this once a frame, a second call doubles the snow speed.
    trail_particle_generator.UpdateParticles();
}

//----- (00488E23) --------------------------------------------------------
double OutdoorLocation::GetFogDensityByTime() {
    if (pParty->uCurrentHour < 5) { // Night.
        pWeather->bNight = true;
        return 60.0 * 0.016666668;
    } else if (pParty->uCurrentHour >= 5 && pParty->uCurrentHour < 6) { // Dawn.
        pWeather->bNight = false;
        return (60.0 - (double)(60 * pParty->uCurrentHour +
                                pParty->uCurrentMinute - 300)) *
               0.016666668;
    } else if (pParty->uCurrentHour >= 6 && pParty->uCurrentHour < 20) { // Day.
        pWeather->bNight = false;
        return 0.0;
    } else if (pParty->uCurrentHour >= 20 &&
               pParty->uCurrentHour < 21) { // Dusk.
        pWeather->bNight = false;
        return ((double)(pParty->uCurrentHour - 20) * 60.0 +
                (double)(signed int)pParty->uCurrentMinute) *
               0.016666668;
    } else { // Night.
        pWeather->bNight = true;
        return 60.0 * 0.016666668;
    }
}

//----- (00488F5C) --------------------------------------------------------
bool OutdoorLocation::Initialize(std::string_view filename, int days_played,
                                 int respawn_interval_days,
                                 bool *outdoors_was_respawned, bool *outdoors_was_refilled) {
    decal_builder->Reset(0);
    engine->particle_engine->ResetParticles();

    if (!filename.empty()) {
        Release();

        Load(filename, days_played, respawn_interval_days, outdoors_was_respawned, outdoors_was_refilled);

        if (isMapUnderwater(engine->gameTitle(), engine->_currentLoadedMapId))
            SetUnderwaterFog();

        return true;
    }

    return false;
}

MapDestination OutdoorLocation::getTravelDestination(int partyX, int partyY) {
    if (engine->gameTitle() == GameTitle::MM6)
        return mm6::borderTravelDestination(partyX, partyY);
    if (engine->gameTitle() == GameTitle::MM8) {
        const auto *route = mm8::borderRoute(mm8::travelRules(), pMapTable->pInfos[engine->_currentLoadedMapId].fileName, partyX, partyY);
        if (!route)
            return {};
        uDefaultTravelTime_ByFoot = route->travelDays;
        return MapDestination(pMapTable->GetMapInfo(fmt::format("out{:02}.odm", route->map)), static_cast<MapStartPoint>(route->arrival));
    }

    int direction;
    MapId currentMap = engine->_currentLoadedMapId;
    MapId destinationMap;

    if (!isMapOutdoor(currentMap))
        return {};

    // Check which side of the map
    if (partyX < -maxPartyAxisDistance)
        direction = 3; // west
    else if (partyX > maxPartyAxisDistance)
        direction = 2; // east
    else if (partyY < -maxPartyAxisDistance)
        direction = 1; // south
    else if (partyY > maxPartyAxisDistance)
        direction = 0; // north
    else
        return {};

    if (currentMap == MAP_AVLEE && direction == 3) {  // to Shoals
        bool wholePartyUnderwaterSuitEquipped = true;
        for (Character &player : pParty->pCharacters) {
            if (!player.hasUnderwaterSuitEquipped()) {
                wholePartyUnderwaterSuitEquipped = false;
                break;
            }
        }

        if (wholePartyUnderwaterSuitEquipped) {
            uDefaultTravelTime_ByFoot = 1;
            pParty->uFlags &= ~(PARTY_FLAG_BURNING | PARTY_FLAG_STANDING_ON_WATER | PARTY_FLAG_WATER_DAMAGE);
            return MapDestination(MAP_SHOALS, MAP_START_POINT_EAST);
        }
    } else if (currentMap == MAP_SHOALS && direction == 2) {  // from Shoals
        uDefaultTravelTime_ByFoot = 1;
        pParty->uFlags &= ~(PARTY_FLAG_BURNING | PARTY_FLAG_STANDING_ON_WATER | PARTY_FLAG_WATER_DAMAGE);
        return MapDestination(MAP_AVLEE, MAP_START_POINT_WEST);
    }
    destinationMap = footTravelDestinations[currentMap][direction];
    if (destinationMap == MAP_INVALID)
        return {};

    assert(destinationMap <= MAP_SHOALS);

    uDefaultTravelTime_ByFoot = footTravelTimes[currentMap][direction];
    return MapDestination(destinationMap, footTravelArrivalPoints[currentMap][direction]);
}

//----- (004892E6) --------------------------------------------------------
void OutdoorLocation::UpdateSunlightVectors() {
    unsigned int minutes;  // edi@3
    double v8;        // st7@4

    // Stored by night too, or a matching minute at 5:00 AM skips the sunrise update.
    if (engine->gameTitle() == GameTitle::MM7 ||
        ((engine->gameTitle() == GameTitle::MM6 || engine->gameTitle() == GameTitle::MM8) &&
         engine->config->gameplay.FixSunriseLight.value()))
        this->uLastSunlightUpdateMinute = pParty->uCurrentMinute;

    if (pParty->uCurrentHour >= 5 && pParty->uCurrentHour < 21) {
        minutes = pParty->uCurrentMinute + 60 * (pParty->uCurrentHour - 5);

        this->vSunlight.x = std::cos((minutes * M_PI) / 960.0);
        this->vSunlight.y = 0;
        this->vSunlight.z = std::sin((minutes * M_PI) / 960.0);

        if (minutes >= 480)
            v8 = 960 - minutes;
        else
            v8 = minutes;
        this->max_terrain_dimming_level = (int)(20.0 - v8 / 480.0 * 20.0);
        this->uLastSunlightUpdateMinute = pParty->uCurrentMinute;
    }
}

//----- (004893C1) --------------------------------------------------------
void OutdoorLocation::UpdateFog() {
    fFogDensity = GetFogDensityByTime();
}

int OutdoorLocation::getNumFoodRequiredToRestInCurrentPos(const Vec3f &pos) {
    bool is_on_water = false;
    int floor_face_id = -1;
    ODM_GetFloorLevel(pos, &is_on_water, &floor_face_id);
    if (pParty->isAirborne() || floor_face_id != -1 || is_on_water) {
        return 2;
    }

    return foodRequiredForTile(engine->gameTitle(), pTerrain.tileDataByGrid(worldToGrid(pos)));
}

//----- (00489487) --------------------------------------------------------
static void setMM6Fog(MapWeather *weather, const mm6::OutdoorFog &fog) {
    if (fog.foggy) {
        weather->flags |= MAP_WEATHER_FOGGY;
    } else {
        weather->flags &= ~MAP_WEATHER_FOGGY;
    }
    weather->fogWeakDistance = fog.weakDistance;
    weather->fogStrongDistance = fog.strongDistance;
}

void OutdoorLocation::SetFog() {
    if (engine->gameTitle() == GameTitle::MM6) {
        const mm6::OutdoorFog fog = mm6::rollOutdoorFog(mm6::fogChances(), pMapTable->pInfos[engine->_currentLoadedMapId].fileName,
                                                        mm6::mapVisitFog(mm6DeltaBytes), vrng);
        setMM6Fog(&weather, fog);
        mm6::recordMapVisitFog(mm6DeltaBytes, fog);
        return;
    }

    const MapId map_id = engine->_currentLoadedMapId;
    mm8::FogChances chances;
    if (engine->gameTitle() == GameTitle::MM8) {
        chances = mm8::nativeFogChances(mm8::executable(), map_id);
    } else {
        if (map_id == MAP_INVALID || map_id == MAP_CELESTE || map_id == MAP_PIT || map_id > MAP_SHOALS)
            return;
        const FogProbabilityTableEntry &entry = fog_probability_table[map_id];
        chances = {entry.small_fog_chance, entry.average_fog_chance, entry.dense_fog_chance};
    }

    const int chance = vrng->random(100);
    if (chance < chances.light) {
        weather.flags |= MAP_WEATHER_FOGGY;
        weather.fogWeakDistance = 4096;
        weather.fogStrongDistance = 8192;
    } else if (chance < chances.light + chances.average) {
        weather.fogWeakDistance = 0;
        weather.fogStrongDistance = 4096;
        weather.flags |= MAP_WEATHER_FOGGY;
    } else if (chances.dense && chance < chances.light + chances.average + chances.dense) {
        weather.fogWeakDistance = 0;
        weather.fogStrongDistance = 2048;
        weather.flags |= MAP_WEATHER_FOGGY;
    } else {
        weather.flags &= ~MAP_WEATHER_FOGGY;
    }

    if (isMapUnderwater(engine->gameTitle(), map_id))
        SetUnderwaterFog();
}

//----- (0047CDE2) --------------------------------------------------------
void OutdoorLocation::CreateDebugLocation() {
    mm8MapTimerTail.fill(0); // No native delta owns this debug location.
    this->pTerrain.createDebugTerrain();
    // Drop model views before clearing their backing storage.
    this->pBModels.clear();
    this->vertices.clear();
    this->faces.clear();
    this->pSpawnPoints.clear();

    this->pOMAP.fill(0);
    this->pFaceIDLIST.clear();
    this->sky_texture_filename = "plansky1";
    this->sky_texture = assets->getBitmap(this->sky_texture_filename);
}

//----- (0047CF9C) --------------------------------------------------------
void OutdoorLocation::Release() {
    this->sky_texture_filename = "sky043";

    pBModels.clear();
    vertices.clear();
    faces.clear();
    pSpawnPoints.clear();
    pFaceIDLIST.clear();
    mm6DeltaBytes.clear();
    mm8MapTimerTail.fill(0);

    // free shader data for outdoor location
    render->ReleaseTerrain();

    if (viewparams->location_minimap)
        assets->releaseImage(viewparams->location_minimap);
    viewparams->location_minimap = nullptr;
}

void OutdoorLocation::Load(std::string_view filename, int days_played, int respawn_interval_days, bool *outdoors_was_respawned,
                           bool *outdoors_was_refilled) {
    // TODO(captainurist): figure out whether we still need the underwater tint and mist color below.
    //if (engine->IsUnderwater()) {
    //    pPaletteManager->pPalette_tintColor[0] = 0x10;
    //    pPaletteManager->pPalette_tintColor[1] = 0xC2;
    //    pPaletteManager->pPalette_tintColor[2] = 0x99;
    //    pPaletteManager->SetMistColor(37, 143, 92);
    //} else {
    //    pPaletteManager->pPalette_tintColor[0] = 0;
    //    pPaletteManager->pPalette_tintColor[1] = 0;
    //    pPaletteManager->pPalette_tintColor[2] = 0;
    //    if (pPaletteManager->pPalette_mistColor[0] != 128 ||
    //        pPaletteManager->pPalette_mistColor[1] != 128 ||
    //        pPaletteManager->pPalette_mistColor[2] != 128) {
    //        pPaletteManager->SetMistColor(128, 128, 128);
    //        //pPaletteManager->RecalculateAll();
    //    }
    //}

    std::string_view minimap_filename = filename.substr(0, filename.length() - 4);
    viewparams->location_minimap = assets->getIcon(minimap_filename);

    std::string odm_filename = std::string(filename);
    odm_filename.replace(odm_filename.length() - 4, 4, ".odm");

    OutdoorLocation_MM8 location;
    Blob mapEntry = pGames_LOD->read(odm_filename); // read throws.
    Blob mapData = engine->gameTitle() == GameTitle::MM6 ? decodeMM6ArchiveEntry(mapEntry) : lod::decodeMaybeCompressed(mapEntry);
    if (engine->gameTitle() == GameTitle::MM6)
        deserializeMM6Outdoor(mapData, &location);
    else if (engine->gameTitle() == GameTitle::MM8)
        deserialize(mapData, &location);
    else
        deserialize(mapData, static_cast<OutdoorLocation_MM7 *>(&location));
    if (engine->gameTitle() == GameTitle::MM8) {
        // Publish a complete bank, never append to the previous map's tile table.
        TileTable selected;
        mm8TileTable = static_cast<unsigned char>(location.description.back());
        deserialize(engine->resources()->eventsData(mm8::outdoorTileTable(mm8TileTable)), &selected, GameTitle::MM8);
        *pTileTable = std::move(selected);
    }
    const OutdoorLocation_MM7 &base = location;
    reconstruct(location, this, engine->gameTitle());
    const std::vector<Vec3f> artifactSpawns = refillArtifactSpawns(pMapTable->pInfos[pMapTable->GetMapInfo(filename)], pSpawnPoints);

    // ****************.ddm file*********************//

    std::string ddm_filename = fmt::format("{}.ddm", filename.substr(0, filename.length() - 4));

    if (engine->gameTitle() == GameTitle::MM6) {
        bool respawnInitial = true;
        bool respawnTimed = false;
        MM6OutdoorDeltaSnapshot delta;
        std::optional<RefillArtifacts> keptArtifacts;
        std::optional<std::set<ItemId>> carriedBefore;
        try {
            std::optional<Blob> parked = mm6::parkedMapDelta(ddm_filename);
            Blob blob = parked ? std::move(*parked) : decodeMM6ArchiveEntry(pMapDeltas.at(ddm_filename));
            delta = decodeMM6OutdoorDelta(blob);
            respawnInitial = delta.lastRespawnDay == 0;
            if (engineFlags & ENGINE_LOADING_SAVEGAME)
                respawn_interval_days = 0x1BAF800;
            if (!respawnInitial && days_played - static_cast<int>(delta.lastRespawnDay) >= respawn_interval_days)
                respawnTimed = true;
        } catch (const std::exception &e) {
            MM_ERROR("Failed to load MM6 '{}', respawning location: {}", ddm_filename, e.what());
        }

        if (respawnInitial || respawnTimed) {
            Blob original = decodeMM6ArchiveEntry(pGames_LOD->read(ddm_filename));
            MM6OutdoorDeltaSnapshot fresh = decodeMM6OutdoorDelta(original);
            if (respawnTimed) {
                const mm6::ParkedMapRuntime *parked = mm6::parkedMapRuntime(ddm_filename);
                carriedBefore = parked ? carriedArtifacts(parked->actors) : carriedArtifacts(delta.actors);
                if (allArtifactsModEnabled()) {
                    if (!mm6::keepRespawnedChestItems(delta.wire.part(mm6::OutdoorDeltaPart::Chests), fresh.wire.part(mm6::OutdoorDeltaPart::Chests),
                                                      [](int id) { return isArtifactOrRelicItem(static_cast<ItemId>(id)); }))
                        throw Exception("The refilled MM6 map '{}' has no chest record left for an artifact", ddm_filename);
                    const std::vector<std::uint8_t> kept = mm6::encodeOutdoorDelta(fresh.wire);
                    fresh = decodeMM6OutdoorDelta(Blob::copy(kept.data(), kept.size()));
                } else if (engine->config->gameplay.FixUnopenedChestArtifacts.value()) {
                    mm6::refundRespawnedChestArtifacts(delta.wire.part(mm6::OutdoorDeltaPart::Chests), &mm6::chestTitleState().generatedArtifactFlags);
                }
                keptArtifacts.emplace();
                const std::span<const std::uint8_t> chestsBefore = delta.wire.part(mm6::OutdoorDeltaPart::Chests);
                if (parked) {
                    collectRefillArtifacts(parked->actors, parked->sprites, artifactSpawns, &*keptArtifacts);
                    collectMM6RefillUniqueItems(parked->actors, parked->sprites, chestsBefore, &*keptArtifacts);
                } else {
                    std::vector<Actor> actors(delta.actors.size());
                    for (size_t i = 0; i < actors.size(); ++i)
                        reconstruct(delta.actors[i], &actors[i]);
                    std::vector<SpriteObject> sprites;
                    reconstructMM6GroundItems(delta.wire.part(mm6::OutdoorDeltaPart::GroundItems).subspan(4), &sprites);
                    collectRefillArtifacts(actors, sprites, artifactSpawns, &*keptArtifacts);
                    collectMM6RefillUniqueItems(actors, sprites, chestsBefore, &*keptArtifacts);
                }
                if (keptArtifacts->uniqueItemsBefore) {
                    if (!dropTakenMM6ChestItems(*keptArtifacts, fresh.wire.part(mm6::OutdoorDeltaPart::Chests)))
                        throw Exception("The refilled MM6 map '{}' has a malformed chest part", ddm_filename);
                    const std::vector<std::uint8_t> dropped = mm6::encodeOutdoorDelta(fresh.wire);
                    fresh = decodeMM6OutdoorDelta(Blob::copy(dropped.data(), dropped.size()));
                }
                fresh.respawnCount = delta.respawnCount;
                fresh.lastRespawnDay = delta.lastRespawnDay;
                fresh.fullyRevealedCells = delta.fullyRevealedCells;
                fresh.partiallyRevealedCells = delta.partiallyRevealedCells;
                std::copy(delta.wire.part(mm6::OutdoorDeltaPart::ResetHeader).begin(),
                          delta.wire.part(mm6::OutdoorDeltaPart::ResetHeader).end(),
                          fresh.wire.part(mm6::OutdoorDeltaPart::ResetHeader).begin());
                std::copy(delta.wire.part(mm6::OutdoorDeltaPart::Visibility).begin(),
                          delta.wire.part(mm6::OutdoorDeltaPart::Visibility).end(),
                          fresh.wire.part(mm6::OutdoorDeltaPart::Visibility).begin());
                std::copy(delta.wire.part(mm6::OutdoorDeltaPart::Tail).begin(),
                          delta.wire.part(mm6::OutdoorDeltaPart::Tail).end(),
                          fresh.wire.part(mm6::OutdoorDeltaPart::Tail).begin()); // The visit block.
            }
            delta = std::move(fresh);
        }

        ddm.respawnCount = delta.respawnCount;
        ddm.lastRespawnDay = delta.lastRespawnDay;
        lastVisitTime = mm6::mapLastVisit(delta.wire.bytes);
        weather = MapWeather{};
        reconstruct(delta.fullyRevealedCells, &uFullyRevealedCellOnMap);
        reconstruct(delta.partiallyRevealedCells, &uPartiallyRevealedCellOnMap);
        const auto actorResistances = mm6::decodeNativeActorResistanceBytes(
            delta.wire, delta.actors.size(), GameTitle::MM6);
        reconstruct(delta.actors, &pActors);
        nextActorReuseScanStart = 0;
        for (size_t i = 0; i < pActors.size(); ++i) {
            pActors[i].id = i;
            const auto &res = actorResistances[i];
            pActors[i].monsterInfo.mm6Resistances = mm6::MonsterResistances{
                res[0], res[1], res[2], res[3], res[4], res[5]};
        }
        reconstructMM6GroundItems(delta.wire.part(mm6::OutdoorDeltaPart::GroundItems).subspan(4), &pSpriteObjects);
        vChests.resize(delta.chests.size());
        for (size_t i = 0; i < delta.chests.size(); ++i) {
            // This location's position is derived later from its own chest
            // events. Reusing the vector must not carry the previous map's
            // position into the pre-generation MM6 chest/sidecar join.
            vChests[i].position.reset();
            mm6::reconstructChest(delta.chests[i], &vChests[i], i);
        }

        if (respawnInitial || respawnTimed) {
            ddm.lastRespawnDay = days_played;
            if (respawnTimed)
                ddm.respawnCount++;
            auto reset = delta.wire.part(mm6::OutdoorDeltaPart::ResetHeader);
            for (size_t i = 0; i < 4; ++i) {
                reset[i] = static_cast<std::uint8_t>(std::uint32_t(ddm.respawnCount) >> (i * 8));
                reset[i + 4] = static_cast<std::uint8_t>(std::uint32_t(ddm.lastRespawnDay) >> (i * 8));
            }
        }
        // MM6 has no verified mapping for the 200 persistent bytes or the
        // 56-byte tail. Keep their exact decoded bytes for the later writer.
        mm6DeltaBytes = std::move(delta.wire.bytes);
        *outdoors_was_respawned = respawnInitial || respawnTimed;
        *outdoors_was_refilled = respawnTimed;
        mm6::restoreParkedMap(ddm_filename, *outdoors_was_respawned);
        if (*outdoors_was_respawned)
            settleRespawnedCarriedArtifacts(carriedBefore);
        if (keptArtifacts)
            restoreRefillArtifacts(*keptArtifacts);
    } else {
        bool respawnInitial = false; // Perform initial location respawn?
        bool respawnTimed = false; // Perform timed location respawn?
        OutdoorDelta_MM8 delta;
        std::optional<Item> storedRing;
        std::optional<arcomage::StoredArchitectRing> architectRing;
        std::optional<RefillArtifacts> keptArtifacts;
        std::optional<std::set<ItemId>> carriedBefore;
        auto readDelta = [&](const Blob &blob) {
            if (engine->gameTitle() == GameTitle::MM8)
                deserialize(blob, &delta, tags::context(base));
            else
                deserialize(blob, static_cast<OutdoorDelta_MM7 *>(&delta), tags::context(base));
        };
        if (Blob blob = lod::decodeMaybeCompressed(pMapDeltas.at(ddm_filename))) {
            try {
                readDelta(blob);

                size_t totalFaces = 0;
                for (BSPModel &model : pBModels)
                    totalFaces += model.faces.size();

                // Level was changed externally and we have a save there? Don't crash, just respawn.
                if (delta.header.totalFacesCount && delta.header.bmodelCount && delta.header.decorationCount &&
                    (delta.header.totalFacesCount != totalFaces || delta.header.bmodelCount != pBModels.size() || delta.header.decorationCount != pLevelDecorations.size()))
                    respawnInitial = true;

                // Entering the level for the 1st time?
                if (delta.header.info.lastRespawnDay == 0)
                    respawnInitial = true;

                if (engineFlags & ENGINE_LOADING_SAVEGAME)
                    respawn_interval_days = 0x1BAF800;

                if (!respawnInitial && days_played - delta.header.info.lastRespawnDay >= respawn_interval_days)
                    respawnTimed = true;
            } catch (const Exception &e) {
                MM_ERROR("Failed to load '{}', respawning location: {}", ddm_filename, e.what());
                respawnInitial = true;
            }
        }

        assert(respawnInitial + respawnTimed <= 1);
        *outdoors_was_refilled = respawnTimed;

        if (respawnInitial) {
            readDelta(lod::decodeMaybeCompressed(pGames_LOD->read(ddm_filename)));
            *outdoors_was_respawned = true;
        } else if (respawnTimed) {
            carriedBefore = carriedArtifacts(delta.actors);
            keptArtifacts = collectRefillArtifacts(delta.actors, delta.spriteObjects, delta.chests, artifactSpawns);
            if (!allArtifactsModEnabled() && engine->gameTitle() == GameTitle::MM8 && engine->config->gameplay.FixUnopenedChestArtifacts.value())
                mm8::refundUnseenChestArtifacts(delta.chests);
            auto header = delta.header;
            auto fullyRevealedCells = delta.fullyRevealedCells;
            auto partiallyRevealedCells = delta.partiallyRevealedCells;
            auto lastVisitTime = delta.lastVisitTime;
            auto weather = delta.weather; // The sky and fog of the last visit, and in MM8 the timer tail.
            storedRing = mm8::storedWarlordRing(delta.chests);
            architectRing = arcomage::storedArchitectRing(delta.chests);
            readDelta(lod::decodeMaybeCompressed(pGames_LOD->read(ddm_filename)));
            delta.header = header;
            delta.fullyRevealedCells = fullyRevealedCells;
            delta.partiallyRevealedCells = partiallyRevealedCells;
            delta.lastVisitTime = lastVisitTime;
            delta.weather = weather;
            *outdoors_was_respawned = true;
        } else {
            *outdoors_was_respawned = false;
        }

        if (engine->gameTitle() == GameTitle::MM8)
            reconstruct(delta, this, mm8::liveInventoryContext(), mm8::nativeChestSizes());
        else
            reconstruct(static_cast<const OutdoorDelta_MM7 &>(delta), this);
        if (storedRing)
            mm8::restoreStoredWarlordRing(*storedRing);
        if (architectRing)
            arcomage::restoreStoredArchitectRing(*architectRing);
        if (respawnInitial || respawnTimed)
            settleRespawnedCarriedArtifacts(carriedBefore);
        if (keptArtifacts)
            restoreRefillArtifacts(*keptArtifacts);

        if (respawnTimed || respawnInitial)
            ddm.lastRespawnDay = days_played;
        if (respawnTimed)
            ddm.respawnCount++;
    }

    // LABEL_150:
    if (engine->gameTitle() == GameTitle::MM6) {
        weather.skyTextureName = mm6::outdoorSky(mm6DeltaBytes, pParty->uCurrentDayOfMonth, vrng);
        setMM6Fog(&weather, mm6::mapVisitFog(mm6DeltaBytes));
    } else if (engine->gameTitle() == GameTitle::MM8) {
        weather.skyTextureName = mm8::outdoorSky(mm8::executable(), pMapTable->GetMapInfo(filename), pParty->_questBits[static_cast<QuestBit>(228)],
                                                 lastVisitTime, weather.skyTextureName, pParty->uCurrentDayOfMonth, vrng);
    } else if (pWeather->bRenderSnow) {  // Ritor1: it's include for snow
        weather.skyTextureName = "sky19";
    } else if (lastVisitTime) {
        if (lastVisitTime.toDays() % 28 != pParty->uCurrentDayOfMonth) {
            int sky_to_use;
            if (vrng->random(100) >= 20)
                sky_to_use = skyTexturesIds1[vrng->random(9)];
            else
                sky_to_use = skyTexturesIds2[vrng->random(7)];
            weather.skyTextureName = fmt::format("plansky{}", sky_to_use);
        }
    } else {
        weather.skyTextureName = "plansky3";
    }

    this->sky_texture = assets->getBitmap(weather.skyTextureName);

    if (engine->config->graphics.SeasonsChange.value())
        pOutdoor->pTerrain.changeSeason(pParty->uCurrentMonth, engine->gameTitle());
}

//----- (0047EF60) --------------------------------------------------------
int OutdoorLocation::UpdateDiscoveredArea(Vec2i gridPos) {
    for (int i = -10; i < 10; i++) {
        int currYpos = gridPos.y + i - 20;
        for (int j = -10; j < 10; j++) {
            int currXpos = gridPos.x + j - 20;
            int distanceSquared = i * i + j * j;
            if (distanceSquared <= 100 && currYpos >= 0 && currYpos <= 87 && currXpos >= 0 && currXpos <= 87) {
                unsigned char v13 = 1 << (7 - currXpos % 8);
                this->uPartiallyRevealedCellOnMap[currYpos][currXpos / 8] |= v13;
                if (distanceSquared <= 49)
                    this->uFullyRevealedCellOnMap[currYpos][currXpos / 8] |= v13;
            }
        }
    }
    return 1;
}

//----- (0047F04C) --------------------------------------------------------
bool OutdoorLocation::IsMapCellFullyRevealed(int x_pos, int y_pos) {
    if (x_pos < 0 || x_pos >= 88 || y_pos < 0 || y_pos >= 88)
        return false;
    else
        return (uFullyRevealedCellOnMap[y_pos][x_pos / 8] & (1 << (7 - (x_pos) % 8))) != 0;
}

//----- (0047F097) --------------------------------------------------------
bool OutdoorLocation::IsMapCellPartiallyRevealed(int x_pos, int y_pos) {
    if (x_pos < 0 || x_pos >= 88 || y_pos < 0 || y_pos >= 88)
        return false;
    else
        return (uPartiallyRevealedCellOnMap[y_pos][x_pos / 8] & (1 << (7 - (x_pos) % 8))) != 0;
}

//----- (0047F138) --------------------------------------------------------
bool OutdoorLocation::PrepareDecorations() {
    int v1 = 0;

    decorationsWithSound.clear();
    for (unsigned i = 0; i < pLevelDecorations.size(); ++i) {
        LevelDecoration *decor = &pLevelDecorations[i];

        const DecorationData *decoration = pDecorationTable->decoration(decor->uDecorationDescID);

        if (decoration->uSoundID != SOUND_Invalid) {
            decorationsWithSound.push_back(i);
        }

        if (engine->gameTitle() == GameTitle::MM7 && engine->_currentLoadedMapId == MAP_EVENMORN_ISLAND && decor->uCog == 20)
            decor->uFlags |= LEVEL_DECORATION_OBELISK_CHEST;
        if (!decor->uEventID) {
            if (decor->IsInteractive()) {
                if (v1 < 124) {
                    decor->eventVarId = v1;
                    if (!engine->_persistentVariables.decorVars[v1++])
                        decor->uFlags |= LEVEL_DECORATION_INVISIBLE;
                }
            }
        }
    }

    pGameLoadingUI_ProgressBar->Progress();
    return true;
}

//----- (0047F2D3) --------------------------------------------------------
bool OutdoorLocation::InitalizeActors(MapId a1) {
    bool alert_status;  // [sp+348h] [bp-8h]@1
                       //  int v9; // [sp+34Ch] [bp-4h]@1

    alert_status = false;
    const bool mm8Map = engine->gameTitle() == GameTitle::MM8 && a1 != MAP_INVALID;
    for (Actor &actor : pActors) {
        if (!(actor.attributes & ACTOR_UNKNOW7)) {
            if (!alert_status) {
                if (mm8Map && mm8::isUnicornKing(pMapTable->pInfos[a1].fileName, actor))
                    actor.attributes |= ACTOR_MM8_UNICORN_KING;
                actor.currentActionTime = 0_ticks;
                actor.currentActionLength = 0_ticks;
                if (actor.attributes & ACTOR_UNKNOW11)
                    actor.aiState = AIState::Disabled;
                if (actor.aiState != AIState::Removed &&
                    actor.aiState != AIState::Disabled &&
                    (actor.hp == 0 ||
                     actor.monsterInfo.hp == 0))
                    actor.aiState = AIState::Dead;
                actor.velocity.x = 0;
                actor.velocity.y = 0;
                actor.velocity.z = 0;
                actor.UpdateAnimation();
                if (engine->gameTitle() != GameTitle::MM6) // MM6.exe keeps the hostility, 0x46E880.
                    actor.monsterInfo.hostilityType = HOSTILITY_FRIENDLY;
                actor.PrepareSprites(0);
            } else {
                actor.aiState = AIState::Disabled;
                actor.attributes |= ACTOR_UNKNOW11;
            }
        } else if (a1 == MAP_INVALID) {
            actor.aiState = AIState::Disabled;
            actor.attributes |= ACTOR_UNKNOW11;
        } else if (alert_status) {
            if (mm8Map && mm8::isUnicornKing(pMapTable->pInfos[a1].fileName, actor))
                actor.attributes |= ACTOR_MM8_UNICORN_KING;
            actor.currentActionTime = 0_ticks;
            actor.currentActionLength = 0_ticks;
            if (actor.attributes & ACTOR_UNKNOW11)
                actor.aiState = AIState::Disabled;
            if (actor.aiState != AIState::Removed &&
                actor.aiState != AIState::Disabled &&
                (actor.hp == 0 ||
                 actor.monsterInfo.hp == 0))
                actor.aiState = AIState::Dead;
            actor.velocity.x = 0;
            actor.velocity.y = 0;
            actor.velocity.z = 0;
            actor.UpdateAnimation();
            if (engine->gameTitle() != GameTitle::MM6)
                actor.monsterInfo.hostilityType = HOSTILITY_FRIENDLY;
            actor.PrepareSprites(0);
        } else {
            actor.aiState = AIState::Disabled;
            actor.attributes |= ACTOR_UNKNOW11;
            alert_status = GetAlertStatus();
        }
    }

    pGameLoadingUI_ProgressBar->Progress();
    return 1;
}

// TODO: move to actors?
//  combined with IndoorLocation::PrepareActorRenderList_BLV() (0043FDED) ----
//----- (0047B42C) --------------------------------------------------------
void OutdoorLocation::PrepareActorsDrawList() {
    unsigned int Angle_To_Cam;   // eax@11
    Duration Cur_Action_Time;    // eax@16
    SpriteFrame *frame;  // eax@24
    int Sprite_Octant;           // [sp+24h] [bp-3Ch]@11

    for (int i = 0; i < pActors.size(); ++i) {
        pActors[i].attributes &= ~ACTOR_VISIBLE;
        if ((pActors[i].attributes & ACTOR_MM8_UNICORN_KING) && !mm8::updateUnicornKing(pActors[i]))
            continue;
        if (pActors[i].aiState == Removed || pActors[i].aiState == Disabled) {
            continue;
        }

        if (uNumBillboardsToDraw >= 500) return;

        // view culling
        if (uCurrentlyLoadedLevelType == LEVEL_INDOOR) {
            bool onlist = false;
            for (unsigned j = 0; j < pBspRenderer->uNumVisibleNotEmptySectors; j++) {
                if (pBspRenderer->pVisibleSectorIDs_toDrawDecorsActorsEtcFrom[j] == pActors[i].sectorId) {
                    onlist = true;
                    break;
                }
            }
            if (!onlist) continue;
        } else {
            if (!IsCylinderInFrustum(pActors[i].pos, pActors[i].radius)) continue;
        }

        Angle_To_Cam = TrigLUT.atan2(pActors[i].pos.x - pCamera3D->vCameraPos.x, pActors[i].pos.y - pCamera3D->vCameraPos.y);
        Sprite_Octant = ((signed int)(TrigLUT.uIntegerPi +
                                      ((signed int)TrigLUT.uIntegerPi >> 3) + pActors[i].yawAngle -
                                      Angle_To_Cam) >> 8) & 7;

        Cur_Action_Time = pActors[i].currentActionTime;
        if (pParty->bTurnBasedModeOn) {
            if (pActors[i].currentActionAnimation == ANIM_Walking)
                Cur_Action_Time = i * 32_ticks + animTimer->time();
        } else {
            if (pActors[i].currentActionAnimation == ANIM_Walking)
                Cur_Action_Time = i * 32_ticks + gameTimer->time();
        }

        if (pActors[i].buffs[ACTOR_BUFF_STONED].Active() ||
            pActors[i].buffs[ACTOR_BUFF_PARALYZED].Active())
            Cur_Action_Time = 0_ticks;

        Vec3f posMod = pActors[i].pos;
        int v49 = 0;
        float v4 = 0.0f;
        if (pActors[i].aiState == Summoned) {
            if (pActors[i].summonerId.type() != OBJECT_Actor ||
                pActors[pActors[i].summonerId.id()]
                .monsterInfo.specialAbilityDamageDiceSides != 1) {
                posMod.z += floorf(pActors[i].height * 0.5f + 0.5f);
            } else {
                v49 = 1;
                spell_fx_renderer->_4A7F74(pActors[i].pos.x, pActors[i].pos.y, posMod.z);
                v4 = (1.0 - (double)pActors[i].currentActionTime.ticks() /
                            (double)pActors[i].currentActionLength.ticks()) *
                     (double)(2 * pActors[i].height);
                posMod.z -= floorf(v4 + 0.5f);
                if (posMod.z > pActors[i].pos.z) posMod.z = pActors[i].pos.z;
            }
        }


        if (pActors[i].aiState == Summoned && !v49)
            frame = pSpriteFrameTable->GetFrame(uSpriteID_Spell11, Cur_Action_Time);
        else if (pActors[i].aiState == Resurrected)
            frame = pSpriteFrameTable->GetFrameReversed(pActors[i].spriteIds[pActors[i].currentActionAnimation], Cur_Action_Time);
        else
            frame = pSpriteFrameTable->GetFrame(
                pActors[i].spriteIds[pActors[i].currentActionAnimation], Cur_Action_Time);

        // no sprite frame to draw
        if (frame->spriteName == "null") continue;


        if (frame->glowRadius) {
            pMobileLightsStack->AddLight(posMod, pActors[i].sectorId, frame->glowRadius, colorTable.White,
                                         _4E94D3_light_type);
        }

        BillboardFlags flags = billboardFlagsForSprite(frame->flags, Sprite_Octant);
        if (pActors[i].buffs[ACTOR_BUFF_STONED].Active()) {
            flags |= BILLBOARD_STONED;
        }

        Vec2f billScale = { frame->scale, frame->scale };
        if (pActors[i].buffs[ACTOR_BUFF_SHRINK].Active() && pActors[i].buffs[ACTOR_BUFF_SHRINK].power > 0) {
            billScale.y /= pActors[i].buffs[ACTOR_BUFF_SHRINK].power;
        } else if (pActors[i].massDistortionTime) {
            billScale.y *= spell_fx_renderer->_4A806F_get_mass_distortion_value(&pActors[i]);
        }

        if (render->AddBillboardIfVisible(frame->sprites[Sprite_Octant], frame->paletteId, posMod, billScale, flags, Pid(OBJECT_Actor, i), pActors[i].sectorId)) {
            ++uNumSpritesDrawnThisFrame;
            pActors[i].attributes |= ACTOR_VISIBLE;
            // TODO(pskelton): drop tint color anyway?
            pBillboardRenderList[uNumBillboardsToDraw - 1].sTintColor = pMonsterList->monsters[pActors[i].monsterInfo.id].tintColor;
        }
    }
}

static float partyTerrainHeight(const Vec3f &pos, bool waterWalk) {
    float height = pOutdoor->pTerrain.heightByPos(pos);
    if (engine->gameTitle() == GameTitle::MM8 && engine->config->gameplay.FixMM8OutdoorLiquidFloor.value()) {
        const auto flags = pOutdoor->pTerrain.tileDataByGrid(worldToGrid(pos)).flags;
        height += mm8::outdoorPartyFloorOffset(static_cast<bool>(flags & TILE_WATER),
            static_cast<bool>(flags & TILE_BURN), waterWalk, mm8::partyLevitates());
    }
    return height;
}

static float outdoorFloorLevel(const Vec3f &pos, bool *pIsOnWater, int *faceId, float terrainHeight) {
    std::array<int, 20> current_Face_id{};                   // dword_721110
    std::array<float, 20> odm_floor_level{};                   // idb
    current_Face_id[0] = -1;
    odm_floor_level[0] = terrainHeight;
    *pIsOnWater = pOutdoor->pTerrain.isWaterByPos(pos);

    int surface_count = 1;

    for (BSPModel &model : pOutdoor->pBModels) {
        if (!model.boundingBox.containsXY(pos.x, pos.y))
            continue;

        if (model.faces.empty())
            continue;

        for (int faceId : model.faces) {
            BLVFace &face = pOutdoor->faces[faceId];
            if (face.Ethereal())
                continue;

            if (face.vertexIds.empty())
                continue;

            if (face.polygonType != POLYGON_Floor && face.polygonType != POLYGON_InBetweenFloorAndWall)
                continue;

            if (!face.boundingBox.containsXY(pos.x, pos.y))
                continue;

            int slack = engine->config->debug.FloorChecksEps.value();
            if (!face.Contains(pos, model.index, slack, FACE_XY_PLANE))
                continue;

            int floor_level;
            if (face.polygonType == POLYGON_Floor) {
                floor_level = pOutdoor->vertices[face.vertexIds[0]].z;
            } else {
                floor_level = face.zCalc.calculate(pos.x, pos.y);
            }
            odm_floor_level[surface_count] = floor_level;
            current_Face_id[surface_count] = face.faceId;
            surface_count++;

            if (surface_count >= 20)
                break;
        }

        if (surface_count >= 20)
            break; // The break above only exits the face loop, without this one the next model overruns the arrays.
    }

    if (surface_count == 1) {
        *faceId = -1;
        return odm_floor_level[0]; // No bmodels, just the terrain.
    }

    float current_floor_level = odm_floor_level[0];
    int current_idx = 0;
    for (unsigned i = 1; i < surface_count; ++i) {
        if (current_floor_level <= pos.z + 5) {
            if (odm_floor_level[i] >= current_floor_level && odm_floor_level[i] <= pos.z + 5) {
                current_floor_level = odm_floor_level[i];
                current_idx = i;
            }
        } else if (odm_floor_level[i] < current_floor_level) {
            current_floor_level = odm_floor_level[i];
            current_idx = i;
        }
    }
    *faceId = current_Face_id[current_idx];

    if (current_idx)
        *pIsOnWater = pOutdoor->faces[current_Face_id[current_idx]].isFluid();

    return std::max(odm_floor_level[0], odm_floor_level[current_idx]);
}

float ODM_GetFloorLevel(const Vec3f &pos, bool *pIsOnWater, int *faceId) {
    return outdoorFloorLevel(pos, pIsOnWater, faceId, pOutdoor->pTerrain.heightByPos(pos));
}

float ODM_GetPartyFloorLevel(const Vec3f &pos, bool *pIsOnWater, int *faceId, bool waterWalk) {
    return outdoorFloorLevel(pos, pIsOnWater, faceId, partyTerrainHeight(pos, waterWalk));
}

//----- (0046BE0A) --------------------------------------------------------
void ODM_UpdateUserInputAndOther() {
    ODM_ProcessPartyActions();

    if (pParty->pos.x < -maxPartyAxisDistance || pParty->pos.x > maxPartyAxisDistance ||
        pParty->pos.y < -maxPartyAxisDistance || pParty->pos.y > maxPartyAxisDistance) {
        MapDestination destination = pOutdoor->getTravelDestination(pParty->pos.x, pParty->pos.y);
        bool partyStateBlocks;
        if (engine->gameTitle() == GameTitle::MM6) {
            const bool permits = engine->config->gameplay.FixFlyingBorderOffer.value()
                ? mm6::borderOfferPartyStatePermits(GameTitle::MM6, pParty->uFlags, pParty->bFlying)
                : mm6::borderOfferPartyFlagsPermit(GameTitle::MM6, pParty->uFlags);
            const bool knockedOut = engine->config->gameplay.FixKnockedOutBorderOffer.value() && pParty->canActCount() == 0;
            partyStateBlocks = !permits || knockedOut;
        } else {
            partyStateBlocks = !engine->IsUnderwater() &&
                (pParty->isAirborne() || (pParty->uFlags & (PARTY_FLAG_STANDING_ON_WATER | PARTY_FLAG_WATER_DAMAGE)) ||
                 pParty->uFlags & PARTY_FLAG_BURNING || pParty->bFlying);
        }
        if (partyStateBlocks || destination.map() == MAP_INVALID) {
            pParty->pos.x = std::clamp(pParty->pos.x, -maxPartyAxisDistance, maxPartyAxisDistance);
            pParty->pos.y = std::clamp(pParty->pos.y, -maxPartyAxisDistance, maxPartyAxisDistance);
        } else {
            pDialogueWindow = std::make_unique<GUIWindow_Travel>();  // TravelUI_Load();
        }
    }

    UpdateActors_ODM();
}
//----- (0041F54A) --------------------------------------------------------
void OutdoorLocation::LoadActualSkyFrame() {
    if (rest_ui_sky_frame_current) {
        assets->releaseImage(rest_ui_sky_frame_current);
        rest_ui_sky_frame_current = nullptr;
    }

    rest_ui_sky_frame_current = assets->getIcon(
        fmt::format("TERRA{:0{}}", pParty->uCurrentMinute / 6 + 10 * pParty->uCurrentHour,
                    engine->gameTitle() == GameTitle::MM8 ? 4 : 3));
}

OutdoorLocation::OutdoorLocation() {
    this->decal_builder = EngineIocContainer::ResolveDecalBuilder();
    this->spell_fx_renderer = EngineIocContainer::ResolveSpellFxRenderer();

    this->sky_texture = nullptr;

    uLastSunlightUpdateMinute = 0;

    engine->config->graphics.SeasonsChange.addListener(this, [this](bool seasonsChange) {
        pTerrain.changeSeason(seasonsChange ? pParty->uCurrentMonth : 6, engine->gameTitle());
        render->ReleaseTerrain();
    });
}

OutdoorLocation::~OutdoorLocation() {
    engine->config->graphics.SeasonsChange.removeListeners(this);
}

static bool partyBuffHasMovementMana(PartyBuff key, bool allMagic) {
    SpellBuff &buff = pParty->pPartyBuffs[key];
    Character *caster = mm8::resolvePartyBuffCaster(pParty->pCharacters, buff.caster);
    if (!caster) {
        buff.Reset(); // A flag0 external buff has no mana owner; never index or impersonate an occupied member.
        if (key == PARTY_BUFF_FLY)
            pParty->bFlying = false;
        return false;
    }
    return caster->mana > 0 || allMagic;
}

// TODO(pskelton): Magic numbers
// TODO(pskelton): check pointer maths for updating fly and waterwalk overlays
// TODO(pskelton): Split function up
// TODO(pskelton): Pass party as param
//----- (00473893) --------------------------------------------------------
static void setPartyTravelOverlayHidden(PartyBuff key, bool hidden) {
    const uint16_t handle = pParty->pPartyBuffs[key].overlayId;
    if (engine->gameTitle() == GameTitle::MM8) {
        mm8::setTravelOverlayHidden(pActiveOverlayList, handle, hidden);
    } else if (hidden) {
        engine->_persistentVariables.decorVars[20 * handle + 119] |= 1;
    } else {
        engine->_persistentVariables.decorVars[20 * handle + 119] &= 0xFE;
    }
}

void ODM_ProcessPartyActions() {
    bool waterWalkActive = false;
    pParty->uFlags &= ~PARTY_FLAG_STANDING_ON_WATER;
    if (pParty->WaterWalkActive()) {
        waterWalkActive = true;
        setPartyTravelOverlayHidden(PARTY_BUFF_WATER_WALK, true);
        if (!pParty->pPartyBuffs[PARTY_BUFF_WATER_WALK].isGM && !partyBuffHasMovementMana(PARTY_BUFF_WATER_WALK, false))
            waterWalkActive = false;
    }

    int floorFaceId = -1;
    bool partyIsOnWater = false;

    float floorZ = ODM_GetPartyFloorLevel(pParty->pos, &partyIsOnWater, &floorFaceId, waterWalkActive);
    bool partyNotOnModel = floorFaceId == -1;
    int currentGroundLevel = floorZ + 1;
    bool partyAtHighSlope = pOutdoor->pTerrain.isSlopeTooHighByPos(pParty->pos);
    float touchingLevel = currentGroundLevel;
    if (partyAtHighSlope && partyNotOnModel)
        touchingLevel = floorZ + 1; // A landing leaves the party up to a unit above the truncated ground level.

    bool partyHasFeatherFall = pParty->FeatherFallActive() || (engine->gameTitle() != GameTitle::MM8 && pParty->wearsItem(ITEM_ARTIFACT_LADYS_ESCORT))
                                    || pParty->uFlags & (PARTY_FLAG_LANDING | PARTY_FLAG_JUMPING);
    if (partyHasFeatherFall)
        pParty->uFallStartZ = floorZ;
    else
        floorZ = pParty->uFallStartZ;
    if (engine->gameTitle() == GameTitle::MM6)
        mm6::hurtPartyLandedAtFrameStart(currentGroundLevel, partyHasFeatherFall);
    if (engine->gameTitle() == GameTitle::MM8 && !partyHasFeatherFall &&
        pParty->uFallStartZ - pParty->pos.z > 512 && pParty->pos.z <= currentGroundLevel) {
        // GOG474144..474267: this initial landing already respects native72/522, even without the GF collision fix.
        // The grounded branch below resets uFallStartZ before post-collision damage can run in the same frame.
        pParty->giveFallDamage(pParty->uFallStartZ - pParty->pos.z);
    }

    // face id of any model ceiling face above party
    int ceilingFaceID = 0;
    // height of any model ceiling above party
    int ceilingHeight = -1;

    if (pParty->bFlying)
        ceilingHeight = GetCeilingHeight(pParty->pos.x, pParty->pos.y, pParty->pos.z + pParty->height, &ceilingFaceID);

    // is the party in the air - NB not accurate when on slopes of models
    bool partyNotTouchingFloor = false;
    if (pParty->pos.z <= touchingLevel) {  // landing from flight
        ceilingHeight = -1;
        pParty->bFlying = false;
        pParty->uFlags &= ~(PARTY_FLAG_LANDING | PARTY_FLAG_JUMPING);
    } else {
        partyNotTouchingFloor = true;
    }

    bool partyCloseToGround = pParty->pos.z - currentGroundLevel <= 32;

    // check if we should be flying
    if (!engine->IsUnderwater() && !pParty->FlyActive()) {
        pParty->bFlying = false;
        pParty->uFlags &= ~PARTY_FLAG_LANDING;
    }

     // is party standing on any trigger faces
    int triggerID = 0;
    if (!partyNotTouchingFloor) {
        if (pParty->floor_face_id != floorFaceId && floorFaceId != -1) {
            const BLVFace &face = pOutdoor->faces[floorFaceId];
            if (face.attributes & FACE_PRESSURE_PLATE) {
                triggerID = face.eventId;
            }
        }
        pParty->floor_face_id = floorFaceId;
    }

    // set params before input
    Vec3f partyInputSpeed = Vec3f(0, 0, pParty->velocity.z);
    if (pParty->bFlying) {
        partyInputSpeed.z = 0;
    }
    int partyOldFlightZ = pParty->sPartySavedFlightZ;

    bool partyIsRunning = false;
    bool partyIsWalking = false;
    bool noFlightBob = false;

    bool flyDown = false;

    // TODO(captainurist): #time think about a better way to write this formula.
    int64_t dturn = gameTimer->dt().ticks() * pParty->_yawRotationSpeed * TrigLUT.uIntegerPi / 180 / Duration::TICKS_PER_REALTIME_SECOND;
    while (pPartyActionQueue->uNumActions) {
        switch (pPartyActionQueue->Next()) {
            case PARTY_FlyUp:
            {
                if (!pParty->FlyActive() && !engine->IsUnderwater()) break;

                if (engine->gameTitle() == GameTitle::MM8 && (pParty->uFlags & static_cast<PartyFlag>(0x800)))
                    mm8::releaseSpriteCarrier(pParty);
                pParty->bFlying = false;
                if (engine->IsUnderwater() ||
                    pParty->pPartyBuffs[PARTY_BUFF_FLY].isGM ||
                    partyBuffHasMovementMana(PARTY_BUFF_FLY, engine->config->debug.AllMagic.value())) {
                    if (pParty->sPartySavedFlightZ < engine->config->gameplay.MaxFlightHeight.value() || partyNotTouchingFloor) {
                        pParty->bFlying = true;
                        pParty->velocity.z = 0;
                        noFlightBob = true;
                        pParty->uFlags &= ~(PARTY_FLAG_LANDING | PARTY_FLAG_JUMPING);
                        if (pParty->sPartySavedFlightZ < engine->config->gameplay.MaxFlightHeight.value()) {
                            partyInputSpeed.z = pParty->walkSpeed * 4;
                            partyOldFlightZ = pParty->pos.z;
                        }
                    }
                }
            } break;

            case PARTY_FlyDown:
                if (engine->gameTitle() == GameTitle::MM8 && (pParty->uFlags & static_cast<PartyFlag>(0x800)))
                    mm8::releaseSpriteCarrier(pParty);
                // Fly down behaviour is now handled below with landing
                flyDown = true;
                break;

            case PARTY_TurnLeft:
                if (engine->config->settings.TurnSpeed.value() > 0)
                    pParty->_viewYaw += engine->config->settings.TurnSpeed.value();  // discrete turn
                else
                    pParty->_viewYaw += dturn * fTurnSpeedMultiplier;  // time-based smooth turn

                pParty->_viewYaw &= TrigLUT.uDoublePiMask;
                break;

            case PARTY_TurnRight:
                if (engine->config->settings.TurnSpeed.value() > 0)
                    pParty->_viewYaw -= engine->config->settings.TurnSpeed.value();
                else
                    pParty->_viewYaw -= dturn * fTurnSpeedMultiplier;

                pParty->_viewYaw &= TrigLUT.uDoublePiMask;
                break;

            case PARTY_FastTurnLeft:
                if (engine->config->settings.TurnSpeed.value() > 0)
                    pParty->_viewYaw += engine->config->settings.TurnSpeed.value();
                else
                    pParty->_viewYaw += 2.0f * fTurnSpeedMultiplier * dturn;

                pParty->_viewYaw &= TrigLUT.uDoublePiMask;
                break;

            case PARTY_FastTurnRight:
                if (engine->config->settings.TurnSpeed.value() > 0)
                    pParty->_viewYaw -= engine->config->settings.TurnSpeed.value();
                else
                    pParty->_viewYaw -= 2.0f * fTurnSpeedMultiplier * dturn;

                pParty->_viewYaw &= TrigLUT.uDoublePiMask;
                break;

            case PARTY_StrafeLeft:
            {
                float sin_y = sinf(2 * M_PI * pParty->_viewYaw / 2048.0);
                float dx = sin_y * pParty->walkSpeed * fWalkSpeedMultiplier;
                partyInputSpeed.x -= dx / 2;

                float cos_y = cosf(2 * M_PI * pParty->_viewYaw / 2048.0);
                float dy = cos_y * pParty->walkSpeed * fWalkSpeedMultiplier;
                partyInputSpeed.y += dy / 2;

                partyIsWalking = true;
            } break;

            case PARTY_StrafeRight:
            {
                float sin_y = sinf(2 * M_PI * pParty->_viewYaw / 2048.0);
                float dx = sin_y * pParty->walkSpeed * fWalkSpeedMultiplier;
                partyInputSpeed.x += dx / 2;

                float cos_y = cosf(2 * M_PI * pParty->_viewYaw / 2048.0);
                float dy = cos_y * pParty->walkSpeed * fWalkSpeedMultiplier;
                partyInputSpeed.y -= dy / 2;

                partyIsWalking = true;
            } break;

            case PARTY_WalkForward:
            {
                float sin_y = sinf(2 * M_PI * pParty->_viewYaw / 2048.0),
                      cos_y = cosf(2 * M_PI * pParty->_viewYaw / 2048.0);

                float dx = cos_y * pParty->walkSpeed * fWalkSpeedMultiplier;
                float dy = sin_y * pParty->walkSpeed * fWalkSpeedMultiplier;

                if (engine->config->debug.TurboSpeed.value()) {
                    partyInputSpeed.x += dx * 12;
                    partyInputSpeed.y += dy * 12;
                } else {
                    partyInputSpeed.x += dx;
                    partyInputSpeed.y += dy;
                }

                partyIsWalking = true;
            } break;

            case PARTY_RunForward:
            {
                float sin_y = sinf(2 * M_PI * pParty->_viewYaw / 2048.0);
                float cos_y = cosf(2 * M_PI * pParty->_viewYaw / 2048.0);

                float dx = cos_y * pParty->walkSpeed * fWalkSpeedMultiplier;
                float dy = sin_y * pParty->walkSpeed * fWalkSpeedMultiplier;

                if (pParty->bFlying) {
                    if (engine->config->debug.TurboSpeed.value()) {
                        partyInputSpeed.x += dx * 24;
                        partyInputSpeed.y += dy * 24;
                    } else {
                        partyInputSpeed.x += 4 * dx;
                        partyInputSpeed.y += 4 * dy;
                    }
                } else if (partyAtHighSlope && floorFaceId == -1) {
                    partyInputSpeed.x += dx;
                    partyInputSpeed.y += dy;
                    partyIsWalking = true;
                } else {
                    if (engine->config->debug.TurboSpeed.value()) {
                        partyInputSpeed.x += dx * 12;
                        partyInputSpeed.y += dy * 12;
                    } else {
                        partyInputSpeed.x += 2 * dx;
                        partyInputSpeed.y += 2 * dy;
                    }

                    partyIsRunning = true;
                    pParty->_ranSinceRecovery = true;
                }
            } break;

            case PARTY_WalkBackward: {
                float sin_y = sinf(2 * M_PI * pParty->_viewYaw / 2048.0);
                float cos_y = cosf(2 * M_PI * pParty->_viewYaw / 2048.0);

                float dx = cos_y * pParty->walkSpeed * fBackwardWalkSpeedMultiplier;
                partyInputSpeed.x -= dx;

                float dy = sin_y * pParty->walkSpeed * fBackwardWalkSpeedMultiplier;
                partyInputSpeed.y -= dy;
                partyIsWalking = true;
            } break;

            case PARTY_RunBackward:
            {
                float sin_y = sinf(2 * M_PI * pParty->_viewYaw / 2048.0);
                float cos_y = cosf(2 * M_PI * pParty->_viewYaw / 2048.0);

                float dx = cos_y * pParty->walkSpeed * fBackwardWalkSpeedMultiplier;
                float dy = sin_y * pParty->walkSpeed * fBackwardWalkSpeedMultiplier;

                if (pParty->bFlying) {
                    partyInputSpeed.x -= 4 * dx;
                    partyInputSpeed.y -= 4 * dy;
                } else {
                    partyInputSpeed.x -= dx;
                    partyInputSpeed.y -= dy;
                    partyIsWalking = true;
                }
            } break;

            case PARTY_CenterView:
                pParty->_viewPitch = 0;
                break;

            case PARTY_LookUp:
                pParty->_viewPitch += engine->config->settings.VerticalTurnSpeed.value();
                if (pParty->_viewPitch > 128) pParty->_viewPitch = 128;
                if (pParty->hasActiveCharacter()) {
                    pParty->activeCharacter().playReaction(SPEECH_LOOK_UP);
                }
                break;

            case PARTY_LookDown:
                pParty->_viewPitch -= engine->config->settings.VerticalTurnSpeed.value();
                if (pParty->_viewPitch < -128) pParty->_viewPitch = -128;
                if (pParty->hasActiveCharacter()) {
                    pParty->activeCharacter().playReaction(SPEECH_LOOK_DOWN);
                }
                break;

            case PARTY_Jump:
                if ((!partyAtHighSlope || floorFaceId != -1) &&
                    // to avoid jump hesitancy when moving downhill
                    (!partyNotTouchingFloor || (partyCloseToGround && partyInputSpeed.z <= 0)) &&
                    pParty->jump_strength &&
                    !(partyIsOnWater && partyNotOnModel && !waterWalkActive) &&
                    !(pParty->uFlags & PARTY_FLAG_BURNING)) {
                    partyNotTouchingFloor = true;
                    partyInputSpeed.z += pParty->jump_strength * 96.0f;
                    // boost party upwards slightly so we dont "land" straight away
                    pParty->pos.z += 1;
                }
                break;

            case PARTY_Land:
                if (engine->gameTitle() == GameTitle::MM8 && (pParty->uFlags & static_cast<PartyFlag>(0x800)))
                    mm8::releaseSpriteCarrier(pParty);
                if (pParty->bFlying) {
                    pParty->uFlags |= PARTY_FLAG_LANDING;
                }
                pPartyActionQueue->uNumActions = 0;
                break;

            default:
                assert(false);
        }
    }

    // Behaviour divergence from vanilla - now treat landing process as flying down for consistency
    if (pParty->uFlags & PARTY_FLAG_LANDING || flyDown) {
        if (pParty->FlyActive() || engine->IsUnderwater()) {
            pParty->bFlying = false;
            if (engine->IsUnderwater() ||
                pParty->pPartyBuffs[PARTY_BUFF_FLY].isGM ||
                partyBuffHasMovementMana(PARTY_BUFF_FLY, engine->config->debug.AllMagic.value())) {
                partyOldFlightZ = pParty->pos.z;
                partyInputSpeed.z = -pParty->walkSpeed * 4;
                pParty->bFlying = true;
                noFlightBob = true;
                if (flyDown)
                    pParty->uFlags &= ~(PARTY_FLAG_LANDING | PARTY_FLAG_JUMPING);
            }
        }
    }

    if (partyInputSpeed.xy().lengthSqr() < 400 && !partyAtHighSlope) {
        partyInputSpeed.y = 0;
        partyInputSpeed.x = 0;
    }

    Vec3f partyNewPos = pParty->pos;

    //-------------------------------------------
    if (pParty->bFlying) {
        // bob up and down in the air
        if (noFlightBob) {
            partyNewPos.z = partyOldFlightZ;
        } else {
            partyNewPos.z = partyOldFlightZ + 4 * TrigLUT.cos(gameTimer->time().realtimeMilliseconds());
        }

        if (pParty->FlyActive())
            setPartyTravelOverlayHidden(PARTY_BUFF_FLY, false);
        pParty->uFallStartZ = partyNewPos.z;
    } else if (partyNewPos.z < currentGroundLevel) {
        if (engine->gameTitle() == GameTitle::MM8 && (pParty->uFlags & static_cast<PartyFlag>(0x800)))
            mm8::releaseSpriteCarrier(pParty); // Native474BE1, independent of previous vertical speed.
        partyNewPos.z = currentGroundLevel;
        partyInputSpeed.z = 0;
        pParty->uFallStartZ = currentGroundLevel;
        partyOldFlightZ = partyNewPos.z;
        if (pParty->FlyActive())
            setPartyTravelOverlayHidden(PARTY_BUFF_FLY, true);
    } else {
        partyOldFlightZ = partyNewPos.z;
        if (pParty->FlyActive())
            setPartyTravelOverlayHidden(PARTY_BUFF_FLY, true);
    }
    //------------------------------------------

    if (partyNotTouchingFloor && !pParty->bFlying) {  // add gravity
        partyInputSpeed.z += -2.0f * gameTimer->dt().ticks() * GetGravityStrength();
    } else if (!partyNotTouchingFloor) {
        if (floorFaceId == -1) {
            // rolling down the hill
            // how it's done: you get a little bit pushed in the air along
            // terrain normal, getting in the air and falling to the gravity,
            // gradually sliding downwards. nice trick
            partyNewPos.z = currentGroundLevel;
            if (partyAtHighSlope) {
                Vec3f v98 = pOutdoor->pTerrain.normalByPos(partyNewPos);
                const int slideGravity = engine->gameTitle() != GameTitle::MM6 && engine->config->gameplay.FixSteepSlopeClimbing.value() ? 2 : 8;
                partyInputSpeed.z -= slideGravity * gameTimer->dt().ticks() * static_cast<int>(GetGravityStrength());
                float dotp = std::abs(dot(partyInputSpeed, v98));
                partyInputSpeed += dotp * v98;
            }
        }
    }

    if (partyNotTouchingFloor) {
        if (engine->gameTitle() == GameTitle::MM6 && !pParty->bFlying && partyInputSpeed.z > 0)
            pParty->uFallStartZ = partyNewPos.z; // MM6.exe 0x465D27, a fall starts at the top of the jump.
        if (!engine->IsUnderwater() && partyInputSpeed.z <= 0) {
            if (partyInputSpeed.z < -500 && !pParty->bFlying &&
                pParty->pos.z - currentGroundLevel > 1000 &&
                !pParty->FeatherFallActive() &&
                !(pParty->uFlags & (PARTY_FLAG_LANDING | PARTY_FLAG_JUMPING))) {  // falling scream
                for (Character &member : pParty->pCharacters) {
                    if (!member.hasPersonalFeatherFall() &&
                        member.CanAct())
                        member.playReaction(SPEECH_FALLING);
                }
            }
        }
    } else {
      pParty->uFallStartZ = partyNewPos.z;
    }

    // has the party collided with a outdoor model
    bool partyHasHitModel = false;

    float savedZSpeed = partyInputSpeed.z;
    // horizontal
    partyInputSpeed.z = 0;
    ProcessPartyCollisionsODM(&partyNewPos, &partyInputSpeed, &floorFaceId, &partyNotOnModel, &partyHasHitModel, &triggerID);
    // vertical - only when horizonal motion hasnt caused height gain
    if (partyNewPos.z <= pParty->pos.z) {
        partyInputSpeed = Vec3f(0, 0, savedZSpeed);
        ProcessPartyCollisionsODM(&partyNewPos, &partyInputSpeed, &floorFaceId, &partyNotOnModel, &partyHasHitModel, &triggerID);
    }

    if (!partyNotTouchingFloor || partyCloseToGround)
        pParty->setAirborne(false);
    else
        pParty->setAirborne(true);

    Vec3f partyOldPosition = pParty->pos;
    if (engine->gameTitle() == GameTitle::MM8 && (pParty->uFlags & static_cast<PartyFlag>(0x800)) &&
        partyIsOnWater && partyOldPosition.z > currentGroundLevel && partyNewPos.z < currentGroundLevel)
        mm8::releaseSpriteCarrier(pParty); // Native475819, crossing the old water surface.
    Vec2i partyOldGridPos = worldToGrid(pParty->pos);
    Vec2i partyNewGridPos = worldToGrid(partyNewPos);

    // this gets if tile is not water
    bool partyCurrentOnLand = !pOutdoor->pTerrain.isWaterByGrid(partyOldGridPos);
    bool partyNewXOnLand = !pOutdoor->pTerrain.isWaterByGrid({partyNewGridPos.x, partyOldGridPos.y});
    bool partyNewYOnLand = !pOutdoor->pTerrain.isWaterByGrid({partyOldGridPos.x, partyNewGridPos.y});

    // -(update party co-ords)---------------------------------------
    bool notWater = false;
    if (partyNewGridPos == partyOldGridPos && partyCurrentOnLand/*partyNewXOnLand && partyNewYOnLand*/)
        notWater = true;

    if (!partyNotOnModel)
        notWater = true;

    if (notWater) {
        pParty->pos.x = partyNewPos.x;
        pParty->pos.y = partyNewPos.y;

        pParty->velocity.z = partyInputSpeed.z;

        pParty->pos.z = partyNewPos.z;
        pParty->sPartySavedFlightZ = partyOldFlightZ;

        pParty->uFlags &= ~(PARTY_FLAG_BURNING | PARTY_FLAG_WATER_DAMAGE);
    } else {
        // we are on/approaching water tile
        bool waterMoveX;
        bool waterMoveY;
        bool partyDrowningFlag = false;

        if (engine->gameTitle() == GameTitle::MM8) {
            const bool levitates = mm8::partyLevitates();
            const auto burns = [](Pointi gridPos) {
                return static_cast<bool>(pOutdoor->pTerrain.tileDataByGrid(gridPos).flags & TILE_BURN);
            };
            waterMoveX = mm8::outdoorLiquidStepAllowed(pParty->bFlying, partyCloseToGround, waterWalkActive, levitates,
                burns({partyNewGridPos.x, partyOldGridPos.y}), partyCurrentOnLand, partyNewXOnLand, &partyDrowningFlag);
            waterMoveY = mm8::outdoorLiquidStepAllowed(pParty->bFlying, partyCloseToGround, waterWalkActive, levitates,
                burns({partyOldGridPos.x, partyNewGridPos.y}), partyCurrentOnLand, partyNewYOnLand,
                &partyDrowningFlag); // MM8-Rel.exe 0x475AA0, the second axis decides whether the party is in liquid.
        } else {
            if (pParty->bFlying || !partyCloseToGround || waterWalkActive || !partyCurrentOnLand)
                waterMoveX = 1;
            else
                waterMoveX = partyNewXOnLand != 0;

            if (!pParty->bFlying && partyCloseToGround && !waterWalkActive) {
                if (partyCurrentOnLand) {
                    waterMoveY = partyNewYOnLand != 0;
                } else {
                    partyDrowningFlag = true;
                    waterMoveY = true;
                }
            } else {
                waterMoveY = true;
            }
        }

        if (waterMoveX) pParty->pos.x = partyNewPos.x;
        if (waterMoveY) pParty->pos.y = partyNewPos.y;

        if (waterMoveY || waterMoveX) {
            if (waterWalkActive) {
                pParty->uFlags &= ~PARTY_FLAG_STANDING_ON_WATER;
                setPartyTravelOverlayHidden(PARTY_BUFF_WATER_WALK, true);
                if (!partyNewXOnLand || !partyNewYOnLand) {
                    if (!pParty->bFlying) {
                        pParty->uFlags |= PARTY_FLAG_STANDING_ON_WATER;
                        setPartyTravelOverlayHidden(PARTY_BUFF_WATER_WALK, false);
                    }
                }
            }
        }

        pParty->pos.z = partyNewPos.z;
        pParty->velocity.z = partyInputSpeed.z;
        pParty->sPartySavedFlightZ = partyOldFlightZ;

        pParty->uFlags &= ~(PARTY_FLAG_BURNING | PARTY_FLAG_WATER_DAMAGE);

        if (partyDrowningFlag) {
            int pTerrainHeight = pOutdoor->pTerrain.heightByPos(pParty->pos);
            if (pParty->pos.z <= pTerrainHeight + 1) {
                const TileData &tile = pOutdoor->pTerrain.tileDataByGrid(worldToGrid(pParty->pos));
                if (engine->gameTitle() == GameTitle::MM8 && (tile.flags & TILE_BURN))
                    pParty->uFlags |= PARTY_FLAG_BURNING; // MM8-Rel.exe 0x475BBB.
                else if (engine->gameTitle() != GameTitle::MM8 || (tile.flags & TILE_WATER))
                    pParty->uFlags |= PARTY_FLAG_WATER_DAMAGE; // MM8-Rel.exe 0x475BC9 drowns only on water.
            }
        }
    }

    // height restriction
    if (pParty->pos.z > 8160) {
        if (engine->gameTitle() == GameTitle::MM8 && (pParty->uFlags & static_cast<PartyFlag>(0x800)))
            mm8::releaseSpriteCarrier(pParty);
        pParty->uFallStartZ = 8160;
        pParty->pos.z = 8160;
    }

    // new ground level
    Vec3f groundProbePos = partyNewPos;
    if (engine->gameTitle() == GameTitle::MM6) {
        // MM6.exe 0x4668E2 lands the party on the floor under it at the start of the frame. Past the map edge that is
        // the floor of the edge line the party gets held at, not the ground beyond it.
        groundProbePos.x = std::clamp(groundProbePos.x, -maxPartyAxisDistance, maxPartyAxisDistance);
        groundProbePos.y = std::clamp(groundProbePos.y, -maxPartyAxisDistance, maxPartyAxisDistance);
    }
    float newFloorLevel = ODM_GetPartyFloorLevel(groundProbePos, &partyIsOnWater, &floorFaceId);
    float newGroundLevel = newFloorLevel + 1;
    if (engine->gameTitle() != GameTitle::MM6)
        partyNewPos.z = std::max(partyNewPos.z, newGroundLevel);

    // Falling damage
    if (!triggerID ||
        (runEvent(EvtContext(EVT_SOURCE_MAP, triggerID)), pParty->pos.x == partyNewPos.x) &&
        pParty->pos.y == partyNewPos.y && pParty->pos.z == partyNewPos.z) {
        if (engine->gameTitle() == GameTitle::MM8 && (pParty->uFlags & static_cast<PartyFlag>(0x800)) && pParty->pos.z < newGroundLevel)
            mm8::releaseSpriteCarrier(pParty); // Native475C1A, including non-falling lower-floor clamps.
        if (engine->gameTitle() == GameTitle::MM6) {
            if (pParty->pos.z < currentGroundLevel - 1) {
                if (partyIsOnWater && savedZSpeed < -400.0f)
                    pAudioPlayer->playSound(SOUND_splash, SOUND_MODE_EXCLUSIVE, Pid::character(0));
                mm6::landPartyOnFrameStartFloor(currentGroundLevel, partyNewPos.z, partyHasFeatherFall);
            }
        } else if (((pParty->pos.z <= newGroundLevel || partyHasHitModel) && savedZSpeed < 0)) {
            if (engine->gameTitle() == GameTitle::MM8 && (pParty->uFlags & static_cast<PartyFlag>(0x800)))
                mm8::releaseSpriteCarrier(pParty);
            pParty->velocity.z = 0;

            if (partyIsOnWater && savedZSpeed < -400.0f) { // Require that we have a bit of impact into water surface to cause a splash
                // -400 chosen so that it is just under z impact speed from standing jump
                // SpriteObject::createSplashObject(partyNewPos);
                // Party can never see its own splashes so just play the sound - only one splash at a time for party
                pAudioPlayer->playSound(SOUND_splash, SOUND_MODE_EXCLUSIVE, Pid::character(0));
            }

            if (!partyHasHitModel)
                pParty->pos.z = newGroundLevel;
            if (pParty->uFallStartZ - partyNewPos.z > 512 && !partyHasFeatherFall &&
                (partyNewPos.z <= newGroundLevel || partyHasHitModel) &&
                !engine->IsUnderwater()) {
                if (pParty->uFlags & (PARTY_FLAG_LANDING | PARTY_FLAG_JUMPING)) {
                    pParty->uFlags &= ~(PARTY_FLAG_LANDING | PARTY_FLAG_JUMPING);
                } else {
                    // GOG475959/475CCB omit personal protection after outdoor collision; GF repairs this path.
                    pParty->giveFallDamage(pParty->uFallStartZ - pParty->pos.z,
                        engine->gameTitle() != GameTitle::MM8 || engine->config->gameplay.FixMM8FeatherFall.value());
                }
            }
            pParty->uFallStartZ = partyNewPos.z;
        }
        if (ceilingFaceID && pParty->pos.z < ceilingHeight && (pParty->height + pParty->pos.z) >= ceilingHeight) {
            if (engine->gameTitle() == GameTitle::MM8 && (pParty->uFlags & static_cast<PartyFlag>(0x800)))
                mm8::releaseSpriteCarrier(pParty);
            pParty->pos.z = ceilingHeight - pParty->height - 1;
            pParty->sPartySavedFlightZ = pParty->pos.z;
        }
    } else if (engine->gameTitle() == GameTitle::MM8 && (pParty->uFlags & static_cast<PartyFlag>(0x800))) {
        mm8::releaseSpriteCarrier(pParty); // Native475C01: scripted displacement supersedes the carrier.
    }

    // walking / running sounds ------------------------
    if (engine->config->settings.WalkSound.value()) {
        bool canStartNewSound = !pAudioPlayer->isWalkingSoundPlays();

        // Start sound processing only when actual movement is performed to avoid stopping sounds on high FPS
        if (gameTimer->dt()) {
            // TODO(Nik-RE-dev): use calculated velocity of party and walk/run flags instead of delta
            int walkDelta = (partyOldPosition - pParty->pos).length();

            if (walkDelta < 2) {
                // mute the walking sound when stopping
                pAudioPlayer->stopWalkingSounds();
            } else {
                // Delta limits for running/walking has been changed. Previously:
                // - for run limit was >= 16
                // - for walk limit was >= 8
                // - stop sound if delta < 8
                if (!partyNotTouchingFloor || partyCloseToGround) {
                    bool isModelWalk = !partyNotOnModel && pParty->floor_face_id != -1 &&
                                       pOutdoor->faces[pParty->floor_face_id].Visible();
                    SoundId sound = SOUND_Invalid;
                    if (partyIsRunning) {
                        if (walkDelta >= 4) {
                            if (isModelWalk) {
                                sound = SOUND_RunWood;
                            } else {
                                if (engine->gameTitle() == GameTitle::MM6) {
                                    const Pointi grid = worldToGrid(partyOldPosition);
                                    if (pOutdoor->pTerrain.containsGrid(grid))
                                        sound = walkSoundForTile(GameTitle::MM6, pOutdoor->pTerrain.tileDataByGrid(grid), true);
                                } else if (engine->gameTitle() == GameTitle::MM8) {
                                    sound = mm8TerrainWalkSound(partyOldPosition, true);
                                } else {
                                    sound = walkSoundForTileset(pOutdoor->pTerrain.tilesetByPos(partyOldPosition), true);
                                }
                            }
                        }
                    } else if (partyIsWalking) {
                        if (walkDelta >= 2) {
                            if (isModelWalk) {
                                sound = engine->config->gameplay.FixOutdoorModelWalkSound.value() ? SOUND_WalkWood : SOUND_RunWood;
                            } else {
                                if (engine->gameTitle() == GameTitle::MM6) {
                                    const Pointi grid = worldToGrid(partyOldPosition);
                                    if (pOutdoor->pTerrain.containsGrid(grid))
                                        sound = walkSoundForTile(GameTitle::MM6, pOutdoor->pTerrain.tileDataByGrid(grid), false);
                                } else if (engine->gameTitle() == GameTitle::MM8) {
                                    sound = mm8TerrainWalkSound(partyOldPosition, false);
                                } else {
                                    sound = walkSoundForTileset(pOutdoor->pTerrain.tilesetByPos(partyOldPosition), false);
                                }
                            }
                        }
                    }

                    if (sound != pParty->currentWalkingSound) {
                        pAudioPlayer->stopWalkingSounds();
                        canStartNewSound = true;
                    }
                    if (sound != SOUND_Invalid && canStartNewSound) {
                        pParty->currentWalkingSound = sound;
                        pAudioPlayer->playWalkSound(sound);
                    }
                } else {
                    pAudioPlayer->stopWalkingSounds();
                }
            }
        }
    }
    mm8::followSpriteCarrier();
}

int GetCeilingHeight(int Party_X, signed int Party_Y, int Party_ZHeight, int *pFaceID) {
    std::array<int, 20> face_indices{};
    std::array<int, 20> ceiling_height_level{};
    face_indices[0] = -1;
    ceiling_height_level[0] = 10000;  // no ceiling

    int ceiling_count = 1;

    for (BSPModel &model : pOutdoor->pBModels) {
        if (!model.boundingBox.containsXY(Party_X, Party_Y))
            continue;

        for (int faceId : model.faces) {
            BLVFace &face = pOutdoor->faces[faceId];
            if (face.Ethereal())
                continue;

            if (face.polygonType != POLYGON_Ceiling && face.polygonType != POLYGON_InBetweenCeilingAndWall)
                continue;

            if (!face.boundingBox.containsXY(Party_X, Party_Y))
                continue;

            int slack = engine->config->debug.FloorChecksEps.value();
            if (!face.Contains(Vec3f(Party_X, Party_Y, 0), model.index, slack, FACE_XY_PLANE))
                continue;

            if (ceiling_count >= 20)
                break;

            int height_level;
            if (face.polygonType == POLYGON_Ceiling)
                height_level = pOutdoor->vertices[face.vertexIds[0]].z;
            else
                height_level = face.zCalc.calculate(Party_X, Party_Y);

            ceiling_height_level[ceiling_count] = height_level;
            face_indices[ceiling_count] = face.faceId;

            ++ceiling_count;
        }
    }

    if (!ceiling_count) {
        *pFaceID = 0;
        return ceiling_height_level[0];
    }

    int result_idx = 0;
    for (int i = 0; i < ceiling_count; ++i) {
        if (ceiling_height_level[i] == ceiling_height_level[0])
            result_idx = i;
        else if (ceiling_height_level[i] < ceiling_height_level[0] && ceiling_height_level[0] > Party_ZHeight + 15)
            result_idx = i;
        else if (ceiling_height_level[i] > ceiling_height_level[0] && ceiling_height_level[i] <= Party_ZHeight + 15)
            result_idx = i;
    }

    if (result_idx != 0) {
        *pFaceID = face_indices[result_idx];
        return ceiling_height_level[result_idx];
    } else {
        *pFaceID = 0;
        return ceiling_height_level[result_idx];
    }
}

//----- (00464851) --------------------------------------------------------
void OutdoorLocation::SetUnderwaterFog() {
    weather.fogWeakDistance = 50;
    weather.fogStrongDistance = engine->gameTitle() == GameTitle::MM8 ? 5000 : 2000; // MM8-Rel.exe 0x464107.
    // day_fogrange_3 = 25000;
}

//----- (004706C6) --------------------------------------------------------
void UpdateActors_ODM() {
    if (engine->config->debug.NoActors.value())
        return;  // uNumActors = 0;

    for (Actor &actor : pActors) {
        if (actor.aiState == Removed || actor.aiState == Disabled ||
            actor.aiState == Summoned || !actor.moveSpeed)
                continue;

        bool Water_Walk = supertypeForMonsterId(actor.monsterInfo.id) == MONSTER_SUPERTYPE_WATER_ELEMENTAL;

        actor.sectorId = 0;

        bool uIsFlying = actor.monsterInfo.flying;
        if (!actor.CanAct())
            uIsFlying = 0;

        bool Slope_High = pOutdoor->pTerrain.isSlopeTooHighByPos(actor.pos);
        int Floor_Face_Id = -1;
        bool uIsOnWater = false;
        float Floor_Level = ODM_GetFloorLevel(actor.pos, &uIsOnWater, &Floor_Face_Id);
        bool Actor_On_Terrain = Floor_Face_Id == -1;

        bool uIsAboveFloor = (actor.pos.z > (Floor_Level + 1));

        // make bloodsplat when the ground is hit
        if (!actor.donebloodsplat) {
            if (actor.aiState == Dead || actor.aiState == Dying) {
                if (actor.pos.z < Floor_Level + 30) { // 30 to provide small error / rounding factor
                    if (pMonsterStats->infos[actor.monsterInfo.id].bloodSplatOnDeath) {
                        if (engine->config->graphics.BloodSplats.value()) {
                            float splatRadius = actor.radius * engine->config->graphics.BloodSplatsMultiplier.value();
                            EngineIocContainer::ResolveDecalBuilder()->AddBloodsplat(Vec3f(actor.pos.x, actor.pos.y, Floor_Level + 30), colorTable.Red, splatRadius);
                        }
                        actor.donebloodsplat = true;
                    }
                }
            }
        }

        if (actor.aiState == Dead && uIsOnWater && !uIsAboveFloor && !actor.keepsCorpse()) {
            actor.aiState = Removed;
            continue;
        }

        // MOVEMENT
        if (actor.currentActionAnimation == ANIM_Walking) {
            int Actor_Speed = actor.moveSpeed;
            if (actor.buffs[ACTOR_BUFF_SLOWED].Active())
                Actor_Speed = Actor_Speed * 0.5;
            if (actor.aiState == Fleeing || actor.aiState == Pursuing)
                Actor_Speed *= 2;
            if (pParty->bTurnBasedModeOn && pTurnEngine->turn_stage == TE_WAIT) {
                Actor_Speed *= debug_turn_based_monster_movespeed_mul;
            }
            if (Actor_Speed > 1000)
                Actor_Speed = 1000;

            actor.velocity.x = TrigLUT.cos(actor.yawAngle) * Actor_Speed;
            actor.velocity.y = TrigLUT.sin(actor.yawAngle) * Actor_Speed;
            if (uIsFlying) {
                actor.velocity.z = TrigLUT.sin(actor.pitchAngle) * Actor_Speed;
            }
        } else {
            actor.velocity.x *= 0.83923339843f;
            actor.velocity.y *= 0.83923339843f;
            if (uIsFlying)
                actor.velocity.z *= 0.83923339843f;
        }

        // BELOW FLOOR - POP UPWARDS
        if (actor.pos.z < Floor_Level) {
            actor.pos.z = Floor_Level;
            actor.velocity.z = uIsFlying != 0 ? 0x14 : 0;
        }
        // GRAVITY
        if (!uIsAboveFloor || uIsFlying) {
            if (Slope_High && !uIsAboveFloor && Actor_On_Terrain) {
                actor.pos.z = Floor_Level;
                Vec3f Terrain_Norm = pOutdoor->pTerrain.normalByPos(actor.pos);
                int Gravity = GetGravityStrength();

                actor.velocity.z += -16 * gameTimer->dt().ticks() * Gravity; //TODO(pskelton): common gravity code extract
                float v73 = std::abs(dot(Terrain_Norm, actor.velocity)) * 2.0f;

                actor.velocity.x += v73 * Terrain_Norm.x;
                actor.velocity.y += v73 * Terrain_Norm.y;
                actor.yawAngle -= 32;
                // actor.vVelocity.z += fixpoint_mul(v73, Terrain_Norm.z);
            }
        } else {
            actor.velocity.z -= gameTimer->dt().ticks() * GetGravityStrength();
        }

        // ARMAGEDDON PANIC
        if (pParty->armageddon_timer && (engine->gameTitle() == GameTitle::MM6 ? mm6::armageddonAffectsActor(actor) :
            actor.CanBeDamaged() && pParty->armageddonForceCount > 0)) {
            actor.velocity.x += grng->random(100) - 50;
            actor.velocity.y += grng->random(100) - 50;
            actor.velocity.z += grng->random(100) - 20;
            actor.aiState = InPain;
            actor.yawAngle += grng->random(32) - 16;
            actor.UpdateAnimation();
        }

        // TODO(pskelton): this cancels out the above - is this intended
        // MOVING TOO SLOW
        if (actor.velocity.xy().lengthSqr() < 400 && Slope_High == 0) {
            actor.velocity.y = 0;
            actor.velocity.x = 0;
        }

        // COLLISIONS
        const Vec3f positionBeforeMove = actor.pos;
        ProcessActorCollisionsODM(actor, uIsFlying);

        // WATER TILE CHECKING
        if (engine->gameTitle() == GameTitle::MM6) {
            const bool keepsToWater = mm6::keepsToWater(actor.monsterInfo.id);
            if (!uIsFlying && Actor_On_Terrain && pOutdoor->pTerrain.isWaterByPos(positionBeforeMove) == keepsToWater &&
                pOutdoor->pTerrain.isWaterByPos(actor.pos) != keepsToWater) {
                actor.pos.x = positionBeforeMove.x; // MM6 undoes a step off a monster's own ground, it never steers back.
                actor.pos.y = positionBeforeMove.y;
                if (actor.CanAct()) {
                    actor.yawAngle -= 32;
                    actor.currentActionTime = 0_ticks;
                    actor.currentActionLength = 128_ticks;
                    actor.aiState = Fleeing;
                }
            }
        } else if (!Water_Walk) {
            // tile on (1) tile heading (2)
            bool tile1IsLand, tile2IsLand;
            tile1IsLand = !pOutdoor->pTerrain.isWaterByPos(actor.pos);
            tile2IsLand = !pOutdoor->pTerrain.isWaterByPos(actor.pos + actor.velocity);
            if (!uIsFlying && tile1IsLand && !tile2IsLand) {
                // approaching water - turn away
                if (actor.CanAct()) {
                    actor.yawAngle -= 32;
                    actor.currentActionTime = 0_ticks;
                    actor.currentActionLength = 128_ticks;
                    actor.aiState = Fleeing;
                }
            }
            if (!uIsFlying && !tile1IsLand && !uIsAboveFloor && Actor_On_Terrain) {
                // on water and shouldnt be
                bool tileTestLand = false;  // reset land found
                Vec2i gridPos = worldToGrid(actor.pos);
                for (int i = gridPos.x - 1; i <= gridPos.x + 1; i++) {
                    // scan surrounding cells for land
                    for (int j = gridPos.y - 1; j <= gridPos.y + 1; j++) {
                        tileTestLand = !pOutdoor->pTerrain.isWaterByGrid({i, j});
                        if (tileTestLand) {  // found land
                            Vec2i target = gridToWorld({i, j});
                            if (actor.CanAct()) {  // head to land
                                actor.yawAngle = TrigLUT.atan2(target.x - actor.pos.x,
                                                                             target.y - actor.pos.y);
                                actor.currentActionTime = 0_ticks;
                                actor.currentActionLength = 128_ticks;
                                actor.aiState = Fleeing;
                                break;
                            }
                        }
                    }
                    if (tileTestLand) {  // break out nested loop
                        break;
                    }
                }
                if (!tileTestLand) {
                    // no land found so drowning damage
                    // actor.sCurrentHP -= 1;
                    // logger->Warning("DROWNING");
                }
            }
        }
    }
}

/**
 * @offset 0x47A384
 */
static void loadAndPrepareODMInternal(MapId mapid, bool bLoading) {
    assert(mapid >= MAP_FIRST && mapid <= MAP_LAST);
    assert(isMapOutdoor(engine->gameTitle(), mapid));

    MapData *mapData;
    bool outdoor_was_respawned;
    bool outdoor_was_refilled = false;
    unsigned int respawn_interval = 0;
    std::string mapFilename;

    // thisa->AllocSoftwareDrawBuffers();
    pWeather->bRenderSnow = false;
    // thisa = (ODMRenderParams *)1;
    GetAlertStatus(); // Result unused.
    pParty->_delayedReactionTimer = 0_ticks;
    mapFilename = pMapTable->pInfos[mapid].fileName;
    mapData = &pMapTable->pInfos[mapid];
    respawn_interval = mapData->respawnIntervalDays;

    pOutdoor->weather.flags &= ~MAP_WEATHER_FOGGY;
    pOutdoor->Initialize(mapFilename, pParty->GetPlayingTime().toDays() + 1, respawn_interval, &outdoor_was_respawned,
                         &outdoor_was_refilled);

    if (!(engineFlags & ENGINE_LOADING_SAVEGAME)) {
        Actor::InitializeActors();
        SpriteObject::InitializeSpriteObjects();
    }
    engineFlags &= ~ENGINE_LOADING_SAVEGAME;

    if (outdoor_was_respawned) {
        for (unsigned i = 0; i < pOutdoor->pSpawnPoints.size(); ++i) {
            SpawnPoint *spawn = &pOutdoor->pSpawnPoints[i];

            if (spawn->type == OBJECT_Actor)
                SpawnEncounter(mapData, spawn, 0, 0, 0);
            else if (!outdoor_was_refilled || !refillKeepsSpawnedArtifact(*mapData, *spawn))
                SpawnRandomTreasure(mapData, spawn);
        }
        RespawnGlobalDecorations();
    }
    if (bLoading && engine->gameTitle() == GameTitle::MM6) {
        if (engine->_mm6FirstMapLoadAttempt)
            engine->_mm6FirstMapLoadAttempt->restoreEventAtNativeMap(
                mapFilename, pOutdoor->ddm.respawnCount,
                pOutdoor->ddm.lastRespawnDay, outdoor_was_respawned,
                &engine->_persistentVariables, pLevelDecorations,
                GameTitle::MM6);
        else
            (void) mm6::testing::runArmedEventRuntimeRestoreForTest(
                GameTitle::MM6, mapFilename, pOutdoor->ddm.respawnCount,
                pOutdoor->ddm.lastRespawnDay, outdoor_was_respawned,
                &engine->_persistentVariables, pLevelDecorations);
    }
    pOutdoor->PrepareDecorations();
    arrangeSpriteObjects();
    pGameLoadingUI_ProgressBar->Progress();
    pOutdoor->InitalizeActors(mapid);
    pWeather->Initialize();
    pCamera3D->_viewYaw = pParty->_viewYaw;
    pCamera3D->_viewPitch = pParty->_viewPitch;
    // pODMRenderParams->RotationToInts();
    pOutdoor->UpdateSunlightVectors();

    MM7Initialization();
}

void loadAndPrepareODM(MapId mapid, bool bLoading) {
    pGameLoadingUI_ProgressBar->Reset(8);
    uCurrentlyLoadedLevelType = LEVEL_OUTDOOR;

    loadAndPrepareODMInternal(mapid, bLoading);
    if (!bLoading) {
        if (std::optional<PartyPlacement> placement = engine->_pendingTransition->resolvePlacement()) {
            if (engine->gameTitle() == GameTitle::MM6)
                mm6::settleBorderArrival(&*placement);
            placeParty(*placement);
        }
    }

    viewparams->_443365();
    PlayLevelMusic();

    //  level decoration sound
    for (int decorIdx : decorationsWithSound) {
        const DecorationData *decoration = pDecorationTable->decoration(pLevelDecorations[decorIdx].uDecorationDescID);
        pAudioPlayer->playSound(decoration->uSoundID, SOUND_MODE_PID, Pid(OBJECT_Decoration, decorIdx));
    }
}

static void prepareRestoredMM8OutdoorDecorations() {
    decorationsWithSound.clear();
    int eventVariable = 0;
    for (size_t i = 0; i < pLevelDecorations.size(); i++) {
        auto &decor = pLevelDecorations[i];
        const auto *definition = pDecorationTable->decoration(decor.uDecorationDescID);
        if (definition->uSoundID != SOUND_Invalid)
            decorationsWithSound.push_back(i);
        // Native 0x48041D applies zero-state invisibility after loading the saved decoration flags.
        if (!decor.uEventID && decor.IsInteractive() && eventVariable < 124) {
            decor.eventVarId = eventVariable;
            if (!engine->_persistentVariables.decorVars[eventVariable])
                decor.uFlags |= LEVEL_DECORATION_INVISIBLE;
            eventVariable++;
        }
    }
}

void loadAndPrepareRestoredMM8ODM(MapId mapid, const OutdoorLocation_MM8 &base, const OutdoorDelta_MM8 &delta,
                                 const TileTable &selectedTiles, const MM8InventoryContext &inventory,
                                 std::span<const Sizei> chestSizes) {
    if (!engine || engine->gameTitle() != GameTitle::MM8 || !isMapOutdoor(GameTitle::MM8, mapid) ||
        engine->_currentLoadedMapId != mapid)
        throw Exception("Restored MM8 outdoor construction needs the selected MM8 map identity");
    validateMM8OutdoorGeometry(base, delta, selectedTiles);
    validateMM8MapDelta(base, delta, inventory, chestSizes);
    // Resolve names/copy the bank before touching live map owners. The caller stages table IO separately.
    TileTable tiles = selectedTiles;
    const std::string &filename = pMapTable->pInfos[mapid].fileName;
    if (!filename.ends_with(".odm") || filename.size() <= 4)
        throw Exception("Restored MM8 outdoor map has no canonical minimap identity");

    pGameLoadingUI_ProgressBar->Reset(8);
    pOutdoor->decal_builder->Reset(0);
    engine->particle_engine->ResetParticles();
    pOutdoor->Release();
    *pTileTable = std::move(tiles);
    uCurrentlyLoadedLevelType = LEVEL_OUTDOOR;
    pOutdoor->mm8TileTable = static_cast<unsigned char>(base.description.back());
    reconstruct(base, pOutdoor, GameTitle::MM8);
    reconstruct(delta, pOutdoor, inventory, chestSizes);
    viewparams->location_minimap = assets->getIcon(std::string_view(filename).substr(0, filename.size() - 4));
    pOutdoor->sky_texture = assets->getBitmap(pOutdoor->weather.skyTextureName);
    if (engine->config->graphics.SeasonsChange.value())
        pOutdoor->pTerrain.changeSeason(pParty->uCurrentMonth, GameTitle::MM8);
    prepareRestoredMM8OutdoorDecorations();
    // Rebuild purely visual snow positions deterministically; neither gameplay nor visual RNG is advanced here.
    const int width = std::max(1, pViewport.w);
    const int height = std::max(1, pViewport.h);
    for (size_t i = 0; i < pWeather->Screen_Coord.size(); i++)
        pWeather->Screen_Coord[i] = {pViewport.x + (static_cast<int>(i) * 37) % width,
                                   pViewport.y + (static_cast<int>(i) * 53) % height};
    pWeather->bRenderSnow = false;
    pCamera3D->_viewYaw = pParty->_viewYaw;
    pCamera3D->_viewPitch = pParty->_viewPitch;
    pOutdoor->UpdateSunlightVectors();
    pOutdoor->UpdateFog();
    MM7Initialization(); // Only derived outdoor render parameters; not Engine::_461103_load_level_sub.
    viewparams->_443365();
    PlayLevelMusic();
    for (int decorIdx : decorationsWithSound) {
        const DecorationData *decoration = pDecorationTable->decoration(pLevelDecorations[decorIdx].uDecorationDescID);
        pAudioPlayer->playSound(decoration->uSoundID, SOUND_MODE_PID, Pid(OBJECT_Decoration, decorIdx));
    }
}

// returns 0xXXYYZZ fog color
Color GetLevelFogColor() {
    assert(uCurrentlyLoadedLevelType == LEVEL_OUTDOOR);

    if (engine->IsUnderwater()) {
        return colorTable.Eucalyptus;
    }

    if (pOutdoor->weather.flags & MAP_WEATHER_FOGGY) {
        if (pWeather->bNight) {  // night-time fog
            if (false) {
                MM_ERROR("decompilation can be inaccurate, please send savegame to Nomad");
                assert(false);
            }
            if (pWeather->bNight) {
                return colorTable.DarkGray;
            } else {
                return Color();
            }
        } else {
            int64_t v1 = (int64_t)((1.0 - pOutdoor->fFogDensity) * 200.0 +
                                   pOutdoor->fFogDensity * 31.0);
            int out = v1 & 0xFF;
            return Color(out, out, out);
        }
    }

    return Color();
}

//----- (00436A6D) --------------------------------------------------------
double OutdoorLocation::GetPolygonMinZ(RenderVertexSoft *pVertices, unsigned int unumverts) {
    double result = FLT_MAX;
    for (unsigned i = 0; i < unumverts; i++) {
        if (pVertices[i].vWorldPosition.z < result) {
            result = pVertices[i].vWorldPosition.z;
        }
    }
    return result;
}

//----- (00436A40) --------------------------------------------------------
double OutdoorLocation::GetPolygonMaxZ(RenderVertexSoft *pVertex, unsigned int unumverts) {
    double result = FLT_MIN;
    for (unsigned i = 0; i < unumverts; i++) {
        if (pVertex[i].vWorldPosition.z > result)
            result = pVertex[i].vWorldPosition.z;
    }
    return result;
}

