#include "MM8SaveLoadMenu.h"

#include <algorithm>
#include <exception>
#include <filesystem>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/CrashAutosave.h"
#include "Engine/Localization.h"
#include "Engine/Graphics/Image.h"
#include "Engine/MM8/MM8SessionCompatibility.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SaveQuarantine.h"
#include "Engine/MM8/MM8SessionPersistence.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/MM8SaveEnvelope.h"
#include "Engine/Snapshots/MM8SessionHeader.h"
#include "Engine/Snapshots/MM8SaveThumbnail.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "Engine/Timer.h"
#include "Engine/Tables/MapTable.h"
#include "GUI/UI/UIStatusBar.h"
#include "Library/Logger/Logger.h"
#include "Utility/Memory/Blob.h"
#include "Utility/String/Ascii.h"

#include "Utility/AcceptanceRed.h"

bool isMM8LoadOnlySaveSlot(std::string_view name) {
    return (!acceptanceRed("original-overwrite") && name.ends_with(".dod")) || ascii::noCaseEquals(name, "autosave.mm8") || ascii::noCaseStartsWith(name, "quicksave");
}

static SaveGameHeader slotHeader(const MM8SessionHeader &header) {
    return {std::string(header.title()), std::string(header.mapName()), Time::fromTicks(header.playingTimeTicks())};
}

/**
 * @param directory                     The profile's save folder.
 * @param name                          Slot file name.
 * @return                              Header of the file a refused slot was read from, the primary or else its
 *                                      backup. Nothing when neither has a readable header.
 */
static std::optional<MM8SessionHeader> refusedSlotHeader(const std::filesystem::path &directory, std::string_view name) {
    for (const auto &path : {directory / name, directory / fmt::format("{}.bak", name)}) {
        std::error_code error;
        if (!std::filesystem::is_regular_file(std::filesystem::symlink_status(path, error)))
            continue;
        try {
            const Blob bytes = Blob::fromFile(path.string());
            MM8SaveEnvelope envelope;
            deserialize(bytes, &envelope);
            MM8SessionHeader header;
            deserialize(envelope.read("header.bin"), &header);
            return header;
        } catch (const std::exception &error) {
            MM_DEBUG("MM8 save menu could not read the header of '{}': {}", path.string(), error.what());
            return std::nullopt;
        }
    }
    return std::nullopt;
}

static void retainMalformedSlot(const std::filesystem::path &profile, std::string_view name) {
    for (const std::string &file : {std::string(name), fmt::format("{}.bak", name)}) {
        try {
            if (auto retained = mm8::quarantineMalformedSave(profile, file))
                MM_WARNING("Retained malformed save at '{}'", retained->string());
        } catch (const std::exception &error) {
            MM_WARNING("Could not move save aside without confirmation: {}", error.what());
        }
    }
}

