#include "MM8EvtRules.h"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <deque>
#include <iterator>
#include <ranges>
#include <utility>
#include <vector>

#include "Engine/Graphics/Indoor.h"
#include "Engine/MM8/MM8Roster.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Tables/ItemTable.h"

#include "Library/Random/RandomEngine.h"

#include "Utility/Exception.h"

#include "Utility/AcceptanceRed.h"

static constexpr int mm8PartySize = 5;

bool mm8IsInteractiveDecoration(DecorationId id) {
    const int row = std::to_underlying(id);
    return (row >= 192 && row <= 216) || row == 227;
}

int mm8DecorationGlobalEvent(DecorationId id, RandomEngine &rng) {
    const int row = std::to_underlying(id);
    if (row >= 205 && row <= 216)
        return row - 205 + 531;
    switch (row) {
    case 192: return 282;
    case 193: return 285;
    case 194: return 276 + rng.random(5);
    case 195: return 287;
    case 196: return 283;
    case 197: return 284;
    case 198: return 289;
    case 199:
    case 227: return 268 + rng.random(8);
    case 200: return 286;
    case 201: return 543 + rng.random(7);
    case 202: return 550 + rng.random(7);
    case 203: return 557 + rng.random(7);
    case 204: return 564 + rng.random(7);
    default: return 0;
    }
}

int mm8EncodeDecorationEvent(int eventId) {
    if (eventId >= 268 && eventId <= 289)
        return eventId - 268;
    if (eventId >= 531 && eventId <= 570)
        return eventId - 508;
    throw Exception("MM8 decoration can't hold global event {}", eventId);
}

int mm8DecodeDecorationEvent(int state) {
    if (state >= 0 && state <= 21)
        return state + 268;
    if (state >= 23 && state <= 62)
        return state + 508;
    throw Exception("MM8 decoration state {} names no global event", state);
}

MM8SummonedItem mm8DecodeSummonItem(int code) {
    MM8SummonedItem result;
    result.itemId = static_cast<ItemId>(code % 1000);
    if (code > 1000) {
        const int level = code / 1000;
        if (level > std::to_underlying(ITEM_TREASURE_LEVEL_LAST_RANDOM))
            throw Exception("MM8 SummonItem code {} has treasure level {}", code, level);
        result.randomLevel = static_cast<ItemTreasureLevel>(level);
    }
    if (result.itemId < ITEM_FIRST_VALID || result.itemId > ITEM_LAST_TABLE_ROW)
        throw Exception("MM8 SummonItem code {} names no item", code);
    return result;
}

