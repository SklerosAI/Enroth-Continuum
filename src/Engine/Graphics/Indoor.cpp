#include "Engine/Graphics/Indoor.h"

#include <cmath>
#include <algorithm>
#include <array>
#include <cstring>
#include <limits>
#include <optional>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "Engine/Engine.h"
#include "Engine/MM8/MM8ChestRules.h"
#include "Engine/MM8/MM8DataFixes.h"
#include "Engine/MM8/MM8Sounds.h"
#include "Engine/MM8/MM8SpecialJump.h"
#include "Engine/EngineGlobals.h"
#include "Engine/MM6/MM6ChestRecordTransaction.h"
#include "Engine/MM6/MM6ChestTitleState.h"
#include "Engine/MM6/MM6EventRuntimeRestoreForTest.h"
#include "Engine/MM6/MM6EncounterMonster.h"
#include "Engine/MM6/MM6MapTransition.h"
#include "Engine/MM6/MM6MapVisit.h"
#include "Engine/MM6/MM6RandomTreasure.h"
#include "Engine/AssetsManager.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/BspRenderer.h"
#include "Engine/Graphics/Collisions.h"
#include "Engine/Graphics/DecalBuilder.h"
#include "Engine/Tables/DecorationTable.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Graphics/Lighting.h"
#include "Engine/Graphics/LightsStack.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/ParticleEngine.h"
#include "Engine/Tables/TextureFrameTable.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Renderer/WorldTextureSettings.h"
#include "Engine/Random/Random.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Objects/RefillArtifacts.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Party.h"
#include "Engine/PartyPlacement.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/EntitySnapshots.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Snapshots/MM8IndoorGeometry.h"
#include "Engine/Snapshots/MM6IndoorSnapshot.h"
#include "Engine/Snapshots/MM6OutdoorDeltaSnapshot.h"
#include "Engine/MM6/MM6Archive.h"
#include "Engine/SpellFxRenderer.h"
#include "Engine/Spells/MM8RacialSpells.h"
#include "Engine/Timer.h"
#include "Engine/TurnEngine/TurnEngine.h"
#include "Engine/MapEnumFunctions.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Resources/LOD.h"
#include "Engine/SaveLoad.h"

#include "GUI/GUIProgressBar.h"

#include "Media/Audio/AudioPlayer.h"

#include "Library/Logger/Logger.h"
#include "Library/LodFormats/LodFormats.h"

#include "Utility/SmallVector.h"
#include "Utility/String/Ascii.h"
#include "Utility/Math/TrigLut.h"
#include "Utility/Exception.h"


IndoorLocation *pIndoor = nullptr;
BLVRenderParams *pBLVRenderParams = new BLVRenderParams;

// TODO(captainurist): move to SoundEnums.h?
static constexpr IndexedArray<SoundId, MAP_FIRST, MAP_LAST> pDoorSoundIDsByLocationID = {
    {MAP_EMERALD_ISLAND,            SOUND_wood_door0101},
    {MAP_HARMONDALE,                SOUND_wood_door0101},
    {MAP_ERATHIA,                   SOUND_wood_door0101},
    {MAP_TULAREAN_FOREST,           SOUND_wood_door0101},
    {MAP_DEYJA,                     SOUND_wood_door0101},
    {MAP_BRACADA_DESERT,            SOUND_wood_door0101},
    {MAP_CELESTE,                   SOUND_wood_door0101},
    {MAP_PIT,                       SOUND_wood_door0101},
    {MAP_EVENMORN_ISLAND,           SOUND_wood_door0101},
    {MAP_MOUNT_NIGHON,              SOUND_wood_door0101},
    {MAP_BARROW_DOWNS,              SOUND_wood_door0101},
    {MAP_LAND_OF_THE_GIANTS,        SOUND_wood_door0101},
    {MAP_TATALIA,                   SOUND_wood_door0101},
    {MAP_AVLEE,                     SOUND_wood_door0101},
    {MAP_SHOALS,                    SOUND_wood_door0101},
    {MAP_DRAGON_CAVES,              SOUND_stone_door0301},
    {MAP_LORD_MARKHAMS_MANOR,       SOUND_wood_door0201},
    {MAP_BANDIT_CAVES,              SOUND_wood_door0401},
    {MAP_HAUNTED_MANSION,           SOUND_wood_door0501},
    {MAP_TEMPLE_OF_THE_MOON,        SOUND_wood_door0301},
    {MAP_CASTLE_HARMONDALE,         SOUND_wood_door0501},
    {MAP_WHITE_CLIFF_CAVE,          SOUND_wood_door0201},
    {MAP_ERATHIAN_SEWERS,           SOUND_stone_door0101},
    {MAP_FORT_RIVERSTRIDE,          SOUND_wood_door0201},
    {MAP_TULAREAN_CAVES,            SOUND_wood_door0101},
    {MAP_CLANKERS_LABORATORY,       SOUND_wood_door0501},
    {MAP_HALL_OF_THE_PIT,           SOUND_wood_door0501},
    {MAP_WATCHTOWER_6,              SOUND_wood_door0401},
    {MAP_SCHOOL_OF_SORCERY,         SOUND_wood_door0501},
    {MAP_RED_DWARF_MINES,           SOUND_wood_door0501},
    {MAP_WALLS_OF_MIST,             SOUND_wood_door0301},
    {MAP_TEMPLE_OF_THE_LIGHT,       SOUND_wood_door0101},
    {MAP_BREEDING_ZONE,             SOUND_stone_door0301},
    {MAP_TEMPLE_OF_THE_DARK,        SOUND_stone_door0401},
    {MAP_GRAND_TEMPLE_OF_THE_MOON,  SOUND_wood_door0101},
    {MAP_GRAND_TEMPLE_OF_THE_SUN,   SOUND_stone_door0101},
    {MAP_THUNDERFIST_MOUNTAIN,      SOUND_stone_door0401},
    {MAP_MAZE,                      SOUND_stone_door0301},
    {MAP_STONE_CITY,                SOUND_wood_door0401},
    {MAP_COLONY_ZOD,                SOUND_wood_door0201},
    {MAP_MERCENARY_GUILD,           SOUND_stone_door0501},
    {MAP_TIDEWATER_CAVERNS,         SOUND_wood_door0301},
    {MAP_WINE_CELLAR,               SOUND_wood_door0101},
    {MAP_TITANS_STRONGHOLD,         SOUND_wood_door0101},
    {MAP_TEMPLE_OF_BAA,             SOUND_wood_door0101},
    {MAP_HALL_UNDER_THE_HILL,       SOUND_wood_door0101},
    {MAP_LINCOLN,                   SOUND_wood_door0101},
    {MAP_CASTLE_GRYPHONHEART,       SOUND_wood_door0101},
    {MAP_CASTLE_NAVAN,              SOUND_wood_door0101},
    {MAP_CASTLE_LAMBENT,            SOUND_wood_door0101},
    {MAP_CASTLE_GLOAMING,           SOUND_wood_door0101},
    {MAP_DRAGONS_LAIR,              SOUND_wood_door0101},
    {MAP_BARROW_VII,                SOUND_wood_door0101},
    {MAP_BARROW_IV,                 SOUND_wood_door0101},
    {MAP_BARROW_II,                 SOUND_wood_door0101},
    {MAP_BARROW_XIV,                SOUND_wood_door0101},
    {MAP_BARROW_III,                SOUND_wood_door0101},
    {MAP_BARROW_IX,                 SOUND_wood_door0101},
    {MAP_BARROW_VI,                 SOUND_wood_door0101},
    {MAP_BARROW_I,                  SOUND_wood_door0101},
    {MAP_BARROW_VIII,               SOUND_wood_door0101},
    {MAP_BARROW_XIII,               SOUND_wood_door0101},
    {MAP_BARROW_X,                  SOUND_stone_door0301},
    {MAP_BARROW_XII,                SOUND_wood_door0301},
    {MAP_BARROW_V,                  SOUND_stone_door0101},
    {MAP_BARROW_XI,                 SOUND_wood_door0101},
    {MAP_BARROW_XV,                 SOUND_wood_door0101},
    {MAP_ZOKARRS_TOMB,              SOUND_stone_door0301},
    {MAP_NIGHON_TUNNELS,            SOUND_wood_door0301},
    {MAP_TUNNELS_TO_EEOFOL,         SOUND_stone_door0101},
    {MAP_WILLIAM_SETAGS_TOWER,      SOUND_wood_door0101},
    {MAP_WROMTHRAXS_CAVE,           SOUND_wood_door0101},
    {MAP_HIDDEN_TOMB,               SOUND_stone_door0301},
    {MAP_STRANGE_TEMPLE,            SOUND_wood_door0301},
    {MAP_SMALL_HOUSE,               SOUND_stone_door0101},
    {MAP_ARENA,                     SOUND_wood_door0101}
};

/**
 * @return                              Sound of a moving door in the loaded map, or `SOUND_Invalid` where its doors
 *                                      are silent.
 */
static SoundId movingDoorSound() {
    if (engine->gameTitle() == GameTitle::MM8)
        return mm8::nativeDoorSound(mm8::executable(), engine->_currentLoadedMapId);
    if (engine->_currentLoadedMapId == MAP_INVALID)
        return SOUND_wood_door0101;
    return pDoorSoundIDsByLocationID[engine->_currentLoadedMapId];
}

/**
 * @param movingSound                   Sound of a moving door, from `movingDoorSound`.
 * @return                              Sound of the door stopping.
 */
static SoundId stoppedDoorSound(SoundId movingSound) {
    if (engine->gameTitle() == GameTitle::MM8)
        return static_cast<SoundId>(std::to_underlying(movingSound) + 1);
    return doorClosedSound(movingSound);
}

/**
 * Assigns a bitmap only when every listed face is visible, solid and untextured.
 *
 * @param faces                         Faces of the loaded map.
 * @param faceIds                       Indices of the faces in the group.
 * @param bitmap                        Bitmap name to assign to the group.
 */
static void textureBareFaces(std::vector<BLVFace> &faces, std::span<const int> faceIds, std::string_view bitmap) {
    for (int id : faceIds) {
        const BLVFace &face = faces[id];
        if (face.isPortal() || face.Invisible() || face.IsAnimated() || !face.texture || !face.texture->name().empty())
            return;
    }
    for (int id : faceIds)
        faces[id].SetTexture(bitmap);
}

/**
 * Applies the enabled surface fixes to the MM8 Necromancers' Guild.
 *
 * @param filename                      Name of the loaded BLV file.
 * @param faces                         Reconstructed faces of the loaded map.
 */
static void textureMM8NecromancersGuild(std::string_view filename, std::vector<BLVFace> &faces) {
    if (!ascii::noCaseEquals(filename, "d19.blv") || faces.size() != 4108)
        return;
    static constexpr std::array slitFaces = {3069, 3072};
    static constexpr std::array furnitureFaces = {1244, 1247, 1249, 1387, 1390, 1392, 1594, 1597, 1599, 1704, 1707, 1709};
    if (engine->config->gameplay.FixMM8NecromancersGuildSlit.value())
        textureBareFaces(faces, slitFaces, mm8::necromancersGuildSlitBitmap);
    if (engine->config->gameplay.FixMM8NecromancersGuildFurniture.value())
        textureBareFaces(faces, furnitureFaces, mm8::necromancersGuildFurnitureBitmap);
}

//----- (0043F39E) --------------------------------------------------------
void PrepareDrawLists_BLV() {
    pBLVRenderParams->Reset();
    uNumDecorationsDrawnThisFrame = 0;
    uNumSpritesDrawnThisFrame = 0;
    uNumBillboardsToDraw = 0;

    pMobileLightsStack->uNumLightsActive = 0;
    //pStationaryLightsStack->uNumLightsActive = 0;
    engine->StackPartyTorchLight();

    pBspRenderer->Render();

    render->DrawSpriteObjects();
    pOutdoor->PrepareActorsDrawList();

     for (unsigned i = 0; i < pBspRenderer->uNumVisibleNotEmptySectors; ++i) {
         int sectorId = pBspRenderer->pVisibleSectorIDs_toDrawDecorsActorsEtcFrom[i];
         BLVSector *sector = &pIndoor->sectors[pBspRenderer->pVisibleSectorIDs_toDrawDecorsActorsEtcFrom[i]];

        for (uint16_t decorationId : sector->decorationIds)
            pIndoor->PrepareDecorationsRenderList_BLV(decorationId, sectorId);
     }

    FindBillboardsLightLevels_BLV();
}


