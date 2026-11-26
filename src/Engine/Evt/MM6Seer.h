#pragma once

#include <string>

struct Party;

namespace mm6 {

/** The Seer's Pilgrimage topic. MM6.exe answers it itself, global.evt's event 41 is an unfinished stand-in. */
inline constexpr int SEER_PILGRIMAGE_TOPIC = 41;

/** The Seer's topic that returns lost quest items. global.evt has no event 45. */
inline constexpr int SEER_LOST_ITEM_TOPIC = 45;

/**
 * The Seer's Pilgrimage topic, MM6.exe 0x4A2F20 and its text at 0x49784A. The first time it is asked in a month it
 * clears quest bits 205 and 206, so that one shrine of the month rewards a prayer again, and keeps the start of the
 * next month in day counter slot 6 (0x90E88C).
 *
 * @param party                         The party.
 * @return                              The Seer's answer: the month, the shrine whose month it is and its stat, or that
 *                                      the party already prayed this month.
 */
std::string seerPilgrimage(Party &party);

/**
 * The Seer's topic for lost quest items, MM6.exe 0x496570. Puts back on the cursor the first quest item the party
 * has lost, checked against its quest bit: the Ritual of the Void once Archibald is free and the Hive not yet
 * destroyed, then the 25 items of the table at 0x4C3CAC in order. One item per question.
 *
 * @param party                         The party.
 * @param activeIndex                   Character the topic runs for, -1 for nobody, see `holdEventItem`.
 * @return                              The Seer's answer, with the returned item's name, or that the party never
 *                                      found anything it lost.
 */
std::string seerReturnLostItem(Party &party, int activeIndex);

} // namespace mm6
