#include "MM6FirstMapManualSave.h"

#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "Engine/Engine.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Party.h"
#include "Engine/TurnEngine/TurnEngine.h"

#include "GUI/UI/UIRest.h"

#include "Library/Logger/Logger.h"

#include "MM6MapTransition.h"
#include "MM6SessionSave.h"
#include "MM6SaveThumbnailSection.h"
#include "MM6V4SaveFields.h"
#include "MM6V5FirstMapLoadAttempt.h"
#include "MM6V5FirstMapLoadPreflight.h"
#include "MM6V5FullSessionPreflight.h"
#include "MM6V5FirstMapNativeSlotPolicy.h"

namespace mm6 {

static std::optional<std::filesystem::path> startupRoot;
static std::optional<std::filesystem::path> testRoot;
static std::optional<std::vector<std::uint8_t>> armedSourceV4;
static std::unique_ptr<RawSaveFields> sessionTemplate;
static detail::AtomicSaveFault testFault;

static const std::optional<std::filesystem::path> &profileRoot() {
    return testRoot ? testRoot : startupRoot;
}

static bool isSessionSave(std::span<const std::uint8_t> bytes) {
    return decodeSaveContainer(bytes).version == SESSION_SAVE_VERSION;
}

static SaveCandidateValidator numberedSlotValidator() {
    return [](std::span<const std::uint8_t> bytes) {
        if (isSessionSave(bytes)) {
            (void) stageSessionSave(bytes, GameTitle::MM6);
        } else {
            (void) stageV5FirstMapLoadPreflight(bytes, GameTitle::MM6);
        }
    };
}

static ManualSaveOutcome manualSaveOutcome(V5FirstMapSaveOutcome outcome) {
    switch (outcome) {
    case V5FirstMapSaveOutcome::Committed:
        return MANUAL_SAVE_COMMITTED;
    case V5FirstMapSaveOutcome::NoNewPrimaryNeedsPreflight:
        return MANUAL_SAVE_NOT_WRITTEN;
    case V5FirstMapSaveOutcome::IndeterminateNeedsPreflight:
        return MANUAL_SAVE_UNCONFIRMED;
    }
    return MANUAL_SAVE_UNCONFIRMED;
}

static std::string firstFreeSlot(const std::filesystem::path &root) {
    for (int i = 0; i < 1000; i++) {
        std::string name = fmt::format("save{:03}.ec6", i);
        const auto primary = std::filesystem::symlink_status(root / "saves" / name);
        const auto backup = std::filesystem::symlink_status(root / "saves" / (name + ".bak"));
        if (!std::filesystem::exists(primary) && !std::filesystem::exists(backup))
            return name;
    }
    throw std::runtime_error("MM6 profile has no free numbered save slot");
}

void setStartupNativeProfileRoot(bool ramFsUserData, const std::filesystem::path &userPath) {
    if (ramFsUserData) {
        startupRoot.reset();
    } else {
        startupRoot = std::filesystem::weakly_canonical(std::filesystem::absolute(userPath));
    }
}

void armFirstMapManualSave(std::span<const std::uint8_t> sourceV4, GameTitle title) {
    const auto source = std::unique_ptr<V4SaveFields>(new V4SaveFields(decodeV4Save(sourceV4, title)));
    if (title != GameTitle::MM6 || source->v3.raw.metadata.header.mapFileName != "oute3.odm" ||
        source->eventRuntime.maps.size() != 1 || source->eventRuntime.maps[0].mapName != "oute3.odm")
        throw std::runtime_error("MM6 manual save anchor is not a first-map v4 source");
    armedSourceV4.emplace(sourceV4.begin(), sourceV4.end());
    sessionTemplate = std::make_unique<RawSaveFields>(source->v3.raw);
}

void leaveFirstMapManualSave() {
    armedSourceV4.reset();
}

void disarmFirstMapManualSave() {
    armedSourceV4.reset();
    sessionTemplate.reset();
    clearSessionReplay();
}

bool isFirstMapManualSaveArmed() {
    return armedSourceV4.has_value();
}

bool isManualSaveArmed() {
    return sessionTemplate != nullptr;
}

static std::vector<std::uint8_t> captureThumbnailPixels() {
    try {
        const RgbaImage image = render->MakeViewportScreenshot(SAVE_THUMBNAIL_WIDTH, SAVE_THUMBNAIL_HEIGHT);
        if (image.width() != SAVE_THUMBNAIL_WIDTH || image.height() != SAVE_THUMBNAIL_HEIGHT)
            return {};
        std::vector<std::uint8_t> pixels;
        pixels.reserve(SAVE_THUMBNAIL_BYTES);
        for (Color color : image.pixels()) {
            pixels.push_back(color.r);
            pixels.push_back(color.g);
            pixels.push_back(color.b);
            pixels.push_back(color.a);
        }
        return pixels;
    } catch (const std::exception &error) {
        MM_WARNING("MM6 preview capture failed: {}", error.what());
        return {};
    }
}

static FirstMapManualSaveResult saveSlot(std::string_view fileName, std::string_view displayName,
                                         V5FirstMapCaptureBoundary boundary) {
    FirstMapManualSaveResult result;
    try {
        const auto &root = profileRoot();
        if (!engine || engine->gameTitle() != GameTitle::MM6 || !sessionTemplate || !root)
            throw std::runtime_error("MM6 manual save has no armed session or profile root");
        result.fileName = fileName.empty() ? firstFreeSlot(*root) : std::string(fileName);
        if (armedSourceV4 && pParty->pPickedItem.itemId == ITEM_NULL) { // A v5 load admits only an empty cursor.
            try {
                result.outcome = manualSaveOutcome(writeV5FirstMapNativeLiveSave({*root, *root}, result.fileName, *armedSourceV4, displayName,
                                                                                 boundary, GameTitle::MM6, numberedSlotValidator(), testFault, captureThumbnailPixels).outcome);
                return result;
            } catch (const std::exception &e) {
                // A v5 save holds the first map's ground items and actors in their native slots, an emptied or added
                // slot doesn't fit.
                MM_INFO("MM6 save to '{}' falls back to a v7 save, the v5 capture refused: {}", result.fileName, e.what());
            }
        }
        const std::vector<std::uint8_t> gameplay = captureSessionSave(*sessionTemplate, displayName, GameTitle::MM6);
        const std::vector<std::uint8_t> candidate = withSaveThumbnail(gameplay, captureThumbnailPixels(), GameTitle::MM6);
        result.outcome = manualSaveOutcome(writeNumberedSlotCandidate({*root, *root}, result.fileName, candidate, GameTitle::MM6,
                                                                      numberedSlotValidator(), testFault));
    } catch (const std::exception &e) {
        MM_WARNING("MM6 save to '{}' refused before writing: {}", fileName, e.what());
        result.outcome = MANUAL_SAVE_REFUSED;
    }
    return result;
}

FirstMapManualSaveResult saveFirstMapManualSlot(std::string_view fileName, std::string_view displayName) {
    return saveSlot(fileName, displayName, V5FirstMapCaptureBoundary::PausedSaveMenu);
}

FirstMapManualSaveResult saveSessionSlot(std::string_view fileName, std::string_view displayName,
                                         V5FirstMapCaptureBoundary boundary) {
    if (fileName.empty()) {
        MM_WARNING("MM6 save refused, it names no slot");
        return {};
    }
    return saveSlot(fileName, displayName, boundary);
}

std::vector<SaveSlotInfo> listFirstMapManualSlots() {
    const auto &root = profileRoot();
    if (!root)
        return {};
    try {
        return listV5FirstMapNativeSlots({*root, *root}, GameTitle::MM6, numberedSlotValidator());
    } catch (const std::exception &e) {
        MM_WARNING("MM6 save list refused: {}", e.what());
        return {};
    }
}

std::vector<std::uint8_t> readFirstMapManualSlot(std::string_view fileName) {
    const auto &root = profileRoot();
    if (!root)
        throw std::runtime_error("MM6 save load has no profile root");
    return readV5FirstMapNativeLoadSlot({*root, *root}, fileName, GameTitle::MM6, numberedSlotValidator());
}

bool mayLoadFirstMapManualSlot(std::string_view fileName) {
    return hasManualSaveProfile() && isMM6SaveSlot(fileName);
}

bool hasManualSaveProfile() {
    return profileRoot().has_value();
}

namespace {
struct StagedSlot {
    std::unique_ptr<StagedSessionSave> session; // A v7 slot.
    std::unique_ptr<V5FirstMapLoadAttempt> firstMap; // A first-map v5 slot.
};
} // namespace

static StagedSlot stageSlot(std::string_view fileName) {
    if (!engine || engine->gameTitle() != GameTitle::MM6 || engine->_mm6FirstMapLoadAttempt)
        throw std::runtime_error("MM6 slot load needs an MM6 session without a load in flight");
    const std::vector<std::uint8_t> bytes = readFirstMapManualSlot(fileName);
    StagedSlot result;
    if (isSessionSave(bytes)) {
        result.session = stageSessionSave(bytes, GameTitle::MM6);
    } else {
        result.firstMap = V5FirstMapLoadAttempt::fromNativeSlot(bytes, fileName, GameTitle::MM6);
    }
    return result;
}

static void publishSlot(StagedSlot staged, std::string_view fileName) {
    if (staged.session) {
        auto savedTemplate = std::make_unique<RawSaveFields>(staged.session->represented.raw.saved);
        publishSessionSave(staged.session.get(), GameTitle::MM6);
        sessionTemplate = std::move(savedTemplate);
    } else {
        engine->_mm6FirstMapLoadAttempt = std::move(staged.firstMap);
        engine->_mm6FirstMapLoadAttempt->publishOwners(GameTitle::MM6);
    }
    engine->_lastLoadedSaveFileName = fileName;
}

void loadFirstMapManualSlot(std::string_view fileName) {
    try {
        publishSlot(stageSlot(fileName), fileName);
    } catch (const std::exception &e) {
        MM_ERROR("MM6 slot '{}' was not loaded: {}", fileName, e.what());
        throw;
    }
}

bool loadSlotOverSession(std::string_view fileName) {
    StagedSlot staged;
    try {
        staged = stageSlot(fileName);
    } catch (const std::exception &e) {
        MM_WARNING("MM6 slot '{}' was not loaded, the game goes on: {}", fileName, e.what());
        return false;
    }
    if (pParty->bTurnBasedModeOn) {
        pTurnEngine->End(false);
        pParty->bTurnBasedModeOn = false;
    }
    remainingRestTime = Duration();
    currentRestType = REST_NONE;
    forgetParkedMaps();
    disarmFirstMapManualSave();
    try {
        publishSlot(std::move(staged), fileName);
    } catch (const std::exception &e) {
        MM_ERROR("MM6 slot '{}' was not loaded: {}", fileName, e.what());
        throw;
    }
    return true;
}

void testing::setNativeProfileRootForTest(std::optional<std::filesystem::path> root) {
    if (root) {
        const auto tempRoot = std::filesystem::canonical(std::filesystem::temp_directory_path());
        if (!root->is_absolute() || std::filesystem::canonical(*root) != *root ||
            root->parent_path() != tempRoot || !root->filename().string().starts_with("mm6-restart-") ||
            (std::filesystem::status(*root).permissions() &
             (std::filesystem::perms::group_all | std::filesystem::perms::others_all)) != std::filesystem::perms::none)
            throw std::invalid_argument("MM6 test profile root must be an owner-only mm6-restart-* temp directory");
    }
    testRoot = std::move(root);
}

void testing::setManualSaveFaultForTest(::mm6::detail::AtomicSaveFault fault) {
    testFault = std::move(fault);
}

} // namespace mm6
