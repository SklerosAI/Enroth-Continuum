#pragma once

#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>

#include "Engine/EngineCallObserver.h"
#include "Engine/GameTitle.h"
#include "Library/Diagnostics/RollingDiagnosticWriter.h"
#include "Library/Logger/LogSink.h"
#include "Library/Platform/Application/PlatformApplicationAware.h"
#include "Library/Platform/Filters/PlatformEventFilter.h"
#include "Library/Platform/Proxy/ProxyOpenGLContext.h"

class DistLogSink;
class Engine;
struct Party;

// Pure serialization of normalized platform events. Native opaque pointers are intentionally excluded.
Json diagnosticInput(const PlatformEvent &event);

// Reads only occupied bodies. Absent parties return null; an inactive party has a null active_character.
Json diagnosticPartyState(const Party *party);

class EngineDiagnosticRecorder : private PlatformEventFilter, private ProxyOpenGLContext, private PlatformApplicationAware, private EngineCallObserver, private LogSink {
 public:
    static std::unique_ptr<EngineDiagnosticRecorder> fromEnvironment(DistLogSink *logs, GameTitle title) noexcept;
    ~EngineDiagnosticRecorder();
    void attachEngine(Engine *engine);

 private:
    friend class PlatformIntrospection;
    EngineDiagnosticRecorder(std::unique_ptr<RollingDiagnosticWriter> writer, DistLogSink *logs, GameTitle title);
    bool event(const PlatformEvent *event) override;
    void swapBuffers() override;
    void notify(EngineCall call, const std::type_info &type, const void *data) override;
    void write(const LogCategory &category, LogLevel level, std::string_view message) override;
    void recordFrame(std::int64_t renderMicroseconds) noexcept;
    void hashDraw(std::string_view text);

    std::unique_ptr<RollingDiagnosticWriter> _writer;
    DistLogSink *_logs = nullptr;
    Engine *_engine = nullptr;
    EngineCallObserver *_previousObserver = nullptr;
    std::chrono::steady_clock::time_point _lastFrame = std::chrono::steady_clock::now();
    std::chrono::steady_clock::time_point _lastState = _lastFrame;
    std::uint64_t _frame = 0, _drawHash = 14695981039346656037ULL;
    std::uint64_t _drawCount = 0, _textCount = 0;
    std::size_t _textBytes = 0;
    std::string _lastTexts;
    Json _texts = Json::array();
    std::unordered_map<const PlatformGamepad *, int> _controllers;
    int _nextController = 0;
};
