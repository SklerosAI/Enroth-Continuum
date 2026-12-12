#pragma once

#include <deque>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "Engine/Data/DecorationEnums.h"
#include "Engine/Objects/ActorEnums.h"
#include "Engine/Objects/ItemEnums.h"

#include "Utility/IndexedArray.h"

class Actor;
class RandomEngine;
struct BLVDoor;
struct BLVLight;

/**
 * @param id                            MM8 decoration list row.
 * @return                              Whether a decoration with this row and no map event runs a global event, as
 *                                      MM8-Rel.exe 0x44A961 decides: rows 192 to 216 and row 227.
 */
bool mm8IsInteractiveDecoration(DecorationId id);

/**
 * Ports MM8-Rel.exe 0x44F3E7, which picks the first global event of an interactive decoration on respawn.
 *
 * @param id                            MM8 decoration list row.
 * @param rng                           Random engine. Rows that start on one of several events draw one roll.
 * @return                              The global event, or 0 for a row that isn't interactive.
 */
int mm8DecorationGlobalEvent(DecorationId id, RandomEngine &rng);

/**
 * @param eventId                       Global event a ChangeEvent assigns to the clicked decoration, not zero.
 * @return                              The byte MM8 keeps in the decoration's map variable. Events 268 to 289 are
 *                                      states 0 to 21 and events 531 to 570 are states 23 to 62.
 * @throws Exception                    For any other event, which MM8-Rel.exe reports as an encode error.
 */
int mm8EncodeDecorationEvent(int eventId);

/**
 * @param state                         The byte MM8 keeps in a decoration's map variable.
 * @return                              The global event a click on the decoration runs.
 * @throws Exception                    For a state outside the two ranges `mm8EncodeDecorationEvent` produces.
 */
int mm8DecodeDecorationEvent(int state);

/**
 * What MM8's SummonItem drops. The game marks the item identified either way.
 */
struct MM8SummonedItem {
    ItemId itemId = ITEM_NULL;
    std::optional<ItemTreasureLevel> randomLevel; // Set when the item is rolled at this level as a random item of
                                                  // `itemId`'s type, after which its id is overwritten with `itemId`.
};

/**
 * @param code                          SummonItem's item operand. Up to 1000 it is the item id, above 1000 it is a
 *                                      random item of kind `code % 1000` at treasure level `code / 1000`.
 * @return                              The item to drop.
 * @throws Exception                    When the code names no item or a level outside 1 to 6.
 */
MM8SummonedItem mm8DecodeSummonItem(int code);

/**
 * @param input                         Text the player typed.
 * @param answer1                       First accepted answer.
 * @param answer2                       Second accepted answer.
 * @return                              Whether InputString takes its jump. MM8 compares with `_stricmp` in the C
 *                                      locale, so only ASCII letters fold and nothing is trimmed.
 */
bool mm8InputStringMatches(std::string_view input, std::string_view answer1, std::string_view answer2);

/**
 * Switches every light of an indoor map's light group, as MM8's ToggleIndoorLight does. MM8 does nothing outdoors,
 * the caller checks that.
 *
 * @param lights                        Lights of the indoor map.
 * @param group                         Light group. A negative group changes nothing.
 * @param enable                        Whether to turn the group on.
 */
void mm8ToggleIndoorLightGroup(std::span<BLVLight> lights, int group, bool enable);

/**
 * @param doors                         Doors of the indoor map.
 * @param operand                       StopAnimation's door operand. MM8 reads only its low byte.
 * @return                              Index of the first door with that id, if any. MM8 sets door attribute `0x8` on
 *                                      it, which pauses the door until its next ChangeDoorState.
 */
std::optional<int> mm8DoorToStop(std::span<const BLVDoor> doors, int operand);

/**
 * MM8's IsActorKilled and its topic form. MM8 adds `KILL_CHECK_UNIQUE_NAME`.
 *
 * @param actors                        Actors of the map, by actor id.
 * @param alertStatus                   The map's alert status. Only actors whose `ACTOR_UNKNOW7` flag matches it count.
 * @param policy                        Which actors to count, as the instruction holds it.
 * @param param                         Group, monster id, actor id or unique name index, as the instruction holds it.
 * @param count                         How many must be dead, 0 for all of them.
 * @param invisibleAsDead               Whether disabled actors count as dead.
 * @return                              Whether the check passes. An unknown policy fails, as in MM8.
 * @throws Exception                    For an actor id outside `actors`.
 */
bool mm8IsActorKilled(const std::deque<Actor> &actors, bool alertStatus, ActorKillCheckPolicy policy, int param, int count,
                      bool invisibleAsDead);