//----- (004407D9) --------------------------------------------------------
void BLVRenderParams::Reset() {
    this->uPartySectorID = pIndoor->GetSector(pParty->pos);
    this->uPartyEyeSectorID = pIndoor->GetSector(pParty->pos + Vec3f(0, 0, pParty->eyeLevel));

    if (!this->uPartySectorID) {
        assert(false);  // shouldnt happen, please provide savegame
    }


    this->viewportRect = pViewport;

    this->uTargetWidth = render->GetRenderDimensions().w;
    this->uTargetHeight = render->GetRenderDimensions().h;
    this->uNumFacesRenderedThisFrame = 0;
}


//----- (00440B44) --------------------------------------------------------
void IndoorLocation::DrawIndoorFaces(bool bD3D) {
    render->DrawIndoorFaces();
}



//----- (00441BD4) --------------------------------------------------------
void IndoorLocation::Draw() {
    PrepareDrawLists_BLV();
    if (pBLVRenderParams->uPartySectorID)
        DrawIndoorFaces(true);
    render->TransformBillboards();
    engine->DrawParticles();
    trail_particle_generator.UpdateParticles();
}

//----- (004AE5BA) --------------------------------------------------------
GraphicsImage *BLVFace::GetTexture() const {
    if (this->IsAnimated()) {
        return pTextureFrameTable->animationFrame(this->animationId, animTimer->time());
    } else {
        return this->texture;
    }
}

void BLVFace::SetTexture(std::string_view filename) {
    if (this->IsAnimated()) {
        this->animationId = pTextureFrameTable->animationId(filename);
        if (this->animationId != -1) {
            return;
        }

        // Failed to find animated texture so disable
        this->ToggleIsAnimated();
    }

    this->texture = assets->getBitmap(filename);
    this->texlayer = -1;
    this->texunit = -1;
}

//----- (00498B15) --------------------------------------------------------
void IndoorLocation::Release() {
    this->doorsData.clear();
    this->sectorData.clear();
    this->sectorLightData.clear();
    this->pSpawnPoints.clear();
    mm6DeltaBytes.clear();
    mm8MapTimerTail.fill(0);
    this->sectors.clear();
    this->faces.clear();
    this->vertices.clear();
    this->nodes.clear();
    this->doors.clear();
    this->lights.clear();
    this->mapOutlines.clear();

    render->ReleaseBSP();

    this->bLoaded = 0;
}

void IndoorLocation::toggleLight(signed int sLightID, unsigned int bToggle) {
    if (uCurrentlyLoadedLevelType == LEVEL_INDOOR &&
        (sLightID <= pIndoor->lights.size() - 1) && (sLightID >= 0)) {
        if (bToggle) {
            pIndoor->lights[sLightID].uAtributes &= 0xFFFFFFF7;
        } else {
            pIndoor->lights[sLightID].uAtributes |= 8;
        }
    }
}

//----- (00498E0A) --------------------------------------------------------
void IndoorLocation::Load(std::string_view filename, int num_days_played, int respawn_interval_days, bool *indoor_was_respawned,
                          bool *indoor_was_refilled) {
    decal_builder->Reset(0);
    engine->particle_engine->ResetParticles();

    assert(!bLoaded); // BLV is already loaded!

    auto blv_filename = std::string(filename);
    blv_filename.replace(blv_filename.length() - 4, 4, ".blv");

    this->filename = std::string(filename);

    Release();

    bLoaded = true;

    if (engine->gameTitle() == GameTitle::MM6) {
        Blob baseEntry = pGames_LOD->read(blv_filename);
        Blob baseBytes = decodeMM6IndoorBaseArchiveEntry(blv_filename, baseEntry);
        MM6IndoorSnapshot base = deserializeMM6IndoorBase(baseBytes);
        reconstructMM6IndoorBase(base, this);

        std::string dlv_filename = fmt::format("{}.dlv", filename.substr(0, filename.size() - 4));
        const std::vector<Vec3f> artifactSpawns = refillArtifactSpawns(pMapTable->pInfos[pMapTable->GetMapInfo(filename)], pSpawnPoints);
        MM6IndoorRuntimeDelta delta;
        std::optional<RefillArtifacts> keptArtifacts;
        std::optional<std::set<ItemId>> carriedBefore;
        bool respawnInitial = true;
        bool respawnTimed = false;
        try {
            std::optional<Blob> parked = mm6::parkedMapDelta(dlv_filename);
            delta = decodeMM6IndoorRuntimeDelta(parked ? std::move(*parked) : decodeMM6ArchiveEntry(pMapDeltas.at(dlv_filename)), base);
            respawnInitial = delta.lastRespawnDay == 0;
            if (engineFlags & ENGINE_LOADING_SAVEGAME)
                respawn_interval_days = 0x1BAF800;
            if (!respawnInitial && num_days_played - static_cast<int>(delta.lastRespawnDay) >= respawn_interval_days)
                respawnTimed = true;
        } catch (const std::exception &e) {
            MM_ERROR("Failed to load MM6 '{}', respawning location: {}", dlv_filename, e.what());
        }

        if (respawnInitial || respawnTimed) {
            MM6IndoorRuntimeDelta fresh = decodeMM6IndoorRuntimeDelta(
                decodeMM6ArchiveEntry(pGames_LOD->read(dlv_filename)), base);
            if (respawnTimed) {
                const Blob &chests = delta.wire.section(MM6IndoorSectionKind::Chests).bytes;
                const mm6::ParkedMapRuntime *parked = mm6::parkedMapRuntime(dlv_filename);
                carriedBefore = parked ? carriedArtifacts(parked->actors) : carriedArtifacts(delta.actors);
                if (allArtifactsModEnabled()) {
                    const Blob &shipped = fresh.wire.section(MM6IndoorSectionKind::Chests).bytes;
                    std::string refilled(static_cast<const char *>(shipped.data()), shipped.size());
                    if (!mm6::keepRespawnedChestItems({static_cast<const std::uint8_t *>(chests.data()), chests.size()},
                                                      {reinterpret_cast<std::uint8_t *>(refilled.data()), refilled.size()},
                                                      [](int id) { return isArtifactOrRelicItem(static_cast<ItemId>(id)); }))
                        throw Exception("The refilled MM6 map '{}' has no chest record left for an artifact", dlv_filename);
                    fresh.wire.replaceSection(MM6IndoorSectionKind::Chests, Blob::fromString(std::move(refilled)));
                    fresh = decodeMM6IndoorRuntimeDelta(serializeMM6Indoor(fresh.wire), base);
                } else if (engine->config->gameplay.FixUnopenedChestArtifacts.value()) {
                    mm6::refundRespawnedChestArtifacts({static_cast<const std::uint8_t *>(chests.data()), chests.size()},
                                                       &mm6::chestTitleState().generatedArtifactFlags);
                }
                keptArtifacts.emplace();
                const std::span<const std::uint8_t> chestsBefore(static_cast<const std::uint8_t *>(chests.data()), chests.size());
                if (parked) {
                    collectRefillArtifacts(parked->actors, parked->sprites, artifactSpawns, &*keptArtifacts);
                    collectMM6RefillUniqueItems(parked->actors, parked->sprites, chestsBefore, &*keptArtifacts);
                } else {
                    std::vector<Actor> actors(delta.actors.size());
                    for (size_t i = 0; i < actors.size(); ++i)
                        reconstruct(delta.actors[i], &actors[i]);
                    const Blob &groundItems = delta.wire.section(MM6IndoorSectionKind::GroundItems).bytes;
                    std::vector<SpriteObject> sprites;
                    reconstructMM6GroundItems(std::span(static_cast<const std::uint8_t *>(groundItems.data()), groundItems.size()).subspan(4), &sprites);
                    collectRefillArtifacts(actors, sprites, artifactSpawns, &*keptArtifacts);
                    collectMM6RefillUniqueItems(actors, sprites, chestsBefore, &*keptArtifacts);
                }
                if (keptArtifacts->uniqueItemsBefore) {
                    const Blob &refilledChests = fresh.wire.section(MM6IndoorSectionKind::Chests).bytes;
                    std::string refilled(static_cast<const char *>(refilledChests.data()), refilledChests.size());
                    if (!dropTakenMM6ChestItems(*keptArtifacts, {reinterpret_cast<std::uint8_t *>(refilled.data()), refilled.size()}))
                        throw Exception("The refilled MM6 map '{}' has a malformed chest part", dlv_filename);
                    fresh.wire.replaceSection(MM6IndoorSectionKind::Chests, Blob::fromString(std::move(refilled)));
                    fresh = decodeMM6IndoorRuntimeDelta(serializeMM6Indoor(fresh.wire), base);
                }
                fresh.respawnCount = delta.respawnCount;
                fresh.lastRespawnDay = delta.lastRespawnDay;
                fresh.visibleOutlines = delta.visibleOutlines;
                fresh.wire.replaceSection(MM6IndoorSectionKind::ResetHeader, delta.wire.section(MM6IndoorSectionKind::ResetHeader).bytes);
                fresh.wire.replaceSection(MM6IndoorSectionKind::Visibility, delta.wire.section(MM6IndoorSectionKind::Visibility).bytes);
                fresh.wire.replaceSection(MM6IndoorSectionKind::Tail, delta.wire.section(MM6IndoorSectionKind::Tail).bytes); // The visit block.
            }
            delta = std::move(fresh);
        }

        reconstructMM6IndoorDelta(delta, this);
        if (respawnInitial || respawnTimed) {
            dlv.lastRespawnDay = num_days_played;
            if (respawnTimed)
                dlv.respawnCount++;
            std::string reset(8, '\0');
            auto write32 = [&](size_t offset, uint32_t value) {
                for (size_t i = 0; i < 4; ++i)
                    reset[offset + i] = static_cast<char>(value >> (i * 8));
            };
            write32(0, dlv.respawnCount);
            write32(4, dlv.lastRespawnDay);
            delta.wire.replaceSection(MM6IndoorSectionKind::ResetHeader, Blob::fromString(std::move(reset)));
        }
        Blob retained = serializeMM6Indoor(delta.wire);
        mm6DeltaBytes.resize(retained.size());
        std::memcpy(mm6DeltaBytes.data(), retained.data(), retained.size());
        lastVisitTime = mm6::mapLastVisit(mm6DeltaBytes);
        *indoor_was_respawned = respawnInitial || respawnTimed;
        *indoor_was_refilled = respawnTimed;
        mm6::restoreParkedMap(dlv_filename, *indoor_was_respawned);
        if (*indoor_was_respawned)
            settleRespawnedCarriedArtifacts(carriedBefore);
        if (keptArtifacts)
            restoreRefillArtifacts(*keptArtifacts);
        return;
    }

    const bool mm8 = engine->gameTitle() == GameTitle::MM8;
    IndoorLocation_MM8 location;
    Blob baseBlob = lod::decodeMaybeCompressed(pGames_LOD->read(blv_filename)); // read throws if file doesn't exist.
    if (mm8) {
        deserialize(baseBlob, &location);
        reconstruct(location, this);
        textureMM8NecromancersGuild(filename, faces);
    } else {
        deserialize(baseBlob, static_cast<IndoorLocation_MM7 *>(&location));
        reconstruct(static_cast<const IndoorLocation_MM7 &>(location), this);
    }
    const IndoorLocation_MM7 &base = location;
    const std::vector<Vec3f> artifactSpawns = refillArtifactSpawns(pMapTable->pInfos[pMapTable->GetMapInfo(filename)], pSpawnPoints);

    std::string dlv_filename = fmt::format("{}.dlv", filename.substr(0, filename.size() - 4));

    bool respawnInitial = false; // Perform initial location respawn?
    bool respawnTimed = false; // Perform timed location respawn?
    IndoorDelta_MM8 delta;
    std::optional<RefillArtifacts> keptArtifacts;
    std::optional<std::set<ItemId>> carriedBefore;
    auto readDelta = [&](const Blob &blob) {
        if (mm8)
            deserialize(blob, &delta, tags::context(base));
        else
            deserialize(blob, static_cast<IndoorDelta_MM7 *>(&delta), tags::context(base));
    };
    if (Blob blob = lod::decodeMaybeCompressed(pMapDeltas.at(dlv_filename))) {
        try {
            readDelta(blob);

            // Level was changed externally and we have a save there? Don't crash, just respawn.
            if (delta.header.totalFacesCount > 0 && delta.header.decorationCount > 0 &&
                (delta.header.totalFacesCount != faces.size() || delta.header.decorationCount != pLevelDecorations.size()))
                respawnInitial = true;

            // Entering the level for the 1st time?
            if (delta.header.info.lastRespawnDay == 0)
                respawnInitial = true;

            if (engineFlags & ENGINE_LOADING_SAVEGAME)
                respawn_interval_days = 0x1BAF800;

            if (!respawnInitial && num_days_played - delta.header.info.lastRespawnDay >= respawn_interval_days &&
                (engine->gameTitle() != GameTitle::MM7 || pMapTable->GetMapInfo(filename) != MAP_CASTLE_HARMONDALE))
                respawnTimed = true;
        } catch (const Exception &e) {
            MM_ERROR("Failed to load '{}', respawning location: {}", dlv_filename, e.what());
            respawnInitial = true;
        }
    }

    assert(respawnInitial + respawnTimed <= 1);
    *indoor_was_refilled = respawnTimed;

    if (respawnInitial) {
        readDelta(lod::decodeMaybeCompressed(pGames_LOD->read(dlv_filename)));
        *indoor_was_respawned = true;
    } else if (respawnTimed) {
        carriedBefore = carriedArtifacts(delta.actors);
        keptArtifacts = collectRefillArtifacts(delta.actors, delta.spriteObjects, delta.chests, artifactSpawns);
        if (!allArtifactsModEnabled() && mm8 && engine->config->gameplay.FixUnopenedChestArtifacts.value())
            mm8::refundUnseenChestArtifacts(delta.chests);
        auto header = delta.header;
        auto visibleOutlines = delta.visibleOutlines;
        auto lastVisitTime = delta.lastVisitTime;
        auto weather = delta.weather; // MM8 keeps the map's timer tail here.
        readDelta(lod::decodeMaybeCompressed(pGames_LOD->read(dlv_filename)));
        delta.header = header;
        delta.visibleOutlines = visibleOutlines;
        delta.lastVisitTime = lastVisitTime;
        delta.weather = weather;
        *indoor_was_respawned = true;
    } else {
        *indoor_was_respawned = false;
    }

    if (mm8) {
        reconstruct(delta, this, mm8::liveInventoryContext(), mm8::nativeChestSizes());
        // Native indoor load resolves item graphics after copying sprite records. Pure wire helpers retain IDs.
        for (SpriteObject &object : pSpriteObjects) {
            if (std::to_underlying(object.containing_item.itemId) <= 0 || (object.uAttributes & (SPRITE_MISSILE | SPRITE_REMOVED)))
                continue;
            object.spriteId = pItemTable->items[object.containing_item.itemId].spriteId;
            object.uObjectDescID = pObjectTable->ObjectIDByItemID(object.spriteId);
        }
    } else {
        reconstruct(static_cast<const IndoorDelta_MM7 &>(delta), this);
    }
    if (respawnInitial || respawnTimed)
        settleRespawnedCarriedArtifacts(carriedBefore);
    if (keptArtifacts)
        restoreRefillArtifacts(*keptArtifacts);

    if (respawnTimed || respawnInitial)
        dlv.lastRespawnDay = num_days_played;
    if (respawnTimed)
        dlv.respawnCount++;
}

