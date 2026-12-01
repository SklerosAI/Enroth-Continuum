#pragma once

#include <functional>
#include <string_view>

#include "Library/Geometry/Vec.h"

class Character;
struct Party;

namespace mm8 {

struct PartyDeathDestination {
    std::string_view mapName;
    Vec3f position;
    int yaw;
};

/** Native quest93 selects Ravenshore, otherwise the original island. No shared MapId ordinal is used. */
PartyDeathDestination partyDeathDestination(bool reachedRavenshore);

/**
 * Apply MM8 death penalties and placement without media, RNG, observers, awards or map publication. Clears only
 * occupied members' conditions/buffs and restores their maximum HP/SP through callbacks after those clears.
 * Preserves inactive bodies, membership, food, bank gold, recovery and the regeneration timestamp.
 * The wrapper grants native award43 before this operation. Gold changes silently here.
 */
void applyPartyDeath(Party *party, const std::function<int(const Character &)> &maxHealth,
                     const std::function<int(const Character &)> &maxMana);

/** Native MM8 game-loop defeat continuation, including original-map parking and actual map-name resolution. */
void respawnDeadParty();

} // namespace mm8
