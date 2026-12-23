#pragma once

#include <string_view>

class FileSystem;
class GameStarter;

inline constexpr std::string_view mm8IntroCaptureFilter = "MM8MediaStartup.DISABLED_CaptureIntroAndSkipToMainMenu";

int runMM8IntroCapture(GameStarter &starter, FileSystem *testFiles);