//----- (0049AC17) --------------------------------------------------------
int IndoorLocation::GetSector(float sX, float sY, float sZ) {
    if (uCurrentlyLoadedLevelType != LEVEL_INDOOR)
        return 0;

    if (sectors.size() < 2) {
        // assert(false);
        return 0;
    }

    gch::small_vector<uint16_t, 32> foundFaces; // Floor faces whose horizontal projection contains the point.
    int backupboundingsector = 0;
    std::optional<int> foundSector;
    bool singleSectorFound = false;

    // loop through sectors
    for (unsigned i = 1; i < sectors.size(); ++i) {
        BLVSector *pSector = &sectors[i];

        if (!pSector->boundingBox.intersectsCuboid(Vec3f(sX, sY, sZ), Vec3f(5, 5, 64)))
            continue;  // outside sector bounding

        if (!backupboundingsector) backupboundingsector = i;

        // nothing in sector to check against so skip
        if (pSector->floorIds.empty() && pSector->portalIds.empty()) continue;

        if (!foundSector) {
            foundSector = i;
            singleSectorFound = true;
        } else if (*foundSector != i) {
            singleSectorFound = false;
        }

        // loop over floor and portal faces
        for (uint16_t faceId : std::array {pSector->floorIds, pSector->portalIds} | std::views::join) {
            BLVFace *pFace = &faces[faceId];
            if (pFace->polygonType != POLYGON_Floor && pFace->polygonType != POLYGON_InBetweenFloorAndWall)
                continue;

            // add found faces into store
            if (pFace->Contains(Vec3f(sX, sY, 0), MODEL_INDOOR, engine->config->debug.FloorChecksEps.value(), FACE_XY_PLANE))
                foundFaces.push_back(faceId);
        }
    }

    // only one face found
    if (foundFaces.size() == 1)
        return this->faces[foundFaces[0]].sectorId;

    // only one sector found
    if (singleSectorFound) return *foundSector;

    // No face found - outside of level
    if (foundFaces.empty()) {
        if (!backupboundingsector) {
            MM_WARNING("GetSector fail: {}, {}, {}", sX, sY, sZ);
            return 0;
        } else {
            MM_WARNING("GetSector fail: {}, {}, {}  Returning backup sector bounding!", sX, sY, sZ);
            return backupboundingsector;
        }
    }

    // when multiple possibilities are found - cycle through and use the closer one to party
    int pSectorID = 0, backupID = 0;
    int MinZDist = INT32_MAX, backupDist = INT32_MAX;
    int CalcZDist = MinZDist;
    for (uint16_t faceId : foundFaces) {
        // calc distance between this face and party
        if (this->faces[faceId].polygonType == POLYGON_Floor)
            CalcZDist = sZ - this->vertices[this->faces[faceId].vertexIds[0]].z;
        if (this->faces[faceId].polygonType == POLYGON_InBetweenFloorAndWall) {
            CalcZDist = sZ - this->faces[faceId].zCalc.calculate(sX, sY);
        }

        // use this face if its smaller than the current min - prefer faces below party
        if (CalcZDist < MinZDist) {
            if (CalcZDist >= 0) {
                pSectorID = this->faces[faceId].sectorId;
                MinZDist = CalcZDist;
            } else {
                backupID = this->faces[faceId].sectorId;
                backupDist = std::abs(CalcZDist);
            }
        }
    }

    if (pSectorID == 0) {
        if (backupID == 0) {
            // TODO(captainurist): asserts are on in release builds, so the line below is unreachable. Work out
            //                     whether every face can really be above the party here, and drop it if not.
            assert(false); // doesnt choose - so default to first - SHOULDNT GET HERE
            pSectorID = this->faces[foundFaces[0]].sectorId;
        } else {
            // there is a face above the party to use
            pSectorID = backupID;
        }
    }

    return pSectorID;
}

//----- (00498A41) --------------------------------------------------------
std::pair<Vec3f, Vec3f> BLVFace::textureUV() const {
    // TODO(captainurist): code looks very similar to stru314::computeBasis
    Vec3f u;
    Vec3f v;

    if (this->polygonType == POLYGON_VerticalWall) {
        u = Vec3f(-this->facePlane.normal.y, this->facePlane.normal.x, 0);
        v = Vec3f(0, 0, -1);
    } else if (this->polygonType == POLYGON_Floor ||
               this->polygonType == POLYGON_Ceiling) {
        u = Vec3f(1, 0, 0);
        v = Vec3f(0, -1, 0);
    } else if (this->polygonType == POLYGON_InBetweenFloorAndWall || this->polygonType == POLYGON_InBetweenCeilingAndWall) {
        if (std::abs(this->facePlane.normal.z) < 0.70863342285f) { // Was 46441 fixpoint
            u = Vec3f(-this->facePlane.normal.y, this->facePlane.normal.x, 0);
            u.normalize();
            v = Vec3f(0, 0, -1);
        } else {
            u = Vec3f(1, 0, 0);
            v = Vec3f(0, -1, 0);
        }
    }

    if (this->attributes & FACE_FlipNormalU)
        u = -u;
    if (this->attributes & FACE_FlipNormalV)
        v = -v;
    return {u, v};
}

void BLVFace::Flatten(FlatFace *points, int model_idx, FaceAttributes override_plane) const {
    assert(!override_plane ||
            override_plane == FACE_XY_PLANE || override_plane == FACE_YZ_PLANE || override_plane == FACE_XZ_PLANE);

    FaceAttributes plane = override_plane;
    if (!plane)
        plane = this->attributes & (FACE_XY_PLANE | FACE_YZ_PLANE | FACE_XZ_PLANE);

    auto do_flatten = [&](auto &&vertex_accessor) {
        if (plane & FACE_XY_PLANE) {
            for (int i = 0; i < this->vertexIds.size(); i++) {
                points->u[i] = vertex_accessor(i).x;
                points->v[i] = vertex_accessor(i).y;
            }
        } else if (plane & FACE_XZ_PLANE) {
            for (int i = 0; i < this->vertexIds.size(); i++) {
                points->u[i] = vertex_accessor(i).x;
                points->v[i] = vertex_accessor(i).z;
            }
        } else {
            for (int i = 0; i < this->vertexIds.size(); i++) {
                points->u[i] = vertex_accessor(i).y;
                points->v[i] = vertex_accessor(i).z;
            }
        }
    };

    if (model_idx == MODEL_INDOOR) {
        do_flatten([&](int index) -> const auto &{
            return pIndoor->vertices[this->vertexIds[index]];
        });
    } else {
        do_flatten([&](int index) -> const auto &{
            return pOutdoor->vertices[this->vertexIds[index]];
        });
    }
}

static bool containsProjectedFloorOutline(const FlatFace &points, size_t vertexCount, float u, float v, int slack) {
    bool inside = false;
    const float slackSquared = static_cast<float>(slack) * slack;
    for (size_t i = 0, j = vertexCount - 1; i < vertexCount; j = i++) {
        const float dx = points.u[i] - points.u[j];
        const float dy = points.v[i] - points.v[j];
        const float px = u - points.u[j];
        const float py = v - points.v[j];
        const float lengthSquared = dx * dx + dy * dy;
        const float cross = dx * py - dy * px;
        if (lengthSquared > 0 && (fuzzyIsNull(cross) || (slack > 0 && cross * cross < slackSquared * lengthSquared))) {
            const float projection = dx * px + dy * py;
            if (projection >= 0 && projection <= lengthSquared)
                return true;
        }
        if ((points.v[i] > v) != (points.v[j] > v) && px < dx * py / dy)
            inside = !inside;
    }
    return inside;
}

bool BLVFace::Contains(const Vec3f &pos, int model_idx, int slack, FaceAttributes override_plane) const {
    assert(!override_plane ||
            override_plane == FACE_XY_PLANE || override_plane == FACE_YZ_PLANE || override_plane == FACE_XZ_PLANE);

    // TODO(captainurist): uncomment this
    // float d = std::abs(this->facePlane.signedDistanceTo(pos.toFloat()));
    // assert(d < 0.01f);

    if (this->vertexIds.size() < 3)
        return false; // This does happen.

    FaceAttributes plane = override_plane;
    if (!plane)
        plane = this->attributes & (FACE_XY_PLANE | FACE_YZ_PLANE | FACE_XZ_PLANE);

    FlatFace points;
    Flatten(&points, model_idx, plane);

    float u;
    float v;
    if (plane & FACE_XY_PLANE) {
        u = pos.x;
        v = pos.y;
    } else if (plane & FACE_YZ_PLANE) {
        u = pos.y;
        v = pos.z;
    } else {
        u = pos.x;
        v = pos.z;
    }

    // A point on the same side of every edge is inside without a ray crossing test.
    int sign = 0;
    for (int i = 0, j = this->vertexIds.size() - 1; i < this->vertexIds.size(); j = i++) {
        float a_u = points.u[j] - points.u[i];
        float a_v = points.v[j] - points.v[i];
        float b_u = u - points.u[i];
        float b_v = v - points.v[i];
        float cross_product = a_u * b_v - a_v * b_u; // That's |a| * |b| * sin(a,b)
        if (fuzzyIsNull(cross_product))
            continue;

        if (slack > 0) {
            // distance(point, line) = (a x b) / |a|,
            // so the condition below just checks that distance is less than slack.
            float a_len_sqr = a_u * a_u + a_v * a_v;
            if (cross_product * cross_product < a_len_sqr * slack * slack)
                continue;
        }

        int cross_sign = static_cast<int>(cross_product > 0) * 2 - 1;

        if (sign == 0) {
            sign = cross_sign;
        } else if (sign != cross_sign) {
            // Authored indoor floor outlines can have concave recesses.
            return model_idx == MODEL_INDOOR && override_plane == FACE_XY_PLANE &&
                   containsProjectedFloorOutline(points, vertexIds.size(), u, v, slack);
        }
    }

    // sign == 0 means we got an invalid polygon, so we return false in this case
    // (invalid polygons don't contain points).
    return sign != 0;
}


