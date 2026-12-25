#include "TestController.h"

#include <algorithm>
#include <utility>
#include <memory>
#include <string>

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/EngineIocContainer.h"
#include "Engine/mm7_data.h"
#include "Engine/Timer.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/SpellFxRenderer.h"
#include "Engine/Components/Trace/EngineTracePlayer.h"
#include "Engine/Components/Trace/EngineTraceStateAccessor.h"
#include "Engine/Components/Control/EngineController.h"
#include "Engine/Components/Deterministic/EngineDeterministicComponent.h"
#include "Engine/Spells/CastSpellInfo.h"

#include "GUI/GUIMessageQueue.h"
#include "GUI/UI/UISpellbook.h"
#include "GUI/UI/UIStatusBar.h"

#include "Io/KeyboardController.h"
#include "Io/Mouse.h"

#include "Library/FileSystem/Interface/FileSystem.h"
#include "Library/Platform/Application/PlatformApplication.h"

#include "Utility/Exception.h"

class TestControllerTickCallback : public ProxyOpenGLContext {
 public:
    explicit TestControllerTickCallback(TestController *controller): _controller(controller) {}

    virtual void swapBuffers() override {
        // This code goes first because we FIRST write the tapes, THEN jump into the control thread, and return
        // from EngineController::tick().
        if (_controller->isTaping())
            for (const auto &callback : _controller->_tapeCallbacks)
                callback();

        // This call potentially destroys `this`. Which is totally safe X). See `TestController::~TestController`.
        ProxyOpenGLContext::swapBuffers();
    }

 private:
    TestController *_controller = nullptr;
};

TestController::TestController(EngineController *controller, FileSystem *tfs, float playbackSpeed,
                               bool disposableMm7Profile, bool preserveDisposableMm7Save,
                               std::string disposableMm7Marker, bool preserveMM8CustomManifest) {
    assert(controller);
    assert(tfs);
    if (preserveMM8CustomManifest && (!disposableMm7Profile || disposableMm7Marker != ".codex-mm8-disposable-profile" ||
        engine->gameTitle() != GameTitle::MM8))
        throw Exception("Custom MM8 manifest retention requires its validated disposable MM8 profile.");

    _controller = controller;
    _tfs = tfs;
    _playbackSpeed = playbackSpeed;
    _disposableMm7Profile = disposableMm7Profile;
    _preserveDisposableMm7Save = preserveDisposableMm7Save;
    _preserveMM8CustomManifest = preserveMM8CustomManifest;
    _disposableMm7Marker = std::move(disposableMm7Marker);

    assert(engine->callObserver == nullptr);
    engine->callObserver = &_callObserver;

    application->installComponent(std::make_unique<TestControllerTickCallback>(this));
}

TestController::~TestController() {
    _callObserver.reset();
    assert(engine->callObserver == &_callObserver);
    engine->callObserver = nullptr;

    // This call destroys the `TestControllerTickCallback`. There is a slight problem with that - the fact that we are
    // here means that the main thread is currently paused inside the `swapBuffers` call, somewhere up the stack
    // is a frame for `TestControllerTickCallback::swapBuffers`, and we're destroying the object it's called on.
    // `TestControllerTickCallback::swapBuffers` is tail-calling, so this should work.
    application->removeComponent<TestControllerTickCallback>();
}

void TestController::loadGameFromTestData(std::string_view name) {
    _controller->loadGame(_tfs->read(name));
}

void TestController::playTraceFromTestData(std::string_view saveName, std::string_view traceName, std::function<void()> postLoadCallback) {
    playTraceFromTestData(saveName, traceName, 0, std::move(postLoadCallback));
}

