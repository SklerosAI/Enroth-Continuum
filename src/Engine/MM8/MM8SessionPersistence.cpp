#include "MM8SessionPersistence.h"

#include <cassert>
#include <exception>
#include <algorithm>
#include <memory>
#include <utility>
#include <set>
#include <vector>
#include <optional>
#include <string>

#include "Arcomage/Arcomage.h"
#include "Engine/AttackList.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Localization.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/Graphics/MM8AppearanceGraphics.h"
#include "Engine/MM8/MM8SessionCompatibility.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionPack.h"
#include "Engine/MM8/MM8CustomRecruits.h"
#include "Engine/MM8/MM8RosterAdmission.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8EnhancedMinotaurAdoption.h"
#include "Engine/MM8/MM8SessionRestore.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/Party.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8SaveThumbnail.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Spells/CastSpellInfo.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Timer.h"
#include "Engine/TurnEngine/TurnEngine.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIRest.h"
#include "GUI/UI/UIMainMenu.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UIStatusBar.h"
#include "Library/Logger/Logger.h"
#include "Library/Random/MersenneTwisterRandomEngine.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"

struct PendingMM8RosterAdmission {
    const Party *party;
    const MM8SessionResources *resources;
    uint64_t generation;
    int token;
    const GUIWindow *sourceInn;
    bool handedOff = false;
    std::vector<std::string> ids;
};
static std::unique_ptr<PendingMM8RosterAdmission> rosterAdmission;
static uint32_t rosterAdmissionSerial = 0;

int mm8::beginRosterAdmissionCheckpoint(std::span<const std::string> requestedInstanceIds) {
    if (!engine || engine->gameTitle() != GameTitle::MM8 || !engine->_mm8SessionResources || !pParty ||
        current_screen_type != SCREEN_HOUSE || requestedInstanceIds.empty())
        throw Exception("Choose configured recruits from the MM8 Adventurer's Inn");
    if (!startupSessionProfile())
        throw Exception("Adding recruits requires a save-enabled MM8 profile; the preview keeps existing bodies unchanged");
    if (!retainMM8SessionPacket(*pParty))
        throw Exception("Save this campaign before adding newly configured recruits");
    const auto &resources = engine->_mm8SessionResources->view();
    if (!resources.customRecruits)
        throw Exception("This campaign has no configured recruit provider");
    (void)mm8RecruitAdmissionYear(pParty->playing_time);
    std::set<std::string> ids;
    for (const auto &id : requestedInstanceIds) {
        if (!ids.insert(id).second || pParty->pCharacters.mm8RosterForInstance(id) ||
            std::ranges::find(resources.customRecruits->instances(), id, &CustomRecruitInstance::instanceId) == resources.customRecruits->instances().end())
            throw Exception("Choose distinct configured instances that are not already in this campaign");
    }
    rosterAdmissionSerial = (rosterAdmissionSerial + 1) & 0x7fffffff;
    if (!rosterAdmissionSerial)
        ++rosterAdmissionSerial;
    const int token = static_cast<int>(rosterAdmissionSerial);
    auto next = std::make_unique<PendingMM8RosterAdmission>(pParty, &resources, mm8SessionBackingGeneration(), token, window_SpeakInHouse.get(), false,
        std::vector<std::string>(ids.begin(), ids.end()));
    rosterAdmission = std::move(next);
    return token;
}

int mm8::rosterAdmissionCheckpointToken() noexcept {
    if (!rosterAdmission || !engine || engine->gameTitle() != GameTitle::MM8 || !engine->_mm8SessionResources ||
        rosterAdmission->party != pParty || rosterAdmission->generation != mm8SessionBackingGeneration() ||
        rosterAdmission->resources != &engine->_mm8SessionResources->view() ||
        (!rosterAdmission->handedOff && (current_screen_type != SCREEN_HOUSE || rosterAdmission->sourceInn != window_SpeakInHouse.get())))
        return 0;
    return rosterAdmission->token;
}

bool mm8::takeRosterAdmissionCheckpointHandoff(int token) noexcept {
    if (!token || token != rosterAdmissionCheckpointToken() || rosterAdmission->handedOff)
        return false;
    rosterAdmission->handedOff = true;
    rosterAdmission->sourceInn = nullptr;
    return true;
}

