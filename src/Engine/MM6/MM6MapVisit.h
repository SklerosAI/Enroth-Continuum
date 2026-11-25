#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <span>
#include <string>
#include <string_view>

#include "Core/Time/Duration.h"
#include "Core/Time/Time.h"

#include "Engine/Evt/EvtEnums.h"

namespace mm6 {

/**
 * @param deltaBytes                    Decoded `.ddm` or `.dlv` delta. Its last 56 bytes are the visit block: the last
 *                                      visit time, then the sky name shown on that visit and the fog fields.
 * @return                              When the party last left the map, zero for a map it never left.
 */
Time mapLastVisit(std::span<const std::uint8_t> deltaBytes);

/**
 * @param deltaBytes                    Decoded `.ddm` delta.
 * @return                              Sky bitmap name stored in the visit block.
 */
std::string mapVisitSky(std::span<const std::uint8_t> deltaBytes);

/**
 * Writes the visit block the way MM6 does each time it saves the map's delta, when the party leaves the map and when
 * the game is saved. Its other fields keep their bytes.
 *
 * @param[in,out] deltaBytes            Decoded `.ddm` or `.dlv` delta.
 * @param leaveTime                     Party's playing time.
 * @param sky                           Sky bitmap shown on this visit, empty for an indoor map, which keeps its bytes.
 */
void recordMapVisit(std::span<std::uint8_t> deltaBytes, Time leaveTime, std::string_view sky);

/**
 * First alarm an MM6 map load gives an `OnTimer` or `OnLongTimer` trigger that has no half-minute interval.
 *
 * @param trigger                       `EVENT_OnTimer` or `EVENT_OnLongTimer`.
 * @param interval                      One year, 28 days, 7 days or one day.
 * @param timeInsideDay                 Time of day a daily timer goes off at.
 * @param lastVisit                     When the party last left the map, zero for a map it never left.
 * @param now                           Party's playing time.
 * @return                              Zero for an `OnLongTimer` on a first visit or a day or more after the last one.
 *                                      Otherwise the same time one interval later, or for a daily timer the time of day
 *                                      tomorrow.
 */
Time mapTimerFirstAlarm(EvtOpcode trigger, Duration interval, Duration timeInsideDay, Time lastVisit, Time now);

/**
 * When each map's `OnLongTimer` triggers without a half-minute interval last went off, by map file name. One time per
 * interval, a year, 28 days, 7 days and a day, in that order. Zero for an interval that never went off.
 */
using MapTimerFirings = std::map<std::string, std::array<Time, 4>, std::less<>>;

/**
 * @return                              Timer firings of the running session, kept for `fix_map_timers`.
 */
MapTimerFirings &mapTimerFirings();

/**
 * @param interval                      One year, 28 days, 7 days or one day.
 * @return                              Index of the interval in a `MapTimerFirings` entry.
 */
int mapTimerIntervalIndex(Duration interval);

/**
 * First alarm an MM6 map load gives an `OnTimer` or `OnLongTimer` trigger that has no half-minute interval, the way the
 * GrayFace patch's timer fix gives it.
 *
 * @param trigger                       `EVENT_OnTimer` or `EVENT_OnLongTimer`.
 * @param interval                      One year, 28 days, 7 days or one day.
 * @param timeInsideDay                 Time of day a daily timer goes off at.
 * @param lastVisit                     When the party last left the map, zero for a map it never left.
 * @param lastFiring                    When the map's `OnLongTimer` triggers with this interval last went off, zero for
 *                                      never.
 * @param now                           Party's playing time.
 * @return                              For an `OnLongTimer`, zero on a first visit, otherwise one interval after its last
 *                                      firing, or after the last visit when it has no firing within an interval of that
 *                                      visit. For a daily `OnTimer`, its time of day today, or tomorrow once that has
 *                                      passed. For any other `OnTimer`, one interval from now.
 */
Time mapTimerFirstAlarmAfterLastFiring(EvtOpcode trigger, Duration interval, Duration timeInsideDay, Time lastVisit, Time lastFiring,
                                       Time now);

/**
 * @param alarm                         Alarm of an `OnLongTimer` without a half-minute interval that just went off.
 * @param interval                      Its interval.
 * @param now                           Party's playing time.
 * @return                              Its next alarm, one interval after this one, or one interval from now when the
 *                                      party missed more than one.
 */
Time longTimerNextAlarm(Time alarm, Duration interval, Time now);

/**
 * @param timeInsideDay                 Time of day a daily `OnTimer` goes off at. Its hour can be past 23.
 * @param now                           Party's playing time, when the timer just went off.
 * @return                              Its next alarm the way the GrayFace patch's timer fix sets it, the time of day
 *                                      counted from today's midnight, or a day later once that has passed. So a timer
 *                                      whose hour is past 23 comes back every hour / 24 days.
 */
Time dailyTimerNextAlarm(Duration timeInsideDay, Time now);

} // namespace mm6
