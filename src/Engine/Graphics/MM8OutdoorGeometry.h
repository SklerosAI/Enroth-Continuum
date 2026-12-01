#pragma once

class TileTable;
struct OutdoorLocation_MM8;
struct OutdoorDelta_MM8;

/**
 * Pure preflight for references consumed by raw MM8 outdoor reconstruction/collision. No assets, globals or repair.
 * Checks model segment shapes, used face vertices, safe model bounding arithmetic, decoration lookup spans/PIDs,
 * spawn reconstruction types and saved geometry-vector sizes. Unconsumed native normals, BSP-node contents and
 * face-order values remain opaque; decoded allocation bounds and resource-table meanings are separate owners.
 */
void validateMM8OutdoorGeometry(const OutdoorLocation_MM8 &base, const OutdoorDelta_MM8 &delta);

/** The same preflight plus all consumed terrain tile bindings against the caller's already selected MM8 bank. */
void validateMM8OutdoorGeometry(const OutdoorLocation_MM8 &base, const OutdoorDelta_MM8 &delta, const TileTable &selectedTiles);