void mm8::cancelRosterAdmissionFromInn(const GUIWindow *inn) noexcept {
    if (rosterAdmission && !rosterAdmission->handedOff && rosterAdmission->sourceInn == inn)
        rosterAdmission.reset();
}

size_t mm8::pendingRosterAdmissionCount() noexcept {
    return rosterAdmissionCheckpointToken() ? rosterAdmission->ids.size() : 0;
}

void mm8::cancelRosterAdmissionCheckpoint() noexcept {
    rosterAdmission.reset();
}

/**
 * A save refused by game policy rather than by an unsettled engine. Its message is shown to the player as is.
 */
class SessionSaveRefusal : public Exception {
 public:
    explicit SessionSaveRefusal(std::string_view reason) : Exception("{}", reason) {}
};

static void requireSessionBoundary(mm8::SessionSaveBoundary boundary) {
    if (!engine || engine->gameTitle() != GameTitle::MM8 || !engine->_mm8SessionResources || engine->_mm8SessionRestore ||
        engine->config->debug.NoActors.value() || engine->config->debug.NoDecorations.value() ||
        !pParty || !gameTimer || !pPartyActionQueue || !pTurnEngine || !engine->_messageQueue ||
        engine->_currentLoadedMapId == MAP_INVALID || engine->_pendingTransition ||
        (uCurrentlyLoadedLevelType != LEVEL_INDOOR && uCurrentlyLoadedLevelType != LEVEL_OUTDOOR))
        throw Exception("MM8 save requires a settled loaded world");
    if (isCurrentMapArena())
        throw SessionSaveRefusal(localization->str(LSTR_NO_SAVING_IN_THE_ARENA));
    if (pParty->bTurnBasedModeOn || gameTimer->isTurnBased() || pTurnEngine->turn_stage != TE_NONE ||
        !pTurnEngine->pQueue.empty() || (pTurnEngine->flags & TE_HAVE_PENDING_ACTIONS))
        throw SessionSaveRefusal(mm8::turnBasedSaveRefusal);
    if (CastSpellInfoHelpers::hasPendingSpellCastForSave() || pGUIWindow_CastTargetedSpell ||
        IsEnchantingInProgress || enchantingActiveCharacter != -1 || AfterEnchClickEventId != UIMSG_0 ||
        engine->_messageQueue->hasPendingForSave() ||
        currentRestType != REST_NONE || remainingRestTime != 0_ticks || !attackList.empty() ||
        (pArcomageGame && pArcomageGame->_gameInProgress))
        throw SessionSaveRefusal(mm8::unfinishedActionSaveRefusal);
    if (boundary == mm8::SessionSaveBoundary::QuickInput || boundary == mm8::SessionSaveBoundary::Crash) {
        if (gameTimer->isPaused() || current_screen_type != SCREEN_GAME || pDialogueWindow || pGUIWindow_CurrentChest || pGUIWindow_CurrentMenu)
            throw Exception("MM8 quick save requires settled game input");
    } else if (boundary == mm8::SessionSaveBoundary::PausedSaveMenu) {
        if (!gameTimer->isPaused() || current_screen_type != SCREEN_SAVEGAME || !pGUIWindow_CurrentMenu ||
            pGUIWindow_CurrentMenu->eWindowType != WINDOW_SAVE || pGUIWindow_CurrentMenu->keyboard_input_status != WINDOW_INPUT_NONE)
            throw Exception("MM8 manual save requires the idle Save menu");
    } else if (boundary != mm8::SessionSaveBoundary::BeforeTransition) {
        throw Exception("Unknown MM8 save boundary");
    }
}

static const MM8SessionResources *standbySessionResources();

