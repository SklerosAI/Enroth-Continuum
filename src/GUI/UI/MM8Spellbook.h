#pragma once

#include <cstdint>
#include <string>

#include "Engine/Objects/CharacterEnums.h"
#include "Engine/Spells/SpellEnums.h"
#include "Library/Geometry/Point.h"

class GUIWindow;
class Character;

/**
 * MM8's spellbook pages: the nine schools in MM7's order, then Dark Elf, Vampire and Dragon. Page `p` holds MM8 spells
 * `11 * p + 1` to `11 * p + 11`, the racial pages only their first four.
 */
constexpr int MM8_SPELLBOOK_PAGE_COUNT = 12;

int mm8SpellbookSpellCount(int page);
std::string mm8SpellbookPictureName(int page, int slot, bool highlighted);
std::string mm8SpellbookTabName(int page, bool selected);
std::string mm8SpellbookPageName(int page);

/**
 * @param page                          Spellbook page, from 0 to 11.
 * @return                              The skill whose value shows the page's tab.
 */
Skill skillForMM8SpellbookPage(int page);

/** A selectable active-book tab requires an in-range page and its learned school, or the explicit AllMagic mode. */
bool mm8HasSpellbookPage(const Character &character, int page);

/**
 * Creates the MM8 spellbook buttons for the active character's current page: the page's known spells, the tabs the
 * character has a skill for, the quick spell button and the close button.
 *
 * @param window                        Spellbook window.
 */
void createMM8SpellbookButtons(GUIWindow *window);

/**
 * Draws the MM8 spellbook for the active character's current page.
 */
void drawMM8Spellbook();

/**
 * Opens the next page the active character has a tab for, or the previous one while the back cycle modifier is held.
 */
void pressMM8SpellbookTab();

/**
 * @return                              The spell to show selected when a page opens, the active character's quick
 *                                      spell if it is on the current page.
 */
SpellId mm8SpellbookPreselectedSpell();

/** Uses the same native pages and learned pictures without casting or changing the retained character. */
void createMM8SpellbookInspectionButtons(GUIWindow *window, const Character &character, uint32_t controlBase);
void drawMM8SpellbookInspection(const Character &character);
bool mm8InspectionHasSpellPage(const Character &character, int page);
SpellId mm8InspectionSpellAt(const Character &character, Pointi position);
