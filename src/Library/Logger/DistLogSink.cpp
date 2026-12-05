#include "DistLogSink.h"

void DistLogSink::write(const LogCategory &category, LogLevel level, std::string_view message) {
    std::lock_guard guard(_mutex);
    for (auto &&logSink : _logSinks)
        logSink->write(category, level, message);
}

void DistLogSink::addLogSink(LogSink *logSink) {
    std::lock_guard guard(_mutex);
    _logSinks.push_back(logSink);
}

void DistLogSink::removeLogSink(LogSink *logSink) {
    std::lock_guard guard(_mutex);
    std::erase(_logSinks, logSink);
}
