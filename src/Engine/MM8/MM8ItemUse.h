#pragma once

#include <cstdint>
#include <optional>
#include <span>

#include "Engine/Data/SoundEnums.h"
#include "Engine/LocalizationEnums.h"
#include "Engine/MM8/MM8ClassFormIdentity.h"
#include "Engine/Objects/CharacterEnums.h"
#include "Engine/Objects/ItemEnums.h"
#include "Engine/Spells/SpellEnums.h"

class Character;

namespace mm8 {

/** What MM8-Rel.exe does with a held item that isn't a reagent, potion, scroll or book when it's used on a member. */
enum class MiscItemUse {
    MISC_ITEM_USE_NONE, // "Can not be used that way".
    MISC_ITEM_USE_FLUTE,
    MISC_ITEM_USE_OGRE_EAR,
    MISC_ITEM_USE_GREEN_APPLE,
    MISC_ITEM_USE_HORSESHOE,
    MISC_ITEM_USE_ENCHANTED_AMULET,
};
using enum MiscItemUse;

/** What MM8-Rel.exe does with a held reagent when it's eaten by a member. */
enum class ReagentUse {
    REAGENT_USE_NONE, // "Can not be used that way".
    REAGENT_USE_HEAL, // Two hit points.
    REAGENT_USE_MANA, // Two spell points, up to the maximum.
    REAGENT_USE_POISON, // Weak poison.
};
using enum ReagentUse;

/** Kind of reward the Enchanted Amulet gives. */
enum class AmuletReward {
    AMULET_REWARD_ATTRIBUTE, // Permanent, to the base attribute.
    AMULET_REWARD_GOLD,
    AMULET_REWARD_FOOD,
    AMULET_REWARD_SKILL_POINTS,
    AMULET_REWARD_EXPERIENCE,
    AMULET_REWARD_RESISTANCE, // Permanent, to a base resistance drawn from `amuletResistances`.
};
using enum AmuletReward;

/** What the Enchanted Amulet gives in a month. */
struct AmuletMonth {
    AmuletReward reward = AMULET_REWARD_ATTRIBUTE;
    int amountPerWeek = 1; // Multiplied by the week of the month plus one.
    Attribute attribute = ATTRIBUTE_MIGHT; // Only for `AMULET_REWARD_ATTRIBUTE`.
};

/** A base resistance the Enchanted Amulet can raise. */
struct AmuletResistance {
    MagicSchool school;
    int16_t Character::*base;
};

inline constexpr SpeechId kReagentReaction = SPEECH_DRINK_POTION; // MM8 reaction 36, with MM7's portrait.
inline constexpr SpeechId kGreenAppleReaction = SPEECH_SKILL_INCREASE; // MM8 reaction 14, with MM7's portraits.
inline constexpr LstrId kOgreEarStatus = static_cast<LstrId>(31); // MM8's global.txt line for the Ogre Ear.
inline constexpr SoundId kAmuletSound = static_cast<SoundId>(152); // MM8's "chimes".
inline constexpr SoundId kAmuletCurseSound = static_cast<SoundId>(148); // MM8's "gong".

/**
 * @param item                          Held item.
 * @return                              Its use action, `MISC_ITEM_USE_NONE` for an item MM8 refuses.
 */
MiscItemUse miscItemUse(ItemId item);

/**
 * @param item                          Held reagent.
 * @return                              What eating it does, `REAGENT_USE_NONE` for a reagent MM8 refuses.
 */
ReagentUse reagentUse(ItemId item);

/**
 * @param fixed                         Whether the GrayFace flute sound correction is on.
 * @return                              MM8's "flute" sample, or the "heal" sample vanilla MM8 plays.
 */
SoundId fluteSound(bool fixed);

/**
 * @param identity                      Class identity of the member who eats the Ogre Ear.
 * @return                              MM8's reaction, picked by the native wire class. A registered form reacts as
 *                                      its native shadow.
 */
SpeechId ogreEarReaction(const ClassFormIdentity &identity);

/**
 * @param month                         Zero-based month of the year.
 * @return                              What the Enchanted Amulet gives in that month.
 */
AmuletMonth amuletMonth(int month);

/**
 * @return                              The six base resistances the Enchanted Amulet draws from, in MM8's roll order.
 */
std::span<const AmuletResistance> amuletResistances();

/**
 * @param dayOfMonth                    Zero-based day of the month.
 * @return                              Condition the Enchanted Amulet inflicts on that day, if any.
 */
std::optional<Condition> amuletCurse(int dayOfMonth);

} // namespace mm8
