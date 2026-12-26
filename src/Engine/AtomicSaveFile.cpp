#include "AtomicSaveFile.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstddef>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#ifndef _WIN32
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "Library/Json/Json.h"

#include "Utility/String/Ascii.h"
#include "Utility/String/Format.h"

namespace atomic_save {

class InvalidSaveCandidate : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

static void validatePolicy(const SlotPolicy &policy) {
  if (policy.suffix.size() < 2 || policy.suffix.size() >= 255 || policy.suffix.front() != '.' ||
      !policy.maximumBytes || policy.maximumBytes > static_cast<std::uintmax_t>(std::numeric_limits<std::streamsize>::max()) ||
      policy.maximumBytes > std::numeric_limits<size_t>::max())
    throw std::invalid_argument("invalid atomic save slot policy");
  for (char c : policy.suffix.substr(1))
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')))
      throw std::invalid_argument("invalid atomic save slot suffix");
}

static void validateSlotName(std::string_view slotName, const SlotPolicy &policy) {
  validatePolicy(policy);
  if (slotName.size() <= policy.suffix.size() || slotName.size() > 255 ||
      !slotName.ends_with(policy.suffix))
    throw std::invalid_argument("invalid save slot name");
  for (char c : slotName) {
    if (c == '/' || c == '\\' || c == '\0')
      throw std::invalid_argument("invalid save slot name");
  }
}

static std::filesystem::path savesDirectory(const std::filesystem::path &profileRoot,
                                     std::string_view slotName, const SlotPolicy &policy) {
  validateSlotName(slotName, policy);
  if (!profileRoot.is_absolute() || profileRoot.empty() ||
      !std::filesystem::is_directory(
          std::filesystem::symlink_status(profileRoot)))
    throw std::invalid_argument("profile root must be a native directory");
  return profileRoot / "saves";
}

static bool regularFileExists(const std::filesystem::path &path) {
  const std::filesystem::file_status status =
      std::filesystem::symlink_status(path);
  if (status.type() == std::filesystem::file_type::not_found)
    return false;
  if (!std::filesystem::is_regular_file(status))
    throw std::runtime_error("save path is not a regular file");
  return true;
}

static bool savesDirectoryExists(const std::filesystem::path &directory) {
  const std::filesystem::file_status status =
      std::filesystem::symlink_status(directory);
  if (status.type() == std::filesystem::file_type::not_found)
    return false;
  if (!std::filesystem::is_directory(status))
    throw std::runtime_error("saves path is not a native directory");
  return true;
}

static std::vector<std::uint8_t> readBoundedFile(const std::filesystem::path &path, const SlotPolicy &policy) {
  const std::uintmax_t fileSize = std::filesystem::file_size(path);
  if (fileSize > policy.maximumBytes)
    throw InvalidSaveCandidate("save file exceeds size limit");
  std::ifstream input(path, std::ios::binary);
  if (!input)
    throw std::runtime_error("cannot open save file");
  const size_t size = static_cast<size_t>(fileSize);
  std::vector<std::uint8_t> bytes(size);
  if (size && !input.read(reinterpret_cast<char *>(bytes.data()), size))
    throw InvalidSaveCandidate("cannot read complete save file");
  if (input.peek() != std::char_traits<char>::eof())
    throw InvalidSaveCandidate("save file changed during read");
  return bytes;
}

static std::vector<std::uint8_t>
readValidatedFile(const std::filesystem::path &path,
                  const SaveBytesValidator &validate, const SlotPolicy &policy) {
  std::vector<std::uint8_t> bytes = readBoundedFile(path, policy);
  if (bytes.empty() || !validate(bytes))
    throw InvalidSaveCandidate("save content validation failed");
  return bytes;
}

#ifndef _WIN32
static void syncDirectory(const std::filesystem::path &directory) {
  const int fd = ::open(directory.c_str(), O_RDONLY | O_DIRECTORY);
  if (fd < 0)
    throw std::system_error(errno, std::generic_category(),
                            "open save directory");
  const int result = ::fsync(fd);
  const int error = errno;
  ::close(fd);
  if (result < 0)
    throw std::system_error(error, std::generic_category(),
                            "sync save directory");
}

class TempSaveFile {
 public:
  TempSaveFile(const std::filesystem::path &directory,
               std::string_view slotName) {
    std::string pattern =
        (directory / ("." + std::string(slotName) + ".tmp.XXXXXX")).string();
    _fd = ::mkstemp(pattern.data());
    if (_fd < 0)
      throw std::system_error(errno, std::generic_category(),
                              "create save temp");
    _path = std::move(pattern);
  }

