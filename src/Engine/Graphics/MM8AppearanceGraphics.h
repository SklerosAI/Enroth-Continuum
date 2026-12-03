#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "Library/Geometry/Point.h"
#include "Engine/Objects/ItemEnums.h"

class Character;
class GraphicsImage;
class CharacterInventory;
struct Item;
struct Party;
struct MM8SessionResources;

struct MM8AppearanceGraphicsLayer {
    GraphicsImage *image = nullptr;
    Pointi position; // Relative to the native figure viewport's top-left.
    int inventoryIndex = -1;
};

struct MM8AppearanceGraphicsFrame {
    std::vector<MM8AppearanceGraphicsLayer> layers;
    bool supportsJewelry = false;
    uint64_t revision = 0;
};

/** Borrow until the next preparation or reset. Null explicitly dispatches a native character. */
const MM8AppearanceGraphicsFrame *prepareMM8AppearancePaperdoll(const Character &character, bool jewelry);

/** Null means the matching native hit map may be used. A stale/absent frame returns -1 without borrowing old pixels. */
std::optional<int> queryMM8AppearancePaperdoll(const Character &character, bool jewelry, Pointi relativePoint);

/** Exact selected-provider frame, or null for native dispatch. Native death markers remain caller-owned. */
GraphicsImage *registeredMM8Portrait(const Character &character, int frameIndex);

/** Exact retained character's registered Inn card/preview, or null for native dispatch. */
GraphicsImage *registeredMM8InnBust(const Character &character);

/** Validate both body/detail views of a copied candidate inventory without publishing graphics or changing items. */
void validateMM8AppearanceEquipment(const Character &character, const CharacterInventory &inventory);

/** Every retained current registered body, including inactive/additional owners. No frame or world publication. */
void validateMM8AppearanceParty(const Party &party, const MM8SessionResources &resources);

/** Registered detail input uses the current ring owner or the proposed ring's projected target in an empty slot. */
ItemSlot registeredMM8RingSlotAt(const Character &character, const Item &heldRing, Pointi relativePoint);

void releaseMM8AppearanceTextures();
void resetMM8AppearanceGraphics();
