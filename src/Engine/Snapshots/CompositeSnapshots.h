#pragma once

#include <optional>
#include <span>
#include <string>
#include <vector>
#include <tuple>
#include <unordered_map>

#include "EntitySnapshots.h"
#include "Library/Geometry/Size.h"
#include "Engine/GameTitle.h"

#include "Utility/Memory/Blob.h"
#include "Utility/Hash.h"

/**
 * @file
 *
 * Snapshots in this header are representations of game binary files, one struct per single file.
 *
 * Struct fields are laid out in the order in which they are laid out in binary files.
 */

class Blob;
class BSPModel;
struct IndoorLocation;
struct OutdoorLocation;
class OutdoorTerrain;
struct SaveGame;
struct SaveGameLite;
struct SpriteFrameTable;

struct IndoorLocation_MM7 {
    BLVHeader_MM7 header;
    std::vector<Vec3s> vertices;
    std::vector<BLVFace_MM7> faces;
    std::vector<int16_t> faceData;
    std::vector<std::array<char, 10>> faceTextures;
    std::vector<BLVFaceExtra_MM7> faceExtras;
    std::vector<std::array<char, 10>> faceExtraTextures;
    std::vector<BLVSector_MM7> sectors;
    std::vector<uint16_t> sectorData;
    std::vector<uint16_t> sectorLightData;
    uint32_t doorCount;
    std::vector<LevelDecoration_MM7> decorations;
    std::vector<std::array<char, 32>> decorationNames;
    std::vector<BLVLight_MM7> lights;
    std::vector<BSPNode_MM7> bspNodes;
    std::vector<SpawnPoint_MM7> spawnPoints;
    std::vector<BLVMapOutline_MM7> mapOutlines;
};

void reconstruct(const IndoorLocation_MM7 &src, IndoorLocation *dst);
void deserialize(InputStream &src, IndoorLocation_MM7 *dst);


/**
 * An MM8 indoor map. Its sector and light records are wider than MM7's. They are kept here in their MM7 form, with
 * the MM8 light groups beside them.
 */
struct IndoorLocation_MM8 : IndoorLocation_MM7 {
    std::vector<int32_t> lightGroups;
};

void reconstruct(const IndoorLocation_MM8 &src, IndoorLocation *dst);
void deserialize(InputStream &src, IndoorLocation_MM8 *dst);


struct IndoorDelta_MM7 {
    LocationHeader_MM7 header;
    std::array<char, 875> visibleOutlines;
    std::vector<uint32_t> faceAttributes;
    std::vector<uint16_t> decorationFlags;
    std::vector<Actor_MM7> actors;
    std::vector<SpriteObject_MM7> spriteObjects;
    std::vector<Chest_MM7> chests;
    std::vector<BLVDoor_MM7> doors;
    std::vector<int16_t> doorsData;
    PersistentVariables_MM7 eventVariables;
    int64_t lastVisitTime;
    MapWeather_MM7 weather; // Not used, indoor maps have no weather.
};

void snapshot(const IndoorLocation &src, IndoorDelta_MM7 *dst);
void reconstruct(const IndoorDelta_MM7 &src, IndoorLocation *dst);
void serialize(const IndoorDelta_MM7 &src, OutputStream *dst);
void deserialize(InputStream &src, IndoorDelta_MM7 *dst, ContextTag<IndoorLocation_MM7> ctx);


/**
 * An MM8 indoor map delta. Its actors are wider than MM7's and are kept here in their MM7 form. MM8 adds the automap
 * notes after the weather.
 */
struct IndoorDelta_MM8 : IndoorDelta_MM7 {
    std::vector<ActorExtraBuffs_MM8> actorExtraBuffs; // One per entry in `actors`.
    // One per semantic sprite, or empty for an explicit all-semantic baseline. Unknown native spell provenance.
    std::vector<std::optional<int32_t>> opaqueSpriteSpellIds;
    std::array<MapNote_MM8, 100> mapNotes;
    std::optional<int32_t> mapNoteCount; // MM8-Rel.exe writes it, the deltas in games.lod don't have it.
};

void snapshot(const IndoorLocation &src, IndoorDelta_MM8 *dst);
void reconstruct(const IndoorDelta_MM8 &src, IndoorLocation *dst);

/**
 * Explicit MM8 item-owner route. Stages snapshot output and preflights all item owners, extra buffs and map-note
 * storage before runtime item publication. Other map/body reconstruction still follows the existing loader.
 * Default live map entry points stay separate until every reachable item producer supplies native backing.
 */
