#include <array>
#include <cstdint>
#ifndef _WIN32
#include <unistd.h>
#endif
#include <filesystem>
#include <fstream>
#include <map>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/MM7/MM7AtomicSaveFile.h"

namespace {

#ifndef _WIN32
class TestProfile {
 public:
  TestProfile() {
    std::string pattern =
        (std::filesystem::temp_directory_path() / "mm7-atomic-XXXXXX").string();
    char *result = ::mkdtemp(pattern.data());
    if (!result)
      throw std::runtime_error("cannot create MM7 test profile");
    _root = result;
  }

  ~TestProfile() {
    std::error_code error;
    std::filesystem::remove_all(_root, error);
  }

  const std::filesystem::path &root() const { return _root; }
  std::filesystem::path primary() const { return _root / "saves/save001.mm7"; }
  std::filesystem::path backup() const {
    return _root / "saves/save001.mm7.bak";
  }

 private:
  std::filesystem::path _root;
};

class StartupRootReset {
 public:
  ~StartupRootReset() {
    mm7::setStartupNativeProfileRoot(GameTitle::MM7, true, {});
  }
};

std::vector<std::uint8_t> sample(std::uint8_t marker) {
  return {'M', marker, static_cast<std::uint8_t>('M' ^ marker)};
}

bool validate(std::span<const std::uint8_t> bytes) {
  return bytes.size() == 3 && bytes[0] == 'M' &&
         bytes[2] == static_cast<std::uint8_t>(bytes[0] ^ bytes[1]);
}

std::vector<std::uint8_t> read(const std::filesystem::path &path) {
  std::ifstream input(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(input),
          std::istreambuf_iterator<char>()};
}

void write(const std::filesystem::path &path,
           const std::vector<std::uint8_t> &bytes) {
  std::ofstream output(path, std::ios::binary);
  output.write(reinterpret_cast<const char *>(bytes.data()), bytes.size());
}

std::map<std::string, std::vector<std::uint8_t>> retained(const std::filesystem::path &root) {
  // Every retained save file under the profile, by transaction folder and name.
  std::map<std::string, std::vector<std::uint8_t>> result;
  if (!std::filesystem::exists(root / "quarantined-saves"))
    return result;
  for (const auto &transaction : std::filesystem::directory_iterator(root / "quarantined-saves"))
    for (const auto &file : std::filesystem::directory_iterator(transaction.path()))
      if (file.path().filename() != "notice.json")
        result.emplace(transaction.path().filename().string() + "/" + file.path().filename().string(), read(file.path()));
  return result;
}

size_t tempCount(const std::filesystem::path &directory, std::string_view slotName = "save001.mm7") {
  size_t count = 0;
  for (const auto &entry : std::filesystem::directory_iterator(directory))
    if (entry.path().filename().string().starts_with("." + std::string(slotName) + ".tmp."))
      ++count;
  return count;
}
#endif

} // namespace

#ifndef _WIN32
UNIT_TEST(MM7AtomicSaveFile, StartupRootRequiresNativeMm7Directory) {
  StartupRootReset reset;
  TestProfile profile;
  const auto canonical = std::filesystem::canonical(profile.root());

  mm7::setStartupNativeProfileRoot(GameTitle::MM7, false, profile.root());
  EXPECT_EQ(mm7::startupNativeProfileRoot(), canonical);
  mm7::setStartupNativeProfileRoot(GameTitle::MM7, true, profile.root());
  EXPECT_FALSE(mm7::startupNativeProfileRoot());
  mm7::setStartupNativeProfileRoot(GameTitle::MM6, false, profile.root());
  EXPECT_FALSE(mm7::startupNativeProfileRoot());
  mm7::setStartupNativeProfileRoot(GameTitle::MM7, false, "relative-profile");
  EXPECT_FALSE(mm7::startupNativeProfileRoot());

  // A profile folder linked to another drive wrote its saves without the atomic writer.
  const auto symlink = profile.root() / "linked-profile";
  std::filesystem::create_directory_symlink(profile.root(), symlink);
  mm7::setStartupNativeProfileRoot(GameTitle::MM7, false, symlink);
  EXPECT_EQ(mm7::startupNativeProfileRoot(), canonical);
  const auto file = profile.root() / "profile-file";
  std::ofstream(file) << "not a folder";
  mm7::setStartupNativeProfileRoot(GameTitle::MM7, false, file);
  EXPECT_FALSE(mm7::startupNativeProfileRoot());

  const auto nested = profile.root() / "nested";
  std::filesystem::create_directory(nested);
  std::filesystem::create_directory(nested / "profile");
  const auto parentLink = profile.root() / "linked-parent";
  std::filesystem::create_directory_symlink(nested, parentLink);
  mm7::setStartupNativeProfileRoot(GameTitle::MM7, false,
                                  parentLink / "profile");
  EXPECT_EQ(mm7::startupNativeProfileRoot(),
            std::filesystem::canonical(nested / "profile"));
}

