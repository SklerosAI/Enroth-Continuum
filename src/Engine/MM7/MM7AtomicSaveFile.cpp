#include "MM7AtomicSaveFile.h"

#include <system_error>

namespace mm7 {

static std::optional<std::filesystem::path> startupRoot;
static constexpr atomic_save::SlotPolicy slotPolicy = {".mm7"};

void setStartupNativeProfileRoot(GameTitle title, bool ramFsUserData,
                                 const std::filesystem::path &userPath) {
  startupRoot.reset();
  if (title != GameTitle::MM7 || ramFsUserData || userPath.empty() ||
      !userPath.is_absolute() || userPath != userPath.lexically_normal())
    return;

  std::error_code error;
  const std::filesystem::file_status status =
      std::filesystem::symlink_status(userPath, error);
  if ((error && error != std::errc::no_such_file_or_directory) ||
      std::filesystem::is_symlink(status) ||
      (std::filesystem::exists(status) && !std::filesystem::is_directory(status)))
    return;

  const std::filesystem::path canonical =
      std::filesystem::weakly_canonical(userPath, error);
  if (!error && canonical.is_absolute())
    startupRoot = canonical;
}

std::optional<std::filesystem::path> startupNativeProfileRoot() {
  if (!startupRoot)
    return std::nullopt;
  std::error_code error;
  const std::filesystem::file_status status =
      std::filesystem::symlink_status(*startupRoot, error);
  if (error || !std::filesystem::is_directory(status))
    return std::nullopt;
  const std::filesystem::path canonical =
      std::filesystem::canonical(*startupRoot, error);
  if (error || canonical != *startupRoot)
    return std::nullopt;
  return startupRoot;
}

std::optional<SaveFileCandidate>
preflightSaveSlot(const std::filesystem::path &profileRoot,
                  std::string_view slotName,
                  const SaveBytesValidator &validate) {
  return atomic_save::preflightSaveSlot(profileRoot, slotName, slotPolicy, validate);
}

void detail::writeAtomicSaveSlot(const std::filesystem::path &profileRoot,
                                 std::string_view slotName,
                                 std::span<const std::uint8_t> bytes,
                                 const SaveBytesValidator &validate,
                                 const AtomicSaveFault &fault,
                                 UnreadableSlotFiles unreadable) {
  atomic_save::writeAtomicSaveSlot(profileRoot, slotName, bytes, slotPolicy, validate, fault, unreadable);
}

void writeAtomicSaveSlot(const std::filesystem::path &profileRoot,
                         std::string_view slotName,
                         std::span<const std::uint8_t> bytes,
                         const SaveBytesValidator &validate,
                         UnreadableSlotFiles unreadable) {
  detail::writeAtomicSaveSlot(profileRoot, slotName, bytes, validate, {}, unreadable);
}

} // namespace mm7
