#include "MM8IndoorGeometry.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "Engine/Graphics/FaceEnums.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Pid.h"
#include "Engine/Snapshots/CompositeSnapshots.h"

#include "Utility/Exception.h"

static void requireIndoorGeometry(bool valid, const char *field) {
    if (!valid)
        throw Exception("MM8 indoor geometry has invalid {}", field);
}

static void requireWordStorage(int32_t bytes, size_t words) {
    requireIndoorGeometry(bytes >= 0 && bytes % 2 == 0 && static_cast<size_t>(bytes) / 2 == words, "word backing size");
}

template<class Word>
static size_t takeIndoorWords(std::span<const Word> data, size_t *offset, size_t count,
                              std::optional<size_t> bound = std::nullopt) {
    requireIndoorGeometry(count <= data.size() - *offset, "segment length");
    const size_t start = *offset;
    if (bound) {
        for (size_t index = start; index < start + count; ++index)
            requireIndoorGeometry(std::cmp_greater_equal(data[index], 0) && std::cmp_less(data[index], *bound), "segment reference");
    }
    *offset += count;
    return start;
}

static void validateIndoorBsp(const IndoorLocation_MM8 &base, const BLVSector_MM7 &sector) {
    if (!(sector.flags & std::to_underlying(SECTOR_HAS_BSP)))
        return; // A non-BSP sector's dormant root has no runtime meaning.
    requireIndoorGeometry(sector.firstBspNode >= 0 && static_cast<size_t>(sector.firstBspNode) < base.bspNodes.size(), "BSP root");
    // Iterative DFS keeps validation independent of the process stack, and detects cycles before renderer recursion.
    std::vector<uint8_t> marks(base.bspNodes.size());
    std::vector<std::pair<size_t, bool>> pending = {{static_cast<size_t>(sector.firstBspNode), false}};
    while (!pending.empty()) {
        const auto [index, leaving] = pending.back();
        pending.pop_back();
        if (leaving) {
            marks[index] = 2;
            continue;
        }
        requireIndoorGeometry(marks[index] != 1, "cyclic BSP tree");
        if (marks[index] == 2)
            continue;
        marks[index] = 1;
        const auto &node = base.bspNodes[index];
        // AddBSPFaces reads the first face even when the following face loop has zero iterations.
        requireIndoorGeometry(node.uBSPFaceIDOffset >= 0 && node.uNumBSPFaces >= 0 &&
            node.uBSPFaceIDOffset < sector.numFaces && node.uNumBSPFaces <= sector.numFaces - node.uBSPFaceIDOffset,
            "BSP face range");
        pending.emplace_back(index, true);
        for (int child : {node.uFront, node.uBack}) {
            requireIndoorGeometry(child == -1 || (child >= 0 && static_cast<size_t>(child) < base.bspNodes.size()), "BSP child");
            if (child != -1)
                pending.emplace_back(child, false);
        }
    }
}

static void validateIndoorDoors(const IndoorLocation_MM8 &base, const IndoorDelta_MM8 &delta) {
    requireWordStorage(base.header.doorsDataSizeBytes, delta.doorsData.size());
    requireIndoorGeometry(delta.doors.size() == base.doorCount, "door count");
    const std::span<const int16_t> data(delta.doorsData);
    size_t offset = 0;
    for (const auto &door : delta.doors) {
        requireIndoorGeometry(door.numOffsets >= door.numVertices, "door offset count");
        takeIndoorWords(data, &offset, door.numVertices, base.vertices.size());
        const size_t firstFace = takeIndoorWords(data, &offset, door.numFaces, base.faces.size());
        for (size_t index = firstFace; index < firstFace + door.numFaces; ++index)
            requireIndoorGeometry(base.faces[data[index]].numVertices > 0, "empty door face");
        takeIndoorWords(data, &offset, door.numSectors, base.sectors.size());
        takeIndoorWords(data, &offset, door.numFaces);
        takeIndoorWords(data, &offset, door.numFaces);
        for (int axis = 0; axis < 3; ++axis)
            takeIndoorWords(data, &offset, door.numOffsets);
        requireIndoorGeometry(door.state <= std::to_underlying(DOOR_OPENING), "door state");
        requireIndoorGeometry(door.moveLength <= INT32_MAX && door.openSpeed <= INT32_MAX && door.closeSpeed <= INT32_MAX,
                              "door runtime width");
        if (door.state == std::to_underlying(DOOR_OPENING) || door.state == std::to_underlying(DOOR_CLOSING)) {
            const uint64_t speed = door.state == std::to_underlying(DOOR_OPENING) ? door.openSpeed : door.closeSpeed;
            const uint64_t milliseconds = Duration::fromTicks(door.timeSinceTriggered).realtimeMilliseconds();
            requireIndoorGeometry(speed == 0 || milliseconds <= static_cast<uint64_t>(INT64_MAX) / speed, "door time product");
            requireIndoorGeometry(milliseconds * speed / 1000 <= INT32_MAX, "door runtime distance");
        }
    }
}

