#pragma once

#include <utility>

#include "Engine/Pid.h"
#include "Engine/Spells/CastSpellInfo.h"

#include "GUI/UI/UIBooks.h"

#include "Library/Geometry/Point.h"

class GraphicsImage;

class GUIWindow_TownPortalBook : public GUIWindow_Book {
 public:
    explicit GUIWindow_TownPortalBook(Pid casterPid, SpellCastFlags castFlags);
    virtual ~GUIWindow_TownPortalBook() {}

    virtual void Update() override;

    void clickTown(int townId);
    void hintTown(int townId);

 private:
    const Pid _casterPid;
    const SpellCastFlags _castFlags;
};

/**
 * @param townId                        MM7 or MM8 Town Portal town, 0 to 5.
 * @return                              The art that lights the town up on the Town Portal page, and where the page
 *                                      draws it.
 */
std::pair<GraphicsImage *, Pointi> townPortalTownIcon(int townId);
