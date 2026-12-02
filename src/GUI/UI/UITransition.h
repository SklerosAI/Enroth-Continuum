#pragma once

#include <memory>
#include <string>

#include "Engine/Evt/EvtContinuation.h"
#include "Engine/MapEnums.h"
#include "Engine/PartyPlacement.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIHouseEnums.h"

class MM8NpcTopicContinuationOwner;

class GUIWindow_Transition : public GUIWindow {
 public:
    GUIWindow_Transition(WindowType windowType, ScreenType screenType);
    virtual ~GUIWindow_Transition();

 protected:
    void createButtons(const std::string &okHint, const std::string &cancelHint, UIMessageType confirmMsg, UIMessageType cancelMsg);

    GraphicsImage *_dialogueBackground = nullptr;
};

class GUIWindow_Travel : public GUIWindow_Transition {
 public:
    GUIWindow_Travel();
    virtual ~GUIWindow_Travel() {}

    virtual void Update() override;

 private:
    void initializeMM6(const std::string &leaveHint);
    void updateMM6();
};

class GUIWindow_IndoorEntryExit : public GUIWindow_Transition {
 public:
    GUIWindow_IndoorEntryExit(HouseId transitionHouse, uint32_t exit_pic_id, const MapDestination &destination, std::string_view locationName,
                              EvtContinuation continuation);
    virtual ~GUIWindow_IndoorEntryExit();

    virtual void Update() override;

    /**
     * @return                          Where the party goes if the player confirms.
     */
    [[nodiscard]] const MapDestination &destination() const { return _destination; }

    /**
     * @return                          Event paused on this dialogue, to resume if the party stays where it is.
     */
    [[nodiscard]] EvtContinuation continuation() const { return _continuation; }
    std::unique_ptr<MM8NpcTopicContinuationOwner> takeNpcContinuationOwner();

    std::string _mapName = "";
    int _transitionStringId = 0;

 private:
    GUIWindow_IndoorEntryExit(HouseId transitionHouse, uint32_t exitPicture, const MapDestination &destination,
        std::string_view locationName, EvtContinuation continuation, std::unique_ptr<MM8NpcTopicContinuationOwner> owner);
    static std::unique_ptr<MM8NpcTopicContinuationOwner> claimNpcContinuation(const EvtContinuation &continuation);
    void initializeMM6(HouseId transitionHouse, unsigned exitPictureId);
    void updateMM6();
    bool _mm6Unsupported = false;
    MapId _mm6TitleMap = MAP_INVALID;

    MapDestination _destination;
    EvtContinuation _continuation;
    std::unique_ptr<MM8NpcTopicContinuationOwner> _mm8NpcOwner;
};
