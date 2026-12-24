#include "MM7AtomicSaveFile.h"

#include <string>
#include <system_error>

#include "Library/Logger/Logger.h"

namespace mm7 {

static std::optional<std::filesystem::path> startupRoot;
static constexpr atomic_save::SlotPolicy slotPolicy = {".mm7", 64 * 1024 * 1024, "mm7"};

/**
 * @param userPath                      User path resolved at startup.
 * @return                              Resolved absolute directory path, following symlinks. Empty for invalid paths
 *                                      or resolution errors.
 */
static std::optional<std::filesystem::path> nativeProfileRoot(const std::filesystem::path &userPath) {
  if (userPath.empty() || !userPath.is_absolute() || userPath != userPath.lexically_normal())
    return std::nullopt;
  std::error_code error;
  const std::filesystem::file_status status = std::filesystem::status(userPath, error);
  if ((error && error != std::errc::no_such_file_or_directory) ||
      (std::filesystem::exists(status) && !std::filesystem::is_directory(status)))
    return std::nullopt;
  const std::filesystem::path canonical = std::filesystem::weakly_canonical(userPath, error);
  if (error || !canonical.is_absolute())
    return std::nullopt;
  return canonical;
}

std::optional<std::filesystem::path> setStartupNativeProfileRoot(GameTitle title, bool ramFsUserData,
                                                                 const std::filesystem::path &userPath) {
  startupRoot.reset();
  if (title != GameTitle::MM7 || ramFsUserData)
    return std::nullopt;
  startupRoot = nativeProfileRoot(userPath);
  if (!startupRoot)
    MM_WARNING("MM7 profile '{}' is not a native folder, saves are written without the atomic writer", userPath.string());
  return startupRoot;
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
                                 const AtomicSaveFault &fault) {
  atomic_save::writeAtomicSaveSlot(profileRoot, slotName, bytes, slotPolicy, validate, fault);
}

void writeAtomicSaveSlot(const std::filesystem::path &profileRoot,
                         std::string_view slotName,
                         std::span<const std::uint8_t> bytes,
                         const SaveBytesValidator &validate) {
  detail::writeAtomicSaveSlot(profileRoot, slotName, bytes, validate, {});
}

void writeNewAtomicSaveSlot(const std::filesystem::path &profileRoot,
                            std::span<const std::uint8_t> bytes,
                            const SaveBytesValidator &validate) {
  atomic_save::writeNewAtomicSaveSlot(profileRoot, bytes, slotPolicy, validate);
}

} // namespace mm7