/**
 * An equipped item, as MM8's item counting events see it.
 */
struct MM8EquippedItem {
    ItemId itemId = ITEM_NULL;
    bool broken = false;
};

/**
 * A party member's items in the order MM8's CheckItemsCount and RemoveItems scan them.
 */
struct MM8MemberItems {
    std::vector<ItemId> inventory; // Backpack items, ordered by the grid cell of their top-left corner, row by row.
    IndexedArray<MM8EquippedItem, ITEM_SLOT_FIRST_VALID, ITEM_SLOT_LAST_VALID> equipped;
};

/**
 * Where RemoveItems takes an item from.
 */
struct MM8ItemLocation {
    int member = -1; // Party member index, -1 for the item held on the mouse.
    ItemSlot slot = ITEM_SLOT_INVALID; // Equipment slot, or `ITEM_SLOT_INVALID` for a backpack item.
    int inventoryIndex = -1; // Index into `MM8MemberItems::inventory` for a backpack item.

    friend bool operator==(const MM8ItemLocation &l, const MM8ItemLocation &r) = default;
};

/**
 * @param heldItem                      Item held on the mouse, or `ITEM_NULL`.
 * @param members                       Items of each party member, by member index.
 * @param minItem                       First item id of the range.
 * @param maxItem                       Last item id of the range.
 * @return                              How many items CheckItemsCount counts. The held item and backpack items count
 *                                      when their id is in the range. An equipped item counts only when it isn't broken
 *                                      and its id equals `minItem`, a comparison MM8 makes for equipment only.
 * @param includeBrokenEquipment        GrayFace counts occupied equipment slots even when the item is broken.
 */
int mm8CountEventItems(ItemId heldItem, std::span<const MM8MemberItems> members, int minItem, int maxItem, bool includeBrokenEquipment = false);

/**
 * @param heldItem                      Item held on the mouse, or `ITEM_NULL`.
 * @param members                       Items of each party member, by member index.
 * @param minItem                       First item id of the range.
 * @param maxItem                       Last item id of the range.
 * @param count                         How many items to remove. Below 1 removes nothing.
 * @return                              The items RemoveItems takes, in its order: the held item, then member by member
 *                                      the backpack and then unbroken equipment, all by range. It stops at `count`,
 *                                      and takes what there is when there are fewer.
 */
std::vector<MM8ItemLocation> mm8EventItemsToRemove(ItemId heldItem, std::span<const MM8MemberItems> members, int minItem, int maxItem,
                                                   int count);

/**
 * @param bountiesCollected             The party's collected bounty total.
 * @param min                           Lower bound of the range.
 * @param max                           Upper bound of the range.
 * @return                              Whether IsTotalBountyHuntingAwardInRange takes its jump. MM8 compares the three
 *                                      values as unsigned.
 */
bool mm8IsTotalBountyInRange(int bountiesCollected, int min, int max);

/**
 * @param raw                           Roster index as IsNPCInParty or the "Players" variable stores it.
 * @return                              `raw`, an index into the 50 characters of MM8's roster.
 * @throws Exception                    For an index outside the roster, which MM8-Rel.exe dereferences as null.
 */
int mm8RosterIndex(int raw);

/**
 * @param rosterIndex                   Roster index, checked with `mm8RosterIndex`.
 * @param partyRosterIndexes            Roster index of each of the five party slots, -1 for an empty slot.
 * @return                              Whether comparing the "Players" variable passes, that is whether the character
 *                                      is in the party.
 */
bool mm8IsRosterCharacterInParty(int rosterIndex, std::span<const int> partyRosterIndexes);

enum class MM8RecruitOutcome {
    MM8_RECRUIT_JOINED,
    MM8_RECRUIT_REFUSED, // Turn-based mode or a full party. MM8 shows a status text.
    MM8_RECRUIT_ALREADY_IN_PARTY,
};
using enum MM8RecruitOutcome;

/**
 * What adding a roster index to the "Players" variable does.
 */
struct MM8Recruit {
    MM8RecruitOutcome outcome = MM8_RECRUIT_REFUSED;
    int slot = -1; // Party slot the character takes when it joins.
};

/**
 * Adding to the "Players" variable recruits a roster character. MM8 also sets quest bit `400 + rosterIndex` whatever
 * the outcome.
 *
 * @param rosterIndex                   Roster index, checked with `mm8RosterIndex`.
 * @param partyRosterIndexes            Roster index of each of the five party slots, -1 for an empty slot.
 * @param turnBased                     Whether the party is in turn-based mode.
 * @return                              What happens.
 */
MM8Recruit mm8RecruitToParty(int rosterIndex, std::span<const int> partyRosterIndexes, bool turnBased);
