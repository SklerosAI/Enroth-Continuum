#include "CompositeSnapshots.h"

#include <string>
#include <deque>
#include <algorithm>
#include <cassert>
#include <numeric>
#include <optional>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

#include "MM8ChestSnapshot.h"

#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/OutdoorTileProjection.h"
#include "Engine/Graphics/MM8OutdoorTiles.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Tables/DecorationTable.h"
#include "Engine/Graphics/Overlays.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Engine.h"
#include "Engine/Party.h"
#include "Engine/SaveLoad.h"
#include "Engine/Data/TileEnumFunctions.h"
#include "Engine/Tables/TileTable.h"


#include "Library/Snapshots/CommonSnapshots.h"
#include "Library/Lod/LodWriter.h"
#include "Library/Lod/LodReader.h"
#include "Library/Lod/LodEnums.h"
#include "Library/Image/Pcx.h"

#include "Utility/Exception.h"
#include "Utility/Memory/MemSet.h"
#include "Utility/Streams/BlobOutputStream.h"

#include "Engine/Graphics/Image.h"

template<class Face>
static void dropDuplicateFaceVertices(Face *face) {
    auto copyVertex = [&](int src, int dst) {
        face->vertexIds[dst] = face->vertexIds[src];
        face->textureUs[dst] = face->textureUs[src];
        face->textureVs[dst] = face->textureVs[src];
    };

    // First pass - collapse everything that doesn't wrap around.
    int writeIdx = 0;
    for (int readIdx = 0; readIdx < face->vertexIds.size(); readIdx++) {
        if (writeIdx > 0 && face->vertexIds[readIdx] == face->vertexIds[writeIdx - 1])
            continue; // AA -> A.
        if (writeIdx > 1 && face->vertexIds[readIdx] == face->vertexIds[writeIdx - 2]) {
            writeIdx--;
            continue; // ABA -> A.
        }
        if (readIdx != writeIdx)
            copyVertex(readIdx, writeIdx);
        writeIdx++;
    }

    // Second pass - collapse sequences that wrap around.
    int l = 0;
    int r = writeIdx - 1;
    while (l < r) {
        if (face->vertexIds[l] == face->vertexIds[r]) {
            r--; // A***A -> A***.
        } else if (r - l > 1 && face->vertexIds[l] == face->vertexIds[r - 1]) {
            r -= 2; // A***AB -> A***.
        } else if (r - l > 1 && face->vertexIds[l + 1] == face->vertexIds[r]) {
            l += 2; // BA***A -> ***A.
        } else {
            break; // No new sequences to collapse.
        }
    }

    // Final pass - shift if needed.
    if (l != 0) {
        for (int i = l; i <= r; i++)
            copyVertex(i, i - l);
    }

    const int numVertices = r - l + 1;

    face->vertexIds.resize(numVertices);
    face->textureUs.resize(numVertices);
    face->textureVs.resize(numVertices);
}

/**
 * @param face                          Face to compute the normal of.
 * @param vertices                      Vertex positions, indexed by `face.vertexIds`.
 * @return                              Unit normal of the face, or `std::nullopt` if the face has no area.
 */
template<class Face>
static std::optional<Vec3f> faceNormal(const Face &face, std::span<const Vec3f> vertices) {
    // Compute the normal from the first non-degenerate edge pair.
    Vec3f normal;
    for (int i = 0; i < face.vertexIds.size(); i++) {
        Vec3f dir1 = vertices[face.vertexIds[(i + 1) % face.vertexIds.size()]] - vertices[face.vertexIds[i]];
        Vec3f dir2 = vertices[face.vertexIds[(i + 2) % face.vertexIds.size()]] - vertices[face.vertexIds[(i + 1) % face.vertexIds.size()]];
        normal = cross(dir1, dir2);
        if (normal.lengthSqr() > 1e-12f)
            break;
    }

    if (normal.lengthSqr() <= 1e-12f)
        return std::nullopt;

    // TODO(captainurist): just use Newell's method for everything & retrace.
    // For non-planar polygons a single edge pair can give a wrong normal. Check against the Newell's method
    // normal (sum of all cross products) and use it instead if the two disagree.
    Vec3f sumNormal;
    for (int i = 0; i < face.vertexIds.size(); i++) {
        Vec3f dir1 = vertices[face.vertexIds[(i + 1) % face.vertexIds.size()]] - vertices[face.vertexIds[i]];
        Vec3f dir2 = vertices[face.vertexIds[(i + 2) % face.vertexIds.size()]] - vertices[face.vertexIds[(i + 1) % face.vertexIds.size()]];
        sumNormal += cross(dir1, dir2);
    }
    if (dot(normal, sumNormal) <= 0)
        normal = sumNormal;

    return normal / normal.length();
}

/**
 * Recomputes the plane of a face from its vertices, and collapses the face to two vertices if it has no area.
 *
 * @param face                          Face to repair.
 * @param vertices                      Vertex positions, indexed by `face->vertexIds`.
 * @param closedVertices                Vertex positions with every door closed, empty for outdoor models, which
 *                                      have no doors. A face with no area in `vertices` but some here is stretched
 *                                      by a door, and takes its normal from here instead of being collapsed.
 */
template<class Face>
static void repairFaceNormal(Face *face, std::span<const Vec3f> vertices, std::span<const Vec3f> closedVertices) {
    if (face->vertexIds.size() < 3)
        return;

    std::optional<Vec3f> normal = faceNormal(*face, vertices);
    if (!normal && !closedVertices.empty())
        normal = faceNormal(*face, closedVertices);

    if (!normal) {
        // TODO(captainurist): drop such faces instead, ids are referenced from sectors, doors, the bsp tree and saves.
        face->vertexIds.resize(2);
        face->textureUs.resize(2);
        face->textureVs.resize(2);
        return;
    }

    face->facePlane.normal = *normal;
    face->facePlane.dist = -dot(face->facePlane.normal, vertices[face->vertexIds[0]]);
    face->zCalc.init(face->facePlane);
}

