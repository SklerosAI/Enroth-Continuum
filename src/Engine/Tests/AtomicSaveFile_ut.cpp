#include <array>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <future>
#include <iterator>
#include <limits>
#include <new>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/AtomicSaveFile.h"
#include "Engine/MM7/MM7AtomicSaveFile.h"

#include "Utility/ScopeGuard.h"

#ifndef _WIN32
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

class AtomicTestProfile {
 public:
    AtomicTestProfile() {
        std::string pattern = (std::filesystem::temp_directory_path() / "atomic-save-XXXXXX").string();
        if (!::mkdtemp(pattern.data()))
            throw std::runtime_error("cannot create atomic save test directory");
        _root = pattern;
    }
    ~AtomicTestProfile() {
        std::error_code error;
        std::filesystem::remove_all(_root, error);
    }
    const std::filesystem::path &root() const { return _root; }

 private:
    std::filesystem::path _root;
};

static bool validAtomicBytes(std::span<const uint8_t> bytes) {
    return bytes.size() == 3 && bytes[0] == 'S' && bytes[2] == static_cast<uint8_t>('S' ^ bytes[1]);
}

static std::vector<uint8_t> atomicBytes(uint8_t marker) {
    return {'S', marker, static_cast<uint8_t>('S' ^ marker)};
}

