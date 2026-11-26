#pragma once

#include "Core/Time/Time.h"

#include "Engine/Objects/CharacterConditions.h"
#include "Engine/Objects/CharacterEnums.h"
#include "Engine/Spells/SpellEnums.h"

namespace mm6 {

/**
 * How old a condition may be for a condition cure spell to remove it.
 */
enum class TimedCureWindow {
    TIMED_CURE_WINDOW_ORIGINAL, // MM6.exe. Every cure but Stone to Flesh, Remove Curse and Raise Dead takes 3 hours per skill point at Expert, 3 days at Master.
    TIMED_CURE_WINDOW_DESCRIBED, // The GrayFace patch, 1 hour per skill point at Expert and 1 day at Master.
};
using enum TimedCureWindow;

bool isTimedCureSpell(SpellId spellId);

/**
 * @param spellId                       Spell of `isTimedCureSpell`.
 * @return                              Condition the spell cures, the mildest one for Cure Poison and Cure Disease.
 */
Condition timedCureCondition(SpellId spellId);

// Returns true only when one of the target's matching conditions was removed. Cure Poison and Cure Disease try all
// three of theirs. All ID, rank, level and clock checks precede mutation.
bool applyTimedCure(SpellId spellId, Mastery mastery, int skillLevel, Time now, CharacterConditions &conditions,
                    TimedCureWindow window);

}  // namespace mm6