bool BLVFace::HasEventHint() {
    return hasEventHint(this->eventId);
}

void BLV_InitialiseDoors() {
    for (unsigned i = 0; i < pIndoor->doors.size(); ++i) {
        auto *door = &pIndoor->doors[i];
        int distance = 0;
        if (door->state == DOOR_OPEN) {
            distance = 0;
        } else if (door->state == DOOR_OPENING) {
            distance = door->moveLength - (door->timeSinceTriggered.realtimeMilliseconds() * door->openSpeed / 1000);
            if (distance <= 0) {
                distance = 0;
                door->state = DOOR_OPEN;
            }
        } else if (door->state == DOOR_CLOSED || door->attributes & DOOR_TRIGGERED) {
            distance = door->moveLength;
        } else if (door->state == DOOR_CLOSING) {
            distance = door->timeSinceTriggered.realtimeMilliseconds() * door->closeSpeed / 1000;
            if (distance >= door->moveLength) {
                distance = door->moveLength;
                door->state = DOOR_CLOSED;
            }
        } else {
            assert(false && "Invalid door state when initalising doors - please provide a save game");
        }

        BLV_UpdateDoorGeometry(door, distance);
    }
}

void BLV_UpdateDoors() {
    const SoundId eDoorSoundID = movingDoorSound();

    // loop over all doors
    for (unsigned i = 0; i < pIndoor->doors.size(); ++i) {
        BLVDoor *door = &pIndoor->doors[i];

        // door not moving currently
        if (door->state == DOOR_OPEN || door->state == DOOR_CLOSED) {
            continue;
        }

        if ((door->attributes & DOOR_PAUSED) && engine->gameTitle() == GameTitle::MM8)
            continue;

        bool shouldPlaySound = eDoorSoundID != SOUND_Invalid && !(door->attributes & DOOR_NOSOUND) && door->numVertices != 0;

        door->timeSinceTriggered += gameTimer->dt();

        int closeDistance = 0;     // [sp+60h] [bp-4h]@6
        if (door->state == DOOR_CLOSING) {
            closeDistance = door->timeSinceTriggered.realtimeMilliseconds() * door->closeSpeed / 1000;

            if (closeDistance >= door->moveLength) {
                closeDistance = door->moveLength;
                door->state = DOOR_CLOSED;
                if (shouldPlaySound)
                    pAudioPlayer->playSound(stoppedDoorSound(eDoorSoundID), SOUND_MODE_PID, Pid(OBJECT_Door, i));
            } else if (shouldPlaySound) {
                pAudioPlayer->playSound(eDoorSoundID, SOUND_MODE_PID, Pid(OBJECT_Door, i));
            }
        } else {
            assert(door->state == DOOR_OPENING);

            int openDistance = door->timeSinceTriggered.realtimeMilliseconds() * door->openSpeed / 1000;
            if (openDistance >= door->moveLength) {
                closeDistance = 0;
                door->state = DOOR_OPEN;
                if (shouldPlaySound)
                    pAudioPlayer->playSound(stoppedDoorSound(eDoorSoundID), SOUND_MODE_PID, Pid(OBJECT_Door, i));
            } else {
                closeDistance = door->moveLength - openDistance;
                if (shouldPlaySound)
                    pAudioPlayer->playSound(eDoorSoundID, SOUND_MODE_PID, Pid(OBJECT_Door, i));
            }
        }

        BLV_UpdateDoorGeometry(door, closeDistance);
    }
}

void BLV_UpdateDoorGeometry(BLVDoor* door, int distance) {
    // adjust verts to how open the door is
    for (int j = 0; j < door->numVertices; ++j) {
        pIndoor->vertices[door->pVertexIDs[j]] = door->direction * distance + door->offsets[j];
    }

    for (int j = 0; j < door->numFaces; ++j) {
        BLVFace* face = &pIndoor->faces[door->pFaceIDs[j]];
        const Vec3f& facePoint = pIndoor->vertices[face->vertexIds[0]];
        face->facePlane.dist = -dot(facePoint, face->facePlane.normal);
        face->zCalc.init(face->facePlane);

        auto [u, v] = face->textureUV();
        face->textureDeltaU = 0;
        face->textureDeltaV = 0;

        float minU = std::numeric_limits<float>::infinity();
        float minV = std::numeric_limits<float>::infinity();
        float maxU = -std::numeric_limits<float>::infinity();
        float maxV = -std::numeric_limits<float>::infinity();
        for (unsigned k = 0; k < face->vertexIds.size(); ++k) {
            Vec3f point = pIndoor->vertices[face->vertexIds[k]];
            float pointU = dot(point, u);
            float pointV = dot(point, v);
            minU = std::min(minU, pointU);
            minV = std::min(minV, pointV);
            maxU = std::max(maxU, pointU);
            maxV = std::max(maxV, pointV);
            face->textureUs[k] = pointU;
            face->textureVs[k] = pointV;
        }

        // Map UVs are in original texels. A scaled replacement pack aligns by its logical size.
        const int textureScale = engine->config->graphics.WorldTextureScale.value();
        if (face->attributes & FACE_TexAlignLeft) {
            face->textureDeltaU -= minU;
        } else if (face->attributes & FACE_TexAlignRight) {
            face->textureDeltaU -= maxU + world_texture::logicalExtent(face->GetTexture()->width(), textureScale);
        }

        if (face->attributes & FACE_TexAlignDown) {
            face->textureDeltaV -= minV;
        } else if (face->attributes & FACE_TexAlignBottom) {
            face->textureDeltaV -= maxV + world_texture::logicalExtent(face->GetTexture()->height(), textureScale);
        }

        if (face->attributes & FACE_TexMoveByDoor) {
            float udot = dot(door->direction, u);
            float vdot = dot(door->direction, v);
            face->textureDeltaU = -udot * distance + door->pDeltaUs[j];
            face->textureDeltaV = -vdot * distance + door->pDeltaVs[j];
        }
    }
}

void switchDoorAnimation(unsigned int uDoorID, DoorAction action) {
    auto pos = std::ranges::find(pIndoor->doors, uDoorID, &BLVDoor::doorId);
    if (pos == pIndoor->doors.end()) {
        MM_ERROR("Unable to find Door ID: {}!", uDoorID);
        return;
    }

    BLVDoor& door = *pos;

    const bool mm8 = engine && engine->gameTitle() == GameTitle::MM8;
    if ((door.attributes & DOOR_PAUSED) && mm8)
        door.attributes &= ~DOOR_PAUSED;

    if (mm8 && action == DOOR_ACTION_SWITCH &&
        engine->config->gameplay.FixDoorStateSwitch.value()) {
        // GrayFace P15 maps action3 to the opposite ordinary direction, including a moving door.
        action = door.state == DOOR_CLOSED || door.state == DOOR_CLOSING ? DOOR_ACTION_OPEN : DOOR_ACTION_CLOSE;
    }

    if (action == DOOR_ACTION_TRIGGER) {
        if (door.state == DOOR_OPENING || door.state == DOOR_CLOSING)
            return;

        door.timeSinceTriggered = 0_ticks;

        if (door.state == DOOR_CLOSED) {
            door.state = DOOR_OPENING;
        } else {
            assert(door.state == DOOR_OPEN);
            door.state = DOOR_CLOSING;
        }
    } else if (action == DOOR_ACTION_OPEN) {
        if (door.state == DOOR_OPEN || door.state == DOOR_OPENING)
            return;

        if (door.state == DOOR_CLOSED) {
            door.timeSinceTriggered = 0_ticks;
        } else {
            assert(door.state == DOOR_CLOSING);
            int totalTimeMs = 1000 * door.moveLength / door.openSpeed;
            int timeLeftMs = door.timeSinceTriggered.realtimeMilliseconds() * door.closeSpeed / door.openSpeed;
            door.timeSinceTriggered = Duration::fromRealtimeMilliseconds(totalTimeMs - timeLeftMs);
        }
        door.state = DOOR_OPENING;
    } else if (action == DOOR_ACTION_CLOSE) {
        if (door.state == DOOR_CLOSED || door.state == DOOR_CLOSING)
            return;

        if (door.state == DOOR_OPEN) {
            door.timeSinceTriggered = 0_ticks;
        } else {
            assert(door.state == DOOR_OPENING);
            int totalTimeMs = 1000 * door.moveLength / door.closeSpeed;
            int timeLeftMs = door.timeSinceTriggered.realtimeMilliseconds() * door.openSpeed / door.closeSpeed;
            door.timeSinceTriggered = Duration::fromRealtimeMilliseconds(totalTimeMs - timeLeftMs);
        }
        door.state = DOOR_CLOSING;
    }
}

void pauseDoorAnimation(int doorIndex) {
    assert(engine->gameTitle() == GameTitle::MM8);
    pIndoor->doors.at(doorIndex).attributes |= DOOR_PAUSED;
    if (const SoundId doorSound = movingDoorSound(); doorSound != SOUND_Invalid)
        pAudioPlayer->playSound(stoppedDoorSound(doorSound), SOUND_MODE_PID, Pid(OBJECT_Door, doorIndex));
}

//----- (0046F90C) --------------------------------------------------------
void BLV_UpdateActors() {
    if (engine->config->debug.NoActors.value())
        return;

    for (Actor &actor : pActors) {
        if (actor.aiState == Removed || actor.aiState == Disabled || actor.aiState == Summoned || actor.moveSpeed == 0)
            continue;

        int uFaceID;
        float floorZ = GetIndoorFloorZ(actor.pos + Vec3f(0, 0, actor.radius), &actor.sectorId, &uFaceID);

        if (actor.sectorId == 0 || floorZ <= -30000 || uFaceID == -1) {
            // TODO(pskelton): asserts trips on test 416 with Dragons OOB - consider running actor check on file load
            // to correct positions so this assert can be reinstated.
            //assert(false);  // level built with errors
            continue;
        }

        bool isFlying = actor.monsterInfo.flying;
        if (!actor.CanAct())
            isFlying = false;

        bool isAboveGround = actor.pos.z > floorZ + 1;

        // make bloodsplat when the ground is hit
        if (!actor.donebloodsplat) {
            if (actor.aiState == Dead || actor.aiState == Dying) {
                if (actor.pos.z < floorZ + 30) { // 30 to provide small error / rounding factor
                    if (pMonsterStats->infos[actor.monsterInfo.id].bloodSplatOnDeath) {
                        if (engine->config->graphics.BloodSplats.value()) {
                            float splatRadius = actor.radius * engine->config->graphics.BloodSplatsMultiplier.value();
                            EngineIocContainer::ResolveDecalBuilder()->AddBloodsplat(Vec3f(actor.pos.x, actor.pos.y, floorZ + 30), colorTable.Red, splatRadius);
                        }
                        actor.donebloodsplat = true;
                    }
                }
            }
        }

        if (actor.currentActionAnimation == ANIM_Walking) {  // actor is moving
            int moveSpeed = actor.moveSpeed;

            if (actor.buffs[ACTOR_BUFF_SLOWED].Active()) {
                if (actor.buffs[ACTOR_BUFF_SLOWED].power) {
                    moveSpeed = actor.moveSpeed / actor.buffs[ACTOR_BUFF_SLOWED].power;
                } else {
                    moveSpeed = actor.moveSpeed / 2;
                }
            }

            if (actor.aiState == Pursuing || actor.aiState == Fleeing)
                moveSpeed *= 2;

            if (pParty->bTurnBasedModeOn && pTurnEngine->turn_stage == TE_WAIT)
                moveSpeed = moveSpeed * debug_turn_based_monster_movespeed_mul;

            if (moveSpeed > 1000)
                moveSpeed = 1000;

            actor.velocity.x = TrigLUT.cos(actor.yawAngle) * moveSpeed;
            actor.velocity.y = TrigLUT.sin(actor.yawAngle) * moveSpeed;
            if (isFlying)
                actor.velocity.z = TrigLUT.sin(actor.pitchAngle) * moveSpeed;
        } else {
            // actor is not moving
            // fixpoint(55000) = 0.83923339843, appears to be velocity decay.
            actor.velocity.x *= 0.83923339843f;
            actor.velocity.y *= 0.83923339843f;
            if (isFlying)
                actor.velocity.z *= 0.83923339843f;
        }

        // TODO(pskelton): why 8? doesnt match party
        if (!isFlying)
            actor.velocity.z += -8 * gameTimer->dt().ticks() * GetGravityStrength();

        if (actor.velocity.xy().lengthSqr() < 400) {
            actor.velocity.x = 0;
            actor.velocity.y = 0;
            if (pIndoor->faces[uFaceID].attributes & FACE_INDOOR_SKY) {
                if (actor.aiState == Dead && !actor.keepsCorpse())
                    actor.aiState = Removed;
            }
        }

        Vec3f oldPos = actor.pos;
        Vec3f savedSpeed = actor.velocity;

        actor.velocity.z = 0;
        ProcessActorCollisionsBLV(actor, isAboveGround, isFlying);

        if (actor.pos.z <= oldPos.z) {
            actor.velocity = Vec3f(0, 0, savedSpeed.z);
            ProcessActorCollisionsBLV(actor, isAboveGround, isFlying);
        }

        // update actor direction based on movement - better navigation if hit obstacle
        Vec3f travel = actor.pos - oldPos;
        if (travel.lengthSqr() > 128.f) {
            actor.yawAngle = TrigLUT.atan2(travel.x, travel.y);
        }

        // Update actor sector after movement
        actor.sectorId = pIndoor->GetSector(actor.pos);
    }
}