static std::vector<uint8_t> readAtomicBytes(const std::filesystem::path &path) {
    std::ifstream input(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

static std::string readAtomicText(const std::filesystem::path &path) {
    std::ifstream input(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

template<class T>
static void waitForWorkerStep(const std::future<void> &step, std::future<T> &worker) {
    // Rethrows the worker's failure when it stops before the step, so a broken writer can't leave the test waiting.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::minutes(1);
    while (step.wait_for(std::chrono::milliseconds(10)) != std::future_status::ready) {
        if (worker.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            (void) worker.get();
            throw std::runtime_error("the worker finished before it reached the step");
        }
        if (std::chrono::steady_clock::now() >= deadline)
            throw std::runtime_error("the worker didn't reach the step within a minute");
    }
}

static bool saveLockIsHeld(const std::filesystem::path &saves) {
    // Probes the profile's save lock through a descriptor of its own, the way another game process would.
    const int fd = ::open(saves.c_str(), O_RDONLY | O_DIRECTORY);
    if (fd < 0)
        throw std::system_error(errno, std::generic_category(), "open save directory");
    const bool held = ::flock(fd, LOCK_EX | LOCK_NB) != 0 && errno == EWOULDBLOCK;
    ::close(fd);
    return held;
}

UNIT_TEST(AtomicSaveFile, FixedSlotRetainsUnreadablePrimaryOnlyOnceTheNewSaveIsDurable) {
    // A failed temporary write could leave a fixed slot empty.
    AtomicTestProfile profile;
    const atomic_save::SlotPolicy policy = {".mm8", 64 * 1024 * 1024, "mm8"};
    const auto primary = profile.root() / "saves/autosave.mm8";
    const std::vector<uint8_t> corrupt = {'S', 1, 0};
    std::filesystem::create_directory(profile.root() / "saves");
    {
        std::ofstream output(primary, std::ios::binary);
        output.write(reinterpret_cast<const char *>(corrupt.data()), corrupt.size());
    }
    for (auto phase : {atomic_save::AtomicSaveStep::BeforeTempWrite, atomic_save::AtomicSaveStep::AfterPartialTempWrite}) {
        EXPECT_THROW(atomic_save::writeAtomicSaveSlot(profile.root(), "autosave.mm8", atomicBytes(2), policy, validAtomicBytes,
            [phase](auto step) {
                if (step == phase)
                    throw std::runtime_error("injected temp failure");
            }), std::runtime_error);
        EXPECT_EQ(readAtomicBytes(primary), corrupt);
        EXPECT_FALSE(std::filesystem::exists(profile.root() / "quarantined-saves"));
    }
    atomic_save::writeAtomicSaveSlot(profile.root(), "autosave.mm8", atomicBytes(2), policy, validAtomicBytes);
    EXPECT_EQ(readAtomicBytes(primary), atomicBytes(2));
    EXPECT_FALSE(std::filesystem::exists(profile.root() / "saves/autosave.mm8.bak"));
    const auto transaction = profile.root() / "quarantined-saves/save-0000";
    EXPECT_EQ(readAtomicBytes(transaction / "autosave.mm8"), corrupt);
    const std::string notice = readAtomicText(transaction / "notice.json");
    EXPECT_TRUE(notice.contains("\"game\": \"mm8\""));
    EXPECT_TRUE(notice.contains("\"file\": \"autosave.mm8\""));
    EXPECT_TRUE(notice.contains("\"byteCount\": 3"));
    EXPECT_EQ(std::filesystem::status(transaction).permissions() & std::filesystem::perms::all, std::filesystem::perms::owner_all);
    EXPECT_EQ(std::filesystem::status(transaction / "autosave.mm8").permissions() & std::filesystem::perms::all,
              std::filesystem::perms::owner_read | std::filesystem::perms::owner_write);
}

UNIT_TEST(AtomicSaveFile, RefusedRetentionLeavesNoTransactionFolder) {
    // Refusing to retain a file could leave an empty transaction folder.
    AtomicTestProfile profile;
    const atomic_save::SlotPolicy policy = {".mm8", 64 * 1024 * 1024, "mm8"};
    atomic_save::writeAtomicSaveSlot(profile.root(), "save001.mm8", atomicBytes(3), policy, validAtomicBytes);
    for (int attempt = 0; attempt < 3; attempt++)
        EXPECT_FALSE(atomic_save::retainSaveFile(profile.root(), "save001.mm8", policy, "test", [](auto) { return false; }));
    EXPECT_FALSE(atomic_save::retainSaveFile(profile.root(), "save002.mm8", policy, "test", [](auto) { return true; }));
    EXPECT_EQ(readAtomicBytes(profile.root() / "saves/save001.mm8"), atomicBytes(3));
    const auto root = profile.root() / "quarantined-saves";
    EXPECT_TRUE(!std::filesystem::exists(root) || std::filesystem::is_empty(root));
    EXPECT_THROW((void) atomic_save::retainSaveFile(profile.root(), "save001.mm8", {".mm8"}, "test", [](auto) { return true; }),
                 std::invalid_argument);
}

UNIT_TEST(AtomicSaveFile, FailedRetentionLeavesTheSaveAsItWas) {
    // A retention that failed after creating its transaction folder left the save owner-only, or left an orphan notice.
    AtomicTestProfile profile;
    const atomic_save::SlotPolicy policy = {".mm8", 64 * 1024 * 1024, "mm8"};
    const auto primary = profile.root() / "saves/autosave.mm8";
    const auto readable = std::filesystem::perms::owner_read | std::filesystem::perms::owner_write |
                          std::filesystem::perms::group_read | std::filesystem::perms::others_read;
    std::filesystem::create_directory(profile.root() / "saves");
    {
        std::ofstream output(primary, std::ios::binary);
        output << "bad";
    }
    std::filesystem::permissions(primary, readable);
    const auto transactions = [&] {
        const auto root = profile.root() / "quarantined-saves";
        return std::filesystem::exists(root) ? std::distance(std::filesystem::directory_iterator(root), {}) : 0;
    };
    for (auto phase : {atomic_save::RetentionStep::AfterMadePrivate, atomic_save::RetentionStep::AfterTransactionCreated,
                       atomic_save::RetentionStep::AfterNoticeWritten}) {
        EXPECT_THROW((void) atomic_save::retainSaveFile(profile.root(), "autosave.mm8", policy, "test", [](auto) { return true; },
            [phase](auto step) {
                if (step == phase)
                    throw std::runtime_error("injected retention failure");
            }), std::runtime_error);
        EXPECT_EQ(readAtomicText(primary), "bad");
        EXPECT_EQ(std::filesystem::status(primary).permissions() & std::filesystem::perms::all, readable);
        EXPECT_EQ(transactions(), 0);
    }
    const auto changeAfterPinning = [&](auto) {
        std::ofstream(primary, std::ios::binary | std::ios::app) << "!";
        return true;
    };
    EXPECT_THROW((void) atomic_save::retainSaveFile(profile.root(), "autosave.mm8", policy, "test", changeAfterPinning),
                 std::runtime_error);
    EXPECT_EQ(readAtomicText(primary), "bad!");
    EXPECT_EQ(std::filesystem::status(primary).permissions() & std::filesystem::perms::all, readable);
    EXPECT_EQ(transactions(), 0);
}

UNIT_TEST(AtomicSaveFile, SaveMovedAsideKeepsItsNoticeWhenRetentionFailsLater) {
    // A failure after a save was moved aside removed its notice, so Atlas could no longer find the moved save.
    AtomicTestProfile profile;
    const atomic_save::SlotPolicy policy = {".mm8", 64 * 1024 * 1024, "mm8"};
    const auto primary = profile.root() / "saves/autosave.mm8";
    const auto transaction = profile.root() / "quarantined-saves/save-0000";
    std::filesystem::create_directory(profile.root() / "saves");
    {
        std::ofstream output(primary, std::ios::binary);
        output << "bad";
    }
    std::filesystem::permissions(primary, std::filesystem::perms::owner_read | std::filesystem::perms::owner_write |
                                          std::filesystem::perms::group_read | std::filesystem::perms::others_read);
    EXPECT_THROW((void) atomic_save::retainSaveFile(profile.root(), "autosave.mm8", policy, "test", [](auto) { return true; },
        [](auto step) {
            if (step == atomic_save::RetentionStep::AfterMove)
                throw std::bad_alloc();
        }), std::bad_alloc);
    EXPECT_FALSE(std::filesystem::exists(primary));
    EXPECT_EQ(readAtomicText(transaction / "autosave.mm8"), "bad");
    EXPECT_TRUE(readAtomicText(transaction / "notice.json").contains("\"file\": \"autosave.mm8\""));
    EXPECT_EQ(std::filesystem::status(transaction / "autosave.mm8").permissions() & std::filesystem::perms::all,
              std::filesystem::perms::owner_read | std::filesystem::perms::owner_write);
}

UNIT_TEST(AtomicSaveFile, PlayerSlotRefusesUnreadablePrimaryAndKeepsAValidLoneBackup) {
    // A numbered slot with only its valid backup left refused every save into it.
    AtomicTestProfile profile;
    const atomic_save::SlotPolicy policy = {".mm8", 64 * 1024 * 1024, "mm8"};
    const auto primary = profile.root() / "saves/save001.mm8";
    const auto backup = profile.root() / "saves/save001.mm8.bak";
    atomic_save::writeAtomicSaveSlot(profile.root(), "save001.mm8", atomicBytes(4), policy, validAtomicBytes);
    atomic_save::writeAtomicSaveSlot(profile.root(), "save001.mm8", atomicBytes(5), policy, validAtomicBytes);
    std::filesystem::remove(primary);
    atomic_save::writeAtomicSaveSlot(profile.root(), "save001.mm8", atomicBytes(6), policy, validAtomicBytes);
    EXPECT_EQ(readAtomicBytes(primary), atomicBytes(6));
    EXPECT_EQ(readAtomicBytes(backup), atomicBytes(4));
    {
        std::ofstream output(primary, std::ios::binary);
        output << "bad";
    }
    EXPECT_THROW(atomic_save::writeAtomicSaveSlot(profile.root(), "save001.mm8", atomicBytes(7), policy, validAtomicBytes), std::runtime_error);
    EXPECT_EQ(readAtomicText(primary), "bad");
    EXPECT_EQ(readAtomicBytes(backup), atomicBytes(4));
    EXPECT_FALSE(std::filesystem::exists(profile.root() / "quarantined-saves"));
}

UNIT_TEST(AtomicSaveFile, WriterWaitsForAnotherGameWritingTheProfile) {
    // Two games writing one slot at once could each keep the old save as the backup and lose the other's new save.
    AtomicTestProfile profile;
    const atomic_save::SlotPolicy policy = {".mm8", 64 * 1024 * 1024, "mm8"};
    const auto primary = profile.root() / "saves/save001.mm8";
    const auto backup = profile.root() / "saves/save001.mm8.bak";
    atomic_save::writeAtomicSaveSlot(profile.root(), "save001.mm8", atomicBytes(10), policy, validAtomicBytes);
    const int other = ::open((profile.root() / "saves").c_str(), O_RDONLY | O_DIRECTORY);
    ASSERT_GE(other, 0);
    ASSERT_EQ(::flock(other, LOCK_EX), 0); // The other game is in the middle of its write.
    EXPECT_THROW(atomic_save::writeAtomicSaveSlot(profile.root(), "save001.mm8", atomicBytes(11), policy, validAtomicBytes),
                 std::runtime_error);
    EXPECT_THROW((void) atomic_save::retainSaveFile(profile.root(), "save001.mm8", policy, "test", [](auto) { return true; }),
                 std::runtime_error);
    EXPECT_EQ(readAtomicBytes(primary), atomicBytes(10));
    EXPECT_FALSE(std::filesystem::exists(backup));
    ::close(other);
    atomic_save::writeAtomicSaveSlot(profile.root(), "save001.mm8", atomicBytes(11), policy, validAtomicBytes);
    EXPECT_EQ(readAtomicBytes(primary), atomicBytes(11));
    EXPECT_EQ(readAtomicBytes(backup), atomicBytes(10));
}

UNIT_TEST(AtomicSaveFile, SecondWriterWaitsUntilTheFirstHasPublished) {
    // Two games saving into one slot at once could both keep the old save as the backup and lose one new save.
    AtomicTestProfile profile;
    const atomic_save::SlotPolicy policy = {".mm8", 64 * 1024 * 1024, "mm8"};
    atomic_save::writeAtomicSaveSlot(profile.root(), "save001.mm8", atomicBytes(10), policy, validAtomicBytes);
    std::promise<void> paused, resume, waiting;
    std::future<void> firstPaused = paused.get_future(), secondWaiting = waiting.get_future();
    std::shared_future<void> resumed = resume.get_future().share();
    std::vector<atomic_save::AtomicSaveStep> lockedSteps;
    std::future<void> first, second;
    MM_AT_SCOPE_EXIT(if (resumed.wait_for(std::chrono::seconds(0)) != std::future_status::ready) resume.set_value()); // Runs before the futures join.
    first = std::async(std::launch::async, [&] {
        atomic_save::writeAtomicSaveSlot(profile.root(), "save001.mm8", atomicBytes(11), policy, validAtomicBytes, [&](auto step) {
            if (step == atomic_save::AtomicSaveStep::BeforeTempWrite) {
                paused.set_value();
                resumed.wait();
            } else if (saveLockIsHeld(profile.root() / "saves")) {
                lockedSteps.push_back(step);
            }
        });
    });
    waitForWorkerStep(firstPaused, first); // The first game has inspected the slot and not published yet.
    second = std::async(std::launch::async, [&] {
        atomic_save::writeAtomicSaveSlot(profile.root(), "save001.mm8", atomicBytes(12), policy, validAtomicBytes, [&](auto step) {
            if (step == atomic_save::AtomicSaveStep::WaitingForLock)
                waiting.set_value();
        });
    });
    waitForWorkerStep(secondWaiting, second);
    resume.set_value();

    EXPECT_NO_THROW(first.get());
    EXPECT_NO_THROW(second.get());
    EXPECT_EQ(lockedSteps, std::vector({atomic_save::AtomicSaveStep::AfterPartialTempWrite, atomic_save::AtomicSaveStep::BeforeBackupReplace,
                                        atomic_save::AtomicSaveStep::BeforePrimaryReplace, atomic_save::AtomicSaveStep::AfterPrimaryReplaceBeforeDirectorySync}));
    EXPECT_EQ(readAtomicBytes(profile.root() / "saves/save001.mm8"), atomicBytes(12));
    EXPECT_EQ(readAtomicBytes(profile.root() / "saves/save001.mm8.bak"), atomicBytes(11));
}

UNIT_TEST(AtomicSaveFile, WriterKeepsASaveAnotherProgramPutIntoTheSlot) {
    // A save another program put into the slot during a write was replaced without becoming the backup.
    const atomic_save::SlotPolicy policy = {".mm8", 64 * 1024 * 1024, "mm8"};
    for (auto step : {atomic_save::AtomicSaveStep::BeforeBackupReplace, atomic_save::AtomicSaveStep::BeforePrimaryReplace}) {
        AtomicTestProfile profile;
        const auto primary = profile.root() / "saves/save001.mm8";
        if (step == atomic_save::AtomicSaveStep::BeforeBackupReplace)
            atomic_save::writeAtomicSaveSlot(profile.root(), "save001.mm8", atomicBytes(1), policy, validAtomicBytes);
        else
            std::filesystem::create_directory(profile.root() / "saves");
        const auto otherProgramSaves = [&](atomic_save::AtomicSaveStep current) {
            if (current != step)
                return;
            const auto staged = profile.root() / "other.tmp";
            {
                const auto bytes = atomicBytes(2);
                std::ofstream output(staged, std::ios::binary);
                output.write(reinterpret_cast<const char *>(bytes.data()), bytes.size());
            }
            std::filesystem::rename(staged, primary);
        };
        EXPECT_THROW(atomic_save::writeAtomicSaveSlot(profile.root(), "save001.mm8", atomicBytes(3), policy, validAtomicBytes,
                                                      otherProgramSaves), std::runtime_error);
        EXPECT_EQ(readAtomicBytes(primary), atomicBytes(2));
        EXPECT_FALSE(std::filesystem::exists(profile.root() / "saves/save001.mm8.bak"));
    }
}

UNIT_TEST(AtomicSaveFile, WriterKeepsThePreviousSaveWhenAnotherProgramChangesItsBackup) {
    // Another program removing or replacing the backup during a write lost the previous save, and the write reported it
    // as the backup.
    const atomic_save::SlotPolicy policy = {".mm8", 64 * 1024 * 1024, "mm8"};
    for (auto step : {atomic_save::AtomicSaveStep::BeforePrimaryReplace, atomic_save::AtomicSaveStep::AfterPrimaryReplaceBeforeDirectorySync}) {
        for (bool replace : {false, true}) {
            AtomicTestProfile profile;
            const auto saves = profile.root() / "saves";
            const auto primary = saves / "save001.mm8";
            const auto backup = saves / "save001.mm8.bak";
            atomic_save::writeAtomicSaveSlot(profile.root(), "save001.mm8", atomicBytes(1), policy, validAtomicBytes);
            const auto otherProgramChangesBackup = [&](atomic_save::AtomicSaveStep current) {
                if (current != step)
                    return;
                if (!replace) {
                    std::filesystem::remove(backup);
                    return;
                }
                const auto staged = profile.root() / "other.tmp";
                {
                    const auto bytes = atomicBytes(2);
                    std::ofstream output(staged, std::ios::binary);
                    output.write(reinterpret_cast<const char *>(bytes.data()), bytes.size());
                }
                std::filesystem::rename(staged, backup);
            };
            bool uncertain = false;
            EXPECT_THROW({
                try {
                    atomic_save::writeAtomicSaveSlot(profile.root(), "save001.mm8", atomicBytes(3), policy, validAtomicBytes,
                                                     otherProgramChangesBackup);
                } catch (const atomic_save::CommitUncertain &) {
                    uncertain = true;
                    throw;
                }
            }, std::runtime_error);
            const bool published = step == atomic_save::AtomicSaveStep::AfterPrimaryReplaceBeforeDirectorySync;
            EXPECT_EQ(uncertain, published);
            EXPECT_EQ(readAtomicBytes(primary), atomicBytes(published ? 3 : 1));
            if (replace)
                EXPECT_EQ(readAtomicBytes(backup), atomicBytes(2));
            else
                EXPECT_FALSE(std::filesystem::exists(backup));
            EXPECT_EQ(std::distance(std::filesystem::directory_iterator(saves), {}), replace ? 2 : 1);
            const auto transaction = profile.root() / "quarantined-saves/save-0000";
            EXPECT_EQ(std::filesystem::exists(transaction), published);
            if (published) {
                EXPECT_EQ(readAtomicBytes(transaction / "save001.mm8.bak"), atomicBytes(1));
                EXPECT_TRUE(readAtomicText(transaction / "notice.json").contains("\"file\": \"save001.mm8.bak\""));
            }
        }
    }
}

UNIT_TEST(AtomicSaveFile, NewSavesFromTwoGamesGetTheirOwnSlots) {
    // Two games saving a new save at once picked the same numbered slot, and one new save became the other's backup.
    AtomicTestProfile profile;
    const atomic_save::SlotPolicy policy = {".mm8", 64 * 1024 * 1024, "mm8"};
    std::promise<void> paused, resume, waiting;
    std::future<void> firstPaused = paused.get_future(), secondWaiting = waiting.get_future();
    std::shared_future<void> resumed = resume.get_future().share();
    std::vector<atomic_save::AtomicSaveStep> lockedSteps;
    std::future<std::string> first, second;
    MM_AT_SCOPE_EXIT(if (resumed.wait_for(std::chrono::seconds(0)) != std::future_status::ready) resume.set_value()); // Runs before the futures join.
    first = std::async(std::launch::async, [&] {
        return atomic_save::writeNewAtomicSaveSlot(profile.root(), atomicBytes(1), policy, validAtomicBytes, [&](auto step) {
            if (step == atomic_save::AtomicSaveStep::BeforeTempWrite) {
                paused.set_value();
                resumed.wait();
            } else if (saveLockIsHeld(profile.root() / "saves")) {
                lockedSteps.push_back(step);
            }
        }).slotName;
    });
    waitForWorkerStep(firstPaused, first); // The first game has picked its slot and not written it yet.
    second = std::async(std::launch::async, [&] {
        return atomic_save::writeNewAtomicSaveSlot(profile.root(), atomicBytes(2), policy, validAtomicBytes, [&](auto step) {
            if (step == atomic_save::AtomicSaveStep::WaitingForLock)
                waiting.set_value();
        }).slotName;
    });
    waitForWorkerStep(secondWaiting, second);
    resume.set_value();

    EXPECT_EQ(first.get(), "save000.mm8");
    EXPECT_EQ(second.get(), "save001.mm8");
    EXPECT_EQ(lockedSteps, std::vector({atomic_save::AtomicSaveStep::AfterPartialTempWrite, atomic_save::AtomicSaveStep::BeforePrimaryReplace,
                                        atomic_save::AtomicSaveStep::AfterPrimaryReplaceBeforeDirectorySync}));
    EXPECT_EQ(readAtomicBytes(profile.root() / "saves/save000.mm8"), atomicBytes(1));
    EXPECT_EQ(readAtomicBytes(profile.root() / "saves/save001.mm8"), atomicBytes(2));
    EXPECT_FALSE(std::filesystem::exists(profile.root() / "saves/save000.mm8.bak"));
    EXPECT_FALSE(std::filesystem::exists(profile.root() / "saves/save001.mm8.bak"));
}

UNIT_TEST(AtomicSaveFile, FixedSlotNamesAreTheSameInEveryTitle) {
    // Automatic saves use fixed slot names in all three titles.
    for (std::string_view name : {"autosave.mm7", "autosave.ec6", "AUTOSAVE.mm8", "quicksave0.mm7", "quicksave4.ec6",
                                  "quicksave2.mm8", "crashsave.mm7", "crashsave.ec6", "crashsave.mm8"})
        EXPECT_TRUE(atomic_save::isFixedSaveSlot(name)) << name;
    for (std::string_view name : {"save000.mm7", "save001.ec6", "save002.mm8", "autosaves.mm8", "myautosave.mm7"})
        EXPECT_FALSE(atomic_save::isFixedSaveSlot(name)) << name;
}

UNIT_TEST(AtomicSaveFile, ExplicitSuffixOwnsTransactionWhileMm7WrapperStillRejectsOtherSuffixes) {
    AtomicTestProfile profile;
    const atomic_save::SlotPolicy policy = {".mm8"};
    const auto first = atomicBytes(1);
    const auto second = atomicBytes(2);
    atomic_save::writeAtomicSaveSlot(profile.root(), "save001.mm8", first, policy, validAtomicBytes);
    atomic_save::writeAtomicSaveSlot(profile.root(), "save001.mm8", second, policy, validAtomicBytes);
    const auto selected = atomic_save::preflightSaveSlot(profile.root(), "save001.mm8", policy, validAtomicBytes);
    ASSERT_TRUE(selected);
    EXPECT_FALSE(selected->fromBackup);
    EXPECT_EQ(selected->bytes, second);
    EXPECT_EQ(readAtomicBytes(profile.root() / "saves/save001.mm8.bak"), first);
    EXPECT_THROW(mm7::writeAtomicSaveSlot(profile.root(), "save001.mm8", first, validAtomicBytes), std::invalid_argument);
    EXPECT_THROW(mm7::preflightSaveSlot(profile.root(), "save001.mm8", validAtomicBytes), std::invalid_argument);
    EXPECT_EQ(readAtomicBytes(profile.root() / "saves/save001.mm8"), second);
}

UNIT_TEST(AtomicSaveFile, MalformedPoliciesAndTraversalRefuseBeforeCreatingSaveDirectory) {
    AtomicTestProfile profile;
    const auto bytes = atomicBytes(3);
    const std::array<atomic_save::SlotPolicy, 9> invalid = {{{""}, {"mm8"}, {".MM8"}, {".m/m8"}, {".mm8.bak"},
        {std::string_view(".m\0m8", 5)}, {".mm8", 0}, {".mm8", std::numeric_limits<std::uintmax_t>::max()}, {"."}}};
    for (const auto &policy : invalid) {
        EXPECT_THROW(atomic_save::writeAtomicSaveSlot(profile.root(), "save001.mm8", bytes, policy, validAtomicBytes), std::invalid_argument);
        EXPECT_THROW(atomic_save::preflightSaveSlot(profile.root(), "save001.mm8", policy, validAtomicBytes), std::invalid_argument);
    }
    const atomic_save::SlotPolicy policy = {".mm8"};
    const std::array<std::string, 8> names = {"../save001.mm8", "a/b.mm8", "a\\b.mm8", "save001.mm7", ".mm8", "",
        std::string("x\0.mm8", 6), std::string(256, 'a') + ".mm8"};
    for (const auto &name : names) {
        EXPECT_THROW(atomic_save::writeAtomicSaveSlot(profile.root(), name, bytes, policy, validAtomicBytes), std::invalid_argument);
        EXPECT_THROW(atomic_save::preflightSaveSlot(profile.root(), name, policy, validAtomicBytes), std::invalid_argument);
    }
    EXPECT_FALSE(std::filesystem::exists(profile.root() / "saves"));
}

UNIT_TEST(AtomicSaveFile, SymlinkProfileDirectoryAndCandidatesCannotBeUsedAsNativePaths) {
    AtomicTestProfile profile;
    AtomicTestProfile outside;
    const atomic_save::SlotPolicy policy = {".mm8"};
    const auto bytes = atomicBytes(4);
    const auto link = outside.root() / "profile-link";
    std::filesystem::create_directory_symlink(profile.root(), link);
    EXPECT_THROW(atomic_save::writeAtomicSaveSlot(link, "save001.mm8", bytes, policy, validAtomicBytes), std::invalid_argument);
    std::filesystem::create_directory_symlink(outside.root(), profile.root() / "saves");
    EXPECT_THROW(atomic_save::writeAtomicSaveSlot(profile.root(), "save001.mm8", bytes, policy, validAtomicBytes), std::runtime_error);
    std::filesystem::remove(profile.root() / "saves");
    std::filesystem::create_directory(profile.root() / "saves");
    const auto target = outside.root() / "outside.bin";
    {
        std::ofstream output(target, std::ios::binary);
        output.write(reinterpret_cast<const char *>(bytes.data()), bytes.size());
    }
    const auto primary = profile.root() / "saves/save001.mm8";
    std::filesystem::create_symlink(target, primary);
    EXPECT_THROW(atomic_save::writeAtomicSaveSlot(profile.root(), "save001.mm8", bytes, policy, validAtomicBytes), std::runtime_error);
    EXPECT_THROW(atomic_save::preflightSaveSlot(profile.root(), "save001.mm8", policy, validAtomicBytes), std::runtime_error);
    EXPECT_EQ(readAtomicBytes(target), bytes);
    std::filesystem::remove(primary);
    atomic_save::writeAtomicSaveSlot(profile.root(), "save001.mm8", bytes, policy, validAtomicBytes);
    std::filesystem::create_symlink(target, profile.root() / "saves/save001.mm8.bak");
    EXPECT_THROW(atomic_save::writeAtomicSaveSlot(profile.root(), "save001.mm8", atomicBytes(5), policy, validAtomicBytes), std::runtime_error);
    EXPECT_EQ(readAtomicBytes(primary), bytes);
    EXPECT_EQ(readAtomicBytes(target), bytes);
}

UNIT_TEST(AtomicSaveFile, ExplicitSizeLimitAppliesToCandidateAndReadOnlyPreflight) {
    AtomicTestProfile profile;
    const atomic_save::SlotPolicy exact = {".mm8", 3};
    const auto bytes = atomicBytes(6);
    atomic_save::writeAtomicSaveSlot(profile.root(), "save001.mm8", bytes, exact, validAtomicBytes);
    const atomic_save::SlotPolicy tooSmall = {".mm8", 2};
    EXPECT_THROW(atomic_save::writeAtomicSaveSlot(profile.root(), "save001.mm8", bytes, tooSmall, validAtomicBytes), std::invalid_argument);
    EXPECT_THROW(atomic_save::preflightSaveSlot(profile.root(), "save001.mm8", tooSmall, validAtomicBytes), std::runtime_error);
    EXPECT_EQ(readAtomicBytes(profile.root() / "saves/save001.mm8"), bytes);
    EXPECT_FALSE(std::filesystem::exists(profile.root() / "saves/save001.mm8.bak"));
}

UNIT_TEST(AtomicSaveFile, CompleteValidatorRunsBeforeWriteAndAgainOnTempReadback) {
    AtomicTestProfile profile;
    const atomic_save::SlotPolicy policy = {".mm8"};
    const auto bytes = atomicBytes(7);
    EXPECT_THROW(atomic_save::writeAtomicSaveSlot(profile.root(), "save001.mm8", bytes, policy,
        [](auto) { return false; }), std::invalid_argument);
    EXPECT_FALSE(std::filesystem::exists(profile.root() / "saves"));
    int validations = 0;
    EXPECT_THROW(atomic_save::writeAtomicSaveSlot(profile.root(), "save001.mm8", bytes, policy,
        [&](auto candidate) { return ++validations == 1 && validAtomicBytes(candidate); }), std::runtime_error);
    EXPECT_EQ(validations, 2);
    EXPECT_TRUE(std::filesystem::is_empty(profile.root() / "saves")); // No primary, backup or leaked temp.
}

UNIT_TEST(AtomicSaveFile, PostRenameFaultStillReportsUncertainCommitInsteadOfRollback) {
    AtomicTestProfile profile;
    const atomic_save::SlotPolicy policy = {".mm8"};
    const auto before = atomicBytes(8);
    const auto after = atomicBytes(9);
    atomic_save::writeAtomicSaveSlot(profile.root(), "save001.mm8", before, policy, validAtomicBytes);
    const auto failAfterRename = [](atomic_save::AtomicSaveStep step) {
        if (step == atomic_save::AtomicSaveStep::AfterPrimaryReplaceBeforeDirectorySync)
            throw std::runtime_error("injected post-rename failure");
    };
    EXPECT_THROW(atomic_save::writeAtomicSaveSlot(profile.root(), "save001.mm8", after, policy, validAtomicBytes,
        failAfterRename), atomic_save::CommitUncertain);
    EXPECT_EQ(readAtomicBytes(profile.root() / "saves/save001.mm8"), after);
    EXPECT_EQ(readAtomicBytes(profile.root() / "saves/save001.mm8.bak"), before);
}
UNIT_TEST(AtomicSaveFile, UncertainCommitKeepsOriginalNestedCauseWhileEarlierFailuresKeepTheirType) {
    AtomicTestProfile profile;
    const atomic_save::SlotPolicy policy = {".mm8"};
    const auto before = atomicBytes(31);
    const auto after = atomicBytes(32);
    atomic_save::writeAtomicSaveSlot(profile.root(), "save001.mm8", before, policy, validAtomicBytes);
    for (auto phase : {atomic_save::AtomicSaveStep::BeforeTempWrite, atomic_save::AtomicSaveStep::AfterPartialTempWrite,
                       atomic_save::AtomicSaveStep::BeforeBackupReplace, atomic_save::AtomicSaveStep::BeforePrimaryReplace}) {
        try {
            atomic_save::writeAtomicSaveSlot(profile.root(), "save001.mm8", after, policy, validAtomicBytes,
                [phase](auto step) {
                    if (step == phase)
                        throw std::logic_error("before confirmed rename");
                });
            FAIL() << "Expected pre-publication failure";
        } catch (const atomic_save::CommitUncertain &) {
            FAIL() << "Pre-publication failure was mislabeled as uncertain";
        } catch (const std::logic_error &error) {
            EXPECT_STREQ(error.what(), "before confirmed rename");
        }
        EXPECT_EQ(readAtomicBytes(profile.root() / "saves/save001.mm8"), before);
    }
    try {
        atomic_save::writeAtomicSaveSlot(profile.root(), "save001.mm8", after, policy, validAtomicBytes,
            [](auto step) {
                if (step == atomic_save::AtomicSaveStep::AfterPrimaryReplaceBeforeDirectorySync)
                    throw std::logic_error("original post-publication cause");
            });
        FAIL() << "Expected uncertain commit";
    } catch (const atomic_save::CommitUncertain &error) {
        const std::runtime_error &compatible = error;
        EXPECT_STREQ(compatible.what(), "save primary replaced but durable completion is unconfirmed");
        try {
            std::rethrow_if_nested(error);
            FAIL() << "Original failure was lost";
        } catch (const std::logic_error &cause) {
            EXPECT_STREQ(cause.what(), "original post-publication cause");
        }
    }
    EXPECT_EQ(readAtomicBytes(profile.root() / "saves/save001.mm8"), after);
    EXPECT_EQ(readAtomicBytes(profile.root() / "saves/save001.mm8.bak"), before);
}
#endif
