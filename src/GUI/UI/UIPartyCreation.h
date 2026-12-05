#pragma once

#include <memory>

#include "Engine/Objects/CharacterEnums.h"

#include "GUI/GUIWindow.h"

class GraphicsImage;

bool PlayerCreation_Choose4Skills();
bool PartyCreationUI_Loop();

/** Draws a creation stat and its signed engine parameter bonus without changing the stat's point cost. */
void drawPartyCreationStatValue(const Character &character, Attribute stat, int value, GUIFont *font, Recti bounds, Recti frame);

class GUIWindow_PartyCreation : public GUIWindow {
 public:
    GUIWindow_PartyCreation();
    virtual ~GUIWindow_PartyCreation();

    virtual void Update() override;

 protected:
    GraphicsImage *main_menu_background = nullptr;
    std::unique_ptr<GUIFont> ui_partycreation_font;
};
