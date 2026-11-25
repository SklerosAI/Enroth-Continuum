#pragma once

#include "Engine/MM6/MM6TravelSpells.h"
#include "Engine/Pid.h"

#include "GUI/UI/UIBooks.h"

class GraphicsImage;

class GUIWindow_MM6LloydsBook : public GUIWindow_Book {
 public:
    explicit GUIWindow_MM6LloydsBook(Pid caster);
    virtual ~GUIWindow_MM6LloydsBook() {}
    virtual void Update() override;

    void flipButtonClicked(bool recalling);
    void hintBeaconSlot(int slot);
    void installOrRecallBeacon(int slot);

 private:
    const Pid _caster;
    const mm6::LloydsBeaconCast _cast;
    int _slots = 0;
    bool _recalling = false;
    GraphicsImage *_background = nullptr;
    GraphicsImage *_recallBackground = nullptr;
    GraphicsImage *_border = nullptr;
};