void reconstruct(const IndoorLocation_MM7 &src, IndoorLocation *dst) {
    reconstruct(src.vertices, &dst->vertices);
    reconstruct(src.faces, &dst->faces);

    // reconstruct temp face data locally and insert into faces
    std::vector<int16_t> faceData;
    reconstruct(src.faceData, &faceData);

    for (size_t i = 0, j = 0; i < dst->faces.size(); ++i) {
        const int vertexCount = src.faces[i].numVertices;
        BLVFace *pFace = &dst->faces[i];

        pFace->vertexIds.assign(faceData.data() + j, faceData.data() + j + vertexCount);
        j += vertexCount + 1; // +1 to skip closing vertex in source data.

        // Skipping pXInterceptDisplacements.
        j += vertexCount + 1;

        // Skipping pYInterceptDisplacements.
        j += vertexCount + 1;

        // Skipping pZInterceptDisplacements.
        j += vertexCount + 1;

        pFace->textureUs = std::vector<int16_t>(faceData.data() + j, faceData.data() + j + vertexCount);
        j += vertexCount + 1;

        pFace->textureVs = std::vector<int16_t>(faceData.data() + j, faceData.data() + j + vertexCount);
        j += vertexCount + 1;

        if (j > faceData.size())
            throw Exception("BLV face data overflow: offset {} exceeds size {}", j, faceData.size());
    }

    for (BLVFace &face : dst->faces)
        dropDuplicateFaceVertices(&face);

    for (size_t i = 0; i < dst->faces.size(); ++i) {
        BLVFace *pFace = &dst->faces[i];

        std::string texName;
        reconstruct(src.faceTextures[i], &texName);
        pFace->SetTexture(texName);
    }

    // Reconstruct temp face extras locally and insert into faces
    std::vector<BLVFaceExtra> faceExtras;
    reconstruct(src.faceExtras, &faceExtras);

    std::string textureName;
    for (unsigned i = 0; i < faceExtras.size(); ++i) {
        reconstruct(src.faceExtraTextures[i], &textureName);

        if (textureName.empty()) {
            faceExtras[i].additionalBitmapId = -1;
        } else {
            faceExtras[i].additionalBitmapId = -1; //pBitmaps_LOD->loadTexture(textureName); // TODO(captainurist): unused for some reason.
        }
    }

    for (size_t i = 0; i < dst->faces.size(); ++i) {
        BLVFace *pFace = &dst->faces[i];
        BLVFaceExtra *pFaceExtra = &faceExtras[src.faces[i].faceExtraId];
        pFace->faceId = pFaceExtra->faceId;
        pFace->additionalBitmapId = pFaceExtra->additionalBitmapId;
        pFace->textureDeltaU = pFaceExtra->textureDeltaU;
        pFace->textureDeltaV = pFaceExtra->textureDeltaV;
        pFace->cogNumber = pFaceExtra->cogNumber;
        pFace->eventId = pFaceExtra->eventId;

        if (pFace->eventId) {
            if (pFace->HasEventHint()) {
                pFace->attributes |= FACE_EVENT_IS_HINT;
            } else {
                pFace->attributes &= ~FACE_EVENT_IS_HINT;
            }
        }
    }

    reconstruct(src.sectors, &dst->sectors);
    reconstruct(src.sectorData, &dst->sectorData);

    for (size_t i = 0, j = 0; i < dst->sectors.size(); ++i) {
        BLVSector *dstSector = &dst->sectors[i];
        const BLVSector_MM7 &srcSector = src.sectors[i];

        dstSector->floorIds = std::span(dst->sectorData.data() + j, srcSector.numFloors);
        j += srcSector.numFloors;

        dstSector->wallIds = std::span(dst->sectorData.data() + j, srcSector.numWalls);
        j += srcSector.numWalls;

        dstSector->ceilingIds = std::span(dst->sectorData.data() + j, srcSector.numCeilings);
        j += srcSector.numCeilings;

        j += srcSector.numFluids; // Fluids not used in OE, skip.

        dstSector->portalIds = std::span(dst->sectorData.data() + j, srcSector.numPortals);
        j += srcSector.numPortals;

        dstSector->faceIds = std::span(dst->sectorData.data() + j, srcSector.numFaces);
        dstSector->nonBspFaceIds = dstSector->faceIds.subspan(0, srcSector.numNonBspFaces);
        j += srcSector.numFaces;

        j += srcSector.numCogs; // Cogs not used in OE, skip.

        dstSector->decorationIds = std::span(dst->sectorData.data() + j, srcSector.numDecorations);
        j += srcSector.numDecorations;

        j += srcSector.numMarkers; // Markers not used in OE, skip.

        if (j > dst->sectorData.size())
            throw Exception("BLV sector data overflow: offset {} exceeds size {}", j, dst->sectorData.size());
    }

    reconstruct(src.sectorLightData, &dst->sectorLightData);

    for (size_t i = 0, j = 0; i < dst->sectors.size(); ++i) {
        BLVSector *dstSector = &dst->sectors[i];
        const BLVSector_MM7 &srcSector = src.sectors[i];

        dstSector->lightIds = std::span(dst->sectorLightData.data() + j, srcSector.numLights);
        j += srcSector.numLights;

        if (j > dst->sectorLightData.size())
            throw Exception("BLV sector light data overflow: offset {} exceeds size {}", j, dst->sectorLightData.size());
    }

    reconstruct(src.decorations, &pLevelDecorations);

    std::string decorationName;
    for (size_t i = 0; i < pLevelDecorations.size(); ++i) {
        reconstruct(src.decorationNames[i], &decorationName);
        pLevelDecorations[i].uDecorationDescID = pDecorationTable->decorationId(decorationName);
    }

    reconstruct(src.lights, &dst->lights);
    reconstruct(src.bspNodes, &dst->nodes);
    reconstruct(src.spawnPoints, &dst->pSpawnPoints);
    reconstruct(src.mapOutlines, &dst->mapOutlines);
}

void deserialize(InputStream &src, IndoorLocation_MM7 *dst) {
    deserialize(src, &dst->header);
    deserialize(src, &dst->vertices);
    deserialize(src, &dst->faces);
    deserialize(src, &dst->faceData, tags::presized(dst->header.faceDataSizeBytes / sizeof(uint16_t)));
    deserialize(src, &dst->faceTextures, tags::presized(dst->faces.size()));
    deserialize(src, &dst->faceExtras);
    deserialize(src, &dst->faceExtraTextures, tags::presized(dst->faceExtras.size()));
    deserialize(src, &dst->sectors);
    deserialize(src, &dst->sectorData, tags::presized(dst->header.sectorDataSizeBytes / sizeof(uint16_t)));
    deserialize(src, &dst->sectorLightData, tags::presized(dst->header.sectorLightDataSizeBytes / sizeof(uint16_t)));
    deserialize(src, &dst->doorCount);
    deserialize(src, &dst->decorations);
    deserialize(src, &dst->decorationNames, tags::presized(dst->decorations.size()));
    deserialize(src, &dst->lights);
    deserialize(src, &dst->bspNodes);
    deserialize(src, &dst->spawnPoints);
    deserialize(src, &dst->mapOutlines);
}

void reconstruct(const IndoorLocation_MM8 &src, IndoorLocation *dst) {
    reconstruct(static_cast<const IndoorLocation_MM7 &>(src), dst);
    for (size_t i = 0; i < dst->lights.size(); i++)
        dst->lights[i].group = src.lightGroups[i];
}

void deserialize(InputStream &src, IndoorLocation_MM8 *dst) {
    std::vector<BLVSector_MM8> sectors;
    std::vector<BLVLight_MM8> lights;

    deserialize(src, &dst->header);
    deserialize(src, &dst->vertices);
    deserialize(src, &dst->faces);
    deserialize(src, &dst->faceData, tags::presized(dst->header.faceDataSizeBytes / sizeof(uint16_t)));
    deserialize(src, &dst->faceTextures, tags::presized(dst->faces.size()));
    deserialize(src, &dst->faceExtras);
    deserialize(src, &dst->faceExtraTextures, tags::presized(dst->faceExtras.size()));
    deserialize(src, &sectors);
    deserialize(src, &dst->sectorData, tags::presized(dst->header.sectorDataSizeBytes / sizeof(uint16_t)));
    deserialize(src, &dst->sectorLightData, tags::presized(dst->header.sectorLightDataSizeBytes / sizeof(uint16_t)));
    deserialize(src, &dst->doorCount);
    deserialize(src, &dst->decorations);
    deserialize(src, &dst->decorationNames, tags::presized(dst->decorations.size()));
    deserialize(src, &lights);
    deserialize(src, &dst->bspNodes);
    deserialize(src, &dst->spawnPoints);
    deserialize(src, &dst->mapOutlines);

    dst->sectors.resize(sectors.size());
    for (size_t i = 0; i < sectors.size(); i++)
        reconstruct(sectors[i], &dst->sectors[i]);
    dst->lights.assign(lights.begin(), lights.end());
    dst->lightGroups.clear();
    for (const BLVLight_MM8 &light : lights)
        dst->lightGroups.push_back(light.group);
}

struct MM8StagedMapEntities {
    std::deque<Actor> actors;
    std::vector<SpriteObject> sprites;
    std::vector<Chest> chests;
    std::vector<uint8_t> notes;
    mm8::MapTimerTail timerTail = {};
};

static Sizei mm8ChestSize(unsigned int type, std::span<const Sizei> sizes) {
    if (type >= sizes.size())
        throw Exception("MM8 chest type {} has no explicit native geometry", type);
    const Sizei size = sizes[type];
    if (size.w < 1 || size.h < 1 || size.w > 140 || size.h > 140 || size.w > 140 / size.h)
        throw Exception("MM8 chest geometry exceeds the native matrix");
    return size;
}

static std::optional<int32_t> mm8SpriteOwnerAt(std::span<const std::optional<int32_t>> owners, size_t index) {
    return owners.empty() ? std::nullopt : owners[index];
}

static void validateMM8SpriteOwners(std::span<const SpriteObject_MM7> sprites, std::span<const std::optional<int32_t>> owners) {
    if (!owners.empty() && owners.size() != sprites.size())
        throw Exception("MM8 sprite spell provenance count differs from the sprite count");
    for (size_t i = 0; i < sprites.size(); i++) {
        SpriteObject_MM8 checked;
        snapshot(sprites[i], mm8SpriteOwnerAt(owners, i), &checked);
    }
}