void snapshot(const IndoorLocation &src, IndoorDelta_MM8 *dst, const MM8InventoryContext &context,
              std::span<const Sizei> chestSizes);
void reconstruct(const IndoorDelta_MM8 &src, IndoorLocation *dst, const MM8InventoryContext &context,
                 std::span<const Sizei> chestSizes);
/**
 * Validates the delta against its detached raw base and stages all MM8 item owners without publishing globals.
 * This is not a resource-table/reference validator for every actor, sprite or base-map field.
 */
void validateMM8MapDelta(const IndoorLocation_MM8 &base, const IndoorDelta_MM8 &delta,
                         const MM8InventoryContext &context, std::span<const Sizei> chestSizes);
void serialize(const IndoorDelta_MM8 &src, OutputStream *dst);
void deserialize(InputStream &src, IndoorDelta_MM8 *dst, ContextTag<IndoorLocation_MM7> ctx);


struct BSPModelExtras_MM7 {
    std::vector<Vec3i> vertices;
    std::vector<ODMFace_MM7> faces;
    std::vector<uint16_t> facesOrdering; // Seems to be filled either with zeros or garbage, not used in OE.
    std::vector<BSPNode_MM7> bspNodes;
    std::vector<std::array<char, 10>> faceTextures;
};

void reconstruct(std::tuple<const BSPModelData_MM7 &, const BSPModelExtras_MM7 &> src, BSPModel *dst,
                 std::vector<Vec3f> *vertices, std::vector<BLVFace> *faces);


struct OutdoorLocation_MM7 {
    std::array<char, 32> name; // Always "blank" in MM7 data.
    std::array<char, 32> fileName; // Always "default.odm" in MM7 data.
    std::array<char, 32> description; // Always "MM6 Outdoor v1.00" or "MM6 Outdoor v7.00" in MM7 data.
    std::array<char, 32> skyTexture;
    std::array<char, 32> groundTilesetUnused;
    std::array<OutdoorTileType_MM7, 4> tileTypes;
    std::array<uint8_t, 128 * 128> heightMap;
    std::array<uint8_t, 128 * 128> tileMap;
    std::array<uint8_t, 128 * 128> attributeMap;
    uint32_t normalCount; // Number of elements in `normals`.
    std::array<uint32_t , 128 * 128 * 2> someOtherMap; // Not used in OE, not even sure what this is.
    std::array<uint16_t, 128 * 128 * 2> normalMap; // Indices into `normals`, unused as we recalculate normals on load.
    std::vector<Vec3f> normals;
    std::vector<BSPModelData_MM7> models;
    std::vector<BSPModelExtras_MM7> modelExtras;
    std::vector<LevelDecoration_MM7> decorations;
    std::vector<std::array<char, 32>> decorationNames;
    std::vector<uint16_t> decorationPidList;
    std::array<uint32_t, 128 * 128> decorationMap;
    std::vector<SpawnPoint_MM7> spawnPoints;
};

void reconstruct(const OutdoorLocation_MM7 &src, OutdoorTerrain *dst, GameTitle gameTitle = GameTitle::MM7);
void reconstruct(const OutdoorLocation_MM7 &src, OutdoorLocation *dst, GameTitle gameTitle = GameTitle::MM7);
void deserialize(InputStream &src, OutdoorLocation_MM7 *dst);


/**
 * An MM8 outdoor map, MM7's layout with one more field after the tile types. The last byte of `description` picks
 * the tile table, 0 for `dtile.bin`, 1 for `dtile2.bin` and 2 for `dtile3.bin`.
 */
struct OutdoorLocation_MM8 : OutdoorLocation_MM7 {
    uint32_t unk_0; // Zero in every shipped MM8 map.
};

void deserialize(InputStream &src, OutdoorLocation_MM8 *dst);

struct OutdoorDelta_MM7 {
    LocationHeader_MM7 header;
    std::array<std::array<uint8_t, 11>, 88> fullyRevealedCells;
    std::array<std::array<uint8_t, 11>, 88> partiallyRevealedCells;
    std::vector<uint32_t> faceAttributes;
    std::vector<uint16_t> decorationFlags;
    std::vector<Actor_MM7> actors;
    std::vector<SpriteObject_MM7> spriteObjects;
    std::vector<Chest_MM7> chests;
    PersistentVariables_MM7 eventVariables;
    int64_t lastVisitTime;
    MapWeather_MM7 weather;
};

