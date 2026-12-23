#pragma once

#include <cstdint>
#include <memory>
#include <optional>

#include "Engine/Evt/EvtContinuation.h"

#include "Engine/MM6/MM6Finale.h"

#include "GUI/GUIWindow.h"

class GUIWindow_GameOver : public GUIWindow {
 public:
    explicit GUIWindow_GameOver(UIMessageType releaseEvent = UIMSG_OnGameOverWindowClose);
    virtual ~GUIWindow_GameOver();

    virtual void Update() override;

    virtual bool toggleAndTestFinished();

    /** Only a completed MM8 certificate returns its interrupted script, once, before its farewell message. */
    virtual std::optional<EvtContinuation> takeContinuation();

 protected:
    /**
     * Pauses the game and opens the window over the screen that `createScreen` draws.
     *
     * @param releaseEvent              Message posted when the window closes.
     * @param createScreen              Draws the window's background and returns it. Null defers drawing.
     */
    GUIWindow_GameOver(UIMessageType releaseEvent, std::unique_ptr<GraphicsImage> (*createScreen)());

    UIMessageType _releaseEvent = UIMSG_0;
    int _releaseParam = 0;
    bool _showPopUp = false;
    std::unique_ptr<GraphicsImage> _winnerCert;
};

/** Close through input, then resume an MM8 certificate's script after the old window has been destroyed. */
void finishGameOverWindow();

/** MM8's synchronous certificate and separate queued farewell. Houses 600 and 601 both use this path. */
class GUIWindow_MM8GameOver : public GUIWindow_GameOver {
 public:
    explicit GUIWindow_MM8GameOver(EvtContinuation continuation);
    GUIWindow_MM8GameOver();
    virtual ~GUIWindow_MM8GameOver();
    virtual void Update() override;
    virtual bool toggleAndTestFinished() override;
    virtual std::optional<EvtContinuation> takeContinuation() override;

    /** Stops time and plays the ending movie once, before the certificate takes input. The farewell window has no movie. */
    void playEndingMovie();

 private:
    std::optional<EvtContinuation> _continuation;
    int64_t _acceptsInputAt = 0;
    uint64_t _sessionGeneration = 0;
    uint64_t _resourceGeneration = 0;
    int _map = 0;
    bool _completed = false;
    bool _endingMovieDue = false;
};

/**
 * MM6 ending screen. It takes a key or a click once it has been up for 5 seconds. The win screen then shows the
 * farewell box, which closes on the next one, the losing screen closes right away.
 */
class GUIWindow_MM6GameOver : public GUIWindow_GameOver {
 public:
    explicit GUIWindow_MM6GameOver(mm6::FinaleEnding ending);

    virtual void Update() override;

    virtual bool toggleAndTestFinished() override;

 private:
    mm6::FinaleEnding _ending;
    int64_t _acceptsInputAt = 0;
};
