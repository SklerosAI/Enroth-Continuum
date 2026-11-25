#pragma once

#include "Engine/Pid.h"

#include "GUI/UI/UIBooks.h"

class GraphicsImage;

/**
 * MM6's Master Town Portal screen, window 9 with message 195 in `MM6.exe`. It offers all six towns.
 */
class GUIWindow_MM6TownPortalBook : public GUIWindow_Book {
 public:
    /**
     * @param casterPid                 The caster, or a hired Gate Master as `OBJECT_Character` past the party.
     */
    explicit GUIWindow_MM6TownPortalBook(Pid casterPid);
    virtual ~GUIWindow_MM6TownPortalBook() {}

    virtual void Update() override;

    /**
     * @offset 0x42E5E3
     *
     * @param button                    Town button, 0 to 5.
     */
    void clickTown(int button);

    /**
     * @offset 0x42E4BF
     *
     * @param button                    Town button, 0 to 5.
     */
    void hintTown(int button);

 private:
    const Pid _casterPid;
    GraphicsImage *_background = nullptr;
};
