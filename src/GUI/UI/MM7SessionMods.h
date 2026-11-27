#pragma once

#include "GUI/GUIWindow.h"

class GUIWindow_MM7SessionMods : public GUIWindow {
 public:
    GUIWindow_MM7SessionMods();
    virtual void Update() override;
};

void drawMM7SessionModsButton();
