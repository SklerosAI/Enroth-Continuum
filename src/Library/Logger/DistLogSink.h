#pragma once

#include <vector>
#include <mutex>

#include "LogSink.h"

/**
 * Log sink that distributes what's written into it into other log sinks.
 */
class DistLogSink : public LogSink {
 public:
    void write(const LogCategory &category, LogLevel level, std::string_view message) override;

    void addLogSink(LogSink *logSink);
    void removeLogSink(LogSink *logSink);

 private:
     // Removal waits for active writes so optional runtime tees can be destroyed safely.
     std::mutex _mutex;
     std::vector<LogSink *> _logSinks;
};
