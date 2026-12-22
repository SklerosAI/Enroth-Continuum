#pragma once

#include <string_view>

class Actor;

namespace mm8 {

/**
 * @param mapFileName                   Map the actor is on, e.g. "out07.odm".
 * @param actor                         Actor.
 * @return                              Whether the actor is Murmurwoods' Unicorn King, whom loading the map marks with
 *                                      `ACTOR_MM8_UNICORN_KING`.
 */
bool isUnicornKing(std::string_view mapFileName, const Actor &actor);

/**
 * Shows the Unicorn King from 9:00 to 17:59 on the 24th day of the sixth month and hides him the rest of the time. With
 * `fix_mm8_obelisks` he also stays hidden until the party has visited every obelisk, and once his corpse was looted, as
 * the GrayFace patch does. His corpse always shows.
 *
 * @param[in,out] actor                 Unicorn King.
 * @return                              Whether to draw him.
 */
bool updateUnicornKing(Actor &actor);

/**
 * Remembers that the Unicorn King's corpse was looted, so he never shows again, while `fix_mm8_obelisks` is on.
 *
 * @param actor                         Actor whose corpse is looted.
 */
void noteLootedUnicornKing(const Actor &actor);

} // namespace mm8