UNIT_TEST(MM7AtomicSaveFile, StartupRootRechecksLateDirectoryAndSymlink) {
  StartupRootReset reset;
  TestProfile profile;
  const auto future = profile.root() / "future-profile";

  mm7::setStartupNativeProfileRoot(GameTitle::MM7, false, future);
  EXPECT_FALSE(mm7::startupNativeProfileRoot());
  std::filesystem::create_directory(future);
  EXPECT_EQ(mm7::startupNativeProfileRoot(), std::filesystem::canonical(future));
  std::filesystem::remove(future);
  std::filesystem::create_directory_symlink(profile.root(), future);
  EXPECT_FALSE(mm7::startupNativeProfileRoot());
}

UNIT_TEST(MM7AtomicSaveFile, NewAndOverwrittenSlotPreserveOnePriorPrimary) {
  TestProfile profile;
  const auto first = sample(1);
  const auto second = sample(2);
  const auto third = sample(3);
  EXPECT_FALSE(mm7::preflightSaveSlot(profile.root(), "save001.mm7", validate));

  mm7::writeAtomicSaveSlot(profile.root(), "save001.mm7", first, validate);
  EXPECT_EQ(read(profile.primary()), first);
  EXPECT_FALSE(std::filesystem::exists(profile.backup()));
  mm7::writeAtomicSaveSlot(profile.root(), "save001.mm7", second, validate);
  EXPECT_EQ(read(profile.primary()), second);
  EXPECT_EQ(read(profile.backup()), first);
  mm7::writeAtomicSaveSlot(profile.root(), "save001.mm7", third, validate);
  EXPECT_EQ(read(profile.primary()), third);
  EXPECT_EQ(read(profile.backup()), second);
  const auto chosen =
      mm7::preflightSaveSlot(profile.root(), "save001.mm7", validate);
  EXPECT_TRUE(chosen);
  EXPECT_FALSE(chosen->fromBackup);
  EXPECT_EQ(chosen->bytes, third);
  EXPECT_EQ(tempCount(profile.root() / "saves"), 0);
}

UNIT_TEST(MM7AtomicSaveFile, FaultsBeforePrimaryReplaceKeepPriorPrimary) {
  const std::array steps = {
      mm7::detail::AtomicSaveStep::BeforeTempWrite,
      mm7::detail::AtomicSaveStep::AfterPartialTempWrite,
      mm7::detail::AtomicSaveStep::BeforeBackupReplace,
      mm7::detail::AtomicSaveStep::BeforePrimaryReplace,
  };
  for (const auto step : steps) {
    TestProfile profile;
    const auto first = sample(10);
    const auto second = sample(11);
    const auto third = sample(12);
    mm7::writeAtomicSaveSlot(profile.root(), "save001.mm7", first, validate);
    mm7::writeAtomicSaveSlot(profile.root(), "save001.mm7", second, validate);
    const auto failAtStep = [step](mm7::detail::AtomicSaveStep current) {
      if (current == step)
        throw std::runtime_error("injected MM7 save fault");
    };
    EXPECT_THROW(mm7::detail::writeAtomicSaveSlot(profile.root(), "save001.mm7",
                                                  third, validate, failAtStep),
                 std::runtime_error);
    EXPECT_EQ(read(profile.primary()), second);
    EXPECT_EQ(read(profile.backup()),
              step == mm7::detail::AtomicSaveStep::BeforePrimaryReplace
                  ? second
                  : first);
    EXPECT_EQ(tempCount(profile.root() / "saves"), 0);
  }
}

UNIT_TEST(MM7AtomicSaveFile, PostPrimaryRenameFaultDoesNotClaimRollback) {
  TestProfile profile;
  const auto old = sample(20);
  const auto next = sample(21);
  mm7::writeAtomicSaveSlot(profile.root(), "save001.mm7", old, validate);
  const auto failAfterRename = [](mm7::detail::AtomicSaveStep step) {
    if (step ==
        mm7::detail::AtomicSaveStep::AfterPrimaryReplaceBeforeDirectorySync)
      throw std::runtime_error("injected post-rename fault");
  };
  EXPECT_THROW(mm7::detail::writeAtomicSaveSlot(profile.root(), "save001.mm7",
                                                next, validate,
                                                failAfterRename),
               std::runtime_error);
  EXPECT_EQ(read(profile.primary()), next);
  EXPECT_EQ(read(profile.backup()), old);
  const auto chosen =
      mm7::preflightSaveSlot(profile.root(), "save001.mm7", validate);
  EXPECT_TRUE(chosen);
  EXPECT_FALSE(chosen->fromBackup);
  EXPECT_EQ(chosen->bytes, next);
  EXPECT_EQ(tempCount(profile.root() / "saves"), 0);
}

