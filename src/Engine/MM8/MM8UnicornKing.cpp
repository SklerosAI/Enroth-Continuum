#include "MM8UnicornKing.h"

#include <utility>

#include "Engine/Engine.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Party.h"

#include "Utility/String/Ascii.h"

namespace mm8 {

static constexpr QuestBit firstObeliskBit = static_cast<QuestBit>(186); // One bit per obelisk, the obelisk's script sets it.
static constexpr QuestBit lastObeliskBit = static_cast<QuestBit>(194);
static constexpr QuestBit unicornKingLootedBit = static_cast<QuestBit>(195); // No shipped script reads or writes it.
static constexpr int unicornKingUniqueName = 7; // placemon.txt's Unicorn King.

static bool isGone(const Actor &actor) { // Native 0x40946E with its second argument 0, which leaves Disabled out.
    return actor.buffs[ACTOR_BUFF_STONED].Active() || actor.aiState == Dying || actor.aiState == Dead ||
        actor.aiState == Removed || actor.aiState == Summoned;
}

bool isUnicornKing(std::string_view mapFileName, const Actor &actor) {
    return ascii::noCaseEquals(mapFileName, "out07.odm") && actor.uniqueNameIndex == unicornKingUniqueName;
}

bool updateUnicornKing(Actor &actor) {
    if (actor.aiState == Dead)
        return true;
    bool shown = pParty->uCurrentMonth == 5 && pParty->uCurrentMonthWeek == 3 && pParty->uCurrentDayOfMonth == 23 &&
        pParty->uCurrentHour >= 9 && pParty->uCurrentHour <= 17;
    if (shown && engine->config->gameplay.FixMM8Obelisks.value()) {
        for (int bit = std::to_underlying(firstObeliskBit); bit <= std::to_underlying(lastObeliskBit); ++bit)
            shown = shown && pParty->_questBits[static_cast<QuestBit>(bit)];
        shown = shown && !pParty->_questBits[unicornKingLootedBit];
    }
    if (shown) {
        actor.attributes &= ~ACTOR_UNKNOW11;
        if (!actor.buffs[ACTOR_BUFF_STONED].Active() && actor.aiState == Disabled)
            actor.aiState = Standing;
    } else {
        actor.attributes |= ACTOR_UNKNOW11;
        if (!isGone(actor))
            actor.aiState = Disabled;
    }
    return shown;
}

void noteLootedUnicornKing(const Actor &actor) {
    if (engine->config->gameplay.FixMM8Obelisks.value() && (actor.attributes & ACTOR_MM8_UNICORN_KING))
        pParty->_questBits.set(unicornKingLootedBit);
}

} // namespace mm8