  ~TempSaveFile() {
    if (_fd >= 0)
      ::close(_fd);
    if (!_path.empty())
      ::unlink(_path.c_str());
  }

  TempSaveFile(const TempSaveFile &) = delete;
  TempSaveFile &operator=(const TempSaveFile &) = delete;

  void write(std::span<const std::uint8_t> bytes,
             const SaveBytesValidator &validate,
             const SlotPolicy &policy, const AtomicSaveFault &fault = {}) {
    size_t offset = 0;
    while (offset < bytes.size()) {
      const size_t count = fault && offset == 0 ? 1 : bytes.size() - offset;
      const ssize_t result = ::write(_fd, bytes.data() + offset, count);
      if (result < 0 && errno == EINTR)
        continue;
      if (result <= 0)
        throw std::system_error(result < 0 ? errno : EIO,
                                std::generic_category(), "write save temp");
      offset += static_cast<size_t>(result);
      if (fault && offset == 1)
        fault(AtomicSaveStep::AfterPartialTempWrite);
    }
    if (::fsync(_fd) < 0)
      throw std::system_error(errno, std::generic_category(),
                              "sync save temp");
    if (::fstat(_fd, &_status) < 0)
      throw std::system_error(errno, std::generic_category(),
                              "inspect save temp");
    if (::close(_fd) < 0) {
      _fd = -1;
      throw std::system_error(errno, std::generic_category(),
                              "close save temp");
    }
    _fd = -1;
    if (readValidatedFile(_path, validate, policy) !=
        std::vector<std::uint8_t>(bytes.begin(), bytes.end()))
      throw std::runtime_error("save temp readback mismatch");
  }

  void replace(const std::filesystem::path &destination) {
    if (::rename(_path.c_str(), destination.c_str()) < 0)
      throw std::system_error(errno, std::generic_category(),
                              "replace save file");
    _path.clear();
  }

  /** Leaves the file on disk when this object goes away. */
  void keep() { _path.clear(); }

  std::string fileName() const { return _path.filename().string(); }

  /** Status of the written file, valid after `write`. It still describes the file once `replace` has moved it. */
  const struct stat &status() const { return _status; }

 private:
  std::filesystem::path _path;
  int _fd = -1;
  struct stat _status = {};
};

/**
 * @param fd                            Open descriptor for the file to read.
 * @param path                          Directory entry that must still name the opened file.
 * @param maximumBytes                  Largest acceptable file size.
 * @return                              Complete bytes of an unchanged, user-owned regular file within the limit.
 *                                      Empty on refusal or read failure.
 */
static std::optional<std::vector<std::uint8_t>> readPinnedFile(int fd, const std::filesystem::path &path,
                                                               std::uintmax_t maximumBytes) {
  struct stat before = {};
  if (::fstat(fd, &before) != 0 || !S_ISREG(before.st_mode) || before.st_uid != ::geteuid() || before.st_size < 0 ||
      static_cast<std::uintmax_t>(before.st_size) > maximumBytes)
    return std::nullopt;
  std::vector<std::uint8_t> bytes(static_cast<size_t>(before.st_size));
  size_t offset = 0;
  while (offset < bytes.size()) {
    const ssize_t count = ::pread(fd, bytes.data() + offset, bytes.size() - offset, static_cast<off_t>(offset));
    if (count < 0 && errno == EINTR)
      continue;
    if (count <= 0)
      return std::nullopt;
    offset += static_cast<size_t>(count);
  }
  std::uint8_t tail;
  ssize_t count;
  do {
    count = ::pread(fd, &tail, 1, static_cast<off_t>(offset));
  } while (count < 0 && errno == EINTR);
  struct stat after = {}, endpoint = {};
  if (count != 0 || ::fstat(fd, &after) != 0 || ::lstat(path.c_str(), &endpoint) != 0 || !S_ISREG(endpoint.st_mode) ||
      before.st_dev != endpoint.st_dev || before.st_ino != endpoint.st_ino || before.st_size != after.st_size ||
      before.st_mtime != after.st_mtime || before.st_ctime != after.st_ctime)
    return std::nullopt;
#ifdef __APPLE__
  if (before.st_mtimespec.tv_nsec != after.st_mtimespec.tv_nsec || before.st_ctimespec.tv_nsec != after.st_ctimespec.tv_nsec)
    return std::nullopt;
#else
  if (before.st_mtim.tv_nsec != after.st_mtim.tv_nsec || before.st_ctim.tv_nsec != after.st_ctim.tv_nsec)
    return std::nullopt;
#endif
  return bytes;
}

/**
 * @return                              Whether both describe the same file with the same size and modification time.
 */
static bool sameUnmodifiedFile(const struct stat &a, const struct stat &b) {
#ifdef __APPLE__
  const timespec &aTime = a.st_mtimespec, &bTime = b.st_mtimespec;
#else
  const timespec &aTime = a.st_mtim, &bTime = b.st_mtim;
#endif
  return a.st_dev == b.st_dev && a.st_ino == b.st_ino && a.st_size == b.st_size && aTime.tv_sec == bTime.tv_sec &&
         aTime.tv_nsec == bTime.tv_nsec;
}

/** Closes a file descriptor on scope exit. */
class ScopedDescriptor {
 public:
  explicit ScopedDescriptor(int fd) : _fd(fd) {}
  ~ScopedDescriptor() {
    if (_fd >= 0)
      ::close(_fd);
  }
  ScopedDescriptor(const ScopedDescriptor &) = delete;
  ScopedDescriptor &operator=(const ScopedDescriptor &) = delete;
  int get() const { return _fd; }

