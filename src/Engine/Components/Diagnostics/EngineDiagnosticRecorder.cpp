#include "EngineDiagnosticRecorder.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <string>
#include <stdexcept>
#include <utility>

#include "Engine/Data/SoundEnums.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Objects/CharacterEnums.h"
#include "Engine/Objects/MonsterEnums.h"
#include "Engine/Party.h"
#include "Engine/Timer.h"
#include "GUI/GUIWindow.h"
#include "Library/Logger/DistLogSink.h"
#include "Media/AudioTrack.h"

Json diagnosticInput(const PlatformEvent &event) {
    Json result = {{"type", static_cast<int>(event.type)}};
    switch (event.type) {
        case EVENT_KEY_PRESS:
        case EVENT_KEY_RELEASE: {
            const auto &key = static_cast<const PlatformKeyEvent &>(event);
            result["key"] = static_cast<int>(key.key);
            result["mods"] = static_cast<std::uint32_t>(key.mods);
            result["repeat"] = key.isAutoRepeat;
            break;
        }
        case EVENT_MOUSE_BUTTON_PRESS:
        case EVENT_MOUSE_BUTTON_RELEASE:
        case EVENT_MOUSE_MOVE: {
            const auto &mouse = static_cast<const PlatformMouseEvent &>(event);
            result["button"] = static_cast<int>(mouse.button);
            result["buttons"] = static_cast<int>(mouse.buttons);
            result["x"] = mouse.pos.x;
            result["y"] = mouse.pos.y;
            result["dx"] = mouse.rel.x;
            result["dy"] = mouse.rel.y;
            result["double"] = mouse.isDoubleClick;
            break;
        }
        case EVENT_MOUSE_WHEEL: {
            const auto &wheel = static_cast<const PlatformWheelEvent &>(event);
            result["x"] = wheel.angleDelta.x;
            result["y"] = wheel.angleDelta.y;
            break;
        }
        case EVENT_WINDOW_MOVE: {
            const auto &move = static_cast<const PlatformMoveEvent &>(event);
            result["x"] = move.pos.x;
            result["y"] = move.pos.y;
            break;
        }
        case EVENT_WINDOW_RESIZE: {
            const auto &resize = static_cast<const PlatformResizeEvent &>(event);
            result["width"] = resize.size.w;
            result["height"] = resize.size.h;
            break;
        }
        case EVENT_TEXT_INPUT:
            result["text"] = static_cast<const PlatformTextInputEvent &>(event).text;
            break;
        case EVENT_GAMEPAD_KEY_PRESS:
        case EVENT_GAMEPAD_KEY_RELEASE:
            result["key"] = static_cast<int>(static_cast<const PlatformGamepadKeyEvent &>(event).key);
            break;
        case EVENT_GAMEPAD_AXIS: {
            const auto &axis = static_cast<const PlatformGamepadAxisEvent &>(event);
            result["axis"] = static_cast<int>(axis.axis);
            result["value"] = axis.value;
            break;
        }
        case EVENT_GAMEPAD_CONNECTED:
        case EVENT_GAMEPAD_DISCONNECTED:
        case EVENT_WINDOW_ACTIVATE:
        case EVENT_WINDOW_DEACTIVATE:
        case EVENT_WINDOW_CLOSE_REQUEST:
            break;
        default:
            return nullptr;  // SDL-native pointers are not durable data; supported normalized events are recorded separately.
    }
    return result;
}

Json diagnosticPartyState(const Party *party) {
    if (!party)
        return nullptr;
    const Json active = party->hasActiveCharacter() ? Json(party->activeCharacterIndex()) : Json(nullptr);
    Json result = {{"party",
                    {{"x", party->pos.x},
                     {"y", party->pos.y},
                     {"z", party->pos.z},
                     {"yaw", party->_viewYaw},
                     {"pitch", party->_viewPitch},
                     {"active_character", active},
                     {"playing_ticks", party->playing_time.ticks()}}},
                   {"characters", Json::array()}};
    for (const auto &character : party->pCharacters) result["characters"].push_back({{"hp", character.health}, {"mp", character.mana}});
    return result;
}

std::unique_ptr<EngineDiagnosticRecorder> EngineDiagnosticRecorder::fromEnvironment(DistLogSink *logs, GameTitle title) noexcept {
    const char *path = std::getenv("ENROTH_RECORDING_PATH");
    if (!path || !*path)
        return nullptr;
    try {
        auto writer = std::make_unique<RollingDiagnosticWriter>(std::filesystem::path(path));
        return std::unique_ptr<EngineDiagnosticRecorder>(new EngineDiagnosticRecorder(std::move(writer), logs, title));
    } catch (const std::exception &error) {
        std::fprintf(stderr, "Enroth rolling diagnostics unavailable: %s\n", error.what());
    } catch (...) {
        std::fputs("Enroth rolling diagnostics unavailable: unexpected initialization failure\n", stderr);
    }
    return nullptr;  // No fallback directory and no change to gameplay/profile behavior.
}

