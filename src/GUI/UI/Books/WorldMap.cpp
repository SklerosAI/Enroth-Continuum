#include "WorldMap.h"

#include <algorithm>
#include <array>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Engine/Engine.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/Party.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/mm7_data.h"

#include "GUI/UI/Books/TownPortalBook.h"

#include "Library/Geometry/Rect.h"
#include "Library/Geometry/Size.h"
#include "Library/Geometry/Vec.h"

#include "Utility/Exception.h"
#include "Utility/String/Ascii.h"

/**
 * A map with a place of its own on the MM7 or MM8 world map page.
 */
struct WorldMapRegion {
    std::string_view map;
    Pointi center; // Where the page marks the map, unless a Town Portal town lights it up.
    std::optional<int> town; // Town Portal town whose art lies on the map, the marker goes to the art's center.
};

/**
 * MM7's regions on its Town Portal map. A region without a town stands where TownPortalBook.cpp puts its cheat
 * destination for the region.
 */
static constexpr std::array<WorldMapRegion, 15> mm7Regions = {{
    {"out01.odm", {38, 141}, {}},
    {"out02.odm", {}, 0},
    {"out03.odm", {}, 2},
    {"out04.odm", {}, 1},
    {"out05.odm", {243, 122}, {}},
    {"out06.odm", {166, 280}, {}},
    {"d25.blv", {}, 4}, // This and d26 are dungeons in MM7's map table.
    {"d26.blv", {}, 5},
    {"out09.odm", {29, 200}, {}},
    {"out10.odm", {}, 3},
    {"out11.odm", {279, 301}, {}},
    {"out12.odm", {374, 177}, {}},
    {"out13.odm", {86, 200}, {}},
    {"out14.odm", {239, 35}, {}},
    {"out15.odm", {169, 35}, {}},
}};

/**
 * MM8's outdoor maps on its Town Portal map. A map without a town stands next to its neighbours in MM8-Rel.exe's
 * border table.
 */
static constexpr std::array<WorldMapRegion, 9> mm8Regions = {{
    {"out01.odm", {}, 5},
    {"out02.odm", {}, 1},
    {"out03.odm", {}, 0},
    {"out04.odm", {440, 60}, {}}, // East of out03 and north of out06.
    {"out05.odm", {160, 220}, {}}, // West of out02 and north of out08.
    {"out06.odm", {}, 4},
    {"out07.odm", {150, 90}, {}}, // West of out03 and north of out05.
    {"out08.odm", {}, 2}, // Its town is a dungeon entrance.
    {"out13.odm", {}, 3},
}};

/**
 * MM6's outdoor maps form a five by three grid on its Town Portal map, from `outa1` in the north-west to `oute3` in the
 * south-east. The grid is fitted to the hit boxes of MM6.exe's six Town Portal towns.
 */
static constexpr Pointi mm6FirstMapCenter = {88, 116};
static constexpr Sizei mm6MapSpan = {75, 79};

static constexpr int maxDungeonHops = 8;

const WorldMapPage &worldMapPage() {
    static constexpr WorldMapPage mm8Page = {"townport", {0, 0}};
    static constexpr WorldMapPage page = {"townport", {8, 8}};
    return engine->gameTitle() == GameTitle::MM8 ? mm8Page : page;
}

static std::optional<Pointi> mm6MapCenter(std::string_view map) {
    if (map.size() != 9 || !map.starts_with("out") || !map.ends_with(".odm") || map[3] < 'a' || map[3] > 'e' || map[4] < '1' || map[4] > '3')
        return std::nullopt;
    return mm6FirstMapCenter + Pointi((map[3] - 'a') * mm6MapSpan.w, (map[4] - '1') * mm6MapSpan.h);
}

static const WorldMapRegion *region(std::string_view map) {
    const auto regions = engine->gameTitle() == GameTitle::MM8 ? std::span<const WorldMapRegion>(mm8Regions) : std::span<const WorldMapRegion>(mm7Regions);
    for (const WorldMapRegion &region : regions)
        if (region.map == map)
            return &region;
    return nullptr;
}

static bool hasPlace(std::string_view map) {
    return engine->gameTitle() == GameTitle::MM6 ? mm6MapCenter(map).has_value() : region(map) != nullptr;
}

static std::optional<WorldMapMarker> markerAt(std::string_view map, Vec2i position) {
    if (engine->gameTitle() == GameTitle::MM6) {
        const std::optional<Pointi> center = mm6MapCenter(map);
        if (!center)
            return std::nullopt;
        const int span = 2 * static_cast<int>(maxPartyAxisDistance);
        return WorldMapMarker{*center + Pointi(position.x * mm6MapSpan.w / span, -position.y * mm6MapSpan.h / span), std::nullopt};
    }
    const WorldMapRegion *place = region(map);
    if (!place)
        return std::nullopt;
    if (!place->town)
        return WorldMapMarker{place->center, std::nullopt};
    const auto [icon, iconPosition] = townPortalTownIcon(*place->town);
    return WorldMapMarker{Recti(iconPosition, icon->size()).center(), place->town};
}

static bool isKnownMap(std::string_view map) {
    for (const MapData &info : pMapTable->pInfos)
        if (info.fileName == map)
            return true;
    return false;
}

std::optional<WorldMapMarker> worldMapMarker() {
    if (engine->_currentLoadedMapId == MAP_INVALID)
        return std::nullopt;
    const std::string current = ascii::toLower(pMapTable->pInfos[engine->_currentLoadedMapId].fileName);
    if (hasPlace(current) || uCurrentlyLoadedLevelType == LEVEL_OUTDOOR)
        return markerAt(current, pParty->pos.xy().toInt());

    return std::nullopt;
    std::vector<std::string> dungeons = {current};
    for (size_t i = 0; i < dungeons.size() && i < maxDungeonHops; ++i) {
        EvtProgram loaded;
        EvtProgram *program = &engine->_localEventMap;
        if (i > 0) {
            try {
                loaded = EvtProgram::load(engine->resources()->eventsData(dungeons[i].substr(0, dungeons[i].rfind('.')) + ".evt"), engine->gameTitle());
            } catch (const Exception &) {
                continue; // A map table entry with no events.
            }
            program = &loaded;
        }
        for (const EventTrigger &trigger : program->enumerateTriggers(EVENT_MoveToMap)) {
            const EvtInstruction &move = program->instruction(trigger.eventId, trigger.eventStep);
            const std::string target = ascii::toLower(move.str);
            if (hasPlace(target))
                return markerAt(target, Vec2i(move.data.move_map_descr.x, move.data.move_map_descr.y)); // Where the exit puts the party.
            if (target.ends_with(".blv") && isKnownMap(target) && !std::ranges::contains(dungeons, target))
                dungeons.push_back(target);
        }
    }
    return std::nullopt;
}
