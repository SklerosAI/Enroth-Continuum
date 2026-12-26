#pragma once

#include <charconv>
#include <string_view>
#include <vector>

#include "Engine/Components/Control/EngineController.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIWindow.h"

#include "Library/Image/Image.h"
#include "Library/Image/Png.h"

#include "Media/MediaPlayer.h"

#include "Utility/Streams/FileOutputStream.h"
#include "Utility/System/Path.h"

/**
 * Draws the current game screen with the world and the HUD into an image, without presenting it.
 *
 * @param game                          Controller to run the draw in.
 * @param preserveScreen                Keep the current screen instead of switching to the game screen.
 * @return                              The 640x480 frame.
 */
inline RgbaImage drawOffscreenGameFrame(EngineController &game, bool preserveScreen = false) {
    RgbaImage frame;
    game.runGameRoutine([&frame, preserveScreen] {
        uGameState = GAME_STATE_PLAYING;
        if (!preserveScreen)
            current_screen_type = SCREEN_GAME;
        render->ClearTarget(Color(0, 0, 0));
        pMediaPlayer->HouseMovieLoop(); // House backgrounds are drawn before the world and HUD in the normal loop.
        engine->drawWorld();
        engine->drawHUD();
        render->flushAndScale();
        engine->drawOverlay();
        frame = render->MakeFullScreenshot(); // Read before swap; no display presentation.
        // A displayed framebuffer is opaque. Its cleared alpha must not turn uncovered black areas white in PNG viewers.
        for (Color &pixel : frame.pixels())
            pixel.a = 255;
    });
    return frame;
}

/**
 * @param path                          Destination to check.
 * @return                              Whether `path` is a normalized `.png` path under an allowed capture root.
 */
inline bool isOffscreenCapturePath(const char *path) {
    const std::string_view view(path);
    const bool allowedRoot = view.starts_with("/tmp/") || view.starts_with("/private/tmp/") ||
        view.starts_with("/Volumes/EnrothDev/Enroth-Continuum/artifacts/");
    return allowedRoot && Path(path).isNormalized() && Path(path).extension() == ".png";
}

inline void writeOffscreenCapture(const char *path, const RgbaImage &frame) {
    FileOutputStream output{Path(path)};
    output.write(png::encode(frame));
    output.close();
}

/**
 * @param value                         A map file name, or an index into `maps` that wraps around.
 * @param maps                          The title's maps, in table order.
 * @return                              The chosen map, `MAP_INVALID` if `value` names none.
 */
inline MapId offscreenCaptureMap(std::string_view value, const std::vector<MapId> &maps) {
    size_t index = 0;
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), index);
    if (error == std::errc() && end == value.data() + value.size())
        return maps.empty() ? MAP_INVALID : maps[index % maps.size()];
    return pMapTable->GetMapInfo(value);
}