EngineDiagnosticRecorder::EngineDiagnosticRecorder(std::unique_ptr<RollingDiagnosticWriter> writer, DistLogSink *logs, GameTitle title)
    : PlatformEventFilter(EVENTS_ALL), _writer(std::move(writer)), _logs(logs) {
    _writer->append("runtime_start", {{"title", static_cast<int>(title)},
                                      {"pixel_capture", false},
                                      {"replayable", false},
                                      {"state_interval_ms", 100},
                                      {"logger_coverage", "emitted messages at unchanged configured level"},
                                      {"output_coverage", "GUI queue, rendered GUI text snapshots, sound/music/speech/video requests, draw count/hash; not full3D/pixels/memory"}});
    _logs->addLogSink(this);
    setRuntimeDiagnosticWriter(_writer.get());
}

EngineDiagnosticRecorder::~EngineDiagnosticRecorder() {
    attachEngine(nullptr);
    setRuntimeDiagnosticWriter(nullptr);
    _logs->removeLogSink(this);  // Waits for any log callback before destroying the sink.
    _writer->append("runtime_stop", {{"frames", _frame}});
    _writer->finish();
}

void EngineDiagnosticRecorder::attachEngine(Engine *target) {
    if (_engine && _engine->callObserver == this)
        _engine->callObserver = _previousObserver;
    _engine = target;
    _previousObserver = target ? target->callObserver : nullptr;
    if (target)
        target->callObserver = this;
}

bool EngineDiagnosticRecorder::event(const PlatformEvent *event) {
    if (!_writer->healthy())
        return false;
    try {
        if (event->type == EVENT_TEXT_INPUT && static_cast<const PlatformTextInputEvent *>(event)->text.size() > 32768) {
            _writer->markIncomplete("Input text diagnostic byte limit reached");
            return false;
        }
        Json data = diagnosticInput(*event);
        if (!data.is_null()) {
            if (event->type == EVENT_GAMEPAD_CONNECTED || event->type == EVENT_GAMEPAD_DISCONNECTED || event->type == EVENT_GAMEPAD_KEY_PRESS || event->type == EVENT_GAMEPAD_KEY_RELEASE ||
                event->type == EVENT_GAMEPAD_AXIS) {
                auto *controller = static_cast<const PlatformGamepadEvent *>(event)->gamepad;
                auto [entry, inserted] = _controllers.try_emplace(controller, _nextController);
                if (inserted)
                    ++_nextController;
                data["controller"] = entry->second;
                if (event->type == EVENT_GAMEPAD_DISCONNECTED)
                    _controllers.erase(entry);
            }
            data["frame"] = _frame;
            _writer->append("input", data);
        }
    } catch (...) {
        _writer->markIncomplete("Input diagnostic serialization failed");
    }
    return false;  // Observe before consumers; never consume or alter an input.
}

void EngineDiagnosticRecorder::hashDraw(std::string_view text) {
    for (unsigned char byte : text) {
        _drawHash ^= byte;
        _drawHash *= 1099511628211ULL;
    }
}

