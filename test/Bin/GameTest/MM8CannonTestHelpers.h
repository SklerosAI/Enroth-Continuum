#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <utility>
#include <vector>

#include "Testing/Extensions/ThrowingAssertions.h"

#include "Engine/Components/Control/EngineController.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIWindow.h"

#include "Utility/Exception.h"

// Authored out01 cannon faces, independently decoded from the selected native map. No face or EVT is patched.
struct NativeCannonFace { int model; int event; Vec3f source; };
inline const std::array<NativeCannonFace, 5> nativeCannons = {{
    {88, 458, {15872, 1440, 686}}, {89, 457, {8704, 1950, 686}}, {90, 459, {18522, 3584, 652}},
    {91, 461, {1536, 16480, 682}}, {92, 462, {-610, 15360, 682}}
}};

inline void createNativeCannonHero(EngineController &game) {
    game.goToMainMenu();
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    game.pressGuiButton("PartyCreation_Skill0");
    game.tick();
    game.pressGuiButton("PartyCreation_Skill1");
    game.tick();
    while (CharacterCreation_GetUnspentAttributePointCount() > 0) {
        const int before = CharacterCreation_GetUnspentAttributePointCount();
        for (Attribute stat : allStatAttributes()) {
            game.pressGuiButton(fmt::format("PartyCreation_Plus{}", std::to_underlying(stat)));
            game.tick();
            if (CharacterCreation_GetUnspentAttributePointCount() < before)
                break;
        }
        ASSERT_LT(CharacterCreation_GetUnspentAttributePointCount(), before);
    }
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick(11);
    game.goToGame();
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

inline std::vector<size_t> liveCannonObjects() {
    std::vector<size_t> result;
    for (size_t i = 0; i < pSpriteObjects.size(); ++i)
        if (pSpriteObjects[i].uObjectDescID && pSpriteObjects[i].uSpellID == SPELL_MM8_CANNONBALL)
            result.push_back(i);
    return result;
}

inline size_t clickNativeCannonFace(EngineController &game, size_t index = 0) {
    if (!pOutdoor || engine->_currentLoadedMapId != pMapTable->GetMapInfo("out01.odm") || index >= nativeCannons.size())
        throw Exception("Native cannon input requires its selected first-map face");
    const auto &cannon = nativeCannons.at(index);
    if (std::cmp_greater_equal(cannon.model, pOutdoor->pBModels.size()) || pOutdoor->pBModels[cannon.model].faces.size() <= 6)
        throw Exception("Selected native cannon model has no authored local face6");
    // The original wire face is model*64+6. Runtime reconstruction flattens it into this model-owned face index.
    const int faceIndex = pOutdoor->pBModels[cannon.model].faces[6];
    const BLVFace face = pOutdoor->face(Pid::face(faceIndex));
    if (face.eventId != cannon.event || !face.Clickable())
        throw Exception("Selected native cannon face does not match its authored event");
    const Vec3f center = face.boundingBox.center();
    Vec2f normal = face.facePlane.normal.xy();
    if (!std::isfinite(normal.length()) || normal.length() < 0.5f)
        throw Exception("Native cannon face has no finite horizontal viewing normal");
    normal = normal / normal.length();
    for (int side : {1, -1}) {
        for (int offset : {0, -100, 100}) {
            Vec3f stand(center.x + side * normal.x * 220 - normal.y * offset,
                center.y + side * normal.y * 220 + normal.x * offset, face.boundingBox.z1 - 108);
            const Vec2f delta = center.xy() - stand.xy();
            const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
            const int pitch = std::clamp<int>(std::lround(std::atan2(center.z - stand.z - pParty->eyeLevel,
                delta.length()) * 180 / std::numbers::pi), -40, 40);
            game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch);
            try {
                game.pointMouseAtFace(faceIndex);
            } catch (const Exception &) {
                continue; // Try the other actual view of this face; no synthetic event dispatch fallback.
            }
            const auto previous = liveCannonObjects();
            game.pressAndReleaseButton(BUTTON_LEFT);
            game.tick();
            for (size_t object : liveCannonObjects())
                if (std::ranges::find(previous, object) == previous.end() && pSpriteObjects[object].initialPosition == cannon.source)
                    return object;
            throw Exception("Native cannon input did not create its cannonball");
        }
    }
    throw Exception("Could not point at the authored native cannon face");
}