void snapshot(const OutdoorLocation &src, OutdoorDelta_MM7 *dst);
void reconstruct(const OutdoorDelta_MM7 &src, OutdoorLocation *dst);
void serialize(const OutdoorDelta_MM7 &src, OutputStream *dst);
void deserialize(InputStream &src, OutdoorDelta_MM7 *dst, ContextTag<OutdoorLocation_MM7> ctx);


/**
 * An MM8 outdoor map delta, laid out like `IndoorDelta_MM8` against `OutdoorDelta_MM7`.
 */
struct OutdoorDelta_MM8 : OutdoorDelta_MM7 {
    std::vector<ActorExtraBuffs_MM8> actorExtraBuffs; // One per entry in `actors`.
    // One per semantic sprite, or empty for an explicit all-semantic baseline. Unknown native spell provenance.
    std::vector<std::optional<int32_t>> opaqueSpriteSpellIds;
    std::array<MapNote_MM8, 100> mapNotes;
    std::optional<int32_t> mapNoteCount; // MM8-Rel.exe writes it, the deltas in games.lod don't have it.
};

void snapshot(const OutdoorLocation &src, OutdoorDelta_MM8 *dst);
void reconstruct(const OutdoorDelta_MM8 &src, OutdoorLocation *dst);

/**
 * Explicit MM8 item-owner route. Stages snapshot output and preflights all item owners, extra buffs and map-note
 * storage before runtime item publication. Other map/body reconstruction still follows the existing loader.
 * Default live map entry points stay separate until every reachable item producer supplies native backing.
 */
void snapshot(const OutdoorLocation &src, OutdoorDelta_MM8 *dst, const MM8InventoryContext &context,
              std::span<const Sizei> chestSizes);
void reconstruct(const OutdoorDelta_MM8 &src, OutdoorLocation *dst, const MM8InventoryContext &context,
                 std::span<const Sizei> chestSizes);
/** @see validateMM8MapDelta(const IndoorLocation_MM8 &, const IndoorDelta_MM8 &, const MM8InventoryContext &, std::span<const Sizei>) */
void validateMM8MapDelta(const OutdoorLocation_MM8 &base, const OutdoorDelta_MM8 &delta,
                         const MM8InventoryContext &context, std::span<const Sizei> chestSizes);
void serialize(const OutdoorDelta_MM8 &src, OutputStream *dst);
void deserialize(InputStream &src, OutdoorDelta_MM8 *dst, ContextTag<OutdoorLocation_MM7> ctx);


struct SaveGame_MM7 {
    SaveGameHeader_MM7 header; // In header.bin.
    Party_MM7 party; // In party.bin.
    Timer_MM7 eventTimer; // In clock.bin.
    ActiveOverlayList_MM7 overlays; // In overlay.bin.
    std::array<NPCData_MM7, 501> npcData; // In npcdata.bin.
    std::array<uint16_t, 51> npcGroups; // In npcgroup.bin.
    std::unordered_map<std::string, Blob> mapDeltas; // Map deltas by name (e.g. "out01.ddm", "d29.dlv").
    std::unordered_map<std::pair<int, int>, Blob> lloydImages; // Lloyd's Beacon images as PCX blobs, by {playerIndex, beaconIndex}.
    Blob thumbnail; // In image.pcx - save thumbnail.
};

void snapshot(const SaveGame &src, SaveGame_MM7 *dst);
void reconstruct(const SaveGame_MM7 &src, SaveGame *dst);
void serialize(const SaveGame_MM7 &src, Blob *dst);
void deserialize(const Blob &src, SaveGame_MM7 *dst);


struct SaveGameLite_MM7 {
    SaveGameHeader_MM7 header;
    Blob thumbnail;
};

void reconstruct(const SaveGameLite_MM7 &src, SaveGameLite *dst);
void deserialize(const Blob &src, SaveGameLite_MM7 *dst);


struct SpriteFrameTable_MM6 {
    uint32_t frameCount;
    uint32_t eframeCount;
    std::vector<SpriteFrame_MM6> frames;
    std::vector<uint16_t> eframes;
};

void reconstruct(const SpriteFrameTable_MM6 &src, SpriteFrameTable *dst);
void deserialize(InputStream &src, SpriteFrameTable_MM6 *dst);

struct SpriteFrameTable_MM7 {
    uint32_t frameCount;
    uint32_t eframeCount;
    std::vector<SpriteFrame_MM7> frames;
    std::vector<uint16_t> eframes;
};

void reconstruct(const SpriteFrameTable_MM7 &src, SpriteFrameTable *dst);
void deserialize(InputStream &src, SpriteFrameTable_MM7 *dst);
