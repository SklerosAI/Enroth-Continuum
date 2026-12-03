#pragma once

#include <array>
#include <optional>
#include <string>
#include <vector>

#include "Engine/MM8/MM8AppearanceCatalog.h"

#include "Library/Geometry/Point.h"
#include "Library/Geometry/Rect.h"

class Character;
struct ItemTable;
namespace mm8 { class Executable; }

/** Character-screen figure drawing and picking stop at the native lower frame. */
inline constexpr Recti mm8PaperdollViewport(467, 23, 173, 344);
int mm8PaperdollItemAt(Pointi position);
int mm8PaperdollItemAt(const Character &character, Pointi position);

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
    std::string appearancePose; // Empty for common UI controls and equipped layers.
    std::optional<mm8::AppearanceFitKey> appearanceFit; // Exact item/pose/part, independent of physical inventory index.
};

/** GOG's thirty face rows; unavailable body art remains explicit, never aliases an earlier face. */
std::array<MM8PaperdollFace, 30> decodeMM8PaperdollFaces(const mm8::Executable &exe);
const std::array<MM8PaperdollFace, 30> &mm8PaperdollFaces();

/** Bare articulated body and both relaxed arms, in the same coordinates/order as the inventory recipe. */
std::vector<MM8PaperdollLayer> makeMM8BarePaperdollLayers(int face);

/** Complete native-template contract from selected item definitions and native body policy, independent of class/shadow. */
mm8::AppearanceModelRequirements makeMM8NativeAppearanceRequirements(GameTitle title,
    const mm8::AppearanceModelRef &model, int templateFace, const ItemTable &items);

/** Native layered drawing recipe, using current equipment's physical inventory indices for hit testing. */
std::vector<MM8PaperdollLayer> makeMM8PaperdollLayers(const Character &character, bool rings);

/** Localized native character-screen buttons, deliberately separate from MM7's ib-cd art. */
void createMM8CharacterScreenButtons(class GUIWindow *window);
void drawMM8CharacterScreenButtons();
