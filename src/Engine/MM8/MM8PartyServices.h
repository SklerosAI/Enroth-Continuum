#pragma once

#include "Core/Time/Time.h"
#include "Engine/Objects/MonsterEnums.h"

/** Native MM8 bounty board identity is its physical row0..4, independently of legacy house or character IDs. */
struct MM8BountyBoard {
    Time nextGeneration;
    MonsterId target = MONSTER_INVALID;
    bool killed = false;

    bool operator==(const MM8BountyBoard &) const = default;
};
