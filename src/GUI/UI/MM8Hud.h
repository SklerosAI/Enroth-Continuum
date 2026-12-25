#pragma once

/**
 * Sets the interface images and HUD text colors that shared screens read from globals, as MM8-Rel.exe's interface
 * loader at 0x422100 does. MM8 has one interface skin, so there is nothing to choose by party alignment.
 */
void setMM8UserInterface();

/**
 * Creates the MM8 game screen buttons on the primary window, as MM8-Rel.exe does at 0x4C9885.
 */
void createMM8HudButtons();

/**
 * Draws the MM8 game screen around the 3D view in MM8-Rel.exe's order: the bars, the minimap, the compass, the status
 * text, the buff panels and the party panel.
 */
void drawMM8Hud();

/**
 * Draws the spell and award animations over the party portraits, after the HUD and before the windows as MM8-Rel.exe
 * 0x43F0E5 does. MM8-Rel.exe hides them on full-screen windows and while resting, and the animations don't advance meanwhile.
 */
void drawMM8PortraitSparkles();

/**
 * Draws food and gold over their background in the top bar.
 */
void drawMM8FoodAndGold();