static std::vector<SpriteObject_MM8> nativeMM8Sprites(std::span<const SpriteObject_MM7> sprites,
                                                     std::span<const std::optional<int32_t>> owners) {
    validateMM8SpriteOwners(sprites, owners);
    std::vector<SpriteObject_MM8> result(sprites.size());
    for (size_t i = 0; i < sprites.size(); i++)
        snapshot(sprites[i], mm8SpriteOwnerAt(owners, i), &result[i]);
    return result;
}

static void deserializeMM8Sprites(InputStream &src, std::vector<SpriteObject_MM7> *dst,
                                  std::vector<std::optional<int32_t>> *owners) {
    std::vector<SpriteObject_MM8> native;
    deserialize(src, &native);
    std::vector<SpriteObject_MM7> staged(native.size());
    std::vector<std::optional<int32_t>> stagedOwners(native.size());
    for (size_t i = 0; i < native.size(); i++)
        reconstruct(native[i], &staged[i], &stagedOwners[i]);
    *dst = std::move(staged);
    *owners = std::move(stagedOwners);
}

template<class Delta>
static void snapshotMapEntities(Delta *dst, const MM8InventoryContext *context, std::span<const Sizei> chestSizes,
                                std::vector<std::optional<int32_t>> *opaqueSpriteSpells) {
    if (context) {
        dst->actors.resize(pActors.size());
        for (size_t index = 0; index < pActors.size(); ++index)
            snapshotMM8Actor(pActors[index], &dst->actors[index], *context);
    } else {
        snapshot(pActors, &dst->actors);
    }
    if (opaqueSpriteSpells) {
        opaqueSpriteSpells->resize(pSpriteObjects.size());
        dst->spriteObjects.resize(pSpriteObjects.size());
        for (size_t index = 0; index < pSpriteObjects.size(); ++index) {
            if (context)
                snapshotMM8SpriteObject(pSpriteObjects[index], &dst->spriteObjects[index], *context, &(*opaqueSpriteSpells)[index]);
            else
                snapshotMM8SpriteObject(pSpriteObjects[index], &dst->spriteObjects[index], &(*opaqueSpriteSpells)[index]);
        }
    } else {
        snapshot(pSpriteObjects, &dst->spriteObjects); // Legacy MM7 capture must not discard an MM8 opaque owner.
    }
    if (!context) {
        snapshot(vChests, &dst->chests);
        return;
    }
    dst->chests.resize(vChests.size());
    for (size_t index = 0; index < vChests.size(); ++index) {
        if (vChests[index].inventory.gridSize() != mm8ChestSize(vChests[index].chestTypeId, chestSizes))
            throw Exception("MM8 chest runtime geometry differs from its native type");
        captureMM8Chest(vChests[index], *context, &dst->chests[index]);
    }
}

template<class Delta>
static MM8StagedMapEntities stageMM8MapEntities(const Delta &src, const MM8InventoryContext &context,
                                              std::span<const Sizei> chestSizes) {
    if (src.actorExtraBuffs.size() != src.actors.size())
        throw Exception("MM8 actor extra-buff count differs from its actor count");
    validateMM8SpriteOwners(src.spriteObjects, src.opaqueSpriteSpellIds);
    MM8StagedMapEntities staged;
    staged.actors.resize(src.actors.size());
    for (size_t index = 0; index < src.actors.size(); ++index) {
        reconstructMM8Actor(src.actors[index], &staged.actors[index], context);
        for (size_t buff = 0; buff < src.actorExtraBuffs[index].size(); ++buff)
            reconstruct(src.actorExtraBuffs[index][buff],
                        &staged.actors[index].mm8Buffs[static_cast<ActorBuff>(std::to_underlying(ACTOR_BUFF_FIRST_MM8) + buff)]);
    }
    staged.sprites.resize(src.spriteObjects.size());
    for (size_t index = 0; index < src.spriteObjects.size(); ++index)
        reconstructMM8SpriteObject(src.spriteObjects[index], &staged.sprites[index], context, mm8SpriteOwnerAt(src.opaqueSpriteSpellIds, index));
    staged.chests.resize(src.chests.size());
    for (size_t index = 0; index < src.chests.size(); ++index)
        applyMM8Chest(src.chests[index], mm8ChestSize(src.chests[index].chestTypeId, chestSizes), context, &staged.chests[index]);
    const int32_t count = src.mapNoteCount.value_or(std::ranges::count_if(src.mapNotes, [](const MapNote_MM8 &note) { return note.active != 0; }));
    staged.notes.resize(sizeof(src.mapNotes) + sizeof(count));
    memcpy(staged.notes.data(), src.mapNotes.data(), sizeof(src.mapNotes));
    memcpy(staged.notes.data() + sizeof(src.mapNotes), &count, sizeof(count));
    static_assert(sizeof(src.weather.field_2F4) == sizeof(staged.timerTail));
    memcpy(staged.timerTail.data(), src.weather.field_2F4.data(), staged.timerTail.size());
    return staged;
}

static void validateMM8DoorData(const IndoorLocation_MM8 &base, const IndoorDelta_MM8 &delta) {
    if (delta.doors.size() != base.doorCount || base.header.doorsDataSizeBytes < 0 ||
        base.header.doorsDataSizeBytes % sizeof(int16_t) != 0 ||
        delta.doorsData.size() != static_cast<size_t>(base.header.doorsDataSizeBytes) / sizeof(int16_t))
        throw Exception("MM8 indoor door storage differs from its raw base map");
    size_t offset = 0;
    auto take = [&](size_t count, std::optional<size_t> bound = std::nullopt) {
        if (count > delta.doorsData.size() - offset)
            throw Exception("MM8 indoor door data segment exceeds its backing");
        if (bound) {
            for (size_t index = offset; index < offset + count; ++index)
                if (delta.doorsData[index] < 0 || static_cast<size_t>(delta.doorsData[index]) >= *bound)
                    throw Exception("MM8 indoor door link exceeds its raw base map");
        }
        offset += count;
    };
    for (const BLVDoor_MM7 &door : delta.doors) {
        // Reconstruction indexes offsets by vertex number when producing the closed-door geometry.
        if (door.numOffsets < door.numVertices)
            throw Exception("MM8 indoor door has fewer offsets than vertices");
        take(door.numVertices, base.vertices.size());
        take(door.numFaces, base.faces.size());
        take(door.numSectors, base.sectors.size());
        take(door.numFaces); // Texture U and V deltas and XYZ offsets are values, not map links.
        take(door.numFaces);
        take(door.numOffsets);
        take(door.numOffsets);
        take(door.numOffsets);
    }
    // Unconsumed backing words remain opaque, as in ordinary reconstruction.
}

void validateMM8MapDelta(const IndoorLocation_MM8 &base, const IndoorDelta_MM8 &delta,
                         const MM8InventoryContext &context, std::span<const Sizei> chestSizes) {
    if (delta.faceAttributes.size() != base.faces.size() || delta.decorationFlags.size() != base.decorations.size())
        throw Exception("MM8 indoor delta shape differs from its raw base map");
    validateMM8DoorData(base, delta);
    stageMM8MapEntities(delta, context, chestSizes);
}

void validateMM8MapDelta(const OutdoorLocation_MM8 &base, const OutdoorDelta_MM8 &delta,
                         const MM8InventoryContext &context, std::span<const Sizei> chestSizes) {
    size_t remainingFaces = delta.faceAttributes.size();
    for (const BSPModelData_MM7 &model : base.models) {
        if (model.numFaces > remainingFaces)
            throw Exception("MM8 outdoor delta has fewer faces than its raw base map");
        remainingFaces -= model.numFaces;
    }
    if (remainingFaces != 0 || delta.decorationFlags.size() != base.decorations.size())
        throw Exception("MM8 outdoor delta shape differs from its raw base map");
    stageMM8MapEntities(delta, context, chestSizes);
}

static void preflightMM8MapShape(size_t faceCount, size_t decorationCount, size_t expectedFaces) {
    if (faceCount != expectedFaces || decorationCount != pLevelDecorations.size())
        throw Exception("MM8 map delta geometry/decorations differ from the loaded base map");
}

