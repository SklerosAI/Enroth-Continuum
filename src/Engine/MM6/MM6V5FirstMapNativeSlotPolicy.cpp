#include "MM6V5FirstMapNativeSlotPolicy.h"
#include "MM6SaveThumbnailSection.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <ranges>
#include <set>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "MM6SessionSave.h"
#include "MM6V4SaveFields.h"
#include "MM6V5FirstMapLoadPreflight.h"
#include "MM6V5FullSessionPreflight.h"
#include "MM6V5LiveSaveCapture.h"
#include "MM6V5SaveFields.h"

#include "Engine/AtomicSaveFile.h"

namespace mm6 {
namespace {

void requireNativeRoot(const V5FirstMapNativeRoot &root, GameTitle title,
                       const SaveCandidateValidator &validate) {
    if (title != GameTitle::MM6 || !validate)
        throw std::invalid_argument("MM6 native first-map slot needs its title and validator");
    const auto &path = root.requestedRoot;
    if (!path.is_absolute() || path.empty() ||
        path.lexically_normal() != path ||
        path != root.startupResolvedMm6Root ||
        !std::filesystem::is_directory(std::filesystem::symlink_status(path)) ||
        std::filesystem::canonical(path) != path)
        throw std::invalid_argument("MM6 native first-map write needs exact startup profile root");
    const auto saves = path / "saves";
    const auto status = std::filesystem::symlink_status(saves);
    if (status.type() != std::filesystem::file_type::not_found &&
        (!std::filesystem::is_directory(status) ||
         std::filesystem::canonical(saves) != saves))
        throw std::invalid_argument("MM6 native saves path must be a native directory");
}

void requireNativeRootAndSlot(const V5FirstMapNativeRoot &root,
                              std::string_view slotName, GameTitle title,
                              const SaveCandidateValidator &validate) {
    if (!isMM6SaveSlot(slotName))
        throw std::invalid_argument("MM6 native first-map write needs a slot of the MM6 profile");
    requireNativeRoot(root, title, validate);
}

/**
 * @param bytes                         Bytes of a numbered slot file.
 * @return                              Header of a v7 save on any map or of a v5 save on the first map. Throws for
 *                                      anything else.
 */
SaveHeaderFields numberedSlotHeader(std::span<const std::uint8_t> bytes) {
    if (decodeSaveContainer(bytes).version == SESSION_SAVE_VERSION)
        return decodeSessionSave(bytes, GameTitle::MM6).raw.metadata.header;
    const auto saved = std::make_unique<V5SaveFields>(decodeV5Save(bytes, GameTitle::MM6));
    if (saved->v4.v3.raw.metadata.header.mapFileName != "oute3.odm")
        throw std::runtime_error("MM6 native slot has another HEAD map");
    return saved->v4.v3.raw.metadata.header;
}

void validateNumberedSlot(std::span<const std::uint8_t> bytes,
                          const SaveCandidateValidator &validate) {
    (void) numberedSlotHeader(bytes);
    detail::validateNumberedSlotShell(bytes, validate);
}

constexpr atomic_save::SlotPolicy slotPolicy = {".ec6", 64 * 1024 * 1024, "mm6"};

/**
 * @param path                          Primary or backup file of a slot.
 * @return                              Its bytes, empty bytes for a file over the size limit, nothing for no file.
 */
std::optional<std::vector<std::uint8_t>> slotFile(const std::filesystem::path &path) {
    const auto status = std::filesystem::symlink_status(path);
    if (status.type() == std::filesystem::file_type::not_found)
        return std::nullopt;
    if (!std::filesystem::is_regular_file(status))
        throw std::runtime_error("MM6 save path is not a regular file");
    const std::uintmax_t size = std::filesystem::file_size(path);
    if (size > slotPolicy.maximumBytes)
        return std::vector<std::uint8_t>(); // Fails validation like an empty file. The writer retains it unread.
    std::vector<std::uint8_t> bytes(static_cast<size_t>(size));
    std::ifstream input(path, std::ios::binary);
    if (!input || (size && !input.read(reinterpret_cast<char *>(bytes.data()), bytes.size())) ||
        input.peek() != std::char_traits<char>::eof())
        throw std::runtime_error("cannot read complete MM6 save file");
    return bytes;
}

V5FirstMapSlotState snapshot(const std::filesystem::path &root,
                             std::string_view slotName) {
    const auto saves = root / "saves";
    const auto status = std::filesystem::symlink_status(saves);
    if (status.type() == std::filesystem::file_type::not_found)
        return {};
    if (!std::filesystem::is_directory(status))
        throw std::runtime_error("MM6 saves path is not a native directory");
    return {slotFile(saves / std::string(slotName)), slotFile(saves / (std::string(slotName) + ".bak"))};
}

atomic_save::SaveBytesValidator readable(const SaveCandidateValidator &validate) {
    return [&validate](std::span<const std::uint8_t> bytes) {
        try {
            validateNumberedSlot(bytes, validate);
            return true;
        } catch (const std::system_error &) {
            throw;
        } catch (const std::runtime_error &) {
            return false; // MM6 decoders and validators signal an invalid save with std::runtime_error.
        }
    };
}

/**
 * @param state                         Files of the slot.
 * @param validate                      Full semantic validator for one candidate.
 * @return                              The file the next save keeps as its backup: a valid primary, else a valid
 *                                      backup, else nothing.
 */
std::optional<std::vector<std::uint8_t>> keptBackup(const V5FirstMapSlotState &state,
                                                    const SaveCandidateValidator &validate) {
    const auto check = readable(validate);
    if (state.primary && check(*state.primary))
        return state.primary;
    if (state.backup && check(*state.backup))
        return state.backup;
    return std::nullopt;
}

V5FirstMapSaveOutcome classify(const V5FirstMapSlotState &before,
                               const V5FirstMapSlotState &after,
                               std::span<const std::uint8_t> candidate,
                               bool writerReturned,
                               const SaveCandidateValidator &validate) {
    const bool candidateIsPrimary = after.primary &&
        std::ranges::equal(*after.primary, candidate);
    if (writerReturned && candidateIsPrimary && after.backup == keptBackup(before, validate))
        return V5FirstMapSaveOutcome::Committed;
    if (!writerReturned && after.primary == before.primary)
        return V5FirstMapSaveOutcome::NoNewPrimaryNeedsPreflight;
    return V5FirstMapSaveOutcome::IndeterminateNeedsPreflight;
}

} // namespace

bool isNumberedV5FirstMapSlot(std::string_view slotName) {
    return slotName.size() == 11 && slotName.starts_with("save") && slotName.ends_with(".ec6") &&
           std::ranges::all_of(slotName.substr(4, 3), [](char digit) { return digit >= '0' && digit <= '9'; });
}

bool isMM6SaveSlot(std::string_view slotName) {
    const bool quickSave = slotName.size() == 14 && slotName.starts_with("quicksave") && slotName.ends_with(".ec6") &&
                           slotName[9] >= '0' && slotName[9] <= '9';
    return isNumberedV5FirstMapSlot(slotName) || slotName == AUTOSAVE_SLOT || slotName == CRASH_AUTOSAVE_SLOT || quickSave;
}

V5FirstMapSlotState preflightV5FirstMapNativeWriteSlot(
    const V5FirstMapNativeRoot &root, std::string_view slotName,
    std::span<const std::uint8_t> candidate, GameTitle title,
    const SaveCandidateValidator &validate) {
    requireNativeRootAndSlot(root, slotName, title, validate);
    validateNumberedSlot(candidate, validate);
    auto prior = snapshot(root.requestedRoot, slotName);
    const auto check = readable(validate);
    const bool validPrimary = prior.primary && check(*prior.primary);
    if (!atomic_save::isFixedSaveSlot(slotName) &&
        ((prior.primary && !validPrimary) || (prior.backup && !validPrimary && !check(*prior.backup))))
        throw std::runtime_error("MM6 save slot holds a file that doesn't read as a save");
    return prior;
}

V5FirstMapSaveOutcome writeV5FirstMapNativeCandidateForTest(
    const V5FirstMapNativeRoot &root, std::string_view slotName,
    std::span<const std::uint8_t> candidate, GameTitle title,
    const SaveCandidateValidator &validate, const detail::AtomicSaveFault &fault) {
    return writeNumberedSlotCandidate(root, slotName, candidate, title, validate, fault).outcome;
}

V5FirstMapSlotWrite writeNumberedSlotCandidate(
    const V5FirstMapNativeRoot &root, std::string_view slotName,
    std::span<const std::uint8_t> candidate, GameTitle title,
    const SaveCandidateValidator &validate, const detail::AtomicSaveFault &fault) {
    const bool newSave = slotName.empty();
    V5FirstMapSlotState before;
    if (newSave) {
        requireNativeRoot(root, title, validate);
        validateNumberedSlot(candidate, validate);
    } else {
        before = preflightV5FirstMapNativeWriteSlot(root, slotName, candidate, title, validate);
    }
    std::optional<atomic_save::SaveWriteReceipt> receipt;
    bool commitUncertain = false;
    try {
        receipt = newSave ? atomic_save::writeNewAtomicSaveSlot(root.requestedRoot, candidate, slotPolicy, readable(validate), fault)
                          : atomic_save::writeAtomicSaveSlot(root.requestedRoot, slotName, candidate, slotPolicy, readable(validate), fault);
    } catch (const atomic_save::CommitUncertain &) {
        commitUncertain = true;
    } catch (...) {
        // A failed directory sync can leave a new readable but unconfirmed
        // primary. Never turn this into a successful result.
    }
    V5FirstMapSlotWrite result{std::string(slotName)};
    try {
        if (receipt) { // Another game can write the slot as soon as the writer releases the lock.
            result.slotName = std::move(receipt->slotName);
            result.outcome = classify({std::move(receipt->before.primary), std::move(receipt->before.backup)},
                                      {std::move(receipt->after.primary), std::move(receipt->after.backup)}, candidate, true, validate);
        } else if (newSave) { // The writer renames a new slot's primary last, and throws CommitUncertain after it.
            result.outcome = commitUncertain ? V5FirstMapSaveOutcome::IndeterminateNeedsPreflight
                                             : V5FirstMapSaveOutcome::NoNewPrimaryNeedsPreflight;
        } else {
            result.outcome = classify(before, snapshot(root.requestedRoot, slotName), candidate, false, validate);
        }
    } catch (...) {
        result.outcome = V5FirstMapSaveOutcome::IndeterminateNeedsPreflight;
    }
    return result;
}

V5FirstMapSaveAttempt writeV5FirstMapNativeLiveSave(
    const V5FirstMapNativeRoot &root, std::string_view slotName,
    std::span<const std::uint8_t> sourceV4, std::string_view displayName, V5FirstMapCaptureBoundary boundary,
    GameTitle title, const SaveCandidateValidator &validate, const detail::AtomicSaveFault &fault,
    const SaveThumbnailCapture &captureThumbnail) {
    if (slotName.empty())
        requireNativeRoot(root, title, validate);
    else
        requireNativeRootAndSlot(root, slotName, title, validate);
    const auto source = std::unique_ptr<V4SaveFields>(new V4SaveFields(decodeV4Save(sourceV4, title)));
    source->v3.raw.metadata.header.displayName = displayName;
    auto candidate = captureV5FirstMapLiveSession(encodeV4Save(*source, title), boundary);
    if (captureThumbnail)
        candidate = withSaveThumbnail(candidate, captureThumbnail(), title);
    V5FirstMapSlotWrite written = writeNumberedSlotCandidate(root, slotName, candidate, title, validate, fault);
    return {std::move(candidate), written.outcome, std::move(written.slotName)};
}

std::vector<SaveSlotInfo> listV5FirstMapNativeSlots(
    const V5FirstMapNativeRoot &root, GameTitle title,
    const SaveCandidateValidator &validate) {
    requireNativeRoot(root, title, validate);
    const auto saves = root.requestedRoot / "saves";
    if (!std::filesystem::exists(std::filesystem::symlink_status(saves)))
        return {};
    std::set<std::string> names;
    for (const auto &entry : std::filesystem::directory_iterator(saves)) {
        std::string name = entry.path().filename().string();
        if (name.ends_with(".bak"))
            name.resize(name.size() - 4);
        if (isMM6SaveSlot(name))
            names.insert(std::move(name));
    }
    std::vector<SaveSlotInfo> result;
    for (const std::string &name : names) {
        try {
            const auto candidate = atomic_save::preflightSaveSlot(root.requestedRoot, name, slotPolicy, readable(validate));
            if (!candidate)
                continue;
            result.push_back({name, numberedSlotHeader(candidate->bytes), candidate->fromBackup,
                              decodeSaveThumbnailSection(decodeSaveContainer(candidate->bytes), title)});
        } catch (const std::exception &) { // A loadable save can still have an invalid thumbnail.
        }
    }
    return result;
}

std::vector<std::uint8_t> readV5FirstMapNativeLoadSlot(
    const V5FirstMapNativeRoot &root, std::string_view slotName,
    GameTitle title, const SaveCandidateValidator &validate) {
    requireNativeRootAndSlot(root, slotName, title, validate);
    auto candidate = atomic_save::preflightSaveSlot(root.requestedRoot, slotName, slotPolicy, readable(validate));
    if (!candidate)
        throw std::runtime_error("MM6 native first-map slot is empty");
    return std::move(candidate->bytes);
}

} // namespace mm6