bool mm8::saveSession(std::string_view slot, std::string_view title, SessionSaveBoundary boundary) {
    const bool admission = static_cast<bool>(rosterAdmission);
    std::string admissionQuarantineMessage;
    try {
        if (admission)
            admissionQuarantineMessage = "Recruit checkpoint is unconfirmed. Reload the selected save before continuing; it may already contain the new recruits.";
        const auto profile = startupSessionProfile();
        if (!profile)
            throw Exception("MM8 saving requires an isolated native session profile");
        requireSessionBoundary(boundary);
        const auto &resources = engine->_mm8SessionResources->view();
        validateMM8AppearanceParty(*pParty, resources);
        validateEnhancedMinotaurEquipment(*pParty, resources.inventory);
        // Redraw only the departing/current world viewport, never the Save-menu overlay or a stale presented frame.
        // The same explicit image follows both ordinary saves and the recruit-admission checkpoint branch.
        const Blob thumbnail = encodeMM8SaveThumbnail(engine->config->gameplay.FixMM8SaveScreenshots.value()
            ? cropMM8SaveThumbnail(render->MakeViewportScreenshot(pViewport.w, pViewport.h))
            : render->MakeViewportScreenshot(MM8_SAVE_THUMBNAIL_SIZE.w, MM8_SAVE_THUMBNAIL_SIZE.h));
        const auto rng = application->component<EngineRandomComponent>()->captureGameplayState();
        const auto maps = captureMM8MapDeltas(pParty->GetPlayingTime());
        const auto &mapName = pMapTable->pInfos[engine->_currentLoadedMapId].fileName;
        const auto dates = snapshotMM8DateSchedule();
        const MM8FreshSessionSource source{*pParty, *gameTimer, *pActiveOverlayList, *pNPCStats, rng, maps,
            engine->_globalEventMap, engine->_localEventMap, mapName, title, dates, &thumbnail};
        if (admission) {
            if (boundary != SessionSaveBoundary::PausedSaveMenu || !rosterAdmissionCheckpointToken() || !rosterAdmission->handedOff)
                throw Exception("The recruit admission checkpoint was canceled or changed");
            auto plan = prepareMM8RosterAdmission(source, resources, rosterAdmission->ids);
            std::optional<std::string> selection = plan.writeAndPublish(*pParty, source, resources, *profile, slot, {},
                                                                        standbySessionResources);
            if (!selection) {
                cancelRosterAdmissionCheckpoint();
                abandonSessionRestore(true);
                GUIWindow_MainMenu::queueRefusal(std::move(admissionQuarantineMessage));
                return false;
            }
            cancelRosterAdmissionCheckpoint();
            engine->_mm8SaveMenuSelections = {};
            engine->_lastLoadedSaveFileName.swap(*selection);
            return true;
        }
        const auto retained = retainMM8SessionPacket(*pParty);
        const auto packet = retained ? captureMM8RetainedSession(source, resources, *retained) : captureMM8FreshSession(source, resources);
        Blob bytes;
        serialize(packet, &bytes);
        const MM8StagedSession staged(bytes, resources);
        MM8SessionBackingCommit receipt(*pParty, staged);
        std::string selection;
        try {
            selection = writeSessionFile(GameTitle::MM8, *profile, slot,
                std::span(reinterpret_cast<const uint8_t *>(bytes.data()), bytes.size()), resources, {}, standbySessionResources);
        } catch (const SessionCompatibilityError &error) {
            // The new bytes were staged above, so the refusal comes from the slot's existing primary or backup.
            MM_WARNING("MM8 save slot '{}' holds a save these resources refuse: {}", slot, error.what());
            throw SessionSaveRefusal(incompatibleSlotSaveRefusal);
        }
        if (!receipt.commit())
            throw Exception("MM8 save bytes were written but the live session changed before receipt publication");
        if (boundary != SessionSaveBoundary::BeforeTransition && boundary != SessionSaveBoundary::Crash) {
            engine->_mm8SaveMenuSelections = {};
            engine->_lastLoadedSaveFileName.swap(selection);
        }
        return true;
    } catch (const atomic_save::CommitUncertain &error) {
        if (admission) {
            cancelRosterAdmissionCheckpoint();
            clearMM8SessionBacking();
            abandonSessionRestore(true);
            GUIWindow_MainMenu::queueRefusal(std::move(admissionQuarantineMessage));
        } else if (engine && engine->_statusBar) {
            engine->_statusBar->setEvent("MM8 save could not be confirmed.");
        }
        MM_WARNING("MM8 checkpoint durability is unconfirmed: {}", error.what());
        return false;
    } catch (const std::exception &error) {
        MM_WARNING("MM8 save refused: {}", error.what());
        const auto *policy = dynamic_cast<const SessionSaveRefusal *>(&error);
        if (engine && engine->_statusBar) {
            if (admission)
                engine->_statusBar->setEvent("Recruits were not added; the checkpoint could not be saved.");
            else
                engine->_statusBar->setEvent(policy ? std::string_view(policy->what()) : "MM8 save could not be confirmed.");
        }
        return false;
    }
}