void loadAndPrepareRestoredMM8BLV(const IndoorLocation_MM8 &base, const IndoorDelta_MM8 &delta,
                                 const MM8InventoryContext &inventory, std::span<const Sizei> chestSizes) {
    if (!engine || engine->gameTitle() != GameTitle::MM8 || !pParty || pParty->pCharacters.gameTitle() != GameTitle::MM8 ||
        !isMapIndoor(GameTitle::MM8, engine->_currentLoadedMapId))
        throw Exception("Restored MM8 indoor construction needs its selected title and map");
    validateMM8IndoorGeometry(base, delta);
    validateMM8MapDelta(base, delta, inventory, chestSizes);

    pGameLoadingUI_ProgressBar->Reset(8);
    pIndoor->decal_builder->Reset(0);
    engine->particle_engine->ResetParticles();
    pIndoor->Release();
    pIndoor->filename = pMapTable->pInfos[engine->_currentLoadedMapId].fileName;
    uCurrentlyLoadedLevelType = LEVEL_INDOOR;
    pBLVRenderParams->uPartySectorID = 0;
    pBLVRenderParams->uPartyEyeSectorID = 0;
    pBspRenderer->Clear();
    engine->SetUnderwater(false);
    pStationaryLightsStack->uNumLightsActive = 0;
    reconstruct(base, pIndoor);
    textureMM8NecromancersGuild(pIndoor->filename, pIndoor->faces);
    reconstruct(delta, pIndoor, inventory, chestSizes);
    BLV_InitialiseDoors();
    // Geometry may clamp an already completed movement, but the saved state advances on the next normal tick.
    for (size_t index = 0; index < delta.doors.size(); ++index)
        pIndoor->doors[index].state = static_cast<DoorState>(delta.doors[index].state);

    // Rebuild light/sound/event-var bindings, retaining the captured entity and item owners verbatim.
    decorationsWithSound.clear();
    int interactiveDecorations = 0;
    for (size_t index = 0; index < pLevelDecorations.size(); ++index) {
        auto &decoration = pLevelDecorations[index];
        const DecorationData *definition = pDecorationTable->decoration(decoration.uDecorationDescID);
        if (definition->uSoundID != SOUND_Invalid)
            decorationsWithSound.push_back(index);
        if (!(decoration.uFlags & LEVEL_DECORATION_INVISIBLE) && !definition->dontDraw() && definition->uLightRadius) {
            const Color color = render->config->graphics.ColoredLights.value() ? definition->uColoredLight : colorTable.White;
            pStationaryLightsStack->AddLight(decoration.vPosition + Vec3f(0, 0, definition->uDecorationHeight),
                                            definition->uLightRadius, color, _4E94D0_light_type);
        }
        if (!decoration.uEventID && decoration.IsInteractive() && interactiveDecorations < 124)
            decoration.eventVarId = interactiveDecorations++;
    }
    pBLVRenderParams->uPartySectorID = pIndoor->GetSector(pParty->pos);
    pBLVRenderParams->uPartyEyeSectorID = pIndoor->GetSector(pParty->pos + Vec3f(0, 0, pParty->eyeLevel));
    pBLVRenderParams->viewportRect = pViewport;
    pBLVRenderParams->uTargetWidth = render->GetRenderDimensions().w;
    pBLVRenderParams->uTargetHeight = render->GetRenderDimensions().h;
    pBLVRenderParams->uNumFacesRenderedThisFrame = 0;
    pIndoor->bLoaded = true;
    engineFlags &= ~ENGINE_LOADING_SAVEGAME;
    viewparams->_443365();
    PlayLevelMusic();
    pGameLoadingUI_ProgressBar->Progress();
}

void loadAndPrepareBLV(MapId mapid, bool bLoading) {
    assert(isMapIndoor(engine->gameTitle(), mapid));

    unsigned int respawn_interval;  // ebx@1
    MapData *mapData;              // edi@9
    bool v28;                       // zf@81
    bool alertStatus;                        // [sp+404h] [bp-10h]@1
    bool indoor_was_respawned = true;                      // [sp+40Ch] [bp-8h]@1
    bool indoor_was_refilled = false;
    std::string mapFilename;

    pGameLoadingUI_ProgressBar->Reset(8);
    uCurrentlyLoadedLevelType = LEVEL_INDOOR;
    pBLVRenderParams->uPartySectorID = 0;
    pBLVRenderParams->uPartyEyeSectorID = 0;
    pBspRenderer->Clear();

    engine->SetUnderwater(isMapUnderwater(engine->gameTitle(), mapid));

    pParty->_delayedReactionTimer = 0_ticks;

    mapFilename = pMapTable->pInfos[mapid].fileName;
    mapData = &pMapTable->pInfos[mapid];
    respawn_interval = pMapTable->pInfos[mapid].respawnIntervalDays;
    alertStatus = GetAlertStatus();


    pStationaryLightsStack->uNumLightsActive = 0;
    pIndoor->Load(mapFilename, pParty->GetPlayingTime().toDays() + 1, respawn_interval, &indoor_was_respawned, &indoor_was_refilled);
    if (!(engineFlags & ENGINE_LOADING_SAVEGAME)) {
        Actor::InitializeActors();
        SpriteObject::InitializeSpriteObjects();
    }
    engineFlags &= ~ENGINE_LOADING_SAVEGAME;

    if (indoor_was_respawned) {
        for (unsigned i = 0; i < pIndoor->pSpawnPoints.size(); ++i) {
            auto spawn = &pIndoor->pSpawnPoints[i];
            if (spawn->type == OBJECT_Actor) {
                SpawnEncounter(mapData, spawn, 0, 0, 0);
            } else if (!indoor_was_refilled || !refillKeepsSpawnedArtifact(*mapData, *spawn)) {
                SpawnRandomTreasure(mapData, spawn);
            }
        }
        RespawnGlobalDecorations();
    }

    if (bLoading && engine->gameTitle() == GameTitle::MM6)
        (void) mm6::testing::runArmedEventRuntimeRestoreForTest(
            GameTitle::MM6, mapFilename, pIndoor->dlv.respawnCount,
            pIndoor->dlv.lastRespawnDay, indoor_was_respawned,
            &engine->_persistentVariables, pLevelDecorations);

    BLV_InitialiseDoors();

    pGameLoadingUI_ProgressBar->Progress();
    decorationsWithSound.clear();

    int interactiveDecorationsNum = 0;
    for (unsigned i = 0; i < pLevelDecorations.size(); ++i) {
        const DecorationData *decoration = pDecorationTable->decoration(pLevelDecorations[i].uDecorationDescID);

        if (decoration->uSoundID != SOUND_Invalid) {
            decorationsWithSound.push_back(i);
        }

        if (!(pLevelDecorations[i].uFlags & LEVEL_DECORATION_INVISIBLE)) {
            if (!decoration->dontDraw()) {
                if (decoration->uLightRadius) {
                    Color color = render->config->graphics.ColoredLights.value() ? decoration->uColoredLight : colorTable.White;
                    pStationaryLightsStack->AddLight(pLevelDecorations[i].vPosition +
                        Vec3f(0, 0, decoration->uDecorationHeight),
                        decoration->uLightRadius, color, _4E94D0_light_type);
                }
            }
        }

        if (!pLevelDecorations[i].uEventID) {
            if (pLevelDecorations[i].IsInteractive()) {
                if (interactiveDecorationsNum < 124) {
                    pLevelDecorations[i].eventVarId = interactiveDecorationsNum;
                    if (!engine->_persistentVariables.decorVars[interactiveDecorationsNum])
                        pLevelDecorations[i].uFlags |= LEVEL_DECORATION_INVISIBLE;
                    interactiveDecorationsNum++;
                }
            }
        }
    }

    pGameLoadingUI_ProgressBar->Progress();

    arrangeSpriteObjects();

    // INDOOR initialize actors
    alertStatus = false;

    for (Actor &actor : pActors) {
        if (actor.attributes & ACTOR_UNKNOW7) {
            v28 = !alertStatus;
        } else {
            v28 = alertStatus;
        }

        if (!v28) {
            actor.PrepareSprites(0);
            if (engine->gameTitle() != GameTitle::MM6) // MM6.exe keeps the hostility, 0x455703.
                actor.monsterInfo.hostilityType = HOSTILITY_FRIENDLY;
            if (actor.monsterInfo.field_3E != 11 &&
                actor.monsterInfo.field_3E != 19 &&
                (!actor.hp || !actor.monsterInfo.hp)) {
                actor.monsterInfo.field_3E = 5;
                actor.UpdateAnimation();
            }
        } else {
            actor.monsterInfo.field_3E = 19;
            actor.attributes |= ACTOR_UNKNOW11;
        }
    }

    pGameLoadingUI_ProgressBar->Progress();

    // Party to start position
    if (!bLoading) {
        pParty->_viewPitch = 0;
        pParty->_viewYaw = 0;
        pParty->pos = Vec3f();
        pParty->velocity = Vec3f();
        pParty->uFallStartZ = 0;
        if (std::optional<PartyPlacement> placement = engine->_pendingTransition->resolvePlacement())
            placeParty(*placement);
        pBLVRenderParams->Reset();
    }
    viewparams->_443365();
    PlayLevelMusic();

    // Active character speaks.
    if (!bLoading && indoor_was_respawned) {
        int id = pParty->getRandomActiveCharacterId(vrng);

        if (id != -1) {
            pParty->setDelayedReaction(SPEECH_ENTER_DUNGEON, id);
        }
    }
}

//----- (0046CEC3) --------------------------------------------------------
float BLV_GetFloorLevel(const Vec3f &pos, int uSectorID, int *pFaceID) {
    // stores faces and floor z levels
    int FacesFound = 0;
    float blv_floor_z[5] = { 0 };
    int blv_floor_id[5] = { 0 };

    BLVSector *pSector = &pIndoor->sectors[uSectorID];

    // loop over all floor faces
    for (uint16_t floorId : pSector->floorIds) {
        if (FacesFound >= 5)
            break;

        BLVFace *pFloor = &pIndoor->faces[floorId];
        if (pFloor->Ethereal())
            continue;

        if (!pFloor->Contains(pos, MODEL_INDOOR, engine->config->debug.FloorChecksEps.value(), FACE_XY_PLANE))
            continue;

        // TODO: Does POLYGON_Ceiling really belong here?
        // Returned z is then used like this in UpdateActors_BLV:
        //
        // if (actor.z <= z) {
        //     actor.z = z + 1;
        //
        // And if this z is ceiling z, then this will place the actor above the ceiling.
        float z_calc;
        if (pFloor->polygonType == POLYGON_Floor || pFloor->polygonType == POLYGON_Ceiling) {
            z_calc = pIndoor->vertices[pFloor->vertexIds[0]].z; // POLYGON_Floor has normal (0,0,1)
        } else {
            z_calc = pFloor->zCalc.calculate(pos.x, pos.y);
        }

        blv_floor_z[FacesFound] = z_calc;
        blv_floor_id[FacesFound] = floorId;
        FacesFound++;
    }

    // as above but for sector portal faces
    if (pSector->flags & SECTOR_HAS_PORTALS) {
        for (uint16_t portalId : pSector->portalIds) {
            if (FacesFound >= 5) break;

            BLVFace *portal = &pIndoor->faces[portalId];
            if (portal->polygonType != POLYGON_Floor)
                continue;

            if (!portal->Contains(pos, MODEL_INDOOR, engine->config->debug.FloorChecksEps.value(), FACE_XY_PLANE))
                continue;

            blv_floor_z[FacesFound] = -29000; // moving vertically through portal
            blv_floor_id[FacesFound] = portalId;
            FacesFound++;
        }
    }

    // one face found
    if (FacesFound == 1) {
        if (pFaceID)
            *pFaceID = blv_floor_id[0];
        return blv_floor_z[0];
    }

    // no face found - probably wrong sector supplied
    if (!FacesFound) {
        MM_TRACE("Floorlvl fail: {} {} {}", pos.x, pos.y, pos.z);

        if (pFaceID)
            *pFaceID = -1;
        return -30000;
    }

    // multiple faces found - pick nearest
    float result = blv_floor_z[0];
    int faceId = blv_floor_id[0];
    for (unsigned i = 1; i < FacesFound; ++i) {
        float v38 = blv_floor_z[i];

        bool better;
        if (engine->gameTitle() == GameTitle::MM6) {
            // MM6.exe 0x45E289 takes the highest floor at most 5 above the point. It takes a lower one only while the
            // floor it holds is above that, so a ceiling over a drop never wins over the floor at the bottom.
            const float limit = pos.z + 5;
            better = result > limit ? v38 < result : v38 > result && v38 <= limit;
        } else {
            better = std::abs(pos.z - v38) <= std::abs(pos.z - result);
        }
        if (better) {
            result = blv_floor_z[i];
            faceId = blv_floor_id[i];
        }
    }

    if (pFaceID)
        *pFaceID = faceId;
    return result;
}