std::vector<SavegameSlot> mm8LoadMenuSlots(bool quarantineDamaged) {
    std::vector<SavegameSlot> slots;
    const auto profile = mm8::startupSessionProfile();
    if (!profile || !engine->_mm8SessionResources)
        return slots;
    const auto directory = *profile / "saves";
    std::error_code error;
    if (!std::filesystem::is_directory(std::filesystem::symlink_status(directory, error)))
        return slots;
    std::set<std::string> names;
    std::filesystem::directory_iterator entry(directory, error);
    for (; !error && entry != std::filesystem::directory_iterator(); entry.increment(error)) {
        if (!std::filesystem::is_regular_file(entry->symlink_status(error)))
            continue;
        std::string name = entry->path().filename().string();
        if (name.ends_with(".mm8.bak"))
            name.resize(name.size() - 4);
        if (name.ends_with(".mm8") || (name.ends_with(".dod") && engine->config->gameplay.FixMM8OriginalSaveImport.value()))
            names.insert(std::move(name));
    }
    if (error) {
        MM_WARNING("MM8 save menu could not list '{}': {}", directory.string(), error.message());
        return slots;
    }
    for (const auto &name : names) {
        SavegameSlot slot;
        slot.fileName = name;
        try {
            const auto candidate = mm8::readSessionSlot(*profile, name);
            if (!candidate)
                continue;
            if ((!name.ends_with(".dod") || acceptanceRed("original-quarantine")) && quarantineDamaged && engine->config->gameplay.FixMM8QuarantineDamagedSaves.value() && candidate->file.fromBackup)
                retainMalformedSlot(*profile, name);
            const auto &header = candidate->file.session->header();
            if (pMapTable->GetMapInfo(header.mapName()) == MAP_INVALID)
                continue; // A raw archived map without a current runtime definition cannot be shown or loaded.
            slot.header = slotHeader(header);
            const auto &packet = candidate->file.session->originalPacket();
            if (std::ranges::any_of(packet.entries(), [](const auto &entry) {
                    return ascii::noCaseEquals(entry.name, MM8_SAVE_THUMBNAIL_ENTRY);
                })) {
                try {
                    slot.thumbnail = GraphicsImage::Create(decodeMM8SaveThumbnail(packet.read(MM8_SAVE_THUMBNAIL_ENTRY)));
                } catch (const std::exception &error) {
                    // A presentation-only image cannot invalidate a valid gameplay save or choose a backup.
                    MM_DEBUG("MM8 save preview ignored for '{}': {}", name, error.what());
                }
            }
        } catch (const mm8::SessionCompatibilityError &error) {
            MM_WARNING("MM8 save menu refused '{}': {}", name, error.what());
            if (const auto header = refusedSlotHeader(directory, name))
                slot.header = slotHeader(*header);
            if (acceptanceRed("original-quarantine") && quarantineDamaged && name.ends_with(".dod") && engine->config->gameplay.FixMM8QuarantineDamagedSaves.value())
                retainMalformedSlot(*profile, name);
            slot.refusal = error.what();
        } catch (const std::exception &error) {
            MM_WARNING("MM8 save menu refused '{}': {}", name, error.what());
            if ((!name.ends_with(".dod") || acceptanceRed("original-quarantine")) && quarantineDamaged && engine->config->gameplay.FixMM8QuarantineDamagedSaves.value())
                retainMalformedSlot(*profile, name);
            continue;
        }
        if (!acceptanceRed("autosave-menu") && (ascii::noCaseEquals(name, "autosave.mm8") || ascii::noCaseEquals(name, "autosave.dod")))
            slot.header.name = localization->str(LSTR_AUTOSAVE);
        else if (isCrashAutosaveSlot(name))
            slot.header.name = crashAutosaveTitle();
        else if (ascii::noCaseStartsWith(name, quickSaveFileNamePrefix))
            slot.header.name = acceptanceRed("quicksave-menu") ? localization->str(LSTR_QUICKSAVE) : quickSaveDisplayName();
        if (slot.header.name.empty())
            slot.header.name = name.substr(0, name.size() - 4);
        slots.push_back(std::move(slot));
    }
    std::ranges::sort(slots, [](const SavegameSlot &a, const SavegameSlot &b) {
        const int order = ascii::noCaseCompare(a.header.name, b.header.name);
        return order ? order < 0 : a.fileName < b.fileName;
    });
    return slots;
}

void mm8SaveFromMenu(std::string_view fileName, std::string_view title) {
    std::string name(fileName);
    if (name.empty()) {
        for (int index = 0;; ++index) {
            name = fmt::format("save{:03}.mm8", index);
            const auto path = fmt::format("saves/{}", name);
            if (!ufs->exists(path) && !ufs->exists(path + ".bak"))
                break;
        }
    }
    if (!mm8::saveSession(name, title, mm8::SessionSaveBoundary::PausedSaveMenu))
        return;
    GUI_UpdateWindows();
    pGUIWindow_CurrentMenu = nullptr;
    current_screen_type = SCREEN_GAME;
    gameTimer->setPaused(false);
    engine->_statusBar->setEvent(LSTR_GAME_SAVED);
}