UNIT_TEST(MM7AtomicSaveFile, CorruptPrimarySelectsBackupWithoutRepair) {
  TestProfile profile;
  const auto old = sample(30);
  const auto next = sample(31);
  mm7::writeAtomicSaveSlot(profile.root(), "save001.mm7", old, validate);
  mm7::writeAtomicSaveSlot(profile.root(), "save001.mm7", next, validate);
  const std::vector<std::uint8_t> corrupt = {'M', 31,
                                             0}; // Header survives; body fails.
  write(profile.primary(), corrupt);

  const auto chosen =
      mm7::preflightSaveSlot(profile.root(), "save001.mm7", validate);
  EXPECT_TRUE(chosen);
  EXPECT_TRUE(chosen->fromBackup);
  EXPECT_EQ(chosen->bytes, old);
  EXPECT_EQ(read(profile.primary()), corrupt);
  EXPECT_EQ(read(profile.backup()), old);
  EXPECT_THROW(mm7::writeAtomicSaveSlot(profile.root(), "save001.mm7",
                                        sample(32), validate),
               std::runtime_error);
  EXPECT_EQ(read(profile.primary()), corrupt);
  EXPECT_EQ(read(profile.backup()), old);
}

UNIT_TEST(MM7AtomicSaveFile, CorruptBackupBehindValidPrimaryIsRetainedAndNewSlotFaultWritesNothing) {
  // An unreadable backup behind a readable save refused every later save to
  // its slot.
  TestProfile profile;
  const auto old = sample(35);
  const auto next = sample(36);
  mm7::writeAtomicSaveSlot(profile.root(), "save001.mm7", old, validate);
  const std::vector<std::uint8_t> corrupt = {'M', 35, 0};
  write(profile.backup(), corrupt);
  mm7::writeAtomicSaveSlot(profile.root(), "save001.mm7", next, validate);
  EXPECT_EQ(read(profile.primary()), next);
  EXPECT_EQ(read(profile.backup()), old);
  EXPECT_EQ(retained(profile.root()), (std::map<std::string, std::vector<std::uint8_t>>{{"save-0000/save001.mm7.bak", corrupt}}));

  const auto failPartial = [](mm7::detail::AtomicSaveStep step) {
    if (step == mm7::detail::AtomicSaveStep::AfterPartialTempWrite)
      throw std::runtime_error("injected new-slot fault");
  };
  EXPECT_THROW(mm7::detail::writeAtomicSaveSlot(profile.root(), "save002.mm7",
                                                next, validate, failPartial),
               std::runtime_error);
  EXPECT_FALSE(std::filesystem::exists(profile.root() / "saves/save002.mm7"));
  EXPECT_FALSE(
      std::filesystem::exists(profile.root() / "saves/save002.mm7.bak"));
}

UNIT_TEST(MM7AtomicSaveFile, BackupOnlySlotKeepsItsBackupAndDoubleCorruptionFailsClosed) {
  // A slot with only its backup left refused every later save to it.
  TestProfile profile;
  std::filesystem::create_directory(profile.root() / "saves");
  const auto old = sample(40);
  write(profile.backup(), old);
  const auto chosen =
      mm7::preflightSaveSlot(profile.root(), "save001.mm7", validate);
  EXPECT_TRUE(chosen);
  EXPECT_TRUE(chosen->fromBackup);
  EXPECT_EQ(chosen->bytes, old);
  mm7::writeAtomicSaveSlot(profile.root(), "save001.mm7", sample(41), validate);
  EXPECT_EQ(read(profile.primary()), sample(41));
  EXPECT_EQ(read(profile.backup()), old);

  const std::vector<std::uint8_t> corrupt = {'M', 42, 0};
  write(profile.primary(), corrupt);
  write(profile.backup(), corrupt);
  EXPECT_THROW(
      (void)mm7::preflightSaveSlot(profile.root(), "save001.mm7", validate),
      std::runtime_error);
  EXPECT_THROW(mm7::writeAtomicSaveSlot(profile.root(), "save001.mm7",
                                        sample(43), validate),
               std::runtime_error);
  EXPECT_EQ(read(profile.primary()), corrupt);
  EXPECT_EQ(read(profile.backup()), corrupt);
  EXPECT_TRUE(retained(profile.root()).empty());
}

