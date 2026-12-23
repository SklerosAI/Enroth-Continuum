#include "GUI/UI/UIGameOver.h"

#include <memory>
#include <utility>

#include "GUI/GUIMessageQueue.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Localization.h"
#include "Engine/Timer.h"
#include "Engine/AssetsManager.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Evt/Processor.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/MM8SessionBacking.h"

#include "Library/Platform/Interface/Platform.h"
#include "Library/Image/Pcx.h"

#include "Media/MediaPlayer.h"

#include "Application/GameConfig.h"
#include "Application/GameOver.h"

GUIWindow_GameOver::GUIWindow_GameOver(UIMessageType releaseEvent) : GUIWindow_GameOver(releaseEvent, &CreateWinnerCertificate) {
    this->sHint = fmt::format(
        "{}\n \n{}\n \n{}",
        localization->str(LSTR_CONGRATULATIONS_ADVENTURER),
        localization->str(LSTR_WE_HOPE_THAT_YOUVE_ENJOYED_PLAYING_MIGHT),
        localization->str(LSTR_THE_MIGHT_AND_MAGIC_VII_DEVELOPMENT_TEAM));
}

void GUIWindow_GameOver::Update() {
    // draw winners certificate background
    assert(_winnerCert);
    render->DrawQuad2D(_winnerCert.get(), {0, 0});

    // draw pop up box
    if (_showPopUp) {
        Recti popupRect(120, 140, 400, 100);
        DrawMessageBox(popupRect, fmt::format("{}\n \n{}", sHint, localization->str(LSTR_PRESS_ESCAPE)));
    }
}

GUIWindow_GameOver::~GUIWindow_GameOver() {
    if (_releaseEvent != UIMSG_0)
        engine->_messageQueue->addMessageCurrentFrame(_releaseEvent, _releaseParam, 0);

    current_screen_type = prev_screen_type;
    GameOverNoSound = false;
    gameTimer->setPaused(false);
}

bool GUIWindow_GameOver::toggleAndTestFinished() {
    if (_showPopUp) return true;

    _showPopUp = true;
    return false;
}

std::optional<EvtContinuation> GUIWindow_GameOver::takeContinuation() {
    return std::nullopt;
}

void finishGameOverWindow() {
    auto continuation = pGameOverWindow->takeContinuation();
    pGameOverWindow = nullptr;
    if (continuation)
        runEvent(continuation->context, continuation->step);
}

GUIWindow_GameOver::GUIWindow_GameOver(UIMessageType releaseEvent, std::unique_ptr<GraphicsImage> (*createScreen)())
    : GUIWindow(WINDOW_GAME_OVER, {0, 0}, render->GetRenderDimensions()), _releaseEvent(releaseEvent) {
    gameTimer->setPaused(true);
    prev_screen_type = current_screen_type;
    current_screen_type = SCREEN_GAMEOVER_WINDOW;
    GameOver_Setup();
    if (createScreen)
        _winnerCert = createScreen();
}

GUIWindow_MM6GameOver::GUIWindow_MM6GameOver(mm6::FinaleEnding ending)
    : GUIWindow_GameOver(UIMSG_OnGameOverWindowClose, ending == mm6::FINALE_ENDING_WIN ? &CreateMM6WinScreen : &CreateMM6LoseScreen),
      _ending(ending), _acceptsInputAt(platform->tickCount() + 5000) {
    this->sHint = fmt::format("{}\n \n{}\n \n{}", localization->str(static_cast<LstrId>(151)), localization->str(static_cast<LstrId>(118)),
                              localization->str(static_cast<LstrId>(167)));
}

void GUIWindow_MM6GameOver::Update() {
    render->DrawQuad2D(_winnerCert.get(), {0, 0});
    if (_showPopUp) {
        Recti popupRect(120, 140, 400, 100);
        DrawMessageBox(popupRect, sHint);
    }
}

bool GUIWindow_MM6GameOver::toggleAndTestFinished() {
    if (platform->tickCount() < _acceptsInputAt)
        return false;
    if (_ending == mm6::FINALE_ENDING_LOSE || _showPopUp)
        return true;
    _showPopUp = true;
    return false;
}

static std::unique_ptr<GraphicsImage> loadMM8Certificate() {
    return GraphicsImage::Create(pcx::decode(ufs->read("MM8_Win.Pcx")));
}

GUIWindow_MM8GameOver::GUIWindow_MM8GameOver(EvtContinuation continuation)
    : GUIWindow_GameOver(UIMSG_ShowGameOverWindow, engine->config->gameplay.FixMM8EndingCertificateOrder.value() ? nullptr : &CreateMM8WinnerCertificate),
      _continuation(std::move(continuation)),
      _acceptsInputAt(platform->tickCount() + 5000), _sessionGeneration(mm8SessionBackingGeneration()),
      _resourceGeneration(engine->_mm8SessionResources->generation()), _map(std::to_underlying(engine->_currentLoadedMapId)),
      _endingMovieDue(true) {
    _releaseParam = 1;
}

GUIWindow_MM8GameOver::GUIWindow_MM8GameOver() : GUIWindow_GameOver(UIMSG_OnGameOverWindowClose, &loadMM8Certificate) {
    _showPopUp = true;
    sHint = fmt::format("{}\n \n{}\n \n{}", localization->str(static_cast<LstrId>(151)),
        localization->str(static_cast<LstrId>(118)), localization->str(static_cast<LstrId>(167)));
}

GUIWindow_MM8GameOver::~GUIWindow_MM8GameOver() {
    if (!_completed)
        _releaseEvent = UIMSG_0; // Teardown or stale ownership must not trigger the farewell/return journey.
}

void GUIWindow_MM8GameOver::Update() {
    uGameState = GAME_STATE_FINAL_WINDOW;
    if (!_winnerCert)
        return;
    render->DrawQuad2D(_winnerCert.get(), {0, 0});
    if (_showPopUp) {
        Recti popupRect(120, 140, 400, 100);
        DrawMessageBox(popupRect, sHint);
    }
}

bool GUIWindow_MM8GameOver::toggleAndTestFinished() {
    if (!_winnerCert || platform->tickCount() < _acceptsInputAt)
        return false;
    _completed = true;
    return true;
}

void GUIWindow_MM8GameOver::playEndingMovie() {
    if (!std::exchange(_endingMovieDue, false))
        return;
    gameTimer->setPaused(true); // The map load that opened the certificate restarted time.
    pMediaPlayer->PlayFullscreenMovie("wingame"); // MM8-Rel.exe 0x4BFA20 plays it before it draws the certificate.
    current_screen_type = SCREEN_GAMEOVER_WINDOW;
    if (!_winnerCert)
        _winnerCert = CreateMM8WinnerCertificate();
    _acceptsInputAt = platform->tickCount() + 5000; // The five seconds start when the certificate shows, after the load and the movie.
}

std::optional<EvtContinuation> GUIWindow_MM8GameOver::takeContinuation() {
    if (!_continuation)
        return std::nullopt;
    if (!_completed || engine->gameTitle() != GameTitle::MM8 ||
        _sessionGeneration != mm8SessionBackingGeneration() || !engine->_mm8SessionResources ||
        _resourceGeneration != engine->_mm8SessionResources->generation() || _map != std::to_underlying(engine->_currentLoadedMapId)) {
        _completed = false;
        return std::nullopt;
    }
    return std::exchange(_continuation, std::nullopt);
}