static void snapshotIndoorDelta(const IndoorLocation &src, IndoorDelta_MM7 *dst,
                                const MM8InventoryContext *context, std::span<const Sizei> chestSizes,
                                std::vector<std::optional<int32_t>> *opaqueSpriteSpells = nullptr) {
    snapshot(src.dlv, &dst->header.info);
    dst->header.totalFacesCount = src.faces.size();
    dst->header.bmodelCount = 0;
    dst->header.decorationCount = pLevelDecorations.size();

    snapshot(src._visible_outlines, &dst->visibleOutlines);

    // Symmetric to what's happening in reconstruct - not all of the attributes need to be saved in a delta.
    dst->faceAttributes.clear();
    for (const BLVFace &pFace : src.faces)
        dst->faceAttributes.push_back(std::to_underlying(pFace.attributes & ~(FACE_EVENT_IS_HINT | FACE_ANIMATED)));

    dst->decorationFlags.clear();
    for (const LevelDecoration &decoration : pLevelDecorations)
        dst->decorationFlags.push_back(std::to_underlying(decoration.uFlags));

    // TODO(captainurist): vanilla MM7 only allocated memory for 500 actors, 1000 sprite objects, and 20 chests at
    //                     runtime. We should either cap these or fail gracefully on save to maintain compatibility.
    snapshotMapEntities(dst, context, chestSizes, opaqueSpriteSpells);
    snapshot(src.doors, &dst->doors);
    snapshot(src.doorsData, &dst->doorsData);
    snapshot(engine->_persistentVariables, &dst->eventVariables);
    memzero(&dst->weather); // Indoor maps have no weather.
    dst->lastVisitTime = src.lastVisitTime.ticks();
}

static void reconstructIndoorDelta(const IndoorDelta_MM7 &src, IndoorLocation *dst, MM8StagedMapEntities *staged) {
    reconstruct(src.header.info, &dst->dlv); // XXX
    reconstruct(src.visibleOutlines, &dst->_visible_outlines);

    for (size_t i = 0; i < dst->mapOutlines.size(); ++i) {
        BLVMapOutline *pVertex = &dst->mapOutlines[i];
        if ((uint8_t)(1 << (7 - i % 8)) & dst->_visible_outlines[i / 8])
            pVertex->uFlags |= 1;
    }

    // Not all of the attributes need to be restored.
    size_t attributeIndex = 0;
    for (BLVFace &face : dst->faces) {
        face.attributes &= FACE_ANIMATED | FACE_EVENT_IS_HINT;
        face.attributes |= FaceAttributes(src.faceAttributes[attributeIndex++]) & ~(FACE_EVENT_IS_HINT | FACE_ANIMATED);
    }

    for (size_t i = 0; i < pLevelDecorations.size(); ++i)
        pLevelDecorations[i].uFlags = LevelDecorationFlags(src.decorationFlags[i]);

    if (staged)
        pActors = std::move(staged->actors);
    else
        reconstruct(src.actors, &pActors);
    nextActorReuseScanStart = 0;
    for (size_t i = 0; i < pActors.size(); i++)
        pActors[i].id = i;

    if (staged)
        pSpriteObjects = std::move(staged->sprites);
    else
        reconstruct(src.spriteObjects, &pSpriteObjects);

    for (size_t i = 0; !staged && i < pSpriteObjects.size(); ++i) {
        if (pSpriteObjects[i].containing_item.itemId != ITEM_NULL && !(pSpriteObjects[i].uAttributes & SPRITE_MISSILE)) {
            pSpriteObjects[i].spriteId = static_cast<SpriteId>(pItemTable->items[pSpriteObjects[i].containing_item.itemId].spriteId);
            pSpriteObjects[i].uObjectDescID = pObjectTable->ObjectIDByItemID(pSpriteObjects[i].spriteId);
        }
    }

    if (staged) {
        vChests = std::move(staged->chests);
    } else {
        vChests.resize(src.chests.size());
        for (size_t i = 0; i < src.chests.size(); ++i)
            reconstruct(src.chests[i], &vChests[i], tags::context<int>(i));
    }

    reconstruct(src.doors, &dst->doors);
    reconstruct(src.doorsData, &dst->doorsData);
    if (engine->gameTitle() == GameTitle::MM8)
        for (BLVDoor &door : dst->doors)
            if (door.doorId == 3)
                door.state = DOOR_CLOSED;

    for (unsigned i = 0, j = 0; i < dst->doors.size(); ++i) {
        BLVDoor *pDoor = &dst->doors[i];

        pDoor->pVertexIDs = dst->doorsData.data() + j;
        j += pDoor->numVertices;

        pDoor->pFaceIDs = dst->doorsData.data() + j;
        j += pDoor->numFaces;

        pDoor->pSectorIDs = dst->doorsData.data() + j;
        j += pDoor->numSectors;

        pDoor->pDeltaUs = dst->doorsData.data() + j;
        j += pDoor->numFaces;

        pDoor->pDeltaVs = dst->doorsData.data() + j;
        j += pDoor->numFaces;

        size_t xOffsetsStart = j;
        j += pDoor->numOffsets;

        size_t yOffsetsStart = j;
        j += pDoor->numOffsets;

        size_t zOffsetsStart = j;
        j += pDoor->numOffsets;

        if (j > dst->doorsData.size())
            throw Exception("BLV door data overflow: offset {} exceeds size {}", j, dst->doorsData.size());

        pDoor->offsets.resize(pDoor->numOffsets);
        for (size_t k = 0; k < pDoor->numOffsets; ++k)
            pDoor->offsets[k] = Vec3f(dst->doorsData[xOffsetsStart + k], dst->doorsData[yOffsetsStart + k], dst->doorsData[zOffsetsStart + k]);
    }

    for (size_t i = 0; i < dst->doors.size(); ++i) {
        BLVDoor *pDoor = &dst->doors[i];

        for (unsigned j = 0; j < pDoor->numFaces; ++j) {
            BLVFace *pFace = &dst->faces[pDoor->pFaceIDs[j]];
            pDoor->pDeltaUs[j] = pFace->textureDeltaU;
            pDoor->pDeltaVs[j] = pFace->textureDeltaV;
        }
    }

    std::vector<Vec3f> closedVertices;
    if (!dst->doors.empty()) {
        closedVertices = dst->vertices;
        for (const BLVDoor &door : dst->doors)
            for (int i = 0; i < door.numVertices; ++i)
                closedVertices[door.pVertexIDs[i]] = door.direction * door.moveLength + door.offsets[i];
    }

    for (BLVFace &face : dst->faces)
        repairFaceNormal(&face, dst->vertices, closedVertices);

    reconstruct(src.eventVariables, &engine->_persistentVariables);
    dst->lastVisitTime = Time::fromTicks(src.lastVisitTime);
}

void snapshot(const IndoorLocation &src, IndoorDelta_MM7 *dst) {
    snapshotIndoorDelta(src, dst, nullptr, {});
}

void reconstruct(const IndoorDelta_MM7 &src, IndoorLocation *dst) {
    reconstructIndoorDelta(src, dst, nullptr);
}

void serialize(const IndoorDelta_MM7 &src, OutputStream *dst) {
    serialize(src.header, dst);
    serialize(src.visibleOutlines, dst);
    serialize(src.faceAttributes, dst, tags::unsized);
    serialize(src.decorationFlags, dst, tags::unsized);
    serialize(src.actors, dst);
    serialize(src.spriteObjects, dst);
    serialize(src.chests, dst);
    serialize(src.doors, dst, tags::unsized);
    serialize(src.doorsData, dst, tags::unsized);
    serialize(src.eventVariables, dst);
    serialize(src.lastVisitTime, dst);
    serialize(src.weather, dst);
}

void deserialize(InputStream &src, IndoorDelta_MM7 *dst, ContextTag<IndoorLocation_MM7> ctx) {
    deserialize(src, &dst->header);
    deserialize(src, &dst->visibleOutlines);
    deserialize(src, &dst->faceAttributes, tags::presized(ctx->faces.size()));
    deserialize(src, &dst->decorationFlags, tags::presized(ctx->decorations.size()));
    deserialize(src, &dst->actors);
    deserialize(src, &dst->spriteObjects);
    deserialize(src, &dst->chests);
    deserialize(src, &dst->doors, tags::presized(ctx->doorCount));
    deserialize(src, &dst->doorsData, tags::presized(ctx->header.doorsDataSizeBytes / sizeof(int16_t)));
    deserialize(src, &dst->eventVariables);
    deserialize(src, &dst->lastVisitTime);
    deserialize(src, &dst->weather);
}

