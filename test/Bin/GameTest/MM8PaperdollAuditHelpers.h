#pragma once

#include <cstdlib>
#include <string>
#include <string_view>

#include "OffscreenCaptureForTest.h"

#include "Engine/AssetsManager.h"

#include "GUI/GUIFont.h"
#include "GUI/GUIWindow.h"

#include "Library/Json/Json.h"

#include "Utility/Exception.h"

inline std::string mm8PaperdollAuditPath(std::string_view file) {
    const char *directory = std::getenv("MM8_PAPERDOLL_AUDIT_DIR");
    if (!directory)
        throw Exception("MM8 paperdoll audit needs its isolated output directory");
    const std::string path = fmt::format("{}/{}", directory, file);
    if (!isOffscreenCapturePath(path.c_str()))
        throw Exception("MM8 paperdoll audit requires a normalized private capture path");
    return path;
}

inline void mm8AuditPaste(RgbaImage *target, Pointi destination, const RgbaImage &source, Recti crop) {
    if (!source.geometry().contains(crop) || !target->geometry().contains(Recti(destination, crop.size())))
        throw Exception("MM8 paperdoll audit crop lies outside its image");
    for (int y = 0; y < crop.h; ++y)
        for (int x = 0; x < crop.w; ++x)
            (*target)[destination.y + y][destination.x + x] = source[crop.y + y][crop.x + x];
}

inline void mm8AuditWriteReport(std::string_view name, const Json &report) {
    std::string path = mm8PaperdollAuditPath(fmt::format("{}.png", name));
    path.replace(path.size() - 4, 4, ".json");
    FileOutputStream output{Path(path)};
    output.write(Blob::fromString(report.dump(2) + "\n"));
    output.close();
}

inline RgbaImage mm8AuditInventoryFrame(EngineController &game, std::string_view label) {
    RgbaImage frame;
    game.runGameRoutine([&] {
        render->ClearTarget(Color(0, 0, 0));
        engine->drawWorld();
        engine->drawHUD();
        // Diagnostic caption sits above the native 173x378 body scene. No body/arm pixels are covered.
        render->FillRect({467, 0, 173, 23}, colorTable.Black);
        GUIWindow::DrawText(assets->pFontSmallnum.get(), {471, 3}, colorTable.White, label, {0, 0, 640, 480});
        render->flushAndScale();
        frame = render->MakeFullScreenshot();
        for (Color &pixel : frame.pixels())
            pixel.a = 255;
    });
    return frame;
}