static const MM8SessionResourceBundle *dragoonSessionResources() {
    if (!engine->_mm8StandbySessionResources) {
        try {
            engine->_mm8StandbySessionResources = engine->loadMM8SessionResources(mm8::DRAGOON_PROVIDER_INCLUDED);
        } catch (const Exception &error) {
            MM_WARNING("MM8 resources with the Dragoon class could not be built: {}", error.what());
            return nullptr;
        }
    }
    return engine->_mm8StandbySessionResources.get();
}

/**
 * @return                              Resources an existing save in a slot may load with when the live ones refuse
 *                                      it, the Dragoon class's while the Dragoon option is off. Null otherwise.
 */
static const MM8SessionResources *standbySessionResources() {
    if (mm8::mods::dragoonClassEnabled(GameTitle::MM8))
        return nullptr;
    const auto *dragoon = dragoonSessionResources();
    return dragoon ? &dragoon->view() : nullptr;
}

static void adoptDragoonClass() {
    assert(engine->_mm8StandbySessionResources);
    std::swap(engine->_mm8SessionResources, engine->_mm8StandbySessionResources);
    mm8::mods::setDragoonClassAdopted(true);
    MM_INFO("The selected MM8 save needs the Dragoon class. The Dragoon option is on until the game exits.");
}

static void retractDragoonClass() {
    std::swap(engine->_mm8SessionResources, engine->_mm8StandbySessionResources);
    mm8::mods::setDragoonClassAdopted(false);
}

std::optional<mm8::SessionSlotCandidate> mm8::readSessionSlot(const std::filesystem::path &profile, std::string_view slot) {
    std::optional<GameplayRandomState> originalRng;
    if (slot.ends_with(".dod") && engine->config->gameplay.FixMM8OriginalSaveImport.value()) {
        originalRng.emplace();
        originalRng->type = application->component<EngineRandomComponent>()->type();
        if (originalRng->type == RANDOM_ENGINE_MERSENNE_TWISTER)
            originalRng->mtState = MersenneTwisterRandomEngine().stateText();
    }
    const auto *rng = originalRng ? &*originalRng : nullptr;
    try {
        auto file = readSessionFile(GameTitle::MM8, profile, slot, engine->_mm8SessionResources->view(), {}, rng);
        if (!file)
            return std::nullopt;
        return SessionSlotCandidate{std::move(*file)};
    } catch (const SessionCompatibilityError &) {
        const auto *dragoon = mods::dragoonClassEnabled(GameTitle::MM8) ? nullptr : dragoonSessionResources();
        if (!dragoon)
            throw;
        try {
            if (auto file = readSessionFile(GameTitle::MM8, profile, slot, dragoon->view(), {}, rng))
                return SessionSlotCandidate{std::move(*file), true};
        } catch (const Exception &) {
            // The live resources' refusal is reported instead.
        }
        throw;
    }
}

bool mm8::loadSession(std::string_view slot) {
    bool adoptedDragoon = false;
    try {
        const auto profile = startupSessionProfile();
        if (!engine || engine->gameTitle() != GameTitle::MM8 || !engine->_mm8SessionResources || !profile)
            throw Exception("MM8 loading requires an isolated native session profile and matching resources");
        const auto candidate = readSessionSlot(*profile, slot);
        if (!candidate)
            throw Exception("MM8 save slot does not exist");
        if (candidate->needsDragoonClass) {
            adoptDragoonClass();
            adoptedDragoon = true;
        }
        const auto &resources = engine->_mm8SessionResources->view();
        validateMM8AppearanceParty(candidate->file.session->party(), resources);
        Blob bytes;
        serialize(candidate->file.session->originalPacket(), &bytes);
        beginSessionRestore(bytes, resources, slot);
        if (std::exchange(adoptedDragoon, false))
            engine->_mm8SessionRestore->setAbandonRollback(retractDragoonClass); // World building and completion come after this returns.
        return true;
    } catch (const std::exception &error) {
        if (engine && engine->_mm8SessionRestore)
            abandonSessionRestore();
        if (adoptedDragoon)
            retractDragoonClass();
        MM_WARNING("MM8 load refused: {}", error.what());
        if (engine && engine->_statusBar)
            engine->_statusBar->setEvent("MM8 save could not be loaded.");
        return false;
    }
}
