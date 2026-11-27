#pragma once

#include "Engine/Evt/EvtEnums.h"

/**
 * @param raw                           Variable number as an MM8 event script stores it.
 * @return                              The engine variable. MM8 numbers skills its own way and has two more of them,
 *                                      so from the conditions on every MM8 number is MM7's plus two.
 * @throws Exception                    For a variable past MM8's last one.
 */
EvtVariable mm8EvtVariable(int raw);

/**
 * @param raw                           Character selector as an MM8 event script stores it: 0 to 4 for the party
 *                                      members, then the whole party, a random member and the current member.
 * @return                              The engine selector.
 * @throws Exception                    For a value outside that range.
 */
EvtTargetCharacter mm8EvtTarget(int raw);