static void serializeMM8Actors(const std::vector<Actor_MM7> &actors, const std::vector<ActorExtraBuffs_MM8> &extraBuffs, OutputStream *dst) {
    assert(actors.size() == extraBuffs.size());
    std::vector<Actor_MM8> result(actors.size());
    for (size_t i = 0; i < actors.size(); i++) {
        snapshot(actors[i], extraBuffs[i], &result[i]);
        // The runtime expiry sentinel has a native cleared-time representation, retaining source and flag bytes.
        for (auto &buff : result[i].buffs)
            if (buff.expireTime == -1 && buff.power == 0 && buff.skillMastery == 0 && buff.overlayId == 0)
                buff.expireTime = 0;
    }
    serialize(result, dst);
}

static void deserializeMM8Actors(InputStream &src, std::vector<Actor_MM7> *dst, std::vector<ActorExtraBuffs_MM8> *extraBuffs) {
    std::vector<Actor_MM8> actors;
    deserialize(src, &actors);
    dst->resize(actors.size());
    extraBuffs->resize(actors.size());
    for (size_t i = 0; i < actors.size(); i++)
        reconstruct(actors[i], &(*dst)[i], &(*extraBuffs)[i]);
}

template<class Delta>
static void snapshotMM8Extras(const std::vector<uint8_t> &locationNotes, const mm8::MapTimerTail &timerTail, Delta *dst) {
    dst->actorExtraBuffs.resize(pActors.size());
    for (size_t i = 0; i < pActors.size(); i++)
        for (size_t j = 0; j < dst->actorExtraBuffs[i].size(); j++)
            snapshot(pActors[i].mm8Buffs[static_cast<ActorBuff>(std::to_underlying(ACTOR_BUFF_FIRST_MM8) + j)], &dst->actorExtraBuffs[i][j]);

    int32_t count = 0;
    if (locationNotes.size() != sizeof(dst->mapNotes) + sizeof(count))
        throw Exception("MM8 map notes hold {} bytes, expected {}", locationNotes.size(), sizeof(dst->mapNotes) + sizeof(count));
    memcpy(dst->mapNotes.data(), locationNotes.data(), sizeof(dst->mapNotes));
    memcpy(&count, locationNotes.data() + sizeof(dst->mapNotes), sizeof(count));
    dst->mapNoteCount = count;
    static_assert(sizeof(dst->weather.field_2F4) == sizeof(timerTail));
    memcpy(dst->weather.field_2F4.data(), timerTail.data(), timerTail.size());
}

template<class Delta>
static void reconstructMM8Extras(const Delta &src, std::vector<uint8_t> *locationNotes, mm8::MapTimerTail *timerTail) {
    if (src.actorExtraBuffs.size() != pActors.size())
        throw Exception("MM8 map delta has {} actor buff records for {} actors", src.actorExtraBuffs.size(), pActors.size());
    for (size_t i = 0; i < pActors.size(); i++)
        for (size_t j = 0; j < src.actorExtraBuffs[i].size(); j++)
            reconstruct(src.actorExtraBuffs[i][j], &pActors[i].mm8Buffs[static_cast<ActorBuff>(std::to_underlying(ACTOR_BUFF_FIRST_MM8) + j)]);

    const int32_t count = src.mapNoteCount.value_or(std::ranges::count_if(src.mapNotes, [](const MapNote_MM8 &note) { return note.active != 0; }));
    locationNotes->resize(sizeof(src.mapNotes) + sizeof(count));
    memcpy(locationNotes->data(), src.mapNotes.data(), sizeof(src.mapNotes));
    memcpy(locationNotes->data() + sizeof(src.mapNotes), &count, sizeof(count));
    static_assert(sizeof(src.weather.field_2F4) == sizeof(*timerTail));
    memcpy(timerTail->data(), src.weather.field_2F4.data(), timerTail->size());
}

static void serializeMapNoteCount(const std::optional<int32_t> &count, OutputStream *dst) {
    if (count)
        serialize(*count, dst);
}

static void deserializeMapNoteCount(InputStream &src, std::optional<int32_t> *dst) {
    int32_t count;
    const size_t bytes = src.read(&count, sizeof(count));
    if (bytes == sizeof(count)) {
        *dst = count;
    } else if (bytes == 0) {
        dst->reset();
    } else {
        throw Exception("MM8 map delta ends {} bytes into its map note count", bytes);
    }
}

void snapshot(const IndoorLocation &src, IndoorDelta_MM8 *dst) {
    snapshotIndoorDelta(src, dst, nullptr, {}, &dst->opaqueSpriteSpellIds);
    snapshotMM8Extras(src.mm8MapNotes, src.mm8MapTimerTail, dst);
}

void reconstruct(const IndoorDelta_MM8 &src, IndoorLocation *dst) {
    validateMM8SpriteOwners(src.spriteObjects, src.opaqueSpriteSpellIds);
    reconstruct(static_cast<const IndoorDelta_MM7 &>(src), dst);
    for (size_t i = 0; i < pSpriteObjects.size(); i++)
        pSpriteObjects[i].mm8OpaqueSpellId = mm8SpriteOwnerAt(src.opaqueSpriteSpellIds, i);
    reconstructMM8Extras(src, &dst->mm8MapNotes, &dst->mm8MapTimerTail);
}

void snapshot(const IndoorLocation &src, IndoorDelta_MM8 *dst, const MM8InventoryContext &context,
              std::span<const Sizei> chestSizes) {
    IndoorDelta_MM8 staged{};
    snapshotIndoorDelta(src, &staged, &context, chestSizes, &staged.opaqueSpriteSpellIds);
    snapshotMM8Extras(src.mm8MapNotes, src.mm8MapTimerTail, &staged);
    *dst = std::move(staged);
}

void reconstruct(const IndoorDelta_MM8 &src, IndoorLocation *dst, const MM8InventoryContext &context,
                 std::span<const Sizei> chestSizes) {
    preflightMM8MapShape(src.faceAttributes.size(), src.decorationFlags.size(), dst->faces.size());
    MM8StagedMapEntities staged = stageMM8MapEntities(src, context, chestSizes);
    reconstructIndoorDelta(src, dst, &staged);
    dst->mm8MapNotes = std::move(staged.notes);
    dst->mm8MapTimerTail = staged.timerTail;
}

void serialize(const IndoorDelta_MM8 &src, OutputStream *dst) {
    const auto sprites = nativeMM8Sprites(src.spriteObjects, src.opaqueSpriteSpellIds);
    serialize(src.header, dst);
    serialize(src.visibleOutlines, dst);
    serialize(src.faceAttributes, dst, tags::unsized);
    serialize(src.decorationFlags, dst, tags::unsized);
    serializeMM8Actors(src.actors, src.actorExtraBuffs, dst);
    serialize(sprites, dst);
    serialize(src.chests, dst);
    serialize(src.doors, dst, tags::unsized);
    serialize(src.doorsData, dst, tags::unsized);
    serialize(src.eventVariables, dst);
    serialize(src.lastVisitTime, dst);
    serialize(src.weather, dst);
    serialize(src.mapNotes, dst);
    serializeMapNoteCount(src.mapNoteCount, dst);
}

void deserialize(InputStream &src, IndoorDelta_MM8 *dst, ContextTag<IndoorLocation_MM7> ctx) {
    deserialize(src, &dst->header);
    deserialize(src, &dst->visibleOutlines);
    deserialize(src, &dst->faceAttributes, tags::presized(ctx->faces.size()));
    deserialize(src, &dst->decorationFlags, tags::presized(ctx->decorations.size()));
    deserializeMM8Actors(src, &dst->actors, &dst->actorExtraBuffs);
    deserializeMM8Sprites(src, &dst->spriteObjects, &dst->opaqueSpriteSpellIds);
    deserialize(src, &dst->chests);
    deserialize(src, &dst->doors, tags::presized(ctx->doorCount));
    deserialize(src, &dst->doorsData, tags::presized(ctx->header.doorsDataSizeBytes / sizeof(int16_t)));
    deserialize(src, &dst->eventVariables);
    deserialize(src, &dst->lastVisitTime);
    deserialize(src, &dst->weather);
    deserialize(src, &dst->mapNotes);
    deserializeMapNoteCount(src, &dst->mapNoteCount);
}