UNIT_TEST(MM7AtomicSaveFile, FixedSlotsRetainUnreadablePrimary) {
  // One unreadable primary refused every later write to its slot, which
  // stopped the autosave, the quick saves and the crash autosave for good.
  for (std::string_view name : {"autosave.mm7", "quicksave3.mm7", "crashsave.mm7"}) {
    TestProfile profile;
    const auto primary = profile.root() / "saves" / name;
    const auto backup = profile.root() / "saves" / (std::string(name) + ".bak");
    const auto old = sample(60);
    mm7::writeAtomicSaveSlot(profile.root(), name, old, validate);
    mm7::writeAtomicSaveSlot(profile.root(), name, sample(61), validate);
    const std::vector<std::uint8_t> corrupt = {'M', 61, 0};
    write(primary, corrupt);

    mm7::writeAtomicSaveSlot(profile.root(), name, sample(62), validate);
    EXPECT_EQ(read(primary), sample(62));
    EXPECT_EQ(read(backup), old);
    EXPECT_EQ(retained(profile.root()), (std::map<std::string, std::vector<std::uint8_t>>{{"save-0000/" + std::string(name), corrupt}}));

    write(primary, corrupt);
    mm7::writeAtomicSaveSlot(profile.root(), name, sample(63), validate);
    EXPECT_EQ(read(primary), sample(63));
    EXPECT_EQ(read(backup), old);
    EXPECT_EQ(retained(profile.root()).size(), 2);
    EXPECT_EQ(tempCount(profile.root() / "saves", name), 0);
  }
}

UNIT_TEST(MM7AtomicSaveFile, UnreadableOrLoneBackupNeverBlocksFixedSlot) {
  // An unreadable backup, or a backup with no primary, refused every later
  // write to its slot.
  TestProfile profile;
  const auto primary = profile.root() / "saves/autosave.mm7";
  const auto backup = profile.root() / "saves/autosave.mm7.bak";
  const auto old = sample(70);
  mm7::writeAtomicSaveSlot(profile.root(), "autosave.mm7", old, validate);
  const std::vector<std::uint8_t> corrupt = {'M', 70, 0};
  write(backup, corrupt);

  mm7::writeAtomicSaveSlot(profile.root(), "autosave.mm7", sample(71), validate);
  EXPECT_EQ(read(primary), sample(71));
  EXPECT_EQ(read(backup), old);
  EXPECT_EQ(retained(profile.root()), (std::map<std::string, std::vector<std::uint8_t>>{{"save-0000/autosave.mm7.bak", corrupt}}));

  std::filesystem::remove(primary);
  mm7::writeAtomicSaveSlot(profile.root(), "autosave.mm7", sample(72), validate);
  EXPECT_EQ(read(primary), sample(72));
  EXPECT_EQ(read(backup), old);

  write(primary, corrupt);
  write(backup, corrupt);
  mm7::writeAtomicSaveSlot(profile.root(), "autosave.mm7", sample(73), validate);
  EXPECT_EQ(read(primary), sample(73));
  EXPECT_FALSE(std::filesystem::exists(backup));
  EXPECT_EQ(retained(profile.root()), (std::map<std::string, std::vector<std::uint8_t>>{
      {"save-0000/autosave.mm7.bak", corrupt}, {"save-0001/autosave.mm7", corrupt}, {"save-0002/autosave.mm7.bak", corrupt}}));
  EXPECT_EQ(tempCount(profile.root() / "saves", "autosave.mm7"), 0);
}

UNIT_TEST(MM7AtomicSaveFile,
          RejectsInvalidCandidateAndUnsafePathsWithoutWriting) {
  TestProfile profile;
  const auto good = sample(50);
  const std::vector<std::uint8_t> corrupt = {'M', 50, 0};
  EXPECT_THROW(mm7::writeAtomicSaveSlot(profile.root(), "save001.mm7", corrupt,
                                        validate),
               std::invalid_argument);
  EXPECT_THROW(mm7::writeAtomicSaveSlot(profile.root(), "../save001.mm7", good,
                                        validate),
               std::invalid_argument);
  EXPECT_THROW(
      mm7::writeAtomicSaveSlot(profile.root(), "save001.ec6", good, validate),
      std::invalid_argument);
  EXPECT_THROW(
      mm7::writeAtomicSaveSlot(profile.root(), "save001.mm7", good, {}),
      std::invalid_argument);
  EXPECT_FALSE(std::filesystem::exists(profile.root() / "saves"));

  const auto other = profile.root() / "other";
  std::filesystem::create_directory(other);
  std::filesystem::create_directory_symlink(other, profile.root() / "saves");
  EXPECT_THROW(
      mm7::writeAtomicSaveSlot(profile.root(), "save001.mm7", good, validate),
      std::runtime_error);
  EXPECT_THROW(
      (void)mm7::preflightSaveSlot(profile.root(), "save001.mm7", validate),
      std::runtime_error);
  EXPECT_FALSE(std::filesystem::exists(other / "save001.mm7"));
}
#endif
