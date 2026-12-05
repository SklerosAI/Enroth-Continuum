#include "MM8SaveLoadMenu.h"

#include <algorithm>
#include <exception>
#include <filesystem>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "Engine/Engine.h"
#include "Engine/Localization.h"
#include "Engine/Graphics/Image.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionPersistence.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/MM8SaveEnvelope.h"
#include "Engine/Snapshots/MM8SessionHeader.h"
#include "Engine/Snapshots/MM8SaveThumbnail.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "Engine/Timer.h"
#include "Engine/Tables/MapTable.h"
#include "GUI/UI/UIStatusBar.h"
#include "Library/Logger/Logger.h"
#include "Utility/String/Ascii.h"

bool isMM8AutoOrQuickSaveSlot(std::string_view name) {
    return ascii::noCaseEquals(name, "autosave.mm8") || ascii::noCaseStartsWith(name, "quicksave");
}

std::vector<SavegameSlot> mm8LoadMenuSlots() {
    std::vector<SavegameSlot> slots;
    const auto profile = mm8::startupSessionProfile();
    if (!profile || !engine->_mm8SessionResources)
        return slots;
    const auto directory = *profile / "saves";
    if (!std::filesystem::is_directory(std::filesystem::symlink_status(directory)))
        return slots;
    std::set<std::string> names;
    for (const auto &entry : std::filesystem::directory_iterator(directory)) {
        if (!std::filesystem::is_regular_file(entry.symlink_status()))
            continue;
        std::string name = entry.path().filename().string();
        if (name.ends_with(".mm8.bak"))
            name.resize(name.size() - 4);
        if (name.ends_with(".mm8"))
            names.insert(std::move(name));
    }
    for (const auto &name : names) {
        try {
            auto candidate = mm8::readSessionFile(GameTitle::MM8, *profile, name, engine->_mm8SessionResources->view());
            if (!candidate)
                continue;
            const auto &header = candidate->session->header();
            if (pMapTable->GetMapInfo(header.mapName()) == MAP_INVALID)
                continue; // A raw archived map without a current runtime definition cannot be shown or loaded.
            SavegameSlot slot;
            slot.fileName = name;
            slot.header = {std::string(header.title()), std::string(header.mapName()), Time::fromTicks(header.playingTimeTicks())};
            if (ascii::noCaseEquals(name, "autosave.mm8"))
                slot.header.name = localization->str(LSTR_AUTOSAVE);
            else if (ascii::noCaseStartsWith(name, "quicksave"))
                slot.header.name = localization->str(LSTR_QUICKSAVE);
            if (slot.header.name.empty())
                slot.header.name = name.substr(0, name.size() - 4);
            const auto &packet = candidate->session->originalPacket();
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
            slots.push_back(std::move(slot));
        } catch (const std::exception &error) {
            MM_WARNING("MM8 save menu refused '{}': {}", name, error.what());
        }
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
