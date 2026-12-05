#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

#include "Library/Json/Json.h"

/** Private passive journal. It never creates saves, controls game timing or provides deterministic replay. */
class RollingDiagnosticWriter {
 public:
    struct Options {
        std::uint64_t bucketMilliseconds = 60000;
        std::size_t maximumChunkBytes = 32 * 1024 * 1024;
        std::size_t maximumQueuedBytes = 8 * 1024 * 1024;
        std::size_t maximumRecordBytes = 256 * 1024;
        std::uint64_t minimumFreeBytes = 2ULL * 1024 * 1024 * 1024;
        // Empty in production; deterministic storage-pressure tests never allocate a large file.
        std::function<std::uint64_t()> availableBytes;
        std::function<std::uint64_t()> clock;  // Injectable monotonic milliseconds, for unit tests only.
    };
    static constexpr std::string_view markerName = ".enroth-recording-session";
    static constexpr std::string_view markerText = "Enroth Continuum rolling diagnostics v1\n";

    explicit RollingDiagnosticWriter(const std::filesystem::path &session);
    RollingDiagnosticWriter(const std::filesystem::path &session, Options options);
    ~RollingDiagnosticWriter();
    RollingDiagnosticWriter(const RollingDiagnosticWriter &) = delete;
    RollingDiagnosticWriter &operator=(const RollingDiagnosticWriter &) = delete;

    bool append(std::string_view kind, const Json &payload) noexcept;
    void markIncomplete(std::string_view reason) noexcept;
    bool healthy() const noexcept;
    std::string error() const;
    void flush();  // Test/teardown barrier only, never called by a frame/input/log hook.
    void finish() noexcept;

 private:
    struct Impl;
    std::unique_ptr<Impl> _impl;
};

// Runtime installation/removal happens before/after GUI operations, including the joined test control thread.
void setRuntimeDiagnosticWriter(RollingDiagnosticWriter *writer) noexcept;
void recordDiagnosticGuiMessage(std::string_view operation, int type, int param, int param2) noexcept;