//----- (0043FA33) --------------------------------------------------------
void IndoorLocation::PrepareDecorationsRenderList_BLV(unsigned int uDecorationID, int uSectorID) {
    unsigned int v8;       // edi@5
    int v9;                // edi@5
    int v10;               // eax@7
    SpriteFrame *v11;      // eax@7
    BillboardFlags v30;               // [sp+8Ch] [bp-20h]@7

    if (pLevelDecorations[uDecorationID].uFlags & LEVEL_DECORATION_INVISIBLE)
        return;

    // Original MM6 BLV data may retain empty decoration slots in a sector's
    // render list. Their resolved descriptor is the null table sentinel, not
    // a sprite. Other titles keep their inherited rendering behavior.
    if (engine->gameTitle() == GameTitle::MM6 &&
        pLevelDecorations[uDecorationID].uDecorationDescID == DECORATION_NULL)
        return;

    const DecorationData *decoration = pDecorationTable->decoration(pLevelDecorations[uDecorationID].uDecorationDescID);

    if (decoration->uFlags & DECORATION_DATA_EMITS_FIRE) {
        spell_fx_renderer->addFireParticle(pLevelDecorations[uDecorationID].vPosition); // Fire, like at the Pit's tavern.
        return;
    }

    if (decoration->uFlags & DECORATION_DATA_DONT_DRAW) {
        return;
    }

    v8 = pLevelDecorations[uDecorationID]._yawAngle +
         ((signed int)TrigLUT.uIntegerPi >> 3) - TrigLUT.atan2(pLevelDecorations[uDecorationID].vPosition.x - pCamera3D->vCameraPos.x,
                                                               pLevelDecorations[uDecorationID].vPosition.y - pCamera3D->vCameraPos.y);
    v9 = ((signed int)(TrigLUT.uIntegerPi + v8) >> 8) & 7;
    Duration v37 = gameTimer->time();
    if (pParty->bTurnBasedModeOn) v37 = animTimer->time();
    v10 = std::abs(pLevelDecorations[uDecorationID].vPosition.x +
              pLevelDecorations[uDecorationID].vPosition.y);
    v11 = pSpriteFrameTable->GetFrame(decoration->uSpriteID, v37 + Duration::fromTicks(v10));

    // error catching
    if (v11->spriteName == "null") assert(false);

    v30 = billboardFlagsForSprite(v11->flags, v9);

    if (render->AddBillboardIfVisible(v11->sprites[v9], v11->paletteId, pLevelDecorations[uDecorationID].vPosition, {v11->scale, v11->scale}, v30, Pid(OBJECT_Decoration, uDecorationID), uSectorID))
        ++uNumDecorationsDrawnThisFrame;
}

//----- (00407A1C) --------------------------------------------------------
bool Check_LineOfSight(const Vec3f &target, const Vec3f &from) {  // target from - true on clear
    int AngleToTarget = TrigLUT.atan2(from.x - target.x, from.y - target.y);
    bool LOS_Obscurred = false;
    bool LOS_Obscurred2 = false;
    bool LOS_ObscurredStr = false;

    if (uCurrentlyLoadedLevelType == LEVEL_INDOOR) {
        // check straight point to point
        LOS_ObscurredStr = Check_LOS_Obscurred_Indoors(target, from);

        if (LOS_ObscurredStr) {
            // offset 32 to side and check LOS
            Vec3f targetmod = target + Vec3f::fromPolar(32, AngleToTarget + TrigLUT.uIntegerHalfPi, 0);
            Vec3f frommod = from + Vec3f::fromPolar(32, AngleToTarget + TrigLUT.uIntegerHalfPi, 0);
            LOS_Obscurred2 = Check_LOS_Obscurred_Indoors(targetmod, frommod);

            if (LOS_Obscurred2) {
                // offset other side and repeat check
                targetmod = target + Vec3f::fromPolar(32, AngleToTarget - TrigLUT.uIntegerHalfPi, 0);
                frommod = from + Vec3f::fromPolar(32, AngleToTarget - TrigLUT.uIntegerHalfPi, 0);
                LOS_Obscurred = Check_LOS_Obscurred_Indoors(targetmod, frommod);
            }
        }
    } else if (uCurrentlyLoadedLevelType == LEVEL_OUTDOOR) {
        // TODO(pskelton): Need to add check against terrain
        // check straight point to point
        LOS_ObscurredStr = Check_LOS_Obscurred_Outdoors_Bmodels(target, from);

        if (LOS_ObscurredStr) {
            // offset 32 to side and check LOS
            Vec3f targetmod = target + Vec3f::fromPolar(32, AngleToTarget + TrigLUT.uIntegerHalfPi, 0);
            Vec3f frommod = from + Vec3f::fromPolar(32, AngleToTarget + TrigLUT.uIntegerHalfPi, 0);
            LOS_Obscurred2 = Check_LOS_Obscurred_Outdoors_Bmodels(targetmod, frommod);

            if (LOS_Obscurred2) {
                // offset other side and repeat check
                targetmod = target + Vec3f::fromPolar(32, AngleToTarget - TrigLUT.uIntegerHalfPi, 0);
                frommod = from + Vec3f::fromPolar(32, AngleToTarget - TrigLUT.uIntegerHalfPi, 0);
                LOS_Obscurred = Check_LOS_Obscurred_Outdoors_Bmodels(targetmod, frommod);
            }
        }
    }

    bool result = !LOS_Obscurred2 || !LOS_Obscurred || !LOS_ObscurredStr;
    return result;  // true if LOS clear
}

bool Check_LOS_Obscurred_Indoors(const Vec3f &target, const Vec3f &from) {  // true if obscurred
    Vec3f dir = from - target;
    float dist = dir.length();
    dir.normalize();

    BBoxf bbox = BBoxf::forPoints(from, target);

    for (int sectargetrflip = 0; sectargetrflip < 2; sectargetrflip++) {
        int SectargetrID = 0;
        if (sectargetrflip) {
            SectargetrID = pIndoor->GetSector(target);
        } else {
            SectargetrID = pIndoor->GetSector(from);
        }

        // loop over sector faces
        const BLVSector &sector = pIndoor->sectors[SectargetrID];
        for (uint16_t faceId : sector.faceIds) {
            BLVFace *face = &pIndoor->faces[faceId];
            if (face->isPortal() || face->Ethereal())
                continue;

            // dot product
            float dirDotNormal = dot(dir, face->facePlane.normal);
            bool FaceIsParallel = fuzzyIsNull(dirDotNormal);
            if (FaceIsParallel)
                continue;

            // skip further checks
            if (!bbox.intersects(face->boundingBox))
                continue;

            float NegFacePlaceDist = -face->facePlane.signedDistanceTo(target);
            // are we on same side of plane
            if (dirDotNormal <= 0) {
                if (NegFacePlaceDist > 0)
                    continue;
            } else {
                if (NegFacePlaceDist < 0)
                    continue;
            }

            // TODO(captainurist): what's going on in this check?
            if (std::abs(NegFacePlaceDist) / 16384.0f <= std::abs(dirDotNormal)) {
                float IntersectionDist = NegFacePlaceDist / dirDotNormal;
                // less than zero means intersection is behind target point
                // greater than dist means intersection is behind the caster
                if (IntersectionDist >= 0.0 && IntersectionDist <= dist) {
                    Vec3f pos = target + (IntersectionDist * dir);
                    if (face->Contains(pos, MODEL_INDOOR))
                        return true;
                }
            }
        }
    }

    return false;
}

bool Check_LOS_Obscurred_Outdoors_Bmodels(const Vec3f &target, const Vec3f &from) {  // true is obscurred
    Vec3f dir = from - target;
    float dist = dir.length();
    dir.normalize();

    BBoxf bbox = BBoxf::forPoints(from, target);

    for (BSPModel &model : pOutdoor->pBModels) {
        if (CalcDistPointToLine(target.x, target.y, from.x, from.y, model.position.x, model.position.y) <= model.boundingRadius + 128) {
            for (int faceId : model.faces) {
                BLVFace &face = pOutdoor->faces[faceId];
                if (face.Ethereal()) continue;

                float dirDotNormal = dot(dir, face.facePlane.normal);
                bool FaceIsParallel = fuzzyIsNull(dirDotNormal);
                if (FaceIsParallel)
                    continue;

                // bounds check
                if (!bbox.intersects(face.boundingBox))
                    continue;

                // point target plane distacne
                float NegFacePlaceDist = -face.facePlane.signedDistanceTo(target);

                // are we on same side of plane
                if (dirDotNormal <= 0) {
                    // angle obtuse - is target underneath plane
                    if (NegFacePlaceDist > 0)
                        continue;  // can never hit
                } else {
                    // angle acute - is target above plane
                    if (NegFacePlaceDist < 0)
                        continue;  // can never hit
                }

                if (std::abs(NegFacePlaceDist) / 16384.0f <= std::abs(dirDotNormal)) {
                    // calc how far along line interesction is
                    float IntersectionDist = NegFacePlaceDist /  dirDotNormal;
                    // less than zero means intersection is behind target point
                    // greater than dist means intersection is behind the caster
                    if (IntersectionDist >= 0.0 && IntersectionDist <= dist) {
                        Vec3f pos = target + IntersectionDist * dir;
                        if (face.Contains(pos, model.index)) {
                            return true;
                        }
                    }
                }
            }
        }
    }

    return false;
}

//----- (0046BDF1) --------------------------------------------------------
void BLV_UpdateUserInputAndOther() {
    BLV_ProcessPartyActions();
    BLV_UpdateActors();
    BLV_UpdateDoors();
}

/**
 * @offset 0x473272
 *
 * @param face                          Pressure plate the party steps onto.
 * @return                              Whether the party floats over the plate without setting it off. MM8 skips the
 *                                      plates that carry `FACE_TriggerByMonster` while any party member levitates.
 */
static bool levitatesOverPlate(const BLVFace &face) {
    return engine->gameTitle() == GameTitle::MM8 && (face.attributes & FACE_TriggerByMonster) && mm8::partyLevitates();
}

