#include "MM8SaveQuarantine.h"

#include <cerrno>
#include <cstdint>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

#ifndef _WIN32
#   include <fcntl.h> // NOLINT: not a C system header.
#   include <sys/stat.h> // NOLINT: not a C++ system header.
#   include <unistd.h> // NOLINT: not a C++ system header.
#endif

#include "Engine/Snapshots/MM8SaveEnvelope.h"
#include "Engine/Snapshots/MM8SessionHeader.h"
#include "Engine/Snapshots/MM8StagedSession.h"

#include "Library/Json/Json.h"
#include "Library/Snapshots/SnapshotSerialization.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"
#include "Utility/ScopeGuard.h"
#include "Utility/String/Format.h"

#include "Utility/AcceptanceRed.h"

namespace mm8 {
namespace {
namespace fs = std::filesystem;

#ifndef _WIN32
static std::optional<std::vector<char>> readBounded(const fs::path &path) {
    const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0)
        return std::nullopt;
    MM_AT_SCOPE_EXIT(::close(fd));
    struct stat before = {};
    if (::fstat(fd, &before) != 0 || !S_ISREG(before.st_mode) || before.st_uid != ::geteuid() ||
        before.st_size < 0 || static_cast<uint64_t>(before.st_size) > MM8StagedSession::maximumBytes)
        return std::nullopt;
    std::vector<char> bytes(before.st_size);
    size_t offset = 0;
    while (offset < bytes.size()) {
        const ssize_t count = ::read(fd, bytes.data() + offset, bytes.size() - offset);
        if (count < 0 && errno == EINTR)
            continue;
        if (count <= 0)
            return std::nullopt;
        offset += count;
    }
    char tail;
    ssize_t count;
    do {
        count = ::read(fd, &tail, 1);
    } while (count < 0 && errno == EINTR);
    struct stat after = {}, endpoint = {};
    if (count != 0 || ::fstat(fd, &after) != 0 || ::lstat(path.c_str(), &endpoint) != 0 ||
        !S_ISREG(endpoint.st_mode) || before.st_dev != endpoint.st_dev || before.st_ino != endpoint.st_ino ||
        before.st_size != after.st_size || before.st_mtime != after.st_mtime || before.st_ctime != after.st_ctime)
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

static bool malformed(const std::vector<char> &bytes) {
    try {
        MM8SaveEnvelope envelope;
        deserialize(Blob::view(bytes.data(), bytes.size()), &envelope);
        MM8SessionHeader header;
        deserialize(envelope.read("header.bin"), &header);
        return false;
    } catch (const Exception &) {
        return true;
    }
}

static void syncPath(const fs::path &path, bool directory) {
    const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | (directory ? O_DIRECTORY : 0));
    if (fd < 0)
        throw std::system_error(errno, std::generic_category(), "open quarantine endpoint");
    const int result = ::fsync(fd);
    const int error = errno;
    ::close(fd);
    if (result < 0)
        throw std::system_error(error, std::generic_category(), "sync quarantine endpoint");
}
#endif
} // namespace

std::optional<fs::path> quarantineMalformedSave(const fs::path &profile, std::string_view fileName) {
#ifdef _WIN32
    (void)profile;
    (void)fileName;
    return std::nullopt;
#else
    if (!profile.is_absolute() || fs::canonical(profile) != profile.lexically_normal() ||
        fileName.size() > 255 || !(fileName.ends_with(".mm8") || fileName.ends_with(".mm8.bak") || (acceptanceRed("original-quarantine") && fileName.ends_with(".dod"))) ||
        fileName.find_first_of("/\\") != std::string_view::npos || fileName.find('\0') != std::string_view::npos)
        return std::nullopt;
    const auto saves = profile / "saves";
    if (!fs::is_directory(fs::symlink_status(saves)))
        return std::nullopt;
    const auto source = saves / fileName;
    const auto before = readBounded(source);
    if (!before || !malformed(*before))
        return std::nullopt;
    const auto root = profile / "quarantined-saves";
    if (fs::create_directory(root))
        fs::permissions(root, fs::perms::owner_all, fs::perm_options::replace);
    struct stat rootStatus = {};
    if (::lstat(root.c_str(), &rootStatus) != 0 || rootStatus.st_uid != ::geteuid() ||
        !fs::is_directory(fs::symlink_status(root)) || (fs::status(root).permissions() & (fs::perms::group_all | fs::perms::others_all)) != fs::perms::none)
        return std::nullopt;
    fs::path transaction;
    for (int index = 0; index < 10000; ++index) {
        const auto candidate = root / fmt::format("save-{:04}", index);
        if (fs::create_directory(candidate)) {
            transaction = candidate;
            break;
        }
    }
    if (transaction.empty())
        return std::nullopt;
    fs::permissions(transaction, fs::perms::owner_all, fs::perm_options::replace);
    const auto destination = transaction / fileName;
    const auto notice = transaction / "notice.json";
    Json metadata = {{"formatVersion", 1}, {"game", "mm8"}, {"file", fileName}, {"byteCount", before->size()},
        {"reason", "The native save envelope or header is malformed."}};
    std::ofstream output(notice, std::ios::binary | std::ios::trunc);
    output << metadata.dump(2) << '\n';
    output.close();
    if (!output)
        return std::nullopt;
    fs::permissions(notice, fs::perms::owner_read | fs::perms::owner_write, fs::perm_options::replace);
    syncPath(notice, false);
    syncPath(transaction, true);
    syncPath(root, true);
    syncPath(profile, true);
    const int pinned = ::open(source.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (pinned < 0)
        return std::nullopt;
    MM_AT_SCOPE_EXIT(::close(pinned));
    struct stat pinnedStatus = {}, endpointStatus = {};
    if (::fstat(pinned, &pinnedStatus) != 0 || !S_ISREG(pinnedStatus.st_mode) || pinnedStatus.st_uid != ::geteuid() ||
        ::lstat(source.c_str(), &endpointStatus) != 0 || !S_ISREG(endpointStatus.st_mode) ||
        pinnedStatus.st_dev != endpointStatus.st_dev || pinnedStatus.st_ino != endpointStatus.st_ino)
        return std::nullopt;
    if (::fchmod(pinned, S_IRUSR | S_IWUSR) != 0 || ::fsync(pinned) != 0)
        throw std::system_error(errno, std::generic_category(), "make retained save private before moving");
    const auto rechecked = readBounded(source);
    if (!rechecked || *rechecked != *before || ::lstat(source.c_str(), &endpointStatus) != 0 ||
        !S_ISREG(endpointStatus.st_mode) || (endpointStatus.st_mode & (S_IRWXG | S_IRWXO)) != 0 ||
        pinnedStatus.st_dev != endpointStatus.st_dev || pinnedStatus.st_ino != endpointStatus.st_ino)
        return std::nullopt;
    fs::rename(source, destination);
    const auto retained = readBounded(destination);
    if (!retained || *retained != *before) {
        if (!fs::exists(source))
            fs::rename(destination, source);
        throw Exception("Save changed while being moved aside. Every file was retained.");
    }
    syncPath(destination, false);
    syncPath(transaction, true);
    syncPath(saves, true);
    return destination;
#endif
}
} // namespace mm8
