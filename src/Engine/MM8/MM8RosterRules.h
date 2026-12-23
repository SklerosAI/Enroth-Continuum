#pragma once

#include <optional>
#include <vector>

#include "Engine/MM8/MM8Roster.h"
#include "Engine/Objects/CharacterEnums.h"
#include "Engine/Objects/ItemEnums.h"

namespace mm8 {

/**
 * @param character                     A roster character.
 * @return                              Native numbers of the spells it knows at new game. School `n` holds native
 *                                      spells `11 * n + 1` to `11 * n + 11`, and the character knows the first
 *                                      `spellCounts[n]` of them.
 */
std::vector<int> rosterSpells(const RosterCharacter &character);

/**
 * @param character                     A roster character.
 * @return                              The spell school its spellbook opens on, the first of the 12 schools whose skill
 *                                      it has, or `std::nullopt` if it has none.
 */
std::optional<int> rosterSpellbookSchool(const RosterCharacter &character);

/**
 * MM8-Rel.exe's wear check, `0x49326F`. Minotaur faces can't wear helms or boots, Dragon faces can't wear weapons,
 * armor or wands, and eight artifacts are restricted to a class family.
 *
 * @param face                          Portrait of the character.
 * @param classType                     Class of the character.
 * @param type                          Equip type of the item.
 * @param nativeItem                    Item number as MM8 data stores it.
 * @return                              Whether the character can wear the item.
 */
bool canWear(int face, Class classType, ItemType type, int nativeItem);

/** Native face/body equipment restrictions, independent of class artifact eligibility. */
bool canWearByAppearance(int face, ItemType type);

bool isPlateArmorOnTrollBody(int face, ItemType type, Skill skill);

/**
 * @param type                          Equip type of an item.
 * @return                              The slot MM8-Rel.exe equips that type in, the first ring slot for a ring, or
 *                                      `std::nullopt` for a type that isn't worn.
 */
std::optional<ItemSlot> equipSlot(ItemType type);

} // namespace mm8
