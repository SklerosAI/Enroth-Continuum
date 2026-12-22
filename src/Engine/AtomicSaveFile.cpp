#include "AtomicSaveFile.h"

#include <cerrno>
#include <cstddef>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#ifndef _WIN32
#include <fcntl.h>
#include <unistd.h>
#endif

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

 private:
  std::filesystem::path _path;
  int _fd = -1;
};

static void moveAside(const std::filesystem::path &path) {
  for (int index = 0; index < 1000; ++index) {
    std::filesystem::path target = path;
    target += ".unreadable-" + std::to_string(index);
    if (std::filesystem::symlink_status(target).type() !=
        std::filesystem::file_type::not_found)
      continue;
    if (::rename(path.c_str(), target.c_str()) < 0)
      throw std::system_error(errno, std::generic_category(),
                              "move aside unreadable save file");
    return;
  }
  throw std::runtime_error("too many unreadable copies of a save file");
}
#endif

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

void writeAtomicSaveSlot(const std::filesystem::path &profileRoot,
                                 std::string_view slotName,
                                 std::span<const std::uint8_t> bytes,
                                 const SlotPolicy &policy, const SaveBytesValidator &validate,
                                 const AtomicSaveFault &fault,
                                 UnreadableSlotFiles unreadable) {
#ifdef _WIN32
  throw std::runtime_error(
      "native atomic saves are unsupported on Windows");
#else
  const std::runtime_error uncertainDiagnostic("save primary replaced but durable completion is unconfirmed");
  if (!validate || bytes.empty() || bytes.size() > policy.maximumBytes ||
      !validate(bytes))
    throw std::invalid_argument("invalid save candidate");
  const std::filesystem::path directory = savesDirectory(profileRoot, slotName, policy);
  const bool directoryExists = savesDirectoryExists(directory);
  const std::filesystem::path primary = directory / std::string(slotName);
  const std::filesystem::path backup =
      directory / (std::string(slotName) + ".bak");
  const bool hasPrimary = directoryExists && regularFileExists(primary);
  const bool hasBackup = directoryExists && regularFileExists(backup);
  if (!hasPrimary && hasBackup && unreadable == UNREADABLE_SLOT_FILES_REFUSE)
    throw std::runtime_error("recover save backup before writing slot");
  bool movedAside = false;
  const auto admitExisting = [&](const std::filesystem::path &path)
      -> std::optional<std::vector<std::uint8_t>> {
    try {
      return readValidatedFile(path, validate, policy);
    } catch (const InvalidSaveCandidate &) {
      if (unreadable == UNREADABLE_SLOT_FILES_REFUSE)
        throw;
      moveAside(path);
      movedAside = true;
      return std::nullopt;
    }
  };
  std::optional<std::vector<std::uint8_t>> previous;
  if (hasPrimary)
    previous = admitExisting(primary);
  if (hasBackup)
    (void)admitExisting(backup);
  if (movedAside)
    syncDirectory(directory);
  if (!directoryExists) {
    std::filesystem::create_directory(directory);
    syncDirectory(profileRoot); // Persist saves/ in its parent before the first slot.
  }
  TempSaveFile next(directory, slotName);
  if (fault)
    fault(AtomicSaveStep::BeforeTempWrite);
  next.write(bytes, validate, policy, fault);
  if (previous) {
    TempSaveFile prior(directory, slotName);
    prior.write(*previous, validate, policy);
    if (fault)
      fault(AtomicSaveStep::BeforeBackupReplace);
    prior.replace(backup);
    syncDirectory(directory);
  }
  if (fault)
    fault(AtomicSaveStep::BeforePrimaryReplace);
  next.replace(primary);
  try {
    if (fault)
      fault(AtomicSaveStep::AfterPrimaryReplaceBeforeDirectorySync);
    syncDirectory(directory);
  } catch (...) {
    throw CommitUncertain(uncertainDiagnostic); // Base copy and nested cause capture cannot allocate.
  }
#endif
}

} // namespace atomic_save