static char asciiLower(char c) {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

static bool asciiIEquals(std::string_view l, std::string_view r) {
    return std::ranges::equal(l, r, {}, asciiLower, asciiLower);
}

bool mm8InputStringMatches(std::string_view input, std::string_view answer1, std::string_view answer2) {
    return asciiIEquals(input, answer1) || asciiIEquals(input, answer2);
}

void mm8ToggleIndoorLightGroup(std::span<BLVLight> lights, int group, bool enable) {
    if (group < 0)
        return;
    for (BLVLight &light : lights) {
        if (!acceptanceRed("b34-group") && light.group != group)
            continue;
        if (enable) {
            light.uAtributes &= ~8;
        } else {
            light.uAtributes |= 8;
        }
    }
}

std::optional<int> mm8DoorToStop(std::span<const BLVDoor> doors, int operand) {
    const uint32_t doorId = operand & 0xFF;
    for (int i = 0; i < std::ssize(doors); i++)
        if (doors[i].doorId == doorId)
            return i;
    return std::nullopt;
}

static bool mm8ActorCountsAsDead(const Actor &actor, bool invisibleAsDead) {
    if (actor.buffs[ACTOR_BUFF_STONED].Active())
        return true;
    if (actor.aiState == Summoned || actor.aiState == Removed || actor.aiState == Dead || actor.aiState == Dying)
        return true;
    return invisibleAsDead && actor.aiState == Disabled;
}

static bool mm8ActorMatchesKillCheck(const Actor &actor, ActorKillCheckPolicy policy, int param) {
    switch (std::to_underlying(policy)) {
    case std::to_underlying(KILL_CHECK_ANY): return true;
    case std::to_underlying(KILL_CHECK_GROUPID): return actor.group == static_cast<unsigned int>(param);
    case std::to_underlying(KILL_CHECK_MONSTERID): return actor.monsterInfo.id == static_cast<MonsterId>(param);
    case std::to_underlying(KILL_CHECK_UNIQUE_NAME): return actor.uniqueNameIndex == param;
    default: return false;
    }
}

bool mm8IsActorKilled(const std::deque<Actor> &actors, bool alertStatus, ActorKillCheckPolicy policy, int param, int count,
                      bool invisibleAsDead) {
    auto alertMatches = [&](const Actor &actor) { return !!(actor.attributes & ACTOR_UNKNOW7) == alertStatus; };

    int total = 0;
    int dead = 0;
    if (policy == KILL_CHECK_ACTORID) {
        if (param < 0 || param >= std::ssize(actors))
            throw Exception("MM8 kill check names actor {} of {}", param, actors.size());
        const Actor &actor = actors[param];
        if (alertMatches(actor)) {
            total = 1;
            dead = mm8ActorCountsAsDead(actor, invisibleAsDead);
        }
    } else if (std::to_underlying(policy) >= 0 && std::to_underlying(policy) <= std::to_underlying(KILL_CHECK_UNIQUE_NAME)) {
        for (const Actor &actor : actors) {
            if (!alertMatches(actor) || !mm8ActorMatchesKillCheck(actor, policy, param))
                continue;
            total++;
            dead += mm8ActorCountsAsDead(actor, invisibleAsDead);
        }
    } else {
        return false;
    }

    return count == 0 ? dead == total : dead >= count;
}

static bool inRange(ItemId itemId, int minItem, int maxItem) {
    return std::to_underlying(itemId) >= minItem && std::to_underlying(itemId) <= maxItem;
}

int mm8CountEventItems(ItemId heldItem, std::span<const MM8MemberItems> members, int minItem, int maxItem, bool includeBrokenEquipment) {
    int result = inRange(heldItem, minItem, maxItem);
    for (const MM8MemberItems &member : members) {
        result += std::ranges::count_if(member.inventory, [&](ItemId itemId) { return inRange(itemId, minItem, maxItem); });
        for (const MM8EquippedItem &item : member.equipped)
            result += item.itemId != ITEM_NULL && (includeBrokenEquipment || !item.broken) &&
                std::to_underlying(item.itemId) == minItem && minItem <= maxItem;
    }
    return result;
}

std::vector<MM8ItemLocation> mm8EventItemsToRemove(ItemId heldItem, std::span<const MM8MemberItems> members, int minItem, int maxItem,
                                                   int count) {
    std::vector<MM8ItemLocation> result;
    if (count < 1)
        return result;

    if (inRange(heldItem, minItem, maxItem))
        result.push_back({});
    for (int member = 0; member < std::ssize(members) && std::ssize(result) < count; member++) {
        const MM8MemberItems &items = members[member];
        for (int i = 0; i < std::ssize(items.inventory) && std::ssize(result) < count; i++)
            if (inRange(items.inventory[i], minItem, maxItem))
                result.push_back({.member = member, .inventoryIndex = i});
        for (ItemSlot slot : items.equipped.indices()) {
            if (std::ssize(result) == count)
                break;
            const MM8EquippedItem &item = items.equipped[slot];
            if (item.itemId != ITEM_NULL && !item.broken && inRange(item.itemId, minItem, maxItem))
                result.push_back({.member = member, .slot = slot});
        }
    }
    return result;
}

bool mm8IsTotalBountyInRange(int bountiesCollected, int min, int max) {
    const uint32_t total = bountiesCollected;
    return total >= static_cast<uint32_t>(min) && total <= static_cast<uint32_t>(max);
}

int mm8RosterIndex(int raw) {
    if (raw < 0 || raw >= mm8::kRosterSize)
        throw Exception("MM8 roster index {} is outside the roster", raw);
    return raw;
}

bool mm8IsRosterCharacterInParty(int rosterIndex, std::span<const int> partyRosterIndexes) {
    assert(rosterIndex >= 0 && rosterIndex < mm8::kRosterSize);
    return std::ranges::contains(partyRosterIndexes, rosterIndex);
}

MM8Recruit mm8RecruitToParty(int rosterIndex, std::span<const int> partyRosterIndexes, bool turnBased) {
    assert(rosterIndex >= 0 && rosterIndex < mm8::kRosterSize);
    assert(partyRosterIndexes.size() == mm8PartySize);

    if (turnBased || !std::ranges::contains(partyRosterIndexes, -1))
        return {MM8_RECRUIT_REFUSED};
    if (std::ranges::contains(partyRosterIndexes, rosterIndex))
        return {MM8_RECRUIT_ALREADY_IN_PARTY};
    return {MM8_RECRUIT_JOINED, static_cast<int>(std::ranges::find(partyRosterIndexes, -1) - partyRosterIndexes.begin())};
}
