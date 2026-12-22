#pragma once

#include <string>
#include <string_view>

#include "Engine/EngineCallObserver.h"

#include "Testing/Game/TestTape.h"

inline bool drawsTexture(const AccessibleVector<DrawnQuad> &frame, std::string_view texture) {
    return frame.contains([texture](const DrawnQuad &quad) { return quad.texture == texture; });
}

inline std::string mapBookPages(const TestMultiTape<DrawnQuad> &quads, std::string_view localArt) {
    // The map book pages that the frames show, `w` for the world map, `l` for the local map, the page that draws
    // `localArt`, and `-` for neither. One letter stands for a run of frames that show the same page.
    std::string result;
    for (const auto &frame : quads) {
        const char page = drawsTexture(frame, "townport") ? 'w' : drawsTexture(frame, localArt) ? 'l' : '-';
        if (result.empty() || result.back() != page)
            result.push_back(page);
    }
    return result;
}

inline bool everyWorldMapFrameDraws(const TestMultiTape<DrawnQuad> &quads, const DrawnQuad &quad) {
    // Whether there is a frame that shows the world map page, and every such frame draws `quad`.
    bool any = false;
    for (const auto &frame : quads) {
        if (!drawsTexture(frame, "townport"))
            continue;
        any = true;
        if (!frame.contains(quad))
            return false;
    }
    return any;
}
