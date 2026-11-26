#pragma once

#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/mm7_data.h"

namespace mm6 {

/**
 * Whether MM6 counts a monster as hostile to the party, for the rest check, the alert gems and the minimap. MM6 reads
 * the actor's own hostility byte.
 *
 * @param actor                         Monster to check.
 * @return                              Whether its hostility isn't friendly.
 */
inline bool isMonsterHostileToParty(const Actor &actor) {
    return actor.monsterInfo.hostilityType != HOSTILITY_FRIENDLY;
}

/**
 * @offset 0x403CC7
 *
 * @param actor                         Monster that sets off on a random walk.
 * @return                              Hostility the monster takes when it sets off, its `monsters.txt` hostility. A
 *                                      monster in the party's faction stays friendly.
 */
inline MonsterHostility walkingHostility(const Actor &actor) {
    if (actor.hostilityGroup == MONSTER_TYPE_INVALID)
        return HOSTILITY_FRIENDLY;
    return pMonsterStats->infos[actor.monsterInfo.id].hostilityType;
}

/**
 * @offset 0x40203A
 *
 * @param hostility                     Monster's hostility.
 * @param distance                      Distance to the party, less the monster's radius.
 * @return                              Hostility after the monster sees how near the party is. Only hostility 1 turns
 *                                      into 4, within melee range. MM6.exe writes 2 and 3 back unchanged, and a
 *                                      friendly monster never turns hostile by distance.
 */
constexpr MonsterHostility hostilityNearParty(MonsterHostility hostility, float distance) {
    if (hostility == HOSTILITY_CLOSE && distance < meleeRange)
        return HOSTILITY_LONG;
    return hostility;
}

} // namespace mm6
