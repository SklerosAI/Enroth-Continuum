#pragma once

#include <string>
#include <utility>

#include "Engine/Localization.h"

#include "Library/Color/Color.h"

class StatusBar {
 public:
    static const int EVENT_DURATION = 2000; // 2s
    static const int EVENT_DURATION_SHORT = 500; // 0.5s

    const std::string &get();
    void draw();
    void drawForced(std::string_view str, Color color);
    void update();
    void clearAll();

    void setPermanent(std::string_view str);
    void clearPermanent();

    void setEvent(std::string_view str);
    void setEventShort(std::string_view str);
    void clearEvent();

    /**
     * Stops the event message's clock while a map loads. A message that is up when the load starts, or that the load
     * raises, keeps its whole duration for when the new map becomes playable.
     */
    void beginMapLoad();

    /**
     * Starts the clock of an event message held by `beginMapLoad` over from its whole duration.
     */
    void endMapLoad();

    /**
     * Clears an event message that came over a map load. Other event messages stay.
     */
    void dismissMapLoadEvent();

    template<class... Args> void setPermanent(LstrId locId, Args &&... args) {
        setPermanent(localization->format(locId, std::forward<Args>(args)...));
    }

    template<class... Args> void setEvent(LstrId locId, Args &&... args) {
        setEvent(localization->format(locId, std::forward<Args>(args)...));
    }

    template<class... Args> void setEventShort(LstrId locId, Args &&... args) {
        setEventShort(localization->format(locId, std::forward<Args>(args)...));
    }

    // TODO(captainurist): this only shows in some cases. Clicking the sky, terrain, a far away face or a building wall
    // is silent, and so is Space with nothing in reach. Make it consistent.
    void nothingHere();

    /**
     * @return                          Whether the status line shows a timed message, which hides hover hints.
     */
    bool showsEvent() const;

 private:
    std::string _statusString = "";
    void startEvent(std::string_view str, int duration);

    std::string _eventStatusString = "";
    int _eventStatusExpireTime = 0;
    int _eventDuration = 0;
    bool _mapLoading = false;
    bool _eventSpansMapLoad = false;
};
