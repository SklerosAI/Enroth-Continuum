#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

#include "Engine/Engine.h"
#include "Engine/Evt/Processor.h"
#include "Engine/LocalizationEnums.h"
#include "Engine/MM6/MM6Executable.h"
#include "Engine/MM6/MM6PlayerSpell.h"
#include "Engine/Spells/SpellEnums.h"
#include "Engine/MapEnums.h"
#include "Engine/Party.h"
#include "Engine/PartyPlacement.h"

#include "Core/Time/Duration.h"

#include "Library/Geometry/Point.h"
#include "Library/Geometry/Rect.h"

#include "Utility/String/Ascii.h"
#include "Library/Geometry/Vec.h"

namespace mm6 {

inline constexpr SpellId SPELL_TOWN_PORTAL = static_cast<SpellId>(31);

struct TownPortalDestination {
    MapId map = MAP_INVALID;
    Vec3f position;
    int yaw = 0;
    int pitch = 0;
};

inline constexpr int TOWN_PORTAL_TOWN_COUNT = 6;
inline constexpr MapId MAP_NEW_SORPIGAL = static_cast<MapId>(15);

/**
 * @offset 0x4C1F98
 *
 * @return                              The six Town Portal towns, rows of 20 bytes in `MM6.exe`: x, y and z as int32,
 *                                      yaw and pitch as int16, then the `mapstats.txt` row as int16.
 */
inline const std::array<TownPortalDestination, TOWN_PORTAL_TOWN_COUNT> &townPortalDestinations() {
    static const std::array<TownPortalDestination, TOWN_PORTAL_TOWN_COUNT> result = [] {
        const Executable &exe = executable();
        std::array<TownPortalDestination, TOWN_PORTAL_TOWN_COUNT> rows;
        for (int i = 0; i < TOWN_PORTAL_TOWN_COUNT; i++) {
            const std::uint32_t row = 0x4C1F98 + 20 * i;
            rows[i].position = Vec3f(exe.i32(row), exe.i32(row + 4), exe.i32(row + 8));
            rows[i].yaw = exe.i16(row + 12);
            rows[i].pitch = exe.i16(row + 14);
            rows[i].map = static_cast<MapId>(exe.i16(row + 16));
        }
        return rows;
    }();
    return result;
}

inline bool isTownPortalTown(MapId map) {
    return std::ranges::contains(townPortalDestinations(), map, &TownPortalDestination::map);
}

/**
 * Remembers the town the party is in when it walks into a house, as MM6.exe does for any house it enters, open or not.
 *
 * @offset 0x43C3D8
 *
 * @param currentMap                    Map the party is on.
 * @param[in,out] lastTown              The party's last town, left alone outside the six towns.
 */
inline void recordTownVisit(MapId currentMap, MapId *lastTown) {
    if (isTownPortalTown(currentMap))
        *lastTown = currentMap;
}

/**
 * @offset 0x425D5C
 *
 * @param lastTown                      The party's last town.
 * @return                              Where Normal and Expert Town Portal take the party, New Sorpigal when no town
 *                                      was recorded.
 */
inline const TownPortalDestination &lastTownDestination(MapId lastTown) {
    const auto &rows = townPortalDestinations();
    const MapId town = isTownPortalTown(lastTown) ? lastTown : MAP_NEW_SORPIGAL;
    return *std::ranges::find(rows, town, &TownPortalDestination::map);
}

/**
 * @offset 0x42E5EC
 *
 * @param button                        Town button of the Master Town Portal screen, 0 to 5.
 * @return                              The town it leads to.
 */
inline const TownPortalDestination &townPortalMenuDestination(int button) {
    constexpr std::array<int, TOWN_PORTAL_TOWN_COUNT> rows = {3, 2, 4, 1, 0, 5};
    return townPortalDestinations()[rows[button]];
}

/**
 * @offset 0x42E4CC
 *
 * @param button                        Town button of the Master Town Portal screen, 0 to 5.
 * @return                              The `global.txt` name of its town for the hover text.
 */
inline LstrId townPortalMenuName(int button) {
    constexpr std::array<int, TOWN_PORTAL_TOWN_COUNT> names = {546, 554, 552, 547, 549, 551};
    return static_cast<LstrId>(names[button]);
}

/**
 * @offset 0x40DD34
 *
 * @param button                        Town button of the Master Town Portal screen, 0 to 5.
 * @return                              Its hit box. `MM6.exe` keeps the x, y, width and height of the six buttons in
 *                                      four int16 tables.
 */
inline Recti townPortalMenuButton(int button) {
    const Executable &exe = executable();
    return Recti(exe.i16(0x4BCAE4 + 2 * button), exe.i16(0x4BCAF0 + 2 * button), exe.i16(0x4BCAFC + 2 * button),
                 exe.i16(0x4BCB08 + 2 * button));
}

/**
 * Moves the party to a Town Portal town or a beacon. On the map the party is on it just stands there, as in MM6.exe,
 * otherwise the map changes with an autosave.
 *
 * @param map                           Target map.
 * @param position                      Where the party stands.
 * @param yaw                           Where it looks.
 * @param pitch                         How far up it looks.
 */
inline void travelTo(MapId map, Vec3f position, int yaw, int pitch) {
    if (engine->_currentLoadedMapId == map) {
        pParty->pos = position;
        pParty->uFallStartZ = position.z;
        pParty->_viewYaw = yaw;
        pParty->_viewPitch = pitch;
        return;
    }
    onMapLeave();
    startMapTransition(MapDestination(map, PartyPlacement(position, yaw, pitch, 0)));
}

/**
 * @offset 0x425FAF
 *
 * @param mapFileName                   File name of the map the party is on.
 * @return                              Whether Lloyd's Beacon fails there. `MM6.exe` names the two maps.
 */
inline bool lloydsBeaconFailsOn(std::string_view mapFileName) {
    const Executable &exe = executable();
    for (std::uint32_t address : {0x4BE360u, 0x4BE354u})
        if (ascii::noCaseEquals(mapFileName, exe.string(address).value()))
            return true;
    return false;
}

/**
 * @offset 0x425F6D
 *
 * @param mastery                       Mastery of the cast.
 * @param spellLevel                    Skill level of the cast.
 * @return                              How long a beacon set by the cast lasts: an hour per level at Normal, a day at
 *                                      Expert and a week at Master.
 */
inline Duration lloydsBeaconDuration(Mastery mastery, int spellLevel) {
    switch (masteryRank(mastery)) {
        case 1: return Duration::fromHours(spellLevel);
        case 2: return Duration::fromDays(spellLevel);
        default: return Duration::fromDays(7 * spellLevel);
    }
}

/**
 * @offset 0x40DC48
 *
 * @param waterMastery                  The caster's own Water Magic mastery, whatever the cast's.
 * @return                              Beacon slots the caster's book shows, 1, 3 or 5.
 */
inline int lloydsBeaconSlots(Mastery waterMastery) {
    if (waterMastery == MASTERY_MASTER)
        return 5;
    return waterMastery == MASTERY_EXPERT ? 3 : 1;
}

/**
 * @offset 0x40C9B6
 *
 * @param slot                          Beacon slot, 0 to 4.
 * @return                              Top left of the slot's 92 by 68 picture. `MM6.exe` keeps it as `y * 640 + x`.
 */
inline Pointi lloydsBeaconSlotPosition(int slot) {
    const int packed = executable().i32(0x4BCABC + 4 * slot);
    return Pointi(packed % 640, packed / 640);
}

/**
 * @param slot                          Beacon slot, 0 to 4.
 * @return                              Top left of the frame around the slot's picture.
 */
inline Pointi lloydsBeaconFramePosition(int slot) {
    const int packed = executable().i32(0x4BCAD0 + 4 * slot);
    return Pointi(packed % 640, packed / 640);
}

/**
 * A Lloyd's Beacon cast waiting for the player to pick a slot.
 */
struct LloydsBeaconCast {
    Duration duration;
    int mana = 0;
    Duration recovery;
};

/**
 * @return                              The last Lloyd's Beacon cast, which the beacon book acts on. `MM6.exe` keeps
 *                                      these in globals the cast fills at 0x42604D.
 */
inline LloydsBeaconCast &pendingLloydsBeaconCast() {
    static LloydsBeaconCast cast;
    return cast;
}

/**
 * @return                              Spell recovery of the last Master Town Portal cast. With
 *                                      `gameplay.fix_travel_spells` the caster recovers once a town is picked.
 */
inline Duration &pendingTownPortalRecovery() {
    static Duration recovery;
    return recovery;
}

} // namespace mm6
