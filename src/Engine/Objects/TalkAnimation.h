#pragma once

#include "Core/Time/Duration.h"

#include "CharacterEnums.h"

class TalkAnimation {
 public:
    struct State {
        PortraitId portrait = PORTRAIT_INVALID;
        Duration elapsed;
        bool operator==(const State &) const = default;
    };

    void init();
    void update(Duration dt);

    int currentFrameIndex() const;
    PortraitId currentPortrait() const { return _currentPortrait; }

    /** Exact value seam; callers own validation. Neither operation initializes animation or consults globals/RNG. */
    State captureState() const noexcept;
    void restoreState(State state) noexcept;

 private:
    PortraitId _currentPortrait = PORTRAIT_INVALID;
    Duration _currentTime;
};
