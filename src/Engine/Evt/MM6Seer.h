#pragma once

#include <string>

struct Party;

namespace mm6 {

/** The Seer's Pilgrimage topic. MM6.exe answers it itself, global.evt's event 41 is an unfinished stand-in. */
inline constexpr int SEER_PILGRIMAGE_TOPIC = 41;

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

} // namespace mm6
