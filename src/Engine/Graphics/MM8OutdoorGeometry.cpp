#include "MM8OutdoorGeometry.h"

#include <array>
#include <cstdint>
#include <utility>
#include <limits>

#include "Engine/Graphics/FaceEnums.h"
#include "Engine/Graphics/MM8OutdoorTiles.h"
#include "Engine/Pid.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Tables/TileTable.h"

#include "Utility/Exception.h"

static void requireOutdoorGeometry(bool valid, const char *field) {
    if (!valid)
        throw Exception("MM8 outdoor geometry has an invalid {}", field);
}

static void validateModelAxis(int32_t minimum, int32_t maximum) {
    const int64_t sum = static_cast<int64_t>(minimum) + maximum;
    const int64_t difference = static_cast<int64_t>(maximum) - minimum;
    // Reconstruction recomputes the sphere through BBoxi::center/size using signed-int addition/subtraction.
    requireOutdoorGeometry(sum >= std::numeric_limits<int>::min() && sum <= std::numeric_limits<int>::max() &&
        difference >= 0 && difference <= std::numeric_limits<int>::max(), "model bounding-box arithmetic");
}

void validateMM8OutdoorGeometry(const OutdoorLocation_MM8 &base, const OutdoorDelta_MM8 &delta) {
    (void)mm8::outdoorTileTable(static_cast<unsigned char>(base.description.back()));
    requireOutdoorGeometry(base.models.size() == base.modelExtras.size(), "model segment count");
    requireOutdoorGeometry(base.normalCount == base.normals.size(), "normal segment count");
    requireOutdoorGeometry(base.decorations.size() == base.decorationNames.size(), "decoration-name count");
    requireOutdoorGeometry(base.decorationPidList.size() <= static_cast<size_t>(std::numeric_limits<int>::max()), "decoration list width");
    size_t totalFaces = 0;
    size_t totalVertices = 0;
    for (size_t index = 0; index < base.models.size(); index++) {
        const auto &model = base.models[index];
        const auto &extra = base.modelExtras[index];
        requireOutdoorGeometry(model.numVertices == extra.vertices.size() && model.numFaces == extra.faces.size() &&
            model.numFaces == extra.faceTextures.size() && model.numFaces == extra.facesOrdering.size() &&
            model.numNodes == extra.bspNodes.size(), "model vector shape");
        requireOutdoorGeometry(extra.vertices.size() <= static_cast<size_t>(std::numeric_limits<int>::max()) - totalVertices &&
            extra.faces.size() <= static_cast<size_t>(std::numeric_limits<int>::max()) - totalFaces, "model flattened index width");
        totalVertices += extra.vertices.size();
        totalFaces += extra.faces.size();
        validateModelAxis(model.minX, model.maxX);
        validateModelAxis(model.minY, model.maxY);
        validateModelAxis(model.minZ, model.maxZ);
        for (const auto &face : extra.faces) {
            requireOutdoorGeometry(face.numVertices <= face.vertexIds.size(), "face vertex count");
            requireOutdoorGeometry(face.polygonType <= std::to_underlying(POLYGON_InBetweenCeilingAndWall), "face polygon type");
            for (size_t vertex = 0; vertex < face.numVertices; vertex++)
                requireOutdoorGeometry(face.vertexIds[vertex] >= 0 && static_cast<size_t>(face.vertexIds[vertex]) < extra.vertices.size(),
                                       "face model-vertex reference");
        }
    }
    requireOutdoorGeometry(delta.faceAttributes.size() == totalFaces && delta.decorationFlags.size() == base.decorations.size(),
                           "saved geometry shape");
    for (uint32_t offset : base.decorationMap)
        requireOutdoorGeometry(offset <= base.decorationPidList.size(), "decoration grid list offset");
    for (uint16_t raw : base.decorationPidList) {
        const Pid pid = Pid::fromPacked(raw);
        // Current outdoor collision traverses bounded lists, consumes decoration PIDs, and ignores other roles.
        if (pid.type() == OBJECT_Decoration)
            requireOutdoorGeometry(static_cast<size_t>(pid.id()) < base.decorations.size(), "decoration PID reference");
    }
    for (const auto &spawn : base.spawnPoints)
        requireOutdoorGeometry(spawn.type == std::to_underlying(OBJECT_Actor) || spawn.type == std::to_underlying(OBJECT_Sprite),
                               "spawn reconstruction type");
}

void validateMM8OutdoorGeometry(const OutdoorLocation_MM8 &base, const OutdoorDelta_MM8 &delta, const TileTable &selectedTiles) {
    validateMM8OutdoorGeometry(base, delta);
    if (!selectedTiles.tileCount() || selectedTiles.tileCount() > static_cast<size_t>(std::numeric_limits<int16_t>::max()) + 1)
        throw Exception("Restored MM8 terrain needs a representable explicit tile bank");
    std::array<int, 4> tileBases;
    for (size_t i = 0; i < tileBases.size(); i++)
        tileBases[i] = base.tileTypes[i].tileId;
    // Reconstruction consumes127 square cells; the final native row/column remain unconsumed backing.
    for (int y = 0; y < 127; y++)
        for (int x = 0; x < 127; x++)
            (void)mm8::outdoorTileId(tileBases, base.tileMap[y * 128 + x], selectedTiles.tileCount());
}