void validateMM8IndoorGeometry(const IndoorLocation_MM8 &base, const IndoorDelta_MM8 &delta) {
    requireWordStorage(base.header.faceDataSizeBytes, base.faceData.size());
    requireWordStorage(base.header.sectorDataSizeBytes, base.sectorData.size());
    requireWordStorage(base.header.sectorLightDataSizeBytes, base.sectorLightData.size());
    requireIndoorGeometry(base.faceTextures.size() == base.faces.size() && base.faceExtraTextures.size() == base.faceExtras.size() &&
        base.decorationNames.size() == base.decorations.size() && base.lightGroups.size() == base.lights.size(), "parallel base arrays");
    requireIndoorGeometry(delta.faceAttributes.size() == base.faces.size() && delta.decorationFlags.size() == base.decorations.size(),
                          "delta shape");
    requireIndoorGeometry(!base.sectors.empty(), "missing outside sector");
    size_t offset = 0;
    const std::span<const int16_t> faces(base.faceData);
    for (size_t index = 0; index < base.faces.size(); ++index) {
        const auto &face = base.faces[index];
        requireIndoorGeometry(face.numVertices <= FlatFace().u.size(), "face vertex capacity");
        requireIndoorGeometry(face.polygonType <= std::to_underlying(POLYGON_InBetweenCeilingAndWall), "face polygon type");
        requireIndoorGeometry(face.faceExtraId < base.faceExtras.size() && face.sectorId < base.sectors.size(), "face metadata link");
        const int faceId = base.faceExtras[face.faceExtraId].face_id;
        requireIndoorGeometry(faceId >= 0 && static_cast<size_t>(faceId) < base.faces.size(), "picked face identity");
        if (delta.faceAttributes[index] & std::to_underlying(FACE_IsPortal))
            requireIndoorGeometry(face.backSectorId >= 0 && static_cast<size_t>(face.backSectorId) < base.sectors.size(), "portal back sector");
        requireIndoorGeometry(std::isfinite(face.facePlane.normal.x) && std::isfinite(face.facePlane.normal.y) &&
            std::isfinite(face.facePlane.normal.z) && std::isfinite(face.facePlane.dist), "nonfinite face plane");
        takeIndoorWords(faces, &offset, face.numVertices, base.vertices.size());
        takeIndoorWords(faces, &offset, 1); // Closing vertex and intercept/UV values are not additional consumed links.
        for (int segment = 0; segment < 5; ++segment)
            takeIndoorWords(faces, &offset, face.numVertices + 1);
    }
    offset = 0;
    size_t lightOffset = 0;
    const std::span<const uint16_t> sectors(base.sectorData);
    const std::span<const uint16_t> lights(base.sectorLightData);
    for (const auto &sector : base.sectors) {
        requireIndoorGeometry(sector.numPortals >= 0 && sector.numNonBspFaces <= sector.numFaces, "sector face counts");
        for (size_t count : {sector.numFloors, sector.numWalls, sector.numCeilings})
            takeIndoorWords(sectors, &offset, count, base.faces.size());
        takeIndoorWords(sectors, &offset, sector.numFluids);
        takeIndoorWords(sectors, &offset, sector.numPortals, base.faces.size());
        takeIndoorWords(sectors, &offset, sector.numFaces, base.faces.size());
        takeIndoorWords(sectors, &offset, sector.numCogs);
        takeIndoorWords(sectors, &offset, sector.numDecorations, base.decorations.size());
        takeIndoorWords(sectors, &offset, sector.numMarkers);
        takeIndoorWords(lights, &lightOffset, sector.numLights, base.lights.size());
        validateIndoorBsp(base, sector);
    }
    requireIndoorGeometry(base.mapOutlines.size() <= delta.visibleOutlines.size() * 8, "outline visibility capacity");
    for (const auto &outline : base.mapOutlines)
        requireIndoorGeometry(outline.uVertex1ID < base.vertices.size() && outline.uVertex2ID < base.vertices.size() &&
            outline.uFace1ID < base.faces.size() && outline.uFace2ID < base.faces.size(), "outline reference");
    for (const auto &spawn : base.spawnPoints)
        requireIndoorGeometry(spawn.type == std::to_underlying(OBJECT_Actor) || spawn.type == std::to_underlying(OBJECT_Sprite),
                              "spawn reconstruction type");
    validateIndoorDoors(base, delta);
}
