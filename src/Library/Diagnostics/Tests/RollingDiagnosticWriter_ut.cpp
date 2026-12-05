#ifndef _WIN32
#include <sys/stat.h>
#endif

#include <atomic>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "Testing/Unit/UnitTest.h"
#include "Library/Diagnostics/RollingDiagnosticWriter.h"

#ifndef _WIN32
namespace {
struct DiagnosticSession {
    DiagnosticSession() {
        std::string name = (std::filesystem::canonical(std::filesystem::temp_directory_path()) / "enroth-diagnostics-test-XXXXXX").string();
        char *path = ::mkdtemp(name.data());
        if (!path)
            throw std::runtime_error("Cannot create exclusive diagnostics unit-test directory");
        root = path;
        session = root / "session";
        std::filesystem::create_directory(session);
        ::chmod(session.c_str(), 0700);
        marker();
    }
    ~DiagnosticSession() {
        std::error_code ignored;
        std::filesystem::remove_all(root, ignored);
    }
    void marker(std::string_view text = RollingDiagnosticWriter::markerText) {
        std::ofstream output(session / std::string(RollingDiagnosticWriter::markerName), std::ios::binary);
        output << text;
        output.close();
        ::chmod((session / std::string(RollingDiagnosticWriter::markerName)).c_str(), 0600);
    }
    std::filesystem::path root, session;
};
Json readRecordingStatus(const std::filesystem::path &session) {
    std::ifstream input(session / "engine-diagnostics/status.json");
    return Json::parse(input);
}
std::vector<Json> lines(const std::filesystem::path &path) {
    std::ifstream input(path);
    std::string line;
    std::vector<Json> result;
    while (std::getline(input, line)) result.push_back(Json::parse(line));
    return result;
}
std::string bytes(const std::filesystem::path &path) {
    std::ifstream input(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
}
}  // namespace

UNIT_TEST(RollingDiagnostics, RequiresExactOptInAndExclusiveDirectory) {
    DiagnosticSession paths;
    std::filesystem::remove(paths.session / std::string(RollingDiagnosticWriter::markerName));
    EXPECT_THROW(RollingDiagnosticWriter{paths.session}, std::runtime_error);
    EXPECT_FALSE(std::filesystem::exists(paths.session / "engine-diagnostics"));
    paths.marker("wrong title or version\n");
    EXPECT_THROW(RollingDiagnosticWriter{paths.session}, std::runtime_error);
    paths.marker();
    std::filesystem::create_directory(paths.session / "engine-diagnostics");
    const auto canary = paths.session / "engine-diagnostics/canary";
    {
        std::ofstream output(canary);
        output << "preexisting bytes";
    }
    EXPECT_THROW(RollingDiagnosticWriter{paths.session}, std::runtime_error);
    EXPECT_EQ(bytes(canary), "preexisting bytes");
}

UNIT_TEST(RollingDiagnostics, RejectsLinksAndBroadPermissionsWithoutWriting) {
    DiagnosticSession paths;
    const auto alias = paths.root / "alias";
    std::filesystem::create_directory_symlink(paths.session, alias);
    EXPECT_THROW(RollingDiagnosticWriter{alias}, std::runtime_error);
    EXPECT_FALSE(std::filesystem::exists(paths.session / "engine-diagnostics"));
    auto marker = paths.session / std::string(RollingDiagnosticWriter::markerName);
    std::filesystem::rename(marker, paths.root / "real-marker");
    std::filesystem::create_symlink(paths.root / "real-marker", marker);
    EXPECT_THROW(RollingDiagnosticWriter{paths.session}, std::runtime_error);
    std::filesystem::remove(marker);
    paths.marker();
    ::chmod(paths.session.c_str(), 0755);
    EXPECT_THROW(RollingDiagnosticWriter{paths.session}, std::runtime_error);
    EXPECT_FALSE(std::filesystem::exists(paths.session / "engine-diagnostics"));
}

UNIT_TEST(RollingDiagnostics, RetainsTwoCompletedMinutesAndActiveWithIndependentBaselines) {
    DiagnosticSession paths;
    std::atomic<std::uint64_t> clock = 0;
    RollingDiagnosticWriter::Options limits;
    limits.clock = [&clock] { return clock.load(); };
    RollingDiagnosticWriter writer(paths.session, limits);
    ASSERT_TRUE(writer.append("input", {{"text", "quoted\" and\nnewline"}}));
    ASSERT_TRUE(writer.append("gui_texts", {{"texts", {"unchanged visible text"}}}));
    ASSERT_TRUE(writer.append("state", {{"hp", 20}}));
    writer.flush();
    for (std::uint64_t minute = 1; minute <= 3; ++minute) {
        clock = minute * 60000;
        ASSERT_TRUE(writer.append("input", {{"minute", minute}}));
        writer.flush();
    }
    writer.finish();
    auto directory = paths.session / "engine-diagnostics";
    EXPECT_FALSE(std::filesystem::exists(directory / "chunk-0.jsonl"));
    for (int minute = 1; minute <= 3; ++minute) {
        auto records = lines(directory / ("chunk-" + std::to_string(minute) + ".jsonl"));
        ASSERT_GE(records.size(), 4u);
        EXPECT_EQ(records[0]["bucket"], minute);
        bool textBaseline = false, stateBaseline = false;
        for (const Json &record : records) {
            if (record.value("kind", "") != "baseline")
                continue;
            textBaseline |= record["source"]["kind"] == "gui_texts";
            stateBaseline |= record["source"]["kind"] == "state";
        }
        EXPECT_TRUE(textBaseline);
        EXPECT_TRUE(stateBaseline);
    }
    const Json final = readRecordingStatus(paths.session);
    EXPECT_EQ(final["state"], "stopped");
    EXPECT_EQ(final["complete"], true);
    EXPECT_EQ(final["first_gap_sequence"], 0);
    EXPECT_EQ(final["accepted_sequence"], 6);
    EXPECT_EQ(final["written_sequence"], 6);
    EXPECT_EQ(final["queued_bytes"], 0);
    EXPECT_EQ(final["retained_chunks"], 3);
    EXPECT_GT(final["origin_system_ns"].get<std::int64_t>(), 0);
    EXPECT_GT(final["origin_monotonic_ns"].get<std::int64_t>(), 0);
}

UNIT_TEST(RollingDiagnostics, ChunkLimitIsIncompleteAndNeverOverwritesValidPrefix) {
    DiagnosticSession paths;
    RollingDiagnosticWriter::Options limits;
    limits.maximumChunkBytes = 2048;
    RollingDiagnosticWriter writer(paths.session, limits);
    ASSERT_TRUE(writer.append("first", {{"text", std::string(700, 'a')}}));
    writer.flush();
    ASSERT_TRUE(writer.append("second", {{"text", std::string(1100, 'b')}}));
    writer.flush();
    writer.finish();
    EXPECT_FALSE(writer.healthy());
    EXPECT_FALSE(writer.append("after_failure", {{"ignored", true}}));
    EXPECT_LE(std::filesystem::file_size(paths.session / "engine-diagnostics/chunk-0.jsonl"), 2048u);
    const auto records = lines(paths.session / "engine-diagnostics/chunk-0.jsonl");
    EXPECT_EQ(records[1]["kind"], "first");
    EXPECT_EQ(readRecordingStatus(paths.session)["state"], "incomplete");
    EXPECT_EQ(readRecordingStatus(paths.session)["complete"], false);
    EXPECT_GT(readRecordingStatus(paths.session)["first_gap_sequence"].get<std::uint64_t>(), 0u);
}

UNIT_TEST(RollingDiagnostics, QueueAndIndividualRecordLimitsFailExplicitly) {
    for (bool queueLimit : {false, true}) {
        SCOPED_TRACE(queueLimit);
        DiagnosticSession paths;
        RollingDiagnosticWriter::Options limits;
        limits.maximumRecordBytes = queueLimit ? 4096 : 128;
        limits.maximumQueuedBytes = queueLimit ? 128 : 4096;
        RollingDiagnosticWriter writer(paths.session, limits);
        EXPECT_FALSE(writer.append("too_large", {{"text", std::string(512, 'x')}}));
        writer.finish();
        const Json final = readRecordingStatus(paths.session);
        EXPECT_EQ(final["state"], "incomplete");
        EXPECT_EQ(final["accepted_sequence"], 0);
        EXPECT_EQ(final["written_sequence"], 0);
        EXPECT_EQ(final["first_gap_sequence"], 1);
    }
}

UNIT_TEST(RollingDiagnostics, DestinationDisconnectionDoesNotCreateAFallback) {
    DiagnosticSession paths;
    RollingDiagnosticWriter writer(paths.session);
    ASSERT_TRUE(writer.append("before", {{"ok", true}}));
    writer.flush();
    auto beforeChunk = bytes(paths.session / "engine-diagnostics/chunk-0.jsonl");
    auto beforeStatus = bytes(paths.session / "engine-diagnostics/status.json");
    auto moved = paths.root / "disconnected";
    std::filesystem::rename(paths.session, moved);
    ASSERT_TRUE(writer.append("after", {{"ok", false}}));
    writer.flush();
    writer.finish();
    EXPECT_FALSE(writer.healthy());
    EXPECT_FALSE(std::filesystem::exists(paths.session));
    EXPECT_EQ(bytes(moved / "engine-diagnostics/chunk-0.jsonl"), beforeChunk);
    EXPECT_EQ(bytes(moved / "engine-diagnostics/status.json"), beforeStatus);
    EXPECT_EQ(readRecordingStatus(moved)["state"], "active");  // Stale active status is never successful finalization.
    EXPECT_EQ(lines(moved / "engine-diagnostics/chunk-0.jsonl").size(), 2u);
}

UNIT_TEST(RollingDiagnostics, FreeSpaceFloorRefusesStartupAndStopsWritesWithoutAllocatingDisk) {
    DiagnosticSession paths;
    std::atomic<std::uint64_t> available = 0;
    RollingDiagnosticWriter::Options limits;
    limits.minimumFreeBytes = 512;
    limits.availableBytes = [&available] { return available.load(); };
    EXPECT_THROW((RollingDiagnosticWriter{paths.session, limits}), std::runtime_error);
    EXPECT_FALSE(std::filesystem::exists(paths.session / "engine-diagnostics"));
    available = 2 * 1024 * 1024;
    RollingDiagnosticWriter writer(paths.session, limits);
    ASSERT_TRUE(writer.append("before", {{"ok", true}}));
    writer.flush();
    auto beforeChunk = bytes(paths.session / "engine-diagnostics/chunk-0.jsonl");
    auto beforeStatus = bytes(paths.session / "engine-diagnostics/status.json");
    available = 511;
    ASSERT_TRUE(writer.append("after", {{"ok", false}}));
    writer.flush();
    writer.finish();
    EXPECT_FALSE(writer.healthy());
    EXPECT_EQ(bytes(paths.session / "engine-diagnostics/chunk-0.jsonl"), beforeChunk);
    EXPECT_EQ(bytes(paths.session / "engine-diagnostics/status.json"), beforeStatus);
    EXPECT_EQ(readRecordingStatus(paths.session)["state"], "active");
}

UNIT_TEST(RollingDiagnostics, GuiPayloadsAndLogsAreEscapedWhileSiblingProfileStaysExact) {
    DiagnosticSession paths;
    auto profile = paths.root / "unrelated-profile";
    std::filesystem::create_directory(profile);
    auto saved = profile / "save000.mm7";
    {
        std::ofstream output(saved, std::ios::binary);
        constexpr char owner[] = "owner save bytes\0retained";
        output.write(owner, sizeof(owner) - 1);
    }
    auto before = bytes(saved);
    auto markerBefore = bytes(paths.session / std::string(RollingDiagnosticWriter::markerName));
    RollingDiagnosticWriter writer(paths.session);
    setRuntimeDiagnosticWriter(&writer);
    recordDiagnosticGuiMessage("enqueue", 123, -17, 42);
    recordDiagnosticGuiMessage("pop", 123, -17, 42);
    setRuntimeDiagnosticWriter(nullptr);
    ASSERT_TRUE(writer.append("log", {{"message", "line1\nline2\"quoted\""}}));
    writer.finish();
    auto records = lines(paths.session / "engine-diagnostics/chunk-0.jsonl");
    ASSERT_EQ(records.size(), 4u);
    EXPECT_EQ(records[1]["data"]["param"], -17);
    EXPECT_EQ(records[2]["data"]["operation"], "pop");
    EXPECT_EQ(records[3]["data"]["message"], "line1\nline2\"quoted\"");
    EXPECT_EQ(bytes(saved), before);
    EXPECT_EQ(bytes(paths.session / std::string(RollingDiagnosticWriter::markerName)), markerBefore);
}
#else
UNIT_TEST(RollingDiagnostics, UnsupportedSecureFilesystemIsExplicit) {
    EXPECT_THROW(RollingDiagnosticWriter{std::filesystem::path("C:/unused")}, std::runtime_error);
}
#endif