void reconstruct(std::tuple<const BSPModelData_MM7 &, const BSPModelExtras_MM7 &> src, BSPModel *dst,
                 std::vector<Vec3f> *locationVertices, std::vector<BLVFace> *locationFaces) {
    const auto &[srcData, srcExtras] = src;

    // dst->index is set externally.
    dst->position = srcData.position.toFloat();
    dst->boundingBox.x1 = srcData.minX;
    dst->boundingBox.y1 = srcData.minY;
    dst->boundingBox.z1 = srcData.minZ;
    dst->boundingBox.x2 = srcData.maxX;
    dst->boundingBox.y2 = srcData.maxY;
    dst->boundingBox.z2 = srcData.maxZ;
    dst->boundingCenter = srcData.boundingCenter.toFloat();
    dst->boundingRadius = srcData.boundingRadius;

    const int vertexOffset = locationVertices->size();
    std::vector<Vec3f> vertices;
    reconstruct(srcExtras.vertices, &vertices);
    locationVertices->insert(locationVertices->end(), vertices.begin(), vertices.end());

    const int faceOffset = locationFaces->size();
    locationFaces->resize(faceOffset + srcExtras.faces.size());
    std::span<BLVFace> faces = std::span(*locationFaces).subspan(faceOffset);
    for (int i = 0; i < faces.size(); i++) {
        reconstruct(srcExtras.faces[i], &faces[i], tags::context(faceOffset + i)); // tag to set faceId
        for (int &vertexId : faces[i].vertexIds)
            vertexId += vertexOffset;
    }

    for (BLVFace &face : faces) {
        dropDuplicateFaceVertices(&face);
        repairFaceNormal(&face, *locationVertices, {});
    }

    reconstruct(srcExtras.bspNodes, &dst->nodes);

    std::string textureName;
    for (size_t i = 0; i < faces.size(); ++i) {
        reconstruct(srcExtras.faceTextures[i], &textureName);
        faces[i].SetTexture(textureName);

        if (faces[i].eventId) {
            if (faces[i].HasEventHint()) {
                faces[i].attributes |= FACE_EVENT_IS_HINT;
            } else {
                faces[i].attributes &= ~FACE_EVENT_IS_HINT;
            }
        }
    }

    dst->faces.resize(faces.size());
    std::iota(dst->faces.begin(), dst->faces.end(), faceOffset);
}

void reconstruct(const OutdoorLocation_MM7 &src, OutdoorTerrain *dst, GameTitle gameTitle) {
    std::array<int, 4> baseTileIds;
    for (int i = 0; i < 4; i++) {
        reconstruct(src.tileTypes[i].tileset, &dst->_tilesets[i]);
        if (gameTitle == GameTitle::MM8) {
            baseTileIds[i] = src.tileTypes[i].tileId;
        } else if (gameTitle == GameTitle::MM6) {
            // MM6 stores the first global tile ID for each 36-tile selector in the ODM.
            // Resolving it through the MM7 tileset enum loses MM6 terrain and road types.
            const int baseId = src.tileTypes[i].tileId;
            if (baseId == 0 || static_cast<size_t>(baseId) + 36 > pTileTable->tileCount())
                throw Exception("Invalid MM6 outdoor tile selector");
            baseTileIds[i] = baseId;
        } else {
            baseTileIds[i] = pTileTable->tileId(dst->_tilesets[i], isRoad(dst->_tilesets[i]) ? TILE_VARIANT_ROAD_N_S_E_W : TILE_VARIANT_BASE1);
        }
    }

    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 128; x++)
            dst->_heightMap[y][x] = src.heightMap[y * 128 + x];

    for (int y = 0; y < 127; y++) {
        for (int x = 0; x < 127; x++) {
            const int localId = src.tileMap[y * 128 + x];
            const int tileId = gameTitle == GameTitle::MM8 ? mm8::outdoorTileId(baseTileIds, localId, pTileTable->tileCount()) :
                outdoorGlobalTileId(baseTileIds, localId);
            if (gameTitle == GameTitle::MM6 && static_cast<size_t>(tileId) >= pTileTable->tileCount())
                throw Exception("Invalid MM6 outdoor tile ID");
            dst->_originalTileMap[y][x] = tileId;
        }
    }

    dst->recalculateNormals();
    dst->recalculateTransitions(&dst->_tileMap);

    dst->_tileMap = Image<int16_t>::copy(dst->_originalTileMap);
}

void reconstruct(const OutdoorLocation_MM7 &src, OutdoorLocation *dst, GameTitle gameTitle) {
    reconstruct(src.skyTexture, &dst->sky_texture_filename);
    reconstruct(src, &dst->pTerrain, gameTitle);

    dst->pBModels.clear();
    dst->vertices.clear();
    dst->faces.clear();
    size_t totalVertices = 0;
    size_t totalFaces = 0;
    for (const BSPModelExtras_MM7 &extras : src.modelExtras) {
        totalVertices += extras.vertices.size();
        totalFaces += extras.faces.size();
    }
    dst->vertices.reserve(totalVertices);
    dst->faces.reserve(totalFaces);
    for (size_t i = 0; i < src.models.size(); i++) {
        BSPModel &model = dst->pBModels.emplace_back();
        model.index = i;
        reconstruct(std::forward_as_tuple(src.models[i], src.modelExtras[i]), &model, &dst->vertices, &dst->faces);

        // Recalculate bounding spheres, the ones stored in data files are borked.
        model.boundingCenter = model.boundingBox.center().toFloat();
        model.boundingRadius = model.boundingBox.size().toFloat().length() / 2.0f;
    }

    reconstruct(src.decorations, &pLevelDecorations);

    std::string decorationName;
    for (size_t i = 0; i < pLevelDecorations.size(); ++i) {
        reconstruct(src.decorationNames[i], &decorationName);
        pLevelDecorations[i].uDecorationDescID = pDecorationTable->decorationId(decorationName);
    }

    reconstruct(src.decorationPidList, &dst->pFaceIDLIST);
    reconstruct(src.decorationMap, &dst->pOMAP);
    reconstruct(src.spawnPoints, &dst->pSpawnPoints);
}

static void deserializeOutdoorHeader(InputStream &src, OutdoorLocation_MM7 *dst) {
    deserialize(src, &dst->name);
    deserialize(src, &dst->fileName);
    deserialize(src, &dst->description);
    deserialize(src, &dst->skyTexture);
    deserialize(src, &dst->groundTilesetUnused);
    deserialize(src, &dst->tileTypes);
}

static void deserializeOutdoorBody(InputStream &src, OutdoorLocation_MM7 *dst) {
    deserialize(src, &dst->heightMap);
    deserialize(src, &dst->tileMap);
    deserialize(src, &dst->attributeMap);
    deserialize(src, &dst->normalCount);
    deserialize(src, &dst->someOtherMap);
    deserialize(src, &dst->normalMap);
    deserialize(src, &dst->normals, tags::presized(dst->normalCount));
    deserialize(src, &dst->models);

    dst->modelExtras.clear();
    for (const BSPModelData_MM7 &model : dst->models) {
        BSPModelExtras_MM7 &extra = dst->modelExtras.emplace_back();
        deserialize(src, &extra.vertices, tags::presized(model.numVertices));
        deserialize(src, &extra.faces, tags::presized(model.numFaces));
        deserialize(src, &extra.facesOrdering, tags::presized(model.numFaces));
        deserialize(src, &extra.bspNodes, tags::presized(model.numNodes));
        deserialize(src, &extra.faceTextures, tags::presized(model.numFaces));
    }

    deserialize(src, &dst->decorations);
    deserialize(src, &dst->decorationNames, tags::presized(dst->decorations.size()));
    deserialize(src, &dst->decorationPidList);
    deserialize(src, &dst->decorationMap);
    deserialize(src, &dst->spawnPoints);
}

