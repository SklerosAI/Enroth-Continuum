#include "RollingDiagnosticWriter.h"

#ifndef _WIN32
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>
#endif

#include <atomic>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <deque>
#include <mutex>
#include <map>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>

namespace {
std::atomic<RollingDiagnosticWriter *> runtimeWriter = nullptr;

void require(bool value, std::string_view message) {
    if (!value)
        throw std::runtime_error(std::string(message));
}
// Refuse oversized/deep payloads before copying/dumping them. Six bytes per source byte covers JSON escaping.
bool fitsJson(const Json &value, std::size_t &remaining, int depth = 0) {
    if (depth > 64)
        return false;
    auto take = [&remaining](std::size_t count) {
        if (count > remaining)
            return false;
        remaining -= count;
        return true;
    };
    if (value.is_string()) {
        const auto &text = value.get_ref<const std::string &>();
        return text.size() <= remaining / 6 && take(text.size() * 6 + 2);
    }
    if (value.is_array() || value.is_object()) {
        if (!take(2))
            return false;
        for (auto entry = value.begin(); entry != value.end(); ++entry) {
            if (!take(1))
                return false;
            if (value.is_object() && (entry.key().size() > remaining / 6 || !take(entry.key().size() * 6 + 3)))
                return false;
            if (!fitsJson(entry.value(), remaining, depth + 1))
                return false;
        }
        return true;
    }
    return take(32);
}

#ifndef _WIN32
struct Descriptor {
    explicit Descriptor(int value = -1) : value(value) {}
    ~Descriptor() {
        if (value >= 0)
            ::close(value);
    }
    int release() { return std::exchange(value, -1); }
    int value;
};
int openDirectory(const std::filesystem::path &path) {
    require(path.is_absolute() && path == path.lexically_normal(), "Recording path must be absolute and normalized");
    Descriptor current(::open("/", O_RDONLY | O_DIRECTORY | O_CLOEXEC));
    require(current.value >= 0, "Cannot open recording filesystem root");
    for (const auto &part : path.relative_path()) {
        require(!part.empty() && part != "." && part != "..", "Invalid recording path component");
        Descriptor next(::openat(current.value, part.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
        require(next.value >= 0, "Recording path is unavailable or contains a symlink");
        ::close(current.release());
        current.value = next.release();
    }
    return current.release();
}
void writeAll(int fd, std::string_view text) {
    while (!text.empty()) {
        ssize_t count = ::write(fd, text.data(), text.size());
        if (count < 0 && errno == EINTR)
            continue;
        require(count > 0, "Cannot write recording data");
        text.remove_prefix(count);
    }
}
void syncFile(int fd) {
    require(::fsync(fd) == 0, "Cannot flush recording data");
}
#endif
}  // namespace

struct RollingDiagnosticWriter::Impl {
    struct Record {
        std::uint64_t time;
        std::uint64_t sequence;
        std::string kind;
        std::string line;
    };
    Options options;
    std::filesystem::path session;
    std::chrono::steady_clock::time_point epoch = std::chrono::steady_clock::now();
    const std::int64_t originSystemNs = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    const std::int64_t originMonotonicNs = std::chrono::duration_cast<std::chrono::nanoseconds>(epoch.time_since_epoch()).count();
    std::map<std::string, std::string> baselines;
    int rootFd = -1, directoryFd = -1, chunkFd = -1;
    std::uint64_t device = 0, inode = 0, bucket = 0, accepted = 0, gap = 0, statusSerial = 0;
    std::atomic<std::uint64_t> written = 0;
    bool hasBucket = false, stopping = false, busy = false;
    bool destinationWritable = true;
    std::size_t chunkBytes = 0, queuedBytes = 0;
    std::deque<std::pair<std::uint64_t, std::string>> chunks;
    std::deque<Record> queue;
    mutable std::mutex mutex;
    std::condition_variable wake, drained;
    std::string failure;
    std::thread thread;

    Impl(std::filesystem::path path, Options limits) : options(std::move(limits)), session(std::move(path)) {
#ifdef _WIN32
        throw std::runtime_error("Secure rolling diagnostics currently requires a POSIX filesystem");
#else
        require(options.bucketMilliseconds > 0 && options.maximumRecordBytes > 0 && options.maximumQueuedBytes > 0 && options.maximumChunkBytes > 1024, "Invalid recording limits");
        Descriptor root(openDirectory(session));
        struct stat info = {};
        require(::fstat(root.value, &info) == 0 && info.st_uid == ::getuid() && (info.st_mode & 0777) == 0700, "Recording session must be owned and mode0700");
        device = info.st_dev;
        inode = info.st_ino;
        Descriptor marker(::openat(root.value, std::string(markerName).c_str(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC));
        require(marker.value >= 0 && ::fstat(marker.value, &info) == 0 && S_ISREG(info.st_mode) && info.st_nlink == 1 && info.st_uid == ::getuid() && (info.st_mode & 0777) == 0600 &&
                    info.st_size == markerText.size(),
                "Recording opt-in marker is missing, redirected or incompatible");
        std::string text(markerText.size(), '\0');
        require(::read(marker.value, text.data(), text.size()) == static_cast<ssize_t>(text.size()) && text == markerText, "Recording opt-in marker has incompatible bytes");
        requireSpace(root.value);
        require(::mkdirat(root.value, "engine-diagnostics", 0700) == 0, "Recording engine directory must be new and exclusive");
        Descriptor directory(::openat(root.value, "engine-diagnostics", O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
        require(directory.value >= 0, "Cannot open exclusive recording engine directory");
        rootFd = root.release();
        directoryFd = directory.release();
        try {
            rotate(now());
            status(false);
            thread = std::thread(&Impl::run, this);
        } catch (...) {
            if (chunkFd >= 0)
                ::close(chunkFd);
            ::close(directoryFd);
            ::close(rootFd);
            throw;
        }
#endif
    }
    ~Impl() {
        finish();
#ifndef _WIN32
        if (chunkFd >= 0)
            ::close(chunkFd);
        if (directoryFd >= 0)
            ::close(directoryFd);
        if (rootFd >= 0)
            ::close(rootFd);
#endif
    }
    std::uint64_t now() const {
        if (options.clock)
            return options.clock();
        return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - epoch).count();
    }
    void failLocked(std::string_view reason, std::uint64_t firstGap) {
        if (failure.empty()) {
            failure = reason;
            gap = firstGap;
            // Never log through Logger from a log tee failure.
            std::fprintf(stderr, "Enroth rolling diagnostics incomplete: %s\n", failure.c_str());
            std::fflush(stderr);
        } else if (firstGap < gap) {
            gap = firstGap;
        }
        wake.notify_all();
    }
    void finish() noexcept {
        {
            std::lock_guard guard(mutex);
            stopping = true;
            wake.notify_all();
        }
        if (thread.joinable())
            thread.join();
    }
    void requireSpace(int fd) {
#ifndef _WIN32
        std::uint64_t available;
        if (options.availableBytes) {
            available = options.availableBytes();
        } else {
            struct statvfs space = {};
            require(::fstatvfs(fd, &space) == 0, "Cannot inspect recording free space");
            const std::uint64_t unit = space.f_frsize ? space.f_frsize : space.f_bsize;
            require(unit > 0, "Invalid recording filesystem block size");
            available = static_cast<std::uint64_t>(space.f_bavail) * unit;
        }
        // Reserve a complete bounded record plus rotating state/text/header/status metadata.
        const std::uint64_t reserve = static_cast<std::uint64_t>(options.maximumRecordBytes) * 4 + 8192;
        require(available >= options.minimumFreeBytes && reserve <= available - options.minimumFreeBytes, "Recording free-space floor/reserve reached;no further journal writes");
#endif
    }
    void checkDestination() {
#ifndef _WIN32
        try {
            Descriptor root(openDirectory(session));
            struct stat info = {}, retained = {}, current = {};
            require(::fstat(root.value, &info) == 0 && info.st_dev == device && info.st_ino == inode && info.st_uid == ::getuid() && (info.st_mode & 0777) == 0700,
                    "Recording destination was replaced or disconnected");
            Descriptor child(::openat(root.value, "engine-diagnostics", O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
            require(child.value >= 0 && ::fstat(child.value, &current) == 0 && ::fstat(directoryFd, &retained) == 0 && current.st_dev == retained.st_dev && current.st_ino == retained.st_ino &&
                        current.st_uid == ::getuid() && (current.st_mode & 0777) == 0700,
                    "Recording engine directory was replaced or disconnected");
            requireSpace(child.value);
        } catch (...) {
            destinationWritable = false;
            throw;
        }
#endif
    }
    void rotate(std::uint64_t milliseconds) {
#ifndef _WIN32
        checkDestination();
        std::uint64_t next = milliseconds / options.bucketMilliseconds;
        if (hasBucket && next == bucket)
            return;
        require(!hasBucket || next > bucket, "Recording monotonic clock moved backwards");
        if (chunkFd >= 0) {
            syncFile(chunkFd);
            ::close(std::exchange(chunkFd, -1));
        }
        // Retire only this writer's known files, before adding a fourth chunk.
        while (!chunks.empty() && chunks.front().first + 2 < next) {
            require(::unlinkat(directoryFd, chunks.front().second.c_str(), 0) == 0, "Cannot retire owned recording chunk");
            chunks.pop_front();
        }
        std::string name = "chunk-" + std::to_string(next) + ".jsonl";
        Descriptor file(::openat(directoryFd, name.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600));
        require(file.value >= 0, "Cannot create exclusive recording chunk");
        std::string header = Json{{"schema", "enroth-rolling-diagnostics-v1"},
                                  {"bucket", next},
                                  {"start_mono_ms", next * options.bucketMilliseconds},
                                  {"origin_system_ns", originSystemNs},
                                  {"origin_monotonic_ns", originMonotonicNs},
                                  {"bucket_ms", options.bucketMilliseconds},
                                  {"coverage", "normalized inputs, GUI queue, semantic outputs, frame/state summaries and emitted logs; not pixels, exhaustive memory or replay"}}
                                 .dump() +
                             '\n';
        writeAll(file.value, header);
        chunkFd = file.release();
        chunkBytes = header.size();
        bucket = next;
        hasBucket = true;
        chunks.emplace_back(next, name);
        for (const auto &[kind, line] : baselines) {
            std::string baseline = "{\"kind\":\"baseline\",\"source\":" + line.substr(0, line.size() - 1) + "}\n";
            require(baseline.size() <= options.maximumChunkBytes - chunkBytes, "Recording chunk baseline exceeds byte limit");
            writeAll(chunkFd, baseline);
            chunkBytes += baseline.size();
        }
        syncFile(directoryFd);
#endif
    }
    void status(bool stopped) {
#ifndef _WIN32
        // A disconnected/replaced/full destination must never receive even a status write via retained descriptors.
        if (!destinationWritable)
            return;
        checkDestination();
        Json data;
        {
            std::lock_guard guard(mutex);
            data = {{"state", failure.empty() ? (stopped ? "stopped" : "active") : "incomplete"},
                    {"complete", failure.empty()},
                    {"error", failure},
                    {"accepted_sequence", accepted},
                    {"written_sequence", written.load()},
                    {"first_gap_sequence", gap},
                    {"queued_bytes", queuedBytes}};
        }
        data["origin_system_ns"] = originSystemNs;
        data["origin_monotonic_ns"] = originMonotonicNs;
        data["clock"] = "std::chrono::steady_clock relative mono_ms;origin system and monotonic pair, not assumed to share Python epoch";
        data["schema"] = "enroth-rolling-diagnostics-v1";
        data["mono_ms"] = now();
        data["active_bucket"] = bucket;
        data["bucket_ms"] = options.bucketMilliseconds;
        data["retained_chunks"] = chunks.size();
        data["maximum_chunk_bytes"] = options.maximumChunkBytes;
        data["maximum_queue_bytes"] = options.maximumQueuedBytes;
        data["minimum_free_bytes"] = options.minimumFreeBytes;
        data["retention"] = "two completed minute buckets plus active;120..180 seconds after warmup";
        data["replayable"] = false;
        data["durability"] = "JSONL append;fsync each second/rotation/clean stop;crash may leave partial final line";
        std::string temporary = "status-" + std::to_string(++statusSerial) + ".tmp";
        Descriptor file(::openat(directoryFd, temporary.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600));
        require(file.value >= 0, "Cannot create recording status");
        writeAll(file.value, data.dump() + '\n');
        syncFile(file.value);
        require(::renameat(directoryFd, temporary.c_str(), directoryFd, "status.json") == 0, "Cannot publish recording status");
        syncFile(directoryFd);
#endif
    }
    void run() noexcept {
        auto lastFlush = std::chrono::steady_clock::now();
        try {
            while (true) {
                std::deque<Record> batch;
                bool stop, failed;
                {
                    std::unique_lock guard(mutex);
                    wake.wait_for(guard, std::chrono::milliseconds(250), [this] { return stopping || !queue.empty() || !failure.empty(); });
                    batch.swap(queue);
                    busy = true;
                    stop = stopping;
                    failed = !failure.empty();
                }
                for (const Record &record : batch) {
                    rotate(record.time);
#ifndef _WIN32
                    require(record.line.size() <= options.maximumChunkBytes - chunkBytes, "Recording chunk byte limit reached;no silent truncation");
                    writeAll(chunkFd, record.line);
#endif
                    chunkBytes += record.line.size();
                    written = record.sequence;
                    if (record.kind == "gui_texts" || record.kind == "state" || record.kind == "runtime_start")
                        baselines[record.kind] = record.line;
                    std::lock_guard guard(mutex);
                    queuedBytes -= record.line.size();
                }
                auto current = std::chrono::steady_clock::now();
                if (stop || failed || current - lastFlush >= std::chrono::seconds(1)) {
                    // A producer could have queued older events while this batch was being written.
                    // Only advance the idle bucket after choosing the clock under the enqueue mutex with an empty queue.
                    bool idle;
                    std::uint64_t clock;
                    {
                        std::lock_guard guard(mutex);
                        idle = queue.empty();
                        clock = now();
                    }
                    if (idle)
                        rotate(clock);
#ifndef _WIN32
                    syncFile(chunkFd);
#endif
                    status(stop);
                    lastFlush = current;
                }
                {
                    std::lock_guard guard(mutex);
                    busy = false;
                    drained.notify_all();
                    if ((stop || failed) && queue.empty())
                        break;
                }
            }
        } catch (const std::exception &error) {
            {
                std::lock_guard guard(mutex);
                failLocked(error.what(), written.load() + 1);
            }
            try {
                status(true);
            } catch (...) {
            }
        } catch (...) {
            {
                std::lock_guard guard(mutex);
                failLocked("Unexpected recording writer failure", written.load() + 1);
            }
            try {
                status(true);
            } catch (...) {
            }
        }
        std::lock_guard guard(mutex);
        queue.clear();
        queuedBytes = 0;
        busy = false;
        drained.notify_all();
    }
};

RollingDiagnosticWriter::RollingDiagnosticWriter(const std::filesystem::path &session) : RollingDiagnosticWriter(session, Options{}) {
}
RollingDiagnosticWriter::RollingDiagnosticWriter(const std::filesystem::path &session, Options options) : _impl(std::make_unique<Impl>(session, std::move(options))) {
}
RollingDiagnosticWriter::~RollingDiagnosticWriter() = default;

bool RollingDiagnosticWriter::append(std::string_view kind, const Json &payload) noexcept {
    try {
        std::lock_guard guard(_impl->mutex);
        if (_impl->stopping || !_impl->failure.empty())
            return false;
        auto sequence = _impl->accepted + 1;
        std::size_t remaining = _impl->options.maximumRecordBytes;
        if (kind.size() > 128 || remaining < 128 + kind.size() * 6) {
            _impl->failLocked("Recording record byte limit reached", sequence);
            return false;
        }
        remaining -= 128 + kind.size() * 6;
        if (!fitsJson(payload, remaining)) {
            _impl->failLocked("Recording record byte/depth limit reached;no silent truncation", sequence);
            return false;
        }
        auto time = _impl->now();
        std::string line = Json{{"seq", sequence}, {"mono_ms", time}, {"kind", kind}, {"data", payload}}.dump(-1, ' ', false, Json::error_handler_t::replace) + '\n';
        if (line.size() > _impl->options.maximumRecordBytes || line.size() > _impl->options.maximumQueuedBytes - _impl->queuedBytes) {
            _impl->failLocked("Recording record/queue byte limit reached;no silent gaps", sequence);
            return false;
        }
        _impl->accepted = sequence;
        _impl->queuedBytes += line.size();
        _impl->queue.push_back({time, sequence, std::string(kind), std::move(line)});
        _impl->wake.notify_one();
        return true;
    } catch (const std::exception &error) {
        markIncomplete(error.what());
    } catch (...) {
        markIncomplete("Unexpected diagnostic serialization failure");
    }
    return false;
}
void RollingDiagnosticWriter::markIncomplete(std::string_view reason) noexcept {
    try {
        std::lock_guard guard(_impl->mutex);
        _impl->failLocked(reason, _impl->accepted + 1);
    } catch (...) {
        std::fputs("Enroth rolling diagnostics error reporting failed\n", stderr);
    }
}
bool RollingDiagnosticWriter::healthy() const noexcept {
    try {
        std::lock_guard guard(_impl->mutex);
        return _impl->failure.empty();
    } catch (...) {
        return false;
    }
}
std::string RollingDiagnosticWriter::error() const {
    std::lock_guard guard(_impl->mutex);
    return _impl->failure;
}
void RollingDiagnosticWriter::flush() {
    std::unique_lock guard(_impl->mutex);
    _impl->wake.notify_all();
    _impl->drained.wait(guard, [this] { return _impl->queue.empty() && !_impl->busy; });
}
void RollingDiagnosticWriter::finish() noexcept {
    _impl->finish();
}
void setRuntimeDiagnosticWriter(RollingDiagnosticWriter *writer) noexcept {
    runtimeWriter.store(writer);
}
void recordDiagnosticGuiMessage(std::string_view operation, int type, int param, int param2) noexcept {
    if (auto *writer = runtimeWriter.load()) {
        try {
            writer->append("gui_message", {{"operation", operation}, {"type", type}, {"param", param}, {"param2", param2}});
        } catch (...) {
            writer->markIncomplete("GUI message diagnostic serialization failed");
        }
    }
}