void EngineDiagnosticRecorder::notify(EngineCall call, const std::type_info &type, const void *data) {
    if (!_writer->healthy()) {
        if (_previousObserver)
            _previousObserver->dispatch(call, type, data);
        return;
    }
    try {
        if (call == CALL_DRAW_2D_QUAD && type == typeid(DrawnQuad)) {
            const auto &quad = *static_cast<const DrawnQuad *>(data);
            ++_drawCount;
            hashDraw(quad.texture);
            hashDraw(std::to_string(quad.position.x));
            hashDraw(",");
            hashDraw(std::to_string(quad.position.y));
        } else if (call == CALL_GUIWINDOW_DRAWN_TEXT && type == typeid(DrawnText)) {
            const auto &text = *static_cast<const DrawnText *>(data);
            ++_textCount;
            if (text.text.size() > 32768 - _textBytes) {
                throw std::runtime_error("GUI text frame byte limit reached");
            }
            _textBytes += text.text.size();
            _texts.push_back({{"text", text.text}, {"x", text.position.x}, {"y", text.position.y}, {"rgba", {text.color.r, text.color.g, text.color.b, text.color.a}}});
        } else if (call == CALL_GUIWINDOW_DRAWN_TITLE_LINE && type == typeid(DrawnLine)) {
            const auto &text = *static_cast<const DrawnLine *>(data);
            ++_textCount;
            if (text.text.size() > 32768 - _textBytes) {
                throw std::runtime_error("GUI text frame byte limit reached");
            }
            _textBytes += text.text.size();
            _texts.push_back({{"title", text.text}, {"x", text.position.x}, {"y", text.position.y}, {"rgba", {text.color.r, text.color.g, text.color.b, text.color.a}}});
        } else if (call != CALL_DRAW_2D_TEXTURE && call != CALL_DRAW_2D_LINE && call != CALL_GUIWINDOW_DRAWTEXT &&
                   call != CALL_DRAWN_TEXT_BOUNDS) {
            Json output = {{"call", static_cast<int>(call)}, {"frame", _frame}};
            if (type == typeid(int)) {
                output["value"] = *static_cast<const int *>(data);
            } else if (type == typeid(float)) {
                output["value"] = *static_cast<const float *>(data);
            } else if (type == typeid(SoundId)) {
                output["value"] = static_cast<int>(*static_cast<const SoundId *>(data));
            } else if (type == typeid(MusicId)) {
                output["value"] = static_cast<int>(*static_cast<const MusicId *>(data));
            } else if (type == typeid(SpeechId)) {
                output["value"] = static_cast<int>(*static_cast<const SpeechId *>(data));
            } else if (type == typeid(MonsterSpecialAttack)) {
                output["value"] = static_cast<int>(*static_cast<const MonsterSpecialAttack *>(data));
            } else if (type == typeid(UIMessageType)) {
                output["value"] = static_cast<int>(*static_cast<const UIMessageType *>(data));
            } else if (type == typeid(std::string)) {
                const auto &text = *static_cast<const std::string *>(data);
                if (text.size() > 32768)
                    _writer->markIncomplete("Engine output text byte limit reached");
                else
                    output["value"] = text;
            } else {
                output["unsupported_payload"] = true;
                _writer->markIncomplete("Unknown semantic engine output payload");
            }
            _writer->append("engine_output", output);
        }
        if (_texts.size() > 2048) {
            _texts.clear();
            _writer->markIncomplete("GUI text frame count limit reached;no silent truncation");
        }
    } catch (const std::exception &error) {
        _writer->markIncomplete(error.what());
    } catch (...) {
        _writer->markIncomplete("Engine output diagnostic serialization failed");
    }
    if (_previousObserver)
        _previousObserver->dispatch(call, type, data);  // Preserve existing observers without guessing their payload type.
}

void EngineDiagnosticRecorder::write(const LogCategory &category, LogLevel level, std::string_view message) {
    if (!_writer->healthy())
        return;
    if (message.size() > 32768) {
        _writer->markIncomplete("Game log record byte limit reached");
        return;
    }
    try {
        _writer->append("log", {{"category", category.name()}, {"level", static_cast<int>(level)}, {"message", message}});
    } catch (...) {
        _writer->markIncomplete("Game log diagnostic serialization failed");
    }
}

void EngineDiagnosticRecorder::swapBuffers() {
    auto before = std::chrono::steady_clock::now();
    ProxyOpenGLContext::swapBuffers();
    recordFrame(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - before).count());
}

void EngineDiagnosticRecorder::recordFrame(std::int64_t renderMicroseconds) noexcept {
    if (!_writer->healthy()) {
        _texts.clear();
        return;
    }
    try {
        auto current = std::chrono::steady_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(current - _lastFrame).count();
        _writer->append("frame",
                        {{"frame", _frame}, {"interval_us", elapsed}, {"present_us", renderMicroseconds}, {"draw_2d_count", _drawCount}, {"draw_hash", _drawHash}, {"text_count", _textCount}});
        std::string texts = _texts.dump(-1, ' ', false, Json::error_handler_t::replace);
        if (texts != _lastTexts) {
            _writer->append("gui_texts", {{"frame", _frame}, {"texts", _texts}});
            _lastTexts = std::move(texts);
        }
        if (current - _lastState >= std::chrono::milliseconds(100)) {
            Json state = {{"frame", _frame}, {"screen", static_cast<int>(current_screen_type)}, {"game_state", static_cast<int>(uGameState)}};
            if (_engine) {
                state["map_id"] = static_cast<int>(_engine->_currentLoadedMapId);
                state["title"] = static_cast<int>(_engine->gameTitle());
                state["observer_attached"] = _engine->callObserver == this;
                if (_engine->callObserver != this)
                    _writer->markIncomplete("Engine diagnostic observer was replaced");
            }
            if (_engine) {
                Json party = diagnosticPartyState(pParty);
                if (!party.is_null())
                    state.update(party);
            }
            if (gameTimer)
                state["dt_ticks"] = gameTimer->dt().ticks();
            _writer->append("state", state);
            _lastState = current;
        }
        ++_frame;
        _lastFrame = current;
        _drawCount = 0;
        _textCount = 0;
        _textBytes = 0;
        _drawHash = 14695981039346656037ULL;
        _texts.clear();
    } catch (...) {
        _writer->markIncomplete("Frame/state diagnostic serialization failed");
    }
}
