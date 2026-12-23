#include <cassert>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <thread>

#ifndef _WINDOWS
#   include <fcntl.h> // NOLINT: not a C++ system header.
#   include <unistd.h> // NOLINT: not a C++ system header.
#endif

#include "Testing/Unit/UnitTest.h"
#include "Library/StackTrace/BoundedCrashAction.h"
#include "Library/StackTrace/StackTraceOnCrash.h"

#ifndef __ANDROID__
namespace {
void recordCrashAction() {
    std::fputs("bounded-action-ran\n", stderr);
    std::fflush(stderr);
}

void recursiveCrashAction() {
    BoundedCrashAction::invokeCurrent();
    recordCrashAction();
}

void stallCrashAction() {
    for (;;)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
}

static auto killedByAbort() {
#ifdef _WINDOWS
    return [](int code) { return code != 0; };
#else
    return testing::KilledBySignal(SIGABRT);
#endif
}
} // namespace

UNIT_TEST(BoundedCrashAction, AbortRunsTheActionBeforeTracing) {
    // An abort reached trace symbolization before the crash save could start.
    EXPECT_EXIT({
        StackTraceOnCrash handler(nullptr, STACK_TRACE_LOAD_SYMBOLS_ON_CRASH);
        BoundedCrashAction action(recordCrashAction, std::chrono::seconds(5));
        std::abort();
    }, killedByAbort(), "bounded-action-ran");
}

UNIT_TEST(BoundedCrashAction, TerminateRunsTheAction) {
    // An exception crossing noexcept terminated without attempting the crash save.
    EXPECT_EXIT({
        StackTraceOnCrash handler(nullptr, STACK_TRACE_LOAD_SYMBOLS_ON_CRASH);
        BoundedCrashAction action(recordCrashAction, std::chrono::seconds(5));
        std::terminate();
    }, killedByAbort(), "bounded-action-ran");
}

#ifndef _WINDOWS
UNIT_TEST(BoundedCrashAction, FatalSignalRunsTheAction) {
    // A fatal signal previously reached only the stack-trace path.
    EXPECT_EXIT({
        StackTraceOnCrash handler(nullptr, STACK_TRACE_LOAD_SYMBOLS_ON_CRASH);
        BoundedCrashAction action(recordCrashAction, std::chrono::seconds(5));
        std::raise(SIGSEGV);
    }, testing::KilledBySignal(SIGSEGV), "bounded-action-ran");
}
#endif

#if !defined(NDEBUG) && !defined(_WINDOWS)
UNIT_TEST(BoundedCrashAction, FailedAssertRunsTheAction) {
    // Failed assertions terminate through the native abort path.
    EXPECT_EXIT({
        StackTraceOnCrash handler(nullptr, STACK_TRACE_LOAD_SYMBOLS_ON_CRASH);
        BoundedCrashAction action(recordCrashAction, std::chrono::seconds(5));
        assert(false);
    }, testing::KilledBySignal(SIGABRT), "bounded-action-ran");
}
#endif

UNIT_TEST(BoundedCrashAction, ReentrantEntryDoesNotRunTheActionAgain) {
    // A second fatal entry must not recursively enter the crash-save attempt.
    EXPECT_EXIT({
        StackTraceOnCrash handler(nullptr, STACK_TRACE_LOAD_SYMBOLS_ON_CRASH);
        BoundedCrashAction action(recursiveCrashAction, std::chrono::seconds(5));
        std::abort();
    }, killedByAbort(), "bounded-action-ran");
}

UNIT_TEST(BoundedCrashAction, AStalledActionCannotHangTheProcess) {
    // A save blocked behind a lock held by the crashing thread must end at the deadline.
    EXPECT_EXIT({
        StackTraceOnCrash handler(nullptr, STACK_TRACE_LOAD_SYMBOLS_ON_CRASH);
        BoundedCrashAction action(stallCrashAction, std::chrono::milliseconds(100));
        std::abort();
    }, testing::ExitedWithCode(EXIT_FAILURE), "");
}

UNIT_TEST(BoundedCrashAction, AFinishedActionLeavesTheProcessToTheCrashHandler) {
    // The watchdog ended the process at its deadline after the action had returned, cutting off the trace.
    EXPECT_EXIT({
        BoundedCrashAction action(recordCrashAction, std::chrono::milliseconds(50));
        BoundedCrashAction::invokeCurrent();
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        std::fputs("handler-continued\n", stderr);
        std::fflush(stderr);
        std::_Exit(0);
    }, testing::ExitedWithCode(0), "bounded-action-ran\nhandler-continued");
}

#ifndef _WINDOWS
UNIT_TEST(BoundedCrashAction, TheCrashReasonIsPrintedBeforeTheAction) {
    // A crash inside the crash save ended the process before anything was printed.
    EXPECT_EXIT({
        StackTraceOnCrash handler(nullptr, STACK_TRACE_LOAD_SYMBOLS_ON_CRASH);
        BoundedCrashAction action(recordCrashAction, std::chrono::seconds(5));
        std::raise(SIGSEGV);
    }, testing::KilledBySignal(SIGSEGV), "Crashed because of .*\nbounded-action-ran");
}
#endif

#ifndef _WINDOWS
UNIT_TEST(BoundedCrashAction, ABlockedCrashReasonCannotHangTheProcess) {
    // A crash with stderr going to a full pipe hung on the crash reason, before the crash save's deadline started.
    EXPECT_EXIT({
        StackTraceOnCrash handler(nullptr, STACK_TRACE_LOAD_SYMBOLS_ON_CRASH);
        BoundedCrashAction action(recordCrashAction, std::chrono::milliseconds(100));
        int full[2];
        if (::pipe(full) != 0 || ::fcntl(full[1], F_SETFL, O_NONBLOCK) != 0)
            std::_Exit(2);
        const char chunk[4096] = {};
        while (::write(full[1], chunk, sizeof(chunk)) > 0) {}
        if (::fcntl(full[1], F_SETFL, 0) != 0 || ::dup2(full[1], STDERR_FILENO) < 0)
            std::_Exit(2);
        std::raise(SIGSEGV);
    }, testing::ExitedWithCode(EXIT_FAILURE), "");
}
#endif

UNIT_TEST(BoundedCrashAction, NormalDestructionDisarmsAndJoinsTheWatchdog) {
    // A watchdog must not kill a healthy process after the game has returned normally.
    EXPECT_EXIT({
        {
            BoundedCrashAction action(recordCrashAction, std::chrono::milliseconds(10));
        }
        BoundedCrashAction::invokeCurrent();
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        std::_Exit(0);
    }, testing::ExitedWithCode(0), "");
}
#endif
