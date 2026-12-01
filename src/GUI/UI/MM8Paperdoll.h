#pragma once

#include <array>
#include <string>
#include <vector>

#include "Library/Geometry/Point.h"

class Character;
namespace mm8 { class Executable; }

/** Owned native appearance data, independent of active-party slots and retained-character identities. */
struct MM8PaperdollFace {
    std::string background;
    std::string body;
    std::string freeLeftArm;
    std::string closedLeftHand;
    std::string twoHandedLeftArm;
    std::string rightFingers;
    std::string freeRightArm;
    std::string holdingRightArm;
    Pointi bodyPosition;
    int model = 0;
    bool suppliedBody = false;
};

struct MM8PaperdollLayer {
    std::string image;
    Pointi position;
    int inventoryIndex = -1;
    bool rotateOffhand = false;
    bool centered = false;
    bool rectangularHit = false;
};

/** GOG's thirty face rows; unavailable body art remains explicit, never aliases an earlier face. */
std::array<MM8PaperdollFace, 30> decodeMM8PaperdollFaces(const mm8::Executable &exe);
const std::array<MM8PaperdollFace, 30> &mm8PaperdollFaces();

/** Native layered drawing recipe, using current equipment's physical inventory indices for hit testing. */
std::vector<MM8PaperdollLayer> makeMM8PaperdollLayers(const Character &character, bool rings);

/** Localized native character-screen buttons, deliberately separate from MM7's ib-cd art. */
void createMM8CharacterScreenButtons(class GUIWindow *window);
void drawMM8CharacterScreenButtons();
