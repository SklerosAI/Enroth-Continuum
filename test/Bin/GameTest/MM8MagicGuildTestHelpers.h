#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string_view>
#include <utility>

#include "Engine/AssetsManager.h"
#include "Engine/Components/Control/EngineController.h"
#include "Engine/Engine.h"
#include "Engine/Evt/EvtInstruction.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Party.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIDialogues.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIHouses.h"

#include "Utility/Exception.h"

inline constexpr HouseId vexationsHexes = static_cast<HouseId>(140);

inline void enterGuild(EngineController &game, std::string_view map, HouseId house) {
    // Walks up to the guild's authored door on an outdoor map, presses Space and talks to the proprietor.
    game.goToGame();
    game.teleportTo(pMapTable->GetMapInfo(map), Vec3f(0, 0, 1000), 0);
    game.goToGame();
    const auto entered = [&] {
        return current_screen_type == SCREEN_HOUSE && window_SpeakInHouse && window_SpeakInHouse->houseId() == house;
    };
    for (size_t faceId = 0; faceId < pOutdoor->faces.size() && !entered(); ++faceId) {
        const BLVFace face = pOutdoor->faces[faceId];
        if (!face.Clickable() || (face.attributes & FACE_EVENT_IS_HINT) || !engine->_localEventMap.isInteractive(face.eventId) ||
            face.facePlane.normal.xy().length() < 0.5f)
            continue;
        if (!std::ranges::any_of(engine->_localEventMap.function(face.eventId), [house](const EvtInstruction &instruction) {
            return instruction.opcode == EVENT_SpeakInHouse && instruction.data.house_id == house;
        }))
            continue;
        const Vec3f center = face.boundingBox.center();
        const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        for (int side : {1, -1}) {
            const Vec3f stand(center.x + side * normal.x * 180, center.y + side * normal.y * 180, face.boundingBox.z1 + 1);
            const Vec2f delta = center.xy() - stand.xy();
            const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
            const int aim = std::clamp<int>(std::lround(std::atan2(center.z - stand.z - pParty->eyeLevel, delta.length()) *
                180 / std::numbers::pi), -40, 40);
            for (int pitch : {aim, 0, -20, 20}) {
                game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch);
                game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
                game.tick();
                if (entered())
                    break;
                game.goToGame();
                try {
                    game.pointMouseAtFace(static_cast<int>(faceId));
                    game.pressAndReleaseButton(BUTTON_LEFT);
                    game.tick();
                } catch (const Exception &) {
                    // The door can be hidden from this side, the next side or pitch is tried.
                }
                if (entered())
                    break;
                game.goToGame();
            }
            if (entered())
                break;
        }
    }
    if (!entered())
        throw Exception("No authored {} door entered house {}", map, std::to_underlying(house));
    if (currentHouseNpc == -1) {
        const auto owner = std::ranges::find(houseNpcs, HOUSE_PROPRIETOR, &HouseNpcDesc::type);
        if (owner == houseNpcs.end())
            throw Exception("House {} has no proprietor", std::to_underlying(house));
        game.pressGuiButton(fmt::format("House_Npc{}", owner - houseNpcs.begin()));
        game.tick();
    }
}

inline void pressGuildOption(EngineController &game, DialogueId option) {
    if (!pDialogueWindow)
        throw Exception("No proprietor dialogue for option {}", std::to_underlying(option));
    const auto button = std::ranges::find_if(pDialogueWindow->vButtons, [option](const GUIButton *candidate) {
        return candidate->id.starts_with("HouseDialogue_Option") && static_cast<int>(candidate->msg_param) == std::to_underlying(option);
    });
    if (button == pDialogueWindow->vButtons.end())
        throw Exception("No displayed option {}", std::to_underlying(option));
    game.pressGuiButton((*button)->id);
    game.tick();
}

inline void clickFirstBook(EngineController &game, const Item &book) {
    // Clicks the book in the first slot, standing on the top shelf.
    GraphicsImage *icon = assets->getIcon(book.GetIconName());
    game.pressAndReleaseButton(BUTTON_LEFT, 32 + icon->width() / 2, 206 - icon->height() / 2);
    game.tick();
}