//----- (00472866) --------------------------------------------------------
void BLV_ProcessPartyActions() {  // could this be combined with odm process actions?
    const Vec3f previousPartyPosition = pParty->pos;
    const bool followingCarrier = engine->gameTitle() == GameTitle::MM8 && (pParty->uFlags & static_cast<PartyFlag>(0x800));
    mm8::followSpriteCarrier(); // Native472E8C..EBB: floor/sector queries consume the already-updated sprite position.
    int faceEvent = 0;

    bool party_running_flag = false;
    bool party_walking_flag = false;
    bool not_high_fall = false;
    bool on_water = false;
    bool bFeatherFall;

    int faceId = -1;
    const Vec3f collisionSphereCenter = pParty->pos + Vec3f(0, 0, pParty->radius);
    float floorZ = GetIndoorFloorZ(collisionSphereCenter, &pBLVRenderParams->uPartySectorID, &faceId);

    pParty->bFlying = false; // disable flight indoors

    if (floorZ == -30000 || faceId == -1) {
        floorZ = GetApproximateIndoorFloorZ(collisionSphereCenter, &pBLVRenderParams->uPartySectorID, &faceId);
        if (floorZ == -30000 || faceId == -1) {
            if (followingCarrier) {
                // Native472F86..472FAE returns to the retained pre-move pose and releases the failed carrier.
                pParty->pos = previousPartyPosition;
                pParty->uFallStartZ = previousPartyPosition.z;
                mm8::releaseSpriteCarrier(pParty);
                return;
            }
            assert(false);  // level built with errors
            return;
        }
    }

    int fall_start;
    if (pParty->FeatherFallActive() || (engine->gameTitle() != GameTitle::MM8 && pParty->wearsItem(ITEM_ARTIFACT_LADYS_ESCORT))
        || pParty->uFlags & (PARTY_FLAG_LANDING | PARTY_FLAG_JUMPING)) {
        fall_start = floorZ;
        bFeatherFall = true;
        pParty->uFallStartZ = floorZ;
    } else {
        bFeatherFall = false;
        fall_start = pParty->uFallStartZ;
    }

    const BLVFace &floorFace = pIndoor->faces[faceId];
    const float rampNormalZ = floorFace.facePlane.normal.z;
    const float floorNormalZ = std::max(rampNormalZ, 0.70767211914f); // Steeper faces are walls.
    const float rampLift = pParty->radius * (1 / floorNormalZ - 1); // A sphere resting on a slope stands this much higher.
    const bool isStanding = pParty->pos.z <= floorZ + 1 + rampLift;

    if (fall_start - pParty->pos.z > 512 && !bFeatherFall && isStanding) {  // fall damage
        if (pParty->uFlags & (PARTY_FLAG_LANDING | PARTY_FLAG_JUMPING)) {
            // flying was previously used to prevent fall damage from jump spell
            pParty->uFlags &= ~(PARTY_FLAG_LANDING | PARTY_FLAG_JUMPING);
        } else if (!engine->config->gameplay.NoIndoorFallDamage.value()) {
            pParty->giveFallDamage(pParty->uFallStartZ - pParty->pos.z);
        }
    }

    const bool onRamp = floorFace.polygonType == POLYGON_InBetweenFloorAndWall && rampNormalZ > 0;
    constexpr float groundSlopeNormalZ = 0.984807753f; // cos(10 degrees)
    float groundedZ = floorZ + 1;
    if (engine->config->gameplay.FixIndoorGroundSlope.value() && onRamp && rampNormalZ >= groundSlopeNormalZ) {
        const float groundClearance = closestdist + pParty->radius * (1 / groundSlopeNormalZ - 1);
        groundedZ = floorFace.zCalc.calculate(pParty->pos.x, pParty->pos.y) + groundClearance;
    }
    bool isAboveGround = pParty->pos.z > groundedZ;

    if (!isAboveGround) {
        if (engine->gameTitle() == GameTitle::MM8 && (pParty->uFlags & static_cast<PartyFlag>(0x800)))
            mm8::releaseSpriteCarrier(pParty); // Native47323D..250, before the pressure-plate branch.
        pParty->uFallStartZ = pParty->pos.z;
    } else if (pParty->pos.z <= floorZ + 32) {
        not_high_fall = true;
    }

    const float rampContactMargin = std::max(closestdist, rampNormalZ); // A vertical unit projected onto the face normal, or the collision backoff.
    const bool touchingRamp = engine->config->gameplay.FixIndoorRampPlates.value() && onRamp &&
        floorFace.facePlane.signedDistanceTo(collisionSphereCenter) <= pParty->radius + rampContactMargin;
    if (!isAboveGround || touchingRamp) {
        if (pParty->floor_face_id != -1 && pParty->floor_face_id != faceId && floorFace.Pressure_Plate() && !levitatesOverPlate(floorFace))
            faceEvent = floorFace.eventId;
        pParty->floor_face_id = faceId;
    }

    // party is on water?
    if (pIndoor->faces[faceId].isFluid())
        on_water = true;

    // Calculate rotation in ticks (1024 ticks per 180 degree).
    // TODO(captainurist): #time think about a better way to write this formula.
    int rotation =
        gameTimer->dt().ticks() * pParty->_yawRotationSpeed * TrigLUT.uIntegerPi / 180 / Duration::TICKS_PER_REALTIME_SECOND;

    pParty->velocity = Vec3f(0, 0, pParty->velocity.z);

    while (pPartyActionQueue->uNumActions) {
        switch (pPartyActionQueue->Next()) {
            case PARTY_TurnLeft:
                if (engine->config->settings.TurnSpeed.value() > 0) {
                    pParty->_viewYaw = TrigLUT.uDoublePiMask & (pParty->_viewYaw + (int) engine->config->settings.TurnSpeed.value());
                } else {
                    pParty->_viewYaw = TrigLUT.uDoublePiMask & (pParty->_viewYaw + static_cast<int>(rotation * fTurnSpeedMultiplier));
                }
                break;
            case PARTY_TurnRight:
                if (engine->config->settings.TurnSpeed.value() > 0) {
                    pParty->_viewYaw = TrigLUT.uDoublePiMask & (pParty->_viewYaw - (int) engine->config->settings.TurnSpeed.value());
                } else {
                    pParty->_viewYaw = TrigLUT.uDoublePiMask & (pParty->_viewYaw - static_cast<int>(rotation * fTurnSpeedMultiplier));
                }
                break;

            case PARTY_FastTurnLeft:
                if (engine->config->settings.TurnSpeed.value() > 0) {
                    pParty->_viewYaw = TrigLUT.uDoublePiMask & (pParty->_viewYaw + (int) engine->config->settings.TurnSpeed.value());
                } else {
                    pParty->_viewYaw = TrigLUT.uDoublePiMask & (pParty->_viewYaw + static_cast<int>(2.0f * rotation * fTurnSpeedMultiplier));
                }
                break;

            case PARTY_FastTurnRight:
                if (engine->config->settings.TurnSpeed.value() > 0) {
                    pParty->_viewYaw = TrigLUT.uDoublePiMask & (pParty->_viewYaw - (int) engine->config->settings.TurnSpeed.value());
                } else {
                    pParty->_viewYaw = TrigLUT.uDoublePiMask & (pParty->_viewYaw - static_cast<int>(2.0f * rotation * fTurnSpeedMultiplier));
                }
                break;

            case PARTY_StrafeLeft:
                pParty->velocity.x -= TrigLUT.sin(pParty->_viewYaw) * pParty->walkSpeed * fWalkSpeedMultiplier / 2;
                pParty->velocity.y += TrigLUT.cos(pParty->_viewYaw) * pParty->walkSpeed * fWalkSpeedMultiplier / 2;
                party_walking_flag = true;
                break;

            case PARTY_StrafeRight:
                pParty->velocity.y -= TrigLUT.cos(pParty->_viewYaw) * pParty->walkSpeed * fWalkSpeedMultiplier / 2;
                pParty->velocity.x += TrigLUT.sin(pParty->_viewYaw) * pParty->walkSpeed * fWalkSpeedMultiplier / 2;
                party_walking_flag = true;
                break;

            case PARTY_WalkForward:
                pParty->velocity.x += TrigLUT.cos(pParty->_viewYaw) * pParty->walkSpeed * fWalkSpeedMultiplier;
                pParty->velocity.y += TrigLUT.sin(pParty->_viewYaw) * pParty->walkSpeed * fWalkSpeedMultiplier;
                party_walking_flag = true;
                break;

            case PARTY_WalkBackward:
                pParty->velocity.x -= TrigLUT.cos(pParty->_viewYaw) * pParty->walkSpeed * fBackwardWalkSpeedMultiplier;
                pParty->velocity.y -= TrigLUT.sin(pParty->_viewYaw) * pParty->walkSpeed * fBackwardWalkSpeedMultiplier;
                party_walking_flag = true;
                break;

            case PARTY_RunForward:
                pParty->velocity.x += TrigLUT.cos(pParty->_viewYaw) * 2 * pParty->walkSpeed * fWalkSpeedMultiplier;
                pParty->velocity.y += TrigLUT.sin(pParty->_viewYaw) * 2 * pParty->walkSpeed * fWalkSpeedMultiplier;
                party_running_flag = true;
                pParty->_ranSinceRecovery = true;
                break;

            case PARTY_RunBackward:
                pParty->velocity.x -= TrigLUT.cos(pParty->_viewYaw) * pParty->walkSpeed * fBackwardWalkSpeedMultiplier;
                pParty->velocity.y -= TrigLUT.sin(pParty->_viewYaw) * pParty->walkSpeed * fBackwardWalkSpeedMultiplier;
                party_walking_flag = true;
                break;

            case PARTY_LookUp:
                pParty->_viewPitch += engine->config->settings.VerticalTurnSpeed.value();
                if (pParty->_viewPitch > 128)
                    pParty->_viewPitch = 128;
                if (pParty->hasActiveCharacter())
                    pParty->activeCharacter().playReaction(SPEECH_LOOK_UP);
                break;

            case PARTY_LookDown:
                pParty->_viewPitch -= engine->config->settings.VerticalTurnSpeed.value();
                if (pParty->_viewPitch < -128)
                    pParty->_viewPitch = -128;
                if (pParty->hasActiveCharacter())
                    pParty->activeCharacter().playReaction(SPEECH_LOOK_DOWN);
                break;

            case PARTY_CenterView:
                pParty->_viewPitch = 0;
                break;

            case PARTY_Jump:
                if ((!isAboveGround || pParty->pos.z <= floorZ + 6 && pParty->velocity.z <= 0) && pParty->jump_strength) {
                    isAboveGround = true;
                    pParty->velocity.z += pParty->jump_strength * 96;
                }
                break;
            default:
                break;
        }
    }

    pParty->velocity.z += -2.0f * gameTimer->dt().ticks() * GetGravityStrength();

    if (isAboveGround) {
        if (pParty->velocity.z < -500 && !bFeatherFall && pParty->pos.z - floorZ > 1000) {
            for (Character &character : pParty->pCharacters) {
                if (!character.hasPersonalFeatherFall() &&
                    character.CanAct()) {  // was 8
                    character.playReaction(SPEECH_FALLING);
                }
            }
        }
    }

    if (isStanding || pParty->velocity.z > 0)
        pParty->uFallStartZ = pParty->pos.z;

    // If party movement delta is lower then this number then the party remains stationary.
    int64_t elapsed_time_bounded = std::min(gameTimer->dt().ticks(), static_cast<std::int64_t>(10000));
    int min_party_move_delta_sqr = 400 * elapsed_time_bounded * elapsed_time_bounded / 8;

    if (pParty->velocity.xy().lengthSqr() < min_party_move_delta_sqr) {
        pParty->velocity.x = 0;
        pParty->velocity.y = 0;
    }

    Vec3f oldPos = pParty->pos;
    Vec3f savedspeed = pParty->velocity;

    int wallPlateEvent = 0;
    // horizontal
    pParty->velocity.z = 0;
    ProcessPartyCollisionsBLV(pBLVRenderParams->uPartySectorID, min_party_move_delta_sqr, &faceId, &wallPlateEvent);
    // vertical -  only when horizonal motion hasnt caused height gain
    if (pParty->pos.z <= oldPos.z) {
        pParty->velocity = Vec3f(0, 0, savedspeed.z);
        ProcessPartyCollisionsBLV(pBLVRenderParams->uPartySectorID, min_party_move_delta_sqr, &faceId, &wallPlateEvent);
    }

    // walking / running sounds ------------------------
    if (engine->config->settings.WalkSound.value()) {
        bool canStartNewSound = !pAudioPlayer->isWalkingSoundPlays();

        // Start sound processing only when actual movement is performed to avoid stopping sounds on high FPS
        if (gameTimer->dt()) {
            // TODO(Nik-RE-dev): use calculated velocity of party and walk/run flags instead of delta
            int walkDelta = (oldPos - pParty->pos).length();

            if (walkDelta < 2) {
                // mute the walking sound when stopping
                pAudioPlayer->stopWalkingSounds();
            } else {
                // Delta limits for running/walking has been changed. Previously:
                // - for run limit was >= 16
                // - for walk limit was >= 8
                // - stop sound if delta < 8
                if (!isAboveGround || not_high_fall) {
                    SoundId sound = SOUND_Invalid;
                    if (party_running_flag) {
                        if (walkDelta >= 4) {
                            if (on_water) {
                                sound = SOUND_RunWaterIndoor;
                            } else if (pIndoor->faces[faceId].attributes & FACE_INDOOR_CARPET) {
                                sound = SOUND_RunCarpet;
                            } else {
                                // TODO(Nik-RE-dev): need to probe surface
                                sound = SOUND_RunWood;
                            }
                        }
                    } else if (party_walking_flag) {
                        if (walkDelta >= 2) {
                            if (on_water) {
                                sound = SOUND_WalkWaterIndoor;
                            } else if (pIndoor->faces[faceId].attributes & FACE_INDOOR_CARPET) {
                                sound = SOUND_WalkCarpet;
                            } else {
                                // TODO(Nik-RE-dev): need to probe surface
                                sound = SOUND_WalkWood;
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
    //-------------------------------------------------------------

    if (!isAboveGround || not_high_fall) {
        pParty->setAirborne(false);
    } else {
        pParty->setAirborne(true);
    }

    pParty->uFlags &= ~(PARTY_FLAG_BURNING | PARTY_FLAG_WATER_DAMAGE);

    if (faceId >= 0) // TODO(pskelton): investigate why this happens
        if (!isAboveGround && pIndoor->faces[faceId].attributes & FACE_IsLava)
            pParty->uFlags |= PARTY_FLAG_BURNING;

    if (wallPlateEvent && (engine->gameTitle() == GameTitle::MM6 || engine->gameTitle() == GameTitle::MM7))
        faceEvent = wallPlateEvent;

    if (faceEvent) {
        const Vec3f beforeEvent = pParty->pos;
        runEvent(EvtContext(EVT_SOURCE_MAP, faceEvent));
        if (engine->gameTitle() == GameTitle::MM8 && (pParty->uFlags & static_cast<PartyFlag>(0x800)) && pParty->pos != beforeEvent)
            mm8::releaseSpriteCarrier(pParty);
    }
    mm8::followSpriteCarrier();
}

//----- (004088E9) --------------------------------------------------------
int CalcDistPointToLine(int x1, int y1, int x2, int y2, int x3, int y3) {
    // calculates distance from point x3y3 to line x1y1->x2y2

    signed int result;
    result = Vec2i(x2 - x1, y2 - y1).length();

    // orthogonal projection from line to point
    if (result)
        result = std::abs(((x2 - x1) * (y1 - y3) - (y2 - y1) * (x1 - x3)) / result);

    return result;
}

//----- (0045063B) --------------------------------------------------------
int SpawnEncounterMonsters(MapData *mapData, int enc_index) {
    // creates random spawn point for encounter
    bool failed_point = false;
    float angle_from_party;
    int dist_from_party;
    SpawnPoint enc_spawn_point;
    unsigned loop_cnt = 0;

    //// why check this ??
    // if (!uNumActors) return 0;
    if (engine->gameTitle() == GameTitle::MM6 && !mm6::restEncounterCanSpawn(pActors))
        return 0;
    const bool isMM8 = engine->gameTitle() == GameTitle::MM8;
    if (isMM8 && !std::ranges::any_of(pActors, [](const Actor &actor) {
        // MM8-Rel.exe 0x44F102 keeps these native family exclusions and checks CanAct before placement RNG.
        const int family = (std::to_underlying(actor.monsterInfo.id) - 1) / 3;
        return family != 40 && family != 41 && family != 44 && actor.CanAct();
    })) {
        return 0;
    }

    if (uCurrentlyLoadedLevelType == LEVEL_OUTDOOR) {
        int dist_y;
        int dist_x;
        bool bInWater = false;
        int floorFaceId = -1;

        // 100 attempts to make a usuable spawn point
        for (; loop_cnt < 100; ++loop_cnt) {
            // random x,y at distance from party
            dist_from_party = grng->random(1024) + 512;
            angle_from_party = (grng->random(TrigLUT.uIntegerDoublePi) * 2 * M_PI) / TrigLUT.uIntegerDoublePi;
            enc_spawn_point.position.x = pParty->pos.x + std::cos(angle_from_party) * dist_from_party;
            enc_spawn_point.position.y = pParty->pos.y + std::sin(angle_from_party) * dist_from_party;
            enc_spawn_point.position.z = pParty->pos.z;
            enc_spawn_point.type = OBJECT_Actor;
            enc_spawn_point.monsterIndex = enc_index;

            // get proposed floor level
            enc_spawn_point.position.z = ODM_GetFloorLevel(enc_spawn_point.position, &bInWater, &floorFaceId);

            // MM8 rejects water and model bounds, then retries. Other titles retain their existing placement policy.
            if (isMM8 && bInWater)
                continue;
            bool inModel = false;
            for (BSPModel &model : pOutdoor->pBModels) {
                dist_y = enc_spawn_point.position.y - model.boundingCenter.y;
                dist_x = enc_spawn_point.position.x - model.boundingCenter.x;
                const float distance = isMM8 ? Vec3i(dist_x, dist_y, 0).octagonalLength() : Vec2i(dist_x, dist_y).length();
                if (distance < model.boundingRadius + 256) {
                    inModel = true;
                    break;
                }
            }

            // break loop if point sucessful
            if (isMM8 ? !inModel : inModel) {
                break;
            }
        }
        failed_point = loop_cnt == 100;
    } else if (uCurrentlyLoadedLevelType == LEVEL_INDOOR) {
        int party_sectorID = pBLVRenderParams->uPartySectorID;
        int mon_sectorID;
        int indoor_floor_level;

        // 100 attempts to make a usuable spawn point
        for (loop_cnt = 0; loop_cnt < 100; ++loop_cnt) {
            // random x,y at distance from party
            dist_from_party = grng->random(512) + 256;
            angle_from_party = (grng->random(TrigLUT.uIntegerDoublePi) * 2 * M_PI) / TrigLUT.uIntegerDoublePi;
            enc_spawn_point.position.x = pParty->pos.x + std::cos(angle_from_party) * dist_from_party;
            enc_spawn_point.position.y = pParty->pos.y + std::sin(angle_from_party) * dist_from_party;
            enc_spawn_point.position.z = pParty->pos.z;
            enc_spawn_point.type = OBJECT_Actor;
            enc_spawn_point.monsterIndex = enc_index;

            // get proposed sector
            mon_sectorID = pIndoor->GetSector(enc_spawn_point.position);
            if (mon_sectorID == party_sectorID) {
                // check proposed floor level
                indoor_floor_level = BLV_GetFloorLevel(enc_spawn_point.position, mon_sectorID);
                enc_spawn_point.position.z = indoor_floor_level;
                if (indoor_floor_level != -30000) {
                    // break if spanwn point is okay
                    if (std::abs(indoor_floor_level - pParty->pos.z) <= 1024) break;
                }
            }
        }
        failed_point = loop_cnt == 100;
    }

    if (failed_point) {
        return false;
    } else {
        SpawnEncounter(mapData, &enc_spawn_point, 0, 0, 1);
    }

    return enc_index;
}

//----- (00450521) --------------------------------------------------------
int DropTreasureAt(ItemTreasureLevel trs_level, RandomItemType trs_type, Vec3f pos, uint16_t facing) {
    SpriteObject a1;
    pItemTable->generateItem(trs_level, trs_type, &a1.containing_item);
    a1.spriteId = pItemTable->items[a1.containing_item.itemId].spriteId;
    a1.uObjectDescID = pObjectTable->ObjectIDByItemID(a1.spriteId);
    a1.vPosition = pos;
    a1.uFacing = facing;
    a1.uAttributes = 0;
    a1.uSectorID = pIndoor->GetSector(a1.vPosition);
    a1.timeSinceCreated = 0_ticks;
    return a1.Create(0, 0, 0, 0);
}

/**
 * @param mapData                       Map of the spawn point.
 * @param spawn                         Item spawn point.
 * @return                              Treasure levels that the spawn point's roll picks from.
 */
static Segment<ItemTreasureLevel> randomTreasureLevels(const MapData &mapData, const SpawnPoint &spawn) {
    switch (engine->gameTitle()) {
    case GameTitle::MM6:
        if (const auto range = mm6::chestTreasureLevelRangeForMarker(-std::to_underlying(spawn.treasureLevel), mapData.mapTreasureLevel))
            return *range;
        throw Exception("MM6 spawn point treasure level {} is outside the original table", std::to_underlying(spawn.treasureLevel));
    case GameTitle::MM8: {
        // GOG44EA87..44EABF shares the native chest range table, including level7 on map levels0/1.
        const auto range = mm8::chestTreasureRange(-std::to_underlying(spawn.treasureLevel), std::to_underlying(mapData.mapTreasureLevel));
        return {static_cast<ItemTreasureLevel>(range.front()), static_cast<ItemTreasureLevel>(range.back())};
    }
    case GameTitle::MM7:
        break;
    }
    return RemapTreasureLevel(spawn.treasureLevel, mapData.mapTreasureLevel);
}

bool isArtifactSpawn(const MapData &mapData, const SpawnPoint &spawn) {
    return spawn.type == OBJECT_Sprite && randomTreasureLevels(mapData, spawn).front() == ITEM_TREASURE_LEVEL_7;
}

void SpawnRandomTreasure(MapData *mapData, SpawnPoint *spawn) {
    assert(spawn->type == OBJECT_Sprite);
    if (engine->gameTitle() == GameTitle::MM6) {
        mm6::spawnRandomTreasure(mapData->mapTreasureLevel, *spawn);
        return;
    }

    SpriteObject spawnedObject;
    spawnedObject.containing_item.Reset();

    int typeRandom = grng->random(100);
    ItemTreasureLevel levelRandom = grng->randomSample(randomTreasureLevels(*mapData, *spawn));
    if (levelRandom != ITEM_TREASURE_LEVEL_7) {
        // TODO(pskelton): configurable thresholds for treasure
        // [0, 20) -- nothing
        // [20, 60) -- gold
        // [60, 100) -- item

        if (typeRandom < 20)
            return;

        if (typeRandom >= 60) {
            DropTreasureAt(levelRandom, grng->randomSample(allSpawnableRandomItemTypes()), spawn->position, 0);
            return;
        }

        spawnedObject.containing_item.generateGold(spawn->treasureLevel);
        spawnedObject.spriteId = pItemTable->items[spawnedObject.containing_item.itemId].spriteId;
        spawnedObject.uObjectDescID = pObjectTable->ObjectIDByItemID(spawnedObject.spriteId);
    } else {
        if (!spawnedObject.containing_item.GenerateArtifact())
            return;
        spawnedObject.spriteId = pItemTable->items[spawnedObject.containing_item.itemId].spriteId;
        spawnedObject.uObjectDescID = pObjectTable->ObjectIDByItemID(spawnedObject.spriteId);
        // Native MM8 keeps the generated item at44EC0B through sprite publication at44EC8F.
        if (engine->gameTitle() != GameTitle::MM7 && engine->gameTitle() != GameTitle::MM8)
            spawnedObject.containing_item.Reset();
    }

    spawnedObject.uAttributes = 0;
    spawnedObject.uFacing = 0;
    spawnedObject.vPosition = spawn->position;
    spawnedObject.spell_skill = MASTERY_NONE;
    spawnedObject.spell_level = 0;
    spawnedObject.uSpellID = SPELL_NONE;
    spawnedObject.spell_target_pid = Pid();
    spawnedObject.spell_caster_pid = Pid();
    spawnedObject.timeSinceCreated = 0_ticks;
    spawnedObject.uSectorID = pIndoor->GetSector(spawn->position);
    spawnedObject.Create(0, 0, 0, 0);
}

//----- (0043F515) --------------------------------------------------------
void FindBillboardsLightLevels_BLV() {
    for (unsigned i = 0; i < uNumBillboardsToDraw; ++i) {
        if (pBillboardRenderList[i].flags & BILLBOARD_LIT ||
            uCurrentlyLoadedLevelType == LEVEL_INDOOR &&
                !pBillboardRenderList[i].uIndoorSectorID) {
            pBillboardRenderList[i].dimming_level = 0;
        } else {
            pBillboardRenderList[i].dimming_level =
                _43F55F_get_billboard_light_level(&pBillboardRenderList[i], -1);
        }
    }
}

float GetIndoorFloorZ(const Vec3f &pos, int *pSectorID, int *pFaceID) {
    if (*pSectorID != 0) {
        int result = BLV_GetFloorLevel(pos, *pSectorID, pFaceID);
        if (result != -30000 && result != -29000 && result <= pos.z + 50)
            return result;
    }

    *pSectorID = pIndoor->GetSector(pos);
    if (*pSectorID == 0) {
        if (pFaceID)
            *pFaceID = -1;
        return -30000;
    }

    return BLV_GetFloorLevel(pos, *pSectorID, pFaceID);
}

//----- (0047272C) --------------------------------------------------------
float GetApproximateIndoorFloorZ(const Vec3f &pos, int *pSectorID, int *pFaceID) {
    std::array<Vec3f, 5> attempts = {{
        pos + Vec3f(-2, 0, 40),
        pos + Vec3f(2, 0, 40),
        pos + Vec3f(0, -2, 40),
        pos + Vec3f(0, 2, 40),
        pos + Vec3f(0, 0, 140)
    }};

    float result = -30000;
    for (const Vec3f &attempt : attempts) {
        *pSectorID = 0; // Make sure GetIndoorFloorZ recalculates sector id from provided coordinates.
        result = GetIndoorFloorZ(attempt, pSectorID, pFaceID);
        if (result != -30000)
            return result;
    }
    return result; // Return the last result anyway.
}

