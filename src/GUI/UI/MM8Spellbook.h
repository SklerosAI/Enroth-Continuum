#pragma once

#include "Engine/Objects/CharacterEnums.h"
#include "Engine/Spells/SpellEnums.h"

class GUIWindow;

/**
 * MM8's spellbook pages: the nine schools in MM7's order, then Dark Elf, Vampire and Dragon. Page `p` holds MM8 spells
 * `11 * p + 1` to `11 * p + 11`, the racial pages only their first four.
 */
constexpr int MM8_SPELLBOOK_PAGE_COUNT = 12;

/**
 * @param page                          Spellbook page, from 0 to 11.
 * @return                              The skill whose value shows the page's tab.
 */
Skill skillForMM8SpellbookPage(int page);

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
