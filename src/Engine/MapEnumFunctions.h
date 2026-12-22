#pragma once

#include "Utility/Segment.h"

#include "GameTitle.h"
#include "MapEnums.h"

/**
 * Is map an outdoor map?
 */
inline bool isMapOutdoor(MapId mapid) {
    return mapid >= MAP_EMERALD_ISLAND && mapid <= MAP_SHOALS && mapid != MAP_PIT && mapid != MAP_CELESTE;
}

/**
 * Is map an indoor map?
 */
inline bool isMapIndoor(MapId mapid) {
    return (mapid >= MAP_DRAGON_CAVES && mapid <= MAP_ARENA) || mapid == MAP_PIT || mapid == MAP_CELESTE;
}

inline constexpr MapId MM6_MAP_LAST_OUTDOOR = static_cast<MapId>(15); // MM6 mapstats.txt lists its 15 outdoor maps first.
inline constexpr MapId MM6_MAP_LAST = static_cast<MapId>(67); // Then its 52 indoor maps.

inline constexpr MapId MM8_MAP_LAST_OUTDOOR = static_cast<MapId>(15); // MM8 mapstats.txt lists its outdoor maps first.
inline constexpr MapId MM8_MAP_PLANE_OF_EARTH = static_cast<MapId>(10); // ElemE.blv, the one indoor map among them.
inline constexpr MapId MM8_MAP_PLANE_OF_WATER = static_cast<MapId>(12); // ElemW.odm.
inline constexpr MapId MM8_MAP_LAST = static_cast<MapId>(61); // Then its 46 dungeons.

/**
 * @param title                         Game title that numbered `mapid`.
 * @param mapid                         Map to check.
 * @return                              Whether the map is an outdoor map. MM6 and MM8 map IDs don't follow the MM7 enum.
 */
inline bool isMapOutdoor(GameTitle title, MapId mapid) {
    if (title == GameTitle::MM6)
        return mapid >= MAP_FIRST && mapid <= MM6_MAP_LAST_OUTDOOR;
    if (title == GameTitle::MM8)
        return mapid >= MAP_FIRST && mapid <= MM8_MAP_LAST_OUTDOOR && mapid != MM8_MAP_PLANE_OF_EARTH;
    return isMapOutdoor(mapid);
}

/**
 * @param title                         Game title that numbered `mapid`.
 * @param mapid                         Map to check.
 * @return                              Whether the map is an indoor map. MM6 and MM8 map IDs don't follow the MM7 enum.
 */
inline bool isMapIndoor(GameTitle title, MapId mapid) {
    if (title == GameTitle::MM6)
        return mapid > MM6_MAP_LAST_OUTDOOR && mapid <= MM6_MAP_LAST;
    if (title == GameTitle::MM8)
        return mapid == MM8_MAP_PLANE_OF_EARTH || (mapid > MM8_MAP_LAST_OUTDOOR && mapid <= MM8_MAP_LAST);
    return isMapIndoor(mapid);
}

/**
 * Is map an outdoor underwater map (requires wetsuit etc.)?
 */
inline bool isMapUnderwater(MapId mapid) {
    return mapid == MAP_SHOALS;
}

/**
 * @param title                         Game title that numbered `mapid`.
 * @param mapid                         Map to check.
 * @return                              Whether the party is underwater on the map. MM6 has no underwater map, and
 *                                      MM8-Rel.exe 0x4640EF names the Plane of Water as its one.
 */
inline bool isMapUnderwater(GameTitle title, MapId mapid) {
    if (title == GameTitle::MM6)
        return false;
    if (title == GameTitle::MM8)
        return mapid == MM8_MAP_PLANE_OF_WATER;
    return isMapUnderwater(mapid);
}

/**
 * Is hirelings interactions are forbidden on this map?
 */
inline bool isHirelingsBlockedOnMap(MapId mapid) {
    return (mapid == MAP_SHOALS) || (mapid == MAP_LINCOLN);
}

inline bool isHirelingsBlockedOnMap(GameTitle title, MapId mapid) {
    return title == GameTitle::MM7 && isHirelingsBlockedOnMap(mapid); // MM6 and MM8 map IDs don't follow the MM7 enum.
}

inline Segment<MapId> allMaps() {
    return {MAP_FIRST, MAP_LAST};
}