void deserialize(InputStream &src, OutdoorLocation_MM7 *dst) {
    deserializeOutdoorHeader(src, dst);
    deserializeOutdoorBody(src, dst);
}

void deserialize(InputStream &src, OutdoorLocation_MM8 *dst) {
    deserializeOutdoorHeader(src, dst);
    deserialize(src, &dst->unk_0);
    deserializeOutdoorBody(src, dst);
}

static void snapshotOutdoorDelta(const OutdoorLocation &src, OutdoorDelta_MM7 *dst,
                                const MM8InventoryContext *context, std::span<const Sizei> chestSizes,
                                 std::vector<std::optional<int32_t>> *opaqueSpriteSpells = nullptr) {
    snapshot(src.ddm, &dst->header.info);
    dst->header.totalFacesCount = src.faces.size();
    dst->header.bmodelCount = src.pBModels.size();
    dst->header.decorationCount = pLevelDecorations.size();

    snapshot(src.uFullyRevealedCellOnMap, &dst->fullyRevealedCells);
    snapshot(src.uPartiallyRevealedCellOnMap, &dst->partiallyRevealedCells);

    // Symmetric to what's happening in reconstruct - no all attributes need to be saved in a delta.
    dst->faceAttributes.clear();
    for (const BLVFace &face : src.faces)
        dst->faceAttributes.push_back(std::to_underlying(face.attributes & ~(FACE_EVENT_IS_HINT | FACE_ANIMATED)));

    dst->decorationFlags.clear();
    for (const LevelDecoration &decoration : pLevelDecorations)
        dst->decorationFlags.push_back(std::to_underlying(decoration.uFlags));

    // TODO(captainurist): vanilla MM7 only allocated memory for 500 actors, 1000 sprite objects, and 20 chests at
    //                     runtime. We should either cap these or fail gracefully on save to maintain compatibility.
    snapshotMapEntities(dst, context, chestSizes, opaqueSpriteSpells);
    snapshot(engine->_persistentVariables, &dst->eventVariables);
    snapshot(src.weather, &dst->weather);
    dst->lastVisitTime = src.lastVisitTime.ticks();
}

static void reconstructOutdoorDelta(const OutdoorDelta_MM7 &src, OutdoorLocation *dst, MM8StagedMapEntities *staged) {
    reconstruct(src.header.info, &dst->ddm);
    reconstruct(src.fullyRevealedCells, &dst->uFullyRevealedCellOnMap);
    reconstruct(src.partiallyRevealedCells, &dst->uPartiallyRevealedCellOnMap);

    // Not all of the attributes need to be restored.
    for (size_t i = 0; i < dst->faces.size(); ++i) {
        BLVFace &face = dst->faces[i];
        face.attributes &= FACE_ANIMATED | FACE_EVENT_IS_HINT;
        face.attributes |= FaceAttributes(src.faceAttributes[i]) & ~(FACE_EVENT_IS_HINT | FACE_ANIMATED);
    }

    for (size_t i = 0; i < pLevelDecorations.size(); ++i)
        pLevelDecorations[i].uFlags = LevelDecorationFlags(src.decorationFlags[i]);

    if (staged)
        pActors = std::move(staged->actors);
    else
        reconstruct(src.actors, &pActors);
    nextActorReuseScanStart = 0;
    for (size_t i = 0; i < pActors.size(); i++)
        pActors[i].id = i;

    if (staged)
        pSpriteObjects = std::move(staged->sprites);
    else
        reconstruct(src.spriteObjects, &pSpriteObjects);

    if (staged) {
        vChests = std::move(staged->chests);
    } else {
        vChests.resize(src.chests.size());
        for (size_t i = 0; i < src.chests.size(); ++i)
            reconstruct(src.chests[i], &vChests[i], tags::context<int>(i));
    }

    reconstruct(src.eventVariables, &engine->_persistentVariables);
    reconstruct(src.weather, &dst->weather);
    dst->lastVisitTime = Time::fromTicks(src.lastVisitTime);
}

void snapshot(const OutdoorLocation &src, OutdoorDelta_MM7 *dst) {
    snapshotOutdoorDelta(src, dst, nullptr, {});
}

void reconstruct(const OutdoorDelta_MM7 &src, OutdoorLocation *dst) {
    reconstructOutdoorDelta(src, dst, nullptr);
}

void serialize(const OutdoorDelta_MM7 &src, OutputStream *dst) {
    serialize(src.header, dst);
    serialize(src.fullyRevealedCells, dst);
    serialize(src.partiallyRevealedCells, dst);
    serialize(src.faceAttributes, dst, tags::unsized);
    serialize(src.decorationFlags, dst, tags::unsized);
    serialize(src.actors, dst);
    serialize(src.spriteObjects, dst);
    serialize(src.chests, dst);
    serialize(src.eventVariables, dst);
    serialize(src.lastVisitTime, dst);
    serialize(src.weather, dst);
}

void deserialize(InputStream &src, OutdoorDelta_MM7 *dst, ContextTag<OutdoorLocation_MM7> ctx) {
    size_t totalFaces = 0;
    for (const BSPModelData_MM7 &model : ctx->models)
        totalFaces += model.numFaces;

    deserialize(src, &dst->header);
    deserialize(src, &dst->fullyRevealedCells);
    deserialize(src, &dst->partiallyRevealedCells);
    deserialize(src, &dst->faceAttributes, tags::presized(totalFaces));
    deserialize(src, &dst->decorationFlags, tags::presized(ctx->decorations.size()));
    deserialize(src, &dst->actors);
    deserialize(src, &dst->spriteObjects);
    deserialize(src, &dst->chests);
    deserialize(src, &dst->eventVariables);
    deserialize(src, &dst->lastVisitTime);
    deserialize(src, &dst->weather);
}

void snapshot(const OutdoorLocation &src, OutdoorDelta_MM8 *dst) {
    snapshotOutdoorDelta(src, dst, nullptr, {}, &dst->opaqueSpriteSpellIds);
    snapshotMM8Extras(src.mm8MapNotes, src.mm8MapTimerTail, dst);
}

void reconstruct(const OutdoorDelta_MM8 &src, OutdoorLocation *dst) {
    validateMM8SpriteOwners(src.spriteObjects, src.opaqueSpriteSpellIds);
    reconstruct(static_cast<const OutdoorDelta_MM7 &>(src), dst);
    for (size_t i = 0; i < pSpriteObjects.size(); i++)
        pSpriteObjects[i].mm8OpaqueSpellId = mm8SpriteOwnerAt(src.opaqueSpriteSpellIds, i);
    reconstructMM8Extras(src, &dst->mm8MapNotes, &dst->mm8MapTimerTail);
}

void snapshot(const OutdoorLocation &src, OutdoorDelta_MM8 *dst, const MM8InventoryContext &context,
              std::span<const Sizei> chestSizes) {
    OutdoorDelta_MM8 staged{};
    snapshotOutdoorDelta(src, &staged, &context, chestSizes, &staged.opaqueSpriteSpellIds);
    snapshotMM8Extras(src.mm8MapNotes, src.mm8MapTimerTail, &staged);
    *dst = std::move(staged);
}

void reconstruct(const OutdoorDelta_MM8 &src, OutdoorLocation *dst, const MM8InventoryContext &context,
                 std::span<const Sizei> chestSizes) {
    preflightMM8MapShape(src.faceAttributes.size(), src.decorationFlags.size(), dst->faces.size());
    MM8StagedMapEntities staged = stageMM8MapEntities(src, context, chestSizes);
    reconstructOutdoorDelta(src, dst, &staged);
    dst->mm8MapNotes = std::move(staged.notes);
    dst->mm8MapTimerTail = staged.timerTail;
}

void serialize(const OutdoorDelta_MM8 &src, OutputStream *dst) {
    const auto sprites = nativeMM8Sprites(src.spriteObjects, src.opaqueSpriteSpellIds);
    serialize(src.header, dst);
    serialize(src.fullyRevealedCells, dst);
    serialize(src.partiallyRevealedCells, dst);
    serialize(src.faceAttributes, dst, tags::unsized);
    serialize(src.decorationFlags, dst, tags::unsized);
    serializeMM8Actors(src.actors, src.actorExtraBuffs, dst);
    serialize(sprites, dst);
    serialize(src.chests, dst);
    serialize(src.eventVariables, dst);
    serialize(src.lastVisitTime, dst);
    serialize(src.weather, dst);
    serialize(src.mapNotes, dst);
    serializeMapNoteCount(src.mapNoteCount, dst);
}

