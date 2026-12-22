#pragma once

#include <optional>
#include <string_view>

#include "Library/Geometry/Point.h"

/**
 * The world map page of the map book, which shows the current title's Town Portal map.
 */
struct WorldMapPage {
    std::string_view background;
    Pointi position;
};

/**
 * Where the world map page marks the party.
 */
struct WorldMapMarker {
    Pointi position; // Center of the party's arrow.
    std::optional<int> town; // Town Portal town whose art lights up the party's region, MM7 and MM8 only.
};

/**
 * @return                              The world map page of the current title.
 */
const WorldMapPage &worldMapPage();

/**
 * A map with a place on the page gets the marker. A dungeon without one passes it to the first map with a place that
 * its exits lead to, through other dungeons if needed. MM6 places the party inside its map, MM7 and MM8 mark the map
 * as a whole.
 *
 * @return                              Where the world map page marks the party, or nothing when that map has no place
 *                                      on the page.
 */
std::optional<WorldMapMarker> worldMapMarker();