 private:
  int _fd = -1;
};

static std::optional<std::vector<std::uint8_t>> readOwnedFile(const std::filesystem::path &path, std::uintmax_t maximumBytes) {
  const ScopedDescriptor fd(::open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK));
  if (fd.get() < 0)
    return std::nullopt;
  return readPinnedFile(fd.get(), path, maximumBytes);
}

static void syncPath(const std::filesystem::path &path, bool directory) {
  const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | (directory ? O_DIRECTORY : 0));
  if (fd < 0)
    throw std::system_error(errno, std::generic_category(), "open retained save endpoint");
  const int result = ::fsync(fd);
  const int error = errno;
  ::close(fd);
  if (result < 0)
    throw std::system_error(error, std::generic_category(), "sync retained save endpoint");
}

static bool isPrivateDirectory(const std::filesystem::path &path) {
  struct stat status = {};
  return ::lstat(path.c_str(), &status) == 0 && S_ISDIR(status.st_mode) && status.st_uid == ::geteuid() &&
         (status.st_mode & (S_IRWXG | S_IRWXO)) == 0;
}

/**
 * @param path                          Primary or backup of the slot.
 * @param expected                      Status of the file the writer inspected or published under the save lock.
 *                                      Null when the slot should have no such file.
 * @return                              Whether the slot file is still that file, unmodified.
 */
static bool isExpectedFile(const std::filesystem::path &path, const struct stat *expected) {
  struct stat current = {};
  if (::lstat(path.c_str(), &current) != 0)
    return errno == ENOENT && !expected;
  return expected && sameUnmodifiedFile(current, *expected);
}

/** `isExpectedFile` that throws when another program changed the file, so its file is never replaced. */
static void requireExpectedFile(const std::filesystem::path &path, const struct stat *expected) {
  if (!isExpectedFile(path, expected))
    throw std::runtime_error("another program changed this save slot while the game was saving");
}

/** Exclusive lock on a profile's save folder, held by every game process for the length of a write or retention. */
class SavesLock {
 public:
  SavesLock(const std::filesystem::path &directory, const AtomicSaveFault &fault)
      : _descriptor(::open(directory.c_str(), O_RDONLY | O_CLOEXEC | O_DIRECTORY | O_NOFOLLOW)) {
    if (_descriptor.get() < 0)
      throw std::system_error(errno, std::generic_category(), "open save directory for locking");
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    bool waited = false;
    while (::flock(_descriptor.get(), LOCK_EX | LOCK_NB) != 0) {
      const int error = errno;
      if (error == EINTR)
        continue;
      if (error == EWOULDBLOCK && std::chrono::steady_clock::now() >= deadline)
        throw std::runtime_error("another game is still writing into this profile's saves");
      if (error != EWOULDBLOCK)
        throw std::system_error(error, std::generic_category(), "lock save directory");
      if (fault && !waited)
        fault(AtomicSaveStep::WaitingForLock);
      waited = true;
      std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
  }

 private:
  ScopedDescriptor _descriptor;
};

static void removeTransaction(const std::filesystem::path &folder) {
  std::error_code error;
  std::filesystem::remove(folder / "notice.json", error);
  std::filesystem::remove(folder, error);
}

/** Removes an uncommitted retention notice and its directory on scope exit. */
class PendingTransaction {
 public:
  explicit PendingTransaction(std::filesystem::path folder) : _folder(std::move(folder)) {}
  ~PendingTransaction() {
    if (!_folder.empty())
      removeTransaction(_folder);
  }
  PendingTransaction(const PendingTransaction &) = delete;
  PendingTransaction &operator=(const PendingTransaction &) = delete;
  void commit() { _folder.clear(); }