void deserialize(InputStream &src, OutdoorDelta_MM8 *dst, ContextTag<OutdoorLocation_MM7> ctx) {
    size_t totalFaces = 0;
    for (const BSPModelData_MM7 &model : ctx->models)
        totalFaces += model.numFaces;

    deserialize(src, &dst->header);
    deserialize(src, &dst->fullyRevealedCells);
    deserialize(src, &dst->partiallyRevealedCells);
    deserialize(src, &dst->faceAttributes, tags::presized(totalFaces));
    deserialize(src, &dst->decorationFlags, tags::presized(ctx->decorations.size()));
    deserializeMM8Actors(src, &dst->actors, &dst->actorExtraBuffs);
    deserializeMM8Sprites(src, &dst->spriteObjects, &dst->opaqueSpriteSpellIds);
    deserialize(src, &dst->chests);
    deserialize(src, &dst->eventVariables);
    deserialize(src, &dst->lastVisitTime);
    deserialize(src, &dst->weather);
    deserialize(src, &dst->mapNotes);
    deserializeMapNoteCount(src, &dst->mapNoteCount);
}

void snapshot(const SaveGame &src, SaveGame_MM7 *dst) {
    snapshot(src.header, &dst->header);
    snapshot(src.party, &dst->party);
    snapshot(src.eventTimer, &dst->eventTimer);
    snapshot(src.overlays, &dst->overlays);
    snapshot(src.npcData, &dst->npcData);
    snapshot(src.npcGroups, &dst->npcGroups);

    // Share map deltas.
    dst->mapDeltas.clear();
    for (const auto &[key, value] : src.mapDeltas)
        dst->mapDeltas[key] = Blob::share(value);

    // Encode Lloyd's Beacon images from party.
    dst->lloydImages.clear();
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 5; j++) {
            if (!src.party.pCharacters[i].vBeacons[j])
                continue;
            const LloydBeacon &beacon = *src.party.pCharacters[i].vBeacons[j];
            if (beacon.uBeaconTime.isValid() && beacon.image != nullptr)
                dst->lloydImages[{i, j}] = pcx::encode(beacon.image->rgba());
        }
    }

    dst->thumbnail = Blob::share(src.thumbnail);
}

void reconstruct(const SaveGame_MM7 &src, SaveGame *dst) {
    reconstruct(src.header, &dst->header);
    reconstruct(src.party, &dst->party);
    reconstruct(src.eventTimer, &dst->eventTimer);
    reconstruct(src.overlays, &dst->overlays);
    reconstruct(src.npcData, &dst->npcData);
    reconstruct(src.npcGroups, &dst->npcGroups);

    // Share map deltas.
    dst->mapDeltas.clear();
    for (const auto &[key, value] : src.mapDeltas)
        dst->mapDeltas[key] = Blob::share(value);

    // Decode Lloyd's Beacon images into party.
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 5; j++) {
            if (!dst->party.pCharacters[i].vBeacons[j])
                continue;
            LloydBeacon &beacon = *dst->party.pCharacters[i].vBeacons[j];
            beacon.image = GraphicsImage::Create(pcx::decode(src.lloydImages.at({i, j})));
        }
    }

    dst->thumbnail = Blob::share(src.thumbnail);
}

void serialize(const SaveGame_MM7 &src, Blob *dst) {
    LodInfo lodInfo;
    lodInfo.version = LOD_VERSION_MM7;
    lodInfo.rootName = "chapter";
    lodInfo.description = "newmaps for MMVII";

    BlobOutputStream stream(dst);
    LodWriter lodWriter(&stream, std::move(lodInfo));

    lodWriter.write("header.bin", toBlob(src.header));
    lodWriter.write("party.bin", toBlob(src.party));
    lodWriter.write("clock.bin", toBlob(src.eventTimer));
    lodWriter.write("overlay.bin", toBlob(src.overlays));
    lodWriter.write("npcdata.bin", toBlob(src.npcData));
    lodWriter.write("npcgroup.bin", toBlob(src.npcGroups));

    for (const auto &[name, blob] : src.mapDeltas)
        lodWriter.write(name, blob);

    for (const auto &[key, blob] : src.lloydImages)
        lodWriter.write(fmt::format("lloyd{}{}.pcx", key.first + 1, key.second + 1), blob);

    lodWriter.write("image.pcx", src.thumbnail);

    // Apparently vanilla had two bugs canceling each other out:
    // 1. Broken binary search implementation when looking up LOD entries.
    // 2. Writing additional duplicate entry at the end of a saves LOD file.
    // Our code doesn't support duplicate entries, so we just add a dummy entry.
    lodWriter.write("z.bin", Blob::fromString("dummy"));

    lodWriter.close();
    stream.close();
}

void deserialize(const Blob &src, SaveGame_MM7 *dst) {
    LodReader lodReader(Blob::share(src), LOD_ALLOW_DUPLICATES);

    deserialize(lodReader.read("header.bin"), &dst->header);
    deserialize(lodReader.read("party.bin"), &dst->party);
    deserialize(lodReader.read("clock.bin"), &dst->eventTimer);
    deserialize(lodReader.read("overlay.bin"), &dst->overlays);
    deserialize(lodReader.read("npcdata.bin"), &dst->npcData);
    deserialize(lodReader.read("npcgroup.bin"), &dst->npcGroups);

    dst->mapDeltas.clear();
    for (const std::string &name : lodReader.ls())
        if (name.ends_with(".ddm") || name.ends_with(".dlv"))
            dst->mapDeltas[name] = lodReader.read(name);

    dst->lloydImages.clear();
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 5; j++) {
            std::string name = fmt::format("lloyd{}{}.pcx", i + 1, j + 1);
            if (lodReader.exists(name))
                dst->lloydImages[{i, j}] = lodReader.read(name);
        }
    }

    dst->thumbnail = lodReader.read("image.pcx");
}

void reconstruct(const SaveGameLite_MM7 &src, SaveGameLite *dst) {
    reconstruct(src.header, &dst->header);
    dst->thumbnail = Blob::share(src.thumbnail);
}

void deserialize(const Blob &src, SaveGameLite_MM7 *dst) {
    LodReader lodReader(Blob::share(src), LOD_ALLOW_DUPLICATES);
    deserialize(lodReader.read("header.bin"), &dst->header);
    dst->thumbnail = lodReader.read("image.pcx");
}

void reconstruct(const SpriteFrameTable_MM6 &src, SpriteFrameTable *dst) {
    reconstruct(src.frames, &dst->pSpriteSFrames);
    reconstruct(src.eframes, &dst->pSpriteEFrames);

    for (size_t i = 0; i < dst->pSpriteSFrames.size(); i++) {
        SpriteFrame &frame = dst->pSpriteSFrames[i];
        if (frame.spriteName.empty())
            continue;
        Duration length = frame.frameLength;
        size_t j = i;
        while ((dst->pSpriteSFrames[j].flags & SPRITE_FRAME_HAS_MORE) && ++j < dst->pSpriteSFrames.size())
            length += dst->pSpriteSFrames[j].frameLength;
        frame.animationLength = length;
    }
}

void deserialize(InputStream &src, SpriteFrameTable_MM6 *dst) {
    deserialize(src, &dst->frameCount);
    deserialize(src, &dst->eframeCount);
    deserialize(src, &dst->frames, tags::presized(dst->frameCount));
    deserialize(src, &dst->eframes, tags::presized(dst->eframeCount));
}

void reconstruct(const SpriteFrameTable_MM7 &src, SpriteFrameTable *dst) {
    reconstruct(src.frames, &dst->pSpriteSFrames);
    reconstruct(src.eframes, &dst->pSpriteEFrames);
}

void deserialize(InputStream &src, SpriteFrameTable_MM7 *dst) {
    deserialize(src, &dst->frameCount);
    deserialize(src, &dst->eframeCount);
    deserialize(src, &dst->frames, tags::presized(dst->frameCount));
    deserialize(src, &dst->eframes, tags::presized(dst->eframeCount));
}