void TestController::playTraceFromTestData(std::string_view saveName, std::string_view traceName,
                                           EngineTracePlaybackFlags flags, std::function<void()> postLoadCallback) {
    EngineTraceRecording recording;
    recording.save = _tfs->read(saveName);
    recording.trace = _tfs->read(traceName);

    ::application->component<EngineTracePlayer>()->playTrace(
        _controller,
        recording,
        flags,
        [this, postLoadCallback = std::move(postLoadCallback)] {
            if (postLoadCallback)
                postLoadCallback();

            adjustMaxFps();
            startTaping();
        }
    );
    stopTaping();
}

void TestController::prepareForNextTest() {
    // Use frame time & rng from config defaults. However, if calling playTraceFromTestData next, these will be
    // overridden by whatever is saved in the trace file.
    EngineTraceStateAccessor::prepareForPlayback(engine->config.get(), {});
    prepareForNextTestInternal();
}

void TestController::prepareForNextTest(int frameTimeMs, RandomEngineType rngType) {
    EngineTraceStateAccessor::prepareForPlayback(engine->config.get(), {});
    engine->config->debug.TraceFrameTimeMs.setValue(frameTimeMs);
    engine->config->debug.TraceRandomEngine.setValue(rngType);
    prepareForNextTestInternal();
}

bool TestController::isTaping() const {
    return _callObserver.isEnabled();
}

void TestController::startTaping() {
    assert(!isTaping());
    _callObserver.setEnabled(true);
}

void TestController::stopTaping() {
    assert(isTaping());
    _callObserver.setEnabled(false);
}

void TestController::prepareForNextTestInternal() {
    int frameTimeMs = engine->config->debug.TraceFrameTimeMs.value();
    RandomEngineType rngType = engine->config->debug.TraceRandomEngine.value();

    for (const DirectoryEntry &entry : ufs->ls("")) {
        if (_disposableMm7Profile && entry.name == _disposableMm7Marker)
            continue;
        if (_disposableMm7Profile && _disposableMm7Marker == ".codex-mm8-disposable-profile" && entry.name == ".enroth-mm8-profile")
            continue; // MM8's validated startup registry retains this title marker across the isolated test reset.
        if (_preserveMM8CustomManifest && _disposableMm7Profile && _disposableMm7Marker == ".codex-mm8-disposable-profile" && entry.name == "mods")
            continue; // Exact custom/class-pack filters retain only the manifest tree checked before engine startup.
        if (_preserveDisposableMm7Save && entry.name == "saves")
            continue;
        ufs->remove(entry.name);
    }

    _callObserver.reset();
    _tapeCallbacks.clear();
    mouse->SetMouseLook(Io::Mouse::MouseLookState::Disabled);
    ::application->component<KeyboardController>()->reset();

    // Clear the message queue, otherwise spells can roll over between test runs.
    // TODO(captainurist): this should really happen somewhere in the main loop. When new game is started, or a save is loaded.
    engine->_messageQueue->clear();

    _controller->goToMainMenu();
    adjustMaxFps(); // Set max fps AFTER going to the main menu, so that the latter one is done quickly.

    *gameTimer = Timer(); // A new game keeps the game clock, and AI and walking animations run off it.
    spellbookSelectedSpell = SPELL_NONE; // Outlives the spellbook window, and tapes read it.
    current_npc_text.clear(); // Dialogue text also outlives its window, and tapes read it.
    engine->_statusBar->clearAll(); // An event message expires on the tick clock that the restart below rewinds.
    EngineIocContainer::ResolveSpellFxRenderer()->pCharacterBuffs.fill({}); // A portrait sparkle outlives a new game.

    // Menu transition might depend on the previous test's state and consume rng calls. We don't want that, so restart
    // the deterministic component last.
    ::application->component<EngineDeterministicComponent>()->restart(frameTimeMs, rngType);
}

void TestController::adjustMaxFps() {
    // FPS are unlimited by default, and speed over x1000 isn't really distinguishable from unlimited FPS.
    if (_playbackSpeed < 1000.0f) {
        int fps = _playbackSpeed * 1000 / engine->config->debug.TraceFrameTimeMs.value();
        engine->config->graphics.FPSLimit.setValue(std::max(1, fps));
    }
}
