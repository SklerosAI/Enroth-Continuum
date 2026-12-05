#pragma once

#include <span>
#include <string>

#include "Engine/MM8/MM8FortuneState.h"
#include "Engine/Objects/Actor.h"

struct EvtContext;
struct EvtInstruction;

namespace mm8 {
/** Native gameplay draws and native MM8 item records; previews leave artifact generation/collection untouched. */
Item rollFortuneItem(ItemTreasureLevel level, RandomItemType type);
MonsterLootOffer rollCorpseFortune(const Actor &actor);
std::string corpseFortuneKey(int actor);
bool corpseFortuneConsumed(int actor);
bool resumeCorpseFortune(int actor);
std::string prepareCorpseFortune(int actor);
MonsterLootOffer fortuneOffer(const std::string &key);
bool rerollFortuneOffer(const std::string &key);
/** Refuses an occupied cursor without closing the offer, changing the source or awarding any gold. */
bool takeFortuneOffer(const std::string &key);
/** Reopens pending offers, or stops a consumed world source, before native prerequisites/costs/effects repeat. */
bool resumeFortuneEvent(const EvtContext &context);
bool captureFortuneRandomReward(const EvtContext &context, const EvtInstruction &instruction, bool paidService);
bool captureFortuneBookshelf(const EvtContext &context, int instruction, std::span<const ItemId> choices);
/** Exact native MM8 ore branches, independent of MM7's event and item IDs. */
bool isNativeOreFortuneReward(const EvtContext &context, std::span<const EvtInstruction> instructions, const EvtInstruction &reward);
} // namespace mm8
