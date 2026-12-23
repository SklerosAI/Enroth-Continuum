#pragma once

#include <algorithm>

#include "Engine/Components/Control/EngineController.h"
#include "Engine/Engine.h"
#include "Engine/Graphics/Vis.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"

#include "Utility/Exception.h"

inline bool pointAtMeleeActor(EngineController &game, int id) {
    // Large actor sprites can have their opaque pixels outside pointMouseAtActor's center search.
    try {
        game.pointMouseAtActor(id);
        return true;
    } catch (const Exception &) {
    }
    const auto viewport = std::ranges::find(pPrimaryWindow->vButtons, "Game_Viewport", &GUIButton::id);
    if (viewport == pPrimaryWindow->vButtons.end())
        return false;

    const Recti bounds = (*viewport)->rect;
    const Pid target = Pid::actor(id);
    const int depth = engine->config->gameplay.RangedAttackDepth.value();
    for (int y = bounds.y; y < bounds.y + bounds.h; y += 8) {
        for (int x = bounds.x; x < bounds.x + bounds.w; x += 8) {
            if (engine->PickMouse(depth, x, y, &vis_anything_filter, &vis_face_filter).pid != target)
                continue;
            game.moveMouse({x, y});
            game.tick();
            if (engine->PickMouseForTargeting().pid == target)
                return true;
        }
    }
    return false;
}
