#pragma once

#include <memory>

#include "Engine/Objects/CharacterEnums.h"

#include "GUI/GUIWindow.h"

class GUIFont;
class GraphicsImage;

void finishMM8Creation();

/** MM8 creates one protagonist; the other occupied slots are filled through recruitment. */
class GUIWindow_MM8PartyCreation : public GUIWindow {
 public:
    GUIWindow_MM8PartyCreation();
    ~GUIWindow_MM8PartyCreation() override;
    void Update() override;
    void processMessages();

 private:
    void changeFace(int direction);
    void loadPortrait();
    void resetChoices();

    std::unique_ptr<GUIFont> _font;
    GraphicsImage *_background = nullptr;
    GraphicsImage *_portrait = nullptr;
    GraphicsImage *_body = nullptr;
    GraphicsImage *_bodyBackground = nullptr;
    int _loadedFace = -1;
    Attribute _selectedStat = ATTRIBUTE_MIGHT;
    bool _showIncomplete = false;
};
