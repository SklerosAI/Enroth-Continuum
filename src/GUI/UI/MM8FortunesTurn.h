#pragma once

#include <span>
#include <string>
#include <string_view>

#include "Engine/MM8/MM8FortuneState.h"
#include "Engine/Objects/Actor.h"

struct EvtContext;
class EvtInstruction;

namespace mm8 {
/**
 * Erases the canonical receipts of `nativeMap` that can never be claimed again: every receipt of an older
 * generation except a pending paid offer, a corpse receipt whose actor is Removed, and each consumed world source's
 * older serials. A source keeps its numerically latest consumed serial. Other maps, unknown receipts, pending paid
 * offers and the current generation's other pending receipts survive.
 *
 * @param state                         Receipts to compact.
 * @param nativeMap                     Lowercase file name of the loaded map.
 * @param generation                    The loaded map's native refill count.
 * @param removedActorPids              Packed PIDs of the loaded map's Removed actors.
 */
void compactFortuneOffers(FortuneState *state, std::string_view nativeMap, int generation, std::span<const uint32_t> removedActorPids);
/** `compactFortuneOffers` for the live party, proven by the loaded map's refill count and Removed actors. */
void compactLiveFortuneOffers();

/** Native gameplay draws and native MM8 item records; previews leave artifact generation/collection untouched. */
Item rollFortuneItem(ItemTreasureLevel level, RandomItemType type);
MonsterLootOffer rollCorpseFortune(const Actor &actor);
std::string corpseFortuneKey(int actor);
bool corpseFortuneConsumed(int actor);
bool corpseFortuneEligible(int actor);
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
/**
 * Recognizes the exact native Murmurwoods tree branch that takes a Topaz and gives a random level 3 weapon, armor,
 * scroll, ring or misc item.
 *
 * @param context                       Running event.
 * @param instructions                  The running event's instructions.
 * @param reward                        GiveItem about to run.
 * @return                              Whether `reward` is one of that branch's five grants.
 */
bool isNativeGemTreeFortuneReward(const EvtContext &context, std::span<const EvtInstruction> instructions, const EvtInstruction &reward);
} // namespace mm8
