#pragma once

#include <optional>

#include "Engine/GameTitle.h"

#include "Library/Logger/LogEnums.h"

#include "Utility/System/Path.h"

struct GameStarterOptions {
    GameTitle gameTitle = GameTitle::MM7;
    bool mm7AppIdentity = false; // Mac title-locked MM7 helper's startup identity; other executables retain upstream diagnostics.
    Path dataPath; // Path to game data.
    Path userPath; // Path to user data.
    std::optional<int> spriteScale; // Independent sprite resolution for sprite-only artwork packs.
    std::optional<int> worldTextureScale; // Session-only resolution multiple for a selected artwork pack.
    std::optional<LogLevel> logLevel; // Override log level.
    bool ramFsUserData = false; // Use in-memory file system for user data, don't read/write config & saves
                                // from/to disk. This also means that default config will be used.
    bool headless = false; // Run in headless mode.
    bool mm8FoundationTest = false; // Internal GameTest admission, restricted to explicit MM8 data and RAM user data.
    bool mm8SessionPreview = false; // Title-locked MM8 session; RAM preview or an explicitly selected native profile.
    bool offscreenCapture = false; // Test-only hidden SDL OpenGL window; no focus or mouse takeover.
    bool tracingRng = false; // Use tracing random engine?
    bool quickStart = false; // Skip whatever slow initialization that we have, including additional asset generation.
};

void validateGameStarterOptions(const GameStarterOptions &options);