 private:
  std::filesystem::path _folder;
};
#endif

bool isFixedSaveSlot(std::string_view slotName) {
  const std::string_view stem = slotName.substr(0, slotName.find('.'));
  return ascii::noCaseEquals(stem, "autosave") || ascii::noCaseEquals(stem, "crashsave") ||
         ascii::noCaseStartsWith(stem, "quicksave");
}

#ifndef _WIN32
/**
 * `retainSaveFile` for a caller that holds the `SavesLock` of `profileRoot`.
 *
 * @param profileRoot                   Locked native profile directory that holds `saves`.
 * @param fileName                      Primary or backup file name in `saves`.
 * @param retainedName                  Name of the file in the transaction folder and its notice.
 * @param policy                        Slot policy with the size limit and game ID.
 * @param reason                        Player-facing reason for retaining the file.
 * @param check                         Validates the pinned bytes before an ordinary-sized file moves.
 * @param fault                         Optional fault injection callback for tests.
 * @param oversized                     Status of a file over the size limit that may move unread while it is still
 *                                      that file, unmodified. Null refuses files over the limit.
 */
static std::optional<std::filesystem::path> retainLockedSaveFile(const std::filesystem::path &profileRoot, std::string_view fileName,
                                                                 std::string_view retainedName, const SlotPolicy &policy, std::string_view reason,
                                                                 const RetainedFileCheck &check, const RetentionFault &fault,
                                                                 const struct stat *oversized) {
  const std::filesystem::path saves = profileRoot / "saves";
  const std::filesystem::path source = saves / std::string(fileName);
  const ScopedDescriptor descriptor(::open(source.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK));
  const int pinned = descriptor.get();
  if (pinned < 0)
    return std::nullopt;
  struct stat original = {};
  if (::fstat(pinned, &original) != 0)
    return std::nullopt;
  const bool unread = oversized && S_ISREG(original.st_mode) && static_cast<std::uintmax_t>(original.st_size) > policy.maximumBytes;
  std::optional<std::vector<std::uint8_t>> bytes;
  if (unread) {
    struct stat endpoint = {};
    if (original.st_uid != ::geteuid() || !sameUnmodifiedFile(original, *oversized) || ::lstat(source.c_str(), &endpoint) != 0 ||
        !sameUnmodifiedFile(endpoint, original))
      return std::nullopt;
  } else {
    bytes = readPinnedFile(pinned, source, policy.maximumBytes);
    if (!bytes || !check(*bytes))
      return std::nullopt;
  }
  const std::uintmax_t byteCount = unread ? static_cast<std::uintmax_t>(original.st_size) : bytes->size();
  const std::filesystem::path root = profileRoot / "quarantined-saves";
  if (std::filesystem::create_directory(root))
    std::filesystem::permissions(root, std::filesystem::perms::owner_all, std::filesystem::perm_options::replace);
  if (!isPrivateDirectory(root))
    return std::nullopt;
  const mode_t originalMode = original.st_mode & 07777;
  if (::fchmod(pinned, S_IRUSR | S_IWUSR) != 0)
    throw std::system_error(errno, std::generic_category(), "make retained save private before moving");
  struct ModeRestore {
    int fd;
    mode_t mode;
    ~ModeRestore() {
      if (fd >= 0)
        (void) ::fchmod(fd, mode);
    }
  } modeRestore{pinned, originalMode};
  if (fault)
    fault(RetentionStep::AfterMadePrivate);
  if (::fsync(pinned) != 0)
    throw std::system_error(errno, std::generic_category(), "make retained save private before moving");

  std::filesystem::path transaction;
  for (int index = 0; index < 10000 && transaction.empty(); ++index) {
    const std::filesystem::path candidate = root / fmt::format("save-{:04}", index);
    if (std::filesystem::create_directory(candidate))
      transaction = candidate;
  }
  if (transaction.empty())
    return std::nullopt;
  PendingTransaction pending(transaction);
  std::filesystem::permissions(transaction, std::filesystem::perms::owner_all, std::filesystem::perm_options::replace);
  if (fault)
    fault(RetentionStep::AfterTransactionCreated);
  const std::filesystem::path destination = transaction / std::string(retainedName);
  const std::filesystem::path notice = transaction / "notice.json";
  const Json metadata = {{"formatVersion", 1}, {"game", policy.game}, {"file", retainedName},
                         {"byteCount", byteCount}, {"reason", reason}};
  std::ofstream output(notice, std::ios::binary | std::ios::trunc);
  output << metadata.dump(2) << '\n';
  output.close();
  if (!output)
    return std::nullopt;
  std::filesystem::permissions(notice, std::filesystem::perms::owner_read | std::filesystem::perms::owner_write,
                               std::filesystem::perm_options::replace);
  syncPath(notice, false);
  syncPath(transaction, true);
  syncPath(root, true);
  syncPath(profileRoot, true);
  if (fault)
    fault(RetentionStep::AfterNoticeWritten);
  if (::rename(source.c_str(), destination.c_str()) < 0)
    throw std::system_error(errno, std::generic_category(), "retain save file");
  pending.commit(); // From here the moved file keeps its notice and private mode unless it moves back.
  modeRestore.fd = -1;
  if (fault)
    fault(RetentionStep::AfterMove);
  struct stat moved = {};
  if (unread ? ::lstat(destination.c_str(), &moved) != 0 || !sameUnmodifiedFile(moved, original)
             : readOwnedFile(destination, policy.maximumBytes) != bytes) {
    struct stat slot = {};
    if (::lstat(source.c_str(), &slot) != 0 && errno == ENOENT && ::rename(destination.c_str(), source.c_str()) == 0) {
      (void) ::fchmod(pinned, originalMode);
      removeTransaction(transaction);
    }
    throw std::runtime_error("Save changed while being moved aside. Every file was retained.");
  }
  syncPath(destination, false);
  syncPath(transaction, true);
  syncPath(saves, true);
  return destination;
}
#endif

std::optional<std::filesystem::path> retainSaveFile(const std::filesystem::path &profileRoot, std::string_view fileName,
                                                    const SlotPolicy &policy, std::string_view reason,
                                                    const RetainedFileCheck &check, const RetentionFault &fault) {
#ifdef _WIN32
  (void)profileRoot;
  (void)fileName;
  (void)policy;
  (void)reason;
  (void)check;
  (void)fault;
  return std::nullopt;
#else
  std::string_view slotName = fileName;
  if (slotName.ends_with(".bak"))
    slotName.remove_suffix(4);
  if (policy.game.empty() || !check)
    throw std::invalid_argument("save retention needs a game and a check");
  const std::filesystem::path saves = savesDirectory(profileRoot, slotName, policy);
  if (!savesDirectoryExists(saves))
    return std::nullopt;
  const SavesLock lock(saves, {});
  return retainLockedSaveFile(profileRoot, fileName, fileName, policy, reason, check, fault, nullptr);
#endif
}

std::optional<SaveFileCandidate>
preflightSaveSlot(const std::filesystem::path &profileRoot,
                  std::string_view slotName,
                  const SlotPolicy &policy, const SaveBytesValidator &validate) {
  if (!validate)
    throw std::invalid_argument(
        "save preflight requires content validation");
  const std::filesystem::path directory = savesDirectory(profileRoot, slotName, policy);
  if (!savesDirectoryExists(directory))
    return std::nullopt;
  const std::filesystem::path primary = directory / std::string(slotName);
  const std::filesystem::path backup =
      directory / (std::string(slotName) + ".bak");
  bool foundCandidate = false;
  for (const std::filesystem::path &path : {primary, backup}) {
    if (!regularFileExists(path))
      continue;
    foundCandidate = true;
    try {
      return SaveFileCandidate{readValidatedFile(path, validate, policy),
                               path == backup};
    } catch (const InvalidSaveCandidate &) {
      // A damaged primary may still have an intact backup. Keep both files
      // untouched.
    }
  }
  if (foundCandidate)
    throw InvalidSaveCandidate("save slot has no valid primary or backup");
  return std::nullopt;
}

#ifndef _WIN32
/**
 * @param profileRoot                   Native profile directory that holds `saves`.
 * @param slotName                      A slot name the policy accepts.
 * @param bytes                         Candidate save bytes.
 * @param policy                        File naming and size limits.
 * @param validate                      Content check for the candidate.
 * @return                              The profile's `saves` directory, created if it was missing. Throws for an
 *                                      invalid candidate before creating anything.
 */
static std::filesystem::path prepareSavesDirectory(const std::filesystem::path &profileRoot, std::string_view slotName,
                                                   std::span<const std::uint8_t> bytes, const SlotPolicy &policy,
                                                   const SaveBytesValidator &validate) {
  if (!validate || bytes.empty() || bytes.size() > policy.maximumBytes ||
      !validate(bytes))
    throw std::invalid_argument("invalid save candidate");
  const std::filesystem::path directory = savesDirectory(profileRoot, slotName, policy);
  if (!savesDirectoryExists(directory)) {
    std::filesystem::create_directory(directory);
    syncDirectory(profileRoot); // Persist saves/ in its parent before the first slot.
  }
  return directory;
}

/** `writeAtomicSaveSlot` for a caller that holds the `SavesLock` of `directory` and has validated the candidate. */
static SaveWriteReceipt writeLockedSaveSlot(const std::filesystem::path &profileRoot, const std::filesystem::path &directory,
                                            std::string_view slotName, std::span<const std::uint8_t> bytes,
                                            const SlotPolicy &policy, const SaveBytesValidator &validate,
                                            const AtomicSaveFault &fault) {
  const std::runtime_error uncertainDiagnostic("save primary replaced but durable completion is unconfirmed");
  const std::string primaryName(slotName);
  const std::string backupName = primaryName + ".bak";
  const std::filesystem::path primary = directory / primaryName;
  const std::filesystem::path backup = directory / backupName;
  const bool fixedSlot = isFixedSaveSlot(slotName);

  struct ExistingFile {
    std::vector<std::uint8_t> bytes;
    bool valid = false;
    struct stat status = {};
    bool oversized = false;
  };
  const auto inspect = [&](const std::filesystem::path &path) -> std::optional<ExistingFile> {
    if (!regularFileExists(path))
      return std::nullopt;
    ExistingFile file;
    if (::lstat(path.c_str(), &file.status) != 0)
      throw std::system_error(errno, std::generic_category(), "inspect save file");
    file.oversized = static_cast<std::uintmax_t>(file.status.st_size) > policy.maximumBytes;
    if (file.oversized)
      return file;
    file.bytes = readBoundedFile(path, policy);
    file.valid = !file.bytes.empty() && validate(file.bytes);
    return file;
  };
  const std::optional<ExistingFile> oldPrimary = inspect(primary);
  const std::optional<ExistingFile> oldBackup = inspect(backup);
  const bool validPrimary = oldPrimary && oldPrimary->valid;
  const bool retainPrimary = oldPrimary && !oldPrimary->valid;
  const bool retainBackup = oldBackup && !oldBackup->valid;
  if (!fixedSlot && (retainPrimary || (retainBackup && !validPrimary)))
    throw InvalidSaveCandidate("save slot holds a file that failed validation");

  TempSaveFile next(directory, slotName);
  if (fault)
    fault(AtomicSaveStep::BeforeTempWrite);
  next.write(bytes, validate, policy, fault);
  std::optional<TempSaveFile> prior, held; // Held keeps the previous save until the slot is verified.
  if (validPrimary) {
    prior.emplace(directory, slotName);
    prior->write(oldPrimary->bytes, validate, policy);
    held.emplace(directory, slotName);
    held->write(oldPrimary->bytes, validate, policy);
  }
  const auto retain = [&](const std::string &fileName, const ExistingFile &file) {
    const auto retained = retainLockedSaveFile(profileRoot, fileName, fileName, policy,
                                         "The game could not read this save when it wrote a new save into its slot.",
                                         [&](std::span<const std::uint8_t> pinned) { return std::ranges::equal(pinned, file.bytes); }, {},
                                         file.oversized ? &file.status : nullptr);
    if (!retained)
      throw std::runtime_error("unreadable save file could not be retained");
  };
  if (retainPrimary)
    retain(primaryName, *oldPrimary);
  if (retainBackup)
    retain(backupName, *oldBackup);
  SaveWriteReceipt receipt;
  receipt.slotName = primaryName;
  if (oldPrimary)
    receipt.before.primary = oldPrimary->bytes;
  if (oldBackup)
    receipt.before.backup = oldBackup->bytes;
  receipt.after.primary.emplace(bytes.begin(), bytes.end());
  if (validPrimary)
    receipt.after.backup = oldPrimary->bytes;
  else if (oldBackup && oldBackup->valid)
    receipt.after.backup = oldBackup->bytes;
  const struct stat *expectedPrimary = validPrimary ? &oldPrimary->status : nullptr;
  const struct stat *expectedBackup = oldBackup && !retainBackup ? &oldBackup->status : nullptr;
  if (prior) {
    if (fault)
      fault(AtomicSaveStep::BeforeBackupReplace);
    requireExpectedFile(primary, expectedPrimary);
    requireExpectedFile(backup, expectedBackup);
    prior->replace(backup);
    expectedBackup = &prior->status();
    syncDirectory(directory);
  }
  if (fault)
    fault(AtomicSaveStep::BeforePrimaryReplace);
  requireExpectedFile(primary, expectedPrimary);
  requireExpectedFile(backup, expectedBackup);
  next.replace(primary);
  try {
    if (fault)
      fault(AtomicSaveStep::AfterPrimaryReplaceBeforeDirectorySync);
    syncDirectory(directory);
    requireExpectedFile(primary, &next.status());
    requireExpectedFile(backup, expectedBackup);
  } catch (...) {
    try {
      if (held && !isExpectedFile(backup, expectedBackup)) {
        const std::string heldName = held->fileName();
        held->keep();
        (void) retainLockedSaveFile(profileRoot, heldName, backupName, policy,
                                    "Another program changed this save's backup while the game was saving over it.",
                                    [&](std::span<const std::uint8_t> pinned) { return std::ranges::equal(pinned, oldPrimary->bytes); },
                                    {}, nullptr);
      }
    } catch (...) {
      // The previous save stays in its hidden temporary file when it can't be moved aside.
    }
    throw CommitUncertain(uncertainDiagnostic); // Base copy and nested cause capture cannot allocate.
  }
  return receipt;
}
#endif

SaveWriteReceipt writeAtomicSaveSlot(const std::filesystem::path &profileRoot,
                                     std::string_view slotName,
                                     std::span<const std::uint8_t> bytes,
                                     const SlotPolicy &policy, const SaveBytesValidator &validate,
                                     const AtomicSaveFault &fault) {
#ifdef _WIN32
  throw std::runtime_error(
      "native atomic saves are unsupported on Windows");
#else
  const std::filesystem::path directory = prepareSavesDirectory(profileRoot, slotName, bytes, policy, validate);
  const SavesLock lock(directory, fault);
  return writeLockedSaveSlot(profileRoot, directory, slotName, bytes, policy, validate, fault);
#endif
}

SaveWriteReceipt writeNewAtomicSaveSlot(const std::filesystem::path &profileRoot, std::span<const std::uint8_t> bytes,
                                        const SlotPolicy &policy, const SaveBytesValidator &validate,
                                        const AtomicSaveFault &fault) {
#ifdef _WIN32
  throw std::runtime_error(
      "native atomic saves are unsupported on Windows");
#else
  const auto slotName = [&](int index) { return fmt::format("save{:03}{}", index, policy.suffix); };
  const std::filesystem::path directory = prepareSavesDirectory(profileRoot, slotName(0), bytes, policy, validate);
  const SavesLock lock(directory, fault);
  for (int index = 0; index < 1000; index++) {
    const std::string name = slotName(index);
    if (!std::filesystem::exists(std::filesystem::symlink_status(directory / name)) &&
        !std::filesystem::exists(std::filesystem::symlink_status(directory / (name + ".bak"))))
      return writeLockedSaveSlot(profileRoot, directory, name, bytes, policy, validate, fault);
  }
  throw std::runtime_error("the profile has no free numbered save slot");
#endif
}

} // namespace atomic_save
